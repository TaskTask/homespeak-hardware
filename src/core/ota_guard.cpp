// Copyright (c) 2026 TaskTask LLC
// SPDX-License-Identifier: MIT
#include "core/ota_guard.h"

#include <ArduinoJson.h>

bool OtaConfirmGate::update(bool healthy, uint32_t now_ms) {
  if (!healthy) {
    have_since_ = false;
    return false;
  }
  if (!have_since_) {
    have_since_ = true;
    since_ms_ = now_ms;
  }
  return now_ms - since_ms_ >= stable_ms_;
}

namespace {

// This copy of the prefix ends in a NUL in the image, so the scanner never takes it for a marker.
constexpr char kPrefix[] = "NSBOARD=";
constexpr size_t kPrefixLen = sizeof(kPrefix) - 1;
constexpr size_t kMaxName = 32;

bool name_char(char c) { return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-' || c == '.'; }

}  // namespace

void BoardMarkerScanner::feed(const uint8_t* data, size_t len) {
  for (size_t i = 0; i < len; ++i) step(static_cast<char>(data[i]));
}

void BoardMarkerScanner::step(char c) {
  if (in_name_) {
    if (c == ';' && !name_.empty()) {
      if (board_.empty()) {
        board_ = name_;
      } else if (board_ != name_) {
        conflict_ = true;
      }
    } else if (name_char(c) && name_.size() < kMaxName) {
      name_.push_back(c);
      return;
    }
    in_name_ = false;
    name_.clear();
    matched_ = 0;
    // fall through: c may start a new prefix
  }
  // 'N' appears once in the prefix, so a mismatch can only restart at 'N'.
  if (c == kPrefix[matched_]) {
    if (++matched_ == kPrefixLen) {
      in_name_ = true;
      matched_ = 0;
    }
  } else {
    matched_ = (c == kPrefix[0]) ? 1 : 0;
  }
}

namespace {

bool record_used(const OtaDataRecord& r) { return r.crc_ok && r.seq != 0xFFFFFFFFu; }
bool record_failed(const OtaDataRecord& r) { return record_used(r) && (r.state == 3u || r.state == 4u); }
bool record_bootable(const OtaDataRecord& r) { return record_used(r) && !record_failed(r); }

}  // namespace

bool ota_running_is_rollback(const OtaDataRecord& a, const OtaDataRecord& b) {
  for (const auto* failed : {&a, &b}) {
    const OtaDataRecord& other = failed == &a ? b : a;
    if (record_failed(*failed) && (!record_bootable(other) || failed->seq > other.seq)) return true;
  }
  return false;
}

std::string board_marker_problem(const BoardMarkerScanner& s, const std::string& my_board) {
  if (s.conflict()) return "the image names more than one board";
  if (s.board().empty()) return "the image has no board marker (built before board checks, or not this firmware)";
  if (s.board() != my_board) return "the image is for " + s.board() + ", this board is " + my_board;
  return {};
}

std::string boot_report_json(const BootReport& r) {
  JsonDocument doc;
  doc["fw"] = r.fw;
  doc["board"] = r.board;
  doc["reset"] = r.reset;
  if (!r.reset_hw.empty()) doc["reset_hw"] = r.reset_hw;
  doc["partition"] = r.partition;
  doc["ota"] = r.ota;
  doc["rolled_back"] = !r.rolled_back_from.empty();
  if (!r.rolled_back_from.empty()) doc["rolled_back_from"] = r.rolled_back_from;
  doc["bootloader"] = r.bootloader;
  if (!r.watchdog.empty()) doc["watchdog"] = r.watchdog;
  doc["app_rollback"] = true;
  if (r.trial_boots > 0) doc["trial_boots"] = r.trial_boots;
  std::string out;
  serializeJson(doc, out);
  return out;
}

AppTrialStep app_trial_on_boot(const AppTrialState& stored, const std::string& running_slot,
                               const std::string& running_fw, uint32_t max_boots) {
  AppTrialStep step;
  step.store.slot = running_slot;
  step.store.fw = running_fw;
  const bool same = stored.slot == running_slot && stored.fw == running_fw;
  step.store.boots = (same ? stored.boots : 0) + 1;
  step.roll_back = step.store.boots > max_boots;
  return step;
}
