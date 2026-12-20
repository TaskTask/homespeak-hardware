// Copyright (c) 2026 TaskTask LLC
// SPDX-License-Identifier: MIT
// cardData: the lab wall screen's read-only data pages (docs/lab-wall-screen.md). A header strip
// (title, page dots, problem badge, clock) over up to four sections: stat tiles, status lists, a
// trend, gauges and the problems list. The add-on formats every value and picks every level; this
// only lays out (core/data_layout.h) and draws. Nothing is touchable but the badge, the swipe and, on a page
// opened from a button (not in the carousel), its back tile.
//
// A section is redrawn on its own when the add-on sends it again (sectionUpd / trendUpd); only a
// new header rebuilds the page.
#include <algorithm>
#include <cstdlib>
#include <cstring>

#include "core/clock_source.h"
#include "core/data_layout.h"
#include "core/protocol.h"
#include "ui/ui_internal.h"

namespace ui {
namespace {

namespace dl = data_layout;

// Status colours: the theme's (ui/theme.h; "classic" has the add-on's mockup colours).
lv_color_t c_good() { return theme_ok(); }
lv_color_t c_warn() { return theme_warn(); }
lv_color_t c_serious() { return theme_serious(); }
lv_color_t c_critical() { return theme_bad(); }
lv_color_t c_faint() { return theme_text_faint(); }
lv_color_t c_grid() { return theme_line(); }

constexpr uint32_t kCheckCircle = 0xF05E0;
constexpr uint32_t kAlertCircle = 0xF0028;
constexpr uint32_t kCloseCircle = 0xF0159;
constexpr uint32_t kHelpCircle = 0xF02D7;
constexpr uint32_t kInformationOutline = 0xF02FD;
constexpr uint32_t kAlertIcon = 0xF0026;

lv_color_t level_color(int level, lv_color_t none) {
  switch (level) {
    case 0: return c_good();
    case 1: return c_warn();
    case 2: return c_serious();
    case 3: return c_critical();
    default: return none;
  }
}

uint32_t level_icon(int level) {
  switch (level) {
    case 0: return kCheckCircle;
    case 1: return kAlertCircle;
    case 2: return kAlertIcon;
    default: return kCloseCircle;
  }
}

int severity_level(const std::string& s) {
  if (s == "critical") return 3;
  if (s == "serious") return 2;
  if (s == "warning") return 1;
  return -1;  // note
}

// What the page shows, for the section and clock updates that follow the build.
struct Shown {
  lv_obj_t* root = nullptr;  // the page's root box; its deletion clears all of this
  lv_obj_t* section[4] = {};
  uint32_t rev[4] = {};
  Rect rect[4];
  int fixed[4] = {};  // the height each section asked for when the page was laid out
  size_t n = 0;
  lv_obj_t* time = nullptr;
  lv_obj_t* ampm = nullptr;
};
Shown g;

void root_deleted_cb(lv_event_t* e) {
  if (lv_event_get_target_obj(e) == g.root) g = Shown{};
}

lv_obj_t* surface(lv_obj_t* parent, int x, int y, int w, int h, lv_color_t color, int radius = P(12)) {
  lv_obj_t* o = ui_box(parent, x, y, w, h);
  lv_obj_set_style_bg_color(o, color, 0);
  lv_obj_set_style_bg_opa(o, LV_OPA_COVER, 0);
  lv_obj_set_style_radius(o, radius, 0);
  return o;
}

lv_obj_t* label_at(lv_obj_t* parent, const lv_font_t* f, lv_color_t c, const std::string& text, lv_align_t align, int x,
                   int y) {
  lv_obj_t* l = ui_label(parent, f, c, text.c_str());
  lv_obj_align(l, align, x, y);
  return l;
}

// A label cut to `w` px with an ellipsis.
lv_obj_t* label_clip(lv_obj_t* parent, const lv_font_t* f, lv_color_t c, const std::string& text, int w) {
  lv_obj_t* l = ui_label(parent, f, c, text.c_str());
  lv_label_set_long_mode(l, LV_LABEL_LONG_MODE_DOTS);
  lv_obj_set_size(l, std::max(w, 1), lv_font_get_line_height(f));  // one line, cut with an ellipsis
  return l;
}

// ---------------------------------------------------------------- sparklines and trend charts

// Owned by its object (freed on delete): the points never point into PanelState, which a trendUpd
// can reallocate before the next redraw.
struct Spark {
  lv_color_t line, fill;
  bool grid = false;
  bool dot = true;
  uint16_t n = 0;
  int16_t v[1];  // n points, 0..255 or -1
};

void spark_draw_cb(lv_event_t* e) {
  lv_obj_t* obj = lv_event_get_target_obj(e);
  const auto* s = static_cast<const Spark*>(lv_event_get_user_data(e));
  lv_layer_t* layer = lv_event_get_layer(e);
  lv_area_t a;
  lv_obj_get_coords(obj, &a);
  const int32_t x0 = a.x1, y0 = a.y1, w = lv_area_get_width(&a) - 1, h = lv_area_get_height(&a) - 1;
  if (s->grid) {
    lv_draw_line_dsc_t g;
    lv_draw_line_dsc_init(&g);
    g.color = c_grid();
    g.width = 1;
    for (int k = 0; k <= 2; ++k) {
      const int32_t y = y0 + h * k / 2;
      g.p1 = {x0, y};
      g.p2 = {x0 + w, y};
      lv_draw_line(layer, &g);
    }
  }
  if (s->n < 2) return;
  auto px = [&](int i) { return static_cast<int32_t>(x0 + static_cast<int64_t>(w) * i / (s->n - 1)); };
  auto py = [&](int i) { return static_cast<int32_t>(y0 + h - static_cast<int64_t>(h) * s->v[i] / 255); };
  const int32_t base = y0 + h;
  lv_draw_triangle_dsc_t t;
  lv_draw_triangle_dsc_init(&t);
  t.color = s->fill;
  t.opa = LV_OPA_COVER;
  for (int i = 0; i + 1 < s->n; ++i) {
    if (s->v[i] < 0 || s->v[i + 1] < 0) continue;
    const int32_t xa = px(i), xb = px(i + 1), ya = py(i), yb = py(i + 1);
    t.p[0] = {xa, ya};
    t.p[1] = {xb, yb};
    t.p[2] = {xb, base};
    lv_draw_triangle(layer, &t);
    t.p[0] = {xa, ya};
    t.p[1] = {xb, base};
    t.p[2] = {xa, base};
    lv_draw_triangle(layer, &t);
  }
  lv_draw_line_dsc_t l;
  lv_draw_line_dsc_init(&l);
  l.color = s->line;
  l.width = std::max(2, P(2));
  l.round_start = 1;
  l.round_end = 1;
  int last = -1;
  for (int i = 0; i + 1 < s->n; ++i) {
    if (s->v[i] < 0 || s->v[i + 1] < 0) continue;
    l.p1 = {px(i), py(i)};
    l.p2 = {px(i + 1), py(i + 1)};
    lv_draw_line(layer, &l);
  }
  for (int i = s->n - 1; i >= 0; --i) {
    if (s->v[i] >= 0) {
      last = i;
      break;
    }
  }
  if (s->dot && last >= 0) {
    const int32_t r = P(4);
    lv_area_t d{px(last) - r, py(last) - r, px(last) + r, py(last) + r};
    lv_draw_rect_dsc_t rd;
    lv_draw_rect_dsc_init(&rd);
    rd.radius = LV_RADIUS_CIRCLE;
    rd.bg_color = s->line;
    rd.border_color = theme_surface();
    rd.border_width = 2;
    lv_draw_rect(layer, &rd, &d);
  }
}

void spark_free_cb(lv_event_t* e) { std::free(lv_event_get_user_data(e)); }

lv_obj_t* sparkline(lv_obj_t* parent, int x, int y, int w, int h, const DataTrend& t, lv_color_t color, bool grid) {
  lv_obj_t* o = ui_box(parent, x, y, w, h);
  lv_obj_set_style_pad_all(o, 0, 0);
  // The end dot and the line's caps reach a little outside the box.
  lv_obj_set_ext_draw_size(o, P(6));
  const size_t n = std::min<size_t>(t.points.size(), 240);
  auto* s = static_cast<Spark*>(std::calloc(1, sizeof(Spark) + n * sizeof(int16_t)));
  if (s == nullptr) return o;
  s->line = color;
  s->fill = lv_color_mix(color, theme_surface(), LV_OPA_20 + 8);
  s->grid = grid;
  s->n = static_cast<uint16_t>(n);
  for (size_t i = 0; i < n; ++i) s->v[i] = t.points[i];
  lv_obj_add_event_cb(o, spark_draw_cb, LV_EVENT_DRAW_MAIN, s);
  lv_obj_add_event_cb(o, spark_free_cb, LV_EVENT_DELETE, s);
  return o;
}

const DataTrend* trend_of(const DataSection& s, size_t item) {
  if (item >= s.trends.size() || s.trends[item].points.size() < 2) return nullptr;
  return &s.trends[item];
}

// ---------------------------------------------------------------- the six pieces

// A value with its unit beside it, small, on the same baseline.
void value_unit(lv_obj_t* parent, int x, int y, const std::string& value, const std::string& unit, int vpx,
                lv_color_t color) {
  lv_obj_t* v = label_at(parent, ui_font_medium(vpx), color, value, LV_ALIGN_TOP_LEFT, x, y);
  if (unit.empty()) return;
  lv_obj_t* u = ui_label(parent, ui_font(P(20)), theme_text_dim(), unit.c_str());
  lv_obj_update_layout(v);
  lv_obj_align_to(u, v, LV_ALIGN_OUT_RIGHT_BOTTOM, P(6), -vpx / 7);
}

void stat_tile(lv_obj_t* parent, const Rect& r, const DataItem& it, const DataTrend* trend) {
  lv_obj_t* t = surface(parent, r.x, r.y, r.w, r.h, theme_surface());
  const bool tall = r.h >= P(130);
  int lx = P(16);
  if (it.icon != 0) {
    lv_obj_t* i = ui_icon(t, P(22), it.icon, theme_text_dim());
    lv_obj_set_pos(i, P(14), P(12));
    lx = P(44);
  }
  const bool flag = it.level >= 1;
  lv_obj_t* name = label_clip(t, ui_font(P(18)), theme_text_dim(), it.label, r.w - lx - (flag ? P(44) : P(14)));
  lv_obj_set_pos(name, lx, P(14));
  if (flag) {
    lv_obj_t* s = ui_icon(t, P(22), level_icon(it.level), level_color(it.level, theme_text()));
    lv_obj_align(s, LV_ALIGN_TOP_RIGHT, -P(14), P(12));
  }
  const int vpx = tall ? P(44) : P(34);
  value_unit(t, P(16), P(38), it.value, it.unit, vpx, theme_text());
  int spark_top = r.h - P(46);
  if (!it.sub.empty()) {
    if (tall) {
      // Under the value, and the sparkline under that.
      lv_obj_t* sub = label_clip(t, ui_font(P(15)), theme_text_dim(), it.sub, r.w - P(32));
      lv_obj_set_pos(sub, P(16), P(38) + vpx + P(2));
      spark_top = std::max(spark_top, P(38) + vpx + P(24));
    } else {
      lv_obj_t* sub = ui_label(t, ui_font(P(16)), theme_text_dim(), it.sub.c_str());
      lv_obj_align(sub, LV_ALIGN_BOTTOM_RIGHT, -P(14), -P(14));
    }
  }
  const int spark_h = r.h - P(12) - spark_top;
  if (tall && it.trend && trend != nullptr && spark_h >= P(14)) {
    sparkline(t, P(14), spark_top, r.w - P(28), spark_h, *trend,
              level_color(it.level >= 1 ? it.level : -1, theme_accent()), false);
  }
}

void build_stats(lv_obj_t* box, const DataSection& s, const Rect& r) {
  const size_t n = s.items.size();
  if (n == 0) return;
  const int cols = dl::stat_columns(n, s.columns);
  const int rows = static_cast<int>((n + cols - 1) / cols);
  const Rect area{0, 0, r.w, r.h};
  for (size_t k = 0; k < n; ++k) {
    const Rect c = grid_tile(area, cols, rows, static_cast<int>(k % cols), static_cast<int>(k / cols), dl::kGap);
    stat_tile(box, c, s.items[k], trend_of(s, k));
  }
}

// A section's own card: its surface, and the title and summary line across the top.
lv_obj_t* section_card(lv_obj_t* box, const DataSection& s, const Rect& r) {
  lv_obj_t* c = surface(box, 0, 0, r.w, r.h, theme_surface());
  const int mid = dl::kSectionTitleH / 2;
  lv_obj_t* sum = nullptr;
  if (!s.summary.empty()) {
    sum = label_at(c, ui_font_medium(P(18)), theme_text(), s.summary, LV_ALIGN_TOP_RIGHT, -P(16), mid - P(11));
    lv_obj_update_layout(sum);
  }
  if (!s.title.empty()) {
    const int sw = sum != nullptr ? lv_obj_get_width(sum) + P(12) : 0;
    lv_obj_t* t = label_clip(c, ui_font(P(18)), theme_text_dim(), s.title, r.w - P(32) - sw);
    lv_obj_set_pos(t, P(16), mid - P(11));
  }
  return c;
}

void status_row(lv_obj_t* parent, int x, int y, int w, int h, const DataItem& it) {
  lv_color_t col = theme_text_dim();
  uint32_t icon = kHelpCircle;
  const char* word = "";
  if (it.state == "up") {
    col = c_good();
    icon = kCheckCircle;
  } else if (it.state == "warn") {
    col = c_warn();
    icon = kAlertCircle;
    word = "Degraded";
  } else if (it.state == "down") {
    col = c_critical();
    icon = kCloseCircle;
    word = "Down";
  } else {
    word = "Unknown";
  }
  const bool up = it.state == "up";
  lv_obj_t* row = ui_box(parent, x, y, w, h);
  lv_obj_t* i = ui_icon(row, P(24), icon, col);
  lv_obj_align(i, LV_ALIGN_LEFT_MID, 0, 0);
  // The detail on the right, then the name gets what is left.
  std::string detail = it.sub;
  // Down and unknown say so beside the detail; a degraded row's detail says why ("412 ms", "detect off").
  if (!up && *word != '\0') {
    if (detail.empty()) {
      detail = word;
    } else if (it.state != "warn") {
      detail = std::string(word) + " \xC2\xB7 " + detail;
    }
  }
  const lv_font_t* name_font = up ? ui_font(P(20)) : ui_font_medium(P(20));
  lv_obj_t* d = ui_label(row, ui_font(P(17)), up ? theme_text_dim() : col, detail.c_str());
  lv_obj_t* n = ui_label(row, name_font, theme_text(), it.label.c_str());
  lv_obj_update_layout(row);
  // Both whole when they fit; otherwise the detail keeps at least 2/5 of the row and the name the rest.
  const int avail = w - P(32) - P(10);
  const int name_w = lv_obj_get_width(n);
  const int dw = std::min<int>(lv_obj_get_width(d), std::max(avail - name_w, avail * 2 / 5));
  lv_label_set_long_mode(d, LV_LABEL_LONG_MODE_DOTS);
  lv_obj_set_size(d, std::max(dw, 1), lv_font_get_line_height(ui_font(P(17))));
  lv_obj_set_style_text_align(d, LV_TEXT_ALIGN_RIGHT, 0);
  lv_obj_align(d, LV_ALIGN_RIGHT_MID, 0, 0);
  lv_label_set_long_mode(n, LV_LABEL_LONG_MODE_DOTS);
  lv_obj_set_size(n, std::max(1, std::min(name_w, avail - dw)), lv_font_get_line_height(name_font));
  lv_obj_align(n, LV_ALIGN_LEFT_MID, P(32), 0);
}

void build_status(lv_obj_t* box, const DataSection& s, const Rect& r) {
  lv_obj_t* c = section_card(box, s, r);
  const int pad = P(16);
  const int top = dl::kSectionTitleH;
  const dl::StatusGrid g = dl::status_grid(s.items.size(), s.columns, r.w - 2 * pad, r.h - top - P(8));
  const size_t shown = static_cast<size_t>(g.rows) * g.columns;
  for (size_t k = 0; k < s.items.size() && k < shown; ++k) {
    const int col = static_cast<int>(k) / g.rows;
    const int row = static_cast<int>(k) % g.rows;
    status_row(c, pad + col * (g.col_w + P(32)), top + row * g.row_h, g.col_w, g.row_h, s.items[k]);
  }
}

void gauge(lv_obj_t* parent, int cx, int top, int radius, const DataItem& it) {
  const int d = radius * 2;
  const int thick = std::max(P(10), radius / 4);
  lv_obj_t* a = lv_arc_create(parent);
  lv_obj_remove_style_all(a);
  lv_obj_set_size(a, d, d);
  lv_obj_set_pos(a, cx - radius, top);
  lv_arc_set_bg_angles(a, 150, 30);
  lv_arc_set_rotation(a, 0);
  lv_arc_set_range(a, 0, 1000);
  lv_arc_set_value(a, std::clamp(it.permille, 0, 1000));
  lv_obj_remove_flag(a, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_set_style_arc_width(a, thick, LV_PART_MAIN);
  lv_obj_set_style_arc_color(a, c_grid(), LV_PART_MAIN);
  lv_obj_set_style_arc_rounded(a, true, LV_PART_MAIN);
  lv_obj_set_style_arc_width(a, thick, LV_PART_INDICATOR);
  lv_obj_set_style_arc_color(a, level_color(it.level >= 1 ? it.level : -1, theme_accent()), LV_PART_INDICATOR);
  lv_obj_set_style_arc_rounded(a, true, LV_PART_INDICATOR);
  if (it.permille < 0) lv_obj_set_style_arc_opa(a, LV_OPA_TRANSP, LV_PART_INDICATOR);
  const int vpx = std::clamp(radius * 3 / 4, P(22), P(40));
  lv_obj_t* v = ui_label(parent, ui_font_medium(vpx), theme_text(), it.value.c_str());
  lv_obj_align(v, LV_ALIGN_TOP_LEFT, 0, 0);
  lv_obj_update_layout(v);
  lv_obj_set_pos(v, cx - lv_obj_get_width(v) / 2, top + radius - vpx * 2 / 3);
  if (!it.unit.empty()) {
    lv_obj_t* u = ui_label(parent, ui_font(P(17)), theme_text_dim(), it.unit.c_str());
    lv_obj_update_layout(u);
    lv_obj_set_pos(u, cx - lv_obj_get_width(u) / 2, top + radius + vpx / 3 + P(2));
  }
  const int label_y = top + d - radius / 3;
  if (!it.label.empty()) {
    lv_obj_t* l = ui_label(parent, ui_font(P(18)), theme_text_dim(), it.label.c_str());
    lv_obj_update_layout(l);
    lv_obj_set_pos(l, cx - lv_obj_get_width(l) / 2, label_y);
  }
  if (!it.sub.empty()) {
    lv_obj_t* l = ui_label(parent, ui_font(P(15)), c_faint(), it.sub.c_str());
    lv_obj_update_layout(l);
    lv_obj_set_pos(l, cx - lv_obj_get_width(l) / 2, label_y + P(22));
  }
}

void build_gauges(lv_obj_t* box, const DataSection& s, const Rect& r) {
  lv_obj_t* c = section_card(box, s, r);
  const size_t n = std::min<size_t>(s.items.size(), 4);
  if (n == 0) return;
  const int top = s.title.empty() && s.summary.empty() ? P(12) : dl::kSectionTitleH - P(4);
  const int cell = r.w / static_cast<int>(n);
  // The arc, then label and sub-line under it (P(48)) must fit the height.
  const int radius = std::max(P(24), std::min(cell / 2 - P(14), (r.h - top - P(48)) * 10 / 17));
  for (size_t k = 0; k < n; ++k) gauge(c, cell * static_cast<int>(k) + cell / 2, top, radius, s.items[k]);
}

void build_trend(lv_obj_t* box, const DataSection& s, const Rect& r) {
  lv_obj_t* c = surface(box, 0, 0, r.w, r.h, theme_surface());
  if (s.items.empty()) return;
  const DataItem& it = s.items[0];
  int lx = P(16);
  if (it.icon != 0) {
    lv_obj_t* i = ui_icon(c, P(22), it.icon, theme_text_dim());
    lv_obj_set_pos(i, P(14), P(12));
    lx = P(44);
  }
  std::string title = it.label;
  if (!s.title.empty()) title = s.title;
  lv_obj_t* t = label_clip(c, ui_font(P(18)), theme_text_dim(), title, r.w - lx - P(16));
  lv_obj_set_pos(t, lx, P(14));
  const lv_color_t col = level_color(it.level >= 1 ? it.level : -1, theme_accent());
  value_unit(c, P(16), P(38), it.value, it.unit, P(44), it.level >= 1 ? col : theme_text());
  if (!it.sub.empty()) label_at(c, ui_font(P(16)), theme_text_dim(), it.sub, LV_ALIGN_TOP_RIGHT, -P(16), P(46));
  if (!it.stat2.empty()) label_at(c, ui_font(P(16)), theme_text_dim(), it.stat2, LV_ALIGN_TOP_RIGHT, -P(16), P(68));
  const int chart_top = P(100);
  const int chart_h = r.h - chart_top - P(30);
  if (chart_h < P(24)) return;
  const DataTrend* tr = trend_of(s, 0);
  if (tr != nullptr) {
    sparkline(c, P(16), chart_top, r.w - P(32), chart_h, *tr, col, true);
  } else {
    lv_obj_t* none = ui_label(c, ui_font(P(16)), c_faint(), "No history yet");
    lv_obj_align(none, LV_ALIGN_TOP_MID, 0, chart_top + chart_h / 2 - P(10));
  }
  const std::string& from = s.summary.empty() ? std::string("-24 h") : s.summary;
  label_at(c, ui_font(P(14)), c_faint(), from, LV_ALIGN_TOP_LEFT, P(16), chart_top + chart_h + P(6));
  label_at(c, ui_font(P(14)), c_faint(), "now", LV_ALIGN_TOP_RIGHT, -P(16), chart_top + chart_h + P(6));
}

void build_alerts(lv_obj_t* box, const DataSection& s, const Rect& r) {
  lv_obj_t* c = section_card(box, s, r);
  const int pad = P(12);
  int y = dl::kSectionTitleH;
  const int text_w = r.w - 2 * pad - P(62);
  const lv_font_t* title_font = ui_font_medium(P(20));
  const int line_h = lv_font_get_line_height(title_font);
  bool any = false;
  for (const DataItem& it : s.items) {
    const int lvl = severity_level(it.state);
    if (lvl < 0) continue;
    // The title gets a second line when it needs one; the card grows to fit it.
    lv_point_t size;
    lv_text_get_size(&size, it.label.c_str(), title_font, 0, 0, text_w, LV_TEXT_FLAG_NONE);
    const int title_h = size.y > line_h ? 2 * line_h : line_h;
    const int card_h = P(10) + title_h + P(4) + P(22) + P(8);
    if (y + card_h > r.h - pad) break;
    any = true;
    const lv_color_t col = level_color(lvl, theme_text());
    lv_obj_t* a = surface(c, pad, y, r.w - 2 * pad, card_h, lv_color_mix(col, theme_surface(), 36), P(10));
    surface(a, 0, 0, P(6), card_h, col, P(3));
    lv_obj_t* i = ui_icon(a, P(24), level_icon(lvl), col);
    lv_obj_set_pos(i, P(18), P(10));
    lv_obj_t* t = ui_label(a, title_font, theme_text(), it.label.c_str());
    lv_label_set_long_mode(t, LV_LABEL_LONG_MODE_DOTS);
    lv_obj_set_size(t, text_w, title_h);
    lv_obj_set_pos(t, P(50), P(10));
    std::string word = it.state;
    if (!word.empty()) word[0] = static_cast<char>(word[0] - 'a' + 'A');
    const std::string sub = it.sub.empty() ? word : word + " \xC2\xB7 " + it.sub;
    lv_obj_t* sl = label_clip(a, ui_font(P(16)), theme_text_dim(), sub, text_w);
    lv_obj_set_pos(sl, P(50), P(10) + title_h + P(4));
    y += card_h + P(10);
  }
  if (!any) {
    lv_obj_t* i = ui_icon(c, P(40), kCheckCircle, c_good());
    lv_obj_align(i, LV_ALIGN_CENTER, 0, -P(10));
    lv_obj_t* l = ui_label(c, ui_font(P(18)), theme_text_dim(), "Nothing wrong");
    lv_obj_align(l, LV_ALIGN_CENTER, 0, P(28));
  }
  // The quieter one-liners (notes) under the problems.
  y += P(4);
  for (const DataItem& it : s.items) {
    if (severity_level(it.state) >= 0) continue;
    if (y + P(32) > r.h - P(4)) break;
    lv_obj_t* i = ui_icon(c, P(22), kInformationOutline, theme_text_dim());
    lv_obj_set_pos(i, pad + P(18), y + P(4));
    lv_obj_t* l = label_clip(c, ui_font(P(18)), theme_text_dim(), it.label, r.w - 2 * pad - P(50));
    lv_obj_set_pos(l, pad + P(50), y + P(5));
    y += P(32);
  }
}

void fill_section(size_t i) {
  const DataPage& d = state().data();
  if (i >= d.sections.size() || g.section[i] == nullptr) return;
  lv_obj_t* box = g.section[i];
  lv_obj_clean(box);
  const DataSection& s = d.sections[i];
  const Rect& r = g.rect[i];
  if (s.type == "stats") {
    build_stats(box, s, r);
  } else if (s.type == "status") {
    build_status(box, s, r);
  } else if (s.type == "gauge") {
    build_gauges(box, s, r);
  } else if (s.type == "trend") {
    build_trend(box, s, r);
  } else if (s.type == "alerts") {
    build_alerts(box, s, r);
  }
  g.rev[i] = s.rev;
}

// ---------------------------------------------------------------- header

void set_clock() {
  if (g.time == nullptr) return;
  std::string main, ampm;
  split_ampm(state().screensaver().time, &main, &ampm);
  lv_label_set_text(g.time, main.c_str());
  lv_label_set_text(g.ampm, ampm.c_str());
}

// The badge and the back tile: a press sends their target.
void target_cb(lv_event_t* e) {
  const char* target = static_cast<const char*>(lv_event_get_user_data(e));
  if (target != nullptr && *target != '\0') send(ev_button(target, "button"));
}

void build_header(lv_obj_t* root, const DataPage& d) {
  const int mid = dl::kHeaderH / 2;
  // Right to left in a row: badge, time, AM/PM. The row keeps them packed as the time's width changes.
  lv_obj_t* right = lv_obj_create(root);
  lv_obj_remove_style_all(right);
  lv_obj_set_size(right, LV_SIZE_CONTENT, dl::kHeaderH);
  lv_obj_align(right, LV_ALIGN_TOP_RIGHT, -P(20), 0);
  lv_obj_set_flex_flow(right, LV_FLEX_FLOW_ROW);
  lv_obj_set_flex_align(right, LV_FLEX_ALIGN_END, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_set_style_pad_column(right, P(6), 0);
  lv_obj_remove_flag(right, LV_OBJ_FLAG_SCROLLABLE);

  const bool problems = d.problems > 0;
  const lv_color_t bc = problems ? level_color(d.problem_level >= 1 ? d.problem_level : 2, c_serious()) : c_good();
  lv_obj_t* badge = lv_obj_create(right);
  lv_obj_remove_style_all(badge);
  lv_obj_set_size(badge, LV_SIZE_CONTENT, P(34));
  lv_obj_set_style_bg_color(badge, lv_color_mix(bc, theme_bg(), 72), 0);
  lv_obj_set_style_bg_opa(badge, LV_OPA_COVER, 0);
  lv_obj_set_style_radius(badge, LV_RADIUS_CIRCLE, 0);
  lv_obj_set_style_pad_hor(badge, P(12), 0);
  lv_obj_set_style_margin_right(badge, P(16), 0);
  lv_obj_set_flex_flow(badge, LV_FLEX_FLOW_ROW);
  lv_obj_set_flex_align(badge, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_set_style_pad_column(badge, P(8), 0);
  lv_obj_remove_flag(badge, LV_OBJ_FLAG_SCROLLABLE);
  ui_icon(badge, P(20), problems ? (d.problem_level >= 3 ? kCloseCircle : kAlertIcon) : kCheckCircle, bc);
  const std::string text =
      problems ? std::to_string(d.problems) + (d.problems == 1 ? " problem" : " problems") : std::string("All OK");
  ui_label(badge, ui_font_medium(P(18)), theme_text(), text.c_str());
  if (!d.problems_target.empty()) {
    lv_obj_add_flag(badge, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_ext_click_area(badge, P(10));
    lv_obj_add_event_cb(badge, target_cb, LV_EVENT_CLICKED, const_cast<char*>(keep(d.problems_target)));
  }
  g.time = ui_label(right, ui_font_medium(P(28)), theme_text(), "");
  g.ampm = ui_label(right, ui_font(P(16)), theme_text_dim(), "");
  lv_obj_set_style_pad_top(g.ampm, P(6), 0);
  set_clock();
  lv_obj_update_layout(right);

  // A page opened from a button (not in the carousel) has a back tile at the left, sized to the header
  // strip, and the title moves over for it. Its touch reaches the panel's top-left corner.
  int title_x = P(20);
  if (d.back_tile()) {
    const int w = P(56), h = P(40);
    lv_obj_t* back = make_button(root, P(16), mid - h / 2, w, h, target_cb, keep(d.prev.entity));
    lv_obj_set_style_radius(back, P(radius::kTile), 0);
    lv_obj_set_ext_click_area(back, P(12));
    lv_obj_center(ui_icon(back, P(26), d.prev.icon ? d.prev.icon : mdi::kChevronLeft, rgb565_to_lv(d.prev.color)));
    title_x = P(16) + w + P(14);
  }

  // Title on the left, cut short of the page dots or the badge.
  const int dots_w = d.pages > 1 ? (d.pages - 1) * P(18) + P(8) : 0;
  const int title_w = std::min(kDisplayWidth / 2 - dots_w / 2 - P(12) - title_x,
                               static_cast<int>(lv_obj_get_x(right)) - P(16) - title_x);
  lv_obj_t* t = label_clip(root, ui_font_medium(P(26)), theme_text(), d.title, std::max(P(80), title_w));
  lv_obj_align(t, LV_ALIGN_TOP_LEFT, title_x, mid - P(16));

  for (int k = 0; k < d.pages && d.pages > 1 && k < 12; ++k) {
    lv_obj_t* dot = surface(root, kDisplayWidth / 2 - dots_w / 2 + k * P(18), mid - P(4), P(8), P(8),
                            k == d.page ? theme_text() : c_faint(), LV_RADIUS_CIRCLE);
    (void)dot;
  }
}

// The height a section asks for in the page layout (core/data_layout.h): only stat tiles have one.
int wanted_height(const DataSection& s) {
  if (s.type != "stats") return 0;
  bool trend = false;
  for (const DataItem& it : s.items) trend = trend || it.trend;
  return dl::stats_height(std::max<size_t>(s.items.size(), 1), s.columns, trend);
}

}  // namespace

void build_data(lv_obj_t* scr) {
  const DataPage& d = state().data();
  // No note_header(): nothing under the header strip is touchable, so the page needs no dead band.
  g = Shown{};
  g.root = ui_box(scr, 0, 0, kDisplayWidth, kDisplayHeight);
  lv_obj_add_event_cb(g.root, root_deleted_cb, LV_EVENT_DELETE, nullptr);
  build_header(g.root, d);

  std::vector<int> fixed;
  for (const DataSection& s : d.sections) fixed.push_back(wanted_height(s));
  const std::vector<Rect> rects = dl::sections(d.layout, fixed);
  g.n = rects.size();
  for (size_t i = 0; i < g.n; ++i) {
    g.rect[i] = rects[i];
    g.fixed[i] = fixed[i];
    g.section[i] = ui_box(g.root, rects[i].x, rects[i].y, rects[i].w, rects[i].h);
    lv_obj_set_style_clip_corner(g.section[i], false, 0);
    fill_section(i);
  }
}

bool data_shown() { return g.root != nullptr; }

void data_loop() {
  if (g.root == nullptr) return;
  const DataPage& d = state().data();
  for (size_t i = 0; i < g.n && i < d.sections.size(); ++i) {
    if (d.sections[i].rev == g.rev[i]) continue;
    // A row of tiles that now wants another height (the first items, or a sparkline) lays the page
    // out again; anything else redraws in place.
    if (wanted_height(d.sections[i]) != g.fixed[i]) {
      request_rebuild();
      return;
    }
    fill_section(i);
  }
}

void update_data_clock() { set_clock(); }

}  // namespace ui
