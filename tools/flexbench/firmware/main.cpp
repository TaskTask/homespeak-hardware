// Flex bench: a test firmware for the XIAO ESP32-S3 on a reSpeaker Flex XVF3800 (Linear-4, "with XIAO" version).
//
// It does one thing: play a signal through the Flex's speaker and record the XVF3800's two output channels while it
// plays, so a host can measure the echo cancellation (docs/flex-bench-test.md). A host script (tools/flexbench/
// flexbench.py) drives it over the XIAO's USB serial port; there is no Wi-Fi.
//
// Hardware, as Seeed wires the "with XIAO" board (docs/flex-fit.md on rgregg/respeaker-xvf3800-plinth-fit):
//   I2S: the XVF3800 is the master (BCLK GPIO8, LRCLK GPIO7); its output (the mics) on GPIO43, our playback on
//        GPIO44. 32-bit stereo frames at 16 or 48 kHz, whichever image the XVF3800 runs: measured at boot.
//        Our playback is also the AEC's reference: the XVF3800 passes it to the AIC3104 codec and the amp.
//   I2C: SDA GPIO5, SCL GPIO6; the XVF3800 at 0x2C.
//
// Everything is kept at 16 kHz: the XVF3800 processes at 16 kHz and its outputs have nothing above 8 kHz, so a 48 kHz
// stream is kept 1 frame in 3; playback is made at 16 kHz and interpolated up to 48 kHz when the bus runs at 48 kHz.
//
// Serial protocol (115200 is ignored: it's USB CDC). One command per line; every reply is one line starting with
// "OK " or "ERR " followed by JSON, except the raw bytes of upload and dump, framed as described below.
//   info                              -> OK {"fw":..,"i2s_rate":..,"i2s_ok":..,"xvf_version":"1.0.4",...}
//   xvf r <resid> <cmd> <len>         -> OK {"status":0,"hex":"..."}           read an XVF3800 parameter
//   xvf w <resid> <cmd> <hex>         -> OK {"status":0}                       write one (not saved to its flash)
//   upload <bytes>                    -> READY, then the host sends <=4096-byte chunks, each answered "K <total>",
//                                        then OK {"samples":..,"rms_dbfs":..}  (16 kHz mono int16 little-endian)
//   run <src> <rms_dbfs> <seconds> <lead_ms> <tail_ms>
//                                     -> OK {"frames":..,...} when the run ends. src: silence, white, pink, sweep or
//                                        upload. The capture lasts <seconds>; the signal plays from lead_ms until
//                                        tail_ms before the end, at <rms_dbfs> RMS (clipped at full scale).
//   dump                              -> OK {"bytes":N,"rate":16000,"channels":3,"crc32":..} then N raw bytes:
//                                        int16 LE frames of (XVF left, XVF right, what we played).
#include <Arduino.h>
#include <Wire.h>
#include <driver/i2s_std.h>
#include <esp_heap_caps.h>
#include <esp_timer.h>

#include <math.h>
#include <string.h>

#include "xvf3800.h"

#ifndef FLEXBENCH_VERSION
#define FLEXBENCH_VERSION "flexbench-1"
#endif

