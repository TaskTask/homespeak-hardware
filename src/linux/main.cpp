// Copyright (c) 2026 TaskTask LLC
// SPDX-License-Identifier: MIT
// The screen firmware's UI and protocol code as a Linux program: the Raspberry Pi screen (docs/linux.md). The same
// src/core and src/ui as the boards, on the Pi's HDMI panel (linux/display.h), with a Linux board layer: the link to
// Homespeak over OpenSSL with the certificate pin (linux/voice_link.cpp), pairing (linux/pair_link.cpp), the advert
// through avahi (linux/discovery.cpp), files on disk instead of NVS and the SD card, and updates as signed releases
// (linux/update.h). Protocol 2 only (NS_P2_ONLY: no MQTT). The display is always on: no backlight, no light sensor.
//
//   homespeak-screen [--headless] [--drm /dev/dri/cardN] [--touch /dev/input/eventN]
//   homespeak-screen ctl status|screenshot|tap <x> <y> [ms]|unpair
//   homespeak-screen version
//   homespeak-screen show unit|guard   (the systemd unit and start guard, for deploy/linux/install.sh)
#include <ifaddrs.h>
#include <lvgl.h>
#include <net/if.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <signal.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

#include <ArduinoJson.h>

#include <atomic>
#include <chrono>
#include <cstring>
#include <ctime>
#include <sstream>
#include <string>
#include <thread>

#include "board/card_seal.h"
#include "board/config_store.h"
#include "board/device_id.h"
#include "board/mode_store.h"
#include "board/pair_link.h"
#include "board/voice_link.h"
#include "core/card_cache.h"
#include "core/clock_source.h"
#include "core/doorbell.h"
#include "core/interaction.h"
#include "core/p2.h"
#include "core/page_model.h"
#include "core/pairing.h"
#include "core/protocol.h"
#include "core/screen.h"
#include "core/voice_state.h"
#include "linux/card_fs.h"
#include "linux/control.h"
#include "linux/display.h"
#include "linux/sys.h"
#include "linux/update.h"
#include "ui/theme.h"
#include "ui/ui.h"
#include "ui/voice_overlay.h"

#ifndef NS_FIRMWARE_VERSION
#define NS_FIRMWARE_VERSION "dev"
#endif
#ifndef NS_FIRMWARE_BUILD
#define NS_FIRMWARE_BUILD 0u
#endif

