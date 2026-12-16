// SPDX-License-Identifier: MIT
// Tests after Galax-z LiveEditTests, StateSyncTests (readsLikeOpFree), StageTests (playhead), MIDISettingsTests
// (MIT, Copyright (c) 2026 Luis Tosado).
#include <cmath>
#include <map>
#include "rig.h"
#include "opz/bank.h"
#include "opz/panel.h"

using namespace opz;
using rig::Bytes;

namespace {
Bytes hexs(const char* s) {
  Bytes out;
  std::string cur;
  for (const char* p = s;; p++) {
    if (*p == ' ' || *p == 0) {
      if (!cur.empty()) out.push_back(static_cast<uint8_t>(std::stoi(cur, nullptr, 16)));
      cur.clear();
      if (!*p) break;
    } else cur += *p;
  }
  return out;
}
struct Collect {
  std::vector<PatternChange> v;
  static void cb(void* c, const PatternChange& p) { static_cast<Collect*>(c)->v.push_back(p); }
};
bool applyAll(Bank& b, const Bytes& payload) {
  Collect c;
  if (!parsePatternChanges(payload.data(), payload.size(), Collect::cb, &c)) return false;
  bool all = true;
  for (auto& p : c.v) all = b.apply(p) && all;
  return all;
}

// The fixture bank, inflated (pattern 0 is the fake project).
Bytes fixtureBank() {
  Bytes z;
  for (auto& f : rig::frames("statesync-vector-opz.hex")) {
    int id = rig::idOf(f);
    if (id == 0x09 || id == 0x0A) { Bytes p = rig::unwrap(f); z.insert(z.end(), p.begin() + 6, p.end()); }
  }
  Bytes out(kBankSize);
  REQUIRE(zlibInflateExact(z.data(), z.size(), out.data(), out.size()) == InflateStatus::Ok);
  return out;
}
}  // namespace

TEST_CASE("bank decodes the real fixture exactly as op-free reads it") {
  Bytes raw = fixtureBank();
  Bank b(raw.data());
  bool ok = false;
  auto rows = opz_fixture::loadTokens(opz_fixture::fixturePath("statesync-vector-reads.txt"), &ok);
  REQUIRE(ok);
  auto I = [](const std::string& s) { return std::stoi(s); };
  std::map<std::pair<int, int>, std::vector<NoteSlot>> notes;
  std::map<std::pair<int, int>, int> comps, locks;
  size_t checked = 0;
  for (auto& r : rows) {
    if (r[0] == "address") CHECK(I(r[1]) == 0);
    else if (r[0] == "pattern_in_use") { CHECK(b.patternInUse(0) == (I(r[1]) != 0)); checked++; }
    else if (r[0] == "pattern_has_notes") { CHECK(b.patternHasNotes(0) == (I(r[1]) != 0)); checked++; }
    else if (r[0] == "record") {
      TrackRecord t = b.track(0, I(r[1]));
      int want[9];
      for (int i = 0; i < 9; i++) want[i] = I(r[2 + i]);
      CHECK(int(t.plug) == want[0]); CHECK(t.stepCount == want[1]); CHECK(t.timing == want[2]);
      CHECK(t.stepLength == want[3]); CHECK(t.quantize == want[4]); CHECK(t.byte8 == want[5]);
      CHECK(t.noteLength == want[6]); CHECK(t.lastNote == want[7]); CHECK(t.byte11 == want[8]);
      checked++;
    } else if (r[0] == "sound") {
      uint8_t s[kSoundParams];
      b.sound(0, I(r[1]), s);
      for (size_t i = 0; i < kSoundParams; i++) CHECK(int(s[i]) == I(r[2 + i]));
      checked++;
    } else if (r[0] == "muted") { CHECK(b.muted(0, I(r[1])) == (I(r[2]) != 0)); checked++; }
    else if (r[0] == "step") { CHECK(b.stepComponentMask(0, I(r[1]), I(r[2])) == I(r[3])); notes[{I(r[1]), I(r[2])}]; checked++; }
    else if (r[0] == "note") {
      NoteSlot n;
      n.note = I(r[3]); n.velocity = I(r[4]); n.duration = I(r[5]); n.micro = static_cast<int8_t>(I(r[6])); n.age = I(r[7]);
      notes[{I(r[1]), I(r[2])}].push_back(n);
    } else if (r[0] == "component") comps[{I(r[1]), I(r[2])}]++;
    else if (r[0] == "lock") locks[{I(r[1]), I(r[2])}]++;
  }
  CHECK(checked > 200);
  for (auto& kv : notes) {
    NoteSlot out[8];
    size_t n = b.notes(0, kv.first.first, kv.first.second, out, 8);
    REQUIRE(n == kv.second.size());
    for (size_t i = 0; i < n; i++) {
      CHECK(out[i].note == kv.second[i].note); CHECK(out[i].velocity == kv.second[i].velocity);
      CHECK(out[i].duration == kv.second[i].duration); CHECK(out[i].micro == kv.second[i].micro);
      CHECK(out[i].age == kv.second[i].age);
    }
    StepBrief br = b.brief(0, kv.first.first, kv.first.second);
    CHECK(br.notes == n);
    CHECK(br.component == (comps[kv.first] > 0));
    CHECK(br.lock == (locks[kv.first] > 0));
    uint8_t vmax = 0, lo = 255, hi = 0;
    for (auto& x : kv.second) { vmax = std::max(vmax, x.velocity); lo = std::min(lo, x.note); hi = std::max(hi, x.note); }
    CHECK(br.velocity == vmax);
    if (n) { CHECK(br.low == lo); CHECK(br.high == hi); }
  }
  // notes() honours max
  NoteSlot one[1];
  CHECK(b.notes(0, 0, 0, one, 1) == 1);
  CHECK(b.notes(0, 0, 0, one, 0) == 0);
}

