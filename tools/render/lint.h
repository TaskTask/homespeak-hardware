// Copyright (c) 2026 TaskTask LLC
// SPDX-License-Identifier: MIT
#pragma once
// Checks a drawn screen for text that does not show in full: a label cut off by its own box (in a
// mode that does not add "..."), drawn outside the screen or outside a parent that clips it, or
// covered by a later object with a background or by another label. One line per problem; none for a
// clean screen. Used by the desktop renders (tools/render) and the browser build (tools/web).
#include <lvgl.h>

#include <string>
#include <vector>

std::vector<std::string> render_lint(lv_obj_t* screen);