// The fonts, inside the program (as board_build.embed_files puts them in the boards' images), and the systemd unit
// and start guard, so deploy/linux/install.sh installs them from the program it checked (`show unit|guard`).
#define NS_INCBIN(sym, file)                                                                       \
  __asm__(".section .rodata\n.global " #sym "_start\n" #sym "_start:\n.incbin \"" NS_PROJECT_DIR \
          "/" file "\"\n.global " #sym "_end\n" #sym "_end:\n.byte 0\n.previous\n")
NS_INCBIN(_binary_assets_mdi_ttf, "assets/mdi.ttf");
NS_INCBIN(_binary_assets_roboto_regular_ttf, "assets/roboto_regular.ttf");
NS_INCBIN(_binary_assets_roboto_medium_ttf, "assets/roboto_medium.ttf");
NS_INCBIN(_binary_assets_brand_wordmark_ttf, "assets/brand_wordmark.ttf");
NS_INCBIN(ns_unit, "deploy/linux/homespeak-screen.service");
NS_INCBIN(ns_guard, "deploy/linux/homespeak-screen-guard");
extern "C" const char ns_unit_start[], ns_unit_end[], ns_guard_start[], ns_guard_end[];

// The climate page's mode memory (board/mode_store.h): a small file in the state folder.
std::string mode_store_get(const std::string& entity) {
  std::string text;
  if (!read_file(state_path("modes.json"), &text, 65536)) return "";
  JsonDocument doc;
  if (deserializeJson(doc, text)) return "";
  return doc[entity] | "";
}
void mode_store_put(const std::string& entity, const std::string& mode) {
  std::string text;
  JsonDocument doc;
  if (read_file(state_path("modes.json"), &text, 65536)) deserializeJson(doc, text);
  if (!doc.is<JsonObject>()) doc.to<JsonObject>();
  doc[entity] = mode;
  std::string out;
  serializeJson(doc, out);
  write_file_atomic(state_path("modes.json"), out, 0600);
}

namespace {

std::atomic<bool> g_quit{false};
PanelConfig g_cfg;
bool g_pairing = false;
bool g_cert_changed = false;
ClockSource g_clock;
bool g_ui_active = false;
PanelState g_state;
TouchGate g_gate;
PressFilter g_filter;
SleepTimer g_sleep;
std::string g_sleep_page;
uint32_t g_doorbell_view = 0;
uint32_t g_frames = 0;
VoiceState g_voice;
P2Session* g_p2 = nullptr;
CardCache g_card_cache;
DirCacheFs* g_card_fs = nullptr;
std::vector<uint8_t> g_card_buf;
struct CardFrame {
  bool due = false;
  uint32_t seq = 0;
  CardId id;
  uint32_t since = 0;
  size_t jpeg_len = 0;
} g_card_frame;
uint32_t g_photos_shown = 0;
// The photo page's dip (ui_photo_dim): the boards dip the backlight; the Pi has none, so a black layer over the
// page fades in and out instead.
lv_obj_t* g_dim_obj = nullptr;
// A synthetic touch from the control socket (`tap`).
uint32_t g_fake_until = 0;
int16_t g_fake_x = 0, g_fake_y = 0;
uint32_t g_started_ms = 0;

void sleep_ms(int ms) { std::this_thread::sleep_for(std::chrono::milliseconds(ms)); }

std::string local_ip() {
  ifaddrs* ifs = nullptr;
  if (getifaddrs(&ifs) != 0) return "";
  std::string ip;
  for (ifaddrs* i = ifs; i != nullptr && ip.empty(); i = i->ifa_next) {
    if (i->ifa_addr == nullptr || i->ifa_addr->sa_family != AF_INET || (i->ifa_flags & IFF_LOOPBACK)) continue;
    if (!(i->ifa_flags & IFF_UP)) continue;
    char buf[INET_ADDRSTRLEN];
    if (inet_ntop(AF_INET, &reinterpret_cast<sockaddr_in*>(i->ifa_addr)->sin_addr, buf, sizeof(buf))) ip = buf;
  }
  freeifaddrs(ifs);
  return ip;
}

// systemd's notify socket (Type=notify, WatchdogSec): READY=1 once the first frame is up, WATCHDOG=1 from the loop.
void sd_notify(const char* what) {
  const char* path = getenv("NOTIFY_SOCKET");
  if (path == nullptr || *path == '\0') return;
  const int fd = socket(AF_UNIX, SOCK_DGRAM | SOCK_CLOEXEC, 0);
  if (fd < 0) return;
  sockaddr_un sa{};
  sa.sun_family = AF_UNIX;
  std::strncpy(sa.sun_path, path, sizeof(sa.sun_path) - 1);
  if (sa.sun_path[0] == '@') sa.sun_path[0] = '\0';  // abstract namespace
  const socklen_t len = static_cast<socklen_t>(offsetof(sockaddr_un, sun_path) + strlen(path));
  sendto(fd, what, strlen(what), MSG_NOSIGNAL, reinterpret_cast<sockaddr*>(&sa), len);
  close(fd);
}

bool p2_active() { return g_p2 != nullptr && g_p2->active(); }

void send_event(const std::string& ev) {
  logf("[ui] -> %s", ev.c_str());
  if (p2_active()) g_p2->send_event(ev);  // dropped while the link is down
}

// Shown once the link has been down 10 s after a page was drawn: the last page dimmed, "Homespeak unreachable".
bool offline_banner(uint32_t now) {
  static uint32_t down_since = 0;
  if (voice_link_up() || !g_state.ready()) {
    down_since = 0;
    return false;
  }
  if (down_since == 0) down_since = now | 1;
  return now - down_since >= 10000;
}

DeviceInfo device_info() {
  DeviceInfo d;
  d.firmware = NS_FIRMWARE_VERSION;
  d.width = kDisplayWidth;
  d.height = kDisplayHeight;
  d.board = kBoardName;
  d.reset = "";
  d.lux = false;            // no light sensor (decided): the display is always on
  d.voice = false;          // no mic or speaker; the screen's link still shows timers and alerts
  d.p2 = true;
  d.cache = g_card_fs != nullptr && g_card_fs->ok();
  d.swipe = true;
  d.backlight_pwm = false;  // no software backlight: the panel's own dial
  d.ota = true;
  return d;
}

void* p2_alloc(size_t n) { return std::malloc(n); }
void p2_free(void* p) { std::free(p); }
void p2_send(const std::string& m) { voice_send_binary(m); }
void p2_log(const char* line) { logf("%s", line); }

void on_p2_message(const uint8_t* p, size_t n) {
  const uint8_t r = g_p2->on_message(p, n, millis());
  if (r & P2Session::kActivated) {
    const LayoutCache& c = g_p2->cache();
    logf("[p2] on: layouts cached %u (%u bytes)", static_cast<unsigned>(c.count()), static_cast<unsigned>(c.bytes()));
  }
  if ((r & P2Session::kTimeoutChanged) && g_state.has_timeout()) g_sleep.set_timeout_s(g_state.timeout_s());
  if (r & P2Session::kCardFrame) {
    if (g_p2->take_card_frame(&g_card_frame.seq, &g_card_frame.id)) {
      g_card_frame.due = true;
      g_card_frame.since = millis();
      g_card_frame.jpeg_len = 0;
    }
  }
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
    const bool covered = voice_ui_covers_screen();
    const TouchMode mode = covered                           ? TouchMode::Page
                           : g_state.page() == "cardPhoto"   ? TouchMode::Photo
                           : g_state.page() == "screensaver" ? TouchMode::Screensaver
                                                             : TouchMode::Page;
    // The display is always on, so no touch is ever only a wake: full duty, a readable floor of 1.
    const bool deliver = g_gate.sample(pressed, x, y, 255, 1, mode, &act);
    if (pressed) g_sleep.on_touch(now);
    if (act == TouchAction::ExitScreensaver) {
      send_event(ev_button("screensaver", "bExit", "1"));
    } else if (act == TouchAction::SwipeNext || act == TouchAction::SwipePrev) {
      const bool next = act == TouchAction::SwipeNext;
      logf("[photo] swipe %s", next ? "next" : "prev");
      send_event(ev_button("screensaver", "swipe", next ? "next" : "prev"));
    }
    pressed = covered ? g_filter.sample(deliver, y, false, lv_tick_get(), lv_tick_get() - PressFilter::kSettleMs)
                      : g_filter.sample(deliver, y, ui_header_shown(), lv_tick_get(), ui_screen_shown_ms());
  }
  data->point.x = x;
  data->point.y = y;
  data->state = pressed ? LV_INDEV_STATE_PRESSED : LV_INDEV_STATE_RELEASED;
}

std::tm* local_time(std::tm& tm) {
  const time_t now = time(nullptr);
  if (now <= 1700000000) return nullptr;  // the clock isn't set yet
  localtime_r(&now, &tm);
  return &tm;
}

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

void refresh_boot_status() {
  BootStatus b;
  b.version = NS_FIRMWARE_VERSION;
  b.board = kBoardName;
  b.wifi = true;
  b.ip = local_ip();
  b.homespeak = true;
  b.id = device_id();
  b.mqtt = voice_link_up();
  b.voice = -1;
  ui_set_boot_status(b);
}

// The photo page's dip, as a black layer (the boards dim the backlight).
void photo_dim(uint32_t now) {
  const uint8_t dim = g_state.page() == "cardPhoto" ? ui_photo_dim(now) : 255;
  if (dim == 255) {
    if (g_dim_obj != nullptr) {
      lv_obj_delete(g_dim_obj);
      g_dim_obj = nullptr;
    }
    return;
  }
  if (g_dim_obj == nullptr) {
    g_dim_obj = lv_obj_create(lv_layer_sys());
    lv_obj_remove_style_all(g_dim_obj);
    lv_obj_set_size(g_dim_obj, kDisplayWidth, kDisplayHeight);
    lv_obj_set_pos(g_dim_obj, 0, 0);
    lv_obj_set_style_bg_color(g_dim_obj, lv_color_black(), 0);
    lv_obj_remove_flag(g_dim_obj, LV_OBJ_FLAG_CLICKABLE);
  }
  lv_obj_set_style_bg_opa(g_dim_obj, static_cast<lv_opa_t>(255 - dim), 0);
}

bool update_busy() { return g_voice.turn_active() || g_state.page() == "cardDoorbell"; }

void on_voice_message(std::string_view m) {
  if (update_message(m, update_busy())) return;
  g_voice.apply(m, millis());
  if (g_voice.incompatible()) {
    logf("[voice] the server speaks protocol %d.x; this app speaks %d.x: update the screen", g_voice.server_major(),
         kVoiceProtoMajor);
    voice_halt("Homespeak needs a newer screen app");
  }
}
void on_voice_link(bool up) {
  logf("[voice] link %s", up ? "up" : "down");
  g_voice.set_link(up, millis());
  if (up) voice_send(update_fw_state());
  if (g_p2 != nullptr) g_p2->on_link(up, millis());
}
void send_voice(const std::string& m) {
  logf("[voice] -> %s", m.c_str());
  voice_send(m);
}

void doorbell_wake(uint32_t) {
  if (g_state.page() != "cardDoorbell" || g_state.view() == g_doorbell_view) return;
  g_doorbell_view = g_state.view();
  g_frames = 0;
  logf("[doorbell] ring");
}

void doorbell_frames() {
  uint32_t seq = 0;
  const uint8_t* jpeg = nullptr;
  size_t len = 0;
  if (g_p2 == nullptr || !g_p2->take_frame(&seq, &jpeg, &len)) return;
  const uint32_t t0 = millis();
  if (g_state.page() == "cardPhoto") {
    if (ui_photo_frame(jpeg, len, seq, millis())) {
      logf("[photo] %u bytes, decoded in %u ms", static_cast<unsigned>(len), static_cast<unsigned>(millis() - t0));
    } else {
      logf("[photo] a frame was not drawn (busy, or not a baseline JPEG)");
    }
    return;
  }
  if (!ui_doorbell_frame(jpeg, len)) return;
  if (g_frames++ % 25 == 0) {
    logf("[doorbell] frame %u: %u bytes, decoded in %u ms", seq, static_cast<unsigned>(len),
         static_cast<unsigned>(millis() - t0));
  }
  if (p2_active()) g_p2->send_event(ev_frame_ack(seq));
}

void card_frames(uint32_t now) {
  constexpr uint32_t kCardWaitMs = 3000;
  if (!g_card_frame.due || g_p2 == nullptr) return;
  const auto miss = [](const char* why) {
    g_card_frame.due = false;
    g_card_frame.jpeg_len = 0;
    logf("[card] photo %u not from the cache (%s): asked for it live", g_card_frame.seq, why);
    g_p2->send_card_miss(g_card_frame.seq, g_card_frame.id);
  };
  if (g_card_frame.jpeg_len == 0) {
    uint8_t key[32];
    if (!g_p2->card_key(key)) return miss("no key on this link");
    g_card_buf.resize(CardCache::kMaxItemBytes);
    size_t len = 0;
    if (!g_card_cache.read(g_card_frame.id, g_card_buf.data(), g_card_buf.size(), &len)) {
      return miss("not readable");
    }
    if (!card_open(key, g_card_buf.data(), len, &g_card_frame.jpeg_len)) {
      g_card_frame.jpeg_len = 0;
      return miss("does not open with this key");
    }
  }
  if (g_state.page() == "cardPhoto" && ui_photo_frame(g_card_buf.data(), g_card_frame.jpeg_len, g_card_frame.seq, now)) {
    g_card_frame.due = false;
    g_card_frame.jpeg_len = 0;
    logf("[photo] from the cache");
    return;
  }
  if (now - g_card_frame.since > kCardWaitMs) miss("the photo page could not take it");
}

void photo_acks() {
  uint32_t seq = 0;
  if (!ui_photo_take_ack(&seq)) return;
  ++g_photos_shown;
  if (p2_active()) g_p2->send_event(ev_frame_ack(seq));
}

// --- Pairing (docs/pairing.md), as on the boards ---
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
std::string g_pair_title, g_pair_detail;

void pair_try_again() {
  logf("[pair] trying again (tap)");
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
      logf("[pair] code %s, server pin %s: approve it on Homespeak's Devices page", p.code.c_str(), p.pin.c_str());
      if (!server.sha256.empty() && !pin_matches(server.sha256, p.pin)) {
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
      logf("[pair] paired as %s (device %s) with %s, pin %s; restarting", p.screen.c_str(), p.device.c_str(),
           paired.url.c_str(), p.pin.c_str());
      g_pair_view.code.clear();
      g_pair_view.problem = "ok";
      g_pair_title = "Paired";
      g_pair_detail = "This screen (" + device_id() + ") is paired with " + server.name + ". Starting…";
      g_pair_restart_at = millis() + 2500;
      break;
    }
    case PairMessage::Kind::Rejected:
      logf("[pair] rejected on the Devices page");
      pair_problem("rejected", "Pairing was turned down", "Someone rejected this request on Homespeak's Devices page.");
      break;
    case PairMessage::Kind::Expired:
      logf("[pair] the request expired; asking again with a new code");
      g_pair_view.code.clear();
      pair_retry();
      break;
    case PairMessage::Kind::Refused:
      logf("[pair] refused: %s", p.reason.c_str());
      pair_problem("refused", "Homespeak refused the request", p.reason);
      break;
    case PairMessage::Kind::None:
      break;
  }
}