namespace {

constexpr int kPinBclk = 8;
constexpr int kPinWs = 7;
constexpr int kPinDin = 43;   // XVF3800 -> XIAO
constexpr int kPinDout = 44;  // XIAO -> XVF3800 (playback, the AEC reference)
constexpr int kPinSda = 5;
constexpr int kPinScl = 6;

constexpr int kRate = 16000;                 // everything we keep or make
constexpr int kMaxSeconds = 40;              // longest run
constexpr int kMaxUploadSeconds = 30;
constexpr size_t kCapSamples = size_t(kRate) * kMaxSeconds;
constexpr int kChannels = 3;

i2s_chan_handle_t g_tx = nullptr;
i2s_chan_handle_t g_rx = nullptr;
int g_busRate = 0;      // measured: 16000 or 48000, 0 if no clock
int g_decim = 1;        // g_busRate / kRate
bool g_i2sOk = false;
float g_measuredRate = 0;

int16_t *g_cap = nullptr;      // kCapSamples x 3, interleaved
int16_t *g_play = nullptr;     // kCapSamples, what to play (16 kHz)
int16_t *g_upload = nullptr;   // the uploaded clip
size_t g_uploadLen = 0;

// The run, shared with the audio task. The command loop writes the fields and sets g_state to kArmed; the audio task
// takes it from there and sets kDone; the command loop reads the result and sets kIdle.
enum State : int { kIdle = 0, kArmed = 1, kRunning = 2, kDone = 3 };
volatile int g_state = kIdle;
size_t g_runTotal = 0;          // samples to capture
size_t g_runLead = 0;           // samples before the signal starts
size_t g_runPlayLen = 0;        // samples of signal
volatile size_t g_runPos = 0;
volatile uint32_t g_readErrors = 0;
volatile uint32_t g_shortReads = 0;

uint32_t g_crcTable[256];

void crcInit() {
  for (uint32_t i = 0; i < 256; ++i) {
    uint32_t c = i;
    for (int k = 0; k < 8; ++k) c = (c & 1) ? 0xEDB88320u ^ (c >> 1) : c >> 1;
    g_crcTable[i] = c;
  }
}

uint32_t crc32(const uint8_t *p, size_t n, uint32_t crc = 0) {
  crc = ~crc;
  while (n--) crc = g_crcTable[(crc ^ *p++) & 0xFF] ^ (crc >> 8);
  return ~crc;
}

// ------------------------------------------------------------------------------------------------ I2S
bool i2sStart(int rate) {
  i2s_chan_config_t chan = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_0, I2S_ROLE_SLAVE);
  chan.dma_desc_num = 6;
  chan.dma_frame_num = 480;  // 10 ms at 48 kHz, 30 ms at 16 kHz; 480 x 8 bytes fits one DMA buffer
  chan.auto_clear = true;    // send zeros if we ever fall behind
  if (i2s_new_channel(&chan, &g_tx, &g_rx) != ESP_OK) return false;
  i2s_std_config_t std = {
      .clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG(uint32_t(rate)),
      .slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_32BIT, I2S_SLOT_MODE_STEREO),
      .gpio_cfg =
          {
              .mclk = I2S_GPIO_UNUSED,
              .bclk = gpio_num_t(kPinBclk),
              .ws = gpio_num_t(kPinWs),
              .dout = gpio_num_t(kPinDout),
              .din = gpio_num_t(kPinDin),
              .invert_flags = {.mclk_inv = false, .bclk_inv = false, .ws_inv = false},
          },
  };
  if (i2s_channel_init_std_mode(g_tx, &std) != ESP_OK) return false;
  if (i2s_channel_init_std_mode(g_rx, &std) != ESP_OK) return false;
  static int32_t zeros[480 * 2];
  size_t loaded = 0;
  i2s_channel_preload_data(g_tx, zeros, sizeof(zeros), &loaded);
  if (i2s_channel_enable(g_tx) != ESP_OK) return false;
  if (i2s_channel_enable(g_rx) != ESP_OK) return false;
  return true;
}

void i2sStop() {
  if (g_tx) {
    i2s_channel_disable(g_tx);
    i2s_del_channel(g_tx);
    g_tx = nullptr;
  }
  if (g_rx) {
    i2s_channel_disable(g_rx);
    i2s_del_channel(g_rx);
    g_rx = nullptr;
  }
}

// The XVF3800 drives the clocks, so the rate is whatever its image runs at: count the frames that arrive in 0.5 s.
float measureRate() {
  static int32_t buf[480 * 2];
  size_t frames = 0;
  // Throw away what's already in the DMA buffers.
  size_t got = 0;
  for (int i = 0; i < 6; ++i) i2s_channel_read(g_rx, buf, sizeof(buf), &got, 100);
  int64_t t0 = esp_timer_get_time();
  while (esp_timer_get_time() - t0 < 500000) {
    got = 0;
    if (i2s_channel_read(g_rx, buf, sizeof(buf), &got, 200) != ESP_OK && got == 0) return 0;
    frames += got / 8;
  }
  float secs = float(esp_timer_get_time() - t0) / 1e6f;
  return float(frames) / secs;
}

