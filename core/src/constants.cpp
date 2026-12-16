// SPDX-License-Identifier: MIT
#include "opz/constants.h"

namespace opz {

const char* trackName(size_t track) {
  static const char* const kNames[kTracks] = {"kick", "snare", "perc", "sample", "bass", "lead", "arp", "chord",
                                              "fx1", "fx2", "tape", "master", "perform", "module", "lights", "motion"};
  return track < kTracks ? kNames[track] : "?";
}

const char* soundParamName(size_t param) {
  static const char* const kNames[kSoundParams] = {
      "p1", "p2", "attack", "decay", "sustain", "release", "fx1", "fx2", "filter",
      "resonance", "pan", "level", "portamento", "lfo_depth", "lfo_speed", "lfo_value", "lfo_shape", "note_style"};
  return param < kSoundParams ? kNames[param] : "?";
}

}  // namespace opz
