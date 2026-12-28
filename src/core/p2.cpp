// Copyright (c) 2026 TaskTask LLC
// SPDX-License-Identifier: MIT
#include "core/p2.h"

#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <new>
#include <vector>

#include "core/cbor.h"
#include "core/clock_source.h"
#include "core/doorbell.h"

namespace p2 {

namespace {
Allocator g_alloc;
}

void set_allocator(Allocator a) { g_alloc = a; }
void* mem_alloc(size_t n) { return g_alloc.alloc != nullptr ? g_alloc.alloc(n) : std::malloc(n); }
void mem_free(void* p) {
  if (p == nullptr) return;
  if (g_alloc.free != nullptr) {
    g_alloc.free(p);
  } else {
    std::free(p);
  }
}

}  // namespace p2

// ---------------------------------------------------------------- LayoutCache

bool LayoutCache::put(uint32_t hash, const uint8_t* p, size_t n) {
  if (n == 0 || n > kBudget) return false;
  for (size_t i = 0; i < count_; ++i) {
    if (entries_[i].hash == hash) {
      entries_[i].used = ++tick_;
      return true;  // same hash, same bytes
    }
  }
  while (count_ > 0 && (count_ == kMaxEntries || bytes_ + n > kBudget)) evict_one();
  auto* data = static_cast<uint8_t*>(p2::mem_alloc(n));
  if (data == nullptr) return false;
  std::memcpy(data, p, n);
  Entry& e = entries_[count_++];
  e.hash = hash;
  e.used = ++tick_;
  e.data = data;
  e.len = static_cast<uint32_t>(n);
  bytes_ += n;
  return true;
}

bool LayoutCache::get(uint32_t hash, const uint8_t** p, size_t* n) {
  for (size_t i = 0; i < count_; ++i) {
    if (entries_[i].hash != hash) continue;
    entries_[i].used = ++tick_;
    *p = entries_[i].data;
    *n = entries_[i].len;
    return true;
  }
  return false;
}

bool LayoutCache::has(uint32_t hash) const {
  for (size_t i = 0; i < count_; ++i) {
    if (entries_[i].hash == hash) return true;
  }
  return false;
}

size_t LayoutCache::hashes(uint32_t* out, size_t max) const {
  // Most recently used first: a hello that has to be cut short keeps the pages in use.
  bool taken[kMaxEntries] = {};
  size_t k = 0;
  for (; k < max && k < count_; ++k) {
    size_t best = count_;
    for (size_t i = 0; i < count_; ++i) {
      if (!taken[i] && (best == count_ || entries_[i].used > entries_[best].used)) best = i;
    }
    taken[best] = true;
    out[k] = entries_[best].hash;
  }
  return k;
}

void LayoutCache::evict_one() {
  size_t lru = 0;
  for (size_t i = 1; i < count_; ++i) {
    if (entries_[i].used < entries_[lru].used) lru = i;
  }
  bytes_ -= entries_[lru].len;
  p2::mem_free(entries_[lru].data);
  entries_[lru] = entries_[--count_];
  entries_[count_] = Entry{};
}

void LayoutCache::clear() {
  for (size_t i = 0; i < count_; ++i) {
    p2::mem_free(entries_[i].data);
    entries_[i] = Entry{};
  }
  count_ = 0;
  bytes_ = 0;
}

// ---------------------------------------------------------------- helpers

namespace {

using cbor::Reader;

constexpr uint32_t kMdiBase = 0xF0000;

const char* page_name(uint8_t type) {
  switch (type) {
    case p2::kGrid:
      return "cardGrid";
    case p2::kGrid2:
      return "cardGrid2";
    case p2::kEntities:
      return "cardEntities";
    case p2::kThermo:
      return "cardThermo";
    case p2::kData:
      return "cardData";
    case p2::kScreensaver:
      return "screensaver";
    case p2::kDoorbell:
      return "cardDoorbell";
    case p2::kPhoto:
      return "cardPhoto";
    default:
      return nullptr;
  }
}

// List item kinds as codes; text is taken as it is.
const char* const kItemKinds[] = {"delete", "light", "switch", "shutter", "button", "text",
                                  "input_sel", "number", "fan", "media_pl", "timer"};
const char* const kSectionTypes[] = {"", "stats", "status", "trend", "gauge", "alerts"};
const char* const kStatusStates[] = {"up", "warn", "down", "unknown"};
const char* const kAlertStates[] = {"note", "warning", "serious", "critical"};

template <size_t N>
bool read_code(Reader& r, const char* const (&names)[N], std::string* out) {
  uint32_t code;
  std::string_view text;
  if (r.read_uint(&code)) {
    if (code >= N) return false;
    *out = names[code];
    return true;
  }
  if (!r.read_text(&text)) return false;
  out->assign(text.data(), text.size());
  return true;
}

bool read_str(Reader& r, std::string* out) {
  std::string_view v;
  if (!r.read_text(&v)) return false;
  out->assign(v.data(), v.size());
  return true;
}

// An icon: uint MDI index, or text in its place.
bool read_icon(Reader& r, uint32_t* mdi, std::string* text) {
  uint32_t idx;
  if (r.read_uint(&idx)) {
    if (idx > 0xFFFF) return false;
    *mdi = idx == 0 ? 0 : kMdiBase + idx;
    if (text != nullptr) text->clear();
    return true;
  }
  if (text == nullptr) return false;
  if (!read_str(r, text)) return false;
  *mdi = 0;
  return true;
}

bool read_color(Reader& r, uint16_t* out) {
  uint32_t v;
  if (!r.read_uint(&v) || v > 0xFFFF) return false;
  *out = static_cast<uint16_t>(v);
  return true;
}

bool read_slot(Reader& r, uint32_t* slot) { return r.read_uint(slot) && *slot < P2Session::kSlots; }

// Skips what is left of an array whose first `used` of `count` elements were read: newer servers may add
// trailing elements.
bool skip_rest(Reader& r, uint32_t count, uint32_t used) {
  for (uint32_t i = used; i < count; ++i) {
    if (!r.skip()) return false;
  }
  return true;
}

std::string slot_entity(uint32_t slot) { return "#" + std::to_string(slot); }

}  // namespace

// ---------------------------------------------------------------- P2Session

