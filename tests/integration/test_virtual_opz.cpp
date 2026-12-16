// SPDX-License-Identifier: MIT
// The virtual OP-Z on its own: codecs, compressor against the recorded fixture, session rules, and the exact bytes
// of every instrument action (so a change in the double is a visible, reviewed change).
#include <cstring>

#include "doctest.h"
#include "opz/inflate.h"
#include "virtual/codec.h"
#include "virtual/fixture_bank.h"
#include "virtual/layout.h"
#include "virtual/virtual_opz.h"

using namespace opz::sim;

namespace {
struct Frame { double at; uint8_t id; Bytes payload; };

std::vector<Frame> drainFrames(VirtualOpz& d, double now) {
  std::vector<TimedMsg> out;
  d.drain(now, out);
  std::vector<Frame> v;
  for (auto& m : out) {
    ParsedFrame pf;
    if (parseFrame(m.bytes.data(), m.bytes.size(), pf)) v.push_back({m.at, pf.id, pf.payload});
  }
  return v;
}
std::vector<TimedMsg> drainRaw(VirtualOpz& d, double now) {
  std::vector<TimedMsg> out;
  d.drain(now, out);
  return out;
}
void hostSend(VirtualOpz& d, uint8_t id, const Bytes& payload, double now) {
  Bytes f = makeFrame(id, payload);
  d.receive(f.data(), f.size(), now);
}
Bytes hello() { return {0x42, 0x42, 0x06}; }
Bytes ack(unsigned xfer, unsigned idx) { return {0x09, 0, 0, 0, (uint8_t)xfer, (uint8_t)(xfer >> 8), (uint8_t)idx, (uint8_t)(idx >> 8)}; }
const Frame* find(const std::vector<Frame>& v, uint8_t id) {
  for (auto& f : v) if (f.id == id) return &f;
  return nullptr;
}
}  // namespace

TEST_CASE("codec: pack7 matches the upstream vector and round-trips") {
  Bytes in = {0x80, 0x01};
  CHECK(pack7(in.data(), in.size()) == Bytes{0x01, 0x00, 0x01});
  Rng r(3);
  for (int n = 0; n < 40; n++) {
    Bytes b(n);
    for (auto& x : b) x = (uint8_t)r.below(256);
    Bytes p = pack7(b.data(), b.size()), u;
    CHECK(p.size() == (size_t)(n + (n + 6) / 7));
    CHECK(unpack7(p.data(), p.size(), u));
    CHECK(u == b);
  }
  Bytes bad = {0x80, 0x00};
  Bytes u;
  CHECK_FALSE(unpack7(bad.data(), bad.size(), u));
}

TEST_CASE("codec: the host hello frame is byte-identical to the upstream one") {
  Bytes f = makeFrame(0x00, hello());
  CHECK(f == Bytes{0xF0, 0x00, 0x20, 0x76, 0x01, 0x00, 0x00, 0x42, 0x42, 0x06, 0xF7});
  Bytes o = makeFrame(0x01, {0x95, 0xF5, 0x42, 0x42});
  CHECK(o == Bytes{0xF0, 0x00, 0x20, 0x76, 0x01, 0x01, 0x03, 0x15, 0x75, 0x42, 0x42, 0xF7});
}

TEST_CASE("compressor: reproduces the recorded OP-FREE demo bank stream byte for byte") {
  RecordedSession rs;
  std::string err;
  REQUIRE_MESSAGE(loadRecordedSession(std::string(OPZ_SOURCE_DIR) + "/tests/fixtures/demo-session.hex", rs, err), err);
  Bytes z = zlibCompress(rs.bank.data(), rs.bank.size(), Compression::Fixed);
  CHECK(z.size() == rs.compressedBank.size());
  CHECK(z == rs.compressedBank);
  CHECK(rs.address == 0);
}

