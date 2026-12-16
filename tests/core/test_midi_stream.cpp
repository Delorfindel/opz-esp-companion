// SPDX-License-Identifier: MIT
#include "rig.h"
#include "opz/midi_stream.h"

using namespace opz;
using rig::Bytes;

namespace {
struct Rec : MidiHandler {
  std::vector<Bytes> sysex, chan;
  Bytes rt;
  void onSysEx(const uint8_t* d, size_t n) override { sysex.emplace_back(d, d + n); }
  void onChannelMessage(uint8_t s, uint8_t a, uint8_t b) override { chan.push_back({s, a, b}); }
  void onRealtime(uint8_t b) override { rt.push_back(b); }
};
struct P {
  Rec rec;
  uint8_t buf[16];
  MidiStreamParser p;
  explicit P(size_t cap = 16) : p(buf, cap, rec) {}
  void feed(const Bytes& b) { p.feed(b.data(), b.size()); }
};
}  // namespace

TEST_CASE("midi stream: channel messages and running status") {
  P t;
  t.feed({0x90, 60, 100, 62, 90, 0x80, 60, 0, 0xC1, 5, 0xD2, 9, 0xB0, 1, 2, 3, 4});
  REQUIRE(t.rec.chan.size() == 7);
  CHECK(t.rec.chan[0] == Bytes{0x90, 60, 100});
  CHECK(t.rec.chan[1] == Bytes{0x90, 62, 90});  // running status
  CHECK(t.rec.chan[2] == Bytes{0x80, 60, 0});
  CHECK(t.rec.chan[3] == Bytes{0xC1, 5, 0});    // one data byte
  CHECK(t.rec.chan[4] == Bytes{0xD2, 9, 0});
  CHECK(t.rec.chan[5] == Bytes{0xB0, 1, 2});
  CHECK(t.rec.chan[6] == Bytes{0xB0, 3, 4});    // running status after a 2-byte message
}

TEST_CASE("midi stream: realtime anywhere, even inside SysEx and between data bytes") {
  P t;
  t.feed({0x90, 0xF8, 60, 0xFA, 100, 0xF0, 1, 0xF8, 2, 0xFC, 0xF7});
  REQUIRE(t.rec.chan.size() == 1);
  CHECK(t.rec.chan[0] == Bytes{0x90, 60, 100});
  REQUIRE(t.rec.sysex.size() == 1);
  CHECK(t.rec.sysex[0] == Bytes{0xF0, 1, 2, 0xF7});
  CHECK(t.rec.rt == Bytes{0xF8, 0xFA, 0xF8, 0xFC});
}

TEST_CASE("midi stream: sysex overflow drops the whole message and counts it") {
  P t(8);
  Bytes m = {0xF0};
  for (int i = 0; i < 20; i++) m.push_back(5);
  m.push_back(0xF7);
  t.feed(m);
  CHECK(t.rec.sysex.empty());
  CHECK(t.p.stats().sysexOverflow == 1);
  // exactly fitting (8 bytes including F0 and F7) is delivered
  t.feed({0xF0, 1, 2, 3, 4, 5, 6, 0xF7});
  REQUIRE(t.rec.sysex.size() == 1);
  CHECK(t.rec.sysex[0].size() == 8);
  // one more byte does not fit
  t.feed({0xF0, 1, 2, 3, 4, 5, 6, 7, 0xF7});
  CHECK(t.rec.sysex.size() == 1);
  CHECK(t.p.stats().sysexOverflow == 2);
  // the parser recovers
  t.feed({0xF0, 9, 0xF7});
  CHECK(t.rec.sysex.size() == 2);
  // null or tiny buffers drop everything, safely
  Rec r;
  MidiStreamParser n(nullptr, 100, r), tiny(t.buf, 1, r);
  const uint8_t s[] = {0xF0, 1, 0xF7, 0x90, 1, 2};
  n.feed(s, sizeof s);
  tiny.feed(s, sizeof s);
  CHECK(r.sysex.empty());
  CHECK(r.chan.size() == 2);
}

TEST_CASE("midi stream: a status byte inside sysex aborts it; stray F7 ignored") {
  P t;
  t.feed({0xF0, 1, 2, 0x90, 60, 100});
  CHECK(t.rec.sysex.empty());
  CHECK(t.p.stats().sysexAborted == 1);
  REQUIRE(t.rec.chan.size() == 1);
  CHECK(t.rec.chan[0] == Bytes{0x90, 60, 100});
  t.feed({0xF0, 1, 0xF0, 2, 0xF7});  // a new F0 aborts the old and starts anew
  REQUIRE(t.rec.sysex.size() == 1);
  CHECK(t.rec.sysex[0] == Bytes{0xF0, 2, 0xF7});
  CHECK(t.p.stats().sysexAborted == 2);
  t.feed({0xF7, 0xF7});
  CHECK(t.rec.sysex.size() == 1);
  CHECK(t.p.stats().sysexAborted == 2);
}

TEST_CASE("midi stream: system common messages are skipped; data bytes without status counted") {
  P t;
  t.feed({5, 6});
  CHECK(t.p.stats().strayDataBytes == 2);
  t.feed({0x90, 60, 100, 0xF1, 0x12, 61, 100, 0xF2, 1, 2, 62, 100, 0xF3, 4, 0xF6, 0x90, 63, 64});
  // system common cancels running status: 61/100, 62/100 are stray
  REQUIRE(t.rec.chan.size() == 2);
  CHECK(t.rec.chan[1] == Bytes{0x90, 63, 64});
  CHECK(t.p.stats().strayDataBytes == 6);
}

TEST_CASE("midi stream: reset drops partial state") {
  P t;
  t.feed({0x90, 60});
  t.p.reset();
  t.feed({100});
  CHECK(t.rec.chan.empty());
  t.feed({0xF0, 1});
  t.p.reset();
  t.feed({2, 0xF7});
  CHECK(t.rec.sysex.empty());
}

TEST_CASE("midi stream: fuzz with random bytes keeps invariants") {
  rig::Rng r(11);
  P t(32);
  for (int i = 0; i < 20000; i++) t.p.feedByte(static_cast<uint8_t>(r.next()));
  for (auto& s : t.rec.sysex) {
    CHECK(s.size() <= 32);
    CHECK(s.front() == 0xF0);
    CHECK(s.back() == 0xF7);
    for (size_t i = 1; i + 1 < s.size(); i++) CHECK(s[i] < 0x80);
  }
  for (auto& c : t.rec.chan) { CHECK(c[0] >= 0x80); CHECK(c[0] < 0xF0); CHECK(c[1] < 0x80); CHECK(c[2] < 0x80); }
}
