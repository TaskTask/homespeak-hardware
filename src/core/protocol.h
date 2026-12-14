#pragma once
// NSPanel Lovelace UI panel protocol: the add-on sends "keyword~field~field..."
// payloads on cmnd/<panel>/CustomSend; the panel answers with comma-separated
// events wrapped as {"CustomRecv":"..."} on tele/<panel>/RESULT.
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

// Splits on '~', keeping empty fields ("a~~b" -> {"a","","b"}).
std::vector<std::string_view> split_tilde(std::string_view payload);

enum class CmdKind {
  PageType,
  EntityUpd,
  EntityUpdateDetail,
  EntityUpdateDetail2,
  Time,
  Date,
  WeatherUpdate,
  Dimmode,
  Timeout,
  Color,
  StatusUpdate,
  Notify,
  SectionUpd,  // cardData: one section's items
  TrendUpd,    // cardData: one sparkline's points
  Unknown
};

struct Command {
  CmdKind kind = CmdKind::Unknown;
  std::vector<std::string> fields;  // excludes the keyword
};

Command parse_command(std::string_view payload);

std::string ev_startup();
std::string ev_button(std::string_view entity, std::string_view action, std::string_view value = {});
std::string ev_open_detail(std::string_view page, std::string_view iid);
std::string ev_sleep_reached(std::string_view page);
// Asks the add-on to send the current card again; it also ends its detail (popup) updates.
std::string ev_render_current_page();
std::string wrap_custom_recv(std::string_view ev);

// Sends event,startup every 5 s until the add-on shows a page; an add-on restart
// (pageType~pageStartup) starts it again.
class Handshake {
 public:
  // Any command from the add-on counts as a sign of life; a real page ends the startup retries.
  void on_command(const Command& c, uint32_t now_ms);
  // A new MQTT session: retry the announce until a page arrives (the add-on may not be subscribed yet).
  void restart();
  // True when an `event,startup` should go out now: every kIntervalMs while in startup, and again
  // after kSilenceMs with nothing from the add-on (it sends time~ every minute).
  bool should_send_startup(uint32_t now_ms);
  bool in_startup() const { return startup_; }

 private:
  static constexpr uint32_t kIntervalMs = 5000;
  static constexpr uint32_t kSilenceMs = 180000;
  bool startup_ = true;
  bool sent_ = false;
  uint32_t last_ms_ = 0;
  uint32_t last_rx_ms_ = 0;
};
