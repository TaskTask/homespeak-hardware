// Copyright (c) 2026 TaskTask LLC
// SPDX-License-Identifier: MIT
#include "board/ota.h"

#include "board/crash_note.h"
#include "board/loop_wdt.h"

#include <Arduino.h>
#include <Update.h>
#include <WiFi.h>
#include <Preferences.h>
#include <esp_flash_partitions.h>
#include <esp_heap_caps.h>
#include <esp_partition.h>
#include <esp_rom_crc.h>
#include <esp_ota_ops.h>
#include <esp_system.h>
#include <esp_timer.h>

#include "board/device_id.h"
#include "board/display.h"
#include "board/net.h"
#include "board/portal.h"
#include "board/restart.h"
#include "board/voice_link.h"
#include "core/ota_guard.h"
#include "core/screen.h"

#ifndef NS_FIRMWARE_VERSION
#define NS_FIRMWARE_VERSION "dev"
#endif

// The board marker (core/ota_guard.h): in every image, and what /update expects to find in a new one.
extern "C" __attribute__((used)) const char kNsBoardMarker[] = "NSBOARD=" NS_BOARD_ID ";";
// Says this image rolls itself back on a bootloader without rollback (app-level trial): scripts/ota_upload.py
// refuses to send an image without it to such a board. Printed at boot, so the linker keeps it.
extern "C" __attribute__((used)) const char kNsAppRollbackMarker[] = "NSAPPROLLBACK=1;";

// Arduino-ESP32's initArduino() marks a pending OTA image valid before setup() unless this says to wait. Without
// it every new image was confirmed on its first boot and could never roll back (voice_dev, e84f0e4). C linkage:
// the core's weak default is a C symbol.
extern "C" bool verifyRollbackLater() { return true; }

