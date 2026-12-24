// Copyright (c) 2026 TaskTask LLC
// SPDX-License-Identifier: MIT
#pragma once
// The photo cache's folder (core/card_cache.h CacheFs) on the Pi's own disk: <state>/cache, 0700. What the boards
// keep on an SD card. Items stay sealed (board/card_seal.h), so a copy of the disk shows no photos.
#include <string>

#include "core/card_cache.h"

class DirCacheFs : public CacheFs {
 public:
  explicit DirCacheFs(std::string dir);
  bool ok() const { return ok_; }
  bool list(std::vector<std::pair<std::string, uint32_t>>* out) override;
  bool append(const std::string& name, const uint8_t* p, size_t n) override;
  bool read(const std::string& name, uint8_t* out, size_t n) override;
  bool rename(const std::string& from, const std::string& to) override;
  bool remove(const std::string& name) override;
  uint64_t free_bytes() override;

 private:
  std::string path(const std::string& name) const { return dir_ + "/" + name; }
  std::string dir_;
  bool ok_ = false;
};
