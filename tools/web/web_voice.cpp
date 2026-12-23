// Copyright (c) 2026 TaskTask LLC
// SPDX-License-Identifier: MIT
// The browser preview has no voice link (core/voice_state.cpp, which needs ArduinoJson, isn't built for it), so it
// has no server clock: the timer views it draws ask for one and get "none yet", as on a screen before its welcome.
#include "core/voice_state.h"

double VoiceState::server_now(uint32_t) const { return 0; }
