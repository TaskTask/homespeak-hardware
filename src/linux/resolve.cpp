// Copyright (c) 2026 TaskTask LLC
// SPDX-License-Identifier: MIT
// board/resolve.h on Linux: the C library's resolver (thread-safe here).
#include "board/resolve.h"

#include <arpa/inet.h>
#include <netdb.h>
#include <netinet/in.h>

bool resolve_host(const std::string& host, std::string* ip) {
  in_addr a{};
  if (inet_pton(AF_INET, host.c_str(), &a) == 1) {
    *ip = host;
    return true;
  }
  addrinfo hints{};
  hints.ai_family = AF_INET;
  hints.ai_socktype = SOCK_STREAM;
  addrinfo* res = nullptr;
  if (getaddrinfo(host.c_str(), nullptr, &hints, &res) != 0 || res == nullptr) return false;
  char buf[INET_ADDRSTRLEN];
  const auto* sin = reinterpret_cast<const sockaddr_in*>(res->ai_addr);
  const bool ok = inet_ntop(AF_INET, &sin->sin_addr, buf, sizeof(buf)) != nullptr;
  freeaddrinfo(res);
  if (ok) *ip = buf;
  return ok;
}
