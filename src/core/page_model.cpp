// Copyright (c) 2026 TaskTask LLC
// SPDX-License-Identifier: MIT
#include "core/page_model.h"

#include <cstdlib>

#include "core/icons.h"

namespace {

// The add-on's icon map runs past the private-use area (MDI 7 ends at U+F1D17, sent as
// U+FD16); stop before the U+FDD0 noncharacters.
constexpr uint32_t kLastIconCp = 0xFDCF;
constexpr size_t kItemFields = 6;   // type~entity~icon~color~name~value
constexpr size_t kNavFields = 12;   // prev + next, one item each
constexpr size_t kThermoModeSlots = 8;
constexpr size_t kThermoFields = 1 + kNavFields + 7 + kThermoModeSlots * 4 + 6;  // 58

bool parse_long(std::string_view s, long& out) {
  if (s.empty() || s.size() > 15) return false;
  std::string tmp(s);
  char* end = nullptr;
  const long v = std::strtol(tmp.c_str(), &end, 10);
  if (end == tmp.c_str() || *end != '\0') return false;
  out = v;
  return true;
}

int to_int(std::string_view s, int def) {
  long v;
  return parse_long(s, v) ? static_cast<int>(v) : def;
}

uint16_t to_color(std::string_view s, uint16_t def) {
  long v;
  if (!parse_long(s, v) || v < 0 || v > 0xFFFF) return def;
  return static_cast<uint16_t>(v);
}

// "disable" (or anything else that is not a number) means the feature is absent.
int to_level(std::string_view s) {
  long v;
  if (!parse_long(s, v)) return -1;
  if (v < 0) return 0;
  return v > 100 ? 100 : static_cast<int>(v);
}

uint8_t clamp_pct(long v) { return static_cast<uint8_t>(v < 0 ? 0 : (v > 100 ? 100 : v)); }

bool is_list_page(const std::string& p) { return p == "cardGrid" || p == "cardGrid2" || p == "cardEntities"; }

NavButton parse_nav(const std::vector<std::string>& f, size_t at) {
  NavButton n;
  if (f[at] == "delete" || f[at + 1].empty()) return n;
  n.entity = f[at + 1];
  n.icon = parse_glyph(f[at + 2]).mdi;
  n.color = to_color(f[at + 3], 0xFFFF);
  return n;
}

}  // namespace

std::string normalize_newlines(std::string_view s) {
  std::string out;
  out.reserve(s.size());
  for (size_t i = 0; i < s.size(); ++i) {
    if (s[i] == '\r') {
      out.push_back('\n');
      if (i + 1 < s.size() && s[i + 1] == '\n') ++i;
    } else {
      out.push_back(s[i]);
    }
  }
  return out;
}

Glyph parse_glyph(std::string_view field) {
  Glyph g;
  const size_t font = field.find("\xC2\xAC");  // "¬<n>": a grid font id, not part of the icon
  if (font != std::string_view::npos) field = field.substr(0, font);
  size_t i = 0;
  uint32_t cp = 0;
  if (utf8_next(field, i, cp) && i == field.size() && cp >= 0xE000 && cp <= kLastIconCp) {
    g.mdi = icon_to_mdi(cp);
  } else {
    g.text = std::string(field);
  }
  return g;
}

