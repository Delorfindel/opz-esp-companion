// SPDX-License-Identifier: MIT
// C++ port of Galax-z OPZModel/PanelState.swift and Playhead.swift (Copyright (c) 2026 Luis Tosado, MIT).
#include "opz/panel.h"
#include <cmath>
#include "opz/bank.h"

namespace opz {

bool PanelState::receive(uint8_t id, const uint8_t* p, size_t n) {
  if (!p && n) return false;
  switch (id) {
    case 0x03:
      if (n != 2) return false;
      track = static_cast<int8_t>(p[1] & 0x0F);
      playing = (p[1] & 0x10) != 0;
      octave = static_cast<int8_t>(p[0]);
      return true;
    case 0x05:
      if (n != 17) return false;
      for (size_t i = 0; i < kTracks; i++) positions[i] = p[i];
      step = p[16] & 0x0F;
      told++;
      return true;
    case 0x06:
      if (n != 4) return false;
      page = p[0] >> 6;
      pageKnown = true;
      heldStep = (p[1] & 0x1F) < 16 ? static_cast<int8_t>(p[1] & 0x1F) : -1;
      shift = (p[1] & 0x20) != 0;
      recording = (p[2] & 0x80) != 0;
      tempoKey = (p[1] & 0x40) != 0;
      mixerKey = (p[1] & 0x80) != 0;
      screenKey = (p[2] & 0x20) != 0;
      trackKey = (p[3] & 1) != 0;
      projectKey = (p[3] & 2) != 0;
      return true;
    case 0x12:
      if (n != 18) return false;
      for (size_t i = 0; i < kTracks; i++) levels[i] = p[i];
      hasLevels = true;
      return true;
    default:
      return false;
  }
}

PlayheadTrack playheadTrack(const TrackRecord& r) {
  PlayheadTrack t;
  t.count = r.stepCount < 1 ? 1 : (r.stepCount > 16 ? 16 : r.stepCount);
  t.length = (r.stepLength == 0 || r.stepLength == 10) ? 1 : (r.stepLength == 9 ? 16 : r.stepLength);
  return t;
}

namespace {
constexpr double kClockLost = 0.6;  // ticks stop counting as a clock after this long without one
constexpr double kQuickest = 0.012;  // the least a $05 takes to come
inline double finiteOr(double v, double d) { return std::isfinite(v) ? v : d; }
}  // namespace

void Playhead::play(bool on, double now) {
  if (on == playing_) return;
  playing_ = on;
  latenessCount_ = 0;
  if (on) {
    const uint8_t zeros[kTracks] = {};
    told(zeros, 0, now);
  }
}

void Playhead::told(const uint8_t positions[kTracks], uint8_t step, double now) {
  for (size_t t = 0; t < kTracks; t++) {
    from_[t] = positions[t];
    steps_[t] = positions[t] >> 4;
    on_[t] = 0;
  }
  fromStep_ = step & 15;
  since_ = finiteOr(now, 0);
  ticks_ = 0;
  step_ = static_cast<uint8_t>(fromStep_);
}

void Playhead::heardPosition(const uint8_t positions[kTracks], uint8_t s, double now) {
  if (!playing_ || pace_ <= 0 || !(now - lastTick_ >= kClockLost)) return told(positions, s, now);
  double sixteenth = 15.0 / pace_;
  double ahead = (now - since_) / sixteenth + (fromStep_ - (s & 15));
  ahead -= std::round(ahead / 16) * 16;
  double limit = 0.09 / sixteenth < 0.75 ? 0.09 / sixteenth : 0.75;
  if (!(ahead > -0.5 && ahead < limit)) { latenessCount_ = 0; return told(positions, s, now); }
  if (latenessCount_ == 6) {
    for (int i = 1; i < 6; i++) lateness_[i - 1] = lateness_[i];
    latenessCount_ = 5;
  }
  lateness_[latenessCount_++] = ahead * sixteenth;
  double least = lateness_[0];
  for (int i = 1; i < latenessCount_; i++) if (lateness_[i] < least) least = lateness_[i];
  double back = ahead < 0 ? ahead * sixteenth : (latenessCount_ == 6 && least > kQuickest ? (least - kQuickest) * 0.5 : 0);
  if (back > 0) for (int i = 0; i < latenessCount_; i++) lateness_[i] -= back;
  double start = now - ahead * sixteenth + back;
  told(positions, s, start);
  if (back < 0) latenessCount_ = 0;
}

void Playhead::clockTick(double now) {
  lastTick_ = finiteOr(now, lastTick_);
  if (ticks_ < (1 << 28)) ticks_++;
}

double Playhead::place(double now) const {
  if (!playing_) return -1;
  if (now - lastTick_ < kClockLost) return fromStep_ + ticks_ / 6.0;
  if (pace_ <= 0) return -1;
  return fromStep_ + (now - since_) / (15.0 / pace_);
}

bool Playhead::advance(double now, int tempo, const PlayheadTrack tracks[kTracks]) {
  if (!playing_ || std::isnan(now)) return false;
  tempo = tempo > 999 ? 999 : tempo;
  if (tempo > 0 && tempo != pace_) {  // from here on at the new tempo, not as if it had always been
    if (pace_ > 0 && now > since_ && now - since_ < 1e5) since_ = now - (now - since_) * pace_ / tempo;
    pace_ = tempo;
  }
  int n;
  if (now - lastTick_ < kClockLost) {
    n = ticks_ / 6;
  } else {
    if (tempo <= 0) return false;  // hold the reported step until time can be derived
    double d = (now - since_) * tempo / 15.0;
    n = !(d > 0) ? 0 : static_cast<int>(d < 1e6 ? d : 1e6);
  }
  bool changed = false;
  for (size_t t = 0; t < kTracks; t++) {
    int length = tracks[t].length < 1 ? 1 : tracks[t].length, count = tracks[t].count < 1 ? 1 : tracks[t].count;
    int inner = (from_[t] & 15) + n;
    uint8_t s = static_cast<uint8_t>(((from_[t] >> 4) + inner / length) % count);
    if (inner / length != on_[t]) { on_[t] = inner / length; changed = true; }
    if (s != steps_[t]) { steps_[t] = s; changed = true; }
  }
  uint8_t s = static_cast<uint8_t>((fromStep_ + n) % 16);
  if (s != step_) { step_ = s; changed = true; }
  return changed;
}

}  // namespace opz
