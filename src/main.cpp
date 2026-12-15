#include <Arduino.h>
#include <Wire.h>
#include <esp_heap_caps.h>
#include <esp_mac.h>
#include <lvgl.h>

#include <ctime>

#include "board/backlight.h"
#include "board/config_store.h"
#include "board/crash_note.h"
#include "board/display.h"
#include "board/light_sensor.h"
#include "board/loop_wdt.h"
#include "board/net.h"
#include "board/ota.h"
#include "board/portal.h"
#include "board/touch_gt911.h"
#include "board/voice_link.h"
#include "core/brightness.h"
#include "core/clock_source.h"
#include "core/doorbell.h"
#include "core/interaction.h"
#include "core/page_model.h"
#include "core/panel_blank.h"
#include "core/protocol.h"
#include "core/screen.h"
#include "core/voice_state.h"
#include "ui/theme.h"
#include "ui/ui.h"
#include "ui/voice_overlay.h"

#ifndef NS_FIRMWARE_VERSION
#define NS_FIRMWARE_VERSION "dev"
#endif

namespace {

#if defined(NS_BOARD_WAVESHARE_7B)
// The 7B has one I2C bus (GPIO 8 SDA / 9 SCL): touch (0x5D), the IO expander (0x24) and the
// VEML7700 on the I2C header (0x10). See docs/boards.md.
constexpr int kSensorI2cSda = 8;
constexpr int kSensorI2cScl = 9;
constexpr uint32_t kSensorI2cHz = 400000U;
#elif defined(NS_BOARD_CROWPANEL_7)
// The CrowPanel 7.0's I2C header (SDA 19 / SCL 20) is the touch bus: GT911 (0x5D or 0x14), the v3.0
// PCA9557 (0x18) and an optional VEML7700 (0x10). GPIO 17 / 18 drive its speaker amp. See docs/boards.md.
constexpr int kSensorI2cSda = 19;
constexpr int kSensorI2cScl = 20;
constexpr uint32_t kSensorI2cHz = 400000U;
#else
constexpr int kSensorI2cSda = 18;
constexpr int kSensorI2cScl = 17;
constexpr uint32_t kSensorI2cHz = 100000U;
#endif
constexpr int kBootPin = 0;
constexpr uint32_t kWipeHoldMs = 3000;

PanelConfig g_cfg;
bool g_setup_mode = false;
// Wi-Fi and the admin password are set but MQTT / panel name are not yet: the board joins Wi-Fi,
// serves the LAN settings page and shows its address on screen.
bool g_wifi_only = false;
Handshake g_handshake;
ClockSource g_clock;
uint32_t g_seen_session = 0;

// Panel UI state (normal mode only).
bool g_ui_active = false;
PanelState g_state;
TouchGate g_gate;
PressFilter g_filter;
SleepTimer g_sleep;
Brightness g_brightness;
uint32_t g_awake_until = 0;
// Plain black over everything while the backlight is off for a dark room (core/panel_blank.h).
PanelBlank g_blank;
lv_obj_t* g_blank_obj = nullptr;
std::string g_sleep_page;
constexpr uint32_t kDefaultAwakeS = 20;

// The doorbell page (cardDoorbell): which ring last woke the screen, and the frame being drawn.
uint32_t g_doorbell_view = 0;
std::string g_frame_buf;
uint32_t g_frames = 0;

// Voice assistant (optional): what the overlay shows, fed by board/voice_link.
VoiceState g_voice;

// A synthetic touch from POST /tap (admin auth), for testing the panel from the bench.
uint32_t g_fake_until = 0;
int16_t g_fake_x = 0, g_fake_y = 0;
// POST /dark (admin auth): the backlight sees a dark room until then, for testing the dark blank.
uint32_t g_fake_dark_until = 0;

constexpr uint8_t kVeml7700Addr = 0x10;
bool g_lux_present = false;

// One pass over the sensor bus at boot, logged; notes whether a VEML7700 answers.
void i2c_scan() {
  const uint32_t start = millis();
  Serial.printf("[i2c] sensor bus (SDA %d / SCL %d):", kSensorI2cSda, kSensorI2cScl);
  int found = 0;
  for (uint8_t addr = 1; addr < 127; ++addr) {
    Wire.beginTransmission(addr);
    if (Wire.endTransmission() == 0) {
      Serial.printf(" 0x%02X", addr);
      ++found;
      if (addr == kVeml7700Addr) g_lux_present = true;
    }
  }
  Serial.printf("%s (%lu ms)\n", found ? "" : " none", static_cast<unsigned long>(millis() - start));
  Serial.printf("[lux] VEML7700 %s\n", g_lux_present ? "found" : "absent; backlight follows the add-on dimmode");
}

void send_event(const std::string& ev) {
  Serial.printf("[ui] -> %s\n", ev.c_str());
  net_publish_event(ev);  // dropped while MQTT is down
}

uint32_t awake_ms() {
  const uint32_t t = g_state.has_timeout() && g_state.timeout_s() > 0 ? g_state.timeout_s() : kDefaultAwakeS;
  return t * 1000u;
}

void touch_indev_cb(lv_indev_t*, lv_indev_data_t* data) {
  int16_t x = 0, y = 0;
  bool pressed = touch_read(&x, &y);
  if (!pressed && static_cast<int32_t>(g_fake_until - millis()) > 0) {
    pressed = true;
    x = g_fake_x;
    y = g_fake_y;
  }
  if (g_ui_active) {
    const uint32_t now = millis();
    TouchAction act = TouchAction::None;
    // Over the voice overlay (a held reply above the screensaver), a touch scrolls or closes it instead.
    const bool covered = voice_ui_covers_screen();
    const bool screensaver = g_state.page() == "screensaver" && !covered;
    // Wake-only is decided by the backlight when the finger goes down, not by idle time.
    const bool deliver = g_gate.sample(pressed, backlight_duty(), g_brightness.readable_duty(), screensaver, &act);
    if (pressed) {
      g_sleep.on_touch(now);
      g_awake_until = now + awake_ms();
    }
    if (act == TouchAction::Wake) {
      Serial.println("[ui] tap woke the screen (swallowed)");
    } else if (act == TouchAction::ExitScreensaver) {
      send_event(ev_button("screensaver", "bExit", "1"));
    }
    // The header's dead band, and a settle time after a new screen (core/interaction.h). Neither applies
    // to the voice overlay: the page's header and its new screen are under it.
    pressed = covered ? g_filter.sample(deliver, y, false, lv_tick_get(), lv_tick_get() - PressFilter::kSettleMs)
                      : g_filter.sample(deliver, y, ui_header_shown(), lv_tick_get(), ui_screen_shown_ms());
  }
  data->point.x = x;
  data->point.y = y;
  data->state = pressed ? LV_INDEV_STATE_PRESSED : LV_INDEV_STATE_RELEASED;
}

lv_obj_t* label(lv_obj_t* parent, const lv_font_t* font, uint32_t color) {
  lv_obj_t* l = lv_label_create(parent);
  lv_obj_set_style_text_font(l, font, 0);
  lv_obj_set_style_text_color(l, lv_color_hex(color), 0);
  return l;
}

void show_message(const char* text) {
  lv_obj_t* scr = lv_screen_active();
  lv_obj_clean(scr);
  lv_obj_set_style_bg_color(scr, lv_color_black(), 0);
  lv_obj_t* l = label(scr, ui_font(P(30)), 0xFFFFFF);
  lv_label_set_text(l, text);
  lv_obj_center(l);
  lv_timer_handler();
}

// The setup screens' small text: a little larger on the 7".
const lv_font_t* small_font() { return ui_font(kDisplayHeight >= 600 ? 30 : 22); }

void show_portal_screen() {
  lv_obj_t* scr = lv_screen_active();
  lv_obj_clean(scr);
  lv_obj_set_style_bg_color(scr, lv_color_black(), 0);
  const String ssid = portal_ap_ssid();
  const String pass = portal_ap_pass();
  lv_obj_t* t = label(scr, ui_font_medium(P(38)), 0xFFFFFF);
  lv_label_set_text_fmt(t, "Join Wi-Fi\n%s\npassword %s", ssid.c_str(), pass.c_str());
  lv_obj_set_style_text_align(t, LV_TEXT_ALIGN_CENTER, 0);
  lv_obj_align(t, LV_ALIGN_LEFT_MID, P(60), -P(40));
  lv_obj_t* h = label(scr, small_font(), 0xAAAAAA);
  lv_label_set_text(h, "then open http://192.168.4.1/\nif the setup page does not appear");
  lv_obj_align_to(h, t, LV_ALIGN_OUT_BOTTOM_LEFT, 0, P(30));

  const String payload = "WIFI:S:" + ssid + ";T:WPA;P:" + pass + ";;";
  lv_obj_t* qr = lv_qrcode_create(scr);
  lv_qrcode_set_size(qr, P(300));
  lv_qrcode_set_dark_color(qr, lv_color_black());
  lv_qrcode_set_light_color(qr, lv_color_white());
  lv_qrcode_update(qr, payload.c_str(), payload.length());
  lv_obj_set_style_border_color(qr, lv_color_white(), 0);
  lv_obj_set_style_border_width(qr, P(10), 0);
  lv_obj_align(qr, LV_ALIGN_RIGHT_MID, -P(60), 0);
}

// Wi-Fi-only mode: where to finish setup. Redrawn when the address changes.
void show_finish_screen(const std::string& ip) {
  lv_obj_t* scr = lv_screen_active();
  lv_obj_clean(scr);
  lv_obj_set_style_bg_color(scr, lv_color_black(), 0);
  lv_obj_t* t = label(scr, ui_font_medium(P(38)), 0xFFFFFF);
  lv_obj_set_style_text_align(t, LV_TEXT_ALIGN_CENTER, 0);
  lv_obj_t* h = label(scr, small_font(), 0xAAAAAA);
  lv_obj_set_style_text_align(h, LV_TEXT_ALIGN_CENTER, 0);
  if (ip.empty()) {
    lv_label_set_text_fmt(t, "Joining Wi-Fi\n%s ...", g_cfg.wifi_ssid.c_str());
    lv_label_set_text(h, "Wrong network or password? Hold BOOT while powering on\nfor 3 s to erase the settings and start over.");
  } else {
    lv_label_set_text_fmt(t, "Finish setup at\nhttp://%s/", ip.c_str());
    lv_label_set_text(h, "Log in as admin with the password you set in the setup portal,\n"
                         "then add the MQTT host and panel name (and voice, if you like).");
  }
  lv_obj_align(t, LV_ALIGN_CENTER, 0, -P(50));
  lv_obj_align_to(h, t, LV_ALIGN_OUT_BOTTOM_MID, 0, P(30));
}

std::tm* local_time(std::tm& tm) {
  const time_t now = time(nullptr);
  if (now <= 1700000000) return nullptr;  // SNTP has not synced
  localtime_r(&now, &tm);
  return &tm;
}

// Shows the add-on's clock while it is fresh, else local SNTP time (ClockSource).
void refresh_clock() {
  std::tm tm{};
  const std::string t = g_clock.display(millis(), local_time(tm));
  if (!t.empty() && t != g_state.screensaver().time) {
    Command c;
    c.kind = CmdKind::Time;
    c.fields = {t, g_state.screensaver().time_extra};
    g_state.apply(c);
  }
}

void refresh_status_line() {
  char buf[160];
  snprintf(buf, sizeof(buf), "panel %s  -  wifi %s  -  mqtt %s%s  -  %s", g_cfg.panel.c_str(),
           net_wifi_connected() ? "up" : "down", net_mqtt_connected() ? "up" : "down",
           !voice_enabled() ? "" : (voice_link_up() ? "  -  voice up" : "  -  voice down"), NS_FIRMWARE_VERSION);
  ui_set_status_line(buf);
}

// Covers every pixel with black, on the system layer above the page and the offline icon. Clickable,
// so even a touch that got past the wake guard could not press the page beneath.
void blank_panel() {
  if (g_blank_obj == nullptr) {
    g_blank_obj = lv_obj_create(lv_layer_sys());
    lv_obj_remove_style_all(g_blank_obj);
    lv_obj_set_size(g_blank_obj, kDisplayWidth, kDisplayHeight);
    lv_obj_set_pos(g_blank_obj, 0, 0);
    lv_obj_set_style_bg_color(g_blank_obj, lv_color_black(), 0);
    lv_obj_set_style_bg_opa(g_blank_obj, LV_OPA_COVER, 0);
    lv_obj_add_flag(g_blank_obj, LV_OBJ_FLAG_CLICKABLE);
  }
  Serial.println("[ui] dark: backlight off, panel blanked");
}

// Brings the real page up to date and onto the panel (lv_refr_now returns once the frame is
// scanned out), so the caller can then raise the backlight on it.
void unblank_panel(uint32_t now) {
  if (g_blank_obj != nullptr) {
    lv_obj_delete(g_blank_obj);
    g_blank_obj = nullptr;
  }
  refresh_clock();
  refresh_status_line();
  ui_set_offline(!net_mqtt_connected());
  ui_render_now(now);
  lv_refr_now(nullptr);
  Serial.println("[ui] waking: page drawn, panel unblanked");
}

// The add-on's dimmode is the ceiling (dim level while sleeping, active level while awake);
// the light sensor sets the level under it, and without one the ceiling is the level. A woken screen stays readable,
// and so does the setup screen. The panel lights at the readable floor at boot (Brightness::start_duty) and eases from there.
void update_backlight(uint32_t now) {
  static bool started = false;
  static uint32_t last = 0;
  if (!started) {
    started = true;
    last = now - 20;  // the first pass is one tick, not the whole boot
  }
  if (now - last < 20) return;
  const float dt = (now - last) / 1000.f;
  last = now;
  const bool screensaver = g_state.page() == "screensaver";
  const Dimmode& d = g_state.dimmode();
  const bool awake = g_setup_mode || g_wifi_only || static_cast<int32_t>(g_awake_until - now) > 0;
  // Sleeping = the screensaver, or (with the screensaver disabled) any page left alone past the timeout.
  // A held voice reply (instructions being followed) counts as in use: the awake ceiling, and in a dark room
  // the readable floor rather than off.
  const bool held = g_ui_active && voice_ui_holds_screen(now);
  const bool sleeping = (screensaver || !awake) && !held;
  // A voice turn wakes the panel only to its readable floor: the sleeping ceiling, kept readable.
  const bool voice_wake = g_ui_active && voice_ui_wants_screen(now);
  std::optional<float> lux = light_sensor_lux();  // empty without a working sensor
  if (static_cast<int32_t>(g_fake_dark_until - now) > 0) lux = 0.f;
  const uint8_t duty =
      g_brightness.update(lux, sleeping ? d.dim_pct : d.active_pct, sleeping, awake || voice_wake, dt);
  // Only the panel UI blanks: the setup screen never goes below the readable floor anyway.
  const PanelBlank::Step step = g_blank.on_duty(duty, g_brightness.is_dark(), g_ui_active);
  if (step == PanelBlank::Step::Unblank) unblank_panel(now);  // the page first, then the light
  backlight_set_duty(duty);
  if (step == PanelBlank::Step::Blank) blank_panel();
}

void handle_tap() {
  WebServer& web = portal_server();
  if (!portal_guard(true)) return;
  const long x = web.arg("x").toInt(), y = web.arg("y").toInt();
  long ms = web.hasArg("ms") ? web.arg("ms").toInt() : 120;
  if (x < 0 || x >= kDisplayWidth || y < 0 || y >= kDisplayHeight || ms < 30 || ms > 5000) {
    const String msg = "x 0-" + String(kDisplayWidth - 1) + ", y 0-" + String(kDisplayHeight - 1) + ", ms 30-5000";
    web.send(400, "text/plain", msg);
    return;
  }
  g_fake_x = static_cast<int16_t>(x);
  g_fake_y = static_cast<int16_t>(y);
  g_fake_until = millis() + static_cast<uint32_t>(ms);
  web.send(200, "text/plain", "ok");
}

void handle_dark() {
  WebServer& web = portal_server();
  if (!portal_guard(true)) return;
  const long s = web.hasArg("s") ? web.arg("s").toInt() : 60;
  if (s < 0 || s > 3600) {
    web.send(400, "text/plain", "s 0-3600 (0 ends it)");
    return;
  }
  g_fake_dark_until = millis() + static_cast<uint32_t>(s) * 1000u;
  web.send(200, "text/plain", "ok");
}

void handle_touch_debug() {
  if (!portal_guard(false)) return;
  portal_server().send(200, "text/plain", touch_debug_text());
}

void on_voice_message(std::string_view m) {
  g_voice.apply(m, millis());
  if (g_voice.incompatible()) {
    Serial.printf("[voice] the server speaks protocol %d.x; this firmware speaks %d.x: update the screen\n",
                  g_voice.server_major(), kVoiceProtoMajor);
    voice_halt("Voice server needs a newer screen firmware");
  }
}
void on_voice_link(bool up) {
  Serial.printf("[voice] link %s\n", up ? "up" : "down");
  g_voice.set_link(up, millis());
}
void send_voice(const std::string& m) {
  Serial.printf("[voice] -> %s\n", m.c_str());
  voice_send(m);
}

// A ring wakes the screen like a tap would (a dark room's backlight comes up to the readable floor), for as
// long as the doorbell page stays up.
void doorbell_wake(uint32_t now) {
  if (g_state.page() != "cardDoorbell" || g_state.view() == g_doorbell_view) return;
  g_doorbell_view = g_state.view();
  const uint32_t t = g_state.doorbell().timeout_s > 0 ? g_state.doorbell().timeout_s : 30;
  g_awake_until = now + t * 1000u;
  g_frames = 0;
  Serial.println("[doorbell] ring: screen awake");
}

// Draws the newest camera frame on the doorbell page and acks it, so the add-on sends the next.
void doorbell_frames() {
  if (!net_take_frame(&g_frame_buf)) return;
  Frame f;
  if (!parse_frame(g_frame_buf, &f)) {
    Serial.printf("[doorbell] dropped a frame that is not <seq>\\n<JPEG> (%u bytes)\n", static_cast<unsigned>(g_frame_buf.size()));
    return;
  }
  const uint32_t t0 = millis();
  if (!ui_doorbell_frame(reinterpret_cast<const uint8_t*>(f.jpeg.data()), f.jpeg.size())) return;
  if (g_frames++ % 25 == 0) {
    Serial.printf("[doorbell] frame %lu: %u bytes, decoded in %lu ms\n", static_cast<unsigned long>(f.seq),
                  static_cast<unsigned>(f.jpeg.size()), static_cast<unsigned long>(millis() - t0));
  }
  net_publish_event(ev_frame_ack(f.seq));  // not logged: one per frame
}

void on_payload(std::string_view payload) {
  const Command c = parse_command(payload);
  if (c.kind == CmdKind::PageType && !c.fields.empty()) Serial.printf("[ui] <- pageType %s\n", c.fields[0].c_str());
  g_handshake.on_command(c, millis());
  if (c.kind == CmdKind::Time && !c.fields.empty()) g_clock.on_addon_time(c.fields[0], millis());
  g_state.apply(c);
  if (c.kind == CmdKind::Timeout && g_state.has_timeout()) g_sleep.set_timeout_s(g_state.timeout_s());
}

// BOOT held at power-on for 3 s wipes the settings.
#if defined(NS_BOARD_WAVESHARE_7B) || defined(NS_BOARD_CROWPANEL_7)
// On the 7B, GPIO 0 (BOOT) is also the panel's G3 data line, and on the CrowPanel 7.0 its pixel
// clock, so it can only be read before display_init() takes it over: the hold is timed with the
// screen still dark, and the result is shown once the panel is up.
bool g_boot_wipe = false;

void check_boot_hold_early() {
  pinMode(kBootPin, INPUT_PULLUP);
  if (digitalRead(kBootPin) != LOW) return;
  Serial.println("[boot] BOOT held: keep holding for 3 s to erase the settings");
  const uint32_t start = millis();
  while (millis() - start < kWipeHoldMs) {
    if (digitalRead(kBootPin) != LOW) return;
    delay(20);
  }
  g_boot_wipe = true;
}

void check_boot_wipe() {
  if (!g_boot_wipe) return;
  config_wipe();
  show_message("Settings erased. Restarting...");
  backlight_set_duty(g_brightness.start_duty());
  delay(1000);
  ESP.restart();
}
#else
void check_boot_wipe() {
  pinMode(kBootPin, INPUT_PULLUP);
  if (digitalRead(kBootPin) != LOW) return;
  show_message("Keep holding BOOT to reset settings...");
  backlight_set_duty(g_brightness.start_duty());
  const uint32_t start = millis();
  while (millis() - start < kWipeHoldMs) {
    if (digitalRead(kBootPin) != LOW) return;
    delay(20);
  }
  config_wipe();
  show_message("Settings erased. Restarting...");
  delay(1000);
  ESP.restart();
}
#endif

}  // namespace

