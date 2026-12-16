// SPDX-License-Identifier: MIT
#include "router/router.h"

namespace ui {

ScreenId Router::candidate(const UiModel& m, bool* temporary) {
  bool tmp = true;
  ScreenId id;
  if (m.mixerKey) id = ScreenId::Mixer;
  else if (m.projectKey) id = ScreenId::Project;
  else if (m.tempoKey) id = ScreenId::Tempo;
  else if (m.screenKey) id = ScreenId::Tracks;
  else if (m.held.active) id = ScreenId::Step;
  else {
    tmp = m.trackKey;  // TRACK held: the track view with the TRACK settings page (see buildModel)
    id = trackScreen(m);
  }
  if (temporary) *temporary = tmp;
  return id;
}

ScreenId Router::trackScreen(const UiModel& m) {
  if (m.track < 0) return ScreenId::Instrument;
  switch (m.kindOfSelected()) {
    case TrackKind::Fx: return ScreenId::Effects;
    case TrackKind::Master: return ScreenId::Master;
    case TrackKind::Perform: return ScreenId::Perform;
    default: return ScreenId::Instrument;
  }
}

ScreenId Router::pick(const UiModel& m, double now) {
  if (now < lastNow_) { lingerUntil_ = -1e9; changedAt_ = -1e9; heldSince_ = -1; }  // clock restarted
  lastNow_ = now;
  if (!m.held.active) heldSince_ = -1;
  else if (heldSince_ < 0 || m.held.step != heldStep_) { heldSince_ = now; heldStep_ = m.held.step; }
  holdPending_ = false;
  ScreenId want;
  lingering_ = false;
  if (!m.live || m.justConnected) {
    want = ScreenId::Connection;
    lingerUntil_ = -1e9;
  } else {
    bool tmp = false;
    want = candidate(m, &tmp);
    if (want == ScreenId::Step) {
      // A tap toggles a step: only a long hold opens the screen, and it closes on release (no linger).
      tmp = false;
      if (now - heldSince_ < kHoldSeconds) { want = trackScreen(m); holdPending_ = true; }
    }
    if (tmp) { lingerScreen_ = want; lingerUntil_ = now + kLingerSeconds; }
    else if (now < lingerUntil_) { want = lingerScreen_; lingering_ = true; }
  }
  if (first_ || want != cur_) {
    if (!first_) changedAt_ = now;
    cur_ = want;
    first_ = false;
  }
  return cur_;
}

int Router::fade(double now) const {
  const double t = now - changedAt_;
  if (t < 0 || t >= kTransitionSeconds) return 256;
  return 70 + (int)(186.0 * t / kTransitionSeconds);
}

}  // namespace ui
