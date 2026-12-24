// Copyright (c) 2026 TaskTask LLC
// SPDX-License-Identifier: MIT
#pragma once
// The Linux app's small platform layer (the Raspberry Pi screen, docs/linux.md): a millisecond clock, random numbers,
// log lines, and where its state lives. Logs go to stderr, one line each, which journald keeps.
#include <cstdint>
#include <string>

// Milliseconds since the app started (CLOCK_MONOTONIC), wrapping like the boards' millis().
uint32_t millis();
uint32_t random32();
// printf-style log line (a newline is added if missing).
void logf(const char* fmt, ...) __attribute__((format(printf, 1, 2)));

// The state folder (/var/lib/homespeak-screen, or $HOMESPEAK_SCREEN_STATE): the pairing, the photo cache, the update
// state. Created 0700 on first use.
const std::string& state_dir();
std::string state_path(const std::string& name);
// Writes a file atomically (a temporary beside it, fsync, rename) with the given mode. False on any failure.
bool write_file_atomic(const std::string& path, const std::string& data, unsigned mode = 0600);
bool read_file(const std::string& path, std::string* out, size_t max_bytes = 1 << 20);
