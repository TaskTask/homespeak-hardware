// Copyright (c) 2026 TaskTask LLC
// SPDX-License-Identifier: MIT
#pragma once
// The built-in timer screens on LVGL's top layer: header chips, the timer view and the ringing view
// (ui/timer_screens.cpp, core/timer_views.h). Driven by the voice overlay's render; inert until timer_ui_init().
#include <cstdint>
#include <string>

#include "core/voice_state.h"
#include <lvgl.h>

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
// The next alarm within 12 hours as a small row (alarm icon and "6:30 AM") for the clock and the photos (#94):
// alarm_row makes it (hidden with no alarm), alarm_row_update refreshes it; the timer screens refresh the rows
// themselves when the alarms change.
lv_obj_t* timer_ui_alarm_row(lv_obj_t* parent, int px, lv_color_t color);
void timer_ui_alarm_row_update(lv_obj_t* row);
// The ringing view is up.
bool timer_ui_ringing();
// The render tool's taps (tools/render, `@tap`): "chip" <id> (a timer chip, "" for all), "rings" (a ring chip),
// "cancel" <id> (a timer's ×), "minimise", "alert" <id> (an alert's chip), "gotit" <id> or "alert-minimise", as a
// finger would.
void timer_ui_tap(const std::string& what, const std::string& id);
