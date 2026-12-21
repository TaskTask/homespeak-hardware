// Copyright (c) 2026 TaskTask LLC
// SPDX-License-Identifier: MIT
#pragma once
// The voice overlay (nightstand-voice): drawn on LVGL's top layer above whatever add-on page is
// showing, from a VoiceState. The add-on doesn't know it exists. Inert until voice_ui_init().
#include <cstdint>
#include <string>

#include "core/voice_state.h"

using VoiceSend = void (*)(const std::string& msg);

// mute_tile: the home tile beside the clock is a Mute button for the satellite (mute.set) instead of the
// sleep sound (panel setting "Voice tile beside the clock").
void voice_ui_init(VoiceState* state, VoiceSend send, bool mute_tile = false);
// Call from the main loop while the panel isn't blanked. Cheap when nothing changed.
void voice_ui_render(uint32_t now_ms);
// Whether the turn overlay is up (the backlight keeps the panel at its readable floor meanwhile).
bool voice_ui_wants_screen(uint32_t now_ms);
// Whether a long reply (instructions) is held on the screen: the backlight treats the panel as in use
// (the awake level under the light sensor; the readable floor in a dark room, never off), and touches go
// to it even over the screensaver.
bool voice_ui_holds_screen(uint32_t now_ms);
// Whether the overlay or the sounds popup is drawn over the page: a touch is theirs, not the page's
// (on the screensaver it doesn't leave the screensaver).
bool voice_ui_covers_screen();
// The room is dark (the light sensor's rule): a ring from another device then waits as a chip.
void voice_ui_set_dark(bool dark);
