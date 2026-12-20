// Copyright (c) 2026 TaskTask LLC
// SPDX-License-Identifier: MIT
#pragma once
#include "core/panel_config.h"

// NVS-backed PanelConfig. config_load returns false when nothing valid is stored. A damaged pairing (a field missing
// or malformed) loads as not paired, so the screen pairs again.
bool config_load(PanelConfig& c);
void config_save(const PanelConfig& c);  // the paired server too
// Only the paired server (core/pairing.h): written after pair.ok, and cleared (an empty PairedServer) by "Pair again".
void config_save_paired(const PairedServer& p);
void config_wipe();
