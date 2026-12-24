// Copyright (c) 2026 TaskTask LLC
// SPDX-License-Identifier: MIT
// board/device_id.h on Linux: "pi-" and the last three bytes of the Wi-Fi MAC (wlan0; else eth0; else the first
// interface with a MAC), "pi-60fbc6". From the hardware only, as on the boards.
#include "board/device_id.h"

#include <dirent.h>

#include <cstdio>
#include <cstring>

#include "core/pairing.h"
#include "linux/sys.h"

namespace {

bool read_mac(const std::string& iface, uint8_t mac[6]) {
  std::string text;
  if (!read_file("/sys/class/net/" + iface + "/address", &text, 64)) return false;
  unsigned b[6];
  if (sscanf(text.c_str(), "%x:%x:%x:%x:%x:%x", &b[0], &b[1], &b[2], &b[3], &b[4], &b[5]) != 6) return false;
  bool zero = true;
  for (int i = 0; i < 6; ++i) {
    mac[i] = static_cast<uint8_t>(b[i]);
    if (mac[i] != 0) zero = false;
  }
  return !zero;
}

}  // namespace

const std::string& device_id() {
  static const std::string id = [] {
    uint8_t mac[6] = {0};
    if (const char* env = getenv("HOMESPEAK_SCREEN_ID"); env != nullptr && *env != '\0') return std::string(env);
    if (read_mac("wlan0", mac) || read_mac("eth0", mac)) return device_id_from_mac(mac, "pi-");
    if (DIR* d = opendir("/sys/class/net")) {
      while (dirent* e = readdir(d)) {
        if (e->d_name[0] == '.' || strcmp(e->d_name, "lo") == 0) continue;
        if (read_mac(e->d_name, mac)) {
          closedir(d);
          return device_id_from_mac(mac, "pi-");
        }
      }
      closedir(d);
    }
    return std::string("pi-000000");
  }();
  return id;
}