P2Session::P2Session(PanelState* state, Send send, Log log) : st_(state), send_(send), log_(log) {
  slots_ = static_cast<SlotRef*>(p2::mem_alloc(sizeof(SlotRef) * kSlots * 2));
  if (slots_ != nullptr) std::memset(static_cast<void*>(slots_), 0, sizeof(SlotRef) * kSlots * 2);
}

P2Session::~P2Session() {
  p2::mem_free(slots_);
  p2::mem_free(frame_);
}

void P2Session::logf(const char* fmt, ...) {
  if (log_ == nullptr) return;
  char buf[160];
  va_list ap;
  va_start(ap, fmt);
  std::vsnprintf(buf, sizeof(buf), fmt, ap);
  va_end(ap);
  log_(buf);
}

void P2Session::send(const std::string& m) {
  if (send_ != nullptr && link_) send_(m);
}

std::string P2Session::hello() const {
  std::string out;
  cbor::Writer w(&out);
  uint32_t hashes[LayoutCache::kMaxEntries];
  const size_t n = cache_.hashes(hashes, LayoutCache::kMaxEntries);
  w.array(8);
  w.uint(p2::kHello);
  w.array(2);
  w.uint(p2::kMajor);
  w.uint(p2::kMinor);
  w.text(device_.firmware);
  w.text(device_.board);
  w.uint(static_cast<uint32_t>(device_.width));
  w.uint(static_cast<uint32_t>(device_.height));
  // The 1.0 startup caps, the same names (core/protocol.h ev_startup), without p2.
  std::string caps;
  const auto cap = [&caps](bool on, const char* name) {
    if (!on) return;
    if (!caps.empty()) caps.push_back('+');
    caps.append(name);
  };
  cap(device_.card_data, "cardData");
  cap(device_.touch, "touch");
  cap(device_.doorbell, "doorbell");
  cap(device_.lux, "lux");
  cap(device_.voice, "voice");
  cap(device_.photo, "photo");
  cap(device_.cache && card_ != nullptr, "cache");
  cap(true, "layout");  // the density and home layout screen keys (5, 6)
  cap(device_.swipe, "swipe");
  cap(device_.backlight_pwm, "backlight-pwm");
  cap(device_.ota, "ota");
  w.text(caps);
  w.array(n);
  for (size_t i = 0; i < n; ++i) w.uint(hashes[i]);
  return out;
}

void P2Session::on_link(bool up, uint32_t now_ms) {
  link_ = up;
  if (up) {
    fallback_armed_ = false;
    have_key_ = false;  // a new key with every link
    held_ack_.clear();
    readings_due_ = true;
    send(hello());
    if (card_ != nullptr && device_.cache) send_cache_state();
    return;
  }
  ack_due_ = false;
  pending_ = false;
  if (active_) {
    fallback_armed_ = true;
    down_ms_ = now_ms;
  }
}

bool P2Session::take_fallback(uint32_t now_ms) {
  if (!active_ || !fallback_armed_ || link_ || now_ms - down_ms_ < kFallbackMs) return false;
  active_ = false;
  fallback_armed_ = false;
  have_page_ = false;
  have_state_ = false;
  logf("[p2] link down %u s: back to protocol 1.0 on MQTT", static_cast<unsigned>(kFallbackMs / 1000));
  return true;
}

void P2Session::resync() {
  ++stats_.resyncs;
  if (!have_page_) return;
  std::string out;
  cbor::Writer w(&out);
  w.array(2);
  w.uint(p2::kResync);
  w.uint(page_id_);
  send(out);
}

void P2Session::send_ack() {
  std::string out;
  cbor::Writer w(&out);
  w.array(3);
  w.uint(p2::kAck);
  w.uint(page_id_);
  w.uint(seq_);
  send(out);
}

void P2Session::send_sensor(uint8_t kind, int64_t value) {
  std::string out;
  cbor::Writer w(&out);
  w.array(3);
  w.uint(p2::kSensor);
  w.uint(kind);
  w.integer(value);
  send(out);
}

void P2Session::send_lux(uint32_t now_ms) {
  if (!have_lux_ || !active_ || !link_ || !lux_report_.should_publish(lux_, now_ms)) return;
  send_sensor(p2::kSensorLux, static_cast<int64_t>(lux_ * 100.f + 0.5f));
}

void P2Session::send_backlight(uint32_t now_ms) {
  if (backlight_ < 0 || !active_ || !link_ ||
      !backlight_report_.should_publish(static_cast<uint8_t>(backlight_), now_ms)) {
    return;
  }
  send_sensor(p2::kSensorBacklight, backlight_);
}

void P2Session::send_rssi(uint32_t now_ms) {
  if (!have_rssi_ || !active_ || !link_ || !rssi_report_.should_publish(rssi_, now_ms)) return;
  send_sensor(p2::kSensorRssi, rssi_);
}

void P2Session::report_lux(float lux, uint32_t now_ms) {
  if (!(lux >= 0.f) || lux > 200000.f) return;  // NaN or out of the sensor's range: not a reading
  have_lux_ = true;
  lux_ = lux;
  send_lux(now_ms);
}

void P2Session::report_backlight(uint8_t pct, uint32_t now_ms) {
  backlight_ = pct > 100 ? 100 : pct;
  send_backlight(now_ms);
}

void P2Session::report_rssi(int dbm, uint32_t now_ms) {
  if (dbm >= 0 || dbm < -127) return;  // 0: not associated
  have_rssi_ = true;
  rssi_ = dbm;
  send_rssi(now_ms);
}

void P2Session::loop(uint32_t now_ms) {
  if (!ack_due_ || !link_) return;
  if (now_ms - last_ack_ms_ >= kAckIntervalMs || now_ms - last_rx_ms_ >= kAckIdleMs) {
    send_ack();
    ack_due_ = false;
    last_ack_ms_ = now_ms;
  }
}

