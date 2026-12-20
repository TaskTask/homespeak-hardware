// Copyright (c) 2026 TaskTask LLC
// SPDX-License-Identifier: MIT
#include "core/outbox.h"

#include <utility>

void Outbox::set_connected(bool c) {
  if (!c) pending_.clear();
  connected_ = c;
}

bool Outbox::send(std::string ev) {
  if (!connected_) return false;
  pending_.push_back(std::move(ev));
  return true;
}

std::vector<std::string> Outbox::drain() {
  std::vector<std::string> out;
  out.swap(pending_);
  return out;
}