namespace {

bool s_in_progress = false;
bool s_failed = false;
String s_error;
uint32_t s_reboot_at_ms = 0;
BoardMarkerScanner s_marker;

bool s_rollback_armed = false;
// WebServer reads an upload byte by byte and silently aborts it (closing the socket with data unread: the
// uploader sees a broken pipe) when no byte arrives for the client timeout, 5 s by default. Writing the image
// to flash stalls Wi-Fi long enough for TCP retransmit backoff to open gaps longer than that, so a real image
// was cut off while one refused on its first write went through. 30 s rides out the backoff.
constexpr uint32_t kUploadReadTimeoutMs = 30000;
constexpr size_t kUpdateBufferBytes = 4096;  // Arduino Update's sector buffer (SPI_FLASH_SEC_SIZE)
uint32_t s_longest_write_ms = 0;             // the slowest Update.write() of the upload: flash time per chunk
uint32_t s_last_chunk_ms = 0;
uint32_t s_longest_gap_ms = 0;
OtaConfirmGate s_gate;
esp_timer_handle_t s_deadline = nullptr;
BootReport s_report;

constexpr const char* kNvsNs = "ota";
constexpr const char* kNvsTrying = "trying";  // the version on trial, kept until it is confirmed
// App-level trial (bootloader without rollback, core/ota_guard.h AppTrialState): slot, version and boot count of the
// unconfirmed image, and the version the app-level rollback switched away from (kept until the next upload).
constexpr const char* kNvsTrialSlot = "tslot";
constexpr const char* kNvsTrialFw = "tfw";
constexpr const char* kNvsTrialBoots = "tboots";
constexpr const char* kNvsAppRolledBack = "applrb";
bool s_app_trial = false;  // this boot is an app-level trial: the rollback is ours, not the bootloader's

const char* my_board() { return kNsBoardMarker + 8; }  // past "NSBOARD="; ends at the ';'

std::string board_name() {
  const char* b = my_board();
  return std::string(b, strcspn(b, ";"));
}

// App-level rollback: point otadata at the other slot (any bootloader follows the newest sequence number; an INVALID
// state may be ignored by an old one) and restart. esp_ota_set_boot_partition() checks the image there first; if it
// fails there is nothing to go back to, and the board keeps running this image rather than restart for ever.
void app_rollback(const char* why) {
  const esp_partition_t* other = esp_ota_get_next_update_partition(nullptr);
  Serial.printf("[ota] app-level rollback (%s): switching to %s\n", why, other != nullptr ? other->label : "?");
  const esp_err_t err = other != nullptr ? esp_ota_set_boot_partition(other) : ESP_ERR_NOT_FOUND;
  Preferences nvs;
  if (nvs.begin(kNvsNs, false)) {
    if (err == ESP_OK) nvs.putString(kNvsAppRolledBack, NS_FIRMWARE_VERSION);
    nvs.remove(kNvsTrialBoots);
    nvs.end();
  }
  if (err != ESP_OK) {
    Serial.printf("[ota] app-level rollback impossible (%s): staying on %s\n", esp_err_to_name(err),
                  NS_FIRMWARE_VERSION);
    s_rollback_armed = false;
    return;
  }
  system_restart("app-level rollback");
}

// The rollback at the deadline. On its own task: the esp_timer task's stack is small, and validating the other
// image (app-level) and system_restart() need more.
void deadline_rollback_task(void*) {
  if (s_app_trial) {
    app_rollback("not healthy within the deadline");
  } else {
    Serial.printf("[ota] not healthy within %u s, rolling back\n", static_cast<unsigned>(kOtaDeadlineMs / 1000));
    const esp_err_t err = esp_ota_mark_app_invalid_rollback();  // the restart below is what rolls back
    if (err == ESP_OK) system_restart("rollback");
    Serial.printf("[ota] rollback failed: %s\n", esp_err_to_name(err));
  }
  vTaskDelete(nullptr);
}

void on_deadline(void*) {
  // esp_timer task: runs even when loop() is stuck.
  xTaskCreate(deadline_rollback_task, "ota_rollback", 8192, nullptr, 5, nullptr);
}

// The two otadata records, one per 4 KB flash sector, as the bootloader reads them (ota_running_is_rollback).
bool read_otadata(OtaDataRecord out[2]) {
  const esp_partition_t* p = esp_partition_find_first(ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_DATA_OTA, nullptr);
  if (p == nullptr) return false;
  for (int i = 0; i < 2; ++i) {
    esp_ota_select_entry_t e;
    if (esp_partition_read(p, i * 0x1000, &e, sizeof(e)) != ESP_OK) return false;
    out[i].seq = e.ota_seq;
    out[i].state = e.ota_state;
    out[i].crc_ok = e.crc == esp_rom_crc32_le(UINT32_MAX, reinterpret_cast<const uint8_t*>(&e.ota_seq), 4);
  }
  return true;
}

void publish_report() { net_set_boot_report(boot_report_json(s_report)); }

// Note the image about to go on trial, so that if it dies before its own setup() can (a crash early in boot), the
// image that boots instead still knows it was a rollback. The new image replaces this with its full version.
void note_trial_from_upload() {
  esp_app_desc_t desc;
  const esp_partition_t* next = esp_ota_get_boot_partition();
  const bool have_desc = next != nullptr && esp_ota_get_partition_description(next, &desc) == ESP_OK;
  Preferences nvs;
  if (!nvs.begin(kNvsNs, false)) return;
  nvs.putString(kNvsTrying, have_desc ? desc.version : "the uploaded image");
  nvs.remove(kNvsAppRolledBack);  // a new update: the last one's rollback is history
  nvs.end();
}

const char kForm[] PROGMEM =
    "<!DOCTYPE html><html><head><meta charset=utf-8><meta name=viewport "
    "content=\"width=device-width,initial-scale=1\"><title>Firmware update</title></head>"
    "<body style=\"font-family:sans-serif;margin:1.5rem\"><h2>Firmware update</h2>"
    "<form method=POST action=/update enctype=multipart/form-data>"
    "<input type=file name=firmware accept=.bin> <button type=submit>Upload</button></form>"
    "<p><a href=/config>Back to settings</a></p></body></html>";

void put_u16(uint8_t* o, uint16_t v) {
  o[0] = v & 0xFF;
  o[1] = v >> 8;
}
void put_u32(uint8_t* o, uint32_t v) {
  for (int i = 0; i < 4; ++i) o[i] = (v >> (8 * i)) & 0xFF;
}

void handle_screenshot(WebServer& server) {
  const uint16_t* fb = display_front_buffer();
  if (fb == nullptr) {
    server.send(503, "text/plain", "display not ready");
    return;
  }
  const size_t frame_bytes = kDisplayWidth * kDisplayHeight * 2;
  uint16_t* snap = static_cast<uint16_t*>(heap_caps_malloc(frame_bytes, MALLOC_CAP_SPIRAM));
  if (snap != nullptr) {
    memcpy(snap, fb, frame_bytes);
    fb = snap;
  }
  const uint32_t row_size = (kDisplayWidth * 3U + 3U) & ~3U;
  const uint32_t image_size = row_size * kDisplayHeight;
  uint8_t header[54] = {0};
  header[0] = 'B';
  header[1] = 'M';
  put_u32(&header[2], 54U + image_size);
  put_u32(&header[10], 54U);
  put_u32(&header[14], 40U);
  put_u32(&header[18], kDisplayWidth);
  put_u32(&header[22], kDisplayHeight);
  put_u16(&header[26], 1U);
  put_u16(&header[28], 24U);
  put_u32(&header[34], image_size);
  server.setContentLength(54U + image_size);
  server.send(200, "image/bmp", "");
  WiFiClient client = server.client();
  client.write(header, sizeof(header));
  static uint8_t row[(kDisplayWidth * 3U + 3U) & ~3U];
  for (int y = kDisplayHeight - 1; y >= 0; --y) {
    const uint16_t* src = fb + y * kDisplayWidth;
    uint32_t i = 0;
    for (int x = 0; x < kDisplayWidth; ++x) {
      const uint16_t p = src[x];
      row[i++] = static_cast<uint8_t>((p & 0x1F) << 3);          // B
      row[i++] = static_cast<uint8_t>(((p >> 5) & 0x3F) << 2);   // G
      row[i++] = static_cast<uint8_t>(((p >> 11) & 0x1F) << 3);  // R
    }
    while (i < row_size) row[i++] = 0;
    client.write(row, row_size);
    loop_wdt_feed();
  }
  if (snap != nullptr) heap_caps_free(snap);
}

}  // namespace

