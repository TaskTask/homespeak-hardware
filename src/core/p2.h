// Copyright (c) 2026 TaskTask LLC
// SPDX-License-Identifier: MIT
#pragma once
// Protocol 2: the screen's side (docs/protocol-2.md; the wire format as built is its section 6). The server sends a
// page's layout once and the screen caches it by hash (LayoutCache); after that it sends `show` with the hash and
// the page's state, then only deltas keyed by slot. Every message is a CBOR array (core/cbor.h) in a binary
// WebSocket frame on the voice link. Protocol 1.0 over MQTT stays the fallback.
//
// P2Session turns those messages into the same page models (core/page_model.h) 1.0 fills, so the UI draws both
// protocols the same way, and turns the UI's 1.0 events (core/protocol.h ev_*) into protocol 2 messages. It
// checks a whole message before applying any of it: a message that does not parse changes nothing and asks the
// server for the page's state again (`resync`). Portable (no Arduino or LVGL): unit tested natively.
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

#include "core/backlight_report.h"
#include "core/card_cache.h"
#include "core/lux_report.h"
#include "core/page_model.h"
#include "core/protocol.h"
#include "core/rssi_report.h"

class ClockSource;

namespace p2 {

inline constexpr int kMajor = 2;
inline constexpr int kMinor = 0;

// Message kinds: the first element of every message.
enum Kind : uint8_t {
  kLayout = 1,
  kShow = 2,
  kState = 3,
  kDelta = 4,
  kScreen = 5,
  kPopup = 6,
  kFrame = 7,
  kRelease = 8,  // [8]: the server stops driving this screen on protocol 2; the screen goes back to 1.0 now
  // The SD card cache (core/card_cache.h; only to a screen whose hello caps say `cache`).
  kCachePlan = 9,        // [9, set, [[id, size], ...]]: the items to hold; answered with cacheState
  kCachePut = 10,        // [10, id, offset, bytes]: a chunk of an item; answered with cacheAck
  kFrameFromCache = 11,  // [11, seq, id]: show item id as photo frame seq; frameAck, or cacheMiss
  kCacheKey = 12,        // [12, key]: the 32-byte key the photos are sealed with, kept in RAM only
  // screen to server
  kHello = 32,
  kNeed = 33,
  kAck = 34,
  kResync = 35,
  kTap = 36,
  kOpen = 37,
  kSleep = 38,
  kFrameAck = 39,
  kSensor = 40,
  kCacheState = 41,  // [41, set, status, free MB, [id, ...]]: the card's state and the plan's items it lacks
  kCacheAck = 42,    // [42, id, offset]: the item's bytes up to offset are on the card (its size: done)
  kCacheMiss = 43,   // [43, seq, id]: frameFromCache named an item the screen does not hold
};

// Cache sets (cachePlan, cacheState).
enum CacheSet : uint8_t { kSetNone = 0, kSetPhotos = 1 };

// Page types (layout element 3).
enum PageType : uint8_t {
  kGrid = 1,
  kGrid2 = 2,
  kEntities = 3,
  kThermo = 4,
  kData = 5,
  kScreensaver = 6,
  kDoorbell = 7,
  kPhoto = 8,  // the photo screensaver: [transition, show, weather slot, taken slot, place slot]
};

// Field IDs in state and delta changes ([slot, fid, value]). What each means depends on the slot's kind; a fid
// the slot does not use is skipped.
enum Fid : uint8_t {
  kValue = 0,     // text: the value shown (data page header: problem count, uint)
  kSub = 1,       // text: the second line (list name, stats sub, status detail, trend first stat, weather name)
  kLevel = 2,     // int: -1 none, 0 ok, 1 warning, 2 serious, 3 critical
  kIcon = 3,      // uint MDI index (code point - 0xF0000; 0 none), or text shown in the icon's place
  kColor = 4,     // uint RGB565
  kStateF = 5,    // uint code or text: status up/warn/down/unknown; thermostat state text
  kDetail = 6,    // text: a trend's second stat
  kPermille = 7,  // int: gauge fill, 0..1000
  kSummary = 8,   // text: a data section's summary
  kPoints = 9,    // bytes: sparkline points, 0..254, 255 = no data
  kLo = 10,       // text: sparkline low label; int: thermostat low setpoint (tenths, -1 none)
  kHi = 11,       // text: sparkline high label; int: thermostat setpoint (tenths)
  kActive = 12,   // uint 0/1: a thermostat mode is the active one
  kRows = 13,     // array of [state, label, sub]: an alerts section's rows
};

// `screen` keys.
// kDensity: the list pages' density, 0 comfortable, 1 compact (core/screen.h). kHomeLayout: the home page's layout,
// 0 the clock over its tiles, 1 split (clock and status chips left, tiles right). Unknown values: the default.
enum ScreenKey : uint8_t { kDim = 1, kTimeout = 2, kDate = 3, kClock12h = 4, kDensity = 5, kHomeLayout = 6 };

// `sensor` kinds ([40, kind, value], screen to server). Lux is in hundredths of a lux (the subset has no floats),
// only from a screen with a VEML7700; backlight the level applied, 0-100 %; RSSI in dBm, live. 4 uptime is reserved.
enum SensorKind : uint8_t { kSensorLux = 1, kSensorBacklight = 2, kSensorRssi = 3, kSensorUptime = 4 };

// `popup` kinds.
enum PopupKind : uint8_t { kPopupLight = 1, kPopupShutter = 2, kPopupNotify = 3 };

// Where protocol 2 keeps its buffers. The board points this at PSRAM (heap_caps_malloc with MALLOC_CAP_SPIRAM),
// so the layout cache, slot tables and frame buffer never take internal RAM; the default is malloc.
struct Allocator {
  void* (*alloc)(size_t) = nullptr;
  void (*free)(void*) = nullptr;
};
void set_allocator(Allocator a);
void* mem_alloc(size_t n);
void mem_free(void* p);

}  // namespace p2

