// SPDX-License-Identifier: MIT
// Pattern / global-block byte layout, as the virtual OP-Z writes it. Independent copy of the offsets in
// core/ (Galax-z OPFree/Bank.swift and OP-FREE project.ts, both MIT) so a wrong offset in the engine is caught.
#pragma once
#include <cstddef>
#include <cstdint>

namespace opz::sim::layout {

constexpr size_t kTracks = 16, kSteps = 16, kPatterns = 16, kParams = 18;
constexpr size_t kPatternSize = 21392;
constexpr size_t kBankSize = kPatternSize * kPatterns;
constexpr size_t kGlobalSize = 568;
constexpr size_t kMidiSize = 292;

constexpr size_t kTrackRecord = 12;      // per track at pattern offset t * 12: plug u32, count, timing, length, ...
constexpr size_t kNotesAt = 192;         // note slots: (step * 55 + noteOffset[track] + slot) * 8
constexpr size_t kSlotsPerStep = 55;
constexpr size_t kStepsAt = 7232;        // (track * 16 + step) * 54: mask u16, 14 component values, 18 lock values, 18 lock flags
constexpr size_t kStepRecord = 54;
constexpr size_t kSoundAt = 21056;       // + 18 * track
constexpr size_t kMutesAt = 21344;       // + group * 4 + (track >> 2)
constexpr size_t kMasterAt = 21386;      // u16, bit 0x0800 = pattern in use
constexpr size_t kMuteGroupAt = 21388;
constexpr size_t kTempoAt = 516;         // global block, u16 LE
constexpr size_t kSwingAt = 561;

constexpr uint8_t kNotesPerStep[16] = {2, 2, 2, 2, 4, 4, 8, 4, 1, 1, 1, 4, 6, 6, 4, 4};
constexpr uint8_t kNoteOffsets[16] = {0, 2, 4, 6, 8, 12, 16, 24, 28, 29, 30, 31, 35, 41, 47, 51};

constexpr size_t noteSlotOffset(int track, int step, int slot) {
  return kNotesAt + ((size_t)step * kSlotsPerStep + kNoteOffsets[track] + slot) * 8;
}

}  // namespace opz::sim::layout
