// SPDX-License-Identifier: MIT
// A synthetic but structurally valid OP-Z project (16 patterns) and global block, generated from a seed.
// Not a capture from a unit: layout is from the Galax-z / OP-FREE research notes (see docs/virtual-opz.md).
#pragma once
#include "virtual/codec.h"

namespace opz::sim {

struct DemoBankOptions {
  uint64_t seed = 1;
  int project = 0;
  int tempo = 124;          // whole BPM, global block offset 516
  int noiseBytes = 900;    // seeded noise in unused step-record bytes so the compressed bank has a realistic size
                            // (the fixtures are 4.4 KB / 25 parts; a unit sent 18 parts) instead of a handful of bytes
};

Bytes makeDemoBank(const DemoBankOptions& o);
Bytes makeDemoGlobal(const DemoBankOptions& o);
// 292-byte MIDI settings as the author's unit reported them: all tracks on, own channel (kick and motion on 16), flags 0x97.
Bytes makeDemoMidiSettings();

}  // namespace opz::sim
