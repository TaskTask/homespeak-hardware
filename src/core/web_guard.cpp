// Copyright (c) 2026 TaskTask LLC
// SPDX-License-Identifier: MIT
#include "core/web_guard.h"

#include <cctype>
#include <string>

namespace {
std::string lower(std::string_view s) {
  std::string out(s);
  for (char& c : out) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
  return out;
}
}  // namespace

bool origin_allowed(std::string_view header, std::string_view host_header, std::string_view device_ip) {
  if (header.empty()) return true;
  const size_t scheme = header.find("://");
  if (scheme == std::string_view::npos) return false;  // includes "null"
  std::string_view rest = header.substr(scheme + 3);
  const size_t end = rest.find_first_of("/?#");
  const std::string authority = lower(rest.substr(0, end));
  if (authority.empty()) return false;
  if (!host_header.empty() && authority == lower(host_header)) return true;
  if (!device_ip.empty() && (authority == lower(device_ip) || authority == lower(device_ip) + ":80")) return true;
  return false;
}