TEST_CASE("bank bounds checks return defaults") {
  Bytes raw(kBankSize, 0x11);
  Bank b(raw.data());
  NoteSlot n[2];
  CHECK(b.notes(16, 0, 0, n, 2) == 0);
  CHECK(b.notes(0, -1, 0, n, 2) == 0);
  CHECK(b.notes(0, 0, 16, n, 2) == 0);
  CHECK(b.track(-1, 0).stepCount == 16);
  CHECK(b.brief(0, 99, 0).notes == 0);
  CHECK(b.stepComponentMask(0, 0, 16) == 0);
  uint8_t s[kSoundParams];
  b.sound(16, 0, s);
  for (uint8_t v : s) CHECK(v == 0);
  CHECK_FALSE(b.muted(16, 0));
  CHECK_FALSE(b.audioMuted(0, 16));
  CHECK_FALSE(b.patternInUse(-3));
  CHECK_FALSE(b.patternHasNotes(16));
  CHECK(b.muteGroup(16) == 0);
  b.setSound(16, 0, s);
  b.setSound(0, 16, s);
  Bank none;
  CHECK_FALSE(none.attached());
  CHECK(none.track(0, 0).stepCount == 16);
  CHECK_FALSE(none.patternInUse(0));
  CHECK(none.notes(0, 0, 0, n, 2) == 0);
  CHECK(raw[0] == 0x11);
}

