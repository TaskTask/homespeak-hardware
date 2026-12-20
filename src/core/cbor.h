// Copyright (c) 2026 TaskTask LLC
// SPDX-License-Identifier: MIT
#pragma once
// The CBOR subset protocol 2 speaks (RFC 8949; docs/protocol-2.md, 3.3): unsigned and negative integers, byte
// strings, text strings and arrays, with definite lengths only. No maps, tags, floats, simple values or
// indefinite lengths: a message that has any is rejected whole.
//
// The reader works in place: strings are views into the caller's buffer, and it allocates nothing. Call
// cbor::validate() on a whole message before reading any of it, so a truncated or malformed message is refused
// before anything is applied. The writer appends to a std::string (the screen's messages are a few bytes).
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

namespace cbor {

enum class Type : uint8_t { UInt, NegInt, Bytes, Text, Array, Invalid };

struct Item {
  Type type = Type::Invalid;
  // UInt: the value. NegInt: n, for the value -1 - n. Bytes, Text: the length. Array: the element count.
  uint64_t val = 0;
  const uint8_t* data = nullptr;  // Bytes, Text: the content, inside the reader's buffer
};

// Nesting deeper than this is refused (protocol 2 uses four levels at most).
inline constexpr int kMaxDepth = 8;

// True when [p, p + n) is exactly one well-formed item of the subset, nested at most kMaxDepth deep. Trailing
// bytes after it make the message invalid too.
bool validate(const uint8_t* p, size_t n);

class Reader {
 public:
  Reader(const uint8_t* p, size_t n) : p_(p), end_(p + n) {}
  // Reads the next item's head. Bytes and Text are consumed with their content (data points at it); an Array is
  // only its head, and its elements follow. False at the end of the buffer or on anything outside the subset.
  bool next(Item* out);
  // Skips the next item whole, an array with all its elements.
  bool skip();
  bool at_end() const { return p_ >= end_; }
  const uint8_t* pos() const { return p_; }

  // Typed reads: false (and the reader stays usable only to give up) when the next item is not that type or
  // does not fit. Integers that do not fit the result type are refused.
  bool read_uint(uint32_t* out);
  bool read_int(int32_t* out);  // UInt or NegInt
  bool read_text(std::string_view* out);
  bool read_bytes(const uint8_t** data, size_t* len);
  bool read_array(uint32_t* count);

 private:
  const uint8_t* p_;
  const uint8_t* end_;
};

// Appends the encoding of each value to `out`: the shortest head, as RFC 8949 "preferred serialization" asks.
class Writer {
 public:
  explicit Writer(std::string* out) : out_(out) {}
  void uint(uint64_t v) { head(0, v); }
  void integer(int64_t v) { v >= 0 ? head(0, static_cast<uint64_t>(v)) : head(1, static_cast<uint64_t>(-1 - v)); }
  void text(std::string_view s);
  void bytes(const uint8_t* p, size_t n);
  void array(size_t n) { head(4, n); }

 private:
  void head(uint8_t major, uint64_t v);
  std::string* out_;
};

// 32-bit FNV-1a, the layout hash.
uint32_t fnv1a(const uint8_t* p, size_t n, uint32_t h = 2166136261u);

}  // namespace cbor
