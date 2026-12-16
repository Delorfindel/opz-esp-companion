// SPDX-License-Identifier: MIT
// Contextual screen choice from the panel state (docs/ARCHITECTURE.md "UI routing").
#pragma once
#include "screens/screens.h"

namespace ui {

constexpr double kLingerSeconds = 0.6;
constexpr double kTransitionSeconds = 0.12;
constexpr double kHoldSeconds = 0.6;  // a held step opens the Step screen only after this

class Router {
 public:
  // Screen for this model at time `now`; updates linger / transition state.
  ScreenId pick(const UiModel& m, double now);
  ScreenId current() const { return cur_; }
  // True while a linger timer or a transition needs follow-up frames.
  bool busy(double now) const { return holdPending_ || (lingering_ && lingerUntil_ > now) || (now - changedAt_ < kTransitionSeconds && now >= changedAt_); }
  // Brightness 0..256 of the screen-change fade-in (256 = settled).
  int fade(double now) const;
  // The screen without linger and without the connection override.
  static ScreenId candidate(const UiModel& m, bool* temporary);
  // The screen of the selected track (no key or held step).
  static ScreenId trackScreen(const UiModel& m);

 private:
  ScreenId cur_ = ScreenId::Connection;
  bool first_ = true, lingering_ = false, holdPending_ = false;
  double changedAt_ = -1e9, lastNow_ = -1e9, lingerUntil_ = -1e9, heldSince_ = -1;
  int heldStep_ = -1;
  ScreenId lingerScreen_ = ScreenId::Instrument;
};

}  // namespace ui