TEST_CASE("$02 records parse as in Galax-z LiveEditTests") {
  Bytes p = hexs("0c 00 00 00 07 03 05 01 00 00 0d 00 d0 00 07 08 00 30 00 00 00 38 64 00 00 0e 00 d0 00 07 04 00 00 30 00 00");
  Collect c;
  REQUIRE(parsePatternChanges(p.data(), p.size(), Collect::cb, &c));
  REQUIRE(c.v.size() == 3);
  CHECK(c.v[0].timestamp == 12); CHECK(c.v[1].timestamp == 13); CHECK(c.v[2].timestamp == 14);
  for (auto& x : c.v) CHECK(x.address.raw == 7);
  CHECK(c.v[0].kind == PatternChange::Kind::ClearStep);
  CHECK(c.v[0].track == 1); CHECK(c.v[0].step == 0);
  CHECK(c.v[1].kind == PatternChange::Kind::Write);
  CHECK(c.v[1].offset == 0xD0); CHECK(c.v[1].length == 8);
  CHECK(Bytes(c.v[1].data, c.v[1].data + 8) == Bytes{0x30, 0, 0, 0, 0x38, 0x64, 0, 0});
  CHECK(c.v[2].length == 4);
  Collect d;
  Bytes rep = hexs("29 00 00 00 10 00 02");
  REQUIRE(parsePatternChanges(rep.data(), rep.size(), Collect::cb, &d));
  REQUIRE(d.v.size() == 1);
  CHECK(d.v[0].kind == PatternChange::Kind::Replaced);
  CHECK(d.v[0].type == 2);
  CHECK(d.v[0].timestamp == 41);
  CHECK(d.v[0].address.raw == 16);
  Bytes bad = hexs("01 00 00 00 07 09 00 01");
  CHECK_FALSE(parsePatternChanges(bad.data(), bad.size(), nullptr, nullptr));
  Bytes two = {1, 2};
  CHECK_FALSE(parsePatternChanges(two.data(), two.size(), nullptr, nullptr));
  CHECK(parsePatternChanges(two.data(), 0, nullptr, nullptr));
  // type 5 with a bad length or out-of-range track is "replaced" (refetch)
  Bytes t5 = hexs("01 00 00 00 00 03 05 20 00 00");
  Collect e;
  REQUIRE(parsePatternChanges(t5.data(), t5.size(), Collect::cb, &e));
  CHECK(e.v[0].kind == PatternChange::Kind::Replaced);
}

TEST_CASE("edits land where the OP-Z put them (real unit bytes)") {
  Bytes raw(kBankSize, 0x36);
  Bank b(raw.data());
  CHECK(applyAll(b, hexs("01 00 00 00 07 03 05 00 00 01 02 00 00 00 07 03 05 00 04 01 06 00 00 00 07 03 05 06 04 01")));
  size_t p = 7 * kPatternSize;
  for (size_t at : {0xC4u, 0xCCu, 0x7A4u, 0x7ACu, 0x824u, 0x82Cu, 0x834u}) CHECK(raw[p + at] == 0xFF);
  CHECK(raw[p + 0xD4] == 0x36);
  CHECK(applyAll(b, hexs("09 00 d0 00 07 04 00 00 d8 00 00")));
  CHECK(raw[p + 0xD1] == 0xD8);
  CHECK_FALSE(applyAll(b, hexs("09 00 00 00 07 00 02")));            // replaced type
  CHECK_FALSE(applyAll(b, hexs("09 00 8f 53 07 04 00 00 d8 00 00")));  // past the pattern's end
  CHECK(raw.size() == kBankSize);
  // type 5 clears every slot of the track at that step (bass has 4)
  Bytes z(kBankSize, 0);
  Bank bz(z.data());
  CHECK(applyAll(bz, hexs("01 00 00 00 00 03 05 04 03 00")));
  for (int slot = 0; slot < 4; slot++) CHECK(z[192 + (3 * 55 + 8 + slot) * 8 + 4] == 0xFF);
  CHECK(z[192 + (3 * 55 + 12) * 8 + 4] == 0);  // next track untouched
  Bank none;
  PatternChange c;
  CHECK_FALSE(none.apply(c));
}

TEST_CASE("the two kinds of mute") {
  Bytes raw(kBankSize, 0);
  Bank b(raw.data());
  auto write = [&](Bytes d) {
    Bytes rec = {1, 0, 0x60, 0x53, 0, static_cast<uint8_t>(d.size()), 0};
    rec.insert(rec.end(), d.begin(), d.end());
    return applyAll(b, rec);
  };
  CHECK(write({0xA2, 0, 0, 0}));  // 21,344 = 0x5360
  std::vector<int> muted, audio;
  for (int t = 0; t < 16; t++) { if (b.muted(0, t)) muted.push_back(t); if (b.audioMuted(0, t)) audio.push_back(t); }
  CHECK(muted == std::vector<int>{0, 2, 3});
  CHECK(audio.empty());
  CHECK(write({0x06, 0, 0x01, 0x40}));
  muted.clear(); audio.clear();
  for (int t = 0; t < 16; t++) { if (b.muted(0, t)) muted.push_back(t); if (b.audioMuted(0, t)) audio.push_back(t); }
  CHECK(muted == std::vector<int>{0});
  CHECK(audio == std::vector<int>{1, 8, 15});
}