uint8_t P2Session::on_message(const uint8_t* p, size_t n, uint32_t now_ms) {
  ++stats_.messages;
  stats_.bytes += static_cast<uint32_t>(n);
  frame_ready_ = false;
  uint8_t result = kNone;
  Reader r(p, n);
  uint32_t count = 0, kind = 0;
  if (!cbor::validate(p, n) || !r.read_array(&count) || count < 1 || !r.read_uint(&kind)) {
    ++stats_.refused;
    logf("[p2] refused a message of %u bytes that is not CBOR in the subset", static_cast<unsigned>(n));
    resync();
    return kRefused;
  }
  if (kind == p2::kRelease) {
    const bool was = active_;
    active_ = false;
    fallback_armed_ = false;
    have_page_ = false;
    have_state_ = false;
    pending_ = false;
    ack_due_ = false;
    readings_due_ = true;  // taken again on this link: all of them again
    if (was) logf("[p2] the server released the screen: back to protocol 1.0 on MQTT");
    return was ? kReleased : kNone;
  }
  if (!active_ && kind < p2::kHello) {
    active_ = true;
    result |= kActivated;
    logf("[p2] the server speaks protocol 2: 1.0 on MQTT is off");
  }
  if (readings_due_ && active_ && kind < p2::kHello) {
    // The server's first message on this link: every reading it may not have, at once.
    readings_due_ = false;
    lux_report_.reset();
    backlight_report_.reset();
    rssi_report_.reset();
    send_lux(now_ms);
    send_backlight(now_ms);
    send_rssi(now_ms);
  }
  fallback_armed_ = false;
  last_rx_ms_ = now_ms;
  bool ok = true;
  switch (kind) {
    case p2::kLayout: {
      // [1, page, hash, type, title, nav, body...]: the hash covers everything from type on.
      uint32_t page, hash;
      ok = count >= 4 && r.read_uint(&page) && r.read_uint(&hash);
      if (ok) ok = on_layout(hash, r.pos(), static_cast<size_t>(p + n - r.pos()));
      if (ok && pending_ && pending_hash_ == hash) {
        pending_ = false;
        ok = show(pending_page_, hash, &result);
      }
      break;
    }
    case p2::kShow: {
      uint32_t page, hash;
      ok = count >= 3 && r.read_uint(&page) && page <= 0xFF && r.read_uint(&hash);
      if (ok) ok = show(static_cast<uint8_t>(page), hash, &result);
      break;
    }
    case p2::kState:
    case p2::kDelta: {
      uint32_t page, seq, changes;
      ok = count >= 4 && r.read_uint(&page) && r.read_uint(&seq);
      if (!ok) break;
      if (!have_page_ || page != page_id_) {
        ++stats_.skipped;  // for a page that is not (or no longer) shown
        break;
      }
      if (kind == p2::kDelta) {
        if (!have_state_ || seq == seq_ || static_cast<int32_t>(seq - seq_) < 0) {
          ++stats_.skipped;  // before the state, or a repeat
          break;
        }
        if (seq != seq_ + 1) {
          logf("[p2] page %u: delta %u after %u, a gap: resync", static_cast<unsigned>(page),
               static_cast<unsigned>(seq), static_cast<unsigned>(seq_));
          resync();
          break;
        }
      }
      const uint8_t* at = r.pos();
      if (!r.read_array(&changes)) {
        ok = false;
        break;
      }
      Reader body(at, static_cast<size_t>(p + n - at));
      if (!body.skip()) {
        ok = false;
        break;
      }
      const size_t len = static_cast<size_t>(body.pos() - at);
      if (!apply_changes(at, len, false)) {
        ok = false;
        break;
      }
      apply_changes(at, len, true);
      seq_ = seq;
      if (kind == p2::kState) {
        if (!have_state_) {
          have_state_ = true;
          st_->card_ready_ = true;
          st_->bump();
        }
        send_ack();  // a state is acked at once
        ack_due_ = false;
        last_ack_ms_ = now_ms;
      } else {
        ack_due_ = true;
      }
      break;
    }
    case p2::kScreen:
      ok = on_screen(p, n, &result);
      break;
    case p2::kPopup:
      ok = on_popup(p, n);
      break;
    case p2::kFrame:
      ok = on_frame(p, n, &result);
      break;
    case p2::kCachePlan:
    case p2::kCachePut:
    case p2::kFrameFromCache:
    case p2::kCacheKey:
      ok = on_cache(kind, p, n, &result);
      break;
    default:
      break;  // a kind this firmware does not know: skipped
  }
  if (!ok) {
    ++stats_.refused;
    logf("[p2] refused message kind %u (%u bytes): resync", static_cast<unsigned>(kind), static_cast<unsigned>(n));
    resync();
    result |= kRefused;
  }
  return result;
}

bool P2Session::on_layout(uint32_t hash, const uint8_t* body, size_t body_len) {
  if (cbor::fnv1a(body, body_len) != hash) {
    logf("[p2] layout %08x: the hash does not match its bytes", static_cast<unsigned>(hash));
    return false;
  }
  if (!build(body, body_len, false)) {
    logf("[p2] layout %08x does not parse", static_cast<unsigned>(hash));
    return false;
  }
  ++stats_.layouts;
  if (!cache_.put(hash, body, body_len)) {
    logf("[p2] no room for layout %08x (%u bytes)", static_cast<unsigned>(hash), static_cast<unsigned>(body_len));
    return false;
  }
  logf("[p2] layout %08x cached: %u bytes (cache %u layouts, %u bytes)", static_cast<unsigned>(hash),
       static_cast<unsigned>(body_len), static_cast<unsigned>(cache_.count()), static_cast<unsigned>(cache_.bytes()));
  return true;
}

bool P2Session::show(uint8_t page, uint32_t hash, uint8_t* result) {
  (void)result;
  const uint8_t* p;
  size_t n;
  if (!cache_.get(hash, &p, &n)) {
    pending_ = true;
    pending_page_ = page;
    pending_hash_ = hash;
    ++stats_.needs;
    std::string out;
    cbor::Writer w(&out);
    w.array(2);
    w.uint(p2::kNeed);
    w.uint(hash);
    send(out);
    return true;
  }
  if (!build(p, n, true)) return false;  // checked when it was cached: should not happen
  page_id_ = page;
  hash_ = hash;
  have_page_ = true;
  have_state_ = type_ == p2::kDoorbell;  // a doorbell page has no state
  seq_ = 0;
  ack_due_ = false;
  return true;
}

