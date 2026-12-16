// SPDX-License-Identifier: MIT
// Fault injection, determinism, isolation (threads) and the long soak.
#include <atomic>
#include <cstdlib>
#include <thread>

#include "chaos.h"
#include "support.h"

using namespace opz::sim;

namespace {
void settleAndCheck(Rig& rig, itest::Chaos& chaos, const char* what) {
  // fault-free window: restore the link, force a refetch with a type-2 edit (a lost $0E or $02 tail cannot be
  // detected by the protocol itself), wiggle every control once, wait for quiescence
  rig.link().config().down = rig.link().config().up = FaultSpec();
  chaos.restoreLink();
  rig.advanceBy(15);
  rig.dev().replacePattern(0);
  chaos.settlePanel();
  rig.advanceBy(45);
  const opz::OpzState& s = rig.state();
  INFO(what << ": phase " << opz::phaseName(s.phase) << " refetches " << s.stats.refetches << " banks " << s.stats.banksReceived);
  CHECK(s.phase == opz::ConnectionPhase::Connected);
  CHECK(rig.bankMatches());
  VirtualOpz& d = rig.dev();
  CHECK(s.panel.track == d.track());
  CHECK(s.panel.page == d.page());
  CHECK(s.panel.playing == d.playing());
  CHECK_FALSE(s.panel.recording);
  CHECK_FALSE(s.panel.mixerKey);
  CHECK_FALSE(s.panel.projectKey);
  CHECK_FALSE(s.panel.tempoKey);
  CHECK_FALSE(s.panel.trackKey);
  CHECK_FALSE(s.panel.screenKey);
  CHECK_FALSE(s.panel.shift);
  CHECK(s.panel.heldStep == -1);
  for (int t = 0; t < 16; t++) CHECK(s.panel.levels[t] == d.level(t));
}
}  // namespace

TEST_CASE("link: fault injection is deterministic per seed and actually injects") {
  auto run = [](uint64_t seed) {
    RigConfig c;
    c.setSeed(seed);
    c.link.down = c.link.up = FaultSpec::uniform(0.05);
    Rig r(c);
    r.link().linkUp(0);
    r.advanceTo(40);
    LinkStats st = r.link().stats();
    return std::make_tuple(st.packetsDown, st.dropped, st.corrupted, st.duplicated, st.delayed, r.state().revision, r.state().stats.framesIn);
  };
  auto a = run(7), b = run(7), c = run(8);
  CHECK(a == b);
  CHECK(a != c);
  CHECK(std::get<1>(a) > 0);
  CHECK(std::get<2>(a) > 0);
  CHECK(std::get<3>(a) > 0);
  CHECK(std::get<4>(a) > 0);
}

TEST_CASE("link: BLE packets never exceed MTU-3 and plain chunks never exceed the chunk size") {
  RigConfig c;
  c.link.mtu = 23;
  Rig r(c);
  r.link().linkUp(0);
  r.advanceTo(8);
  // 20 bytes per packet: a 218-byte part needs 11+ packets, so packetsDown is far above the frame count
  CHECK(r.link().stats().packetsDown > r.state().stats.framesIn);
  CHECK(r.link().decoderStats().malformed == 0);
  CHECK(r.state().phase == opz::ConnectionPhase::Connected);
}

TEST_CASE("link: delayed packets reorder and the engine survives") {
  RigConfig c;
  c.setSeed(11);
  c.link.down.delay = 0.05;
  c.link.down.delayMax = 0.2;
  Rig r(c);
  r.link().linkUp(0);
  r.advanceTo(60);
  CHECK(r.link().stats().delayed > 0);
  r.link().config().down = FaultSpec();
  r.dev().replacePattern(1);
  r.advanceBy(30);
  CHECK(r.state().phase == opz::ConnectionPhase::Connected);
  CHECK(r.bankMatches());
}

TEST_CASE("isolation: independent sessions run on parallel threads with different seeds") {
  const int N = 8;
  std::atomic<int> ok{0};
  std::vector<std::string> failures(N);
  std::vector<std::thread> th;
  std::vector<uint32_t> revisions(N, 0);
  for (int i = 0; i < N; i++)
    th.emplace_back([&, i] {
      opz_desktop::SessionConfig sc;
      sc.rig.setSeed((uint64_t)i + 1);
      sc.rig.link.mtu = (i % 2) ? 23 : 185;
      sc.rig.link.mode = (i % 4 == 3) ? LinkMode::Plain : LinkMode::Ble;
      sc.rig.link.down = sc.rig.link.up = FaultSpec::uniform(0.005);
      opz_desktop::Session s(sc);
      s.rig().link().linkUp(0);
      itest::ChaosOptions co;
      co.projectSwitch = i % 2 == 0;
      itest::Chaos chaos(s.rig(), (uint64_t)i + 100, co);
      chaos.run(90);
      s.rig().link().config().down = s.rig().link().config().up = FaultSpec();
      chaos.restoreLink();
      s.rig().advanceBy(15);
      s.dev().replacePattern(0);
      chaos.settlePanel();
      s.rig().advanceBy(45);
      bool good = s.state().phase == opz::ConnectionPhase::Connected && s.rig().bankMatches() && s.renders() > 0 && s.frames() > 100;
      if (!good) failures[i] = "session " + std::to_string(i) + " phase " + opz::phaseName(s.state().phase);
      revisions[i] = s.state().revision;
      if (good) ok++;
    });
  for (auto& t : th) t.join();
  for (auto& f : failures) CHECK_MESSAGE(f.empty(), f);
  CHECK(ok == N);
  // different seeds really produced different universes
  bool differ = false;
  for (int i = 1; i < N; i++) differ |= revisions[i] != revisions[0];
  CHECK(differ);
}

