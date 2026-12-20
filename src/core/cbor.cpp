// Copyright (c) 2026 TaskTask LLC
// SPDX-License-Identifier: MIT
#include "core/cbor.h"

namespace cbor {

namespace {

// Reads one head: major type and argument. Returns the bytes it takes, 0 if it is outside the subset or does not
// fit in [p, end).
size_t read_head(const uint8_t* p, const uint8_t* end, uint8_t* major, uint64_t* arg) {
  if (p >= end) return 0;
  const uint8_t ib = *p;
  *major = ib >> 5;
  if (*major > 4) return 0;  // maps, tags, floats and simple values are not in the subset
  const uint8_t ai = ib & 0x1F;
  if (ai < 24) {
    *arg = ai;
    return 1;
  }
  if (ai > 27) return 0;  // 28-30 reserved, 31 indefinite length
  const size_t n = size_t{1} << (ai - 24);
  if (static_cast<size_t>(end - p) < 1 + n) return 0;
  uint64_t v = 0;
  for (size_t i = 1; i <= n; ++i) v = (v << 8) | p[i];
  *arg = v;
  return 1 + n;
}

}  // namespace

bool validate(const uint8_t* p, size_t n) {
  if (p == nullptr || n == 0) return false;
  const uint8_t* end = p + n;
  // remaining[d]: elements still to read in the array open at depth d. Depth 0 is the top: one item.
  uint64_t remaining[kMaxDepth + 1];
  int depth = 0;
  remaining[0] = 1;
  while (true) {
    while (depth > 0 && remaining[depth] == 0) --depth;
    if (remaining[depth] == 0) break;  // the top item is complete
    --remaining[depth];
    uint8_t major;
    uint64_t arg;
    const size_t h = read_head(p, end, &major, &arg);
    if (h == 0) return false;
    p += h;
    if (major == 2 || major == 3) {
      if (arg > static_cast<uint64_t>(end - p)) return false;
      p += arg;
    } else if (major == 4) {
      // Each element takes at least one byte: a count past the end is refused before it can loop for long.
      if (arg > static_cast<uint64_t>(end - p)) return false;
      if (arg > 0) {
        if (depth == kMaxDepth) return false;
        remaining[++depth] = arg;
      }
    }
  }
  return p == end;
}

bool Reader::next(Item* out) {
  uint8_t major;
  uint64_t arg;
  const size_t h = read_head(p_, end_, &major, &arg);
  if (h == 0) return false;
  out->data = nullptr;
  out->val = arg;
  switch (major) {
    case 0:
      out->type = Type::UInt;
      break;
    case 1:
      out->type = Type::NegInt;
      break;
    case 2:
    case 3:
      if (arg > static_cast<uint64_t>(end_ - p_ - h)) return false;
      out->type = major == 2 ? Type::Bytes : Type::Text;
      out->data = p_ + h;
      p_ += arg;
      break;
    default:
      out->type = Type::Array;
      break;
  }
  p_ += h;
  return true;
}

bool Reader::skip() {
  uint64_t pending = 1;
  int guard = 0;
  while (pending > 0) {
    Item it;
    if (!next(&it)) return false;
    --pending;
    if (it.type == Type::Array) {
      if (it.val > static_cast<uint64_t>(end_ - p_)) return false;
      pending += it.val;
    }
    if (++guard > 65536) return false;
  }
  return true;
}

bool Reader::read_uint(uint32_t* out) {
  const uint8_t* save = p_;
  Item it;
  if (!next(&it) || it.type != Type::UInt || it.val > 0xFFFFFFFFu) {
    p_ = save;
    return false;
  }
  *out = static_cast<uint32_t>(it.val);
  return true;
}

bool Reader::read_int(int32_t* out) {
  const uint8_t* save = p_;
  Item it;
  if (!next(&it) || (it.type != Type::UInt && it.type != Type::NegInt) || it.val > 0x7FFFFFFFu) {
    p_ = save;
    return false;
  }
  *out = it.type == Type::UInt ? static_cast<int32_t>(it.val) : -1 - static_cast<int32_t>(it.val);
  return true;
}

bool Reader::read_text(std::string_view* out) {
  const uint8_t* save = p_;
  Item it;
  if (!next(&it) || it.type != Type::Text) {
    p_ = save;
    return false;
  }
  *out = std::string_view(reinterpret_cast<const char*>(it.data), static_cast<size_t>(it.val));
  return true;
}

bool Reader::read_bytes(const uint8_t** data, size_t* len) {
  const uint8_t* save = p_;
  Item it;
  if (!next(&it) || it.type != Type::Bytes) {
    p_ = save;
    return false;
  }
  *data = it.data;
  *len = static_cast<size_t>(it.val);
  return true;
}

bool Reader::read_array(uint32_t* count) {
  const uint8_t* save = p_;
  Item it;
  if (!next(&it) || it.type != Type::Array || it.val > 0xFFFFu) {
    p_ = save;
    return false;
  }
  *count = static_cast<uint32_t>(it.val);
  return true;
}

void Writer::head(uint8_t major, uint64_t v) {
  const uint8_t m = static_cast<uint8_t>(major << 5);
  if (v < 24) {
    out_->push_back(static_cast<char>(m | v));
    return;
  }
  int n = v <= 0xFF ? 1 : (v <= 0xFFFF ? 2 : (v <= 0xFFFFFFFFu ? 4 : 8));
  out_->push_back(static_cast<char>(m | (n == 1 ? 24 : n == 2 ? 25 : n == 4 ? 26 : 27)));
  for (int i = n - 1; i >= 0; --i) out_->push_back(static_cast<char>((v >> (8 * i)) & 0xFF));
}

void Writer::text(std::string_view s) {
  head(3, s.size());
  out_->append(s.data(), s.size());
}

void Writer::bytes(const uint8_t* p, size_t n) {
  head(2, n);
  out_->append(reinterpret_cast<const char*>(p), n);
}

uint32_t fnv1a(const uint8_t* p, size_t n, uint32_t h) {
  for (size_t i = 0; i < n; ++i) {
    h ^= p[i];
    h *= 16777619u;
  }
  return h;
}

}  // namespace cbor
