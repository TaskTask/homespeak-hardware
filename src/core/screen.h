#pragma once
// Panel geometry for the board the firmware is built for (platformio.ini picks the board):
//
//   nightstand     Sunton ESP32-8048S043C, 4.3" 800x480  (the default)
//   nightstand-7b  Waveshare ESP32-S3-Touch-LCD-7B, 7" 1024x600  (-DNS_BOARD_WAVESHARE_7B)
//   crowpanel-7    Elecrow CrowPanel 7.0, 7" 800x480, 4 MB flash  (-DNS_BOARD_CROWPANEL_7)
//
// Pages are laid out on the NSPanel EU grid (480x320) and scaled to fill the panel's height:
// 1.5x (720x480, 40 px side margins) on the 4.3", 1.875x (900x600, 62 px side margins) on the 7".
// Backgrounds fill the whole panel; only the layout grid is inset. Portable (no LVGL), so the
// layout maths and its tests use the same numbers as the UI.

#if defined(NS_BOARD_WAVESHARE_7B)
constexpr int kDisplayWidth = 1024;
constexpr int kDisplayHeight = 600;
constexpr int kEuScaleNum = 15;  // 320 EU -> 600 px
constexpr int kEuScaleDen = 8;
#define NS_BOARD_ID "waveshare-7b"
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
