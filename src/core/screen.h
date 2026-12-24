// Copyright (c) 2026 TaskTask LLC
// SPDX-License-Identifier: MIT
#pragma once
// Panel geometry for the board the firmware is built for (platformio.ini picks the board):
//
//   nightstand     Sunton ESP32-8048S043C, 4.3" 800x480  (the default)
//   nightstand-7b  Waveshare ESP32-S3-Touch-LCD-7B, 7" 1024x600  (-DNS_BOARD_WAVESHARE_7B)
//   crowpanel-7    Elecrow CrowPanel 7.0, 7" 800x480, 4 MB flash  (-DNS_BOARD_CROWPANEL_7)
//   linux-rpi      a Raspberry Pi on a 1024x600 HDMI touch panel, the Linux app (src/linux, -DNS_BOARD_RPI_HDMI):
//                  the 7B's geometry, so it draws exactly what the 7B draws
//
// Pages are laid out on the NSPanel EU grid (480x320) and scaled to fill the panel's height:
// 1.5x (720x480, 40 px side margins) on the 4.3", 1.875x (900x600, 62 px side margins) on the 7".
// Backgrounds fill the whole panel; only the layout grid is inset. Portable (no LVGL), so the
// layout maths and its tests use the same numbers as the UI.

#if defined(NS_BOARD_WAVESHARE_7B) || defined(NS_BOARD_RPI_HDMI)
#define NS_GEOMETRY_1024X600 1
constexpr int kDisplayWidth = 1024;
constexpr int kDisplayHeight = 600;
constexpr int kEuScaleNum = 15;  // 320 EU -> 600 px
constexpr int kEuScaleDen = 8;
#if defined(NS_BOARD_RPI_HDMI)
#define NS_BOARD_ID "rpi-hdmi-1024x600"
#else
#define NS_BOARD_ID "waveshare-7b"
#endif
#else
// The 4.3" Sunton and the 7" CrowPanel share the 800x480 geometry.
constexpr int kDisplayWidth = 800;
constexpr int kDisplayHeight = 480;
constexpr int kEuScaleNum = 3;  // 320 EU -> 480 px
constexpr int kEuScaleDen = 2;
#if defined(NS_BOARD_CROWPANEL_7)
#define NS_BOARD_ID "crowpanel-7"
#else
#define NS_BOARD_ID "sunton-4.3"
#endif
#endif

// The board's name: the boot log, the startup event, HA's device model, and the firmware image's board
// marker (core/ota_guard.h), which /update and scripts/ota_upload.py check before installing an image.
constexpr const char* kBoardName = NS_BOARD_ID;

// The photo page's RGB565 buffers (ui/photo.cpp), each a full panel: two decode the next photo while one shows, and
// allow a cross-fade. The 7B has room for one: its 8 MB of PSRAM holds the code and rodata (3.2 MB), the panel's two
// framebuffers (2.46 MB), and leaves about 2.56 MB, short of the 2.46 MB contiguous that two more 1024x600 frames
// need beside everything else. With two asked for there, the second never came, so no photo was ever drawn or acked
// (2026-12-20). With one, the next photo is decoded into it and shown at the dip's dark point.
// The Pi (NS_BOARD_RPI_HDMI) has the memory for two, so it cross-fades like the 800x480 boards.
#if defined(NS_BOARD_RPI_HDMI)
constexpr int kPhotoBuffers = 2;
#else
constexpr int kPhotoBuffers = kDisplayWidth * kDisplayHeight > 800 * 480 ? 1 : 2;
#endif

constexpr int kEuWidth = 480;
constexpr int kEuHeight = 320;

// EU size -> panel px.
constexpr int S(int eu_px) { return eu_px * kEuScaleNum / kEuScaleDen; }
// Left/right margin that centres the scaled EU grid on the panel.
constexpr int kSideMargin = (kDisplayWidth - S(kEuWidth)) / 2;
// EU x coordinate -> panel x (adds the side margin).
constexpr int X(int eu_x) { return kSideMargin + S(eu_x); }
// A size drawn in px for the 4.3" panel (the setup screens, the colour wheel) -> this panel's px.
// The identity on the 4.3"; x1.25 on the 7".
constexpr int P(int px_800x480) { return px_800x480 * kDisplayHeight / 480; }

static_assert(S(kEuHeight) <= kDisplayHeight && S(kEuWidth) <= kDisplayWidth, "EU grid must fit the panel");

// ---- List-page density (the home, grid and entities pages) ----
// Every page above is drawn at the board's fixed scale. The list pages instead use a Scale chosen by the screen's
// density setting (Homespeak's `density:`, protocol 2 screen key 5), so their tiles keep about the same physical size
// on every panel and a bigger panel shows more of them, not bigger ones. The canvas (w x h EU) grows with the panel;
// at the 4.3"'s comfortable density it is exactly the fixed grid above, so the 800x480 boards look as before.
//
//   panel     density       scale   canvas (EU)  side margin   physical size of 1 EU
//   800x480   comfortable   3/2     480 x 320    40 px         0.178 mm on the 4.3"
//   800x480   compact       5/4     608 x 384    20 px         0.148 mm
//   1024x600  comfortable   6/5     800 x 500    32 px         0.182 mm (the 4.3"'s size)
//   1024x600  compact       1/1     960 x 600    32 px         0.151 mm
enum class Density : unsigned char { Comfortable = 0, Compact = 1 };
// The home page's layout (Homespeak's `home_layout:`, screen key 6): the clock over a row of tiles, or the clock and
// status chips on the left with the tiles on the right.
enum class HomeLayout : unsigned char { Classic = 0, Split = 1 };

struct Scale {
  int num = kEuScaleNum, den = kEuScaleDen;
  int w = kEuWidth, h = kEuHeight;  // the canvas, EU
  int margin = kSideMargin;        // px left and right of the canvas
  // EU -> px, EU x -> panel x.
  constexpr int s(int eu) const { return eu * num / den; }
  constexpr int x(int eu) const { return margin + s(eu); }
};

constexpr Scale list_scale(Density d) {
#if defined(NS_GEOMETRY_1024X600)
  return d == Density::Compact ? Scale{1, 1, 960, 600, 32} : Scale{6, 5, 800, 500, 32};
#else
  return d == Density::Compact ? Scale{5, 4, 608, 384, 20} : Scale{};
#endif
}
static_assert(list_scale(Density::Comfortable).x(list_scale(Density::Comfortable).w) + list_scale(Density::Comfortable).margin == kDisplayWidth &&
                  list_scale(Density::Comfortable).s(list_scale(Density::Comfortable).h) == kDisplayHeight,
              "the comfortable canvas must fill the panel");
static_assert(list_scale(Density::Compact).x(list_scale(Density::Compact).w) + list_scale(Density::Compact).margin == kDisplayWidth &&
                  list_scale(Density::Compact).s(list_scale(Density::Compact).h) == kDisplayHeight,
              "the compact canvas must fill the panel");
