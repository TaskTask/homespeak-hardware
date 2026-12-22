// Copyright (c) 2026 TaskTask LLC
// SPDX-License-Identifier: MIT
#include "ui/greeting.h"

#include <lvgl.h>

#include "core/screen.h"
#include "ui/theme.h"

namespace {
lv_obj_t* g_card = nullptr;
uint32_t g_until = 0;
}  // namespace

void greeting_ui_hide() {
  if (g_card == nullptr) return;
  lv_obj_delete(g_card);
  g_card = nullptr;
}

void greeting_ui_show(const std::string& title, const std::string& line, uint32_t now_ms, uint32_t shown_ms) {
  greeting_ui_hide();
  g_until = now_ms + shown_ms;
  g_card = ui_surface(lv_layer_top(), 0, 0, LV_SIZE_CONTENT, LV_SIZE_CONTENT, S(radius::kTile));
  lv_obj_remove_flag(g_card, LV_OBJ_FLAG_CLICKABLE);  // a touch goes to the page (or wakes it) as before
  lv_obj_add_flag(g_card, LV_OBJ_FLAG_USER_1);  // covers the page on purpose (tools/render/lint.cpp)
  lv_obj_set_style_pad_hor(g_card, S(space::k6), 0);
  lv_obj_set_style_pad_ver(g_card, S(space::k4), 0);
  lv_obj_set_style_pad_row(g_card, S(space::k1), 0);
  lv_obj_set_flex_flow(g_card, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_flex_align(g_card, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  const int max_w = kDisplayWidth * 3 / 4;
  lv_obj_t* t = ui_label(g_card, ui_font_medium(S(type::kHeadline)), theme_text(), title.c_str());
  lv_obj_set_style_max_width(t, max_w, 0);  // a long one wraps
  lv_obj_set_style_text_align(t, LV_TEXT_ALIGN_CENTER, 0);
  if (!line.empty()) {
    lv_obj_t* l = ui_label(g_card, ui_font(S(type::kBody)), theme_text_dim(), line.c_str());
    lv_obj_set_style_max_width(l, max_w, 0);
    lv_obj_set_style_text_align(l, LV_TEXT_ALIGN_CENTER, 0);
  }
  lv_obj_align(g_card, LV_ALIGN_BOTTOM_MID, 0, -S(space::k6));  // low, so the clock stays readable
  lv_obj_move_background(g_card);  // under the takeovers and the chips already on the top layer
}

void greeting_ui_render(uint32_t now_ms) {
  if (g_card != nullptr && static_cast<int32_t>(now_ms - g_until) >= 0) greeting_ui_hide();
}

bool greeting_ui_shown() { return g_card != nullptr; }
