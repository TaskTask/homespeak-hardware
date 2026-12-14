#pragma once
// LVGL pages drawn from PanelState. Taps become add-on events through `send`.
#include <cstddef>
#include <cstdint>
#include <string>

#include "core/page_model.h"

using UiSend = void (*)(const std::string& ev);

void ui_init(PanelState* state, UiSend send);
// Call from the main loop. Rebuilds the page when the state changed. A change to the
// same page waits while a finger is down, so a drag is not cut off.
void ui_render(uint32_t now_ms);
// Same, but brings the page up to date even while a finger is down: for waking from the dark
// blank, where the waking touch is swallowed and no drag can be in progress.
void ui_render_now(uint32_t now_ms);
void ui_set_offline(bool offline);
// Shown on the startup page while the add-on has not answered.
void ui_set_status_line(const std::string& text);
// A doorbell camera frame (a baseline JPEG, core/doorbell.h) for the doorbell page: decoded and shown if
// that page is up. True when it was drawn (the panel then acks it, so the add-on sends the next).
bool ui_doorbell_frame(const uint8_t* jpeg, size_t len);
// For the touch filter (core/interaction.h PressFilter): whether the shown page has a title bar
// (and so the dead band under it), and when the shown screen first appeared (ms, lv_tick).
bool ui_header_shown();
uint32_t ui_screen_shown_ms();