bool P2Session::build(const uint8_t* p, size_t n, bool commit) {
  if (slots_ == nullptr) return false;
  SlotRef* table = slots_ + kSlots;  // the second half: built here, copied over the first on commit
  std::memset(static_cast<void*>(table), 0, sizeof(SlotRef) * kSlots);
  Reader r(p, n);
  uint32_t type, nav_n;
  std::string title;
  if (!r.read_uint(&type) || page_name(static_cast<uint8_t>(type)) == nullptr || type > 0xFF) return false;
  if (!read_str(r, &title)) return false;
  NavButton nav[2];
  if (!r.read_array(&nav_n)) return false;
  for (uint32_t k = 0; k < nav_n; ++k) {
    uint32_t len, slot;
    if (!r.read_array(&len)) return false;
    if (len == 0 || k >= 2) {
      if (!skip_rest(r, len, 0)) return false;
      continue;
    }
    if (len < 3 || !read_slot(r, &slot) || !read_icon(r, &nav[k].icon, nullptr) || !read_color(r, &nav[k].color) ||
        !skip_rest(r, len, 3)) {
      return false;
    }
    nav[k].entity = slot_entity(slot);
    table[slot] = SlotRef{kNavSlot, static_cast<uint8_t>(k), 0, 0};
  }

  CardList list;
  Thermo thermo;
  DataPage data;
  Screensaver saver;
  Doorbell door;
  Photo photo;
  uint32_t count;
  if (type == p2::kGrid || type == p2::kGrid2 || type == p2::kEntities) {
    list.title = title;
    list.prev = nav[0];
    list.next = nav[1];
    if (!r.read_array(&count)) return false;
    for (uint32_t i = 0; i < count; ++i) {
      uint32_t len, slot;
      Item it;
      if (!r.read_array(&len) || len < 5 || !read_slot(r, &slot) || !read_code(r, kItemKinds, &it.type) ||
          !read_icon(r, &it.icon, &it.icon_text) || !read_color(r, &it.color) || !read_str(r, &it.name) ||
          !skip_rest(r, len, 5) || i > 0xFF) {
        return false;
      }
      it.name = normalize_newlines(it.name);
      it.entity = it.type == "delete" ? std::string() : slot_entity(slot);
      table[slot] = SlotRef{kListItem, static_cast<uint8_t>(i), 0, 0};
      list.items.push_back(std::move(it));
    }
  } else if (type == p2::kThermo) {
    uint32_t len, slot, detail, modes;
    int32_t mn, mx, step;
    thermo.title = title;
    thermo.prev = nav[0];
    thermo.next = nav[1];
    if (!r.read_array(&len) || len < 10 || !read_slot(r, &slot) || !read_icon(r, &thermo.unit_icon, nullptr) ||
        !r.read_int(&mn) || !r.read_int(&mx) || !r.read_int(&step) || !r.read_uint(&detail) ||
        !read_str(r, &thermo.lbl_current) || !read_str(r, &thermo.lbl_state) || !read_str(r, &thermo.lbl_action) ||
        !r.read_array(&modes)) {
      return false;
    }
    thermo.entity = slot_entity(slot);
    thermo.min = mn;
    thermo.max = mx;
    thermo.step = step > 0 ? step : 5;
    thermo.has_detail = detail != 0;
    thermo.lbl_action = normalize_newlines(thermo.lbl_action);
    table[slot] = SlotRef{kThermoSlot, 0, 0, 0};
    for (uint32_t m = 0; m < modes; ++m) {
      uint32_t ml, ms;
      ThermoMode mode;
      if (!r.read_array(&ml) || ml < 3 || !read_slot(r, &ms) || !read_icon(r, &mode.icon, nullptr) ||
          !read_str(r, &mode.mode) || !skip_rest(r, ml, 3) || m >= 8) {
        return false;
      }
      table[ms] = SlotRef{kThermoMode, static_cast<uint8_t>(m), 0, 0};
      thermo.modes.push_back(std::move(mode));
    }
    if (!skip_rest(r, len, 10)) return false;
  } else if (type == p2::kData) {
    uint32_t len, pages, head, sections;
    int32_t index;
    data.title = title;
    data.prev = nav[0];
    data.next = nav[1];
    if (!r.read_array(&len) || len < 5 || !read_str(r, &data.layout) || !r.read_int(&index) ||
        !r.read_uint(&pages) || !read_slot(r, &head) || !r.read_array(&sections) || sections > 4) {
      return false;
    }
    data.page = index;
    data.pages = static_cast<int>(pages);
    data.problems_target = slot_entity(head);
    table[head] = SlotRef{kDataHeader, 0, 0, 0};
    for (uint32_t s = 0; s < sections; ++s) {
      uint32_t sl, sslot, cols, items;
      DataSection sec;
      if (!r.read_array(&sl) || sl < 5 || !read_slot(r, &sslot) || !read_code(r, kSectionTypes, &sec.type) ||
          !read_str(r, &sec.title) || !r.read_uint(&cols) || !r.read_array(&items) || items > 32) {
        return false;
      }
      sec.columns = static_cast<int>(cols);
      table[sslot] = SlotRef{kDataSection, static_cast<uint8_t>(s), 0, 0};
      for (uint32_t i = 0; i < items; ++i) {
        uint32_t il, islot, trend = 0;
        DataItem it;
        if (!r.read_array(&il) || il < 4 || !read_slot(r, &islot) || !read_icon(r, &it.icon, nullptr) ||
            !read_str(r, &it.label) || !read_str(r, &it.unit) || (il > 4 && !r.read_uint(&trend)) ||
            !skip_rest(r, il, il > 4 ? 5 : 4)) {
          return false;
        }
        it.trend = trend != 0;
        it.entity = slot_entity(islot);
        table[islot] = SlotRef{kDataItem, static_cast<uint8_t>(s), static_cast<uint8_t>(i), 0};
        sec.items.push_back(std::move(it));
      }
      if (!skip_rest(r, sl, 5)) return false;
      data.sections.push_back(std::move(sec));
    }
    if (!skip_rest(r, len, 5)) return false;
  } else if (type == p2::kScreensaver) {
    uint32_t len, weather, status;
    if (!r.read_array(&len) || len < 2 || !r.read_array(&weather) || weather > 8) return false;
    for (uint32_t k = 0; k < weather; ++k) {
      uint32_t slot;
      if (!read_slot(r, &slot)) return false;
      table[slot] = SlotRef{kWeather, static_cast<uint8_t>(k), 0, 0};
      saver.weather.emplace_back();
    }
    if (!r.read_array(&status)) return false;
    for (uint32_t k = 0; k < status; ++k) {
      uint32_t slot;
      if (!read_slot(r, &slot)) return false;
      if (k < 2) table[slot] = SlotRef{kSaverStatus, static_cast<uint8_t>(k), 0, 0};
    }
    if (!skip_rest(r, len, 2)) return false;
  } else if (type == p2::kPhoto) {
    uint32_t len, transition, show, ws, ds, ps;
    if (!r.read_array(&len) || len < 5 || !r.read_uint(&transition) || !r.read_uint(&show) || !read_slot(r, &ws) ||
        !read_slot(r, &ds) || !read_slot(r, &ps) || !skip_rest(r, len, 5)) {
      return false;
    }
    photo.transition = static_cast<int>(transition > 2 ? 1 : transition);
    photo.show_time = (show & 1) != 0;
    photo.show_date = (show & 2) != 0;
    table[ws] = SlotRef{kPhotoWeather, 0, 0, 0};
    table[ds] = SlotRef{kPhotoText, 0, 0, 0};
    table[ps] = SlotRef{kPhotoText, 1, 0, 0};
  } else {  // doorbell
    uint32_t len, timeout;
    if (!r.read_array(&len) || len < 1 || !r.read_uint(&timeout) || !skip_rest(r, len, 1)) return false;
    door.caption = title;
    door.timeout_s = timeout;
  }
  // Anything after the body is for newer firmware.
  while (!r.at_end()) {
    if (!r.skip()) return false;
  }
  if (!commit) return true;

  std::memcpy(static_cast<void*>(slots_), table, sizeof(SlotRef) * kSlots);
  type_ = static_cast<uint8_t>(type);
  PanelState& s = *st_;
  s.page_ = page_name(type_);
  s.card_page_ = s.page_;
  ++s.view_;
  s.detail_entity_.clear();
  s.detail_ready_ = false;
  s.card_ready_ = type_ == p2::kDoorbell || type_ == p2::kPhoto;  // the rest when their state comes
  switch (type_) {
    case p2::kThermo:
      s.thermo_ = std::move(thermo);
      break;
    case p2::kData:
      s.data_ = std::move(data);
      break;
    case p2::kScreensaver:
      // The clock and date stay; the weather and status icons come with the state.
      s.saver_.weather = std::move(saver.weather);
      s.saver_.status_icon[0] = s.saver_.status_icon[1] = 0;
      s.saver_.status_color[0] = s.saver_.status_color[1] = 0xFFFF;
      break;
    case p2::kDoorbell:
      s.doorbell_ = std::move(door);
      break;
    case p2::kPhoto:
      s.photo_ = std::move(photo);
      break;
    default:
      s.list_ = std::move(list);
      break;
  }
  s.bump();
  return true;
}