namespace {
// Random use for `seconds` of virtual time over a faulty BLE link at MTU 23, then a fault-free settle window.
void runSoak(double faultRate, double seconds, uint64_t seed, double minAvailability, size_t minBanks) {
  opz_desktop::SessionConfig sc;
  sc.rig.setSeed(seed);
  sc.rig.link.mode = LinkMode::Ble;
  sc.rig.link.mtu = 23;
  sc.rig.link.down = sc.rig.link.up = FaultSpec::uniform(faultRate);
  opz_desktop::Session s(sc);
  Rig& rig = s.rig();
  rig.link().linkUp(0);
  itest::Chaos chaos(rig, seed * 101);
  uint32_t lastRev = 0;
  double connectedTime = 0;
  for (double t = 5; t <= seconds; t += 5) {
    chaos.run(t);
    CHECK(s.state().revision >= lastRev);  // monotonic counter; no wrap in 10 minutes
    lastRev = s.state().revision;
    if (s.state().phase == opz::ConnectionPhase::Connected) connectedTime += 5;
  }
  const LinkStats ls = rig.link().stats();
  if (faultRate >= 0.005) {
    CHECK(ls.dropped > 50);
    CHECK(ls.corrupted > 20);
    CHECK(ls.packetsDown > 5000);
  }
  settleAndCheck(rig, chaos, "soak");
  const opz::SyncStats& st = rig.state().stats;
  MESSAGE("soak " << faultRate * 100 << "%: " << seconds << " s virtual, Connected " << (int)(100 * connectedTime / seconds) << "% of the time, packets down "
          << ls.packetsDown << " up " << ls.packetsUp << ", dropped " << ls.dropped << " corrupted " << ls.corrupted << " dup " << ls.duplicated
          << " delayed " << ls.delayed << ", banks " << st.banksReceived << " requests " << st.bankRequests << " refetches " << st.refetches
          << ", frames in " << st.framesIn << " malformed " << st.malformedFrames << " unknown " << st.unknownFrames << ", UI renders "
          << s.renders() << " / frames " << s.frames());
  CHECK(connectedTime >= seconds * minAvailability);
  CHECK(st.banksReceived >= minBanks);
  CHECK(s.renders() > 100);
  // the Companion never sent anything but the read-only session messages
  for (auto& f : rig.link().hostFrames()) {
    REQUIRE(f.size() > 5);
    int id = f[5];
    CHECK((id == 0x00 || id == 0x08 || id == 0x0B || id == 0x0F));
  }
}
double soakSeconds() {
  if (const char* e = std::getenv("OPZ_SOAK_SECONDS")) return std::atof(e);
  return 600;
}
}  // namespace

// A lost bank part restarts the whole transfer (the unit has no per-part retry), so at 1% loss per 20-byte packet
// almost no transfer completes: availability is tiny, but the engine must never crash and must converge afterwards.
TEST_CASE("soak: 10 virtual minutes of random use, 1% packet faults at MTU 23: recovers and bank equals the unit's") {
  runSoak(0.01, soakSeconds(), 42, 0.0, 2);
}

TEST_CASE("soak: 10 virtual minutes with 0.05% packet faults: stays mostly connected and bank equals the unit's") {
  runSoak(0.0005, soakSeconds(), 43, 0.3, 4);
}

TEST_CASE("fuzz: random frames and BLE packets from the device side never break the session") {
  RigConfig c;
  c.setSeed(77);
  Rig rig(c);
  rig.link().linkUp(0);
  rig.advanceTo(12);
  REQUIRE(rig.state().phase == opz::ConnectionPhase::Connected);
  Rng r(1234);
  static const uint8_t ids[] = {0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x09, 0x0A, 0x0C, 0x0E, 0x10, 0x11, 0x12, 0x13, 0x14, 0x1B, 0x34, 0x53, 0x70, 0x71, 0x7F};
  for (int i = 0; i < 4000; i++) {
    int kind = (int)r.below(10);
    if (kind < 6) {  // well-framed SysEx with a random id and payload (mostly short: sizes the parsers care about)
      uint8_t id = r.chance(0.8) ? ids[r.below(sizeof ids)] : (uint8_t)r.below(128);
      size_t n = r.chance(0.7) ? r.below(24) : r.below(400);
      Bytes p(n);
      for (auto& b : p) b = (uint8_t)r.below(256);
      rig.dev().sendFrame(id, p);
    } else if (kind < 8) {  // raw MIDI junk
      Bytes b(r.below(30) + 1);
      for (auto& x : b) x = (uint8_t)r.below(256);
      rig.dev().sendRaw(b);
    } else {  // random BLE packets straight onto the host side
      Bytes b(r.below(24) + 1);
      for (auto& x : b) x = (uint8_t)r.below(256);
      rig.link().injectToHost(b, rig.now() + 0.016);
    }
    if (i % 5 == 0) rig.advanceBy(0.02);
  }
  rig.advanceBy(2);
  // clean barrier: force a refetch, then expect full convergence
  rig.dev().replacePattern(0);
  rig.advanceBy(120);
  const opz::OpzState& s = rig.state();
  INFO("phase " << opz::phaseName(s.phase) << " requests " << s.stats.bankRequests << " malformed " << s.stats.malformedFrames);
  CHECK(s.phase == opz::ConnectionPhase::Connected);
  CHECK(rig.bankMatches());
  CHECK(s.stats.malformedFrames + s.stats.unknownFrames > 100);
}
