// Copyright (c) 2026 TaskTask LLC
// SPDX-License-Identifier: MIT
#include "linux/update.h"

#include <dirent.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

#include <algorithm>
#include <atomic>
#include <cstdlib>
#include <cstring>
#include <thread>
#include <vector>

#include "board/voice_link.h"
#include "core/fw_offer.h"
#include "core/ota_guard.h"
#include "core/screen.h"
#include "core/sha256.h"
#include "linux/sys.h"
#include "linux/wss.h"

#ifndef NS_FIRMWARE_VERSION
#define NS_FIRMWARE_VERSION "dev"
#endif
#ifndef NS_FIRMWARE_BUILD
#define NS_FIRMWARE_BUILD 0u
#endif

// What the release feed checks for in the image (Homespeak's tools/firmware/release.py, scripts/fw_release.py):
// the board, and that a bad release is rolled back by the app (here: the start guard).
extern "C" __attribute__((used)) const char kNsBoardMarker[] = "NSBOARD=" NS_BOARD_ID ";";
extern "C" __attribute__((used)) const char kNsAppRollbackMarker[] = "NSAPPROLLBACK=1;";

namespace {

constexpr const char* kVariant = "std";
constexpr uint32_t kMaxImage = 64u * 1024 * 1024;
constexpr uint32_t kSilenceMs = 20000;

std::string g_ota = "valid";
std::string g_rolled_back_from;
bool g_trial = false;
OtaConfirmGate g_gate;
uint32_t g_trial_since = 0;

enum class Pull { Idle, Running, Done, Failed };
std::atomic<Pull> g_pull{Pull::Idle};
std::atomic<bool> g_stop{false};
std::atomic<uint32_t> g_got{0};
FwOffer g_offer;
VoiceFetchTarget g_target;
std::string g_pull_error;  // the thread's, read once it says Failed
int g_pct_sent = -1;
uint32_t g_restart_at = 0;

std::string release_dir(uint32_t build) { return install_root() + "/releases/" + std::to_string(build); }

uint32_t build_floor() {
  std::string s;
  uint32_t floor = 0;
  if (read_file(state_path("build_floor"), &s, 64)) floor = static_cast<uint32_t>(strtoul(s.c_str(), nullptr, 10));
  return std::max<uint32_t>(floor, NS_FIRMWARE_BUILD);
}

void fail(const char* why) {
  if (g_pull_error.empty()) g_pull_error = why;
}

// The download thread: the offer's path from the link's origin, pinned; written to <release>/homespeak-screen.part
// and checked as it comes.
void pull_thread() {
  const std::string dir = release_dir(g_offer.build);
  mkdir((install_root() + "/releases").c_str(), 0755);
  mkdir(dir.c_str(), 0755);
  const std::string part = dir + "/homespeak-screen.part";
  TlsConn c;
  if (c.connect(g_target.addr, g_target.port, g_target.ca_pem, 15000) != TlsConn::Result::Ok) {
    fail("can't connect to Homespeak for the image");
    g_pull = Pull::Failed;
    return;
  }
  const std::string req = "GET " + g_offer.path + " HTTP/1.1\r\nHost: " + g_target.addr + ":" +
                          std::to_string(g_target.port) + "\r\n" + g_target.auth +
                          "\r\nConnection: close\r\nAccept-Encoding: identity\r\n\r\n";
  if (!c.write_all(reinterpret_cast<const uint8_t*>(req.data()), req.size(), 10000)) {
    fail("the image request didn't go out");
    g_pull = Pull::Failed;
    return;
  }
  std::string head, body;
  uint8_t buf[16384];
  uint32_t heard = millis();
  size_t end = std::string::npos;
  while (end == std::string::npos) {
    if (g_stop || millis() - heard > kSilenceMs || head.size() > 8192) {
      fail(g_stop ? "cancelled" : "no answer to the image request");
      g_pull = Pull::Failed;
      return;
    }
    c.wait_readable(200);
    const int n = c.read(buf, sizeof(buf));
    if (n < 0) {
      fail("no answer to the image request");
      g_pull = Pull::Failed;
      return;
    }
    if (n > 0) {
      heard = millis();
      head.append(reinterpret_cast<const char*>(buf), static_cast<size_t>(n));
      end = head.find("\r\n\r\n");
    }
  }
  body = head.substr(end + 4);
  head.resize(end);
  if (!fw_http_head_ok(head, g_offer.size)) {
    fail(("image request refused: " + head.substr(0, head.find('\r'))).c_str());
    g_pull = Pull::Failed;
    return;
  }
  const int fd = open(part.c_str(), O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0644);
  if (fd < 0) {
    fail("can't write the release folder");
    g_pull = Pull::Failed;
    return;
  }
  Sha256 sha;
  BoardMarkerScanner marker;
  uint32_t got = 0;
  auto take = [&](const uint8_t* p, size_t n) {
    n = std::min<size_t>(n, g_offer.size - got);
    sha.update(p, n);
    marker.feed(p, n);
    if (write(fd, p, n) != static_cast<ssize_t>(n)) return false;
    got += static_cast<uint32_t>(n);
    g_got = got;
    return true;
  };
  bool ok = body.empty() || take(reinterpret_cast<const uint8_t*>(body.data()), body.size());
  while (ok && got < g_offer.size) {
    if (g_stop) {
      fail("cancelled");
      ok = false;
      break;
    }
    if (millis() - heard > kSilenceMs) {
      fail("the image download stalled");
      ok = false;
      break;
    }
    c.wait_readable(200);
    const int n = c.read(buf, sizeof(buf));
    if (n < 0) {
      fail("the image download was cut off");
      ok = false;
      break;
    }
    if (n == 0) continue;
    heard = millis();
    if (!take(buf, static_cast<size_t>(n))) {
      fail("can't write the image");
      ok = false;
    }
  }
  c.close();
  ok = ok && fsync(fd) == 0;
  close(fd);
  if (ok) {
    uint8_t digest[32];
    sha.finish(digest);
    const std::string problem = board_marker_problem(marker, kBoardName);
    if (!problem.empty()) {
      fail(problem.c_str());
      ok = false;
    } else if (std::memcmp(digest, g_offer.sha256, 32) != 0) {
      fail("the image's sha256 isn't the signed one");
      ok = false;
    }
  }
  const std::string bin = dir + "/homespeak-screen";
  if (ok && (chmod(part.c_str(), 0755) != 0 || rename(part.c_str(), bin.c_str()) != 0)) {
    fail("can't put the image in place");
    ok = false;
  }
  if (!ok) {
    unlink(part.c_str());
    g_pull = Pull::Failed;
    return;
  }
  g_pull = Pull::Done;
}

// `current` -> releases/<build>, replaced in one rename.
bool point_current(uint32_t build) {
  const std::string link = install_root() + "/current";
  const std::string tmp = link + ".new";
  unlink(tmp.c_str());
  if (symlink(("releases/" + std::to_string(build)).c_str(), tmp.c_str()) != 0) return false;
  return rename(tmp.c_str(), link.c_str()) == 0;
}

// Keeps the running release and the one before it.
void prune_releases() {
  const std::string dir = install_root() + "/releases";
  DIR* d = opendir(dir.c_str());
  if (d == nullptr) return;
  std::vector<uint32_t> builds;
  while (dirent* e = readdir(d)) {
    if (e->d_name[0] >= '0' && e->d_name[0] <= '9') builds.push_back(static_cast<uint32_t>(strtoul(e->d_name, nullptr, 10)));
  }
  closedir(d);
  std::sort(builds.begin(), builds.end());
  for (size_t i = 0; i + 2 < builds.size(); ++i) {
    if (builds[i] == NS_FIRMWARE_BUILD) continue;
    const std::string r = dir + "/" + std::to_string(builds[i]);
    unlink((r + "/homespeak-screen").c_str());
    unlink((r + "/homespeak-screen.part").c_str());
    if (rmdir(r.c_str()) == 0) logf("[ota] removed old release %u", builds[i]);
  }
}

}  // namespace