bool P2Session::apply_changes(const uint8_t* p, size_t n, bool commit) {
  Reader r(p, n);
  uint32_t count;
  if (!r.read_array(&count)) return false;
  for (uint32_t i = 0; i < count; ++i) {
    uint32_t len, slot, fid;
    if (!r.read_array(&len) || len < 3 || !r.read_uint(&slot) || !r.read_uint(&fid)) return false;
    if (slot >= kSlots || slots_[slot].kind == kNoSlot) {
      if (!commit) ++stats_.skipped;
      if (!r.skip()) return false;
    } else if (!apply_one(slot, fid, &r, commit)) {
      return false;
    }
    if (!skip_rest(r, len, 3)) return false;
  }
  return true;
}

// One change. The value is the reader's next item; it is always consumed, also for a fid the slot does not use.
bool P2Session::apply_one(uint32_t slot, uint32_t fid, void* reader, bool commit) {
  Reader& r = *static_cast<Reader*>(reader);
  const SlotRef ref = slots_[slot];
  PanelState& s = *st_;
  std::string text;
  uint32_t mdi = 0;
  uint16_t color = 0;
  int32_t num = 0;
  bool redraw = true;  // the page is rebuilt; a data section redraws in place instead
  int section = -1;

  // Reads the value as `want` into the locals above; false if it is another type.
  enum Want { kText, kInt, kIconV, kColorV, kSkip };
  Want want = kSkip;
  switch (ref.kind) {
    case kNavSlot:
    case kSaverStatus:
      want = fid == p2::kIcon ? kIconV : (fid == p2::kColor ? kColorV : kSkip);
      break;
    case kListItem:
    case kWeather:
    case kPhotoWeather:
      want = fid == p2::kValue || fid == p2::kSub ? kText
             : fid == p2::kIcon                   ? kIconV
             : fid == p2::kColor                  ? kColorV
                                                  : kSkip;
      break;
    case kPhotoText:
      want = fid == p2::kValue ? kText : kSkip;
      break;
    case kThermoSlot:
      want = fid == p2::kValue || fid == p2::kStateF ? kText : (fid == p2::kLo || fid == p2::kHi ? kInt : kSkip);
      break;
    case kThermoMode:
      want = fid == p2::kColor ? kColorV : (fid == p2::kActive ? kInt : kSkip);
      break;
    case kDataHeader:
      want = fid == p2::kValue || fid == p2::kLevel ? kInt : kSkip;
      break;
    case kDataSection:
      want = fid == p2::kSummary ? kText : kSkip;  // kRows is read below
      break;
    case kDataItem:
      want = fid == p2::kValue || fid == p2::kSub || fid == p2::kDetail || fid == p2::kLo || fid == p2::kHi ? kText
             : fid == p2::kLevel || fid == p2::kPermille                                                 ? kInt
             : fid == p2::kIcon                                                                          ? kIconV
                                                                                                         : kSkip;
      break;
    default:
      break;
  }
  // Values with a shape of their own.
  if (ref.kind == kDataItem && fid == p2::kStateF) {
    const DataSection* sec = ref.a < s.data_.sections.size() ? &s.data_.sections[ref.a] : nullptr;
    const bool alerts = sec != nullptr && sec->type == "alerts";
    if (!(alerts ? read_code(r, kAlertStates, &text) : read_code(r, kStatusStates, &text))) return false;
    if (commit && sec != nullptr && ref.b < sec->items.size()) {
      s.data_.sections[ref.a].items[ref.b].state = text;
      s.data_.sections[ref.a].rev = ++s.section_rev_;
    }
    return true;
  }
  if (ref.kind == kDataItem && fid == p2::kPoints) {
    const uint8_t* pts;
    size_t len;
    if (!r.read_bytes(&pts, &len)) return false;
    if (commit && ref.a < s.data_.sections.size()) {
      DataSection& sec = s.data_.sections[ref.a];
      if (sec.trends.size() <= ref.b) sec.trends.resize(ref.b + 1);
      auto& points = sec.trends[ref.b].points;
      points.clear();
      for (size_t i = 0; i < len && i < 240; ++i) points.push_back(pts[i] == 255 ? -1 : pts[i]);
      sec.rev = ++s.section_rev_;
    }
    return true;
  }
  if (ref.kind == kDataSection && fid == p2::kRows) {
    uint32_t rows;
    if (!r.read_array(&rows) || rows > 64) return false;
    std::vector<DataItem> items;
    for (uint32_t i = 0; i < rows; ++i) {
      uint32_t len;
      DataItem it;
      if (!r.read_array(&len) || len < 3 || !read_code(r, kAlertStates, &it.state) || !read_str(r, &it.label) ||
          !read_str(r, &it.sub) || !skip_rest(r, len, 3)) {
        return false;
      }
      if (commit) items.push_back(std::move(it));
    }
    if (commit && ref.a < s.data_.sections.size()) {
      s.data_.sections[ref.a].items = std::move(items);
      s.data_.sections[ref.a].rev = ++s.section_rev_;
    }
    return true;
  }
  switch (want) {
    case kText:
      if (!read_str(r, &text)) return false;
      break;
    case kInt:
      if (!r.read_int(&num)) return false;
      break;
    case kIconV:
      if (!read_icon(r, &mdi, ref.kind == kListItem || ref.kind == kWeather || ref.kind == kPhotoWeather ? &text
                                                                                                     : nullptr)) {
        return false;
      }
      break;
    case kColorV:
      if (!read_color(r, &color)) return false;
      break;
    case kSkip:
      if (!commit) ++stats_.skipped;
      return r.skip();
  }
  if (!commit) return true;

  switch (ref.kind) {
    case kNavSlot: {
      NavButton* nav[2] = {nullptr, nullptr};
      if (type_ == p2::kThermo) {
        nav[0] = &s.thermo_.prev;
        nav[1] = &s.thermo_.next;
      } else if (type_ == p2::kData) {
        nav[0] = &s.data_.prev;
        nav[1] = &s.data_.next;
      } else {
        nav[0] = &s.list_.prev;
        nav[1] = &s.list_.next;
      }
      NavButton& b = *nav[ref.a & 1];
      if (fid == p2::kIcon) b.icon = mdi;
      if (fid == p2::kColor) b.color = color;
      break;
    }
    case kListItem: {
      if (ref.a >= s.list_.items.size()) return true;
      Item& it = s.list_.items[ref.a];
      if (fid == p2::kValue) it.value = normalize_newlines(text);
      if (fid == p2::kSub) it.name = normalize_newlines(text);
      if (fid == p2::kIcon) {
        it.icon = mdi;
        it.icon_text = text;
      }
      if (fid == p2::kColor) it.color = color;
      break;
    }
    case kThermoSlot:
      if (fid == p2::kValue) s.thermo_.current = text;
      if (fid == p2::kStateF) s.thermo_.state = normalize_newlines(text);
      if (fid == p2::kHi) s.thermo_.target = num;
      if (fid == p2::kLo) s.thermo_.target2 = num;
      break;
    case kThermoMode:
      if (ref.a >= s.thermo_.modes.size()) return true;
      if (fid == p2::kColor) s.thermo_.modes[ref.a].color = color;
      if (fid == p2::kActive) s.thermo_.modes[ref.a].active = num != 0;
      break;
    case kDataHeader:
      if (fid == p2::kValue) s.data_.problems = num;
      if (fid == p2::kLevel) s.data_.problem_level = num;
      break;
    case kDataSection:
      if (ref.a >= s.data_.sections.size()) return true;
      s.data_.sections[ref.a].summary = text;
      section = ref.a;
      break;
    case kDataItem: {
      if (ref.a >= s.data_.sections.size() || ref.b >= s.data_.sections[ref.a].items.size()) return true;
      DataSection& sec = s.data_.sections[ref.a];
      DataItem& it = sec.items[ref.b];
      if (fid == p2::kLo || fid == p2::kHi) {
        if (sec.trends.size() <= ref.b) sec.trends.resize(ref.b + 1);
        (fid == p2::kLo ? sec.trends[ref.b].lo : sec.trends[ref.b].hi) = text;
      }
      if (fid == p2::kValue) it.value = text;
      if (fid == p2::kSub) it.sub = text;
      if (fid == p2::kDetail) it.stat2 = text;
      if (fid == p2::kLevel) it.level = num;
      if (fid == p2::kPermille) it.permille = num;
      if (fid == p2::kIcon) it.icon = mdi;
      section = ref.a;
      break;
    }
    case kWeather: {
      if (ref.a >= s.saver_.weather.size()) return true;
      WeatherSlot& w = s.saver_.weather[ref.a];
      if (fid == p2::kValue) w.value = text;
      if (fid == p2::kSub) w.name = text;
      if (fid == p2::kIcon) {
        w.icon = mdi;
        w.icon_text = text;
      }
      if (fid == p2::kColor) w.color = color;
      break;
    }
    case kPhotoWeather: {
      WeatherSlot& w = s.photo_.weather;
      if (fid == p2::kValue) w.value = text;
      if (fid == p2::kSub) w.name = text;
      if (fid == p2::kIcon) {
        w.icon = mdi;
        w.icon_text = text;
      }
      if (fid == p2::kColor) w.color = color;
      break;
    }
    case kPhotoText:
      (ref.a == 0 ? s.photo_.taken : s.photo_.place) = text;
      break;
    case kSaverStatus:
      if (fid == p2::kIcon) s.saver_.status_icon[ref.a & 1] = mdi;
      if (fid == p2::kColor) s.saver_.status_color[ref.a & 1] = color;
      break;
    default:
      redraw = false;
      break;
  }
  if (section >= 0) {
    s.data_.sections[section].rev = ++s.section_rev_;  // redrawn in place (ui/card_data.cpp data_loop)
  } else if (redraw) {
    s.bump();
  }
  return true;
}

