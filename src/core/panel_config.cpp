#include "core/panel_config.h"

#include "core/pairing.h"
#include "core/voice_state.h"

namespace {
bool valid_panel_char(char ch) {
  return (ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') || (ch >= '0' && ch <= '9') || ch == '_' ||
         ch == '-';
}
}  // namespace

std::optional<std::string> validate(const PanelConfig& c) {
  if (c.wifi_ssid.empty()) return "Wi-Fi network name is required";
  if (c.wifi_ssid.size() > 32) return "Wi-Fi network name is longer than 32 characters";
  if (c.wifi_pass.size() > 63) return "Wi-Fi password is longer than 63 characters";
  if (c.admin_pass.size() < 8) return "Admin password must be at least 8 characters";
  if (kHasMqtt) {
    if (c.mqtt_host.empty() && !c.panel.empty() && c.voice_token.empty()) {
      return "MQTT host is required with a panel name";
    }
    if (!c.mqtt_host.empty() && c.panel.empty()) return "Panel name is required with an MQTT host";
    if (c.mqtt_port == 0) return "MQTT port must be 1-65535";
    if (!c.mqtt_user.empty() && c.mqtt_pass.empty()) return "MQTT password is required with an MQTT user";
  }
  if (c.panel.size() > 32) return "Panel name is longer than 32 characters";
  for (char ch : c.panel) {
    if (!valid_panel_char(ch)) return "Panel name may only use letters, digits, '_' and '-'";
  }
  if (!c.voice_url.empty()) {
    const auto url = parse_voice_url(c.voice_url);
    if (!url) return "Voice server must look like wss://host:8766";
    if (c.voice_token.empty()) {
      // No token: the server to pair with (core/pairing.h). Only over wss://, and not beside MQTT, where the
      // token has always been required.
      if (kHasMqtt && !c.mqtt_host.empty()) {
        return "Voice token is required with a voice server (voice-server token NAME), or clear the MQTT host to "
               "pair with Homespeak instead";
      }
      if (!url->tls) return "Pairing needs a wss:// server";
      if (!c.voice_pin.empty() && !normalize_voice_pin(c.voice_pin)) {
        return "Voice certificate pin must be the server certificate's SHA-256 (64 hex digits, colons allowed)";
      }
    } else {
      if (c.panel.empty()) return "Voice needs the panel name set first";
      if (url->tls && !voice_pin_for(c)) {
        return "Voice certificate pin must be the server certificate's SHA-256 (64 hex digits, colons allowed)";
      }
      if (c.voice_token.size() < 16) return "Voice token is required with a voice server (voice-server token NAME)";
    }
  }
  if (c.voice_url.empty() && !c.voice_pin.empty() && !normalize_voice_pin(c.voice_pin)) {
    return "Certificate pin must be the server certificate's SHA-256 (64 hex digits, colons allowed)";
  }
  if (c.voice_token.size() > 128) return "Voice token is longer than 128 characters";
  if (c.voice_pin.size() > 128) return "Voice certificate pin is longer than 128 characters";
  if (c.voice_tile != "sound" && c.voice_tile != "mute") return "Voice home tile must be sound or mute";
  return std::nullopt;
}

bool paired_valid(const PairedServer& p) {
  const auto url = parse_voice_url(p.url);
  if (!url || !url->tls || p.token.empty() || p.token.size() > 128 || p.screen.empty() || p.screen.size() > 64) {
    return false;
  }
  for (char ch : p.screen) {
    if (!valid_panel_char(ch)) return false;
  }
  const auto pin = normalize_voice_pin(p.pin);
  return pin && *pin == p.pin;
}

std::optional<std::string> voice_pin_for(const PanelConfig& c) {
  const auto url = parse_voice_url(c.voice_url);
  if (!url || !url->tls) return std::nullopt;
  return c.voice_pin.empty() ? std::optional<std::string>(kVoiceDefaultPin) : normalize_voice_pin(c.voice_pin);
}

bool config_complete(const PanelConfig& c) {
  return kHasMqtt && !validate(c).has_value() && !c.mqtt_host.empty() && !c.panel.empty();
}

bool ota_image_healthy(const PanelConfig& c, bool wifi_up, bool mqtt_up, bool voice_on, bool voice_up) {
  if (validate(c) || !plan_runs_panel(c)) return wifi_up;
  const bool mqtt_needed = config_complete(c);
  return (!mqtt_needed || mqtt_up) && (!voice_on || voice_up);
}

std::string send_topic(const PanelConfig& c) { return "cmnd/" + c.panel + "/CustomSend"; }
std::string recv_topic(const PanelConfig& c) { return "tele/" + c.panel + "/RESULT"; }
std::string lwt_topic(const PanelConfig& c) { return "tele/" + c.panel + "/LWT"; }
std::string image_topic(const PanelConfig& c) { return "cmnd/" + c.panel + "/Image"; }

PanelConfig merge_form(const PanelConfig& stored, const PanelConfig& form) {
  PanelConfig out = form;
  out.paired = stored.paired;  // pairing is never set by the form
  // A stored password is only kept for the same network/broker it was entered
  // for; otherwise changing the host would send it somewhere new.
  if (out.wifi_pass.empty() && out.wifi_ssid == stored.wifi_ssid) out.wifi_pass = stored.wifi_pass;
  if (out.mqtt_pass.empty() && out.mqtt_host == stored.mqtt_host) out.mqtt_pass = stored.mqtt_pass;
  if (out.admin_pass.empty()) out.admin_pass = stored.admin_pass;
  if (out.voice_token.empty()) {
    // Same server, or the same host moved to wss:// (TLS only adds protection): keep the token.
    const auto was = parse_voice_url(stored.voice_url);
    const auto now = parse_voice_url(out.voice_url);
    const bool same_host_tls = was && now && now->tls && was->host == now->host;
    if (out.voice_url == stored.voice_url || same_host_tls) out.voice_token = stored.voice_token;
  }
  return out;
}

PanelConfig setup_form_model(const PanelConfig& stored) {
  PanelConfig m = stored;
  m.wifi_pass.clear();
  m.mqtt_pass.clear();
  m.admin_pass.clear();
  m.voice_token.clear();
  m.paired = PairedServer{};  // the setup portal never keeps a pairing it cannot show
  return m;
}

PanelConfig apply_form(FormMode mode, const PanelConfig& stored, const PanelConfig& form) {
  return mode == FormMode::Authenticated ? merge_form(stored, form) : form;
}

std::string make_ap_passphrase(uint32_t (*rnd)()) {
  static const char kChars[] = "abcdefghijkmnpqrstuvwxyz23456789";  // 32 symbols
  std::string out;
  for (int i = 0; i < 8; ++i) out.push_back(kChars[rnd() % 32]);
  return out;
}
