// Copyright (c) 2026 TaskTask LLC
// SPDX-License-Identifier: MIT
#include <Arduino.h>
#include <Wire.h>
#include <esp_heap_caps.h>
#include <esp_log.h>
#include <esp_mac.h>
#include <lvgl.h>

#include <ctime>
#include <new>

#include "board/backlight.h"
#include "board/card_seal.h"
#include "board/config_store.h"
#include "board/crash_note.h"
#include "board/device_id.h"
#include "board/display.h"
#include "board/light_sensor.h"
#include "board/loop_wdt.h"
#include "board/net.h"
#include "board/pair_link.h"
#include "board/ota.h"
#include "board/portal.h"
#include "board/restart.h"
#include "board/sd_card.h"
#include "board/touch_gt911.h"
#include "board/voice_link.h"
#include "core/brightness.h"
#include "core/clock_source.h"
#include "core/doorbell.h"
#include "core/greeting.h"
#include "core/interaction.h"
#include "core/p2.h"
#include "core/page_model.h"
#include "core/pairing.h"
#include "core/panel_blank.h"
#include "core/protocol.h"
#include "core/screen.h"
#include "core/voice_state.h"
#include "ui/greeting.h"
#include "ui/theme.h"
#include "ui/timer_screens.h"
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
// Wi-Fi and the admin password are set but there is nothing to run the panel from yet (no MQTT, not paired): the
// board joins Wi-Fi, finds Homespeak and pairs with it (core/pairing.h), and serves the LAN settings page.
bool g_pairing = false;
// A build without pairing (NS_NO_PAIRING) and no MQTT yet: Wi-Fi only, "finish setup" on the LAN page.
bool g_wifi_only = false;
// A paired screen whose server presents another certificate, or refuses its token (check_pairing_stopped): the
// panel stops and offers to pair again.
bool g_cert_changed = false;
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

// The greeting when the room comes alive (core/greeting.h): cued by a waking tap or a light step.
Greeter g_greeter;

// Voice assistant (optional): what the overlay shows, fed by board/voice_link.
VoiceState g_voice;
// Screen protocol 2 on the voice link (core/p2.h), when the voice link is configured. In PSRAM, with its buffers.
P2Session* g_p2 = nullptr;
// The SD card photo cache (board/sd_card.h): the Sunton 4.3" and the Waveshare 7B, and only with protocol 2.
CardCache g_card_cache;
uint8_t* g_card_buf = nullptr;  // CardCache::kMaxItemBytes in PSRAM, on the first photo from the card
struct CardFrame {
  bool due = false;
  uint32_t seq = 0;
  CardId id;
  uint32_t since = 0;
  size_t jpeg_len = 0;  // opened in g_card_buf, waiting for the photo page (0: not read yet)
} g_card_frame;

// A synthetic touch from POST /tap (admin auth), for testing the panel from the bench.
uint32_t g_fake_until = 0;
int16_t g_fake_x = 0, g_fake_y = 0;
// POST /dark (admin auth): the backlight sees a dark room until then, for testing the dark blank.
uint32_t g_fake_dark_until = 0;
uint32_t g_touch_test_until = 0;  // POST /touch-test: the touch test is on until then
bool g_touch_test_down = false;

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

bool p2_active() { return g_p2 != nullptr && g_p2->active(); }

void send_event(const std::string& ev) {
  Serial.printf("[ui] -> %s\n", ev.c_str());
  if (p2_active() && g_p2->send_event(ev)) return;  // dropped while the link is down
  net_publish_event(ev);  // dropped while MQTT is down
}

// The link the screen is driven over: the voice link on protocol 2, else MQTT.
// A screen with no MQTT (paired, or NS_P2_ONLY) has only the voice link, before its first page too.
bool screen_link_up() {
  if (p2_active() || !kHasMqtt || g_cfg.mqtt_host.empty()) return voice_link_up();
  return net_mqtt_connected();
}

// A screen with no MQTT to fall back to (paired, or an NS_P2_ONLY build) shows its offline page once the link has
// been down 10 s after a page was drawn: the last page dimmed, "Homespeak unreachable". It keeps reconnecting.
bool offline_banner(uint32_t now) {
  static uint32_t down_since = 0;
  if (kHasMqtt && !g_cfg.mqtt_host.empty()) return false;
  if (voice_link_up() || !g_state.ready()) {
    down_since = 0;
    return false;
  }
  if (down_since == 0) down_since = now | 1;
  return now - down_since >= 10000;
}

DeviceInfo device_info() {
  DeviceInfo device;
  device.firmware = NS_FIRMWARE_VERSION;
  device.width = kDisplayWidth;
  device.height = kDisplayHeight;
  device.board = kBoardName;
  device.reset = ota_boot_reset();
  device.lux = g_lux_present;
  device.voice = voice_enabled();
  device.p2 = g_p2 != nullptr;
  device.cache = kHasSdCard && g_p2 != nullptr;
  return device;
}

