// Copyright (c) 2026 TaskTask LLC
// SPDX-License-Identifier: MIT
#pragma once
// Finding Homespeak on the LAN (mDNS) and reading the certificate a server presents, for pairing and the voice link
// (docs/pairing.md). Call from a network task, never the UI loop: both block for seconds.
#include <cstdint>
#include <string>

#include "core/pairing.h"

// Browses mDNS for _homespeak._tcp (about 3 s). True with the first well-formed advert (core/pairing.h
// parse_advert) that has an IPv4 address and, if want_pin is given (16 or 64 hex), whose pin it matches. Starts the
// mDNS responder on first use.
bool discover_homespeak(HomespeakAdvert* out, const std::string& want_pin = "");

// Connects to addr:port (a literal address) over TLS without checking anything, takes the certificate the server
// presents and closes again; nothing is sent. sha256_hex gets its SHA-256 (64 lower-case hex digits), pem the
// certificate as PEM (to use as the only trust anchor of the real connection). False if it can't connect.
bool fetch_server_certificate(const std::string& addr, uint16_t port, std::string* sha256_hex, std::string* pem);