void pairing_loop() {
  pair_loop(on_pair_message);
  if (g_pair_restart_at != 0 && static_cast<int32_t>(millis() - g_pair_restart_at) >= 0) {
    // A fresh start on the new pairing (systemd starts the app again at once).
    g_quit = true;
    return;
  }
  const PairPhase phase = pair_phase();
  g_pair_view.phase = phase;
  if (phase != PairPhase::Linked) g_pair_view.code.clear();
  if (phase == PairPhase::BadPin && g_pair_view.problem.empty()) {
    const PairServer s = pair_server();
    pair_problem("badpin", "This isn't the server it claims to be",
                 "The server at " + s.host + " presented a certificate (pin " + short_pin_display(s.sha256) +
                     ") that isn't the one " + (s.typed ? std::string("the typed pin") : std::string("its advert")) +
                     " names. Not pairing.");
  }
  const PairServer server = pair_server();
  g_pair_view.server = phase == PairPhase::Searching ? std::string() : server.name;
  g_pair_view.ip = local_ip();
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

void pair_again() {
  logf("[pair] forgetting the pairing (tap): pairing again");
  config_save_paired(PairedServer{});
  g_quit = true;
}
void pair_again_same_server() {
  logf("[pair] token refused (tap): pairing again with the same server and pin");
  PairedServer keep = g_cfg.paired;
  keep.token.clear();
  config_save_paired(keep);
  g_quit = true;
}

bool check_pairing_stopped() {
  if (g_cert_changed) return true;
  if (link_plan(g_cfg) != LinkPlan::Paired) return false;
  const bool mismatch = voice_pin_mismatch();
  if (!mismatch && !voice_token_refused()) return false;
  g_cert_changed = true;
  g_ui_active = false;
  if (!mismatch) {
    logf("[pair] Homespeak refused this screen's token: it was removed or revoked; offering to pair again");
    ui_show_pair_problem("Removed from Homespeak",
                         "Homespeak no longer accepts this screen (" + device_id() +
                             "): its token was revoked or the device was removed on the Devices page. Pair again to "
                             "get a new one: the screen pairs only with the same server (pin " +
                             short_pin_display(g_cfg.paired.pin) + ").",
                         "Pair again", pair_again_same_server, NS_FIRMWARE_VERSION);
    return true;
  }
  logf("[pair] Homespeak's certificate changed: not connecting until this screen is paired again");
  ui_show_pair_problem("Homespeak's certificate changed",
                       "The server at " + g_cfg.paired.url +
                           " no longer has the certificate this screen paired with (pin " +
                           short_pin_display(g_cfg.paired.pin) +
                           "). It won't connect until it is paired again. If you didn't replace Homespeak's "
                           "certificate, check before pairing.",
                       "Pair again", pair_again, NS_FIRMWARE_VERSION);
  return true;
}

const char* phase_name(PairPhase p) {
  switch (p) {
    case PairPhase::Searching: return "searching";
    case PairPhase::Connecting: return "connecting";
    case PairPhase::Linked: return "waiting for approval";
    case PairPhase::Unreachable: return "unreachable";
    case PairPhase::BadPin: return "bad pin";
    case PairPhase::Paused: return "paused";
  }
  return "?";
}

// The control socket's commands (linux/control.h).
std::string handle_control(const std::string& line) {
  std::istringstream in(line);
  std::string cmd;
  in >> cmd;
  if (cmd == "status") {
    std::ostringstream o;
    o << "id: " << device_id() << "\nfw: " << NS_FIRMWARE_VERSION << " (build " << NS_FIRMWARE_BUILD
      << ")\nboard: " << kBoardName << "\nota: " << update_ota_state() << "\ndisplay: " << display_describe()
      << "\ntouch: " << touch_describe() << "\nip: " << local_ip()
      << "\nuptime_s: " << (millis() - g_started_ms) / 1000 << "\n";
    if (g_pairing) {
      const PairServer s = pair_server();
      o << "mode: pairing (" << phase_name(pair_phase()) << ")\nserver: " << s.name << " " << s.host << ":" << s.port
        << "\n";
      if (!g_pair_view.code.empty()) {
        o << "pair_code: " << g_pair_view.code << "\npair_pin: " << short_pin_display(g_pair_view.pin16) << "\n";
      }
      if (!g_pair_view.problem.empty()) o << "problem: " << g_pair_title << ": " << g_pair_detail << "\n";
    } else if (g_cert_changed) {
      o << "mode: stopped (" << (voice_pin_mismatch() ? "certificate changed" : "token refused") << ")\n";
    } else {
      o << "mode: running\n" << voice_status() << "\np2: " << (p2_active() ? "on" : "off") << "\npage: "
        << g_state.page() << "\nphotos_shown: " << g_photos_shown << "\ncache: "
        << (g_card_cache.ready() ? "ready" : "not ready") << ", " << g_card_cache.free_mb() << " MB free\n";
      std::tm tm{};
      if (local_time(tm) != nullptr) {
        char buf[64];
        strftime(buf, sizeof(buf), "%Y-%m-%d %H:%M:%S %Z", &tm);
        o << "clock: " << buf << "\n";
      }
    }
    return o.str();
  }
  if (cmd == "screenshot") return png_rgb565(display_frame(), kDisplayWidth, kDisplayHeight);
  if (cmd == "tap") {
    int x = -1, y = -1, ms = 120;
    in >> x >> y;
    if (!(in >> ms)) ms = 120;
    if (x < 0 || x >= kDisplayWidth || y < 0 || y >= kDisplayHeight || ms < 30 || ms > 5000) {
      return "tap x y [ms]: x 0-" + std::to_string(kDisplayWidth - 1) + ", y 0-" + std::to_string(kDisplayHeight - 1) +
             ", ms 30-5000\n";
    }
    g_fake_x = static_cast<int16_t>(x);
    g_fake_y = static_cast<int16_t>(y);
    g_fake_until = millis() + static_cast<uint32_t>(ms);
    return "ok\n";
  }
  if (cmd == "unpair") {
    logf("[ctl] unpair: forgetting the pairing and starting again");
    config_save_paired(PairedServer{});
    g_quit = true;
    return "ok: pairing again\n";
  }
  return "commands: status, screenshot, tap <x> <y> [ms], unpair\n";
}

void on_signal(int) { g_quit = true; }

}  // namespace