void ota_web_setup(WebServer& server) {
  server.on("/update", HTTP_GET, [&server]() {
    if (!portal_guard(false)) return;
    server.send_P(200, "text/html", kForm);
  });
  server.on(
      "/update", HTTP_POST,
      [&server]() {
        if (!portal_guard(true)) return;  // the upload callback already refused to write
        if (s_rollback_armed) {
          server.send(409, "text/plain", "running image not confirmed yet; try again once it is online");
          return;
        }
        if (!s_error.isEmpty()) {
          server.send(409, "text/plain", "refused: " + s_error);
          return;
        }
        const bool ok = !s_failed && !Update.hasError();
        server.send(ok ? 200 : 500, "text/html",
                    ok ? "<html><body><h3>Update OK, rebooting.</h3></body></html>"
                       : "<html><body><h3>Update failed.</h3><a href=/update>Back</a></body></html>");
        if (ok) s_reboot_at_ms = millis() + 1000;
      },
      [&server]() {
        HTTPUpload& up = server.upload();
        if (up.status == UPLOAD_FILE_START) {
          s_failed = false;
          s_error = "";
          s_marker.reset();
          // Authenticate before writing anything. Rollback is never cancelled here:
          // the new image confirms itself once it has booted and reached MQTT.
          if (!portal_request_allowed(true) || s_rollback_armed) {
            s_failed = true;
            Serial.println("[ota] upload refused");
            return;
          }
          s_in_progress = true;
          server.client().setTimeout(kUploadReadTimeoutMs);
          s_last_chunk_ms = millis();
          s_longest_gap_ms = 0;
          Serial.printf("[ota] start %s\n", up.filename.c_str());
          // Update.begin() allocates its 4 KB sector buffer with new[]; malloc() over
          // CONFIG_SPIRAM_MALLOC_ALWAYSINTERNAL (1 KB) goes to PSRAM. esp_flash_write() from a buffer outside
          // internal RAM copies it through a 32-byte stack buffer, one flash operation (cache off, other core
          // stalled) per 32 bytes: 128 per sector instead of one, and Wi-Fi/lwIP buffers in PSRAM can't be reached
          // while the cache is off. 4640415 on voice_dev: gaps of 14-25 s, both uploads aborted. So the buffer is
          // allocated internal: the limit is raised for this one call.
          heap_caps_malloc_extmem_enable(kUpdateBufferBytes);
          const bool began = Update.begin(UPDATE_SIZE_UNKNOWN);
          heap_caps_malloc_extmem_enable(CONFIG_SPIRAM_MALLOC_ALWAYSINTERNAL);
          if (!began) s_failed = true;
          s_longest_write_ms = 0;
        } else if (up.status == UPLOAD_FILE_WRITE) {
          loop_wdt_feed();  // the whole upload is one handleClient() call on the loop task
          const uint32_t now = millis();
          if (now - s_last_chunk_ms > s_longest_gap_ms) s_longest_gap_ms = now - s_last_chunk_ms;
          s_last_chunk_ms = now;
          if (!s_failed) s_marker.feed(up.buf, up.currentSize);
          const uint32_t w0 = millis();
          if (!s_failed && Update.write(up.buf, up.currentSize) != up.currentSize) {
            s_failed = true;
            Serial.printf("[ota] write failed at %u bytes: %s\n", up.totalSize, Update.errorString());
          }
          if (millis() - w0 > s_longest_write_ms) s_longest_write_ms = millis() - w0;
        } else if (up.status == UPLOAD_FILE_END) {
          if (!s_in_progress) return;
          if (!s_failed) {
            // Check the board before Update.end() makes the image bootable.
            const std::string problem = board_marker_problem(s_marker, board_name());
            if (!problem.empty()) {
              s_error = problem.c_str();
              s_failed = true;
              Update.abort();
              Serial.printf("[ota] refused: %s\n", problem.c_str());
            }
          }
          if (!s_failed && !Update.end(true)) s_failed = true;
          if (!s_failed) note_trial_from_upload();
          Serial.printf("[ota] end %u bytes %s (longest gap between chunks %u ms, slowest write %u ms)\n",
                        up.totalSize, s_failed ? "FAILED" : "ok", s_longest_gap_ms, s_longest_write_ms);
          s_in_progress = false;
        } else if (up.status == UPLOAD_FILE_ABORTED) {
          Serial.printf("[ota] upload aborted after %u bytes (no data for %u ms; longest gap before %u ms, "
                        "slowest write %u ms)\n",
                        up.totalSize + up.currentSize, kUploadReadTimeoutMs, s_longest_gap_ms, s_longest_write_ms);
          if (s_in_progress) Update.abort();
          s_failed = true;
          s_in_progress = false;
        }
      });
  // Unauthenticated, for scripts/ota_upload.py: which board this is (and its device ID), what runs, and whether it
  // is still on trial.
  // uptime_s lets the script tell the board that comes back from the one it uploaded to.
  server.on("/info", HTTP_GET, [&server]() {
    std::string j = boot_report_json(s_report);
    j.pop_back();  // the closing brace
    j += ",\"id\":\"" + device_id() + "\",\"uptime_s\":" + std::to_string(millis() / 1000) + "}";
    server.send(200, "application/json", j.c_str());
  });
  server.on("/screenshot", HTTP_GET, [&server]() {
    if (!portal_guard(false)) return;
    handle_screenshot(server);
  });
}

