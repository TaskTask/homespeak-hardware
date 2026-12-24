// Copyright (c) 2026 TaskTask LLC
// SPDX-License-Identifier: MIT
// board/config_store.h on Linux: files in the state folder (linux/sys.h state_dir), not NVS.
//   paired.json   the server this screen paired with: url, token, pin, name (0600; written only from pair.ok)
//   server.conf   optional, written by hand: `url=wss://host:8766` and `pin=<64 hex>` to pair with that server
//                 instead of the one its advert names. Never a token: the screen gets its own by pairing.
// There is no Wi-Fi, MQTT or admin password here: NetworkManager has the network, and the app serves nothing.
#include "board/config_store.h"

#include <ArduinoJson.h>
#include <unistd.h>

#include <sstream>

#include "core/pairing.h"
#include "linux/sys.h"

namespace {

void load_server_conf(PanelConfig& c) {
  std::string text;
  if (!read_file(state_path("server.conf"), &text, 4096)) return;
  std::istringstream in(text);
  std::string line;
  while (std::getline(in, line)) {
    while (!line.empty() && (line.back() == '\r' || line.back() == ' ')) line.pop_back();
    if (line.empty() || line[0] == '#') continue;
    const size_t eq = line.find('=');
    if (eq == std::string::npos) continue;
    const std::string k = line.substr(0, eq), v = line.substr(eq + 1);
    if (k == "url") c.voice_url = v;
    if (k == "pin") c.voice_pin = v;
  }
}

}  // namespace

bool config_load(PanelConfig& c) {
  c = PanelConfig{};
  load_server_conf(c);
  std::string text;
  if (read_file(state_path("paired.json"), &text, 8192)) {
    JsonDocument doc;
    if (!deserializeJson(doc, text) && doc.is<JsonObject>()) {
      PairedServer p;
      p.url = doc["url"] | "";
      p.token = doc["token"] | "";
      p.pin = doc["pin"] | "";
      p.name = doc["name"] | "";
      // A damaged pairing loads as not paired, but a kept server and pin (Pair again after a refused token) stay.
      if (paired_valid(p) || pair_again_target(p)) c.paired = p;
    }
  }
  // A kept server and pin win over server.conf: pairing again goes only to the certificate it was paired with,
  // never to a typed URL with a different (or no) pin.
  if (pair_again_target(c.paired) && !c.voice_url.empty()) {
    logf("[config] server.conf ignored: pairing again with the kept server %s", c.paired.url.c_str());
    c.voice_url.clear();
    c.voice_pin.clear();
  }
  return true;
}

void config_save(const PanelConfig& c) { config_save_paired(c.paired); }

void config_save_paired(const PairedServer& p) {
  if (p.url.empty() && p.token.empty() && p.pin.empty()) {
    unlink(state_path("paired.json").c_str());
    return;
  }
  JsonDocument doc;
  doc["url"] = p.url;
  doc["token"] = p.token;
  doc["pin"] = p.pin;
  doc["name"] = p.name;
  std::string out;
  serializeJson(doc, out);
  if (!write_file_atomic(state_path("paired.json"), out, 0600)) logf("[pair] couldn't write paired.json");
}

void config_wipe() { unlink(state_path("paired.json").c_str()); }