int main(int argc, char** argv) {
  bool headless = false;
  std::string drm_dev, touch_dev;
  for (int i = 1; i < argc; ++i) {
    const std::string a = argv[i];
    if (a == "ctl") {
      std::string cmd;
      for (int j = i + 1; j < argc; ++j) cmd += (cmd.empty() ? "" : " ") + std::string(argv[j]);
      return control_client(cmd.empty() ? "help" : cmd);
    }
    if (a == "show" && i + 1 < argc) {
      const std::string what = argv[i + 1];
      // _end is one past the file (the macro adds a 0 after it).
      if (what == "unit") fwrite(ns_unit_start, 1, static_cast<size_t>(ns_unit_end - ns_unit_start), stdout);
      else if (what == "guard") fwrite(ns_guard_start, 1, static_cast<size_t>(ns_guard_end - ns_guard_start), stdout);
      else return 2;
      return 0;
    }
    if (a == "version" || a == "--version") {
      printf("homespeak-screen %s (build %u, %s)\n", NS_FIRMWARE_VERSION, NS_FIRMWARE_BUILD, kBoardName);
      return 0;
    }
    if (a == "--headless") headless = true;
    else if (a == "--drm" && i + 1 < argc) drm_dev = argv[++i];
    else if (a == "--touch" && i + 1 < argc) touch_dev = argv[++i];
    else {
      fprintf(stderr, "usage: homespeak-screen [--headless] [--drm DEV] [--touch DEV] | ctl CMD | show unit|guard | version\n");
      return 2;
    }
  }
  signal(SIGTERM, on_signal);
  signal(SIGINT, on_signal);
  signal(SIGPIPE, SIG_IGN);
  g_started_ms = millis();
  logf("[boot] homespeak-screen %s (build %u, %s) as %s, state %s", NS_FIRMWARE_VERSION, NS_FIRMWARE_BUILD,
       kBoardName, device_id().c_str(), state_dir().c_str());
  update_begin();

  lv_init();
  lv_tick_set_cb(millis);
  if (!display_open(!headless, drm_dev)) {
    // Never exits for a display it can't take: systemd would only start it again into the same state. It runs
    // headless instead (the link, the pages, the control socket), and says why.
    logf("[display] can't take the panel; running headless");
    display_open(false);
  }
  touch_open(touch_dev);
  lv_indev_t* indev = lv_indev_create();
  lv_indev_set_type(indev, LV_INDEV_TYPE_POINTER);
  lv_indev_set_read_cb(indev, touch_indev_cb);
  control_begin();

  config_load(g_cfg);
  if (!plan_runs_panel(g_cfg)) {
    g_pairing = true;
    logf("[boot] not paired: looking for Homespeak to pair with");
    pair_begin(g_cfg, pair_hello(NS_FIRMWARE_VERSION, device_id(), kBoardName));
    pairing_loop();
  } else {
    logf("[boot] paired: %s on %s", device_id().c_str(), g_cfg.paired.url.c_str());
    ui_init(&g_state, send_event);
    refresh_boot_status();
    p2::set_allocator(p2::Allocator{p2_alloc, p2_free});
    g_p2 = new P2Session(&g_state, p2_send, p2_log);
    g_p2->set_clock(&g_clock);
    voice_begin(g_cfg, NS_FIRMWARE_VERSION, true);
    g_card_fs = new DirCacheFs(state_path("cache"));
    if (g_card_fs->ok() && g_card_cache.attach(g_card_fs)) {
      g_p2->set_card(&g_card_cache);
      logf("[card] photo cache in %s, %u MB free under the cap", state_path("cache").c_str(), g_card_cache.free_mb());
    }
    g_p2->set_device(device_info());
    if (voice_enabled()) voice_ui_init(&g_voice, send_voice, false);
    g_ui_active = true;
  }
  lv_timer_handler();
  sd_notify("READY=1");

  uint32_t last_refresh = 0, last_dog = 0;
  while (!g_quit) {
    const uint32_t now = millis();
    if (now - last_dog > 5000) {
      last_dog = now;
      sd_notify("WATCHDOG=1");
    }
    control_poll(handle_control);
    if (g_pairing) {
      pairing_loop();
    } else if (!check_pairing_stopped()) {
      voice_loop(on_voice_message, on_voice_link);
      update_loop(update_busy(), voice_link_up() && p2_active() && g_state.ready());
      voice_poll_binary(on_p2_message);
      g_p2->loop(now);
      g_p2->set_card_busy(voice_ui_wants_screen(now) || voice_ui_covers_screen() || g_state.page() == "cardDoorbell");
      doorbell_wake(now);
      if (g_state.page() != g_sleep_page) {
        g_sleep_page = g_state.page();
        g_sleep.on_page(g_sleep_page, now);
        logf("[ui] page %s", g_sleep_page.c_str());
      }
      if (g_sleep.due(now)) send_event(ev_sleep_reached(g_state.card_page()));
      if (now - last_refresh > 1000) {
        last_refresh = now;
        refresh_clock();
        refresh_boot_status();
        ui_set_offline(!voice_link_up(), offline_banner(now));
      }
      ui_photo_hold(voice_ui_covers_screen());
      ui_render(now);
      doorbell_frames();
      card_frames(now);
      photo_acks();
      voice_ui_render(now);
      photo_dim(now);
    }
    lv_timer_handler();
    sleep_ms(5);
  }
  logf("[boot] stopping");
  voice_stop_for_restart();
  return 0;
}