void PanelState::apply(const Command& c) {
  const auto& f = c.fields;
  switch (c.kind) {
    case CmdKind::PageType:
      if (!f.empty() && !f[0].empty()) apply_page(f[0]);
      break;
    case CmdKind::SectionUpd:
      apply_section(f);
      break;
    case CmdKind::TrendUpd:
      apply_trend(f);
      break;
    case CmdKind::EntityUpd:
      apply_entity_upd(f);
      break;
    case CmdKind::EntityUpdateDetail:
      apply_detail(f);
      break;
    case CmdKind::Time:
      if (f.empty()) break;
      saver_.time = f[0];
      saver_.time_extra = f.size() > 1 ? normalize_newlines(f[1]) : "";
      ++clock_rev_;
      break;
    case CmdKind::Date:
      if (f.empty()) break;
      saver_.date = f[0];
      ++clock_rev_;
      break;
    case CmdKind::WeatherUpdate: {
      std::vector<WeatherSlot> w;
      for (size_t i = 0; i + kItemFields <= f.size(); i += kItemFields) {
        WeatherSlot s;
        s.entity = f[i + 1];
        Glyph g = parse_glyph(f[i + 2]);
        s.icon = g.mdi;
        s.icon_text = g.text;
        s.color = to_color(f[i + 3], 0xFFFF);
        s.name = f[i + 4];
        s.value = f[i + 5];
        w.push_back(std::move(s));
      }
      saver_.weather = std::move(w);
      if (page_ == "screensaver") bump();
      break;
    }
    case CmdKind::StatusUpdate:
      for (int k = 0; k < 2; ++k) {
        const size_t at = static_cast<size_t>(k) * 2;
        saver_.status_icon[k] = at < f.size() ? parse_glyph(f[at]).mdi : 0;
        saver_.status_color[k] = at + 1 < f.size() ? to_color(f[at + 1], 0xFFFF) : 0xFFFF;
      }
      if (page_ == "screensaver") bump();
      break;
    case CmdKind::Dimmode: {
      long dim, active;
      if (f.size() < 2 || !parse_long(f[0], dim) || !parse_long(f[1], active)) break;
      dim_.dim_pct = clamp_pct(dim);
      dim_.active_pct = clamp_pct(active);
      if (f.size() > 2) dim_.bg = to_color(f[2], dim_.bg);
      bump();
      break;
    }
    case CmdKind::Timeout: {
      long t;
      if (f.empty() || !parse_long(f[0], t) || t < 0) break;
      timeout_s_ = static_cast<uint32_t>(t);
      has_timeout_ = true;
      break;
    }
    default:
      break;
  }
}

void PanelState::apply_page(const std::string& p) {
  page_ = p;
  ++view_;
  if (p.rfind("popup", 0) == 0) {
    // Only popupNotify arrives as a pageType; the others are opened by the panel.
    detail_ready_ = false;
    detail_entity_.clear();
  } else {
    card_page_ = p;
    card_ready_ = p == "screensaver" || p == "pageStartup";
    detail_entity_.clear();
    // A new data page view starts empty; the add-on sends it whole again.
    if (p == "cardData") data_ = DataPage{};
  }
  bump();
}

void PanelState::apply_entity_upd(const std::vector<std::string>& f) {
  if (f.size() < 1 + kNavFields) return;
  if (card_page_ == "cardData") {
    apply_data_header(f);
    return;
  }
  if (card_page_ == "cardThermo") {
    if (f.size() < kThermoFields) return;
    Thermo t;
    t.title = f[0];
    t.prev = parse_nav(f, 1);
    t.next = parse_nav(f, 7);
    size_t i = 13;
    t.entity = f[i++];
    t.current = f[i++];
    t.target = to_int(f[i++], 0);
    t.state = normalize_newlines(f[i++]);
    t.min = to_int(f[i++], 0);
    t.max = to_int(f[i++], 0);
    t.step = to_int(f[i++], 5);
    if (t.step <= 0) t.step = 5;
    for (size_t m = 0; m < kThermoModeSlots; ++m, i += 4) {
      if (f[i + 3].empty()) continue;
      ThermoMode mode;
      mode.icon = parse_glyph(f[i]).mdi;
      mode.color = to_color(f[i + 1], 0xFFFF);
      mode.active = f[i + 2] == "1";
      mode.mode = f[i + 3];
      t.modes.push_back(std::move(mode));
    }
    t.lbl_current = f[i++];
    t.lbl_state = f[i++];
    t.lbl_action = normalize_newlines(f[i++]);
    t.unit_icon = parse_glyph(f[i++]).mdi;
    t.target2 = to_int(f[i++], -1);
    t.has_detail = f[i] == "0";
    thermo_ = std::move(t);
  } else if (card_page_ == "screensaver" || card_page_ == "pageStartup") {
    return;
  } else if (card_page_ == "cardPhoto") {
    Photo ph;
    const size_t i = 1 + kNavFields;
    if (f.size() > i) ph.transition = to_int(f[i], 1);
    if (f.size() > i + 1) {
      const int show = to_int(f[i + 1], 3);
      ph.show_time = (show & 1) != 0;
      ph.show_date = (show & 2) != 0;
    }
    if (f.size() > i + 2) {
      const Glyph g = parse_glyph(f[i + 2]);
      ph.weather.icon = g.mdi;
      ph.weather.icon_text = g.text;
    }
    if (f.size() > i + 3) ph.weather.color = to_color(f[i + 3], 0xFFFF);
    if (f.size() > i + 4) ph.weather.value = f[i + 4];
    if (f.size() > i + 5) ph.taken = f[i + 5];
    if (f.size() > i + 6) ph.place = f[i + 6];
    photo_ = std::move(ph);
  } else if (card_page_ == "cardDoorbell") {
    Doorbell d;
    d.caption = f[0];
    const int t = f.size() > 1 + kNavFields ? to_int(f[1 + kNavFields], 30) : 30;
    d.timeout_s = static_cast<uint32_t>(t < 0 ? 30 : t);
    doorbell_ = std::move(d);
  } else {
    CardList l;
    l.title = f[0];
    l.prev = parse_nav(f, 1);
    l.next = parse_nav(f, 7);
    if (is_list_page(card_page_)) {
      for (size_t i = 1 + kNavFields; i + kItemFields <= f.size(); i += kItemFields) {
        Item it;
        it.type = f[i];
        it.entity = f[i + 1];
        Glyph g = parse_glyph(f[i + 2]);
        it.icon = g.mdi;
        it.icon_text = g.text;
        it.color = to_color(f[i + 3], 0xFFFF);
        it.name = normalize_newlines(f[i + 4]);
        it.value = normalize_newlines(f[i + 5]);
        l.items.push_back(std::move(it));
      }
    }
    list_ = std::move(l);
  }
  card_ready_ = true;
  if (!is_popup()) bump();
}

