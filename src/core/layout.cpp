// Copyright (c) 2026 TaskTask LLC
// SPDX-License-Identifier: MIT
#include "core/layout.h"

#include <algorithm>

#include "core/screen.h"

namespace {
int g_hit_bottom = S(kNavHitBottom);
int g_body_top = S(kBodyTop);
}  // namespace

TouchZone touch_zone(int panel_y) {
  if (panel_y < g_hit_bottom) return TouchZone::Header;
  if (panel_y < g_body_top) return TouchZone::DeadBand;
  return TouchZone::Body;
}

void set_header_scale(const Scale& sc) {
  g_hit_bottom = sc.s(kNavHitBottom);
  g_body_top = sc.s(kBodyTop);
}

Rect grid_tile(const Rect& area, int cols, int rows, int col, int row, int gap) {
  cols = std::max(cols, 1);
  rows = std::max(rows, 1);
  const int w = (area.w - (cols - 1) * gap) / cols;
  const int h = (area.h - (rows - 1) * gap) / rows;
  return {area.x + col * (w + gap), area.y + row * (h + gap), w, h};
}

int entity_row_height(size_t slots, int body_h, size_t max_rows) {
  const size_t n = std::clamp<size_t>(slots, 1, max_rows);
  return body_h / static_cast<int>(n);
}

GridPlan grid_plan(int area_w, int area_h) {
  GridPlan g;
  g.cols = std::max(1, (area_w + kGridGap) / (kMinTileW + kGridGap));
  g.rows = std::max(1, (area_h + kGridGap) / (kMinTileH + kGridGap));
  return g;
}

EntityPlan entity_plan(int area_w, int area_h, size_t slots, bool covers) {
  EntityPlan e;
  const int n = std::max(1, static_cast<int>(slots));
  e.cols = area_w >= kTwoColumnW && n > kOneColumnRows ? 2 : 1;
  e.col_w = (area_w - (e.cols - 1) * kColumnGap) / e.cols;
  const int fit = std::max(4, area_h / kEntityRowH);  // rows that fit in one column at the fixed height
  e.rows = std::min((n + e.cols - 1) / e.cols, fit);
  // Rows keep the fixed height, except that a page with covers lets them grow into the free height (as before,
  // at most 4 rows a column then), so the cover buttons are bigger.
  e.row_h = covers ? area_h / std::min(e.rows, 4) : kEntityRowH;
  if (covers) e.rows = std::min(e.rows, 4);
  return e;
}

CoverRow cover_row(int row_w, int row_h) {
  constexpr int kW = 80, kGap = 12, kMargin = 2, kMaxH = 110, kLabelGap = 10;
  CoverRow r;
  const int h = std::min(row_h - 2 * kMargin, kMaxH);
  const int y = (row_h - h) / 2;
  int x = row_w - kMargin - 3 * kW - 2 * kGap;
  for (auto& b : r.button) {
    b = {x, y, kW, h};
    x += kW + kGap;
  }
  r.label_w = std::max(0, r.button[0].x - kLabelGap);
  return r;
}

CoverColumn cover_column(const Rect& area, size_t n, size_t index) {
  constexpr int kColGap = 16, kHeaderH = 32, kStackGap = 10;
  constexpr int kBig = 3, kSmall = 2;  // up : stop : down = 3 : 2 : 3
  n = std::clamp<size_t>(n, 1, kMaxCoverColumns);
  const int cols = static_cast<int>(n);
  const int w = (area.w - (cols - 1) * kColGap) / cols;
  const int x = area.x + static_cast<int>(index) * (w + kColGap);
  CoverColumn c;
  c.header = {x, area.y, w, kHeaderH};
  const int stack_y = area.y + kHeaderH;
  const int stack_h = area.h - kHeaderH;
  const int unit = (stack_h - 2 * kStackGap) / (2 * kBig + kSmall);
  const int big = unit * kBig;
  const int small = stack_h - 2 * kStackGap - 2 * big;  // stop takes the rounding
  c.button[0] = {x, stack_y, w, big};
  c.button[1] = {x, stack_y + big + kStackGap, w, small};
  c.button[2] = {x, stack_y + big + kStackGap + small + kStackGap, w, big};
  return c;
}

ThermoLayout thermo_layout() {
  ThermoLayout l;
  // Body 72..316 EU: status 28, -/+ 112 tall, On/Off and Mode 86 tall along the bottom.
  l.status = {10, kBodyTop, 460, 28};
  l.minus = {10, 106, 120, 112};
  l.setpoint = {140, 106, 200, 112};
  l.plus = {350, 106, 120, 112};
  l.power = {10, 228, 225, 86};
  l.mode = {245, 228, 225, 86};
  return l;
}

Rect mode_button(const Rect& area, size_t n, size_t index) {
  constexpr int kGap = 10;
  n = std::max<size_t>(n, 1);
  const int cols = n <= 3 ? static_cast<int>(n) : (n == 4 ? 2 : (n <= 6 ? 3 : 4));
  const int rows = (static_cast<int>(n) + cols - 1) / cols;
  const int w = (area.w - (cols - 1) * kGap) / cols;
  const int h = (area.h - (rows - 1) * kGap) / rows;
  const int c = static_cast<int>(index) % cols, r = static_cast<int>(index) / cols;
  return {area.x + c * (w + kGap), area.y + r * (h + kGap), w, h};
}
