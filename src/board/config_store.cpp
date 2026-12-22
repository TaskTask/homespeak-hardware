// Copyright (c) 2026 TaskTask LLC
// SPDX-License-Identifier: MIT
#include "board/config_store.h"

#include <Preferences.h>

#include "board/device_id.h"
#include "core/pairing.h"

namespace {
constexpr const char* kNs = "nightstand";

std::string get(Preferences& p, const char* key, const std::string& def = {}) {
  return std::string(p.getString(key, def.c_str()).c_str());
}
}  // namespace

bool config_load(PanelConfig& c) {
  Preferences p;
  if (!p.begin(kNs, true)) return false;
  PanelConfig d;
  c.wifi_ssid = get(p, "ssid");
  c.wifi_pass = get(p, "wpass");
  c.mqtt_host = get(p, "mhost");
  c.mqtt_port = p.getUShort("mport", d.mqtt_port);
  c.mqtt_user = get(p, "muser");
  c.mqtt_pass = get(p, "mpass");
  c.panel = get(p, "panel");
  c.tz = get(p, "tz", d.tz);
  c.admin_pass = get(p, "apass");
  c.voice_url = get(p, "vurl");
  c.voice_token = get(p, "vtok");
  c.voice_pin = get(p, "vpin");
  c.voice_tile = get(p, "vtile", d.voice_tile);
  c.greeting = p.getBool("greet", d.greeting);
  c.paired.url = get(p, "hs_url");
  c.paired.token = get(p, "hs_tok");
  c.paired.pin = get(p, "hs_pin");
  c.paired.name = get(p, "hs_name");
  // Firmware before the device ID kept the screen name Homespeak gave it. The screen now always connects as its
  // device ID, so a pairing made under any other name can't work: pair again.
  const std::string old_screen = get(p, "hs_scr");
  p.end();
  if (!c.paired.token.empty() ? !paired_valid(c.paired) : !pair_again_target(c.paired)) {
    c.paired = PairedServer{};  // damaged (or nothing): pair from scratch
  }
  if (!old_screen.empty() && old_screen != device_id()) c.paired = PairedServer{};
  return !validate(c).has_value();
}

void config_save(const PanelConfig& c) {
  Preferences p;
  if (!p.begin(kNs, false)) return;
  p.putString("ssid", c.wifi_ssid.c_str());
  p.putString("wpass", c.wifi_pass.c_str());
  p.putString("mhost", c.mqtt_host.c_str());
  p.putUShort("mport", c.mqtt_port);
  p.putString("muser", c.mqtt_user.c_str());
  p.putString("mpass", c.mqtt_pass.c_str());
  p.putString("panel", c.panel.c_str());
  p.putString("tz", c.tz.c_str());
  p.putString("apass", c.admin_pass.c_str());
  p.putString("vurl", c.voice_url.c_str());
  p.putString("vtok", c.voice_token.c_str());
  p.putString("vpin", c.voice_pin.c_str());
  p.putString("vtile", c.voice_tile.c_str());
  p.putBool("greet", c.greeting);
  p.end();
  config_save_paired(c.paired);
}

void config_save_paired(const PairedServer& s) {
  Preferences p;
  if (!p.begin(kNs, false)) return;
  p.putString("hs_url", s.url.c_str());
  p.putString("hs_tok", s.token.c_str());
  p.putString("hs_pin", s.pin.c_str());
  p.remove("hs_scr");  // see config_load
  p.putString("hs_name", s.name.c_str());
  p.end();
}

void config_wipe() {
  Preferences p;
  if (!p.begin(kNs, false)) return;
  p.clear();
  p.end();
}