TEST_CASE("compressor: every mode inflates back with the engine's inflater") {
  Rng r(9);
  std::vector<Bytes> inputs;
  inputs.push_back({});
  inputs.push_back(Bytes(1, 7));
  inputs.push_back(Bytes(100000, 0));
  Bytes noisy(90000);
  for (auto& x : noisy) x = (uint8_t)(r.below(4) ? r.below(8) : r.below(256));
  inputs.push_back(noisy);
  for (auto mode : {Compression::Fixed, Compression::Stored, Compression::Mixed})
    for (auto& in : inputs) {
      Bytes z = zlibCompress(in.data(), in.size(), mode);
      Bytes out(in.size() + 1);
      size_t n = 0;
      auto st = opz::zlibInflate(z.data(), z.size(), out.data(), out.size(), &n);
      INFO("mode " << (int)mode << " size " << in.size() << " status " << opz::inflateStatusName(st));
      CHECK(st == opz::InflateStatus::Ok);
      CHECK(n == in.size());
      CHECK(std::memcmp(out.data(), in.data(), in.size()) == 0);
    }
}

TEST_CASE("device: hello gets $01 with the echoed client id; first hello opens the session with the burst") {
  VirtualOpz d;
  hostSend(d, 0x00, hello(), 1.0);
  auto v = drainFrames(d, 1.0);
  REQUIRE(v.size() >= 7);
  CHECK(v[0].id == 0x01);
  CHECK(v[0].payload == Bytes{0x95, 0xF5, 0x42, 0x42});
  std::vector<int> ids;
  for (auto& f : v) ids.push_back(f.id);
  CHECK(ids == std::vector<int>{0x01, 0x11, 0x14, 0x03, 0x04, 0x07, 0x0C, 0x09});
  const Frame* f07 = find(v, 0x07);
  REQUIRE(f07);
  CHECK(f07->payload.size() == 20);
  CHECK(f07->payload[16] == 1);
  CHECK(f07->payload[17] == 0);
  CHECK(f07->payload[19] == 0);
  const Frame* part = find(v, 0x09);
  REQUIRE(part);
  CHECK(part->payload.size() == 6 + 178);  // [unit] exactly 178 compressed bytes in a non-final part
  CHECK(part->payload[4] == 0);
  CHECK(part->payload[5] == 0);
  // second hello: only $01
  hostSend(d, 0x00, hello(), 2.0);
  v = drainFrames(d, 2.0);
  REQUIRE(v.size() == 1);
  CHECK(v[0].id == 0x01);
  // client id echo is whatever the host sent
  hostSend(d, 0x00, {0x12, 0x34, 0x06}, 3.0);
  v = drainFrames(d, 3.0);
  CHECK(v[0].payload == Bytes{0x95, 0xF5, 0x12, 0x34});
}

TEST_CASE("device: bank parts are gated by acks; wrong acks are ignored; $08 restarts") {
  VirtualOpz d;
  hostSend(d, 0x00, hello(), 1.0);
  drainFrames(d, 1.0);
  size_t total = d.transferParts();
  REQUIRE(total > 3);
  hostSend(d, 0x0B, ack(0, 5), 1.1);  // wrong index
  hostSend(d, 0x0B, ack(9, 0), 1.1);  // wrong transfer id
  CHECK(drainFrames(d, 2.0).empty());
  for (size_t i = 0; i + 1 < total; i++) {
    hostSend(d, 0x0B, ack(0, (unsigned)i), 1.2);
    auto v = drainFrames(d, 1000);
    INFO("part " << i << " of " << total);
    REQUIRE(v.size() == 1);
    CHECK(v[0].id == (i + 2 == total ? 0x0A : 0x09));
    CHECK((v[0].payload[4] | (v[0].payload[5] << 8)) == (int)i + 1);
    hostSend(d, 0x00, hello(), 1.2 + 0.01 * i);  // keep the session alive
    drainFrames(d, 1000);
  }
  // restart
  hostSend(d, 0x08, {0xFF, 0xFF, 0xFF, 0xFF}, 3.5);
  auto v = drainFrames(d, 1000);
  REQUIRE(v.size() == 1);
  CHECK(v[0].id == 0x09);
  CHECK((v[0].payload[4] | (v[0].payload[5] << 8)) == 0);
  CHECK(d.bankStarts() == 2);
}

TEST_CASE("device: session ends 5 s after the last hello; the next hello opens a new one") {
  VirtualOpz d;
  hostSend(d, 0x00, hello(), 1.0);
  drainFrames(d, 1.0);
  d.advance(5.9);
  CHECK(d.sessionLive());
  d.advance(6.1);
  CHECK_FALSE(d.sessionLive());
  hostSend(d, 0x00, hello(), 7.0);
  auto v = drainFrames(d, 7.0);
  CHECK(find(v, 0x07));
  CHECK(find(v, 0x0C));
  // $08 without a live session is ignored
  VirtualOpz e;
  hostSend(e, 0x08, {0xFF, 0xFF, 0xFF, 0xFF}, 1.0);
  CHECK(drainFrames(e, 2.0).empty());
}