void i2sBringUp() {
  g_i2sOk = false;
  if (!i2sStart(16000)) return;
  g_measuredRate = measureRate();
  if (g_measuredRate < 8000) {
    g_busRate = 0;  // no clock: the XVF3800 isn't running an I2S-master image (or isn't powered)
    return;
  }
  g_busRate = g_measuredRate > 32000 ? 48000 : 16000;
  if (g_busRate != 16000) {
    i2sStop();
    if (!i2sStart(g_busRate)) return;
  }
  g_decim = g_busRate / kRate;
  g_i2sOk = true;
}

// ------------------------------------------------------------------------------------------------ audio task
// Reads one block, writes one block, forever: the two stay in lockstep because the XVF3800 clocks both. Between runs
// it plays silence and drops what it reads.
void audioTask(void *) {
  const int busFrames = 480;              // per block, at the bus rate
  const int frames16 = busFrames / g_decim;
  int32_t *rx = (int32_t *)heap_caps_malloc(busFrames * 8, MALLOC_CAP_INTERNAL | MALLOC_CAP_DMA);
  int32_t *tx = (int32_t *)heap_caps_malloc(busFrames * 8, MALLOC_CAP_INTERNAL | MALLOC_CAP_DMA);
  int16_t prev = 0;
  for (;;) {
    size_t got = 0;
    esp_err_t e = i2s_channel_read(g_rx, rx, busFrames * 8, &got, 1000);
    if (e != ESP_OK) g_readErrors++;
    if (got != size_t(busFrames * 8)) g_shortReads++;

    int st = g_state;
    if (st == kArmed) {
      g_runPos = 0;
      g_state = st = kRunning;
    }
    size_t pos = g_runPos;
    for (int i = 0; i < frames16; ++i) {
      int16_t s = 0;
      bool running = st == kRunning && pos + i < g_runTotal;
      if (running) {
        size_t n = pos + i;
        if (n >= g_runLead && n < g_runLead + g_runPlayLen) s = g_play[n - g_runLead];
        int16_t *c = g_cap + (pos + i) * kChannels;
        c[0] = int16_t(rx[i * g_decim * 2] >> 16);
        c[1] = int16_t(rx[i * g_decim * 2 + 1] >> 16);
        c[2] = s;
      }
      // Up to the bus rate by linear interpolation, the same sample on both channels (the XVF3800 takes its
      // reference from the left one).
      for (int k = 0; k < g_decim; ++k) {
        int32_t v = prev + (int32_t(s) - prev) * (k + 1) / g_decim;
        int32_t w = v << 16;
        tx[(i * g_decim + k) * 2] = w;
        tx[(i * g_decim + k) * 2 + 1] = w;
      }
      prev = s;
    }
    size_t written = 0;
    i2s_channel_write(g_tx, tx, busFrames * 8, &written, 1000);
    if (st == kRunning) {
      pos += frames16;
      g_runPos = pos;
      if (pos >= g_runTotal) g_state = kDone;
    }
  }
}

// ------------------------------------------------------------------------------------------------ signals
uint32_t g_rng = 0x12345678;
inline float urand() {  // [-1, 1)
  g_rng ^= g_rng << 13;
  g_rng ^= g_rng >> 17;
  g_rng ^= g_rng << 5;
  return float(int32_t(g_rng)) / 2147483648.0f;
}

inline int16_t sat16(float v) { return int16_t(v > 32767 ? 32767 : v < -32768 ? -32768 : v); }

