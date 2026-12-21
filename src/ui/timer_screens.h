// Copyright (c) 2026 TaskTask LLC
// SPDX-License-Identifier: MIT
#pragma once
// The built-in timer screens on LVGL's top layer: header chips, the timer view and the ringing view
// (ui/timer_screens.cpp, core/timer_views.h). Driven by the voice overlay's render; inert until timer_ui_init().
#include <cstdint>
#include <string>

#include "core/voice_state.h"

using TimerSend = void (*)(const std::string& msg);

void timer_ui_init(VoiceState* state, TimerSend send);
// Each frame (from voice_ui_render): rebuilds what changed, refreshes the times each call.
void timer_ui_render(uint32_t now_ms);
// The room is dark (the light sensor): another device's ring then waits as a chip, and rings draw on black.
void timer_ui_set_dark(bool dark);
// A full view (timers or ringing) is drawn over the page: touches are its.
bool timer_ui_covers();
// What shows should light a dark room: a ring on this screen's own device, or one tapped open.
bool timer_ui_wakes(uint32_t now_ms);
// The header chip band's height in panel px while it holds chips, else 0: the home page keeps its clock below it.
int timer_ui_band_px();
// The ringing view is up.
bool timer_ui_ringing();
// The render tool's taps (tools/render, `@tap`): "chip" <id> (a timer chip, "" for all), "rings" (a ring chip),
// "cancel" <id> (a timer's ×), "minimise", "alert" <id> (an alert's chip), "gotit" <id> or "alert-minimise", as a
// finger would.
void timer_ui_tap(const std::string& what, const std::string& id);
