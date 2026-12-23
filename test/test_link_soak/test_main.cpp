// Copyright (c) 2026 TaskTask LLC
// SPDX-License-Identifier: MIT
//
// The link-drop soak (2026-12-22, item 233: "a server disconnect or restart must never make a device reboot").
//
// A simulated screen runs for days against a Homespeak that keeps going away: clean restarts, long outages, a link
// that goes half-open (up, but nothing comes from the server), and drops in the middle of a voice turn, with a
// sound playing and the device's own timers set. Every millisecond the board's own link logic would see is driven
// through the real portable code: the reconnect schedule (core/link_retry.h), the dead-link detector
// (core/link_liveness.h), the net watchdog (core/net_watchdog.h, core/net_health.h), protocol 2 (core/p2.h), the
// voice state (core/voice_state.h) and the clock (core/clock_source.h).
//
// It checks: nothing ever asks for a restart (the watchdog has no such action, and every rejoin is counted), the
// screen keeps its page, clock and timers through every outage, the reconnect waits stay within the backoff, the
// screen is back within a bounded time after the server is, and memory (every C++ allocation, and protocol 2's own
// allocator) does not grow from one outage to the next.
#include <unity.h>

#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <new>
#include <string>
#include <vector>

#include "core/cbor.h"
#include "core/clock_source.h"
#include "core/link_liveness.h"
#include "core/link_retry.h"
#include "core/net_health.h"
#include "core/net_watchdog.h"
#include "core/p2.h"
#include "core/page_model.h"
#include "core/voice_state.h"

// Every operator new / delete in the test process, counted: a leak per reconnect shows as growth.
namespace {
long g_live_allocs = 0;
}  // namespace
void* operator new(std::size_t n) {
  ++g_live_allocs;
  void* p = std::malloc(n == 0 ? 1 : n);
  if (p == nullptr) throw std::bad_alloc();
  return p;
}
void operator delete(void* p) noexcept {
  if (p == nullptr) return;
  --g_live_allocs;
  std::free(p);
}
void operator delete(void* p, std::size_t) noexcept { operator delete(p); }
void* operator new[](std::size_t n) { return operator new(n); }
void operator delete[](void* p) noexcept { operator delete(p); }
void operator delete[](void* p, std::size_t) noexcept { operator delete(p); }

void setUp() {}
void tearDown() {}

namespace {

// Protocol 2's allocator (PSRAM on the board), counted.
long g_p2_live = 0;
void* p2_alloc(size_t n) {
  ++g_p2_live;
  return std::malloc(n);
}
void p2_free(void* p) {
  if (p != nullptr) --g_p2_live;
  std::free(p);
}

using W = cbor::Writer;
template <typename F>
std::string cb(F f) {
  std::string s;
  W w(&s);
  f(w);
  return s;
}
const uint8_t* u8(const std::string& s) { return reinterpret_cast<const uint8_t*>(s.data()); }

std::string grid_body() {
  return cb([](W& w) {
    w.uint(p2::kGrid);
    w.text("Bedroom");
    w.array(2);
    w.array(0);
    w.array(0);
    w.array(1);
    w.array(5);
    w.uint(3);
    w.uint(1);
    w.uint(0x0335);
    w.uint(17299);
    w.text("Ceiling");
  });
}
std::string layout_msg(uint8_t page, const std::string& body, uint32_t* hash) {
  *hash = cbor::fnv1a(u8(body), body.size());
  std::string m;
  W w(&m);
  w.array(7);
  w.uint(p2::kLayout);
  w.uint(page);
  w.uint(*hash);
  m += body;
  return m;
}
std::string show_msg(uint8_t page, uint32_t hash, uint32_t seq) {
  return cb([&](W& w) {
    w.array(4);
    w.uint(p2::kShow);
    w.uint(page);
    w.uint(hash);
    w.uint(seq);
  });
}
std::string state_msg(uint8_t page, uint32_t seq, const char* value) {
  return cb([&](W& w) {
    w.array(4);
    w.uint(p2::kState);
    w.uint(page);
    w.uint(seq);
    w.array(1);
    w.array(3);
    w.uint(3);
    w.uint(p2::kValue);
    w.text(value);
  });
}

size_t g_p2_sent = 0;
void p2_send(const std::string&) { ++g_p2_sent; }

// A small deterministic random source (the board has esp_random()).
struct Rng {
  uint32_t s;
  uint32_t next() {
    s ^= s << 13;
    s ^= s >> 17;
    s ^= s << 5;
    return s;
  }
  uint32_t range(uint32_t lo, uint32_t hi) { return lo + next() % (hi - lo + 1); }
};

// Homespeak, as the screen sees it: up (answers), down (refuses or times out), or half-open (the TCP link stays up
// but nothing comes from it).
enum class Server { Up, Down, HalfOpen };

struct Stats {
  uint32_t outages = 0, drops_mid_turn = 0, drops_with_sound = 0, half_open = 0, reconnects = 0, attempts = 0;
  uint32_t rejoins = 0;  // the watchdog's only action: NetWatchdog::Action has no restart to count
  uint32_t longest_back_ms = 0;  // server up again -> link up again
  uint32_t longest_wait_ms = 0;  // between two connect attempts
  uint32_t shortest_rest_ms = UINT32_MAX;  // from an attempt returning to the next one starting
};

// The screen: the board's link logic (voice task + net task + main loop), minus the radio.
struct Screen {
  PanelState st;
  P2Session* p2 = nullptr;
  VoiceState voice;
  ClockSource clock;
  LinkRetry retry;
  LinkLiveness live;
  NetWatchdog watchdog;
  bool up = false;         // the WebSocket is up (voice_link_up)
  bool connecting = false;  // an attempt is in flight (the HTTP upgrade)
  uint32_t connect_done_ms = 0;
  uint32_t last_attempt_ms = 0;
  uint32_t last_attempt_end_ms = 0;
  uint32_t blocked_until = 0;
  uint32_t seq = 0;
  uint32_t hash = 0;