// Fills g_play[0..n) with the source at the given RMS. Returns false for an unknown source or a missing upload.
// The signal is made at a provisional scale (about -20 dBFS, well clear of clipping), measured, then scaled in
// place: there isn't room in PSRAM for a float copy of a 40 s run beside the capture.
bool makeSignal(const char *src, float rmsDbfs, size_t n) {
  if (!strcmp(src, "silence")) {
    for (size_t i = 0; i < n; ++i) g_play[i] = 0;
    return true;
  } else if (!strcmp(src, "white")) {
    // Roughly Gaussian: a sum of four uniforms.
    for (size_t i = 0; i < n; ++i) g_play[i] = sat16(3000 * (urand() + urand() + urand() + urand()));
  } else if (!strcmp(src, "pink")) {
    // Paul Kellet's pink filter on white noise.
    float b0 = 0, b1 = 0, b2 = 0, b3 = 0, b4 = 0, b5 = 0, b6 = 0;
    for (size_t i = 0; i < n; ++i) {
      float w = urand();
      b0 = 0.99886f * b0 + w * 0.0555179f;
      b1 = 0.99332f * b1 + w * 0.0750759f;
      b2 = 0.96900f * b2 + w * 0.1538520f;
      b3 = 0.86650f * b3 + w * 0.3104856f;
      b4 = 0.55000f * b4 + w * 0.5329522f;
      b5 = -0.7616f * b5 - w * 0.0168980f;
      g_play[i] = sat16(3000 * (b0 + b1 + b2 + b3 + b4 + b5 + b6 + w * 0.5362f));
      b6 = w * 0.115926f;
    }
  } else if (!strcmp(src, "sweep")) {
    // Log sine sweeps, 100 Hz to 7 kHz, 4 s each, back to back.
    const float f0 = 100, f1 = 7000, T = 4.0f;
    const float k = logf(f1 / f0);
    for (size_t i = 0; i < n; ++i) {
      float t = fmodf(float(i) / kRate, T);
      g_play[i] = sat16(10000 * sinf(2 * float(M_PI) * f0 * T / k * (expf(t / T * k) - 1)));
    }
  } else if (!strcmp(src, "upload")) {
    if (!g_uploadLen) return false;
    for (size_t i = 0; i < n; ++i) g_play[i] = g_upload[i % g_uploadLen];
  } else {
    return false;
  }
  double sum = 0;
  for (size_t i = 0; i < n; ++i) sum += double(g_play[i]) * g_play[i];
  float rms = n ? sqrtf(float(sum / n)) : 0;
  float gain = rms > 0 ? 32767.0f * powf(10.0f, rmsDbfs / 20.0f) / rms : 0;
  for (size_t i = 0; i < n; ++i) g_play[i] = sat16(g_play[i] * gain);
  return true;
}

// ------------------------------------------------------------------------------------------------ commands
void reply(bool ok, const String &json) {
  Serial.print(ok ? "OK " : "ERR ");
  Serial.println(json);
}

void err(const char *why) { reply(false, String("{\"error\":\"") + why + "\"}"); }

String hex(const uint8_t *p, size_t n) {
  static const char *d = "0123456789abcdef";
  String s;
  s.reserve(n * 2);
  for (size_t i = 0; i < n; ++i) {
    s += d[p[i] >> 4];
    s += d[p[i] & 15];
  }
  return s;
}

int unhex(const char *s, uint8_t *out, int max) {
  int n = 0;
  auto val = [](char c) { return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1; };
  while (s[0] && s[1] && n < max) {
    int a = val(s[0]), b = val(s[1]);
    if (a < 0 || b < 0) return -1;
    out[n++] = uint8_t(a * 16 + b);
    s += 2;
  }
  return s[0] ? -1 : n;
}

String xvfVersion() {
  uint8_t v[3] = {0};
  int st = xvf::read(48, 0, 3, v);  // VERSION (APPLICATION_SERVICER_RESID 48, cmd 0)
  if (st != 0) return String("error ") + st;
  return String(v[0]) + "." + v[1] + "." + v[2];
}

void cmdInfo() {
  String j = "{\"fw\":\"" FLEXBENCH_VERSION "\",\"i2s_ok\":";
  j += g_i2sOk ? "true" : "false";
  j += ",\"i2s_rate\":" + String(g_busRate) + ",\"i2s_measured\":" + String(g_measuredRate, 0);
  j += ",\"xvf_version\":\"" + xvfVersion() + "\"";
  j += ",\"max_seconds\":" + String(kMaxSeconds) + ",\"upload_samples\":" + String(g_uploadLen);
  j += ",\"read_errors\":" + String(g_readErrors) + ",\"short_reads\":" + String(g_shortReads);
  j += ",\"psram_free\":" + String(heap_caps_get_free_size(MALLOC_CAP_SPIRAM)) + "}";
  reply(true, j);
}

