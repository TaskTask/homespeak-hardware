// Copyright (c) 2026 TaskTask LLC
// SPDX-License-Identifier: MIT
#pragma once
#include <string>

// The last non-off HVAC mode seen per climate entity, kept in NVS so On resumes it after a reboot.
std::string mode_store_get(const std::string& entity);
// Writes only when the value changes.
void mode_store_put(const std::string& entity, const std::string& mode);
