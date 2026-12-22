// Copyright (c) 2026 TaskTask LLC
// SPDX-License-Identifier: MIT
// Draws pages with the firmware's own UI code on the desktop and saves them as images, for docs and
// review without a board (env native-render; tools/render/README.md).
//
//   .pio/build/native-render/program <messages.txt> [<output dir>] [--strict]
//
// Each line of the file is one add-on payload (as on cmnd/<panel>/CustomSend, e.g. "pageType~cardData"),
// or a directive:
//   @shot <file.ppm>        draw the page as it stands and save it (with an output dir: <dir>/<file name>)
//   @include <file>         read the payloads in <file> (relative to the working directory)
//   @open <page> <entity>   the panel opens a detail popup itself (popupLight, popupShutter), as a tap does
//   @reset                  forget everything (a fresh boot)
//   @image <file.jpg>       a doorbell camera frame (cmnd/<panel>/Image, core/doorbell.h) for the doorbell page
//   @tap <what> [<id>]      a tap on the timer screens (timer_ui_tap): chip, rings, cancel or minimise
//   @dark 0|1               the room is dark (the light sensor), for the timer screens' night rules
//   @voice <json>           a message from the voice server to the screen (nightstand-voice docs/protocol.md):
//                           the voice overlay (a turn, a held reply, a recipe) is drawn over the page
//   @wait <ms>              the clock moves on (a turn's linger, a held reply)
//   @boot <key=value> ...   the boot screen's status (ui_set_boot_status): wifi=0|1 mqtt=0|1 voice=-1|0|1
//                           version= board= panel= ssid= ip= (values without spaces)
//   @setup <ssid> <pass>    the setup portal screen;  @finish <ssid> [<ip>]  the finish-setup screen
//   @message <title>|<detail>  a full-screen message;  @theme <id>  the theme pages are drawn with
//   @pair-search <server>|<ip>  looking for (or connecting to) Homespeak;  @pair-code <code>|<pin>|<server>
//   the pairing code and pin;  @pair-problem <title>|<detail>|<button>  a pairing problem with its button
//   @offline  the offline page over the current page (no MQTT to fall back to)
//   @touch-test [x,y ...]  the touch test (POST /touch-test) with those touches;  @touch-test-off
//   @density comfortable|compact  the list pages' density;  @home classic|split  the home page's layout
//                           (Homespeak's screen settings, protocol 2 screen keys 5 and 6; core/screen.h)
//   @greet <title>[|<line>]  the greeting card (ui/greeting.h) over the page;  @greet-off  takes it down
// Every shot is checked for text that does not show in full (lint.h); --strict makes any such problem fail.
#include <cstdio>
#if defined(__GLIBC__)
#include <malloc.h>
#endif
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

#include <lvgl.h>

#include "core/page_model.h"
#include "core/protocol.h"
#include "board/mode_store.h"
#include "core/screen.h"
#include "lint.h"
#include "ui/theme.h"
#include "ui/ui.h"
#include "ui/ui_internal.h"
#include "ui/greeting.h"
#include "ui/timer_screens.h"
#include "ui/voice_overlay.h"

