// Copyright (c) 2026 TaskTask LLC
// SPDX-License-Identifier: MIT
#include "lint.h"

#include <cstdio>
#include <cstring>

#include "lvgl_private.h"

namespace {

struct Drawn {
  lv_obj_t* obj;
  lv_area_t area;     // what it covers (the text for a label, the box otherwise)
  bool label;
  bool opaque;        // has a background that hides what is under it
};

bool visible(lv_obj_t* o) {
  return !lv_obj_has_flag(o, LV_OBJ_FLAG_HIDDEN) && lv_obj_get_style_opa(o, LV_PART_MAIN) > LV_OPA_10;
}

std::string describe(lv_obj_t* o) {
  std::string text;
  if (lv_obj_check_type(o, &lv_label_class)) {
    const char* t = lv_label_get_text(o);
    text = t ? t : "";
    // Icons are private-use code points; show them as their code point.
    if (!text.empty() && static_cast<unsigned char>(text[0]) >= 0xF0) {
      uint32_t cp = ((text[0] & 0x07) << 18) | ((text[1] & 0x3F) << 12) | ((text[2] & 0x3F) << 6) | (text[3] & 0x3F);
      char buf[24];
      std::snprintf(buf, sizeof(buf), "icon U+%X", static_cast<unsigned>(cp));
      text = buf;
    } else {
      for (char& c : text) {
        if (c == '\n') c = ' ';
      }
      if (text.size() > 32) text = text.substr(0, 29) + "...";
      text = "\"" + text + "\"";
    }
  } else {
    text = "box";
  }
  lv_area_t a;
  lv_obj_get_coords(o, &a);
  char buf[64];
  std::snprintf(buf, sizeof(buf), " at %d,%d %dx%d", static_cast<int>(a.x1), static_cast<int>(a.y1),
                static_cast<int>(lv_area_get_width(&a)), static_cast<int>(lv_area_get_height(&a)));
  return text + buf;
}

// The area the label's text takes inside its box.
lv_area_t text_area(lv_obj_t* o, bool* cut) {
  auto* label = reinterpret_cast<lv_label_t*>(o);
  lv_area_t box;
  lv_obj_get_content_coords(o, &box);
  const int32_t bw = lv_area_get_width(&box);
  const int32_t bh = lv_area_get_height(&box);
  const int32_t tw = label->text_size.x;
  const int32_t th = label->text_size.y;
  const lv_label_long_mode_t mode = label->long_mode;
  const bool shortens = mode == LV_LABEL_LONG_MODE_DOTS || mode == LV_LABEL_LONG_MODE_SCROLL ||
                        mode == LV_LABEL_LONG_MODE_SCROLL_CIRCULAR;
  *cut = !shortens && (tw > bw + 1 || th > bh + 1);
  lv_area_t a = box;
  const int32_t w = tw < bw ? tw : bw;
  const int32_t h = th < bh ? th : bh;
  const lv_text_align_t align = lv_obj_get_style_text_align(o, LV_PART_MAIN);
  if (align == LV_TEXT_ALIGN_CENTER) {
    a.x1 = box.x1 + (bw - w) / 2;
  } else if (align == LV_TEXT_ALIGN_RIGHT) {
    a.x1 = box.x2 + 1 - w;
  }
  a.x2 = a.x1 + w - 1;
  a.y2 = a.y1 + h - 1;
  // A line box is taller than its letters: Roboto's ascent is 0.93 em against a cap height of 0.71 em,
  // and its descent 0.24 em. Keep only the ink, so stacked lines that touch boxes but not letters pass.
  // Icon glyphs fill the em box and keep the whole line.
  const char* t = lv_label_get_text(o);
  const bool icon = t != nullptr && static_cast<unsigned char>(t[0]) >= 0xF0;
  const lv_font_t* font = lv_obj_get_style_text_font(o, LV_PART_MAIN);
  if (!icon && font != nullptr && h > 4) {
    const int32_t em = lv_font_get_line_height(font) * 1000 / 1172;
    bool descender = false;
    for (const char* c = t; *c; ++c) descender |= std::strchr("gjpqy,;()", *c) != nullptr;
    a.y1 += em * 217 / 1000;
    a.y2 -= descender ? em * 80 / 1000 : em * 244 / 1000;
    if (a.y2 < a.y1) a.y2 = a.y1;
  }
  return a;
}

void walk(lv_obj_t* o, const lv_area_t& clip, std::vector<Drawn>* drawn, std::vector<std::string>* out) {
  if (!visible(o)) return;
  const bool label = lv_obj_check_type(o, &lv_label_class);
  lv_area_t area;
  lv_obj_get_coords(o, &area);
  if (label) {
    const char* t = lv_label_get_text(o);
    if (t == nullptr || t[0] == '\0') return;
    bool cut = false;
    area = text_area(o, &cut);
    if (cut) out->push_back("cut off by its own box: " + describe(o));
    if (!lv_area_is_in(&area, &clip, 0)) {
      out->push_back((lv_obj_get_parent(o) == lv_obj_get_screen(o) ? "off the screen: " : "clipped by its parent: ") +
                     describe(o));
    }
  }
  const bool opaque = !label && lv_obj_get_style_bg_opa(o, LV_PART_MAIN) >= LV_OPA_50;
  drawn->push_back({o, area, label, opaque});
  lv_area_t child_clip = clip;
  if (!lv_obj_has_flag(o, LV_OBJ_FLAG_OVERFLOW_VISIBLE)) {
    lv_area_t own;
    lv_obj_get_coords(o, &own);
    if (!lv_area_intersect(&child_clip, &clip, &own)) return;
  }
  const uint32_t n = lv_obj_get_child_count(o);
  for (uint32_t i = 0; i < n; ++i) walk(lv_obj_get_child(o, i), child_clip, drawn, out);
}

bool related(lv_obj_t* a, lv_obj_t* b) {
  for (lv_obj_t* p = b; p != nullptr; p = lv_obj_get_parent(p)) {
    if (p == a) return true;
  }
  for (lv_obj_t* p = a; p != nullptr; p = lv_obj_get_parent(p)) {
    if (p == b) return true;
  }
  return false;
}

// A label under a later label, or under a later box with a background.
void check_covered(const std::vector<Drawn>& drawn, std::vector<std::string>* out) {
  for (size_t i = 0; i < drawn.size(); ++i) {
    if (!drawn[i].label) continue;
    for (size_t j = i + 1; j < drawn.size(); ++j) {
      if (!drawn[j].label && !drawn[j].opaque) continue;
      if (related(drawn[i].obj, drawn[j].obj)) continue;
      lv_area_t both;
      if (!lv_area_intersect(&both, &drawn[i].area, &drawn[j].area)) continue;
      if (lv_area_get_width(&both) <= 2 || lv_area_get_height(&both) <= 2) continue;
      out->push_back("covered: " + describe(drawn[i].obj) + " under " + describe(drawn[j].obj));
    }
  }
}

}  // namespace

