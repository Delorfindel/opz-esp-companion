// SPDX-License-Identifier: MIT
#include <random>
#include <vector>

#include "doctest.h"
#include "opz/ble_midi.h"
#include "opz/midi_stream.h"

using namespace opz;

namespace {
struct Rec : MidiHandler {
  std::vector<std::vector<uint8_t>> sysex;
  std::vector<uint8_t> rt;
  std::vector<std::vector<uint8_t>> ch;
  void onSysEx(const uint8_t* d, size_t n) override { sysex.emplace_back(d, d + n); }
  void onChannelMessage(uint8_t s, uint8_t a, uint8_t b) override { ch.push_back({s, a, b}); }
  void onRealtime(uint8_t b) override { rt.push_back(b); }
};

struct Rig {
  Rec rec;
  std::vector<uint8_t> buf = std::vector<uint8_t>(4096);
  MidiStreamParser parser{buf.data(), buf.size(), rec};
  BleMidiDecoder dec{parser};
  void pkt(std::initializer_list<uint8_t> p) {
    std::vector<uint8_t> v(p);
    dec.onPacket(v.data(), v.size());
  }
};

bool collect(void* ctx, const uint8_t* p, size_t n) {
  static_cast<std::vector<std::vector<uint8_t>>*>(ctx)->emplace_back(p, p + n);
  return true;
}
}  // namespace

TEST_CASE("BLE: single short message with header+timestamp") {
  Rig r;
  r.pkt({0x80, 0x80, 0x90, 0x3C, 0x7F});
  REQUIRE(r.rec.ch.size() == 1);
  CHECK(r.rec.ch[0] == std::vector<uint8_t>{0x90, 0x3C, 0x7F});
  CHECK(r.dec.stats().malformed == 0);
}

TEST_CASE("BLE: running status after timestamp, multiple messages") {
  Rig r;
  r.pkt({0x81, 0x90, 0x90, 0x3C, 0x7F, 0x91, 0x3E, 0x40});  // 2nd msg omits status
  REQUIRE(r.rec.ch.size() == 2);
  CHECK(r.rec.ch[1] == std::vector<uint8_t>{0x90, 0x3E, 0x40});
}

TEST_CASE("BLE: single-packet SysEx") {
  Rig r;
  r.pkt({0x80, 0x81, 0xF0, 1, 2, 3, 0x82, 0xF7});
  REQUIRE(r.rec.sysex.size() == 1);
  CHECK(r.rec.sysex[0] == std::vector<uint8_t>{0xF0, 1, 2, 3, 0xF7});
}

TEST_CASE("BLE: SysEx across packets, continuation has no timestamp") {
  Rig r;
  r.pkt({0x80, 0x81, 0xF0, 1, 2});
  r.pkt({0x80, 3, 4});
  r.pkt({0x80, 5, 0x82, 0xF7});
  REQUIRE(r.rec.sysex.size() == 1);
  CHECK(r.rec.sysex[0] == std::vector<uint8_t>{0xF0, 1, 2, 3, 4, 5, 0xF7});
  CHECK(r.dec.stats().malformed == 0);
}

TEST_CASE("BLE: F7 alone in last packet") {
  Rig r;
  r.pkt({0x80, 0x81, 0xF0, 1});
  r.pkt({0x80, 0x82, 0xF7});
  REQUIRE(r.rec.sysex.size() == 1);
  CHECK(r.rec.sysex[0] == std::vector<uint8_t>{0xF0, 1, 0xF7});
}

TEST_CASE("BLE: timestamp that looks like F7/F8 is still a timestamp") {
  Rig r;
  r.pkt({0x80, 0xF8, 0xF0, 1, 2, 0xF7, 0xF7});  // ts=0xF8, F0 data ts=0xF7, F7
  REQUIRE(r.rec.sysex.size() == 1);
  CHECK(r.rec.sysex[0] == std::vector<uint8_t>{0xF0, 1, 2, 0xF7});
  CHECK(r.rec.rt.empty());
}

TEST_CASE("BLE: realtime inside SysEx is delivered, SysEx intact") {
  Rig r;
  r.pkt({0x80, 0x81, 0xF0, 1, 2, 0x82, 0xF8, 3, 4, 0x83, 0xF7});
  REQUIRE(r.rec.sysex.size() == 1);
  CHECK(r.rec.sysex[0] == std::vector<uint8_t>{0xF0, 1, 2, 3, 4, 0xF7});
  REQUIRE(r.rec.rt.size() == 1);
  CHECK(r.rec.rt[0] == 0xF8);
}

TEST_CASE("BLE: realtime at start of continuation packet") {
  Rig r;
  r.pkt({0x80, 0x81, 0xF0, 1});
  r.pkt({0x80, 0x90, 0xF8, 2, 0x91, 0xF7});
  REQUIRE(r.rec.sysex.size() == 1);
  CHECK(r.rec.sysex[0] == std::vector<uint8_t>{0xF0, 1, 2, 0xF7});
  CHECK(r.rec.rt.size() == 1);
}

