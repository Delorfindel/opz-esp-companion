// SPDX-License-Identifier: MIT
// C++ port of Galax-z OPZModel/OPFree/Bank.swift, PatternChange.swift and MIDISettings.swift
// (Copyright (c) 2026 Luis Tosado), derived from OP-FREE core/src/project.ts (Copyright (c) 2026 Lourens Smit and the
// op-z-engines contributors). Both MIT. Layout evidence: OP-FREE research/patterns.md section 3.
#include "opz/bank.h"
#include <cstring>

namespace opz {
namespace {

constexpr size_t kNotesPerStep[16] = {2, 2, 2, 2, 4, 4, 8, 4, 1, 1, 1, 4, 6, 6, 4, 4};
constexpr size_t kNoteOffsets[16] = {0, 2, 4, 6, 8, 12, 16, 24, 28, 29, 30, 31, 35, 41, 47, 51};
constexpr size_t kSlotsPerStep = 55;
constexpr size_t kNotesAt = 192, kStepsAt = 7232, kMutesAt = 21344, kMasterAt = 21386,
                 kMuteGroupAt = 21388, kStepRecord = 54, kTrackRecord = 12;
constexpr unsigned kInUseBit = 0x0800;
constexpr size_t kTempoAt = 516, kSwingAt = 561;

inline bool ok16(int v) { return v >= 0 && v < 16; }
inline uint16_t u16(const uint8_t* p) { return static_cast<uint16_t>(p[0] | (p[1] << 8)); }
inline uint32_t u32(const uint8_t* p) {
  return static_cast<uint32_t>(p[0]) | (static_cast<uint32_t>(p[1]) << 8) | (static_cast<uint32_t>(p[2]) << 16) | (static_cast<uint32_t>(p[3]) << 24);
}
inline size_t noteAt(int t, int s) { return kNotesAt + (s * kSlotsPerStep + kNoteOffsets[t]) * 8; }

}  // namespace

bool parsePatternChanges(const uint8_t* p, size_t n, void (*fn)(void* ctx, const PatternChange&), void* ctx) {
  if (n && !p) return false;
  size_t i = 0;
  while (i < n) {
    if (i + 7 > n) return false;
    size_t length = p[i + 5];
    uint8_t type = p[i + 6];
    size_t data = i + 7;
    if (data + length > n) return false;
    PatternChange c;
    c.timestamp = u16(p + i);
    c.address.raw = p[i + 4];
    c.type = type;
    if (type == 0) {
      c.kind = PatternChange::Kind::Write;
      c.offset = u16(p + i + 2);
      c.data = p + data;
      c.length = static_cast<uint8_t>(length);
    } else if (type == 5 && length == 3 && p[data] < 16 && p[data + 1] < 16) {
      c.kind = PatternChange::Kind::ClearStep;
      c.track = p[data];
      c.step = p[data + 1];
    } else {
      c.kind = PatternChange::Kind::Replaced;
    }
    if (fn) fn(ctx, c);
    i = data + length;
  }
  return true;
}

TrackRecord Bank::track(int p, int t) const {
  TrackRecord r;
  if (!attached() || !ok16(p) || !ok16(t)) return r;
  const uint8_t* a = pattern(p) + t * kTrackRecord;
  r.plug = u32(a);
  r.stepCount = a[4]; r.timing = a[5]; r.stepLength = a[6]; r.quantize = a[7];
  r.byte8 = a[8]; r.noteLength = a[9]; r.lastNote = a[10]; r.byte11 = a[11];
  return r;
}

StepBrief Bank::brief(int p, int t, int s) const {
  StepBrief r;
  if (!attached() || !ok16(p) || !ok16(t) || !ok16(s)) return r;
  size_t at = noteAt(t, s);
  for (size_t i = 0; i < kNotesPerStep[t]; i++, at += 8) {
    uint8_t note = pattern(p)[at + 4];
    if (note == 0xFF) continue;
    r.notes++;
    if (pattern(p)[at + 5] > r.velocity) r.velocity = pattern(p)[at + 5];
    if (note < r.low) r.low = note;
    if (note > r.high) r.high = note;
  }
  const uint8_t* st = pattern(p) + kStepsAt + (t * 16 + s) * kStepRecord;
  r.component = (u16(st) & 0x3FFF) != 0;
  for (int i = 0; i < 18; i++)
    if (st[36 + i]) { r.lock = true; break; }
  return r;
}

size_t Bank::notes(int p, int t, int s, NoteSlot* out, size_t max) const {
  if (!attached() || !out || !ok16(p) || !ok16(t) || !ok16(s)) return 0;
  size_t n = 0;
  for (size_t slot = 0; slot < kNotesPerStep[t] && n < max; slot++) {
    const uint8_t* a = pattern(p) + noteAt(t, s) + slot * 8;
    if (a[4] == 0xFF) continue;
    NoteSlot& o = out[n++];
    o.note = a[4]; o.velocity = a[5];
    o.duration = static_cast<int32_t>(u32(a));
    o.micro = static_cast<int8_t>(a[6]);
    o.age = a[7];
  }
  return n;
}

uint16_t Bank::stepComponentMask(int p, int t, int s) const {
  if (!attached() || !ok16(p) || !ok16(t) || !ok16(s)) return 0;
  return u16(pattern(p) + kStepsAt + (t * 16 + s) * kStepRecord);
}

void Bank::sound(int p, int t, uint8_t out[kSoundParams]) const {
  if (!attached() || !ok16(p) || !ok16(t)) { std::memset(out, 0, kSoundParams); return; }
  std::memcpy(out, pattern(p) + kPatternSoundOffset + t * kSoundParams, kSoundParams);
}

int Bank::muteGroup(int p) const {
  if (!attached() || !ok16(p)) return 0;
  return pattern(p)[kMuteGroupAt];
}

bool Bank::muted(int p, int t) const {
  if (!attached() || !ok16(p) || !ok16(t)) return false;
  int g = muteGroup(p); if (g > 9) g = 9;
  return ((pattern(p)[kMutesAt + g * 4 + (t >> 2)] >> ((t % 4) * 2 + 1)) & 1) == 1;
}

bool Bank::audioMuted(int p, int t) const {
  if (!attached() || !ok16(p) || !ok16(t)) return false;
  int g = muteGroup(p); if (g > 9) g = 9;
  return ((pattern(p)[kMutesAt + g * 4 + (t >> 2)] >> ((t % 4) * 2)) & 3) == 1;
}

bool Bank::patternInUse(int p) const {
  if (!attached() || !ok16(p)) return false;
  return (u16(pattern(p) + kMasterAt) & kInUseBit) != 0;
}

bool Bank::patternHasNotes(int p) const {
  if (!attached() || !ok16(p)) return false;
  const uint8_t* base = pattern(p) + kNotesAt;
  for (size_t n = 0; n < 16 * kSlotsPerStep; n++)
    if (base[n * 8 + 4] != 0xFF) return true;
  return false;
}

bool Bank::apply(const PatternChange& c) {
  if (!attached()) return false;
  const int p = c.address.pattern();
  switch (c.kind) {
    case PatternChange::Kind::Write:
      if (!c.data || static_cast<size_t>(c.offset) + c.length > kPatternSize) return false;
      std::memcpy(edit(p) + c.offset, c.data, c.length);
      return true;
    case PatternChange::Kind::ClearStep:
      if (c.track >= 16 || c.step >= 16) return false;
      for (size_t slot = 0; slot < kNotesPerStep[c.track]; slot++)
        edit(p)[kNotesAt + (c.step * kSlotsPerStep + kNoteOffsets[c.track] + slot) * 8 + 4] = 0xFF;
      return true;
    case PatternChange::Kind::Replaced:
      return false;
  }
  return false;
}

void Bank::setSound(int p, int t, const uint8_t values[kSoundParams]) {
  if (!attached() || !ok16(p) || !ok16(t)) return;
  std::memcpy(edit(p) + kPatternSoundOffset + t * kSoundParams, values, kSoundParams);
}

int GlobalBlock::tempo() const { return u16(bytes + kTempoAt); }
int GlobalBlock::swing() const { return bytes[kSwingAt]; }

bool MidiSettings::parse(const uint8_t* b, size_t n) {
  if (!b || n != kMidiSettingsSize) return false;
  for (int i = 0; i < 32; i++)
    if (b[i] >= 16) return false;
  for (size_t t = 0; t < kTracks; t++) {
    trackEnabled[t] = b[t] != 0;
    trackChannel[t] = b[16 + t];
  }
  flags = b[288];
  valid = true;
  return true;
}

}  // namespace opz
