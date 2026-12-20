// Copyright (c) 2026 TaskTask LLC
// SPDX-License-Identifier: MIT
#include "board/device_id.h"

#include <esp_mac.h>

#include "core/pairing.h"

const std::string& device_id() {
  static const std::string id = [] {
    uint8_t mac[6];
    esp_read_mac(mac, ESP_MAC_WIFI_STA);
    return device_id_from_mac(mac);
  }();
  return id;
}
