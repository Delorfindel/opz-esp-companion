// SPDX-License-Identifier: MIT
#include "virtual/demo_bank.h"

#include <cstring>

#include "virtual/layout.h"

namespace opz::sim {
using namespace layout;

namespace {
const uint8_t kDefaultSound[18] = {128, 128, 0, 64, 255, 64, 0, 0, 255, 0, 128, 200, 0, 0, 128, 0, 0, 0};  // OP-FREE DEFAULT_SOUND

void putNote(uint8_t* pat, int t, int s, int slot, int note, int vel, int32_t dur = 6200) {
  uint8_t* p = pat + noteSlotOffset(t, s, slot);
  p[0] = dur & 0xFF; p[1] = (dur >> 8) & 0xFF; p[2] = (dur >> 16) & 0xFF; p[3] = (dur >> 24) & 0xFF;
  p[4] = (uint8_t)note;
  p[5] = (uint8_t)vel;
  p[6] = 0;
  p[7] = 0;
}
}  // namespace

Bytes makeDemoBank(const DemoBankOptions& o) {
  Bytes bank(kBankSize, 0);
  Rng rng(o.seed * 7919 + (uint64_t)o.project * 104729 + 17);
  for (size_t p = 0; p < kPatterns; p++) {
    uint8_t* pat = bank.data() + p * kPatternSize;
    // track records: plug id, step count 16, timing 0, step length 1
    for (size_t t = 0; t < kTracks; t++) {
      uint8_t* r = pat + t * kTrackRecord;
      uint32_t plug = (uint32_t)(t * 3 + 1 + (p & 3));
      std::memcpy(r, &plug, 4);  // host order is little endian on every target we build for
      r[4] = 16; r[5] = 0; r[6] = 1; r[7] = 0; r[8] = 0; r[9] = 0; r[10] = 60; r[11] = 0;
    }
    if (p % 4 == 1) { pat[2 * kTrackRecord + 4] = 12; }          // a 12-step perc track
    if (p % 4 == 2) { pat[4 * kTrackRecord + 6] = 2; }           // bass at half speed
    // no notes
    for (int s = 0; s < 16; s++)
      for (int t = 0; t < 16; t++)
        for (int k = 0; k < kNotesPerStep[t]; k++) putNote(pat, t, s, k, 0xFF, 0);
    // sounds
    for (size_t t = 0; t < kTracks; t++) std::memcpy(pat + kSoundAt + t * kParams, kDefaultSound, 18);
    // musical content in the first four patterns
    if (p < 4) {
      for (int s = 0; s < 16; s += 4) putNote(pat, 0, s, 0, 53 + (int)p, 110);        // kick
      for (int s = 4; s < 16; s += 8) putNote(pat, 1, s, 0, 50, 100);                  // snare
      for (int s = 0; s < 12; s += 2) putNote(pat, 2, s, 0, 60 + (s & 7), 80);         // perc
      for (int s = 2; s < 16; s += 4) putNote(pat, 4, s, 0, 36 + ((s + (int)p) & 7), 90);  // bass
      const int chord[4] = {60, 63, 67, 70};
      for (int k = 0; k < 4; k++) putNote(pat, 7, 0, k, chord[k], 90);                  // chord
      for (int s = 1; s < 16; s += 3) putNote(pat, 5, s, 0, 72 + (int)rng.below(12), 70 + (int)rng.below(40));  // lead
      // a few components and locks
      uint8_t* st = pat + kStepsAt + (4 * 16 + 2) * kStepRecord;  // bass step 2
      st[0] = 0x80; st[1] = 0;                                    // glide (bit 7) on
      st[2 + 7] = 7;
      st = pat + kStepsAt + (5 * 16 + 0) * kStepRecord;           // lead step 0: filter lock
      st[18 + 8] = 200;
      st[36 + 8] = 1;
      // different sounds on a few tracks
      pat[kSoundAt + 4 * kParams + 0] = (uint8_t)(100 + p * 10);  // bass p1
      pat[kSoundAt + 5 * kParams + 8] = 180;                      // lead filter
      pat[kSoundAt + 8 * kParams + 0] = 90;                       // fx1 p1
      pat[kSoundAt + 9 * kParams + 0] = 160;                      // fx2 p1
      // mutes: group 0, sample track audio-muted (1), tape muted (2)
      pat[kMuteGroupAt] = 0;
      pat[kMutesAt + 0 * 4 + (3 >> 2)] |= (uint8_t)(1 << ((3 & 3) * 2));
      pat[kMutesAt + 0 * 4 + (10 >> 2)] |= (uint8_t)(2 << ((10 & 3) * 2));
      pat[kMasterAt] = 0x00; pat[kMasterAt + 1] = 0x08;  // in use
    }
  }
  // Opaque bytes: lock values of steps whose lock flags are 0 are never read, but they make the compressed bank a
  // realistic size. Spread over the patterns.
  for (int n = 0; n < o.noiseBytes; n++) {
    size_t p = rng.below(kPatterns), t = rng.below(kTracks), s = rng.below(kSteps);
    uint8_t* st = bank.data() + p * kPatternSize + kStepsAt + (t * 16 + s) * kStepRecord;
    bool flagged = false;
    for (int k = 0; k < 18; k++) flagged |= st[36 + k] != 0;
    if (st[0] || st[1] || flagged) continue;
    st[18 + rng.below(18)] = (uint8_t)rng.below(256);
  }
  return bank;
}

Bytes makeDemoGlobal(const DemoBankOptions& o) {
  Bytes g(kGlobalSize, 0);
  // chain records: first entry pattern 0, then terminator
  for (int i = 0; i < 16; i++) { g[i * 32] = 0; g[i * 32 + 1] = 0xFF; }
  g[512] = 200; g[513] = 200; g[514] = 128; g[515] = 255;  // levels
  g[kTempoAt] = (uint8_t)(o.tempo & 0xFF);
  g[kTempoAt + 1] = (uint8_t)(o.tempo >> 8);
  g[kSwingAt] = 127;
  g[562] = 100; g[563] = 1; g[564] = 0xFF;
  return g;
}

Bytes makeDemoMidiSettings() {
  Bytes m(kMidiSize, 0);
  for (int t = 0; t < 16; t++) { m[t] = 1; m[16 + t] = (uint8_t)t; }
  m[16 + 0] = 15;   // kick on channel 16, as on the author's unit
  m[16 + 15] = 15;  // motion too
  for (int t = 0; t < 16; t++)
    for (int k = 0; k < 16; k++) m[32 + t * 16 + k] = (uint8_t)(k + 1);  // CC "1-16 as made"
  m[288] = 0x97;
  return m;
}

}  // namespace opz::sim