void setup() {
  Serial.begin(115200);
  delay(200);
  uint8_t mac[6];
  esp_read_mac(mac, ESP_MAC_WIFI_STA);
  Serial.printf("\n[boot] nightstand-screen %s (%s) mac %02X:%02X:%02X:%02X:%02X:%02X, reset %s\n",
                NS_FIRMWARE_VERSION, kBoardName, mac[0], mac[1], mac[2], mac[3], mac[4], mac[5],
                ota_reset_reason_name());
  if (!crash_note().empty()) Serial.printf("[boot] task watchdog fired with %s\n", crash_note().c_str());
  // Before anything that could hang (I2C, touch, the panel, Wi-Fi): an image on trial gets its 5-minute rollback
  // deadline now, and a hang anywhere from here on trips the task watchdog (the restart rolls a trial image back).
  // 921b7f2 on the lab wall CrowPanel (2026-12-15) sat dead after its OTA with neither armed.
  ota_rollback_begin();
  loop_wdt_begin();

#if defined(NS_BOARD_WAVESHARE_7B)
  // The backlight, panel power and touch reset sit on the IO expander, on this same bus.
  Wire.begin(kSensorI2cSda, kSensorI2cScl, kSensorI2cHz);
  Wire.setTimeOut(10);
  backlight_init();
#else
  backlight_init();
  Wire.begin(kSensorI2cSda, kSensorI2cScl, kSensorI2cHz);
  Wire.setTimeOut(10);  // an empty or floating bus must not stall boot
#endif
  i2c_scan();
  if (g_lux_present) {
    light_sensor_begin();
    g_brightness.await_first_lux();  // hold the start level until it reads (or 5 s)
  }
  touch_init();
#if defined(NS_BOARD_WAVESHARE_7B) || defined(NS_BOARD_CROWPANEL_7)
  check_boot_hold_early();
#endif
  if (display_init()) {
    lv_indev_t* indev = lv_indev_create();
    lv_indev_set_type(indev, LV_INDEV_TYPE_POINTER);
    lv_indev_set_read_cb(indev, touch_indev_cb);
  }
  check_boot_wipe();

  if (!config_load(g_cfg)) {
    g_setup_mode = true;
    portal_begin_setup();
    show_portal_screen();
  } else if (!config_complete(g_cfg)) {
    g_wifi_only = true;
    Serial.println("[boot] Wi-Fi only: finish setup on the LAN settings page");
    net_begin(g_cfg, nullptr);  // no MQTT host: Wi-Fi and SNTP only
    portal_begin_sta(g_cfg);
    ota_web_setup(portal_server());
    show_finish_screen("");
  } else {
    Serial.printf("[boot] panel %s\n", g_cfg.panel.c_str());
    net_set_lux_sensor_present(g_lux_present);
    net_begin(g_cfg, on_payload);
    portal_begin_sta(g_cfg);
    ota_web_setup(portal_server());
    portal_server().on("/tap", HTTP_POST, handle_tap);
    portal_server().on("/touch", HTTP_GET, handle_touch_debug);
    portal_server().on("/dark", HTTP_POST, handle_dark);
    ui_init(&g_state, send_event);
    voice_begin(g_cfg, NS_FIRMWARE_VERSION);
    if (voice_enabled()) voice_ui_init(&g_voice, send_voice, g_cfg.voice_tile == "mute");
    g_ui_active = true;
  }
  lv_timer_handler();
  delay(400);  // let the first frame land before lighting the panel
  backlight_set_duty(g_brightness.start_duty());  // dim, never the ceiling: a restart must not light up a dark room
}