bool ota_in_progress() {
  if (s_reboot_at_ms != 0 && static_cast<int32_t>(millis() - s_reboot_at_ms) >= 0) system_restart("ota");
  return s_in_progress;
}

const char* ota_boot_reset() { return s_report.reset.empty() ? ota_reset_reason_name() : s_report.reset.c_str(); }
const char* ota_boot_reset_hw() { return s_report.reset_hw.c_str(); }

const char* ota_reset_reason_name() {
  switch (esp_reset_reason()) {
    case ESP_RST_POWERON: return "poweron";
    case ESP_RST_EXT: return "external";
    case ESP_RST_SW: return "software";
    case ESP_RST_PANIC: return "panic";
    case ESP_RST_INT_WDT: return "int_wdt";
    case ESP_RST_TASK_WDT: return "task_wdt";
    case ESP_RST_WDT: return "wdt";
    case ESP_RST_DEEPSLEEP: return "deepsleep";
    case ESP_RST_BROWNOUT: return "brownout";
    case ESP_RST_SDIO: return "sdio";
    case ESP_RST_USB: return "usb";
    case ESP_RST_JTAG: return "jtag";
    default: return "unknown";
  }
}

void ota_rollback_begin() {
  s_report.fw = NS_FIRMWARE_VERSION;
  s_report.board = board_name();
  // A deliberate restart (board/restart.h) names itself: "ota", "settings", ... The hardware's reason is kept in
  // reset_hw when it differs from a plain software reset (rst:0x10 RTCWDT_RTC_RST: that restart stalled).
  const std::string hw = ota_reset_reason_name();
  const std::string note = restart_note_take();
  s_report.reset = hw;
  if (!note.empty() && (hw == "software" || hw == "wdt")) {
    s_report.reset = note;
    if (hw != "software") s_report.reset_hw = hw;
  }
  s_report.watchdog = crash_note();
  s_report.ota = "unknown";
  Serial.printf("[ota] %s\n", kNsAppRollbackMarker);
  const esp_partition_t* running = esp_ota_get_running_partition();
  if (running != nullptr) s_report.partition = running->label;
  esp_bootloader_desc_t bl;
  if (esp_ota_get_bootloader_description(nullptr, &bl) == ESP_OK) s_report.bootloader = bl.idf_ver;

  esp_ota_img_states_t state;
  const bool have_state = running != nullptr && esp_ota_get_state_partition(running, &state) == ESP_OK;
  Preferences nvs;
  bool nvs_ok = nvs.begin(kNvsNs, false);
  if (have_state && state == ESP_OTA_IMG_PENDING_VERIFY) {
    s_report.ota = "pending";
    s_rollback_armed = true;
    // Remember what is on trial: if it fails, the previous image boots and reports it.
    if (nvs_ok) nvs.putString(kNvsTrying, NS_FIRMWARE_VERSION);
    const esp_timer_create_args_t args = {.callback = on_deadline, .arg = nullptr,
                                          .dispatch_method = ESP_TIMER_TASK, .name = "ota_deadline",
                                          .skip_unhandled_events = false};
    if (esp_timer_create(&args, &s_deadline) == ESP_OK) {
      esp_timer_start_once(s_deadline, static_cast<uint64_t>(kOtaDeadlineMs) * 1000ULL);
    }
    Serial.printf("[ota] new image pending verification: confirmed after %u s healthy, else rolled back at %u s\n",
                  static_cast<unsigned>(kOtaStableMs / 1000), static_cast<unsigned>(kOtaDeadlineMs / 1000));
  } else {
    if (have_state && state == ESP_OTA_IMG_VALID) s_report.ota = "valid";
    // A USB flash (boot_app0.bin) leaves the slot with no OTA state: it boots as good, nothing on trial.
    if (have_state && state == ESP_OTA_IMG_UNDEFINED) s_report.ota = "usb";
    // ESP_OTA_IMG_NEW on a running image: the bootloader does not do rollback, so this image does it itself
    // (core/ota_guard.h app_trial_on_boot): it counts its boots, and after kAppTrialMaxBoots without being confirmed,
    // or at the deadline, switches back to the other slot.
    if (have_state && state == ESP_OTA_IMG_NEW) {
      s_report.ota = "new";
      Serial.println("[ota] this bootloader does not support rollback (flash it over USB once): app-level trial");
      AppTrialState stored;
      if (nvs_ok) {
        stored.slot = nvs.getString(kNvsTrialSlot, "").c_str();
        stored.fw = nvs.getString(kNvsTrialFw, "").c_str();
        stored.boots = nvs.getUInt(kNvsTrialBoots, 0);
      }
      const AppTrialStep step = app_trial_on_boot(stored, s_report.partition, NS_FIRMWARE_VERSION);
      const bool went_back_here = nvs_ok && nvs.isKey(kNvsAppRolledBack) &&
                                  nvs.getString(kNvsAppRolledBack) != NS_FIRMWARE_VERSION;
      if (nvs_ok && !went_back_here) {
        nvs.putString(kNvsTrialSlot, step.store.slot.c_str());
        nvs.putString(kNvsTrialFw, step.store.fw.c_str());
        nvs.putUInt(kNvsTrialBoots, step.store.boots);
        nvs.putString(kNvsTrying, NS_FIRMWARE_VERSION);
        s_report.trial_boots = step.store.boots;
      }
      if (went_back_here) {
        // The image an app-level rollback switched back to: it ran before the update, so it is good. Confirm it at
        // once; on trial it could otherwise roll "back" to the failed image.
        const esp_err_t err = esp_ota_mark_app_valid_cancel_rollback();
        s_report.ota = err == ESP_OK ? "valid" : "new";
        Serial.printf("[ota] back on %s after an app-level rollback: confirmed (%s)\n", NS_FIRMWARE_VERSION,
                      esp_err_to_name(err));
      } else if (step.roll_back) {
        nvs.end();
        char why[48];
        snprintf(why, sizeof(why), "%u boots without being confirmed", static_cast<unsigned>(step.store.boots - 1));
        app_rollback(why);  // restarts, unless there is nothing to go back to
        nvs_ok = nvs.begin(kNvsNs, false);
      } else if (nvs_ok) {
        s_app_trial = true;
        s_rollback_armed = true;
        const esp_timer_create_args_t args = {.callback = on_deadline, .arg = nullptr,
                                              .dispatch_method = ESP_TIMER_TASK, .name = "ota_deadline",
                                              .skip_unhandled_events = false};
        if (esp_timer_create(&args, &s_deadline) == ESP_OK) {
          esp_timer_start_once(s_deadline, static_cast<uint64_t>(kOtaDeadlineMs) * 1000ULL);
        }
        Serial.printf("[ota] boot %u of %u on trial: confirmed after %u s healthy, else back to the other slot\n",
                      static_cast<unsigned>(step.store.boots), static_cast<unsigned>(kAppTrialMaxBoots),
                      static_cast<unsigned>(kOtaStableMs / 1000));
      }
    }
    // The previous image of an app-level rollback (state NEW again, otadata shows no failure): named in NVS.
    if (nvs_ok && s_report.rolled_back_from.empty() && nvs.isKey(kNvsAppRolledBack) &&
        nvs.getString(kNvsAppRolledBack) != NS_FIRMWARE_VERSION) {
      s_report.rolled_back_from = nvs.getString(kNvsAppRolledBack).c_str();
      Serial.printf("[ota] ROLLED BACK (app-level): %s failed to confirm, running %s again\n",
                    s_report.rolled_back_from.c_str(), NS_FIRMWARE_VERSION);
    }
    // A rollback shows in otadata: the newest record failed. That holds on every boot until the next update and
    // needs nothing from the failed image. The NVS note (left by the upload and by the image on trial) only names
    // it; it is kept, and replaced by the next upload.
    OtaDataRecord rec[2];
    if (read_otadata(rec)) {
      Serial.printf("[ota] otadata seq %u state %u%s, seq %u state %u%s\n", static_cast<unsigned>(rec[0].seq),
                    static_cast<unsigned>(rec[0].state), rec[0].crc_ok ? "" : " (bad crc)",
                    static_cast<unsigned>(rec[1].seq), static_cast<unsigned>(rec[1].state),
                    rec[1].crc_ok ? "" : " (bad crc)");
      if (ota_running_is_rollback(rec[0], rec[1])) {
        String tried = nvs_ok && nvs.isKey(kNvsTrying) ? nvs.getString(kNvsTrying) : String();
        if (tried.isEmpty()) {
          esp_app_desc_t desc;
          const esp_partition_t* bad = esp_ota_get_last_invalid_partition();
          tried = bad != nullptr && esp_ota_get_partition_description(bad, &desc) == ESP_OK ? desc.version : "unknown";
        }
        s_report.rolled_back_from = tried.c_str();
        Serial.printf("[ota] ROLLED BACK: %s failed to confirm, running %s again\n", tried.c_str(),
                      NS_FIRMWARE_VERSION);
      }
    }
  }
  if (nvs_ok) nvs.end();
  Serial.printf("[ota] boot report %s\n", boot_report_json(s_report).c_str());
  publish_report();
}

