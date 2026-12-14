// Draws pages with the firmware's own UI code on the desktop and saves them as images, for docs and
// review without a board (env native-render; tools/render/README.md).
//
//   .pio/build/native-render/program <messages.txt>
//
// Each line of the file is one add-on payload (as on cmnd/<panel>/CustomSend, e.g. "pageType~cardData"),
// or "@shot <file.ppm>" to draw the page as it stands and save it.
#include <cstdio>
#include <fstream>
#include <string>
#include <vector>

#include <lvgl.h>

#include "core/page_model.h"
#include "core/protocol.h"
#include "board/mode_store.h"
#include "core/screen.h"
#include "ui/ui.h"
#include "ui/ui_internal.h"

// The fonts, as board_build.embed_files gives them to the firmware.
#define NS_INCBIN(sym, file)                                      \
  __asm__(".section .rodata\n.global " #sym "_start\n" #sym "_start:\n" \
          ".incbin \"" NS_RENDER_ASSETS "/" file "\"\n.global " #sym "_end\n" #sym "_end:\n.byte 0\n.previous\n")
NS_INCBIN(_binary_assets_mdi_subset_ttf, "mdi_subset.ttf");
NS_INCBIN(_binary_assets_roboto_regular_ttf, "roboto_regular.ttf");
NS_INCBIN(_binary_assets_roboto_medium_ttf, "roboto_medium.ttf");

// The climate page's mode memory lives in the board's NVS.
std::string mode_store_get(const std::string&) { return ""; }
void mode_store_put(const std::string&, const std::string&) {}

// The voice overlay needs the network; nothing to hook here.
namespace ui {
void voice_screen_hooks(lv_obj_t*) {}
void voice_home_hooks(lv_obj_t*, lv_obj_t*) {}
}  // namespace ui

namespace {

std::vector<uint16_t> g_fb(kDisplayWidth* kDisplayHeight);
uint32_t g_ms = 0;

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

int main(int argc, char** argv) {
  if (argc < 2) {
    std::fprintf(stderr, "usage: %s <messages.txt>\n", argv[0]);
    return 2;
  }
  lv_init();
  lv_tick_set_cb([]() -> uint32_t { return g_ms; });
  lv_display_t* disp = lv_display_create(kDisplayWidth, kDisplayHeight);
  static std::vector<uint16_t> buf(kDisplayWidth * kDisplayHeight);
  lv_display_set_buffers(disp, buf.data(), nullptr, buf.size() * 2, LV_DISPLAY_RENDER_MODE_FULL);
  lv_display_set_flush_cb(disp, flush_cb);

  PanelState st;
  ui_init(&st, [](const std::string& ev) { std::printf("event: %s\n", ev.c_str()); });

  std::ifstream in(argv[1]);
  std::string line;
  int shots = 0;
  while (std::getline(in, line)) {
    if (line.empty() || line[0] == '#') continue;
    if (line.rfind("@shot ", 0) == 0) {
      for (int i = 0; i < 3; ++i) {
        ui_render_now(g_ms);
        step(50);
      }
      lv_obj_invalidate(lv_screen_active());
      lv_refr_now(disp);
      const std::string out = line.substr(6);
      if (!save_ppm(out)) {
        std::fprintf(stderr, "cannot write %s\n", out.c_str());
        return 1;
      }
      std::printf("saved %s\n", out.c_str());
      ++shots;
      continue;
    }
    st.apply(parse_command(line));
    ui_render_now(g_ms);
    step(5);
  }
  return shots > 0 ? 0 : 1;
}
