// Copyright (c) 2026 TaskTask LLC
// SPDX-License-Identifier: MIT
#pragma once
// This screen's device ID: "nightstand-" and the last three bytes of its Wi-Fi MAC, "nightstand-d1b804"
// (core/pairing.h device_id_from_mac). It comes from the hardware only: nothing sets it and nothing stores it, so a
// factory reset leaves it as it was. It is the screen's Wi-Fi and mDNS host name, its MQTT client id, its hardware id
// when pairing and the name it connects to Homespeak as (/v1/screen?name=). Friendly names ("bedroom") are labels on
// Homespeak's Devices page, not settings on the screen.
#include <string>

const std::string& device_id();