void PanelState::apply_detail(const std::vector<std::string>& f) {
  if (page_ == "popupNotify") {
    if (f.size() < 9) return;
    Notify n;
    n.id = f[0];
    n.heading = f[1];
    n.heading_color = to_color(f[2], 0xFFFF);
    n.b1 = f[3];
    n.b2 = f[5];
    n.text = normalize_newlines(f[7]);
    n.text_color = to_color(f[8], 0xFFFF);
    n.timeout_s = f.size() > 9 ? static_cast<uint32_t>(to_int(f[9], 0) < 0 ? 0 : to_int(f[9], 0)) : 0;
    notify_ = std::move(n);
  } else if (page_ == "popupLight") {
    if (f.size() < 10 || f[0] != detail_entity_) return;
    PopupLight p;
    p.entity = f[0];
    p.icon_color = to_color(f[2], 0xFFFF);
    p.on = f[3] == "1";
    p.brightness = to_level(f[4]);
    p.color_temp = to_level(f[5]);
    p.color_enabled = f[6] == "enable";
    p.lbl_color = f[7];
    p.lbl_color_temp = f[8];
    p.lbl_brightness = f[9];
    p.effect_enabled = f.size() > 10 && f[10] == "enable";
    light_ = std::move(p);
  } else if (page_ == "popupShutter") {
    if (f.size() < 19 || f[0] != detail_entity_) return;
    PopupShutter s;
    s.entity = f[0];
    s.position = to_level(f[1]);
    s.pos_text = f[2];
    s.pos_label = f[3];
    s.icon = parse_glyph(f[4]).mdi;
    s.icon_up = parse_glyph(f[5]).mdi;
    s.icon_stop = parse_glyph(f[6]).mdi;
    s.icon_down = parse_glyph(f[7]).mdi;
    s.up_en = f[8] == "enable";
    s.stop_en = f[9] == "enable";
    s.down_en = f[10] == "enable";
    s.tilt_label = f[11];
    for (int k = 0; k < 3; ++k) {
      s.tilt_icon[k] = parse_glyph(f[12 + k]).mdi;
      s.tilt_en[k] = f[15 + k] == "enable";
    }
    s.tilt_pos = to_level(f[18]);
    s.tilt = s.tilt_pos >= 0;
    shutter_ = std::move(s);
  } else {
    return;
  }
  detail_ready_ = true;
  bump();
}

void PanelState::apply_data_header(const std::vector<std::string>& f) {
  constexpr size_t kHead = 1 + kNavFields;  // title + nav
  if (f.size() < kHead + 8) return;
  DataPage d;
  d.title = f[0];
  d.prev = parse_nav(f, 1);
  d.next = parse_nav(f, 7);
  size_t i = kHead;
  d.layout = f[i++];
  d.page = to_int(f[i++], -1);
  d.pages = to_int(f[i++], 0);
  d.problems = to_int(f[i++], 0);
  d.problem_level = to_int(f[i++], 0);
  d.problems_target = f[i++];
  const int n = to_int(f[i++], 0);
  for (int k = 0; k < n && k < 4 && i < f.size(); ++k, ++i) {
    DataSection sec;
    sec.type = f[i];
    // The same section list as before keeps its items: a header change (the problem badge) must not
    // blank the page until every section is sent again.
    if (static_cast<size_t>(k) < data_.sections.size() && data_.sections[k].type == sec.type) {
      sec = std::move(data_.sections[k]);
    }
    d.sections.push_back(std::move(sec));
  }
  data_ = std::move(d);
  card_ready_ = true;
  bump();
}

