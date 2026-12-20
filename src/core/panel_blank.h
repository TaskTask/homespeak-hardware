// Copyright (c) 2026 TaskTask LLC
// SPDX-License-Identifier: MIT
#pragma once
#include <cstdint>

// While the room is dark and the backlight has faded to off, the panel rests on plain black
// instead of holding the page's image all night (limits LCD image retention), and the page is
// not redrawn. The panel state, MQTT and touch keep running underneath.
//
// Call on_duty() each time a new backlight duty is computed, before applying it:
//   Unblank: remove the black layer and render the current page *before* applying the duty,
//            so a lit panel never shows black or a stale page.
//   Blank:   the duty is 0 for the dark room; cover the screen after applying it.
// `allowed` is false outside the normal panel UI (setup screen, BOOT-wipe prompt), which never
// blanks. The boot hold and the setup screen never reach duty 0, so they never blank anyway.
class PanelBlank {
 public:
  enum class Step { None, Blank, Unblank };

  Step on_duty(uint8_t duty, bool dark, bool allowed) {
    if (blanked_) {
      if (duty > 0 || !allowed) {
        blanked_ = false;
        return Step::Unblank;
      }
      return Step::None;
    }
    if (allowed && dark && duty == 0) {
      blanked_ = true;
      return Step::Blank;
    }
    return Step::None;
  }
  bool blanked() const { return blanked_; }

 private:
  bool blanked_ = false;
};
