// Copyright (c) 2026 TaskTask LLC
// SPDX-License-Identifier: MIT
#include "core/data_layout.h"

#include <algorithm>

namespace data_layout {
namespace {

// Stacks `idx` top to bottom in `a`: fixed heights first, the rest share what is left. When every
// section is fixed they stretch in proportion to fill the column.
void stack(const Rect& a, const std::vector<size_t>& idx, const std::vector<int>& fixed_h, std::vector<Rect>& out) {
  if (idx.empty()) return;
  const int avail = a.h - kGap * static_cast<int>(idx.size() - 1);
  int fixed = 0;
  int flex = 0;
  for (size_t i : idx) {
    const int f = i < fixed_h.size() ? fixed_h[i] : 0;
    if (f > 0) {
      fixed += f;
    } else {
      ++flex;
    }
  }
  int y = a.y;
  for (size_t n = 0; n < idx.size(); ++n) {
    const size_t i = idx[n];
    const int f = i < fixed_h.size() ? fixed_h[i] : 0;
    int h;
    if (flex == 0) {
      h = fixed > 0 ? avail * f / fixed : avail / static_cast<int>(idx.size());
    } else if (f > 0 && fixed < avail) {
      h = f;
    } else if (f > 0) {
      h = avail * f / (fixed + 1);  // no room left for the flexible ones; squeeze in proportion
    } else {
      h = std::max(0, avail - fixed) / flex;
    }
    if (n + 1 == idx.size()) h = a.y + a.h - y;  // the last one takes the rounding
    out[i] = Rect{a.x, y, a.w, h};
    y += h + kGap;
  }
}

// Side by side, equal widths.
void row(const Rect& a, const std::vector<size_t>& idx, std::vector<Rect>& out) {
  if (idx.empty()) return;
  const int n = static_cast<int>(idx.size());
  const int w = (a.w - kGap * (n - 1)) / n;
  for (int k = 0; k < n; ++k) {
    const int x = a.x + k * (w + kGap);
    out[idx[k]] = Rect{x, a.y, k + 1 == n ? a.x + a.w - x : w, a.h};
  }
}

std::vector<size_t> range(size_t from, size_t to) {
  std::vector<size_t> v;
  for (size_t i = from; i < to; ++i) v.push_back(i);
  return v;
}

}  // namespace

std::vector<Rect> sections(std::string_view layout, const std::vector<int>& fixed_h, Rect a) {
  const size_t n = std::min<size_t>(fixed_h.size(), 4);
  std::vector<Rect> out(n);
  if (n == 0) return out;
  if (n == 1) {
    out[0] = a;
    return out;
  }
  if (layout == "top-bottom") {
    const int top = fixed_h[0] > 0 ? std::min(fixed_h[0], a.h * 2 / 3) : a.h * 2 / 5;
    out[0] = Rect{a.x, a.y, a.w, top};
    row(Rect{a.x, a.y + top + kGap, a.w, a.h - top - kGap}, range(1, n), out);
  } else if (layout == "columns" || layout == "columns-60") {
    const int left = (a.w - kGap) * (layout == "columns" ? 50 : 60) / 100;
    stack(Rect{a.x, a.y, left, a.h}, range(0, n - 1), fixed_h, out);
    stack(Rect{a.x + left + kGap, a.y, a.w - left - kGap, a.h}, {n - 1}, fixed_h, out);
  } else if (layout == "grid") {
    const int left = (a.w - kGap) * 60 / 100;
    const int right_x = a.x + left + kGap;
    const int right_w = a.w - left - kGap;
    const int top = (a.h - kGap) / 2;
    const int bottom_y = a.y + top + kGap;
    const int bottom_h = a.h - top - kGap;
    if (n == 2) {
      out[0] = Rect{a.x, a.y, left, a.h};
      out[1] = Rect{right_x, a.y, right_w, a.h};
    } else {
      out[0] = Rect{a.x, a.y, left, top};
      out[1] = Rect{right_x, a.y, right_w, top};
      if (n == 3) {
        out[2] = Rect{a.x, bottom_y, a.w, bottom_h};
      } else {
        out[2] = Rect{a.x, bottom_y, left, bottom_h};
        out[3] = Rect{right_x, bottom_y, right_w, bottom_h};
      }
    }
  } else {  // full
    stack(a, range(0, n), fixed_h, out);
  }
  return out;
}

int stat_columns(size_t n, int columns) {
  if (columns > 0) return std::min(columns, 4);
  return static_cast<int>(std::clamp<size_t>(n, 1, 4));
}

int stats_height(size_t n, int columns, bool trend) {
  if (n == 0) return 0;
  const int cols = stat_columns(n, columns);
  const int rows = static_cast<int>((n + cols - 1) / cols);
  return rows * (trend ? kTileTrendH : kTileH) + (rows - 1) * kGap;
}

StatusGrid status_grid(size_t n, int columns, int w, int h) {
  StatusGrid g;
  if (n == 0 || h <= 0) return g;
  const int rows_one = std::max(1, h / kStatusRowMin);
  if (columns > 0) {
    g.columns = std::min(columns, 2);
  } else {
    g.columns = (static_cast<int>(n) > rows_one && w >= P(500)) ? 2 : 1;
  }
  g.rows = static_cast<int>((n + g.columns - 1) / g.columns);
  g.rows = std::min(g.rows, rows_one);  // what does not fit is not drawn
  g.row_h = std::clamp(h / std::max(1, g.rows), 0, kStatusRowMax);
  const int col_gap = P(32);
  g.col_w = (w - col_gap * (g.columns - 1)) / g.columns;
  return g;
}

}  // namespace data_layout