void cmdXvf(char *args) {
  char *op = strtok(args, " ");
  char *a = strtok(nullptr, " ");
  char *b = strtok(nullptr, " ");
  char *c = strtok(nullptr, " ");
  if (!op || !a || !b || !c) return err("usage: xvf r <resid> <cmd> <len> | xvf w <resid> <cmd> <hex>");
  uint8_t resid = atoi(a), cmd = atoi(b);
  if (op[0] == 'r') {
    int len = atoi(c);
    if (len < 1 || len > 64) return err("len 1..64");
    uint8_t buf[64];
    int st = xvf::read(resid, cmd, len, buf);
    reply(st == 0, "{\"status\":" + String(st) + ",\"hex\":\"" + (st == 0 ? hex(buf, len) : String()) + "\"}");
  } else if (op[0] == 'w') {
    uint8_t buf[64];
    int n = unhex(c, buf, sizeof(buf));
    if (n <= 0) return err("bad hex");
    int st = xvf::write(resid, cmd, buf, n);
    reply(st == 0, "{\"status\":" + String(st) + "}");
  } else {
    err("xvf r|w");
  }
}

void cmdUpload(char *args) {
  long bytes = args ? atol(args) : 0;
  long max = long(kRate) * kMaxUploadSeconds * 2;
  if (bytes <= 0 || bytes > max || (bytes & 1)) return err("bytes: even, 2..960000");
  if (g_state != kIdle) return err("busy");
  Serial.println("READY");
  uint8_t *dst = (uint8_t *)g_upload;
  long have = 0;
  while (have < bytes) {
    long want = min(4096L, bytes - have);
    size_t n = Serial.readBytes(dst + have, want);
    if (n != size_t(want)) {
      g_uploadLen = 0;
      return err("upload timed out");
    }
    have += n;
    Serial.printf("K %ld\n", have);
  }
  g_uploadLen = bytes / 2;
  double sum = 0;
  for (size_t i = 0; i < g_uploadLen; ++i) sum += double(g_upload[i]) * g_upload[i];
  float rms = sqrtf(float(sum / g_uploadLen)) / 32768.0f;
  reply(true, "{\"samples\":" + String(g_uploadLen) + ",\"rms_dbfs\":" + String(20 * log10f(rms + 1e-9f), 1) + "}");
}

String levels() {
  // RMS and peak of each captured channel, in dBFS.
  String j = "\"rms_dbfs\":[";
  String p = "\"peak\":[";
  for (int ch = 0; ch < kChannels; ++ch) {
    double sum = 0;
    int peak = 0;
    for (size_t i = 0; i < g_runTotal; ++i) {
      int v = g_cap[i * kChannels + ch];
      sum += double(v) * v;
      peak = max(peak, abs(v));
    }
    float rms = sqrtf(float(sum / max<size_t>(g_runTotal, 1))) / 32768.0f;
    j += String(20 * log10f(rms + 1e-9f), 1) + (ch + 1 < kChannels ? "," : "]");
    p += String(peak) + (ch + 1 < kChannels ? "," : "]");
  }
  return j + "," + p;
}