// Layouts by hash, least recently used evicted first, in at most kBudget bytes. Lives as long as the firmware
// runs, so a reconnect resends nothing (the hashes go in `hello`); a reboot starts empty. Not in flash.
class LayoutCache {
 public:
  static constexpr size_t kBudget = 16 * 1024;
  static constexpr size_t kMaxEntries = 32;

  LayoutCache() = default;
  ~LayoutCache() { clear(); }
  LayoutCache(const LayoutCache&) = delete;
  LayoutCache& operator=(const LayoutCache&) = delete;

  // Copies the layout's bytes. False if it is bigger than the whole budget or there is no memory.
  bool put(uint32_t hash, const uint8_t* p, size_t n);
  // The layout's bytes (valid until the next put or clear), and marks it used.
  bool get(uint32_t hash, const uint8_t** p, size_t* n);
  bool has(uint32_t hash) const;
  size_t count() const { return count_; }
  size_t bytes() const { return bytes_; }
  // Fills up to `max` hashes, most recently used first; returns how many.
  size_t hashes(uint32_t* out, size_t max) const;
  void clear();

 private:
  struct Entry {
    uint32_t hash = 0;
    uint32_t used = 0;
    uint8_t* data = nullptr;
    uint32_t len = 0;
  };
  void evict_one();
  Entry entries_[kMaxEntries];
  size_t count_ = 0;
  size_t bytes_ = 0;
  uint32_t tick_ = 0;
};

class P2Session {
 public:
  using Send = void (*)(const std::string& msg);
  using Log = void (*)(const char* line);

  // Back on 1.0 after the link has been down this long while on protocol 2.
  static constexpr uint32_t kFallbackMs = 60000;
  // Acks: at most this often while deltas come in, and this long after the last one.
  static constexpr uint32_t kAckIntervalMs = 500;
  static constexpr uint32_t kAckIdleMs = 100;
  static constexpr size_t kSlots = 256;

