// Copyright (c) 2026 TaskTask LLC
// SPDX-License-Identifier: MIT
#pragma once
#include <cstddef>
#include <cstdint>
#include <string_view>

// The add-on sends MDI icons as private-use characters starting at U+E000 (icon
// index 0); the MDI webfont puts the same icon at U+F0001 + index.
uint32_t icon_to_mdi(uint32_t nspanel_cp);

// Decodes the UTF-8 code point at s[i] and advances i. False at the end or on a
// malformed sequence.
bool utf8_next(std::string_view s, size_t& i, uint32_t& cp);