bool P2Session::on_screen(const uint8_t* p, size_t n, uint8_t* result) {
  Reader r(p, n);
  uint32_t count, kind, key;
  if (!r.read_array(&count) || count < 3 || !r.read_uint(&kind) || !r.read_uint(&key)) return false;
  Command c;
  switch (key) {
    case p2::kDim: {
      uint32_t len, v;
      if (!r.read_array(&len) || len < 2) return false;
      c.kind = CmdKind::Dimmode;
      for (uint32_t i = 0; i < len; ++i) {
        if (!r.read_uint(&v)) return false;
        if (i < 3) c.fields.push_back(std::to_string(v));
      }
      break;
    }
    case p2::kTimeout: {
      uint32_t v;
      if (!r.read_uint(&v)) return false;
      c.kind = CmdKind::Timeout;
      c.fields.push_back(std::to_string(v));
      *result |= kTimeoutChanged;
      break;
    }
    case p2::kDate: {
      std::string text;
      if (!read_str(r, &text)) return false;
      c.kind = CmdKind::Date;
      c.fields.push_back(std::move(text));
      break;
    }
    case p2::kClock12h: {
      uint32_t v;
      if (!r.read_uint(&v)) return false;
      if (clock_ != nullptr) clock_->set_twelve_hour(v != 0);
      return true;
    }
    case p2::kDensity: {
      uint32_t v;
      if (!r.read_uint(&v)) return false;
      st_->set_density(v == 1 ? Density::Compact : Density::Comfortable);
      return true;
    }
    case p2::kHomeLayout: {
      uint32_t v;
      if (!r.read_uint(&v)) return false;
      st_->set_home_layout(v == 1 ? HomeLayout::Split : HomeLayout::Classic);
      return true;
    }
    default:
      return true;  // a setting this firmware does not know
  }
  st_->apply(c);
  return true;
}

