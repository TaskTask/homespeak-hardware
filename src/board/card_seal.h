// Copyright (c) 2026 TaskTask LLC
// SPDX-License-Identifier: MIT
#pragma once
// Opens a photo Homespeak sealed for this screen's card (docs/plans/2026-12-18-sd-cache.md, section 5): AES-256-GCM
// with the key Homespeak sends on each link up (cacheKey, RAM only). The layout, written by Homespeak's
// photos/seal.py:
//
//   "NSC1" | nonce (12 bytes) | ciphertext | tag (16 bytes)      additional data: "NSC1"
//
// The S3's AES hardware does the work (mbedTLS): a few ms for a 100 KB photo.
#include <cstddef>
#include <cstdint>

// Decrypts in place: on success the JPEG is at buf[0, *out_len). False (buf garbled) for a wrong key, a damaged
// item or anything not in that layout.
bool card_open(const uint8_t key[32], uint8_t* buf, size_t len, size_t* out_len);
