// SPDX-License-Identifier: MIT
// Read side of the OP-Z pattern bank (16 patterns x 21,392 bytes of one project) and the global block.
// C++ port of Galax-z OPZModel/OPFree/Bank.swift + PatternChange.swift (MIT, itself derived from OP-FREE
// core/src/project.ts, MIT). Bytes are kept as received so unknown fields survive.
#pragma once
#include <cstddef>
#include <cstdint>
#include "opz/constants.h"

namespace opz {

struct PatternAddress {
  uint8_t raw = 0;  // project * 16 + pattern, both zero-based
  int project() const { return raw >> 4; }
  int pattern() const { return raw & 0x0F; }
};

struct TrackRecord {
  uint32_t plug = 0;   // sound (plug) id
  uint8_t stepCount = 16, timing = 0, stepLength = 1, quantize = 0, byte8 = 0, noteLength = 0, lastNote = 0, byte11 = 0;
};

struct NoteSlot {
  uint8_t note = 0xFF, velocity = 0;
  int32_t duration = 0;  // 6,200 = one step
  int8_t micro = 0;
  uint8_t age = 0;
};

// What a step holds at a glance (no allocation).
struct StepBrief {
  uint8_t notes = 0, velocity = 0, low = 255, high = 0;
  bool component = false, lock = false;
};

// One $02 record (see PatternChange.swift).
struct PatternChange {
  enum class Kind : uint8_t { Write, ClearStep, Replaced };
  uint16_t timestamp = 0;
  PatternAddress address;
  Kind kind = Kind::Replaced;
  uint16_t offset = 0;        // Write
  const uint8_t* data = nullptr;  // Write: points into the parsed payload
  uint8_t length = 0;         // Write
  uint8_t track = 0, step = 0;  // ClearStep
  uint8_t type = 0;           // raw record type
};

// Parses all records of a $02 payload. Calls `fn(ctx, change)` per record; returns false (and stops)
// if the payload does not add up. Bounded, no allocation.
bool parsePatternChanges(const uint8_t* p, size_t n, void (*fn)(void* ctx, const PatternChange&), void* ctx);

// Optional backing for systems without a contiguous writable bank. Pointers stay
// valid until the next write or snapshot commit on the single engine task.
struct PatternStore {
  virtual const uint8_t* read(int pattern) const = 0;
  virtual uint8_t* edit(int pattern) = 0;
};

// Non-owning view over kBankSize bytes (PSRAM on ESP32). All accessors bounds-check indices and
// return defaults for out-of-range input.
class Bank {
 public:
  Bank() = default;
  explicit Bank(uint8_t* bytes) : b_(bytes) {}
  explicit Bank(PatternStore& store) : store_(&store) {}
  bool attached() const { return b_ || store_; }
  const uint8_t* pattern(int p) const {
    if (!attached() || static_cast<unsigned>(p) >= kPatterns) return nullptr;
    return store_ ? store_->read(p) : b_ + p * kPatternSize;
  }
  // Contiguous storage only. Use pattern() for portable reads.
  uint8_t* data() { return b_; }
  const uint8_t* data() const { return b_; }

  TrackRecord track(int p, int t) const;
  StepBrief brief(int p, int t, int s) const;
  size_t notes(int p, int t, int s, NoteSlot* out, size_t max) const;  // returns count written
  uint16_t stepComponentMask(int p, int t, int s) const;
  void sound(int p, int t, uint8_t out[kSoundParams]) const;
  int muteGroup(int p) const;
  bool muted(int p, int t) const;       // notes not played (mute bits == 2)
  bool audioMuted(int p, int t) const;  // sound off, notes go on (mute bits == 1)
  bool patternInUse(int p) const;
  bool patternHasNotes(int p) const;

  bool apply(const PatternChange& c);   // false: cannot be followed from the record, refetch the bank
  void setSound(int p, int t, const uint8_t values[kSoundParams]);

 private:
  uint8_t* edit(int p) { return store_ ? store_->edit(p) : b_ + p * kPatternSize; }
  PatternStore* store_ = nullptr;
  uint8_t* b_ = nullptr;
};

struct GlobalBlock {
  bool valid = false;
  uint8_t bytes[kGlobalSize] = {};
  int tempo() const;  // raw field at offset 516 (see docs/protocol.md for units)
  int swing() const;
};

struct MidiSettings {
  bool valid = false;
  bool trackEnabled[kTracks] = {};
  uint8_t trackChannel[kTracks] = {};
  uint8_t flags = 0;
  bool parse(const uint8_t* bytes, size_t n);  // n must be kMidiSettingsSize
};

}  // namespace opz