void PanelState::apply_section(const std::vector<std::string>& f) {
  if (card_page_ != "cardData" || f.size() < 6) return;
  const int index = to_int(f[0], -1);
  if (index < 0 || static_cast<size_t>(index) >= data_.sections.size()) return;
  DataSection& sec = data_.sections[index];
  if (f[1] != sec.type) return;
  sec.title = f[2];
  sec.summary = f[3];
  sec.columns = to_int(f[4], 0);
  const int n = to_int(f[5], 0);
  size_t per = 0;
  if (sec.type == "stats") per = 8;
  if (sec.type == "status" || sec.type == "alerts") per = 4;
  if (sec.type == "gauge") per = 7;
  if (sec.type == "trend") per = 8;
  if (per == 0 || n < 0) return;
  std::vector<DataItem> items;
  for (int k = 0; k < n && 6 + (k + 1) * per <= f.size(); ++k) {
    const size_t i = 6 + k * per;
    DataItem it;
    it.entity = f[i];
    if (sec.type == "stats" || sec.type == "trend") {
      it.icon = parse_glyph(f[i + 1]).mdi;
      it.label = f[i + 2];
      it.value = f[i + 3];
      it.unit = f[i + 4];
      it.sub = f[i + 5];
      if (sec.type == "stats") {
        it.level = to_int(f[i + 6], -1);
        it.trend = f[i + 7] == "1";
      } else {
        it.stat2 = f[i + 6];
        it.level = to_int(f[i + 7], -1);
      }
    } else if (sec.type == "status") {
      it.state = f[i + 1];
      it.label = f[i + 2];
      it.sub = f[i + 3];
    } else if (sec.type == "alerts") {
      it.state = f[i + 1];
      it.label = f[i + 2];
      it.sub = f[i + 3];
    } else {  // gauge
      it.label = f[i + 1];
      it.value = f[i + 2];
      it.unit = f[i + 3];
      it.sub = f[i + 4];
      it.permille = to_int(f[i + 5], -1);
      it.level = to_int(f[i + 6], -1);
    }
    items.push_back(std::move(it));
  }
  sec.items = std::move(items);
  sec.rev = ++section_rev_;
}

void PanelState::apply_trend(const std::vector<std::string>& f) {
  if (card_page_ != "cardData" || f.size() < 5) return;
  const int index = to_int(f[0], -1);
  const int item = to_int(f[1], -1);
  if (index < 0 || static_cast<size_t>(index) >= data_.sections.size() || item < 0 || item > 16) return;
  DataSection& sec = data_.sections[index];
  if (sec.trends.size() <= static_cast<size_t>(item)) sec.trends.resize(item + 1);
  DataTrend t;
  t.lo = f[2];
  t.hi = f[3];
  const std::string& csv = f[4];
  size_t start = 0;
  while (!csv.empty() && start <= csv.size() && t.points.size() < 240) {
    size_t comma = csv.find(',', start);
    if (comma == std::string::npos) comma = csv.size();
    const int v = to_int(std::string_view(csv).substr(start, comma - start), -1);
    t.points.push_back(static_cast<int16_t>(v < 0 ? -1 : (v > 255 ? 255 : v)));
    start = comma + 1;
  }
  sec.trends[item] = std::move(t);
  sec.rev = ++section_rev_;
}

void PanelState::open_detail(std::string_view page, std::string_view entity) {
  page_ = std::string(page);
  detail_entity_ = std::string(entity);
  detail_ready_ = false;
  bump();
}

void PanelState::close_detail() {
  if (!is_popup()) return;
  page_ = card_page_;
  detail_entity_.clear();
  detail_ready_ = false;
  bump();
}

bool PanelState::ready() const {
  if (page_.empty()) return false;
  return is_popup() ? detail_ready_ : card_ready_;
}
