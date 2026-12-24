// Copyright (c) 2026 TaskTask LLC
// SPDX-License-Identifier: MIT
#pragma once
// Updates from Homespeak on the Pi (docs/linux.md, "Updates"): the boards' fw.offer rules (core/fw_offer.h: the
// manifest's Ed25519 signature against the built-in release key, this board, a build above the last one written),
// downloaded from the link's own origin over TLS pinned to Homespeak's certificate, with the screen's own token.
// The image is the program itself, one file (the fonts are inside it). It goes to
// <root>/releases/<build>/homespeak-screen, is checked (size, sha256, board marker), and `current` is pointed at it;
// then the app exits and systemd starts the new one.
//
// On trial: the new release must be healthy for 60 s (the link up and a page drawn) to be confirmed. Until then
// <state>/trial names it, and the unit's ExecStartPre guard (deploy/linux/homespeak-screen-guard) counts its starts:
// a third start unconfirmed points `current` back at the release before it, and says so (fw.state's
// rolled_back_from). An unconfirmed release also gives up by itself after 5 minutes, so one that runs but never gets
// healthy is counted too.
#include <string>
#include <string_view>

// <root>: /opt/homespeak-screen, or $HOMESPEAK_SCREEN_ROOT.
const std::string& install_root();
// At start: reads the trial and rollback notes. "pending" while this release is on trial.
void update_begin();
const char* update_ota_state();
// The fw.state message (core/fw_offer.h fw_state_json).
std::string update_fw_state();
// Main loop: a fw.* message; true when it was one.
bool update_message(std::string_view m, bool busy);
// Main loop: progress, the result, the restart; the trial's confirmation from `healthy`.
void update_loop(bool busy, bool healthy);
