// Copyright (c) 2026 TaskTask LLC
// SPDX-License-Identifier: MIT
#pragma once
// The local control socket (docs/linux.md, "Looking at it"): a Unix socket, 0600 and owned by the service user, in
// the unit's runtime folder (/run/homespeak-screen/control.sock, or $HOMESPEAK_SCREEN_CONTROL). There is no TCP
// port: the app serves nothing on the network. `homespeak-screen ctl <command>` talks to it:
//   status            what the screen is doing (pairing code and short pin while pairing, the link, the page)
//   screenshot        the panel as a PNG, on standard output
//   tap <x> <y> [ms]  a finger at x,y for ms (120) milliseconds, as if the panel was touched
//   unpair            forget the pairing and start pairing again
#include <functional>
#include <string>

const std::string& control_path();
// Main loop: answers whatever is waiting (never blocks). `handle` gets the command line and returns the reply.
void control_begin();
void control_poll(const std::function<std::string(const std::string&)>& handle);
// The client side: sends `cmd` and copies the reply to standard output. The exit code.
int control_client(const std::string& cmd);
// An RGB565 frame as a PNG (zlib), for `screenshot`.
std::string png_rgb565(const uint16_t* px, int w, int h);
