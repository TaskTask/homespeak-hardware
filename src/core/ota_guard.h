// Copyright (c) 2026 TaskTask LLC
// SPDX-License-Identifier: MIT
#pragma once
#include <cstddef>
#include <cstdint>
#include <string>

// OTA safety, the portable parts (board/ota.cpp drives them):
//
// - A fresh image boots in ESP-IDF's pending-verify state. OtaConfirmGate says when it has earned "valid": its
//   health (panel_config.h ota_image_healthy) held without a break for kOtaStableMs. A reset before that (a crash
//   loop, a panic, a watchdog) makes the bootloader boot the previous image; an image that is still not confirmed
//   kOtaDeadlineMs after boot rolls itself back.
// - Every image carries a board marker, NSBOARD=<board>; (NS_BOARD_ID), and /update refuses an image whose marker
//   is missing or names another board: a 4.3" image on the 7B boots dark but still reaches MQTT, so rollback alone
//   would keep it. BoardMarkerScanner finds the marker in the image as it streams in.
// - The boot report (tele/<panel>/boot, retained) says what is running, why the board restarted, and whether the
//   last update was rolled back.

constexpr uint32_t kOtaStableMs = 60000;
constexpr uint32_t kOtaDeadlineMs = 300000;

class OtaConfirmGate {
 public:
  explicit OtaConfirmGate(uint32_t stable_ms = kOtaStableMs) : stable_ms_(stable_ms) {}
  // Call often with the current health; true once it has been healthy for stable_ms without a break.
  bool update(bool healthy, uint32_t now_ms);

 private:
  uint32_t stable_ms_;
  bool have_since_ = false;
  uint32_t since_ms_ = 0;
};

class BoardMarkerScanner {
 public:
  void reset() { *this = BoardMarkerScanner(); }
  void feed(const uint8_t* data, size_t len);
  // The board the image names; empty when it has no marker. conflict(): it names two different boards.
  const std::string& board() const { return board_; }
  bool conflict() const { return conflict_; }

 private:
  void step(char c);
  size_t matched_ = 0;  // chars of the prefix matched so far
  bool in_name_ = false;
  std::string name_;
  std::string board_;
  bool conflict_ = false;
};

// One of the two otadata records (ESP-IDF esp_ota_select_entry_t), as the board reads them from flash.
struct OtaDataRecord {
  uint32_t seq = 0xFFFFFFFFu;    // 0xFFFFFFFF: erased
  uint32_t state = 0xFFFFFFFFu;  // ESP-IDF esp_ota_img_states_t: 0 new, 1 pending, 2 valid, 3 invalid, 4 aborted,
                                 // 0xFFFFFFFF undefined (USB flash)
  bool crc_ok = false;
};

// True when the image running now is a rollback: the newest otadata record is an update that failed (invalid:
// it rolled itself back at the deadline; aborted: the bootloader found it still on trial after a reset), newer
// than the record the bootloader booted. Read from flash, so it holds on every boot until the next update, and it
// does not depend on the failed image having got far enough to leave a note.
bool ota_running_is_rollback(const OtaDataRecord& a, const OtaDataRecord& b);

// Why an image may not be installed on `my_board`, or empty when it may.
std::string board_marker_problem(const BoardMarkerScanner& s, const std::string& my_board);

// App-level rollback, for a board whose bootloader has none (an image the bootloader leaves in state NEW: boards
// first flashed before CONFIG_BOOTLOADER_APP_ROLLBACK_ENABLE; an OTA never replaces the bootloader). The image counts
// its own boots in NVS from the start of setup(): after kAppTrialMaxBoots boots without being confirmed healthy, or at
// the kOtaDeadlineMs deadline, it points otadata at the other slot itself (esp_ota_set_boot_partition, which any
// bootloader follows) and restarts. nightstand_dev on 0c2f5be (2026-12-15) went dead after an OTA with no way back.
constexpr uint32_t kAppTrialMaxBoots = 3;

struct AppTrialState {
  std::string slot;     // the slot being counted (ota_0 / ota_1)
  std::string fw;       // the version being counted
  uint32_t boots = 0;   // boots of that image in that slot so far, this one included
};

// What a boot of an unconfirmed (NEW) image does: the state to store, and whether to switch back now (the image
// has already had kAppTrialMaxBoots boots and none was confirmed). A different slot or version starts a new count.
struct AppTrialStep {
  AppTrialState store;
  bool roll_back = false;
};
AppTrialStep app_trial_on_boot(const AppTrialState& stored, const std::string& running_slot,
                               const std::string& running_fw, uint32_t max_boots = kAppTrialMaxBoots);

struct BootReport {
  std::string fw;
  std::string board;
  std::string reset;             // reset reason (poweron, software, panic, task_wdt, brownout, ...), or a deliberate
                                 // restart's name (ota, settings, rollback, ...: board/restart.h)
  std::string reset_hw;          // the hardware's reason when a deliberate restart didn't end as a plain software
                                 // reset (wdt: the restart stalled and the RTC watchdog finished it)
  std::string partition;         // ota_0 / ota_1
  std::string ota;  // pending (a fresh image on trial), valid (confirmed), usb (flashed over USB), new (bootloader
                    // without rollback), unknown
  std::string rolled_back_from;  // the version that failed and was rolled back, when this boot is the rollback
  std::string bootloader;        // the bootloader's ESP-IDF version, empty when it has no description
  std::string watchdog;          // after a task_wdt reset: the task on each core when it fired (board/crash_note.h)
  uint32_t trial_boots = 0;      // an image on app-level trial (ota "new"): its boot count so far
};

// {"fw":...,"board":...,"reset":...,"partition":...,"ota":...,"rolled_back":bool[,"rolled_back_from":...],"bootloader":...
//  [,"watchdog":...],"app_rollback":true[,"trial_boots":n]}. app_rollback: this firmware rolls itself back on a
//  bootloader without rollback (scripts/ota_upload.py checks it).
std::string boot_report_json(const BootReport& r);
