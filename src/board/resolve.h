// Copyright (c) 2026 TaskTask LLC
// SPDX-License-Identifier: MIT
#pragma once

#include <string>

// A host name or literal address resolved to a literal IPv4 address ("10.0.1.175"), for connecting from our own
// tasks (net, voice) without Arduino's Network.hostByName().
//
// Why: hostByName() (arduino-esp32 3.x NetworkManager.cpp), on its first lookup of a name after the board's IP state
// changes, calls lwIP's dns_clear_cache() from the calling task without the TCPIP core lock. dns_clear_cache() runs
// the callbacks of pending lookups, among them SNTP's (pool.ntp.org, looked up as Wi-Fi comes up), which then
// sends from our task: sntp_request -> dns_enqueue / udp_new, racing the tcpip thread. With lwIP's thread-safety
// check on that is an assert ("Required to lock TCPIP core functionality!"); without it, corrupted lwIP state and
// a LoadProhibited in an IDF task (voice_dev, e84f0e4, 2026-12-14: a reset every 2 s, right after Wi-Fi came up).
// NetworkClient::connect(host) and NetworkClientSecure::connect(host) call hostByName() for anything that isn't a
// literal address, so we hand them literal addresses only.
//
// lwip_getaddrinfo() is lwIP's thread-safe resolver (netconn API, under the core lock) and never clears the cache.
// Returns false if the name doesn't resolve (yet).
bool resolve_host(const std::string& host, std::string* ip);
