// Copyright (c) 2026 TaskTask LLC
// SPDX-License-Identifier: MIT
#pragma once
// Layout maths for cardData (the lab wall screen's data pages). Unlike the entity pages these use the
// whole panel, in px designed for 800x480 and scaled with P() (core/screen.h). Portable, so tested
// natively with the same numbers the UI draws with.
#include <cstddef>
#include <string_view>
#include <vector>

#include "core/layout.h"
#include "core/screen.h"

namespace data_layout {

constexpr int kHeaderH = P(56);  // title, page dots, problem badge, clock
constexpr int kMargin = P(16);
constexpr int kGap = P(12);
constexpr int kBodyTop = P(68);

// The area under the header strip that the sections share.
constexpr Rect body() {
  return Rect{kMargin, kBodyTop, kDisplayWidth - 2 * kMargin, kDisplayHeight - kBodyTop - kMargin};
}

// Where each of the page's sections goes. fixed_h[i] > 0 is a section that wants that height when it
// shares a column with others (a row of stat tiles); 0 takes an equal share of what is left.
//
//   full        sections stacked top to bottom
//   top-bottom  section 0 across the top, the rest side by side under it
//   columns     the last section in the right half, the others stacked in the left half
//   columns-60  the same with a 60/40 split
//   grid        2x2 with a 60/40 column split (0 top left, 1 top right, 2 bottom left, 3 bottom right);
//               three sections: the third spans the bottom row
std::vector<Rect> sections(std::string_view layout, const std::vector<int>& fixed_h, Rect area = body());

// Stat tiles: one row's height, with and without a sparkline.
constexpr int kTileH = P(88);
constexpr int kTileTrendH = P(150);
// Columns for n stat tiles when the add-on gives none (0): one row up to four.
int stat_columns(size_t n, int columns);
// The height a stats section wants: its rows of tiles.
int stats_height(size_t n, int columns, bool trend);

// Status rows: a section's title line, then rows filling the rest. rows_per_column rows fit.
constexpr int kSectionTitleH = P(44);
constexpr int kStatusRowMax = P(40);
constexpr int kStatusRowMin = P(28);
struct StatusGrid {
  int columns = 1, rows = 0, row_h = 0, col_w = 0;
};
// n rows in a section of w x h (inside its padding), in `columns` columns (0 = one, or two when
// they do not fit in one and the section is wide enough).
StatusGrid status_grid(size_t n, int columns, int w, int h);

}  // namespace data_layout
