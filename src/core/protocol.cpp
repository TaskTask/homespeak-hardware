// Copyright (c) 2026 TaskTask LLC
// SPDX-License-Identifier: MIT
#include "core/protocol.h"

#include <cstdio>
#include <string>

std::vector<std::string_view> split_tilde(std::string_view payload) {
  std::vector<std::string_view> out;
  size_t start = 0;
  while (true) {
    const size_t pos = payload.find('~', start);
    if (pos == std::string_view::npos) {
      out.push_back(payload.substr(start));
      return out;
    }
    out.push_back(payload.substr(start, pos - start));
    start = pos + 1;
  }
}

namespace {

CmdKind kind_of(std::string_view kw) {
  struct Entry {
    const char* name;
    CmdKind kind;
  };
  static const Entry kTable[] = {
      {"pageType", CmdKind::PageType},
      {"entityUpd", CmdKind::EntityUpd},
      {"entityUpdateDetail", CmdKind::EntityUpdateDetail},
      {"entityUpdateDetail2", CmdKind::EntityUpdateDetail2},
      {"time", CmdKind::Time},
      {"date", CmdKind::Date},
      {"weatherUpdate", CmdKind::WeatherUpdate},
      {"dimmode", CmdKind::Dimmode},
      {"timeout", CmdKind::Timeout},
      {"color", CmdKind::Color},
      {"statusUpdate", CmdKind::StatusUpdate},
      {"notify", CmdKind::Notify},
      {"sectionUpd", CmdKind::SectionUpd},
      {"trendUpd", CmdKind::TrendUpd},
  };
  for (const auto& e : kTable) {
    if (kw == e.name) return e.kind;
  }
  return CmdKind::Unknown;
}

}  // namespace

Command parse_command(std::string_view payload) {
  Command c;
  const auto parts = split_tilde(payload);
  c.kind = kind_of(parts[0]);
  if (c.kind == CmdKind::Unknown) return c;
  c.fields.reserve(parts.size() - 1);
  for (size_t i = 1; i < parts.size(); ++i) c.fields.emplace_back(parts[i]);
  return c;
}

namespace {

// A startup value never carries the separators of the event (',') or of its fields ('=', '+').
std::string startup_value(std::string_view v) {
  std::string out;
  for (char ch : v) {
    if (static_cast<unsigned char>(ch) < 0x20) continue;
    out.push_back(ch == ',' || ch == '=' || ch == '+' ? '_' : ch);
  }
  return out;
}

}  // namespace

std::string ev_startup(const DeviceInfo& info) {
  std::string s = "event,startup,55,eu,device=nightstand-screen";
  if (!info.firmware.empty()) s.append(",fw=").append(startup_value(info.firmware));
  if (info.width > 0 && info.height > 0) {
    s.append(",screen=").append(std::to_string(info.width)).append("x").append(std::to_string(info.height));
  }
  if (!info.board.empty()) s.append(",board=").append(startup_value(info.board));
  if (!info.reset.empty()) s.append(",reset=").append(startup_value(info.reset));
  std::string caps;
  const auto cap = [&caps](bool on, const char* name) {
    if (!on) return;
    if (!caps.empty()) caps.push_back('+');
    caps.append(name);
  };
  cap(info.card_data, "cardData");
  cap(info.touch, "touch");
  cap(info.doorbell, "doorbell");
  cap(info.lux, "lux");
  cap(info.voice, "voice");
  cap(info.p2, "p2");
  if (!caps.empty()) s.append(",caps=").append(caps);
  return s;
}

std::string ev_button(std::string_view entity, std::string_view action, std::string_view value) {
  std::string s = "event,buttonPress2,";
  s.append(entity).append(",").append(action);
  if (!value.empty()) s.append(",").append(value);
  return s;
}

std::string ev_open_detail(std::string_view page, std::string_view iid) {
  std::string s = "event,pageOpenDetail,";
  s.append(page).append(",").append(iid);
  return s;
}

std::string ev_sleep_reached(std::string_view page) {
  std::string s = "event,sleepReached,";
  s.append(page);
  return s;
}

std::string ev_render_current_page() { return "event,renderCurrentPage"; }

std::string ev_frame_ack(uint32_t seq) { return "event,frameAck," + std::to_string(seq); }

std::string wrap_custom_recv(std::string_view ev) {
  std::string s = "{\"CustomRecv\":\"";
  for (char ch : ev) {
    const unsigned char u = static_cast<unsigned char>(ch);
    if (ch == '"' || ch == '\\') {
      s.push_back('\\');
      s.push_back(ch);
    } else if (u < 0x20) {
      char buf[8];
      std::snprintf(buf, sizeof(buf), "\\u%04x", u);
      s.append(buf);
    } else {
      s.push_back(ch);
    }
  }
  s.append("\"}");
  return s;
}

void Handshake::on_command(const Command& c, uint32_t now_ms) {
  last_rx_ms_ = now_ms;
  if (c.kind != CmdKind::PageType || c.fields.empty()) return;
  if (c.fields[0] == "pageStartup") {
    restart();
  } else {
    startup_ = false;
  }
}

void Handshake::restart() {
  startup_ = true;
  sent_ = false;
}

bool Handshake::should_send_startup(uint32_t now_ms) {
  if (!startup_ && now_ms - last_rx_ms_ > kSilenceMs) restart();
  if (!startup_) return false;
  if (sent_ && now_ms - last_ms_ < kIntervalMs) return false;
  sent_ = true;
  last_ms_ = now_ms;
  return true;
}