  Screen() {
    void* mem = p2_alloc(sizeof(P2Session));
    p2 = new (mem) P2Session(&st, p2_send);
    p2->set_clock(&clock);
  }
  ~Screen() {
    p2->~P2Session();
    p2_free(p2);
  }
};

// The server's half of a fresh link: hello, the page, its state, the voice state (a sound playing, the device's
// own timers), as Homespeak sends them after the screen's hello.
void server_greets(Screen& s, uint32_t now, Rng& rng, double server_time) {
  const std::string body = grid_body();
  uint32_t hash;
  const std::string layout = layout_msg(1, body, &hash);
  s.hash = hash;
  s.p2->on_message(u8(layout), layout.size(), now);
  const std::string show = show_msg(1, hash, ++s.seq);
  s.p2->on_message(u8(show), show.size(), now);
  const std::string state = state_msg(1, ++s.seq, rng.next() % 2 ? "1" : "0");
  s.p2->on_message(u8(state), state.size(), now);
  char hello[96];
  snprintf(hello, sizeof(hello), R"({"t":"hello","proto":{"major":1,"minor":1},"server_time":%.1f})", server_time);
  s.voice.apply(hello, now);
  s.voice.apply(R"({"t":"satellite","online":true})", now);
  char timers[200];
  snprintf(timers, sizeof(timers),
           R"({"t":"timers","list":[{"id":"t1","label":"tea","duration_s":600,"ends_at":%.1f}]})",
           server_time + 600.0);
  s.voice.apply(timers, now);
  s.voice.apply(R"({"t":"sounds","catalog":[{"id":"rain","display":"Rain","icon":"mdi:weather-pouring","offline":true}],"default":"rain","last":null})",
                now);
  s.voice.apply(R"({"t":"sound","playing":true,"sound":"rain","volume":3,"ends_at":null})", now);
}

// The link goes down (any reason): the board's on_voice_link(false) path.
void link_down(Screen& s, uint32_t now, Rng& rng, Stats& stats) {
  if (s.voice.turn_active()) ++stats.drops_mid_turn;
  if (s.voice.sound().playing) ++stats.drops_with_sound;
  s.retry.disconnected(now, rng.next());
  s.last_attempt_ms = now;  // the wait is timed from the drop
  s.up = false;
  s.connecting = false;
  s.voice.set_link(false, now);
  s.p2->on_link(false, now);
}

void run_soak(uint32_t seed, uint32_t hours) {
  p2::set_allocator(p2::Allocator{p2_alloc, p2_free});
  Rng rng{seed};
  Stats stats;
  {
    Screen s;
    Server server = Server::Up;
    uint32_t server_next_change = 0;
    uint32_t server_up_since = 0;
    bool waiting_for_back = false;
    double server_time = 1000000.0;
    long allocs_after_first_reconnect = -1, p2_after_first_reconnect = -1;
    long allocs_peak = 0, p2_peak = 0;
    std::tm tm{};
    tm.tm_hour = 23;
    std::string shown_clock;
    s.retry.start_over(0);
    const uint32_t end = hours * 3600u * 1000u;
    constexpr uint32_t kTick = 50;  // the voice task runs every 10 ms, the main loop every 5; 50 ms is plenty here
    for (uint32_t now = 0; now < end; now += kTick) {
      server_time += kTick / 1000.0;
      // The server's own life: up 5 s to 10 min, then down (a restart: 2-60 s; an outage: up to 20 min), or
      // half-open now and then (the TCP link stays, nothing arrives).
      if (static_cast<int32_t>(now - server_next_change) >= 0) {
        if (server != Server::Up) {
          server = Server::Up;
          server_up_since = now;
          waiting_for_back = true;
          server_next_change = now + rng.range(5000, 600000);
        } else {
          const uint32_t pick = rng.next() % 10;
          server = pick == 0 ? Server::HalfOpen : Server::Down;
          ++stats.outages;
          if (server == Server::HalfOpen) ++stats.half_open;
          server_next_change = now + (pick < 6 ? rng.range(2000, 60000) : rng.range(60000, 1200000));
          if (server == Server::Down && s.up) link_down(s, now, rng, stats);  // a restart closes the socket
        }
      }
      // While up, the server pings every 10 s and now and then opens a turn (with a sound already playing).
      if (s.up && server == Server::Up) {
        if (now % 10000 == 0) s.live.heard(now);
        if (now % 7000 == 0 && !s.voice.turn_active()) {
          s.voice.apply(R"({"t":"state","phase":"listening","turn":1})", now);
          s.voice.apply(R"({"t":"heard","text":"what time is it","final":true})", now);
        } else if (now % 7000 == 3000 && s.voice.turn_active()) {
          s.voice.apply(R"({"t":"state","phase":"idle","turn":1})", now);
        }
      }
      // The voice task: a dead link is closed; a down link tries again when the schedule says so.
      if (s.up && s.live.dead(now)) link_down(s, now, rng, stats);
      if (!s.up && !s.connecting && static_cast<int32_t>(now - s.blocked_until) >= 0 && s.retry.due(now)) {
        if (stats.attempts > 0 && static_cast<int32_t>(now - s.last_attempt_ms) > static_cast<int32_t>(stats.longest_wait_ms))
          stats.longest_wait_ms = now - s.last_attempt_ms;
        if (stats.attempts > 0 && s.last_attempt_end_ms != 0 && now - s.last_attempt_end_ms < stats.shortest_rest_ms)
          stats.shortest_rest_ms = now - s.last_attempt_end_ms;
        ++stats.attempts;
        // The connect runs inside the library's loop(): refused at once, or (a third of the time) a 5 s TCP timeout,
        // with the voice task blocked meanwhile. The next wait counts from when it returns.
        const uint32_t took = server == Server::Down ? (rng.next() % 3 == 0 ? 5000u : 50u) : 0u;
        s.blocked_until = now + took;
        s.last_attempt_end_ms = now + took;
        s.last_attempt_ms = now + took;
        s.retry.attempted(now + took, rng.next());
        if (server != Server::Down) {
          s.connecting = true;  // TCP and TLS up; the upgrade answer takes a moment (none if half-open)
          // Half-open: no answer, until the library's 5 s header timeout.
          s.connect_done_ms = now + (server == Server::HalfOpen ? 5000u : rng.range(200, 3000));
        }
      } else if (s.connecting && s.retry.due(now)) {
        // As on the board: the due branch runs while an upgrade is still pending; loop() only polls it.
        s.retry.attempted(now, rng.next());
      }
      if (s.connecting && static_cast<int32_t>(now - s.connect_done_ms) >= 0) {
        s.connecting = false;
        if (server == Server::Up) {
          s.up = true;
          s.last_attempt_end_ms = 0;
          ++stats.reconnects;
          s.retry.connected(now);
          s.live.connected(now);
          s.voice.set_link(true, now);
          s.p2->on_link(true, now);
          server_greets(s, now, rng, server_time);
          if (waiting_for_back) {
            waiting_for_back = false;
            if (now - server_up_since > stats.longest_back_ms) stats.longest_back_ms = now - server_up_since;
          }
          if (allocs_after_first_reconnect < 0 && stats.reconnects == 2) {
            allocs_after_first_reconnect = g_live_allocs;
            p2_after_first_reconnect = g_p2_live;
          }
        } else {
          // The upgrade failed (no answer by the header timeout, or the server went away): WStype_DISCONNECTED with
          // the link never up, which schedules a full wait from now (board/voice_link.cpp).
          s.retry.attempted(now, rng.next());
          s.last_attempt_end_ms = now;
          s.last_attempt_ms = now;
        }
      }
      if (s.up && server == Server::HalfOpen && !s.live.dead(now)) {
        // nothing arrives: LinkLiveness closes it after kLinkDeadMs
      }
      // The net task: the watchdog sees the link (Wi-Fi stays up), and may only ever rejoin.
      NetHealth h;
      h.wifi = true;
      h.voice_expected = true;
      h.voice_up = s.up;
      if (s.watchdog.update(net_online(h), now, rng.next()) == NetWatchdog::Action::kReconnectWifi) {
        ++stats.rejoins;
        // A rejoin drops the link like Wi-Fi going away; the voice task starts over when Wi-Fi is back.
        if (s.up) {
          s.up = false;
          s.voice.set_link(false, now);
          s.p2->on_link(false, now);
        }
        s.connecting = false;
        s.retry.start_over(now + 3000);
        s.last_attempt_ms = now + 3000;
        s.last_attempt_end_ms = 0;  // a new Wi-Fi link starts over: not a retry after a failed connect
      }
      // The main loop: protocol 2's fallback timer, the clock (local SNTP time while the server is away).
      if (s.p2->take_fallback(now)) {
        // 1.0 has nothing to drive a paired screen with: it keeps what it shows.
      }
      if (now % 1000 == 0) {
        tm.tm_min = static_cast<int>((now / 60000) % 60);
        shown_clock = s.clock.display(now, &tm);
        TEST_ASSERT_FALSE(shown_clock.empty());
      }
      // Always: the last page is kept, the device's own timer is kept, nothing asks for a restart.
      if (stats.reconnects > 0) {
        TEST_ASSERT_EQUAL_STRING("cardGrid", s.st.page().c_str());
        TEST_ASSERT_TRUE(s.st.ready());
        TEST_ASSERT_EQUAL(1, s.voice.timers().size());
      }
      if (g_live_allocs > allocs_peak) allocs_peak = g_live_allocs;
      if (g_p2_live > p2_peak) p2_peak = g_p2_live;
    }
    // Memory: whatever the session holds after its second link, it holds no more at the end, and its peak is
    // bounded (no growth with the number of outages).
    if (s.up) link_down(s, end, rng, stats);
    char msg[400];
    snprintf(msg, sizeof(msg),
             "seed %u: %u outages (%u half-open), %u drops mid-turn, %u with a sound playing, %u reconnects, %u tries, "
             "%u rejoins, longest wait %u ms, shortest rest %u ms, back %u ms after the server; allocs %ld (after link 2: %ld, peak %ld), "
             "p2 %ld (after link 2: %ld, peak %ld)",
             seed, stats.outages, stats.half_open, stats.drops_mid_turn, stats.drops_with_sound, stats.reconnects,
             stats.attempts, stats.rejoins, stats.longest_wait_ms, stats.shortest_rest_ms, stats.longest_back_ms, g_live_allocs,
             allocs_after_first_reconnect, allocs_peak, g_p2_live, p2_after_first_reconnect, p2_peak);
    TEST_MESSAGE(msg);
    TEST_ASSERT_TRUE(stats.rejoins > 0);  // long outages did reach the watchdog, and it only rejoined
    TEST_ASSERT_TRUE(stats.outages > hours * 5);
    TEST_ASSERT_TRUE(stats.half_open > 0);
    TEST_ASSERT_TRUE(stats.drops_mid_turn > 0);
    TEST_ASSERT_TRUE(stats.drops_with_sound > 0);
    TEST_ASSERT_TRUE(stats.reconnects > stats.outages / 2);
    // Waits: the backoff's cap plus its jitter (75 s), or the 60 s a refused token waits, plus a tick.
    TEST_ASSERT_TRUE(stats.longest_wait_ms <= 75000 + 3000 + kTick);
    // Never a retry straight after a slow failed connect: at least the base wait less its jitter (or a rejoin's 3 s,
    // which starts over), from when the attempt returned.
    TEST_ASSERT_TRUE(stats.shortest_rest_ms >= 1500);
    // Back within one capped wait plus the slowest upgrade once the server is (and a rejoin's 3 s).
    TEST_ASSERT_TRUE(stats.longest_back_ms <= 75000 + 3000 + 3000 + kTick);
    TEST_ASSERT_TRUE(allocs_after_first_reconnect >= 0);
    TEST_ASSERT_TRUE(g_live_allocs <= allocs_after_first_reconnect + 4);
    TEST_ASSERT_TRUE(allocs_peak <= allocs_after_first_reconnect + 64);
    TEST_ASSERT_TRUE(g_p2_live <= p2_after_first_reconnect);
    TEST_ASSERT_TRUE(p2_peak <= p2_after_first_reconnect + 2);
  }
  TEST_ASSERT_EQUAL_INT32(0, g_p2_live);  // the session gave everything back
  p2::set_allocator(p2::Allocator{});
}

void test_soak_a_day_of_outages() { run_soak(0x2335u, 24); }
void test_soak_another_seed() { run_soak(0xC0FFEEu, 24); }
void test_soak_a_week() { run_soak(0x1234567u, 7 * 24); }

}  // namespace

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_soak_a_day_of_outages);
  RUN_TEST(test_soak_another_seed);
  RUN_TEST(test_soak_a_week);
  return UNITY_END();
}