void log_memory(const char* what) {
  Serial.printf("[mem] %s: internal %u free (lowest %u), largest %u; psram %u free\n", what,
                static_cast<unsigned>(heap_caps_get_free_size(MALLOC_CAP_INTERNAL)),
                static_cast<unsigned>(heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL)),
                static_cast<unsigned>(heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL)),
                static_cast<unsigned>(heap_caps_get_free_size(MALLOC_CAP_SPIRAM)));
}

void* psram_alloc(size_t n) { return heap_caps_malloc(n, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT); }
void psram_free(void* p) { heap_caps_free(p); }
void p2_send(const std::string& m) { voice_send_binary(m); }
void p2_log(const char* line) { Serial.println(line); }

void on_p2_message(const uint8_t* p, size_t n) {
  const uint8_t r = g_p2->on_message(p, n, millis());
  if (r & P2Session::kActivated) {
    const LayoutCache& c = g_p2->cache();
    Serial.printf("[p2] on: layouts cached %u (%u bytes)\n", static_cast<unsigned>(c.count()),
                  static_cast<unsigned>(c.bytes()));
    log_memory("p2 on");
  }
  if ((r & P2Session::kTimeoutChanged) && g_state.has_timeout()) g_sleep.set_timeout_s(g_state.timeout_s());
  if (r & P2Session::kReleased) g_handshake.restart();  // announce on MQTT: 1.0 takes the screen back
  if (r & P2Session::kCardFrame) {
    // A newer one replaces one still waiting (that one was never drawn, so it is never acked).
    if (g_p2->take_card_frame(&g_card_frame.seq, &g_card_frame.id)) {
      g_card_frame.due = true;
      g_card_frame.since = millis();
      g_card_frame.jpeg_len = 0;
    }
  }
}

uint32_t awake_ms() {
  const uint32_t t = g_state.has_timeout() && g_state.timeout_s() > 0 ? g_state.timeout_s() : kDefaultAwakeS;
  return t * 1000u;
}