TEST_CASE("device: $0F is answered with $10 (zlib of 292 bytes, flags 0x97, kick on channel 16)") {
  VirtualOpz d;
  hostSend(d, 0x00, hello(), 1.0);
  drainFrames(d, 1.0);
  hostSend(d, 0x0F, {}, 1.1);
  auto v = drainFrames(d, 2.0);
  const Frame* f = find(v, 0x10);
  REQUIRE(f);
  Bytes out(292);
  CHECK(opz::zlibInflateExact(f->payload.data(), f->payload.size(), out.data(), 292) == opz::InflateStatus::Ok);
  CHECK(out[288] == 0x97);
  CHECK(out[16] == 15);
  CHECK(out[17] == 1);
}

TEST_CASE("device: instrument actions emit exactly the documented bytes") {
  VirtualOpz d;
  hostSend(d, 0x00, hello(), 0.5);
  drainFrames(d, 0.5);
  d.advance(1.0);
  auto one = [&](uint8_t id) {
    auto v = drainFrames(d, 100);
    INFO("expected id " << (int)id << " got " << v.size() << " frames, first id " << (v.empty() ? -1 : (int)v[0].id));
    REQUIRE(v.size() == 1);
    CHECK(v[0].id == id);
    return v[0].payload;
  };
  d.selectTrack(4);
  CHECK(one(0x03) == Bytes{0x00, 0x04});
  d.selectTrack(5, -1);
  CHECK(one(0x03) == Bytes{0xFF, 0x05});
  d.setPage(2);
  CHECK(one(0x06) == Bytes{0x80, 0x1F, 0x00, 0x00});
  d.shift(true);
  CHECK(one(0x06) == Bytes{0x80, 0x3F, 0x00, 0x00});
  d.shift(false);
  one(0x06);
  d.holdKey(PanelKey::Mixer, true);
  CHECK(one(0x06) == Bytes{0x80, 0x9F, 0x00, 0x00});
  d.holdKey(PanelKey::Mixer, false);
  d.holdKey(PanelKey::Tempo, true);
  drainFrames(d, 100);
  d.holdKey(PanelKey::Tempo, false);
  drainFrames(d, 100);
  d.holdKey(PanelKey::Track, true);
  CHECK(one(0x06) == Bytes{0x80, 0x1F, 0x00, 0x01});
  d.holdKey(PanelKey::Track, false);
  drainFrames(d, 100);
  d.holdKey(PanelKey::Project, true);
  CHECK(one(0x06) == Bytes{0x80, 0x1F, 0x00, 0x02});
  d.holdKey(PanelKey::Project, false);
  drainFrames(d, 100);
  d.holdKey(PanelKey::Screen, true);
  CHECK(one(0x06) == Bytes{0x80, 0x1F, 0x20, 0x00});
  d.holdKey(PanelKey::Screen, false);
  drainFrames(d, 100);
  d.holdStep(5);
  CHECK(one(0x06) == Bytes{0x80, 0x05, 0x00, 0x00});
  d.holdStep(-1);
  drainFrames(d, 100);
  d.record(true);
  CHECK(one(0x06) == Bytes{0x80, 0x1F, 0x80, 0x00});
  d.record(false);
  drainFrames(d, 100);
  d.setMixerLevel(3, 128);
  Bytes lv = one(0x12);
  REQUIRE(lv.size() == 18);
  CHECK(lv[3] == 128);
  CHECK(lv[0] == 255);
  d.turnKnob(5, 0, 250);
  Bytes sn = one(0x0E);
  REQUIRE(sn.size() == 19);
  CHECK(sn[0] == 5);
  CHECK(sn[1] == 250);
  CHECK(d.bank()[layout::kSoundAt + 5 * 18] == 250);
  // $02: records of the documented layout, incrementing timestamps from 1
  d.setStepNote(4, 3, 0, 0x38, 0x64, 0x0a00);  // the record galaxz-fakeopz plays at t0+3
  CHECK(one(0x02) == Bytes{0x01, 0x00, 0x28, 0x06, 0x00, 0x08, 0x00, 0x00, 0x0a, 0x00, 0x00, 0x38, 0x64, 0x00, 0x00});
  d.clearStep(1, 5);
  CHECK(one(0x02) == Bytes{0x02, 0x00, 0x00, 0x00, 0x00, 0x03, 0x05, 0x01, 0x05, 0x00});
  d.mute(3, 1);  // audio mute: bits 0-1 of byte 0 of group 0's word at 21344... track 3 is bits 6-7 of byte 0
  Bytes mu = one(0x02);
  REQUIRE(mu.size() == 8);
  CHECK(mu[0] == 3);
  CHECK((mu[2] | (mu[3] << 8)) == (int)layout::kMutesAt);
  CHECK(mu[5] == 1);
  CHECK(mu[6] == 0);
  CHECK(mu[7] == (1 << 6) );
  d.loseEdit();
  d.replacePattern(4);
  Bytes rp = one(0x02);
  CHECK(rp == Bytes{0x05, 0x00, 0x00, 0x00, 0x04, 0x00, 0x02});  // ts 5 (4 was lost), address 4, no data, type 2
  d.selectPattern(7);
  CHECK(one(0x07)[17] == 7);
  // batching: two edits in one $02 frame
  d.beginEdits();
  d.clearStep(0, 0);
  d.clearStep(0, 1);
  d.endEdits();
  Bytes b = one(0x02);
  CHECK(b.size() == 20);
}