  // What on_message changed, for the caller.
  enum Result : uint8_t {
    kNone = 0,
    kActivated = 1,       // the first message from the server since the link came up: 2.0 now drives the screen
    kTimeoutChanged = 2,  // PanelState::timeout_s() changed
    kFrameReady = 4,      // a whole doorbell frame is waiting (take_frame)
    kRefused = 8,         // the message did not parse; nothing was applied
    kReleased = 16,       // the server released the screen (kRelease): back to 1.0 now, as after take_fallback
    kCardFrame = 32,      // frameFromCache: a photo to read from the card (take_card_frame)
  };

  P2Session(PanelState* state, Send send, Log log = nullptr);
  ~P2Session();
  P2Session(const P2Session&) = delete;
  P2Session& operator=(const P2Session&) = delete;

  void set_clock(ClockSource* clock) { clock_ = clock; }
  // What hello announces; set before the link comes up.
  void set_device(const DeviceInfo& info) { device_ = info; }

  // The voice link went up (sends hello) or down.
  void on_link(bool up, uint32_t now_ms);
  // One binary message from the server. Returns Result bits.
  uint8_t on_message(const uint8_t* p, size_t n, uint32_t now_ms);
  // Sends the ack when one is due. Call every pass.
  void loop(uint32_t now_ms);
  // True while protocol 2 drives the screen: from the server's first message after the link came up until the
  // link has been down kFallbackMs. While it is, the screen ignores 1.0 (CustomSend) and does not announce on MQTT.
  bool active() const { return active_; }
  // True once when the screen should go back to 1.0 (the link has been down kFallbackMs).
  bool take_fallback(uint32_t now_ms);
  // A 1.0 event from the UI (core/protocol.h ev_*), sent as its protocol 2 message. False for events protocol 2
  // has no message for (event,startup).
  bool send_event(std::string_view ev);
  // The doorbell frame that kFrameReady announced; the bytes stay valid until the next on_message.
  bool take_frame(uint32_t* seq, const uint8_t** jpeg, size_t* len);

  // The SD card cache, or null (no card support on this board). The session answers the cache messages from it.
  void set_card(CardCache* card) { card_ = card; }
  // The card was attached or detached: tells the server (cacheState) when the link is up.
  void card_changed();
  // The photo frameFromCache asked for (kCardFrame).
  bool take_card_frame(uint32_t* seq, CardId* id);
  // The photo could not come from the card: the server sends it live.
  void send_card_miss(uint32_t seq, const CardId& id);
  // While busy (a voice turn, the doorbell, a live frame coming in), the screen holds back its cacheAck, and since
  // the server sends the next chunk only after the ack, the card's downloads pause until it is idle again: voice
  // and the doorbell always come first. Call every pass; the held ack goes when busy ends.
  void set_card_busy(bool busy);
  // The key the photos are sealed with, once the server sent it on this link (cacheKey).
  bool card_key(uint8_t out[32]) const;

  // Readings for the server (`sensor`, [40, kind, value]), which publishes them to Home Assistant. Feed each new lux
  // reading (only with a light sensor fitted), and the backlight % and Wi-Fi RSSI every pass or so. Sent only while
  // protocol 2 drives the screen, within the 1.0 path's dead bands (core/lux_report.h, core/backlight_report.h,
  // core/rssi_report.h), and every known one again at once when the server takes the screen, so a reconnect
  // restores them.
  void report_lux(float lux, uint32_t now_ms);
  void report_backlight(uint8_t pct, uint32_t now_ms);
  void report_rssi(int dbm, uint32_t now_ms);

  // The hello message, as on_link(true) sends it.
  std::string hello() const;
  LayoutCache& cache() { return cache_; }
  uint8_t page_id() const { return page_id_; }
  uint32_t layout_hash() const { return hash_; }
  uint32_t last_seq() const { return seq_; }
  // Counters, for the log and the tests.
  struct Stats {
    uint32_t messages = 0, bytes = 0, refused = 0, resyncs = 0, needs = 0, layouts = 0, skipped = 0;
  };
  const Stats& stats() const { return stats_; }

