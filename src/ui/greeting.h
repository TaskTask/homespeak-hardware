// Copyright (c) 2026 TaskTask LLC
// SPDX-License-Identifier: MIT
#pragma once
// The greeting card (core/greeting.h decides when): "Good morning" and an optional small line, low over the page
// on LVGL's top layer, under every takeover (a ring, an alert, the voice overlay), and never taking a touch.
#include <cstdint>
#include <string>

// Shows it now (replacing one already up) until now_ms + shown_ms.
void greeting_ui_show(const std::string& title, const std::string& line, uint32_t now_ms, uint32_t shown_ms);
// Each pass: takes it down once its time is up.
void greeting_ui_render(uint32_t now_ms);
// Takes it down now (a takeover came up).
void greeting_ui_hide();
bool greeting_ui_shown();