TEST_CASE("setSound / GlobalBlock / MidiSettings") {
  Bytes raw(kBankSize, 0);
  Bank b(raw.data());
  uint8_t v[kSoundParams], o[kSoundParams];
  for (size_t i = 0; i < kSoundParams; i++) v[i] = static_cast<uint8_t>(i * 10);
  b.setSound(3, 4, v);
  b.sound(3, 4, o);
  CHECK(std::memcmp(v, o, sizeof v) == 0);
  CHECK(raw[3 * kPatternSize + 21056 + 4 * 18 + 17] == 170);
  GlobalBlock g;
  g.bytes[516] = 0x7C; g.bytes[517] = 0; g.bytes[561] = 127;
  CHECK(g.tempo() == 124);
  CHECK(g.swing() == 127);
  Bytes m(kMidiSettingsSize, 20);
  for (int i = 0; i < 16; i++) { m[i] = 1; m[16 + i] = static_cast<uint8_t>(i); }
  m[0] = 0; m[16] = 15; m[288] = 0x97;
  MidiSettings s;
  CHECK_FALSE(s.valid);
  REQUIRE(s.parse(m.data(), m.size()));
  CHECK(s.valid);
  CHECK_FALSE(s.trackEnabled[0]); CHECK(s.trackEnabled[1]);
  CHECK(s.trackChannel[0] == 15); CHECK(s.trackChannel[5] == 5);
  CHECK(s.flags == 0x97);
  MidiSettings t;
  Bytes bad(kMidiSettingsSize, 200);
  CHECK_FALSE(t.parse(bad.data(), bad.size()));
  CHECK_FALSE(t.parse(m.data(), 10));
  CHECK_FALSE(t.valid);
}

TEST_CASE("PanelState sizes and fields") {
  PanelState p;
  auto rx = [&](uint8_t id, Bytes b) { return p.receive(id, b.data(), b.size()); };
  CHECK(rx(0x03, {0xFF, 0x15}));
  CHECK(p.track == 5); CHECK(p.playing); CHECK(p.octave == -1);
  Bytes five;
  for (int i = 0; i < 16; i++) five.push_back(static_cast<uint8_t>(i << 4 | 3));
  five.push_back(0x27);
  CHECK(rx(0x05, five));
  CHECK(p.positions[15] == 0xF3); CHECK(p.step == 7); CHECK(p.told == 1);
  CHECK(rx(0x06, {0x80, 0x3F, 0x80, 0}));
  CHECK(p.page == 2); CHECK(p.heldStep == -1); CHECK(p.shift); CHECK(p.recording);
  CHECK(rx(0x06, {0x00, 0x05, 0x00, 0}));
  CHECK(p.heldStep == 5); CHECK_FALSE(p.shift); CHECK_FALSE(p.recording);
  CHECK(rx(0x06, {0x00, 0xC0, 0x20, 3}));
  CHECK(p.tempoKey); CHECK(p.mixerKey); CHECK(p.screenKey); CHECK(p.trackKey); CHECK(p.projectKey);
  Bytes lv(18);
  for (int i = 0; i < 18; i++) lv[i] = static_cast<uint8_t>(i);
  CHECK(rx(0x12, lv));
  CHECK(p.hasLevels); CHECK(p.levels[15] == 15);
  uint32_t told = p.told;
  PanelState before = p;
  CHECK_FALSE(rx(0x03, {1}));
  CHECK_FALSE(rx(0x05, {}));
  CHECK_FALSE(rx(0x06, {1, 2, 3}));
  CHECK_FALSE(rx(0x12, {1}));
  CHECK_FALSE(rx(0x77, {1, 2}));
  CHECK(p.told == told);
  CHECK(p.track == before.track);
}

