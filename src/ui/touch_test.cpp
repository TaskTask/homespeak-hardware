// Copyright (c) 2026 TaskTask LLC
// SPDX-License-Identifier: MIT
// The touch test (POST /touch-test): a ring in each corner that turns green when tapped, a dot and its x,y at
// every touch, and a line of instructions. Drawn on the top layer, over whatever page is shown.
#include <lvgl.h>

#include <cstdio>
#include <cstdlib>

#include "core/screen.h"
#include "ui/theme.h"
#include "ui/ui.h"

namespace {

constexpr int kRing = 56;     // a corner target's diameter
constexpr int kInset = 8;     // its gap from the panel's edge
constexpr int kNear = 80;     // a touch this close to a corner (in x and in y) hits it
constexpr int kDots = 8;      // the dots kept on screen
constexpr int kDot = 20;

lv_obj_t* g_root = nullptr;
lv_obj_t* g_rings[4] = {};
lv_obj_t* g_dots[kDots] = {};
lv_obj_t* g_dot_labels[kDots] = {};
lv_obj_t* g_title = nullptr;
int g_next_dot = 0;
bool g_hit[4] = {};

const lv_color_t kGrey = lv_color_hex(0x8A8F98);
const lv_color_t kGreen = lv_color_hex(0x3CCB5A);
const lv_color_t kDotColor = lv_color_hex(0xFF5A4E);

lv_obj_t* circle(lv_obj_t* parent, int d, lv_color_t color, bool filled) {
  lv_obj_t* c = lv_obj_create(parent);
  lv_obj_remove_style_all(c);
  lv_obj_set_size(c, d, d);
  lv_obj_set_style_radius(c, LV_RADIUS_CIRCLE, 0);
  lv_obj_set_style_border_width(c, filled ? 0 : 4, 0);
  lv_obj_set_style_border_color(c, color, 0);
  lv_obj_set_style_bg_color(c, color, 0);
  lv_obj_set_style_bg_opa(c, filled ? LV_OPA_COVER : LV_OPA_TRANSP, 0);
  lv_obj_set_style_border_opa(c, LV_OPA_COVER, 0);
  return c;
}

void show_status() {
  const int n = g_hit[0] + g_hit[1] + g_hit[2] + g_hit[3];
  char text[120];
  if (n == 4) {
    std::snprintf(text, sizeof(text), "Touch test: all four corners work");
  } else {
    std::snprintf(text, sizeof(text), "Touch test: tap each grey ring (%d of 4)", n);
  }
  lv_label_set_text(g_title, text);
}

}  // namespace

void ui_touch_test(bool on) {
  if (!on) {
    if (g_root != nullptr) lv_obj_delete(g_root);
    g_root = nullptr;
    return;
  }
  if (g_root != nullptr) return;
  g_next_dot = 0;
  for (bool& h : g_hit) h = false;
  g_root = lv_obj_create(lv_layer_top());
  lv_obj_remove_style_all(g_root);
  lv_obj_set_size(g_root, kDisplayWidth, kDisplayHeight);
  lv_obj_remove_flag(g_root, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_set_style_bg_color(g_root, lv_color_black(), 0);
  lv_obj_set_style_bg_opa(g_root, LV_OPA_70, 0);
  const lv_align_t corners[4] = {LV_ALIGN_TOP_LEFT, LV_ALIGN_TOP_RIGHT, LV_ALIGN_BOTTOM_RIGHT, LV_ALIGN_BOTTOM_LEFT};
  const int sx[4] = {1, -1, -1, 1}, sy[4] = {1, 1, -1, -1};
  for (int i = 0; i < 4; ++i) {
    g_rings[i] = circle(g_root, kRing, kGrey, false);
    lv_obj_align(g_rings[i], corners[i], sx[i] * kInset, sy[i] * kInset);
  }
  g_title = ui_label(g_root, ui_font_medium(28), lv_color_white(), "");
  lv_obj_align(g_title, LV_ALIGN_CENTER, 0, -20);
  lv_obj_t* hint = ui_label(g_root, ui_font(20), kGrey, "Each tap leaves a red dot and its x,y. Taps do nothing else.");
  lv_obj_align(hint, LV_ALIGN_CENTER, 0, 20);
  for (int i = 0; i < kDots; ++i) {
    g_dots[i] = circle(g_root, kDot, kDotColor, true);
    lv_obj_add_flag(g_dots[i], LV_OBJ_FLAG_HIDDEN);
    g_dot_labels[i] = ui_label(g_root, ui_font(18), lv_color_white(), "");
    lv_obj_add_flag(g_dot_labels[i], LV_OBJ_FLAG_HIDDEN);
  }
  show_status();
}

void ui_touch_test_mark(int x, int y) {
  if (g_root == nullptr) return;
  const int i = g_next_dot++ % kDots;
  lv_obj_set_pos(g_dots[i], x - kDot / 2, y - kDot / 2);
  lv_obj_remove_flag(g_dots[i], LV_OBJ_FLAG_HIDDEN);
  lv_label_set_text_fmt(g_dot_labels[i], "%d,%d", x, y);
  // The label beside the dot, on the side with room.
  const int lx = x < kDisplayWidth / 2 ? x + kDot : x - kDot - 90;
  const int ly = y < kDisplayHeight / 2 ? y + kDot / 2 : y - kDot - 24;
  lv_obj_set_pos(g_dot_labels[i], lx, ly);
  lv_obj_remove_flag(g_dot_labels[i], LV_OBJ_FLAG_HIDDEN);
  const bool left = x < kNear, right = x >= kDisplayWidth - kNear;
  const bool top = y < kNear, bottom = y >= kDisplayHeight - kNear;
  const int corner = top && left ? 0 : top && right ? 1 : bottom && right ? 2 : bottom && left ? 3 : -1;
  if (corner >= 0 && !g_hit[corner]) {
    g_hit[corner] = true;
    lv_obj_set_style_border_color(g_rings[corner], kGreen, 0);
    lv_obj_set_style_bg_color(g_rings[corner], kGreen, 0);
    lv_obj_set_style_bg_opa(g_rings[corner], LV_OPA_COVER, 0);
  }
  show_status();
}

bool ui_touch_test_on() { return g_root != nullptr; }