 private:
  // What a slot stands for in the shown page's model.
  enum SlotKind : uint8_t {
    kNoSlot = 0,
    kNavSlot,       // a: 0 prev, 1 next
    kListItem,      // a: item index
    kThermoSlot,
    kThermoMode,    // a: mode index
    kDataHeader,
    kDataSection,   // a: section index
    kDataItem,      // a: section, b: item index
    kWeather,       // a: weather slot index
    kSaverStatus,   // a: 0 or 1
    kPhotoWeather,
    kPhotoText,     // a: 0 when it was taken, 1 where
  };
  struct SlotRef {
    uint8_t kind = kNoSlot, a = 0, b = 0, pad = 0;
  };

  bool on_layout(uint32_t hash, const uint8_t* body, size_t body_len);
  bool show(uint8_t page, uint32_t hash, uint8_t* result);
  // Builds the page model and slot table from a layout (body bytes from element 3 on). With commit false only
  // checks that it parses.
  bool build(const uint8_t* p, size_t n, bool commit);
  // Applies [[slot, fid, value], ...] from the reader; with commit false only checks it.
  bool apply_changes(const uint8_t* p, size_t n, bool commit);
  bool apply_one(uint32_t slot, uint32_t fid, void* reader, bool commit);
  bool on_screen(const uint8_t* p, size_t n, uint8_t* result);
  bool on_popup(const uint8_t* p, size_t n);
  bool on_frame(const uint8_t* p, size_t n, uint8_t* result);
  bool on_cache(uint32_t kind, const uint8_t* p, size_t n, uint8_t* result);
  void send_cache_state();
  void send_cache_ack(const std::string& m);
  void resync();
  void send_ack();
  void send_sensor(uint8_t kind, int64_t value);
  void send_lux(uint32_t now_ms);
  void send_backlight(uint32_t now_ms);
  void send_rssi(uint32_t now_ms);
  void send(const std::string& m);
  void logf(const char* fmt, ...);

  PanelState* st_;
  Send send_;
  Log log_;
  ClockSource* clock_ = nullptr;
  DeviceInfo device_;
  LayoutCache cache_;
  SlotRef* slots_ = nullptr;  // kSlots entries, from p2::mem_alloc

  bool link_ = false;
  bool active_ = false;
  bool fallback_armed_ = false;
  uint32_t down_ms_ = 0;

  uint8_t page_id_ = 0;
  uint32_t hash_ = 0;
  uint8_t type_ = 0;
  bool have_page_ = false;
  bool have_state_ = false;
  uint32_t seq_ = 0;
  bool ack_due_ = false;
  uint32_t last_ack_ms_ = 0;
  uint32_t last_rx_ms_ = 0;
  // A show for a layout the screen lacks: shown when the layout comes (the server sends layout, then state).
  bool pending_ = false;
  uint8_t pending_page_ = 0;
  uint32_t pending_hash_ = 0;

  // Doorbell frame reassembly.
  uint8_t* frame_ = nullptr;  // kMaxFrameBytes, from p2::mem_alloc, allocated on the first frame
  size_t frame_len_ = 0;
  uint32_t frame_seq_ = 0;
  uint32_t frame_next_chunk_ = 0;
  bool frame_ready_ = false;

  // The SD card cache.
  CardCache* card_ = nullptr;
  bool card_frame_ = false;
  uint32_t card_seq_ = 0;
  CardId card_id_;
  bool card_busy_ = false;
  std::string held_ack_;  // a cacheAck held while busy
  bool have_key_ = false;
  uint8_t key_[32] = {0};

  // The readings (report_*): the last of each, and when each last went out.
  bool readings_due_ = false;  // the link came up: all of them with the server's first message
  bool have_lux_ = false;
  float lux_ = 0.f;
  int16_t backlight_ = -1;  // -1 none yet
  bool have_rssi_ = false;
  int rssi_ = 0;
  LuxReport lux_report_;
  BacklightReport backlight_report_;
  RssiReport rssi_report_;

  Stats stats_;
};