void loop() {
  portal_loop();
  if (ota_in_progress()) {
    delay(5);  // let core 1's idle task run: it is watched (board/loop_wdt.h)
    return;
  }
  if (g_setup_mode) {
    light_sensor_loop(millis());
    update_backlight(millis());
  } else if (g_wifi_only) {
    net_loop();
    ota_rollback_check(ota_image_healthy(g_cfg, net_wifi_connected(), net_mqtt_connected()));
    static std::string shown_ip;
    const std::string ip = net_wifi_connected() ? net_ip() : std::string();
    if (ip != shown_ip) {
      shown_ip = ip;
      if (!ip.empty()) Serial.printf("[boot] finish setup at http://%s/\n", ip.c_str());
      show_finish_screen(ip);
    }
    light_sensor_loop(millis());
    update_backlight(millis());
  } else {
    net_loop();
    voice_loop(on_voice_message, on_voice_link);
    const uint32_t now = millis();
    if (net_mqtt_connected()) {
      const uint32_t session = net_session();
      if (session != g_seen_session) {
        // A new MQTT session: announce until the add-on draws a page, since after a broker
        // restart it may not have resubscribed yet.
        g_seen_session = session;
        g_handshake.restart();
      }
      if (g_handshake.should_send_startup(now)) {
        DeviceInfo device;
        device.firmware = NS_FIRMWARE_VERSION;
        device.width = kDisplayWidth;
        device.height = kDisplayHeight;
        device.board = kBoardName;
        device.reset = ota_reset_reason_name();
        device.lux = g_lux_present;
        device.voice = voice_enabled();
        net_publish_event(ev_startup(device));
      }
    }
    ota_rollback_check(ota_image_healthy(g_cfg, net_wifi_connected(), net_mqtt_connected(), voice_enabled(),
                                         voice_link_up()));

    doorbell_wake(now);
    if (g_state.page() != g_sleep_page) {
      g_sleep_page = g_state.page();
      g_sleep.on_page(g_sleep_page, now);
      // Internal RAM on every page change: building a page is where it ran out (voice_dev, 2026-12-15).
      Serial.printf("[mem] page %s: internal %u free (lowest %u), largest %u; psram %u free\n",
                    g_sleep_page.c_str(), static_cast<unsigned>(heap_caps_get_free_size(MALLOC_CAP_INTERNAL)),
                    static_cast<unsigned>(heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL)),
                    static_cast<unsigned>(heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL)),
                    static_cast<unsigned>(heap_caps_get_free_size(MALLOC_CAP_SPIRAM)));
    }
    if (g_sleep.due(now)) send_event(ev_sleep_reached(g_state.card_page()));

    static uint32_t last_refresh = 0;
    if (now - last_refresh > 1000) {
      last_refresh = now;
      refresh_clock();
      if (!g_blank.blanked()) {  // no redraws behind the black; unblank_panel() catches up
        refresh_status_line();
        ui_set_offline(!net_mqtt_connected());
      }
    }
    if (light_sensor_loop(now)) net_publish_lux(*light_sensor_lux());
    update_backlight(now);
    net_report_backlight(backlight_duty());
    if (!g_blank.blanked()) {
      ui_render(now);
      doorbell_frames();
      voice_ui_render(now);
    }
  }
  const uint32_t t0 = millis();
  lv_timer_handler();
  const uint32_t lv_ms = millis() - t0;
  // Loop health, logged every 5 min: iterations, the slowest LVGL pass, and memory. Internal RAM is the one that
  // runs out (Wi-Fi, lwIP and TLS need it): free now, the lowest it has been since boot, and the largest block.
  static uint32_t loops = 0, worst = 0, last_perf = 0;
  ++loops;
  if (lv_ms > worst) worst = lv_ms;
  if (millis() - last_perf > 300000) {
    Serial.printf("[perf] %lu loops/5min, slowest lv pass %lu ms, free psram %u, internal %u free (lowest %u), "
                  "largest %u\n",
                  static_cast<unsigned long>(loops), static_cast<unsigned long>(worst),
                  static_cast<unsigned>(ESP.getFreePsram()),
                  static_cast<unsigned>(heap_caps_get_free_size(MALLOC_CAP_INTERNAL)),
                  static_cast<unsigned>(heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL)),
                  static_cast<unsigned>(heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL)));
    loops = worst = 0;
    last_perf = millis();
  }
  delay(5);
}
