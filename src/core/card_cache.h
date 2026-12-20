// Copyright (c) 2026 TaskTask LLC
// SPDX-License-Identifier: MIT
#pragma once
// The SD card cache's item store (docs/plans/2026-12-18-sd-cache.md). Homespeak sends a plan (the items this screen
// should hold), the screen says which it lacks, and the items arrive in small chunks over the protocol 2 link while
// nothing else is happening. An item is a file named by its id: the first 16 bytes of the SHA-256 of its bytes, in
// hex. It exists only once all its bytes are on the card and their hash matched; until then it is `<id>.tmp`, and
// leftover .tmp files are deleted when the card is attached. Photos are sealed by Homespeak (AES-256-GCM, a key the
// screen holds only in RAM), so the store only ever sees ciphertext; it checks the hash again on every read.
//
// Portable (no Arduino, no SD driver): the board gives it a CacheFs over one folder of the card. Unit tested
// natively against an in-memory folder.
#include <cstddef>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

#include "core/sha256.h"

struct CardId {
  uint8_t b[16] = {0};
  bool operator==(const CardId& o) const;
  bool operator!=(const CardId& o) const { return !(*this == o); }
  std::string hex() const;
  // 32 lowercase hex digits; false for anything else.
  static bool parse(const std::string& s, CardId* out);
  // The id of these bytes: the first half of their SHA-256.
  static CardId of(const uint8_t* p, size_t n);
};

// One folder on the card, as the board sees it. Names are plain file names in that folder.
class CacheFs {
 public:
  virtual ~CacheFs() = default;
  virtual bool list(std::vector<std::pair<std::string, uint32_t>>* out) = 0;  // name, size
  virtual bool append(const std::string& name, const uint8_t* p, size_t n) = 0;  // creates the file if absent
  virtual bool read(const std::string& name, uint8_t* out, size_t n) = 0;        // the first n bytes
  virtual bool rename(const std::string& from, const std::string& to) = 0;
  virtual bool remove(const std::string& name) = 0;
  virtual uint64_t free_bytes() = 0;
};

class CardCache {
 public:
  // What the screen tells Homespeak about its card (cacheState).
  enum Status : uint8_t {
    kReady = 0,
    kNoCard = 1,       // no card, or it does not answer
    kUnsupported = 2,  // a card, but not a filesystem this build mounts (exFAT, NTFS, none)
    kFailed = 3,       // it was working and a read or write failed: detached until the next mount
  };

  static constexpr uint64_t kCapBytes = 1024ull * 1024 * 1024;  // Ryan: 1 GB at most, whatever the card's size
  static constexpr uint64_t kReserveBytes = 64ull * 1024 * 1024;  // left free on the card
  static constexpr uint32_t kMaxItemBytes = 256 * 1024;           // one photo; also the board's read buffer
  static constexpr size_t kMaxPlan = 1000;

  struct Item {
    CardId id;
    uint32_t size = 0;
  };

  // Takes the folder: deletes leftover .tmp files and anything not named like an item, then knows what it holds.
  // False (and detached, kFailed) if the folder cannot be listed.
  bool attach(CacheFs* fs);
  void detach(Status why);
  Status status() const { return status_; }
  bool ready() const { return fs_ != nullptr; }

  // The plan from Homespeak replaces the last one. Items held that are not in it are deleted at once.
  void set_plan(const std::vector<Item>& plan);
  // The plan's items the card lacks, in plan order, as many as fit under the cap and the card's free space.
  std::vector<CardId> lacking();
  // Free space for the cache, in MB, as cacheState reports it.
  uint32_t free_mb();

  // One chunk of item `id` at `offset`. Returns the offset the screen now has for it: the item's size once it is
  // complete and checked; the next byte it wants otherwise (the server resends from there). 0 for an item not in the
  // plan, one whose bytes did not match its id (it starts again), or after a write failed (then detached).
  uint32_t put(const CardId& id, uint32_t offset, const uint8_t* p, size_t n);

  bool has(const CardId& id) const;
  // The whole item into `out` (at least kMaxItemBytes). False if it is not held, does not fit, cannot be read or no
  // longer matches its id (then it is deleted and counts as lacking again).
  bool read(const CardId& id, uint8_t* out, size_t cap, size_t* len);

  size_t held_count() const { return held_.size(); }
  uint64_t held_bytes() const;

 private:
  int find_held(const CardId& id) const;
  const Item* in_plan(const CardId& id) const;
  void drop_tmp();
  void fail();

  CacheFs* fs_ = nullptr;
  Status status_ = kNoCard;
  std::vector<Item> held_;
  std::vector<Item> plan_;
  // The one item being written.
  bool writing_ = false;
  CardId tmp_id_;
  uint32_t tmp_len_ = 0;
  Sha256 tmp_hash_;
};