const std::string& install_root() {
  static const std::string root = [] {
    const char* env = getenv("HOMESPEAK_SCREEN_ROOT");
    return std::string(env != nullptr && *env != '\0' ? env : "/opt/homespeak-screen");
  }();
  return root;
}

void update_begin() {
  // <state>/trial: "<build> <previous build> <starts> <version>", written when an update is put in place.
  std::string t;
  if (read_file(state_path("trial"), &t, 512)) {
    const uint32_t b = static_cast<uint32_t>(strtoul(t.c_str(), nullptr, 10));
    if (b == NS_FIRMWARE_BUILD && b != 0) {
      g_trial = true;
      g_ota = "pending";
      g_trial_since = millis();
      logf("[ota] release %u is on trial: confirmed after 60 s healthy", b);
    } else {
      unlink(state_path("trial").c_str());  // the guard already went back, or another release was installed
    }
  }
  std::string rb;
  if (read_file(state_path("rolled_back_from"), &rb, 256)) {
    while (!rb.empty() && (rb.back() == '\n' || rb.back() == ' ')) rb.pop_back();
    g_rolled_back_from = rb;
    if (!rb.empty()) logf("[ota] rolled back from %s", rb.c_str());
  }
}

const char* update_ota_state() { return g_ota.c_str(); }

