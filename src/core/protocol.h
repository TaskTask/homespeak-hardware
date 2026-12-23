// Copyright (c) 2026 TaskTask LLC
// SPDX-License-Identifier: MIT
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

// What the firmware tells the add-on about itself in its startup event (see ev_startup).
struct DeviceInfo {
  std::string firmware;  // firmware version (git describe)
  int width = 0;         // panel pixels
  int height = 0;
  std::string board;      // core/screen.h kBoardName: the board, which fixes the fonts (800x480 is two boards)
  bool card_data = true;  // draws cardData pages
  bool touch = true;
  bool lux = false;   // a light sensor sets the backlight (dimmode levels are a ceiling)
  bool voice = false;  // the voice overlay is configured
  bool doorbell = true;  // draws cardDoorbell and decodes its JPEG frames (cmnd/<panel>/Image)
  bool p2 = false;       // speaks protocol 2 on the voice link (core/p2.h): needs the voice link configured
  bool photo = true;     // draws the photo page (protocol 2 type 8) and its frames; said in hello only
  bool cache = false;    // has the SD card cache (core/card_cache.h), card or not; said in hello only
  // Said in the protocol 2 hello only, so Homespeak shows only what the screen can do (its D124):
  bool swipe = true;          // a nav tap that was a swipe says so (value swipe_next / swipe_prev, its D118)
  bool backlight_pwm = true;  // the backlight dims (board/backlight.h kBacklightDims); else it is on or off
  bool ota = true;            // takes fw.offer: updates from Homespeak (board/ota.h)
  std::string reset;     // why the board last restarted (poweron, brownout, panic, task_wdt, ...); empty: unknown
};

// event,startup,55,eu,device=nightstand-screen,fw=<version>,screen=<w>x<h>,board=<board>[,reset=<reason>],caps=cardData+touch+doorbell[+lux][+voice][+p2]
// The first fields stay those of an EU NSPanel with display version 55, the protocol level this firmware
// speaks, so an add-on that does not read the rest treats it as one. The key=value fields tell a newer add-on
// (rgregg/nspanel-lovelace-ui, model custom) that this is not a Nextion: no TFT updates, no Tasmota rules.
std::string ev_startup(const DeviceInfo& info);
std::string ev_button(std::string_view entity, std::string_view action, std::string_view value = {});
std::string ev_open_detail(std::string_view page, std::string_view iid);
std::string ev_sleep_reached(std::string_view page);
// Asks the add-on to send the current card again; it also ends its detail (popup) updates.
std::string ev_render_current_page();
// The doorbell page drew camera frame `seq` (core/doorbell.h); the add-on sends the next one only after this,
// so frames never queue up behind a slow decode or a slow link.
std::string ev_frame_ack(uint32_t seq);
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