TEST_CASE("BLE: malformed packets are counted and skipped") {
  Rig r;
  r.pkt({0x00, 0x80, 0x90, 1, 2});  // no header bit
  r.pkt({0xC0, 0x80, 0x90, 1, 2});  // header bit6 set
  r.pkt({0x80});                    // too short
  r.pkt({0x80, 0x05, 0x06});        // data with no timestamp, not in SysEx
  r.pkt({0x80, 0x80});              // trailing timestamp
  r.dec.onPacket(nullptr, 0);
  CHECK(r.dec.stats().malformed == 6);
  CHECK(r.dec.stats().packets == 6);
  CHECK(r.rec.ch.empty());
  r.pkt({0x80, 0x80, 0x90, 1, 2});  // still works afterwards
  CHECK(r.rec.ch.size() == 1);
}

TEST_CASE("BLE: malformed mid-SysEx aborts it, nothing merged") {
  Rig r;
  r.pkt({0x80, 0x81, 0xF0, 1, 2});
  r.pkt({0x80});  // truncated -> abort
  r.pkt({0x80, 3, 4, 0x82, 0xF7});  // stale continuation: must not deliver a SysEx
  CHECK(r.rec.sysex.empty());
  r.pkt({0x80, 0x81, 0xF0, 9, 0x82, 0xF7});
  REQUIRE(r.rec.sysex.size() == 1);
  CHECK(r.rec.sysex[0] == std::vector<uint8_t>{0xF0, 9, 0xF7});
}

TEST_CASE("BLE: new status interrupts SysEx") {
  Rig r;
  r.pkt({0x80, 0x81, 0xF0, 1, 0x82, 0x90, 0x3C, 0x7F});
  CHECK(r.rec.sysex.empty());
  CHECK(r.rec.ch.size() == 1);
  r.pkt({0x80, 5});  // no longer in SysEx: malformed
  CHECK(r.dec.stats().malformed == 1);
}

TEST_CASE("BLE: encode rejects bad input") {
  std::vector<std::vector<uint8_t>> out;
  const uint8_t ok[] = {0xF0, 1, 2, 0xF7};
  const uint8_t noEnd[] = {0xF0, 1, 2};
  const uint8_t hi[] = {0xF0, 0x90, 0xF7};
  CHECK_FALSE(bleMidiEncode(ok, 4, 4, 0, collect, &out));
  CHECK_FALSE(bleMidiEncode(noEnd, 3, 20, 0, collect, &out));
  CHECK_FALSE(bleMidiEncode(hi, 3, 20, 0, collect, &out));
  CHECK_FALSE(bleMidiEncode(ok, 0, 20, 0, collect, &out));
}

TEST_CASE("BLE: encode short message and timestamp fields") {
  std::vector<std::vector<uint8_t>> out;
  const uint8_t m[] = {0x90, 0x3C, 0x7F};
  REQUIRE(bleMidiEncode(m, 3, 20, 0x1ABC & 0x1FFF, collect, &out));
  REQUIRE(out.size() == 1);
  CHECK(out[0] == std::vector<uint8_t>{uint8_t(0x80 | ((0x1ABC >> 7) & 0x3F)), uint8_t(0x80 | (0x1ABC & 0x7F)), 0x90,
                                       0x3C, 0x7F});
}

TEST_CASE("BLE: SysEx round trip over many MTUs") {
  std::mt19937 rng(12345);
  const size_t mtus[] = {23, 64, 185, 247, 512};
  for (size_t mtu : mtus) {
    for (int iter = 0; iter < 60; ++iter) {
      size_t n = iter < 10 ? size_t(iter) : rng() % 3000;
      std::vector<uint8_t> msg{0xF0};
      for (size_t k = 0; k < n; ++k) msg.push_back(rng() & 0x7F);
      msg.push_back(0xF7);
      std::vector<std::vector<uint8_t>> pk;
      REQUIRE(bleMidiEncode(msg.data(), msg.size(), mtu - 3, uint16_t(rng() & 0x1FFF), collect, &pk));
      for (auto& p : pk) {
        CHECK(p.size() <= mtu - 3);
        CHECK((p[0] & 0xC0) == 0x80);
      }
      Rig r;
      for (auto& p : pk) r.dec.onPacket(p.data(), p.size());
      REQUIRE(r.rec.sysex.size() == 1);
      CHECK(r.rec.sysex[0] == msg);
      CHECK(r.dec.stats().malformed == 0);
    }
  }
}

TEST_CASE("BLE: encode edge sizes around packet boundary") {
  for (size_t mp = 5; mp < 40; ++mp) {
    for (size_t n = 0; n < 100; ++n) {
      std::vector<uint8_t> msg{0xF0};
      for (size_t k = 0; k < n; ++k) msg.push_back(uint8_t(k & 0x7F));
      msg.push_back(0xF7);
      std::vector<std::vector<uint8_t>> pk;
      REQUIRE(bleMidiEncode(msg.data(), msg.size(), mp, 77, collect, &pk));
      Rig r;
      for (auto& p : pk) {
        REQUIRE(p.size() <= mp);
        r.dec.onPacket(p.data(), p.size());
      }
      REQUIRE(r.rec.sysex.size() == 1);
      CHECK(r.rec.sysex[0] == msg);
    }
  }
}

TEST_CASE("BLE: seeded fuzz does not crash") {
  std::mt19937 rng(987);
  Rig r;
  for (int i = 0; i < 20000; ++i) {
    size_t n = rng() % 40;
    std::vector<uint8_t> p(n);
    for (auto& b : p) b = rng();
    if (n && (rng() & 1)) p[0] = 0x80 | (p[0] & 0x3F);
    r.dec.onPacket(p.data(), p.size());
  }
  CHECK(r.dec.stats().packets == 20000);
}