std::string update_fw_state() { return fw_state_json(NS_FIRMWARE_VERSION, g_ota, g_rolled_back_from); }

bool update_message(std::string_view m, bool busy) {
  if (m.find("\"t\":\"fw.") == std::string_view::npos) return false;
  const std::string cancel = fw_cancel_id(m);
  if (!cancel.empty()) {
    if (g_pull == Pull::Running && cancel == g_offer.id) g_stop = true;
    return true;
  }
  FwCheck c = fw_check_offer(m, kBoardName, kVariant, kMaxImage);
  if (c.offer.id.empty()) return true;
  if (c.ok) {
    if (g_pull != Pull::Idle || g_restart_at != 0) c.error = "an update is already under way";
    else if (g_trial) c.error = "the running release isn't confirmed yet";
    else if (busy) c.error = "busy (a voice turn or the doorbell)";
    else if (c.offer.build <= build_floor()) c.error = "an older (or the same) release than the last one written";
    else if (!voice_fetch_target(&g_target)) c.error = "the link isn't up";
    if (!c.error.empty()) c.ok = false;
  }
  if (!c.ok) {
    logf("[ota] update refused: %s", c.error.c_str());
    voice_send(fw_result_json(c.offer.id, false, c.error));
    return true;
  }
  g_offer = c.offer;
  g_pull_error.clear();
  g_stop = false;
  g_got = 0;
  g_pct_sent = -1;
  g_pull = Pull::Running;
  logf("[ota] update offered: %s (build %u), %u bytes; downloading", g_offer.version.c_str(), g_offer.build,
       g_offer.size);
  voice_send(fw_progress_json(g_offer.id, 0));
  std::thread(pull_thread).detach();
  return true;
}

void update_loop(bool busy, bool healthy) {
  const uint32_t now = millis();
  if (g_trial) {
    if (g_gate.update(healthy, now)) {
      g_trial = false;
      g_ota = "valid";
      unlink(state_path("trial").c_str());
      logf("[ota] release %u confirmed", NS_FIRMWARE_BUILD);
      voice_send(update_fw_state());
      prune_releases();
    } else if (now - g_trial_since > kOtaDeadlineMs) {
      // Never healthy: give up, so the start guard counts it (and, after three, goes back).
      logf("[ota] release %u not confirmed in 5 minutes: exiting so the start guard counts it", NS_FIRMWARE_BUILD);
      voice_stop_for_restart();
      exit(3);
    }
  }
  if (g_restart_at != 0) {
    if (static_cast<int32_t>(now - g_restart_at) >= 0) {
      logf("[ota] restarting into build %u", g_offer.build);
      voice_stop_for_restart();
      exit(0);
    }
    return;
  }
  const Pull st = g_pull.load();
  if (st == Pull::Idle) return;
  if (st == Pull::Running) {
    if (busy) g_stop = true;
    if (!voice_link_up()) g_stop = true;
    const int pct = static_cast<int>(static_cast<uint64_t>(g_got.load()) * 100 / std::max<uint32_t>(g_offer.size, 1));
    if (pct / 10 != g_pct_sent / 10 && pct < 100) {
      g_pct_sent = pct;
      voice_send(fw_progress_json(g_offer.id, pct));
    }
    return;
  }
  if (st == Pull::Failed) {
    const std::string why = g_pull_error.empty() ? "failed" : g_pull_error;
    logf("[ota] update %s failed: %s", g_offer.version.c_str(), why.c_str());
    voice_send(fw_result_json(g_offer.id, false, why));
    g_pull = Pull::Idle;
    return;
  }
  // Done: the floor first (a rollback never lowers it), then the trial note, then `current`.
  const std::string trial = std::to_string(g_offer.build) + " " + std::to_string(NS_FIRMWARE_BUILD) + " 0 " +
                            g_offer.version + "\n";
  std::string err;
  if (!write_file_atomic(state_path("build_floor"), std::to_string(g_offer.build) + "\n", 0600)) {
    err = "can't record the release's build number";
  } else if (!write_file_atomic(state_path("trial"), trial, 0600)) {
    err = "can't write the trial note";
  } else if (!point_current(g_offer.build)) {
    unlink(state_path("trial").c_str());
    err = "can't switch to the new release";
  }
  if (!err.empty()) {
    logf("[ota] update %s failed: %s", g_offer.version.c_str(), err.c_str());
    voice_send(fw_result_json(g_offer.id, false, err));
    g_pull = Pull::Idle;
    return;
  }
  unlink(state_path("rolled_back_from").c_str());
  logf("[ota] update %s written and checked; restarting into it", g_offer.version.c_str());
  voice_send(fw_result_json(g_offer.id, true));
  g_pull = Pull::Idle;
  g_restart_at = now + 2000;
}
