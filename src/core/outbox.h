// Copyright (c) 2026 TaskTask LLC
// SPDX-License-Identifier: MIT
#pragma once
#include <string>
#include <vector>

// Events from taps. While MQTT is down they are dropped, never queued, so stale
// toggles cannot fire on reconnect.
class Outbox {
 public:
  void set_connected(bool c);
  bool connected() const { return connected_; }
  bool send(std::string ev);
  std::vector<std::string> drain();

 private:
  bool connected_ = false;
  std::vector<std::string> pending_;
};