void touch_indev_cb(lv_indev_t*, lv_indev_data_t* data) {
  int16_t x = 0, y = 0;
  bool pressed = touch_read(&x, &y);
  // The touch test: each press going down is marked on screen and goes no further (the page never sees it).
  const bool testing = g_ui_active && static_cast<int32_t>(g_touch_test_until - millis()) > 0;
  if (testing != ui_touch_test_on()) ui_touch_test(testing);
  if (testing) {
    if (pressed && !g_touch_test_down) ui_touch_test_mark(x, y);
    g_touch_test_down = pressed;
    if (pressed) {
      g_sleep.on_touch(millis());
      g_awake_until = millis() + awake_ms();
    }
    data->point.x = x;
    data->point.y = y;
    data->state = LV_INDEV_STATE_RELEASED;
    return;
  }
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
    // The photo page is a screensaver too: a tap leaves it (bExit) and is not delivered to it; a swipe across it
    // asks for the next or the previous photo and stays on it.
    const TouchMode mode = covered                             ? TouchMode::Page
                           : g_state.page() == "cardPhoto"     ? TouchMode::Photo
                           : g_state.page() == "screensaver"   ? TouchMode::Screensaver
                                                               : TouchMode::Page;
    // Wake-only is decided by the backlight when the finger goes down, not by idle time.
    const bool deliver = g_gate.sample(pressed, x, y, backlight_duty(), g_brightness.readable_duty(), mode, &act);
    if (pressed) {
      g_sleep.on_touch(now);
      g_awake_until = now + awake_ms();
    }
    if (act == TouchAction::Wake) {
      Serial.println("[ui] tap woke the screen (swallowed)");
      g_greeter.on_tap(now);
    } else if (act == TouchAction::ExitScreensaver) {
      send_event(ev_button("screensaver", "bExit", "1"));
      g_greeter.on_tap(now);
    } else if (act == TouchAction::SwipeNext || act == TouchAction::SwipePrev) {
      const bool next = act == TouchAction::SwipeNext;
      Serial.printf("[photo] swipe %s\n", next ? "next" : "prev");
      send_event(ev_button("screensaver", "swipe", next ? "next" : "prev"));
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

// The firmware's own screens (ui/system_screens.cpp), drawn at once: they are shown from setup() and its waits.
void show_message(const char* title, const char* detail = "") {
  ui_show_message(title, detail);
  lv_timer_handler();
}

void show_portal_screen() {
  ui_show_setup_portal(portal_ap_ssid().c_str(), portal_ap_pass().c_str(), NS_FIRMWARE_VERSION);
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

// The boot screen's stages (shown until the add-on draws a page).
void refresh_boot_status() {
  BootStatus b;
  b.version = NS_FIRMWARE_VERSION;
  b.board = kBoardName;
  b.wifi_ssid = g_cfg.wifi_ssid;
  b.wifi = net_wifi_connected();
  b.ip = b.wifi ? net_ip() : std::string();
  if (g_cfg.mqtt_host.empty() || !kHasMqtt) {
    // No MQTT (a paired screen, or NS_P2_ONLY): the server stage is the Homespeak link itself.
    b.homespeak = true;
    b.id = device_id();
    b.mqtt = voice_link_up();
    b.voice = -1;
  } else {
    b.panel = g_cfg.panel;
    b.mqtt = net_mqtt_connected();
    b.voice = !voice_enabled() ? -1 : (voice_link_up() ? 1 : 0);
  }
  ui_set_boot_status(b);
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
  refresh_boot_status();
  ui_set_offline(!screen_link_up(), offline_banner(now));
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
  const bool awake = g_setup_mode || g_pairing || g_wifi_only || g_cert_changed || static_cast<int32_t>(g_awake_until - now) > 0;
  // Sleeping = the screensaver, or (with the screensaver disabled) any page left alone past the timeout.
  // A held voice reply (instructions being followed) counts as in use: the awake ceiling, and in a dark room
  // the readable floor rather than off.
  const bool held = g_ui_active && voice_ui_holds_screen(now);
  // The photo page is meant to be seen: the awake ceiling, not the sleep one (the dark-room rule still applies).
  const bool photo = g_state.page() == "cardPhoto";
  const bool sleeping = (screensaver || (!awake && !photo)) && !held;
  // A voice turn wakes the panel only to its readable floor: the sleeping ceiling, kept readable.
  const bool voice_wake = g_ui_active && voice_ui_wants_screen(now);
  std::optional<float> lux = light_sensor_lux();  // empty without a working sensor
  if (static_cast<int32_t>(g_fake_dark_until - now) > 0) lux = 0.f;
  const uint8_t duty =
      g_brightness.update(lux, sleeping ? d.dim_pct : d.active_pct, sleeping, awake || voice_wake, dt);
  // Only the panel UI blanks: the setup screen never goes below the readable floor anyway.
  if (g_ui_active) voice_ui_set_dark(g_brightness.is_dark());  // another device's ring then waits as a chip
  const PanelBlank::Step step = g_blank.on_duty(duty, g_brightness.is_dark(), g_ui_active);
  if (step == PanelBlank::Step::Unblank) unblank_panel(now);  // the page first, then the light
  backlight_set_duty(photo ? static_cast<uint8_t>(duty * ui_photo_dim(now) / 255) : duty);  // the photo's dip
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

// POST /touch-test?s=600: the touch test on screen for s seconds (0 ends it); see ui_touch_test.
void handle_touch_test() {
  WebServer& web = portal_server();
  if (!portal_guard(true)) return;
  const long s = web.hasArg("s") ? web.arg("s").toInt() : 600;
  if (s < 0 || s > 3600) {
    web.send(400, "text/plain", "s 0-3600 (0 ends it)");
    return;
  }
  g_touch_test_until = millis() + static_cast<uint32_t>(s) * 1000u;
  g_awake_until = millis() + static_cast<uint32_t>(s) * 1000u;
  web.send(200, "text/plain", s > 0 ? "touch test on" : "touch test off");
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

// The greeting (core/greeting.h): shown when a cue is pending, the panel is lit, and nothing else has the screen; taken
// down at once when something does.
void greeting_loop(uint32_t now) {
  const bool covered = voice_ui_wants_screen(now) || voice_ui_covers_screen() || timer_ui_covers() ||
                       g_state.page() == "cardDoorbell" || g_state.is_popup();
  if (covered) greeting_ui_hide();
  const bool free = !covered && !g_blank.blanked() && !g_brightness.is_dark();
  std::tm tm{};
  const DayPart part = g_greeter.poll(now, local_time(tm), free);
  if (part != DayPart::Night) {
    Serial.printf("[greet] %s\n", g_greeter.title(part).c_str());
    greeting_ui_show(g_greeter.title(part), g_greeter.line(), now, Greeter::kShowMs);
  }
  greeting_ui_render(now);
}

// An update from Homespeak waits for (and stops for) a voice turn and the doorbell: Homespeak holds it back too, but
// the screen sees the doorbell first.
bool update_busy() { return g_voice.turn_active() || g_state.page() == "cardDoorbell"; }

void on_voice_message(std::string_view m) {
  if (ota_pull_message(m, update_busy())) return;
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
  if (up) voice_send(ota_fw_state());  // after the hello (the link task sends it on connect)
  if (g_p2 != nullptr) g_p2->on_link(up, millis());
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
  Frame f;
  const uint8_t* p2_jpeg = nullptr;
  size_t p2_len = 0;
  if (g_p2 != nullptr && g_p2->take_frame(&f.seq, &p2_jpeg, &p2_len)) {
    f.jpeg = std::string_view(reinterpret_cast<const char*>(p2_jpeg), p2_len);  // in PSRAM, until the next message
  } else if (!net_take_frame(&g_frame_buf)) {
    return;
  } else if (p2_active()) {
    return;  // a 1.0 frame while protocol 2 drives the screen
  } else if (!parse_frame(g_frame_buf, &f)) {
    Serial.printf("[doorbell] dropped a frame that is not <seq>\\n<JPEG> (%u bytes)\n", static_cast<unsigned>(g_frame_buf.size()));
    return;
  }
  const uint32_t t0 = millis();
  if (g_state.page() == "cardPhoto") {
    // A photo: acked once it is on the panel (photo_acks), after its transition.
    if (ui_photo_frame(reinterpret_cast<const uint8_t*>(f.jpeg.data()), f.jpeg.size(), f.seq, millis())) {
      Serial.printf("[photo] %u bytes, decoded in %lu ms\n", static_cast<unsigned>(f.jpeg.size()),
                    static_cast<unsigned long>(millis() - t0));
    } else {
      Serial.println("[photo] a frame was not drawn (busy, or not a baseline JPEG)");
    }
    return;
  }
  if (!ui_doorbell_frame(reinterpret_cast<const uint8_t*>(f.jpeg.data()), f.jpeg.size())) return;
  if (g_frames++ % 25 == 0) {
    Serial.printf("[doorbell] frame %lu: %u bytes, decoded in %lu ms\n", static_cast<unsigned long>(f.seq),
                  static_cast<unsigned>(f.jpeg.size()), static_cast<unsigned long>(millis() - t0));
  }
  // Not logged: one per frame.
  if (!(p2_active() && g_p2->send_event(ev_frame_ack(f.seq)))) net_publish_event(ev_frame_ack(f.seq));
}

// A photo Homespeak asked to show from the card (frameFromCache): read, check, open and draw it like a live frame
// (acked by photo_acks once it is on the panel). Anything that stops it is a cacheMiss, and Homespeak sends the
// photo live instead. While the photo page is mid-transition the photo waits, up to kCardWaitMs.
void card_frames(uint32_t now) {
  constexpr uint32_t kCardWaitMs = 3000;
  if (!g_card_frame.due || g_p2 == nullptr) return;
  const auto miss = [](const char* why) {
    g_card_frame.due = false;
    g_card_frame.jpeg_len = 0;
    Serial.printf("[card] photo %lu not from the card (%s): asked for it live\n",
                  static_cast<unsigned long>(g_card_frame.seq), why);
    g_p2->send_card_miss(g_card_frame.seq, g_card_frame.id);
  };
  if (g_card_frame.jpeg_len == 0) {
    uint8_t key[32];
    if (!g_p2->card_key(key)) return miss("no key on this link");
    if (g_card_buf == nullptr) g_card_buf = static_cast<uint8_t*>(psram_alloc(CardCache::kMaxItemBytes));
    if (g_card_buf == nullptr) return miss("no memory");
    const uint32_t t0 = millis();
    size_t len = 0;
    if (!g_card_cache.read(g_card_frame.id, g_card_buf, CardCache::kMaxItemBytes, &len)) {
      if (sd_card_loop(&g_card_cache)) g_p2->card_changed();
      return miss("not readable");
    }
    const uint32_t t1 = millis();
    if (!card_open(key, g_card_buf, len, &g_card_frame.jpeg_len)) {
      g_card_frame.jpeg_len = 0;
      return miss("does not open with this key");
    }
    Serial.printf("[card] photo %lu: %u bytes read in %lu ms, opened in %lu ms\n",
                  static_cast<unsigned long>(g_card_frame.seq), static_cast<unsigned>(len),
                  static_cast<unsigned long>(t1 - t0), static_cast<unsigned long>(millis() - t1));
  }
  const uint32_t t2 = millis();
  if (g_state.page() == "cardPhoto" && ui_photo_frame(g_card_buf, g_card_frame.jpeg_len, g_card_frame.seq, now)) {
    g_card_frame.due = false;
    g_card_frame.jpeg_len = 0;
    Serial.printf("[photo] from the card, decoded in %lu ms\n", static_cast<unsigned long>(millis() - t2));
    return;
  }
  if (now - g_card_frame.since > kCardWaitMs) miss("the photo page could not take it");
}

// The photo now on the photo page: ack it so the server sends the next.
void photo_acks() {
  uint32_t seq = 0;
  if (!ui_photo_take_ack(&seq)) return;
  if (!(p2_active() && g_p2->send_event(ev_frame_ack(seq)))) net_publish_event(ev_frame_ack(seq));
}

void on_payload(std::string_view payload) {
  if (p2_active()) return;  // protocol 2 drives the screen: 1.0 (CustomSend) is ignored until it falls back
  const Command c = parse_command(payload);
  if (c.kind == CmdKind::PageType && !c.fields.empty()) Serial.printf("[ui] <- pageType %s\n", c.fields[0].c_str());
  g_handshake.on_command(c, millis());
  if (c.kind == CmdKind::Time && !c.fields.empty()) g_clock.on_addon_time(c.fields[0], millis());
  g_state.apply(c);
  if (c.kind == CmdKind::Timeout && g_state.has_timeout()) g_sleep.set_timeout_s(g_state.timeout_s());
}

// --- Pairing with Homespeak (docs/pairing.md) ---
// What the pairing screens show, redrawn when it changes.
struct PairView {
  PairPhase phase = PairPhase::Searching;
  std::string code, pin16, server, ip, problem;
  bool operator==(const PairView& o) const {
    return phase == o.phase && code == o.code && pin16 == o.pin16 && server == o.server && ip == o.ip &&
           problem == o.problem;
  }
};
PairView g_pair_view, g_pair_shown;
bool g_pair_drawn = false;
uint32_t g_pair_restart_at = 0;
std::string g_pair_title, g_pair_detail;  // the problem screen's text (g_pair_view.problem names which)

void pair_try_again() {
  Serial.println("[pair] trying again (tap)");
  g_pair_view.code.clear();
  g_pair_view.problem.clear();
  pair_retry();
}

void pair_problem(const char* id, const std::string& title, const std::string& detail) {
  pair_pause();
  g_pair_view.code.clear();
  g_pair_view.problem = id;
  g_pair_title = title;
  g_pair_detail = detail;
}

void on_pair_message(std::string_view m) {
  const PairMessage p = parse_pair_message(m);
  const PairServer server = pair_server();
  switch (p.kind) {
    case PairMessage::Kind::Code:
      Serial.printf("[pair] code %s, server pin %s: approve it on Homespeak's Devices page\n", p.code.c_str(),
                    p.pin.c_str());
      if (!server.sha256.empty() && !pin_matches(server.sha256, p.pin)) {
        // The pin Homespeak says it has isn't the certificate this link runs over: something is in between.
        pair_problem("pin", "The server's pin doesn't add up",
                     "The pair request named pin " + short_pin_display(p.pin) + ", but the link runs over " +
                         short_pin_display(server.sha256) + ". Not pairing.");
        break;
      }
      g_pair_view.code = p.code;
      g_pair_view.pin16 = p.pin;
      break;
    case PairMessage::Kind::Ok: {
      if (server.sha256.empty() || p.pin != server.sha256) {
        pair_problem("pin", "The server's pin doesn't add up",
                     "Homespeak approved this screen, but its pin isn't the certificate this link runs over. "
                     "Nothing was saved.");
        break;
      }
      if (p.screen.empty()) {
        pair_problem("noscreen", "Approved without a screen",
                     "Homespeak approved this device without its display slot, so there is nothing to show. "
                     "Remove it on the Devices page, then pair again with the display turned on.");
        break;
      }
      if (p.screen != device_id()) {
        // The screen always connects as its device ID (board/device_id.h): a token for another name can't work.
        pair_problem("otherid", "Approved under another ID",
                     "Homespeak approved this screen as \"" + p.screen + "\", but its device ID is " + device_id() +
                         " and can't be changed. Remove it on the Devices page and approve it again with that ID "
                         "(give it a friendly name there instead).");
        break;
      }
      PairedServer paired;
      paired.url = homespeak_url(server.host, server.port);
      paired.token = p.token;
      paired.pin = p.pin;
      paired.name = server.name;
      if (!paired_valid(paired)) {
        pair_problem("bad", "Pairing didn't finish", "Homespeak's answer was not usable. Nothing was saved.");
        break;
      }
      pair_pause();
      config_save_paired(paired);
      Serial.printf("[pair] paired as %s (device %s) with %s, pin %s; restarting\n", p.screen.c_str(),
                    p.device.c_str(), paired.url.c_str(), p.pin.c_str());
      g_pair_view.code.clear();
      g_pair_view.problem = "ok";
      g_pair_title = "Paired";
      g_pair_detail = "This screen (" + device_id() + ") is paired with " + server.name + ". Starting…";
      g_pair_restart_at = millis() + 2500;
      break;
    }
    case PairMessage::Kind::Rejected:
      Serial.println("[pair] rejected on the Devices page");
      pair_problem("rejected", "Pairing was turned down", "Someone rejected this request on Homespeak's Devices page.");
      break;
    case PairMessage::Kind::Expired:
      // Nobody approved it in 10 minutes: ask again with a new code, so a screen left waiting can still be approved
      // whenever someone gets to the Devices page. Only a rejection or a refusal waits for a tap.
      Serial.println("[pair] the request expired; asking again with a new code");
      g_pair_view.code.clear();
      pair_retry();
      break;
    case PairMessage::Kind::Refused:
      Serial.printf("[pair] refused: %s\n", p.reason.c_str());
      pair_problem("refused", "Homespeak refused the request", p.reason);
      break;
    case PairMessage::Kind::None:
      break;
  }
}

void pairing_begin() { pair_begin(g_cfg, pair_hello(NS_FIRMWARE_VERSION, device_id())); }

void pairing_loop() {
  pair_loop(on_pair_message);
  if (g_pair_restart_at != 0 && static_cast<int32_t>(millis() - g_pair_restart_at) >= 0) system_restart("paired");
  const PairPhase phase = pair_phase();
  g_pair_view.phase = phase;
  if (phase != PairPhase::Linked) g_pair_view.code.clear();  // the request ended with its link
  if (phase == PairPhase::BadPin && g_pair_view.problem.empty()) {
    const PairServer s = pair_server();
    pair_problem("badpin", "This isn't the server it claims to be",
                 "The server at " + s.host + " presented a certificate (pin " + short_pin_display(s.sha256) +
                     ") that isn't the one " + (s.typed ? std::string("the typed pin") : std::string("its advert")) +
                     " names. Not pairing.");
  }
  const PairServer server = pair_server();
  g_pair_view.server = phase == PairPhase::Searching ? std::string() : server.name;
  g_pair_view.ip = net_wifi_connected() ? net_ip() : std::string();
  if (g_pair_drawn && g_pair_view == g_pair_shown) return;
  g_pair_shown = g_pair_view;
  g_pair_drawn = true;
  if (!g_pair_view.problem.empty()) {
    const bool done = g_pair_view.problem == "ok";
    ui_show_pair_problem(g_pair_title, g_pair_detail, done ? "" : "Try again", done ? nullptr : pair_try_again,
                         NS_FIRMWARE_VERSION);
  } else if (!g_pair_view.code.empty()) {
    ui_show_pair_code(g_pair_view.code, short_pin_display(g_pair_view.pin16), server.name + " (" + server.host + ")",
                      device_id(), NS_FIRMWARE_VERSION);
  } else {
    ui_show_pair_search(g_pair_view.server, g_pair_view.ip, NS_FIRMWARE_VERSION);
  }
}

// A paired screen whose server now presents another certificate: it stops, says so, and pairs again only when told.
void pair_again() {
  Serial.println("[pair] forgetting the pairing (tap): pairing again");
  config_save_paired(PairedServer{});
  system_restart("pair again");
}
// Homespeak refused the token (revoked, or the device removed): pair again with the same server, keeping its pin,
// so the screen pairs only with the certificate it already trusted and it is one approval.
void pair_again_same_server() {
  Serial.println("[pair] token refused (tap): pairing again with the same server and pin");
  PairedServer keep = g_cfg.paired;
  keep.token.clear();
  config_save_paired(keep);
  system_restart("pair again");
}
bool check_pairing_stopped() {
  if (g_cert_changed) return true;
  if (link_plan(g_cfg) != LinkPlan::Paired) return false;
  const bool mismatch = voice_pin_mismatch();
  if (!mismatch && !voice_token_refused()) return false;
  g_cert_changed = true;
  g_ui_active = false;
  if (g_blank_obj != nullptr) {
    lv_obj_delete(g_blank_obj);
    g_blank_obj = nullptr;
  }
  if (!mismatch) {
    Serial.println("[pair] Homespeak refused this screen's token: it was removed or revoked; offering to pair again");
    ui_show_pair_problem("Removed from Homespeak",
                         "Homespeak no longer accepts this screen (" + device_id() + "): its token was revoked or "
                         "the device was removed on the Devices page. Pair again to get a new one: the screen pairs "
                         "only with the same server (pin " + short_pin_display(g_cfg.paired.pin) + ").",
                         "Pair again", pair_again_same_server, NS_FIRMWARE_VERSION);
    return true;
  }
  Serial.println("[pair] Homespeak's certificate changed: not connecting until this screen is paired again");
  ui_show_pair_problem("Homespeak's certificate changed",
                       "The server at " + g_cfg.paired.url + " no longer has the certificate this screen paired with "
                       "(pin " + short_pin_display(g_cfg.paired.pin) + "). It won't connect until it is paired again. "
                       "If you didn't replace Homespeak's certificate, check before pairing.",
                       "Pair again", pair_again, NS_FIRMWARE_VERSION);
  return true;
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
  show_message("Settings erased", "Restarting\u2026");
  backlight_set_duty(g_brightness.start_duty());
  delay(1000);
  system_restart("settings wiped");
}
#else
void check_boot_wipe() {
  pinMode(kBootPin, INPUT_PULLUP);
  if (digitalRead(kBootPin) != LOW) return;
  show_message("Keep holding BOOT", "for 3 s to erase the settings");
  backlight_set_duty(g_brightness.start_duty());
  const uint32_t start = millis();
  while (millis() - start < kWipeHoldMs) {
    if (digitalRead(kBootPin) != LOW) return;
    delay(20);
  }
  config_wipe();
  show_message("Settings erased", "Restarting\u2026");
  delay(1000);
  system_restart("settings wiped");
}
#endif

}  // namespace

void setup() {
  Serial.begin(115200);
  delay(200);
  // The Wi-Fi driver logs errors only. The framework's prebuilt linker script puts its info and warning format strings
  // (.rodata_wlog_info / _warning) in .flash.rodata_noload, which is not in the image, while the runtime log level
  // still lets it print them: it printed whatever sits at those addresses. With rodata in PSRAM that is the start of
  // the PSRAM heap, the panel's framebuffer, so every "I (...) wifi:" line was pixels until a zero byte; on 83e18f9
  // the 7B's layout put none in reach and the Wi-Fi task printed for a minute until the task watchdog fired, on every
  // boot (2026-12-20). Even when it ends, it holds the Wi-Fi task on the UART for as long as it prints.
  esp_log_level_set("wifi", ESP_LOG_ERROR);
  system_restart_init();
  // Before anything that could hang (I2C, touch, the panel, Wi-Fi): an image on trial gets its 5-minute rollback
  // deadline now, and a hang anywhere from here on trips the task watchdog (the restart rolls a trial image back).
  // 921b7f2 on the lab wall CrowPanel (2026-12-15) sat dead after its OTA with neither armed.
  ota_rollback_begin();
  loop_wdt_begin();
  uint8_t mac[6];
  esp_read_mac(mac, ESP_MAC_WIFI_STA);
  // The reset reason as the boot report has it (a deliberate restart's own name), plus the hardware's when that
  // restart did not end as a plain software reset.
  Serial.printf("\n[boot] nightstand-screen %s (%s) mac %02X:%02X:%02X:%02X:%02X:%02X, reset %s%s%s\n",
                NS_FIRMWARE_VERSION, kBoardName, mac[0], mac[1], mac[2], mac[3], mac[4], mac[5], ota_boot_reset(),
                *ota_boot_reset_hw() != '\0' ? " hw " : "", ota_boot_reset_hw());
  if (!crash_note().empty()) Serial.printf("[boot] task watchdog fired with %s\n", crash_note().c_str());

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

  const bool configured = config_load(g_cfg);
  g_greeter.set_enabled(g_cfg.greeting);
  Serial.printf("[greet] %s\n", g_cfg.greeting ? "on" : "off (the settings page turns it on)");
  if (!configured) {
    g_setup_mode = true;
    portal_begin_setup();
    show_portal_screen();
  } else if (!plan_runs_panel(g_cfg) && !kHasPairing) {
    g_wifi_only = true;  // a build without pairing (NS_NO_PAIRING): as before pairing existed
    Serial.println("[boot] Wi-Fi only: finish setup on the LAN settings page");
    net_begin(g_cfg, nullptr);  // no MQTT host: Wi-Fi and SNTP only
    portal_begin_sta(g_cfg);
    ota_web_setup(portal_server());
    ui_show_finish_setup(g_cfg.wifi_ssid, "", NS_FIRMWARE_VERSION);
  } else if (!plan_runs_panel(g_cfg)) {
    g_pairing = true;
    Serial.println("[boot] not paired: looking for Homespeak to pair with (or finish setup on the LAN settings page)");
    net_begin(g_cfg, nullptr);  // no MQTT host: Wi-Fi and SNTP only
    portal_begin_sta(g_cfg);
    ota_web_setup(portal_server());
    portal_server().on("/tap", HTTP_POST, handle_tap);  // "Try again" from the bench
    if constexpr (kHasPairing) {
      pairing_begin();
      pairing_loop();
    }
  } else {
    if (link_plan(g_cfg) == LinkPlan::Paired) {
      Serial.printf("[boot] paired: %s on %s\n", device_id().c_str(), g_cfg.paired.url.c_str());
    } else {
      Serial.printf("[boot] %s, panel %s\n", device_id().c_str(), g_cfg.panel.c_str());
    }
    net_set_lux_sensor_present(g_lux_present);
    net_begin(g_cfg, on_payload);
    portal_begin_sta(g_cfg);
    ota_web_setup(portal_server());
    portal_server().on("/tap", HTTP_POST, handle_tap);
    portal_server().on("/touch", HTTP_GET, handle_touch_debug);
    portal_server().on("/dark", HTTP_POST, handle_dark);
    portal_server().on("/touch-test", HTTP_POST, handle_touch_test);
    ui_init(&g_state, send_event);
    refresh_boot_status();  // the boot screen's version and first stage, before the first frame
    // Protocol 2 needs the voice link; its session and buffers live in PSRAM.
    if (voice_link_settings(g_cfg)) {
      p2::set_allocator(p2::Allocator{psram_alloc, psram_free});
      void* mem = psram_alloc(sizeof(P2Session));
      if (mem != nullptr) {
        g_p2 = new (mem) P2Session(&g_state, p2_send, p2_log);
        g_p2->set_clock(&g_clock);
        g_p2->set_greeter(&g_greeter);
      }
    }
    voice_begin(g_cfg, NS_FIRMWARE_VERSION, g_p2 != nullptr);
    if (!voice_enabled() && g_p2 != nullptr) {  // bad voice settings: no link, so no protocol 2
      g_p2->~P2Session();
      psram_free(g_p2);
      g_p2 = nullptr;
    }
    if (g_p2 != nullptr && kHasSdCard) {
      g_p2->set_card(&g_card_cache);
      sd_card_begin();  // its own task: a card that is missing or slow never holds up the panel or the link
    }
    if (g_p2 != nullptr) g_p2->set_device(device_info());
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
      ui_show_finish_setup(g_cfg.wifi_ssid, ip, NS_FIRMWARE_VERSION);
    }
    light_sensor_loop(millis());
    update_backlight(millis());
  } else if (g_pairing) {
    net_loop();
    ota_rollback_check(ota_image_healthy(g_cfg, net_wifi_connected(), net_mqtt_connected()));
    static std::string shown_ip;
    const std::string ip = net_wifi_connected() ? net_ip() : std::string();
    if (ip != shown_ip) {
      shown_ip = ip;
      if (!ip.empty()) Serial.printf("[boot] settings page at http://%s/\n", ip.c_str());
    }
    if constexpr (kHasPairing) pairing_loop();
    light_sensor_loop(millis());
    update_backlight(millis());
  } else if (check_pairing_stopped()) {
    net_loop();
    ota_rollback_check(net_wifi_connected());  // the server changed, not this image: rolling back wouldn't help
    light_sensor_loop(millis());
    update_backlight(millis());
  } else {
    net_loop();
    voice_loop(on_voice_message, on_voice_link);
    ota_pull_loop(update_busy());
    const uint32_t now = millis();
    if (g_p2 != nullptr) {
      voice_poll_binary(on_p2_message);
      g_p2->loop(now);
      if (sd_card_loop(&g_card_cache)) g_p2->card_changed();
      // Card downloads wait while voice or the doorbell has the screen (their acks are held back).
      g_p2->set_card_busy(voice_ui_wants_screen(now) || voice_ui_covers_screen() || g_state.page() == "cardDoorbell");
      if (g_p2->take_fallback(now)) g_handshake.restart();  // announce on MQTT: 1.0 takes the screen back
    }
    if (net_mqtt_connected() && !p2_active()) {
      const uint32_t session = net_session();
      if (session != g_seen_session) {
        // A new MQTT session: announce until the add-on draws a page, since after a broker
        // restart it may not have resubscribed yet.
        g_seen_session = session;
        g_handshake.restart();
      }
      if (g_handshake.should_send_startup(now)) net_publish_event(ev_startup(device_info()));
    }
    ota_rollback_check(ota_image_healthy(g_cfg, net_wifi_connected(), net_mqtt_connected(), voice_enabled(),
                                         voice_link_up()));

    doorbell_wake(now);
    if (g_state.page() != g_sleep_page) {
      g_sleep_page = g_state.page();
      g_sleep.on_page(g_sleep_page, now);
      // Internal RAM on every page change: building a page is where it ran out (voice_dev, 2026-12-15).
      const std::string what = "page " + g_sleep_page + (p2_active() ? " (p2)" : "");
      log_memory(what.c_str());
    }
    if (g_sleep.due(now)) send_event(ev_sleep_reached(g_state.card_page()));

    static uint32_t last_refresh = 0;
    if (now - last_refresh > 1000) {
      last_refresh = now;
      refresh_clock();
      if (!g_blank.blanked()) {  // no redraws behind the black; unblank_panel() catches up
        refresh_boot_status();
        ui_set_offline(!screen_link_up(), offline_banner(now));
      }
    }
    if (light_sensor_loop(now)) {
      net_publish_lux(*light_sensor_lux());
      if (g_greeter.on_lux(*light_sensor_lux(), now)) Serial.printf("[greet] the room lit up (%.1f lx)\n", *light_sensor_lux());
    }
    update_backlight(now);
    net_report_backlight(backlight_duty());
    if (!g_blank.blanked()) {
      ui_photo_hold(voice_ui_covers_screen());
      ui_render(now);
      doorbell_frames();
      card_frames(now);
      photo_acks();
      voice_ui_render(now);
      greeting_loop(now);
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
