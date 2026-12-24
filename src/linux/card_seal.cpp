// Copyright (c) 2026 TaskTask LLC
// SPDX-License-Identifier: MIT
// board/card_seal.h on Linux: the same "NSC1" AES-256-GCM layout, opened with OpenSSL.
#include "board/card_seal.h"

#include <openssl/evp.h>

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
  std::memmove(buf, buf + kHead, n);
  EVP_CIPHER_CTX* ctx = EVP_CIPHER_CTX_new();
  if (ctx == nullptr) return false;
  int outl = 0, fin = 0;
  bool ok = EVP_DecryptInit_ex(ctx, EVP_aes_256_gcm(), nullptr, nullptr, nullptr) == 1 &&
            EVP_CIPHER_CTX_ctrl(ctx, EVP_CTRL_GCM_SET_IVLEN, kNonce, nullptr) == 1 &&
            EVP_DecryptInit_ex(ctx, nullptr, nullptr, key, nonce) == 1 &&
            EVP_DecryptUpdate(ctx, nullptr, &outl, kMagic, sizeof(kMagic)) == 1 &&
            EVP_DecryptUpdate(ctx, buf, &outl, buf, static_cast<int>(n)) == 1 &&
            EVP_CIPHER_CTX_ctrl(ctx, EVP_CTRL_GCM_SET_TAG, kTag, tag) == 1 &&
            EVP_DecryptFinal_ex(ctx, buf + outl, &fin) == 1;
  EVP_CIPHER_CTX_free(ctx);
  if (ok) *out_len = n;
  return ok;
}