void cmdRun(char *args) {
  char *src = strtok(args, " ");
  char *lvl = strtok(nullptr, " ");
  char *sec = strtok(nullptr, " ");
  char *lead = strtok(nullptr, " ");
  char *tail = strtok(nullptr, " ");
  if (!src || !lvl || !sec || !lead || !tail) return err("usage: run <src> <rms_dbfs> <seconds> <lead_ms> <tail_ms>");
  if (!g_i2sOk) return err("no I2S clock from the XVF3800");
  if (!g_cap || !g_play || !g_upload) return err("PSRAM allocation failed");
  if (g_state != kIdle) return err("busy");
  float seconds = atof(sec);
  if (seconds <= 0 || seconds > kMaxSeconds) return err("seconds 0..40");
  size_t total = size_t(seconds * kRate);
  size_t ld = size_t(atof(lead) / 1000 * kRate), tl = size_t(atof(tail) / 1000 * kRate);
  if (ld + tl > total) return err("lead + tail longer than the run");
  size_t playLen = total - ld - tl;
  if (!makeSignal(src, atof(lvl), playLen)) return err("unknown source, or no upload");
  g_runTotal = total;
  g_runLead = ld;
  g_runPlayLen = playLen;
  uint32_t errs0 = g_readErrors, short0 = g_shortReads;
  g_state = kArmed;
  uint32_t t0 = millis();
  while (g_state != kDone) {
    if (millis() - t0 > uint32_t(seconds * 1000) + 5000) {
      g_state = kIdle;
      return err("run timed out: the I2S clock stopped");
    }
    delay(10);
  }
  String j = "{\"frames\":" + String(g_runTotal) + ",\"rate\":" + String(kRate) + "," + levels();
  j += ",\"read_errors\":" + String(g_readErrors - errs0) + ",\"short_reads\":" + String(g_shortReads - short0) + "}";
  g_state = kIdle;
  reply(true, j);
}

void cmdDump() {
  size_t bytes = g_runTotal * kChannels * 2;
  if (!bytes) return err("nothing captured");
  uint32_t crc = crc32((const uint8_t *)g_cap, bytes);
  reply(true, "{\"bytes\":" + String(bytes) + ",\"rate\":" + String(kRate) + ",\"channels\":" + String(kChannels) +
                  ",\"crc32\":" + String(crc) + "}");
  const uint8_t *p = (const uint8_t *)g_cap;
  size_t sent = 0;
  while (sent < bytes) {
    size_t n = Serial.write(p + sent, min<size_t>(4096, bytes - sent));
    sent += n;
    if (!n) delay(1);
  }
  Serial.flush();
}

char g_line[256];
size_t g_lineLen = 0;

void handle(char *line) {
  char *rest = strchr(line, ' ');
  if (rest) *rest++ = 0;
  if (!strcmp(line, "info")) cmdInfo();
  else if (!strcmp(line, "xvf")) cmdXvf(rest ? rest : (char *)"");
  else if (!strcmp(line, "upload")) cmdUpload(rest);
  else if (!strcmp(line, "run")) cmdRun(rest ? rest : (char *)"");
  else if (!strcmp(line, "dump")) cmdDump();
  else if (line[0]) err("unknown command");
}

}  // namespace

void setup() {
  Serial.setRxBufferSize(8192);
  Serial.setTxTimeoutMs(2000);
  Serial.begin(115200);
  Serial.setTimeout(5000);
  crcInit();
  g_cap = (int16_t *)heap_caps_malloc(kCapSamples * kChannels * 2, MALLOC_CAP_SPIRAM);
  g_play = (int16_t *)heap_caps_malloc(kCapSamples * 2, MALLOC_CAP_SPIRAM);
  g_upload = (int16_t *)heap_caps_malloc(size_t(kRate) * kMaxUploadSeconds * 2, MALLOC_CAP_SPIRAM);
  Wire.begin(kPinSda, kPinScl, 100000);
  delay(500);  // let the XVF3800 finish booting when both power up together
  i2sBringUp();
  if (g_i2sOk && g_cap && g_play && g_upload)
    xTaskCreatePinnedToCore(audioTask, "audio", 4096, nullptr, configMAX_PRIORITIES - 2, nullptr, 1);
  Serial.println("flexbench ready: send \"info\"");
}

void loop() {
  while (Serial.available()) {
    int c = Serial.read();
    if (c == '\r') continue;
    if (c == '\n') {
      g_line[g_lineLen] = 0;
      handle(g_line);
      g_lineLen = 0;
    } else if (g_lineLen + 1 < sizeof(g_line)) {
      g_line[g_lineLen++] = char(c);
    }
  }
  delay(1);
}