TEST_CASE("device: play emits $03 + $05 at start and $05 at each pattern wrap only; stop emits $03") {
  VirtualConfig c;
  c.tempo = 120;  // sixteenth = 125 ms, pattern = 2.0 s
  VirtualOpz d(c);
  hostSend(d, 0x00, hello(), 0.1);
  drainFrames(d, 0.1);
  for (double t = 0.2; t < 1.0; t += 0.1) { hostSend(d, 0x00, hello(), t); }
  drainFrames(d, 1.0);
  d.advance(1.0);
  d.play();
  int p05 = 0;
  double last = 0;
  std::vector<double> wraps;
  for (double t = 1.0; t <= 11.2; t += 0.05) {
    hostSend(d, 0x00, hello(), t);
    for (auto& f : drainFrames(d, t)) {
      if (f.id == 0x05) { p05++; wraps.push_back(f.at); CHECK(f.payload.size() == 17); }
      if (f.id == 0x03) CHECK(f.payload[1] == 0x10);
    }
    last = t;
  }
  (void)last;
  CHECK(p05 == 6);  // start + wraps at 3, 5, 7, 9, 11
  REQUIRE(wraps.size() == 6);
  CHECK(wraps[1] - wraps[0] == doctest::Approx(2.0).epsilon(0.001));
  d.stop();
  auto v = drainFrames(d, 12);
  const Frame* f = find(v, 0x03);
  REQUIRE(f);
  CHECK(f->payload[1] == 0x00);
}

TEST_CASE("device: playing notes use each track's MIDI channel") {
  VirtualConfig c;
  c.tempo = 120;
  VirtualOpz d(c);
  d.advance(0.0);
  d.play();
  d.advance(0.01);
  auto raw = drainRaw(d, 0.01);
  bool kick = false, snare = false;
  for (auto& m : raw)
    if (m.bytes.size() == 3 && (m.bytes[0] & 0xF0) == 0x90) {
      if (m.bytes[0] == 0x9F && m.bytes[1] == 53) kick = true;  // kick: channel 16, note 53
    }
  CHECK(kick);
  (void)snare;
  // step 4 is the snare on channel 2 (index 1): 4 sixteenths = 0.5 s
  d.advance(0.55);
  raw = drainRaw(d, 0.55);
  bool sn = false;
  for (auto& m : raw) if (m.bytes.size() == 3 && m.bytes[0] == 0x91 && m.bytes[1] == 50) sn = true;
  CHECK(sn);
}

TEST_CASE("device: two instances never share state and are deterministic per seed") {
  VirtualConfig a, b;
  a.seed = 1; b.seed = 2;
  VirtualOpz x(a), y(b), x2(a);
  CHECK(x.bank() == x2.bank());
  CHECK(x.bank() != y.bank());
  x.turnKnob(0, 0, 9);
  CHECK(x.bank() != x2.bank());
}
