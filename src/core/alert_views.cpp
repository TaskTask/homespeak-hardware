// Copyright (c) 2026 TaskTask LLC
// SPDX-License-Identifier: MIT
#include "core/alert_views.h"

#include <algorithm>

std::vector<const VoiceNotice*> AlertViews::up(const VoiceState& v, uint32_t now_ms) {
  std::vector<const VoiceNotice*> out;
  const double now = v.server_now(now_ms);
  for (const auto& n : v.notices()) {
    if (n.expires_at > 0 && now > 0 && n.expires_at <= now) continue;  // the server takes it down too
    out.push_back(&n);
  }
  return out;
}

void AlertViews::update(const VoiceState& v, uint32_t now_ms) {
  const auto list = up(v, now_ms);
  auto there = [&](const std::string& id) {
    return std::any_of(list.begin(), list.end(), [&](const VoiceNotice* n) { return n->id == id; });
  };
  seen_.erase(std::remove_if(seen_.begin(), seen_.end(), [&](const Seen& s) { return !there(s.id); }), seen_.end());
  minimised_.erase(std::remove_if(minimised_.begin(), minimised_.end(), [&](const std::string& id) { return !there(id); }),
                   minimised_.end());
  dismissed_.erase(std::remove_if(dismissed_.begin(), dismissed_.end(), [&](const std::string& id) { return !there(id); }),
                   dismissed_.end());
  for (const VoiceNotice* n : list) {
    if (std::none_of(seen_.begin(), seen_.end(), [&](const Seen& s) { return s.id == n->id; })) {
      seen_.push_back(Seen{n->id, now_ms});
    }
  }
  if (!opened_.empty() && (!there(opened_) || now_ms - touch_ms_ >= kOpenMs)) opened_.clear();
}

void AlertViews::open(const std::string& id, uint32_t now_ms) {
  opened_ = id;
  touch_ms_ = now_ms;
  minimised_.erase(std::remove(minimised_.begin(), minimised_.end(), id), minimised_.end());
}

void AlertViews::minimise() {
  if (!opened_.empty()) minimised_.push_back(opened_);
  opened_.clear();
  for (const Seen& s : seen_) {
    if (!is_minimised(s.id)) minimised_.push_back(s.id);  // whatever was up full screen goes into its chip
  }
}

bool AlertViews::is_minimised(const std::string& id) const {
  return std::find(minimised_.begin(), minimised_.end(), id) != minimised_.end();
}

const VoiceNotice* AlertViews::urgent(const VoiceState& v, uint32_t now_ms) const {
  for (const VoiceNotice* n : up(v, now_ms)) {
    if (n->urgent()) return n;
  }
  return nullptr;
}

const VoiceNotice* AlertViews::shown(const VoiceState& v, uint32_t now_ms, bool dark) const {
  const auto list = up(v, now_ms);
  if (!opened_.empty() && now_ms - touch_ms_ < kOpenMs) {
    for (const VoiceNotice* n : list) {
      if (n->id == opened_) return n;
    }
  }
  if (dark) return nullptr;  // at night a normal alert is a chip only
  for (const VoiceNotice* n : list) {
    if (n->urgent() || n->info() || n->banner() || is_minimised(n->id)) continue;
    const auto it = std::find_if(seen_.begin(), seen_.end(), [&](const Seen& s) { return s.id == n->id; });
    if (it == seen_.end() || now_ms - it->at_ms < kNormalMs) return n;  // not yet seen: it just came
  }
  return nullptr;
}

std::vector<const VoiceNotice*> AlertViews::chips(const VoiceState& v, uint32_t now_ms, const VoiceNotice* full) {
  std::vector<const VoiceNotice*> out;
  for (const VoiceNotice* n : up(v, now_ms)) {
    if (n->banner()) continue;
    if (full == nullptr || n->id != full->id) out.push_back(n);
  }
  return out;
}

const VoiceNotice* AlertViews::banner(const VoiceState& v, uint32_t now_ms) const {
  const VoiceNotice* out = nullptr;
  for (const VoiceNotice* n : up(v, now_ms)) {
    if (!n->banner()) continue;
    if (std::find(dismissed_.begin(), dismissed_.end(), n->id) != dismissed_.end()) continue;
    const uint32_t for_ms = n->show_s > 0 ? static_cast<uint32_t>(n->show_s) * 1000u : kBannerMs;
    const auto it = std::find_if(seen_.begin(), seen_.end(), [&](const Seen& s) { return s.id == n->id; });
    if (it != seen_.end() && now_ms - it->at_ms >= for_ms) continue;
    out = n;  // the newest wins: a newer banner replaces the one showing
  }
  return out;
}

void AlertViews::dismiss(const std::string& id) {
  if (std::find(dismissed_.begin(), dismissed_.end(), id) == dismissed_.end()) dismissed_.push_back(id);
}
