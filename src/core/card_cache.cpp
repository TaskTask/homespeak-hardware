// Copyright (c) 2026 TaskTask LLC
// SPDX-License-Identifier: MIT
#include "core/card_cache.h"

#include <cstring>

namespace {

constexpr const char* kTmp = ".tmp";

std::string tmp_name(const CardId& id) { return id.hex() + kTmp; }

}  // namespace

bool CardId::operator==(const CardId& o) const { return std::memcmp(b, o.b, sizeof(b)) == 0; }

std::string CardId::hex() const {
  static constexpr char kHex[] = "0123456789abcdef";
  std::string s(32, '0');
  for (int i = 0; i < 16; ++i) {
    s[2 * i] = kHex[b[i] >> 4];
    s[2 * i + 1] = kHex[b[i] & 15];
  }
  return s;
}

bool CardId::parse(const std::string& s, CardId* out) {
  if (s.size() != 32) return false;
  const auto nib = [](char c) -> int {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    return -1;
  };
  for (int i = 0; i < 16; ++i) {
    const int hi = nib(s[2 * i]), lo = nib(s[2 * i + 1]);
    if (hi < 0 || lo < 0) return false;
    out->b[i] = static_cast<uint8_t>(hi << 4 | lo);
  }
  return true;
}

CardId CardId::of(const uint8_t* p, size_t n) {
  Sha256 h;
  h.update(p, n);
  uint8_t d[32];
  h.finish(d);
  CardId id;
  std::memcpy(id.b, d, 16);
  return id;
}

bool CardCache::attach(CacheFs* fs) {
  fs_ = fs;
  held_.clear();
  writing_ = false;
  std::vector<std::pair<std::string, uint32_t>> files;
  if (fs_ == nullptr || !fs_->list(&files)) {
    fs_ = nullptr;
    status_ = kFailed;
    return false;
  }
  for (const auto& f : files) {
    CardId id;
    if (CardId::parse(f.first, &id) && f.second > 0 && f.second <= kMaxItemBytes) {
      held_.push_back(Item{id, f.second});
    } else {
      fs_->remove(f.first);  // a leftover .tmp, or something that is not ours to keep in this folder
    }
  }
  status_ = kReady;
  return true;
}

void CardCache::detach(Status why) {
  fs_ = nullptr;
  status_ = why;
  held_.clear();
  writing_ = false;
}

void CardCache::fail() { detach(kFailed); }

int CardCache::find_held(const CardId& id) const {
  for (size_t i = 0; i < held_.size(); ++i) {
    if (held_[i].id == id) return static_cast<int>(i);
  }
  return -1;
}

const CardCache::Item* CardCache::in_plan(const CardId& id) const {
  for (const auto& it : plan_) {
    if (it.id == id) return &it;
  }
  return nullptr;
}

bool CardCache::has(const CardId& id) const { return find_held(id) >= 0; }

uint64_t CardCache::held_bytes() const {
  uint64_t n = 0;
  for (const auto& it : held_) n += it.size;
  return n;
}

void CardCache::drop_tmp() {
  if (writing_ && fs_ != nullptr) fs_->remove(tmp_name(tmp_id_));
  writing_ = false;
  tmp_len_ = 0;
}

void CardCache::set_plan(const std::vector<Item>& plan) {
  plan_.clear();
  for (const auto& it : plan) {
    if (plan_.size() >= kMaxPlan) break;
    if (it.size == 0 || it.size > kMaxItemBytes) continue;
    plan_.push_back(it);
  }
  if (fs_ == nullptr) return;
  if (writing_ && in_plan(tmp_id_) == nullptr) drop_tmp();
  for (size_t i = held_.size(); i-- > 0;) {
    if (in_plan(held_[i].id) != nullptr) continue;
    if (!fs_->remove(held_[i].id.hex())) {
      fail();
      return;
    }
    held_.erase(held_.begin() + static_cast<long>(i));
  }
}

uint32_t CardCache::free_mb() {
  if (fs_ == nullptr) return 0;
  const uint64_t held = held_bytes();
  uint64_t room = held < kCapBytes ? kCapBytes - held : 0;
  const uint64_t card = fs_->free_bytes();
  const uint64_t card_room = card > kReserveBytes ? card - kReserveBytes : 0;
  if (card_room < room) room = card_room;
  return static_cast<uint32_t>(room >> 20);
}

std::vector<CardId> CardCache::lacking() {
  std::vector<CardId> out;
  if (fs_ == nullptr) return out;
  uint64_t room = static_cast<uint64_t>(free_mb()) << 20;
  for (const auto& it : plan_) {
    if (has(it.id)) continue;
    if (it.size > room) break;
    room -= it.size;
    out.push_back(it.id);
  }
  return out;
}

uint32_t CardCache::put(const CardId& id, uint32_t offset, const uint8_t* p, size_t n) {
  if (fs_ == nullptr) return 0;
  const int h = find_held(id);
  if (h >= 0) return held_[static_cast<size_t>(h)].size;
  const Item* want = in_plan(id);
  if (want == nullptr) return 0;
  if (!writing_ || tmp_id_ != id) {
    drop_tmp();
    if (offset != 0) return 0;  // a chunk of an item not started here (or after a reboot): from the start
    fs_->remove(tmp_name(id));  // left from an earlier try
    writing_ = true;
    tmp_id_ = id;
    tmp_len_ = 0;
    tmp_hash_.reset();
  }
  if (offset != tmp_len_) return tmp_len_;  // a repeat or a gap: the server resends from what is here
  if (n == 0 || tmp_len_ + n > want->size) {
    drop_tmp();
    return 0;
  }
  if (!fs_->append(tmp_name(id), p, n)) {
    fail();
    return 0;
  }
  tmp_hash_.update(p, n);
  tmp_len_ += static_cast<uint32_t>(n);
  if (tmp_len_ < want->size) return tmp_len_;
  uint8_t d[32];
  tmp_hash_.finish(d);
  if (std::memcmp(d, id.b, 16) != 0) {
    drop_tmp();  // not the bytes it was named for: from the start
    return 0;
  }
  writing_ = false;
  if (!fs_->rename(tmp_name(id), id.hex())) {
    fail();
    return 0;
  }
  held_.push_back(Item{id, want->size});
  return want->size;
}

bool CardCache::read(const CardId& id, uint8_t* out, size_t cap, size_t* len) {
  if (fs_ == nullptr) return false;
  const int h = find_held(id);
  if (h < 0) return false;
  const uint32_t size = held_[static_cast<size_t>(h)].size;
  if (size > cap) return false;
  if (!fs_->read(id.hex(), out, size)) {
    fail();
    return false;
  }
  if (CardId::of(out, size) != id) {
    fs_->remove(id.hex());  // changed on the card: fetched again
    held_.erase(held_.begin() + h);
    return false;
  }
  *len = size;
  return true;
}
