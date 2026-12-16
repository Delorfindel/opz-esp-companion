// SPDX-License-Identifier: MIT
// OP-Z StateSync constants. Layout derived from OP-FREE research/patterns.md and Galax-z
// Packages/GalaxzKit/Sources/OPZModel/OPFree/Bank.swift (both MIT). See docs/UPSTREAM.md.
#pragma once
#include <cstddef>
#include <cstdint>

namespace opz {

constexpr size_t kTracks = 16;
constexpr size_t kSteps = 16;
constexpr size_t kPatterns = 16;
constexpr size_t kProjects = 10;
constexpr size_t kPatternSize = 21392;
constexpr size_t kBankSize = kPatternSize * kPatterns;  // 342,272
constexpr size_t kGlobalSize = 568;
constexpr size_t kMidiSettingsSize = 292;
constexpr size_t kSoundParams = 18;
constexpr size_t kPatternSoundOffset = 21056;

// Track order as the OP-Z numbers them (0-based).
enum class TrackId : uint8_t {
  Kick, Snare, Perc, Sample, Bass, Lead, Arp, Chord,
  Fx1, Fx2, Tape, Master, Perform, Module, Lights, Motion
};

// Sound parameter indices within a track's 18 sound bytes (Bank.swift OPZ.params order).
enum SoundParam : uint8_t {
  kP1, kP2, kAttack, kDecay, kSustain, kRelease, kFx1Send, kFx2Send, kFilter,
  kResonance, kPan, kLevel, kPortamento, kLfoDepth, kLfoSpeed, kLfoValue, kLfoShape, kNoteStyle
};

const char* trackName(size_t track);       // "kick" ... "motion"; "?" if out of range
const char* soundParamName(size_t param);  // "p1" ... "note_style"; "?" if out of range

}  // namespace opz
