// SPDX-License-Identifier: MIT
// Panel state messages $03 $05 $06 $12 and the replica-side playhead counter.
// Port of Galax-z OPZModel/PanelState.swift and Playhead.swift (MIT).
#pragma once
#include <cstddef>
#include <cstdint>
#include "opz/constants.h"

namespace opz {

struct PanelState {
  int8_t track = -1;          // $03: selected track, -1 = not told yet
  bool playing = false;
  int8_t octave = 0;
  uint8_t positions[kTracks] = {};  // $05: step in bits 4-7, sixteenths within in bits 0-3
  uint8_t step = 0;           // $05 byte 16 bits 0-3
  uint32_t told = 0;
  uint8_t page = 0;           // $06: parameter page 0-3
  bool pageKnown = false;    // no $06 received in the current session yet
  int8_t heldStep = -1;       // $06: -1 none
  bool shift = false, recording = false;
  bool screenKey = false, trackKey = false, projectKey = false, mixerKey = false, tempoKey = false;
  bool hasLevels = false;
  uint8_t levels[kTracks] = {};  // $12: mixer gain, 255 = full

  // Returns false if `id` is not a panel message or the payload has the wrong size (state untouched).
  bool receive(uint8_t id, const uint8_t* p, size_t n);
};

struct PlayheadTrack {
  uint8_t count = 16;   // steps, 1-16
  uint8_t length = 1;   // sixteenths per step
};

struct TrackRecord;
// Track record -> playhead track: step length 0 and 10 last one sixteenth, 9 lasts sixteen; count clamped 1-16.
PlayheadTrack playheadTrack(const TrackRecord& r);

// Counts between $05 reports exactly as the OS does (24 ticks/sixteenth internally; 6 MIDI clocks/sixteenth).
class Playhead {
 public:
  void play(bool on, double now);
  void told(const uint8_t positions[kTracks], uint8_t step, double now);
  void heardPosition(const uint8_t positions[kTracks], uint8_t step, double now);
  void clockTick(double now);
  bool advance(double now, int tempo, const PlayheadTrack tracks[kTracks]);  // true if any step changed
  bool playing() const { return playing_; }
  uint8_t trackStep(int t) const { return (t >= 0 && t < (int)kTracks) ? steps_[t] : 0; }
  uint8_t patternStep() const { return step_; }
  // Fractional pattern position in sixteenths, or <0 when unknown.
  double place(double now) const;

 private:
  bool playing_ = false;
  uint8_t steps_[kTracks] = {};
  uint8_t step_ = 0;
  int on_[kTracks] = {};
  uint8_t from_[kTracks] = {};
  int fromStep_ = 0;
  double since_ = 0;
  int ticks_ = 0;
  double lastTick_ = -1e9;
  double lateness_[6] = {};
  int latenessCount_ = 0;
  int pace_ = 0;
};

}  // namespace opz
