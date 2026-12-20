// Copyright (c) 2026 TaskTask LLC
// SPDX-License-Identifier: MIT
#include "board/card_seal.h"

#include <mbedtls/gcm.h>

#include <cstring>

namespace {
constexpr uint8_t kMagic[4] = {'N', 'S', 'C', '1'};
constexpr size_t kNonce = 12, kTag = 16, kHead = sizeof(kMagic) + kNonce;
}  // namespace

bool card_open(const uint8_t key[32], uint8_t* buf, size_t len, size_t* out_len) {
  if (len < kHead + kTag || std::memcmp(buf, kMagic, sizeof(kMagic)) != 0) return false;
  uint8_t nonce[kNonce], tag[kTag];
  std::memcpy(nonce, buf + sizeof(kMagic), kNonce);
  const size_t n = len - kHead - kTag;
  std::memcpy(tag, buf + kHead + n, kTag);
  std::memmove(buf, buf + kHead, n);  // in place, from the start: input and output the same buffer
  mbedtls_gcm_context gcm;
  mbedtls_gcm_init(&gcm);
  bool ok = mbedtls_gcm_setkey(&gcm, MBEDTLS_CIPHER_ID_AES, key, 256) == 0 &&
            mbedtls_gcm_auth_decrypt(&gcm, n, nonce, kNonce, kMagic, sizeof(kMagic), tag, kTag, buf, buf) == 0;
  mbedtls_gcm_free(&gcm);
  if (ok) *out_len = n;
  return ok;
}
