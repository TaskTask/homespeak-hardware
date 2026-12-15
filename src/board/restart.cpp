#include "board/restart.h"

#include <Arduino.h>
#include <Preferences.h>
#include <WiFi.h>
#include <esp_system.h>

#include "board/voice_link.h"

namespace {
constexpr const char* kNs = "sys";
constexpr const char* kKey = "restart";
}  // namespace

void system_restart(const char* why) {
  Serial.printf("[sys] restarting (%s)\n", why);
  Preferences nvs;
  if (nvs.begin(kNs, false)) {
    nvs.putString(kKey, why);
    nvs.end();
  }
  voice_stop_for_restart();
  // Stop Wi-Fi now, with every task still running, rather than in esp_restart()'s shutdown handler a moment before
  // the cores are reset; then give core 0's network tasks time to finish with their (PSRAM) buffers.
  WiFi.mode(WIFI_OFF);
  delay(200);
  Serial.flush();
  esp_restart();
}

std::string restart_note_take() {
  Preferences nvs;
  if (!nvs.begin(kNs, false)) return {};
  std::string why;
  if (nvs.isKey(kKey)) {
    why = nvs.getString(kKey).c_str();
    nvs.remove(kKey);
  }
  nvs.end();
  return why;
}
