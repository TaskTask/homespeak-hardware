// Copyright (c) 2026 TaskTask LLC
// SPDX-License-Identifier: MIT
#include "board/resolve.h"

#include <IPAddress.h>
#include <lwip/netdb.h>

bool resolve_host(const std::string& host, std::string* ip) {
  IPAddress literal;
  if (literal.fromString(host.c_str())) {  // already an address: no lookup
    *ip = host;
    return true;
  }
  struct addrinfo hints = {};
  hints.ai_family = AF_INET;
  hints.ai_socktype = SOCK_STREAM;
  struct addrinfo* res = nullptr;
  if (lwip_getaddrinfo(host.c_str(), nullptr, &hints, &res) != 0 || res == nullptr) return false;
  const auto* in = reinterpret_cast<const struct sockaddr_in*>(res->ai_addr);
  char buf[16];
  const bool ok = inet_ntoa_r(in->sin_addr, buf, sizeof(buf)) != nullptr;
  lwip_freeaddrinfo(res);
  if (ok) *ip = buf;
  return ok;
}
