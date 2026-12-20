// Copyright (c) 2026 TaskTask LLC
// SPDX-License-Identifier: MIT
#pragma once
#include <string_view>

// CSRF guard for POST handlers. header is the request's Origin (or, if absent,
// Referer). An absent header is allowed; otherwise its host[:port] must be the
// request's Host header or the device's own IP.
bool origin_allowed(std::string_view header, std::string_view host_header, std::string_view device_ip);
