#include "board/ota.h"

#include <Arduino.h>
#include <Update.h>
#include <WiFi.h>
#include <esp_heap_caps.h>
#include <esp_ota_ops.h>

#include "board/display.h"
#include "board/portal.h"

namespace {

bool s_in_progress = false;
bool s_failed = false;
uint32_t s_reboot_at_ms = 0;
bool s_rollback_armed = false;
uint32_t s_rollback_start_ms = 0;
constexpr uint32_t kRollbackTimeoutMs = 180000;
// WebServer reads an upload byte by byte and silently aborts it (closing the socket with data unread: the
// uploader sees a broken pipe) when no byte arrives for the client timeout, 5 s by default. Writing the image
// to flash stalls Wi-Fi long enough for TCP retransmit backoff to open gaps longer than that, so a real image
// was cut off while one refused on its first write went through. 30 s rides out the backoff.
constexpr uint32_t kUploadReadTimeoutMs = 30000;
uint32_t s_last_chunk_ms = 0;
uint32_t s_longest_gap_ms = 0;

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
          if (!Update.begin(UPDATE_SIZE_UNKNOWN)) s_failed = true;
        } else if (up.status == UPLOAD_FILE_WRITE) {
          const uint32_t now = millis();
          if (now - s_last_chunk_ms > s_longest_gap_ms) s_longest_gap_ms = now - s_last_chunk_ms;
          s_last_chunk_ms = now;
          if (!s_failed && Update.write(up.buf, up.currentSize) != up.currentSize) {
            s_failed = true;
            Serial.printf("[ota] write failed at %u bytes: %s\n", up.totalSize, Update.errorString());
          }
        } else if (up.status == UPLOAD_FILE_END) {
          if (!s_in_progress) return;
          if (!s_failed && !Update.end(true)) s_failed = true;
          Serial.printf("[ota] end %u bytes %s (longest gap between chunks %u ms)\n", up.totalSize,
                        s_failed ? "FAILED" : "ok", s_longest_gap_ms);
          s_in_progress = false;
        } else if (up.status == UPLOAD_FILE_ABORTED) {
          Serial.printf("[ota] upload aborted after %u bytes (no data for %u ms; longest gap before %u ms)\n",
                        up.totalSize + up.currentSize, kUploadReadTimeoutMs, s_longest_gap_ms);
          if (s_in_progress) Update.abort();
          s_failed = true;
          s_in_progress = false;
        }
      });
  server.on("/screenshot", HTTP_GET, [&server]() {
    if (!portal_guard(false)) return;
    handle_screenshot(server);
  });
}

bool ota_in_progress() {
  if (s_reboot_at_ms != 0 && static_cast<int32_t>(millis() - s_reboot_at_ms) >= 0) {
    ESP.restart();
  }
  return s_in_progress;
}

void ota_rollback_begin() {
  esp_ota_img_states_t state;
  const esp_partition_t* running = esp_ota_get_running_partition();
  if (running != nullptr && esp_ota_get_state_partition(running, &state) == ESP_OK &&
      state == ESP_OTA_IMG_PENDING_VERIFY) {
    s_rollback_armed = true;
    s_rollback_start_ms = millis();
    Serial.println("[ota] new image pending verification");
  }
}

void ota_rollback_check(bool healthy) {
  if (!s_rollback_armed) return;
  if (healthy) {
    esp_ota_mark_app_valid_cancel_rollback();
    s_rollback_armed = false;
    Serial.println("[ota] image confirmed");
  } else if (millis() - s_rollback_start_ms > kRollbackTimeoutMs) {
    Serial.println("[ota] not healthy in time, rolling back");
    esp_ota_mark_app_invalid_rollback_and_reboot();
  }
}