std::vector<std::string> render_lint(lv_obj_t* screen) {
  std::vector<std::string> out;
  if (screen == nullptr) return out;
  lv_obj_update_layout(screen);
  std::vector<Drawn> drawn;
  lv_area_t clip;
  lv_obj_get_coords(screen, &clip);
  walk(screen, clip, &drawn, &out);
  // The top layer (the offline icon, the chips, the built-in views) draws over every screen. A full-screen opaque
  // view there (a takeover, the voice overlay) hides what is under it on purpose: that isn't "covered" text.
  lv_obj_t* top = lv_layer_top();
  for (uint32_t i = 0; i < lv_obj_get_child_count(top); ++i) {
    lv_obj_t* c = lv_obj_get_child(top, i);
    // A card over the page for a few seconds on purpose (LV_OBJ_FLAG_USER_1: the greeting, ui/greeting.cpp): what
    // it covers isn't a layout problem; its own text is still checked.
    if (lv_obj_has_flag(c, LV_OBJ_FLAG_USER_1)) {
      std::vector<Drawn> own;
      if (visible(c)) walk(c, clip, &own, &out);
      check_covered(own, &out);
      continue;
    }
    lv_area_t a;
    lv_obj_get_coords(c, &a);
    if (visible(c) && lv_obj_get_style_bg_opa(c, LV_PART_MAIN) >= LV_OPA_COVER && lv_area_is_in(&clip, &a, 0)) {
      drawn.clear();
    }
    walk(c, clip, &drawn, &out);
  }
  check_covered(drawn, &out);
  return out;
}
