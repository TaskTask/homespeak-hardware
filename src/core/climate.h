// Copyright (c) 2026 TaskTask LLC
// SPDX-License-Identifier: MIT
#pragma once
// What the simplified climate page shows and sends, from the add-on's cardThermo data.
#include <cstdint>
#include <string>
#include <vector>

#include "core/page_model.h"

// The active HVAC mode ("cool", "off", ...), or "" when the add-on marks none active.
std::string thermo_active_mode(const Thermo& t);

// True when the system is off: the off mode is active, or (no mode active) the state says Off.
bool thermo_is_off(const Thermo& t);

// One word for what the system is doing now: "Off" when off, else the add-on's translated
// hvac_action ("Cooling", "Heating", "Idle", ...) or, without one, its state ("Cool").
std::string thermo_status(const Thermo& t);

// The mode On resumes: `remembered` if the entity still offers it and it is not off, else "cool"
// if the entity offers it, else the entity's first non-off mode, else "".
std::string thermo_resume_mode(const std::vector<ThermoMode>& modes, const std::string& remembered);

// A short label for an HVAC mode: heat_cool -> "Heat/Cool", fan_only -> "Fan", else capitalised.
std::string hvac_mode_label(const std::string& mode);

// A stable short NVS key for an entity id (Preferences keys are at most 15 characters).
std::string mode_memory_key(const std::string& entity);
