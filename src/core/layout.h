// Copyright (c) 2026 TaskTask LLC
// SPDX-License-Identifier: MIT
#pragma once
// Layout maths for the entity pages, in EU units (the 480x320 NSPanel grid the UI scales;
// core/screen.h). Pixel figures in the comments are for the 4.3" panel (1.5x).
#include <cstddef>

#include "core/screen.h"

struct Rect {
  int x = 0, y = 0, w = 0, h = 0;
};

// The title bar. Its home/back (and right-hand nav) buttons are visible tiles held clear of the
// enclosure bezel's lip: the left tile lines up with the grid's left edge, 16 px below the top.
constexpr int kTitleH = 52;  // EU; 78 px
// The left nav tile; the right one mirrors it. Its touch area runs from it to the panel's corner.
constexpr Rect kNavTile{5, 11, 56, 40};  // 84 x 60 px at (47, 16)
// The header owns every touch above kNavHitBottom (the nav touch areas end there). Between it and
// kBodyTop is a dead band where a press does nothing: a finger reaching for the corner home button
// lands lower than aimed, and must not press the tile under it. Content starts at kBodyTop.
constexpr int kNavHitBottom = 54;  // EU; 81 px, 4 px below the nav tile
constexpr int kBodyTop = 72;       // EU; 108 px, a 27 px dead band
constexpr int kBodyH = 320 - kBodyTop - 4;  // EU height of the page body

// Where a press on a page with a title bar landed, by panel y (px).
enum class TouchZone { Header, DeadBand, Body };
TouchZone touch_zone(int panel_y);
// The shown page's title bar was drawn at scale `sc` (the list pages' density, core/screen.h): touch_zone uses its
// edges. Every title bar sets it; the default is the fixed scale.
void set_header_scale(const Scale& sc);

// ---- Reflowing list pages (the grid and entities pages, at a density's Scale) ----
// A grid page: as many columns and rows of tiles as fit in the body area (EU), each at least kMinTileW x
// kMinTileH, filling the area. The fixed 4.3" grid (470 x 244) gives the 3 x 2 it always had.
constexpr int kGridGap = 10;
constexpr int kMinTileW = 140, kMinTileH = 110;
struct GridPlan {
  int cols = 3, rows = 2;
};
GridPlan grid_plan(int area_w, int area_h);

// An entities page of `slots` items: rows kEntityRowH tall (the 4.3"'s). A long list (more than the 4.3"'s four rows)
// goes to two columns once the body is wide enough for two rows side by side (kTwoColumnW); the first column fills
// top down, then the second. With covers the rows
// grow into the free height (at most 4 a column), as before. `rows` is rows per column; the page holds cols x rows.
constexpr int kEntityRowH = kBodyH / 4;  // 61 EU
constexpr int kTwoColumnW = 760;
constexpr int kColumnGap = 20;
constexpr int kOneColumnRows = 4;  // a list longer than this is long
struct EntityPlan {
  int cols = 1, rows = 4, row_h = kEntityRowH, col_w = 0;
};
EntityPlan entity_plan(int area_w, int area_h, size_t slots, bool covers);

// A grid of cols x rows tiles filling `area` with `gap` between them (the visible tiles: the first
// row's top is area.y).
Rect grid_tile(const Rect& area, int cols, int rows, int col, int row, int gap = 10);
// The panel y (px) the title text is centred on: the tile's middle.
constexpr int kTitleMidY = S(kNavTile.y + kNavTile.h / 2);

// cardEntities rows: with fewer than `max_rows` slots the rows grow to fill the body.
int entity_row_height(size_t slots, int body_h, size_t max_rows = 4);

// A cover row's up/stop/down buttons, right-aligned in a row of row_w x row_h (row coordinates).
// label_w is what is left for the icon and name on the left.
struct CoverRow {
  Rect button[3];
  int label_w = 0;
};
CoverRow cover_row(int row_w, int row_h);

// A page of covers only, at most kMaxCoverColumns of them: one column per cover, with a header
// (icon and name) over a stack of up / stop / down filling the height. Up and down are the tallest.
constexpr size_t kMaxCoverColumns = 3;
struct CoverColumn {
  Rect header;
  Rect button[3];  // up, stop, down
};
// `area` is the page body; n is 1..kMaxCoverColumns.
CoverColumn cover_column(const Rect& area, size_t n, size_t index);

// The simplified climate page under the title bar: a status line, the setpoint between big
// - and + buttons, then On/Off and Mode side by side along the bottom.
struct ThermoLayout {
  Rect status, minus, setpoint, plus, power, mode;
};
ThermoLayout thermo_layout();

// The mode screen: n mode buttons in `area`, in a grid that keeps each button large.
Rect mode_button(const Rect& area, size_t n, size_t index);