void ota_rollback_check(bool healthy) {
#ifdef NS_TEST_PANIC_AFTER_MS
  // Test build: crash-loops like e84f0e4 did, so the bootloader must boot the previous image.
  if (millis() > NS_TEST_PANIC_AFTER_MS) {
    Serial.println("[ota] TEST BUILD: panicking on purpose");
    abort();
  }
#endif
  if (!s_rollback_armed) return;
#ifdef NS_TEST_NEVER_HEALTHY
  healthy = false;  // test build: an image that never gets healthy must roll back at the deadline
#endif
  if (!s_gate.update(healthy, millis())) return;
  if (s_deadline != nullptr) esp_timer_stop(s_deadline);
  Preferences nvs;
  if (nvs.begin(kNvsNs, false)) {
    nvs.remove(kNvsTrying);  // before confirming: a confirmed image must never look like a failed one
    nvs.remove(kNvsTrialBoots);
    nvs.end();
  }
  // Marks the running slot VALID in otadata, from PENDING_VERIFY or (app-level trial) NEW alike.
  const esp_err_t err = esp_ota_mark_app_valid_cancel_rollback();
  s_app_trial = false;
  s_report.trial_boots = 0;
  s_rollback_armed = false;
  s_report.ota = err == ESP_OK ? "valid" : "unknown";
  Serial.printf("[ota] image confirmed after %u s healthy (%s)\n", static_cast<unsigned>(kOtaStableMs / 1000),
                esp_err_to_name(err));
  publish_report();
}