// The fonts, as board_build.embed_files gives them to the firmware.
#define NS_INCBIN(sym, file)                                      \
  __asm__(".section .rodata\n.global " #sym "_start\n" #sym "_start:\n" \
          ".incbin \"" NS_RENDER_ASSETS "/" file "\"\n.global " #sym "_end\n" #sym "_end:\n.byte 0\n.previous\n")
#if defined(NS_MDI_SUBSET)
NS_INCBIN(_binary_assets_mdi_subset_ttf, "mdi_subset.ttf");
#else
NS_INCBIN(_binary_assets_mdi_ttf, "mdi.ttf");
#endif
NS_INCBIN(_binary_assets_roboto_regular_ttf, "roboto_regular.ttf");
NS_INCBIN(_binary_assets_roboto_medium_ttf, "roboto_medium.ttf");
NS_INCBIN(_binary_assets_brand_wordmark_ttf, "brand_wordmark.ttf");

// The climate page's mode memory lives in the board's NVS.
std::string mode_store_get(const std::string&) { return ""; }
void mode_store_put(const std::string&, const std::string&) {}

namespace {

// The voice overlay, drawn from @voice messages (no network: what the screen would send is dropped).
VoiceState g_voice;
bool g_voice_on = false;

std::vector<uint16_t> g_fb(kDisplayWidth* kDisplayHeight);
uint32_t g_ms = 0;
std::string g_version = "dev";  // the last @boot version=, for @setup and @finish

void flush_cb(lv_display_t* disp, const lv_area_t* area, uint8_t* px) {
  const auto* src = reinterpret_cast<const uint16_t*>(px);
  const int w = lv_area_get_width(area);
  for (int y = area->y1; y <= area->y2; ++y) {
    for (int x = area->x1; x <= area->x2; ++x) {
      g_fb[y * kDisplayWidth + x] = src[(y - area->y1) * w + (x - area->x1)];
    }
  }
  lv_display_flush_ready(disp);
}

bool save_ppm(const std::string& path) {
  FILE* f = std::fopen(path.c_str(), "wb");
  if (f == nullptr) return false;
  std::fprintf(f, "P6\n%d %d\n255\n", kDisplayWidth, kDisplayHeight);
  for (uint16_t c : g_fb) {
    const unsigned char rgb[3] = {static_cast<unsigned char>(((c >> 11) & 0x1F) * 255 / 31),
                                  static_cast<unsigned char>(((c >> 5) & 0x3F) * 255 / 63),
                                  static_cast<unsigned char>((c & 0x1F) * 255 / 31)};
    std::fwrite(rgb, 1, 3, f);
  }
  std::fclose(f);
  return true;
}

void step(int ms) {
  g_ms += ms;
  lv_timer_handler();
}

}  // namespace

struct Run {
  PanelState st;
  std::string out_dir;
  int shots = 0;
  int problems = 0;
  lv_display_t* disp = nullptr;
};

bool run_file(Run& r, const std::string& path, int depth);

bool run_line(Run& r, const std::string& line, int depth) {
  if (line.empty() || line[0] == '#') return true;
  if (line.rfind("@include ", 0) == 0) return run_file(r, line.substr(9), depth + 1);
  if (line == "@reset") {
    greeting_ui_hide();
    r.st = PanelState();
    ui::request_rebuild();
    ui_render_now(g_ms);
    step(5);
    return true;
  }
  if (line.rfind("@open ", 0) == 0) {
    const std::string rest = line.substr(6);
    const size_t sp = rest.find(' ');
    if (sp == std::string::npos) return true;
    r.st.open_detail(rest.substr(0, sp), rest.substr(sp + 1));
    ui_render_now(g_ms);
    step(5);
    return true;
  }
  if (line.rfind("@image ", 0) == 0) {
    std::ifstream in(line.substr(7), std::ios::binary);
    const std::string jpeg((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    const auto* bytes = reinterpret_cast<const uint8_t*>(jpeg.data());
    if (jpeg.empty() || !(ui_photo_frame(bytes, jpeg.size(), 1, g_ms) || ui_doorbell_frame(bytes, jpeg.size()))) {
      std::fprintf(stderr, "%s: not drawn (no doorbell or photo page, or not a baseline JPEG)\n", line.c_str());
      return false;
    }
    step(5);
    return true;
  }
  if (line.rfind("@tap ", 0) == 0) {  // a tap on the timer screens: @tap chip|rings|cancel|minimise [<id>]
    const std::string rest = line.substr(5);
    const size_t sp = rest.find(' ');
    timer_ui_tap(rest.substr(0, sp), sp == std::string::npos ? "" : rest.substr(sp + 1));
    if (g_voice_on) voice_ui_render(g_ms);
    step(5);
    return true;
  }
  if (line == "@greet-off") {
    greeting_ui_hide();
    step(5);
    return true;
  }
  if (line.rfind("@greet ", 0) == 0) {
    const std::string rest = line.substr(7);
    const size_t bar = rest.find('|');
    greeting_ui_show(rest.substr(0, bar), bar == std::string::npos ? "" : rest.substr(bar + 1), g_ms, 600000);
    step(5);
    return true;
  }
  if (line.rfind("@dark ", 0) == 0) {  // the light sensor: @dark 1 (a dark room) or @dark 0
    voice_ui_set_dark(line.substr(6) == "1");
    if (g_voice_on) voice_ui_render(g_ms);
    step(5);
    return true;
  }
  if (line.rfind("@voice ", 0) == 0) {
    if (!g_voice_on) {
      g_voice_on = true;
      voice_ui_init(&g_voice, [](const std::string&) {});
      g_voice.set_link(true, g_ms);
    }
    if (!g_voice.apply(line.substr(7), g_ms)) std::printf("%s: ignored (nothing shown changes)\n", line.c_str());
    voice_ui_render(g_ms);
    step(5);
    return true;
  }
  if (line.rfind("@boot", 0) == 0) {
    BootStatus b;
    size_t pos = 5;
    while (pos < line.size()) {
      const size_t sp = line.find(' ', pos + 1);
      const std::string kv = line.substr(pos + 1, sp == std::string::npos ? std::string::npos : sp - pos - 1);
      pos = sp == std::string::npos ? line.size() : sp;
      const size_t eq = kv.find('=');
      if (eq == std::string::npos) continue;
      const std::string k = kv.substr(0, eq), v = kv.substr(eq + 1);
      if (k == "wifi") b.wifi = v == "1";
      if (k == "mqtt") b.mqtt = v == "1";
      if (k == "voice") b.voice = std::atoi(v.c_str());
      if (k == "version") b.version = g_version = v;
      if (k == "board") b.board = v;
      if (k == "panel") b.panel = v;
      if (k == "id") b.id = v;
      if (k == "homespeak") b.homespeak = v == "1";
      if (k == "ssid") b.wifi_ssid = v;
      if (k == "ip") b.ip = v;
    }
    ui_set_boot_status(b);
    ui_render_now(g_ms);
    step(5);
    return true;
  }
  if (line.rfind("@setup ", 0) == 0 || line.rfind("@finish ", 0) == 0) {
    const bool setup = line[1] == 's';
    const std::string rest = line.substr(setup ? 7 : 8);
    const size_t sp = rest.find(' ');
    const std::string a = rest.substr(0, sp), b = sp == std::string::npos ? "" : rest.substr(sp + 1);
    if (setup) {
      ui_show_setup_portal(a, b, g_version);
    } else {
      ui_show_finish_setup(a, b, g_version);
    }
    step(5);
    return true;
  }
  if (line.rfind("@pair-search", 0) == 0) {
    const std::string rest = line.size() > 13 ? line.substr(13) : "";
    const size_t bar = rest.find('|');
    ui_show_pair_search(rest.substr(0, bar), bar == std::string::npos ? "" : rest.substr(bar + 1), g_version);
    step(5);
    return true;
  }
  if (line.rfind("@pair-code ", 0) == 0) {
    const std::string rest = line.substr(11);
    const size_t a = rest.find('|'), b = rest.find('|', a + 1), c = rest.find('|', b + 1);
    ui_show_pair_code(rest.substr(0, a), rest.substr(a + 1, b - a - 1), rest.substr(b + 1, c - b - 1),
                      c == std::string::npos ? "" : rest.substr(c + 1), g_version);
    step(5);
    return true;
  }
  if (line.rfind("@pair-problem ", 0) == 0) {
    const std::string rest = line.substr(14);
    const size_t a = rest.find('|'), b = rest.find('|', a + 1);
    ui_show_pair_problem(rest.substr(0, a), rest.substr(a + 1, b - a - 1), b == std::string::npos ? "" : rest.substr(b + 1),
                         nullptr, g_version);
    step(5);
    return true;
  }
  if (line == "@offline") {
    ui_set_offline(true, true);
    step(5);
    return true;
  }
  if (line.rfind("@message ", 0) == 0) {
    const std::string rest = line.substr(9);
    const size_t bar = rest.find('|');
    ui_show_message(rest.substr(0, bar), bar == std::string::npos ? "" : rest.substr(bar + 1));
    step(5);
    return true;
  }
  if (line.rfind("@theme ", 0) == 0) {
    if (!theme_select(line.substr(7).c_str())) std::fprintf(stderr, "%s: no such theme\n", line.c_str());
    ui::request_rebuild();
    ui_render_now(g_ms);
    step(5);
    return true;
  }
  if (line == "@touch-test-off") {
    ui_touch_test(false);
    step(5);
    return true;
  }
  if (line.rfind("@touch-test", 0) == 0) {  // the touch test over the page, with a mark at each "x,y"
    ui_touch_test(true);
    int x = 0, y = 0, used = 0;
    for (const char* p = line.c_str() + 11; std::sscanf(p, " %d,%d%n", &x, &y, &used) == 2; p += used) {
      ui_touch_test_mark(x, y);
    }
    step(5);
    return true;
  }
  if (line.rfind("@density ", 0) == 0) {
    r.st.set_density(line.substr(9) == "compact" ? Density::Compact : Density::Comfortable);
    ui_render_now(g_ms);
    step(5);
    return true;
  }
  if (line.rfind("@home ", 0) == 0) {
    r.st.set_home_layout(line.substr(6) == "split" ? HomeLayout::Split : HomeLayout::Classic);
    ui_render_now(g_ms);
    step(5);
    return true;
  }
  if (line.rfind("@mem", 0) == 0) {
#if defined(__GLIBC__)
    std::printf("[mem] %s: %zu bytes in use\n", line.size() > 5 ? line.substr(5).c_str() : "",
                static_cast<size_t>(mallinfo2().uordblks));
#endif
    return true;
  }
  if (line.rfind("@wait ", 0) == 0) {
    const int ms = std::atoi(line.substr(6).c_str());
    for (int t = 0; t < ms; t += 100) {
      step(100);
      if (g_voice_on) voice_ui_render(g_ms);
    }
    return true;
  }
  if (line.rfind("@shot ", 0) == 0) {
    for (int i = 0; i < 3; ++i) {
      ui_render_now(g_ms);
      if (g_voice_on) voice_ui_render(g_ms);
      step(50);
    }
    lv_obj_invalidate(lv_screen_active());
    lv_refr_now(r.disp);
    std::string out = line.substr(6);
    if (!r.out_dir.empty()) {
      const size_t slash = out.find_last_of('/');
      out = r.out_dir + "/" + (slash == std::string::npos ? out : out.substr(slash + 1));
    }
    if (!save_ppm(out)) {
      std::fprintf(stderr, "cannot write %s\n", out.c_str());
      return false;
    }
    std::printf("saved %s\n", out.c_str());
    for (const std::string& p : render_lint(lv_screen_active())) {
      std::printf("lint: %s: %s\n", out.c_str(), p.c_str());
      ++r.problems;
    }
    ++r.shots;
    return true;
  }
  r.st.apply(parse_command(line));
  ui_render_now(g_ms);
  step(5);
  return true;
}

bool run_file(Run& r, const std::string& path, int depth) {
  std::ifstream in(path);
  if (!in || depth > 8) {
    std::fprintf(stderr, "cannot read %s\n", path.c_str());
    return false;
  }
  std::string line;
  while (std::getline(in, line)) {
    if (!line.empty() && line.back() == '\r') line.pop_back();
    if (!run_line(r, line, depth)) return false;
  }
  return true;
}

int main(int argc, char** argv) {
  std::string file, out_dir;
  bool strict = false;
  for (int i = 1; i < argc; ++i) {
    const std::string a = argv[i];
    if (a == "--strict") {
      strict = true;
    } else if (file.empty()) {
      file = a;
    } else {
      out_dir = a;
    }
  }
  if (file.empty()) {
    std::fprintf(stderr, "usage: %s <messages.txt> [<output dir>] [--strict]\n", argv[0]);
    return 2;
  }
  lv_init();
  lv_tick_set_cb([]() -> uint32_t { return g_ms; });
  static Run r;
  r.out_dir = out_dir;
  r.disp = lv_display_create(kDisplayWidth, kDisplayHeight);
  static std::vector<uint16_t> buf(kDisplayWidth * kDisplayHeight);
  lv_display_set_buffers(r.disp, buf.data(), nullptr, buf.size() * 2, LV_DISPLAY_RENDER_MODE_FULL);
  lv_display_set_flush_cb(r.disp, flush_cb);

  ui_init(&r.st, [](const std::string& ev) { std::printf("event: %s\n", ev.c_str()); });

  if (!run_file(r, file, 0)) return 1;
  if (r.problems > 0) std::printf("%d lint problem(s)\n", r.problems);
  if (r.shots == 0) return 1;
  return strict && r.problems > 0 ? 3 : 0;
}