namespace {
struct TheOS {
  PlayheadTrack tracks[16];
  uint8_t positions[16] = {};
  int step = 0;
  void sixteenth() {
    step = (step + 1) % 16;
    for (int t = 0; t < 16; t++) {
      int sub = positions[t] & 15, s = positions[t] >> 4;
      positions[t] = sub < tracks[t].length - 1 ? static_cast<uint8_t>(s << 4 | (sub + 1))
                                                : static_cast<uint8_t>(((s + 1) % tracks[t].count) << 4);
    }
  }
};
}  // namespace

TEST_CASE("playhead counts as the OS does (StageTests port)") {
  rig::Rng r(9);
  for (int clock = 1; clock >= 0; clock--)
    for (int round = 0; round < 20; round++) {
      TheOS os;
      for (auto& t : os.tracks) { t.count = static_cast<uint8_t>(1 + r.below(16)); t.length = static_cast<uint8_t>(round == 0 ? 1 : 1 + r.below(8)); }
      Playhead p;
      int tempo = 40 + r.below(160);
      double sixteenth = 15.0 / tempo, now = 5000;
      p.play(true, now);
      p.told(os.positions, 0, now);
      for (int k = 1; k <= 200; k++) {
        for (int tick = 1; tick <= 6; tick++) {
          now += sixteenth / 6;
          if (clock) p.clockTick(now);
          if (tick == 6) os.sixteenth();
          p.advance(now + 1e-4, tempo, os.tracks);
        }
        bool same = p.patternStep() == os.step;
        for (int t = 0; t < 16; t++) same = same && p.trackStep(t) == (os.positions[t] >> 4);
        REQUIRE_MESSAGE(same, "clock " << clock << " round " << round << " at " << k);
        if (os.step == 0) p.told(os.positions, 0, now);
      }
      p.play(false, now);
      CHECK_FALSE(p.advance(now + 100, tempo, os.tracks));
      CHECK_FALSE(p.playing());
    }
}

TEST_CASE("playhead is put right by the OP-Z (StageTests port)") {
  Playhead p;
  PlayheadTrack tracks[16];
  p.play(true, 0);
  p.advance(1.0, 60, tracks);  // the tempo here is wrong: the OP-Z is faster
  CHECK(p.patternStep() == 4);
  uint8_t pos[16];
  for (auto& x : pos) x = 0x90;
  p.told(pos, 9, 1.0);
  CHECK(p.patternStep() == 9);
  CHECK(p.trackStep(3) == 9);
  p.advance(1.26, 60, tracks);
  CHECK(p.patternStep() == 10);
  p.clockTick(1.3);  // its clock stops coming: the tempo carries on from where the OP-Z last said
  p.advance(4, 60, tracks);
  CHECK(p.patternStep() == (9 + 12) % 16);
  // nonsense does no harm
  uint8_t zeros[16] = {};
  p.told(zeros, 99, 5);
  p.advance(INFINITY, -5, tracks);
  p.advance(-1e9, 0, tracks);
  p.advance(NAN, 0, tracks);
  p.told(zeros, 7, NAN);
  p.clockTick(NAN);
  TrackRecord rec;
  rec.stepCount = 0; rec.stepLength = 9;
  PlayheadTrack a = playheadTrack(rec);
  CHECK(a.count == 1); CHECK(a.length == 16);
  rec.stepCount = 200; rec.stepLength = 10;
  a = playheadTrack(rec);
  CHECK(a.count == 16); CHECK(a.length == 1);
  rec.stepLength = 0;
  CHECK(playheadTrack(rec).length == 1);
  rec.stepLength = 4;
  CHECK(playheadTrack(rec).length == 4);
}

TEST_CASE("playhead place() and heardPosition when the count is right") {
  Playhead p;
  PlayheadTrack tracks[16];
  CHECK(p.place(0) < 0);
  p.play(true, 0);
  CHECK(p.place(0) < 0);  // tempo not known until advance
  p.advance(0, 120, tracks);
  CHECK(p.place(0.125) == doctest::Approx(1.0));  // 120 bpm: 8 sixteenths a second
  uint8_t pos[16] = {};
  p.heardPosition(pos, 1, 0.125);  // fits the count: only nudges
  p.advance(0.13, 120, tracks);
  CHECK(p.patternStep() == 1);
  p.heardPosition(pos, 9, 0.2);  // far off: put right
  CHECK(p.patternStep() == 9);
}