bool P2Session::on_popup(const uint8_t* p, size_t n) {
  // [6, kind, slot, [fields...]]: the fields of 1.0's entityUpdateDetail after its first (the entity, which the
  // slot replaces; a notification has no slot and sends them all). Text or numbers.
  Reader r(p, n);
  uint32_t count, k, kind, slot, nf;
  if (!r.read_array(&count) || count < 4 || !r.read_uint(&k) || !r.read_uint(&kind) || !r.read_uint(&slot) ||
      !r.read_array(&nf) || nf > 32) {
    return false;
  }
  Command c;
  c.kind = CmdKind::EntityUpdateDetail;
  if (kind != p2::kPopupNotify) c.fields.push_back(slot_entity(slot));
  for (uint32_t i = 0; i < nf; ++i) {
    std::string_view t;
    uint32_t u;
    int32_t v;
    if (r.read_text(&t)) {
      c.fields.emplace_back(t);
    } else if (r.read_uint(&u)) {
      c.fields.push_back(std::to_string(u));
    } else if (r.read_int(&v)) {
      c.fields.push_back(std::to_string(v));
    } else {
      return false;
    }
  }
  if (kind == p2::kPopupNotify) {
    Command page;
    page.kind = CmdKind::PageType;
    page.fields.emplace_back("popupNotify");
    st_->apply(page);
  } else if (kind != p2::kPopupLight && kind != p2::kPopupShutter) {
    return true;
  }
  st_->apply(c);  // a light or shutter popup only if the screen opened it for this slot
  return true;
}

bool P2Session::on_frame(const uint8_t* p, size_t n, uint8_t* result) {
  // [7, seq, chunk, of, bytes]: chunks in order, of 8 KB or less.
  Reader r(p, n);
  uint32_t count, k, seq, chunk, of;
  const uint8_t* data;
  size_t len;
  if (!r.read_array(&count) || count < 5 || !r.read_uint(&k) || !r.read_uint(&seq) || !r.read_uint(&chunk) ||
      !r.read_uint(&of) || !r.read_bytes(&data, &len) || of == 0 || chunk >= of) {
    return false;
  }
  if (frame_ == nullptr) {
    frame_ = static_cast<uint8_t*>(p2::mem_alloc(kMaxFrameBytes));
    if (frame_ == nullptr) return true;  // no memory: the frame is dropped, and the server sends the next
  }
  if (chunk == 0) {
    frame_seq_ = seq;
    frame_len_ = 0;
    frame_next_chunk_ = 0;
  }
  if (seq != frame_seq_ || chunk != frame_next_chunk_ || frame_len_ + len > kMaxFrameBytes) {
    frame_next_chunk_ = UINT32_MAX;  // a chunk went missing: wait for the next frame's first
    return true;
  }
  std::memcpy(frame_ + frame_len_, data, len);
  frame_len_ += len;
  ++frame_next_chunk_;
  if (frame_next_chunk_ == of) {
    frame_ready_ = true;
    *result |= kFrameReady;
  }
  return true;
}

bool P2Session::take_frame(uint32_t* seq, const uint8_t** jpeg, size_t* len) {
  if (!frame_ready_) return false;
  frame_ready_ = false;
  frame_next_chunk_ = UINT32_MAX;
  *seq = frame_seq_;
  *jpeg = frame_;
  *len = frame_len_;
  return true;
}

bool P2Session::on_cache(uint32_t kind, const uint8_t* p, size_t n, uint8_t* result) {
  Reader r(p, n);
  uint32_t count, k;
  if (!r.read_array(&count) || !r.read_uint(&k)) return false;
  const auto read_id = [&r](CardId* id) {
    const uint8_t* d;
    size_t len;
    if (!r.read_bytes(&d, &len) || len != sizeof(id->b)) return false;
    std::memcpy(id->b, d, sizeof(id->b));
    return true;
  };
  switch (kind) {
    case p2::kCachePlan: {
      // [9, set, [[id, size], ...]]
      uint32_t set, items;
      if (count < 3 || !r.read_uint(&set) || !r.read_array(&items)) return false;
      std::vector<CardCache::Item> plan;
      plan.reserve(items);
      for (uint32_t i = 0; i < items; ++i) {
        uint32_t pair;
        CardCache::Item it;
        if (!r.read_array(&pair) || pair < 2 || !read_id(&it.id) || !r.read_uint(&it.size)) return false;
        for (uint32_t j = 2; j < pair; ++j) {
          if (!r.skip()) return false;
        }
        plan.push_back(it);
      }
      if (card_ == nullptr || set != p2::kSetPhotos) return true;  // not ours: skipped
      card_->set_plan(plan);
      logf("[card] plan: %u items, %u held, %u lacking", static_cast<unsigned>(plan.size()),
           static_cast<unsigned>(card_->held_count()), static_cast<unsigned>(card_->lacking().size()));
      send_cache_state();
      return true;
    }
    case p2::kCachePut: {
      // [10, id, offset, bytes]
      CardId id;
      uint32_t offset;
      const uint8_t* data;
      size_t len;
      if (count < 4 || !read_id(&id) || !r.read_uint(&offset) || !r.read_bytes(&data, &len)) return false;
      if (card_ == nullptr) return true;
      const bool was = card_->ready();
      const uint32_t now = card_->put(id, offset, data, len);
      if (was && !card_->ready()) {
        logf("[card] a write failed: the card is detached");
        send_cache_state();
        return true;
      }
      std::string out;
      cbor::Writer w(&out);
      w.array(3);
      w.uint(p2::kCacheAck);
      w.bytes(id.b, sizeof(id.b));
      w.uint(now);
      send_cache_ack(out);
      return true;
    }
    case p2::kFrameFromCache: {
      // [11, seq, id]
      uint32_t seq;
      CardId id;
      if (count < 3 || !r.read_uint(&seq) || !read_id(&id)) return false;
      if (card_ == nullptr || !card_->has(id)) {
        send_card_miss(seq, id);
        return true;
      }
      card_frame_ = true;
      card_seq_ = seq;
      card_id_ = id;
      *result |= kCardFrame;
      return true;
    }
    case p2::kCacheKey: {
      // [12, key]
      const uint8_t* d;
      size_t len;
      if (count < 2 || !r.read_bytes(&d, &len) || len != sizeof(key_)) return false;
      std::memcpy(key_, d, sizeof(key_));
      have_key_ = true;
      return true;
    }
    default:
      return true;
  }
}

void P2Session::send_cache_state() {
  if (card_ == nullptr) return;
  std::string out;
  cbor::Writer w(&out);
  const std::vector<CardId> lack = card_->lacking();
  w.array(5);
  w.uint(p2::kCacheState);
  w.uint(p2::kSetPhotos);
  w.uint(card_->status());
  w.uint(card_->free_mb());
  w.array(lack.size());
  for (const auto& id : lack) w.bytes(id.b, sizeof(id.b));
  send(out);
}

void P2Session::send_cache_ack(const std::string& m) {
  if (card_busy_) {
    held_ack_ = m;
    return;
  }
  held_ack_.clear();
  send(m);
}

void P2Session::set_card_busy(bool busy) {
  card_busy_ = busy;
  if (!busy && !held_ack_.empty()) {
    send(held_ack_);
    held_ack_.clear();
  }
}

void P2Session::card_changed() {
  if (link_ && device_.cache) send_cache_state();
}

bool P2Session::take_card_frame(uint32_t* seq, CardId* id) {
  if (!card_frame_) return false;
  card_frame_ = false;
  *seq = card_seq_;
  *id = card_id_;
  return true;
}

void P2Session::send_card_miss(uint32_t seq, const CardId& id) {
  std::string out;
  cbor::Writer w(&out);
  w.array(3);
  w.uint(p2::kCacheMiss);
  w.uint(seq);
  w.bytes(id.b, sizeof(id.b));
  send(out);
}

bool P2Session::card_key(uint8_t out[32]) const {
  if (!have_key_) return false;
  std::memcpy(out, key_, sizeof(key_));
  return true;
}

bool P2Session::send_event(std::string_view ev) {
  // event,<name>,<a>,<b>[,<rest>]
  constexpr std::string_view kPrefix = "event,";
  if (ev.substr(0, kPrefix.size()) != kPrefix) return false;
  ev.remove_prefix(kPrefix.size());
  std::string_view parts[3];
  size_t np = 0;
  std::string_view name;
  {
    size_t comma = ev.find(',');
    name = ev.substr(0, comma);
    std::string_view rest = comma == std::string_view::npos ? std::string_view() : ev.substr(comma + 1);
    while (comma != std::string_view::npos && np < 3) {
      comma = np < 2 ? rest.find(',') : std::string_view::npos;  // the third part keeps its commas
      parts[np++] = rest.substr(0, comma);
      if (comma != std::string_view::npos) rest = rest.substr(comma + 1);
    }
  }
  // A slot ("#<n>") as a number, anything else as text.
  const auto target = [](cbor::Writer& w, std::string_view t) {
    if (t.size() > 1 && t.size() <= 4 && t[0] == '#') {
      uint32_t v = 0;
      bool digits = true;
      for (char ch : t.substr(1)) {
        if (ch < '0' || ch > '9') digits = false;
        v = v * 10 + static_cast<uint32_t>(ch - '0');
      }
      if (digits && v < kSlots) {
        w.uint(v);
        return;
      }
    }
    w.text(t);
  };
  std::string out;
  cbor::Writer w(&out);
  if (name == "buttonPress2" && np >= 2) {
    w.array(np >= 3 ? 5 : 4);
    w.uint(p2::kTap);
    w.uint(page_id_);
    target(w, parts[0]);
    w.text(parts[1]);
    if (np >= 3) w.text(parts[2]);
  } else if (name == "pageOpenDetail" && np >= 2) {
    w.array(3);
    w.uint(p2::kOpen);
    w.uint(page_id_);
    target(w, parts[1]);
  } else if (name == "sleepReached") {
    w.array(2);
    w.uint(p2::kSleep);
    w.uint(page_id_);
  } else if (name == "renderCurrentPage") {
    resync();
    return true;
  } else if (name == "frameAck" && np >= 1) {
    uint32_t v = 0;
    for (char ch : parts[0]) v = v * 10 + static_cast<uint32_t>(ch - '0');
    w.array(2);
    w.uint(p2::kFrameAck);
    w.uint(v);
  } else {
    return false;
  }
  send(out);
  return true;
}
