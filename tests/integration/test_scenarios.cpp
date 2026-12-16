// SPDX-License-Identifier: MIT
// Runs every tests/scenarios/*.scn over several transports and asserts on Companion state and the UI layer.
#include "support.h"

using namespace opz::sim;

namespace {
std::set<int> g_hostIds;  // ids the Companion sent across all scenarios (single-threaded test run)
}

TEST_CASE("scenarios: every .scn file parses") {
  auto files = itest::scenarioFiles();
  REQUIRE(files.size() >= 20);
  for (auto& f : files) {
    Scenario s;
    std::string err;
    INFO(f << ": " << err);
    CHECK(Scenario::load(f, s, err));
    CHECK(!s.lines.empty());
  }
}

TEST_CASE("scenarios: all scenarios x transports") {
  for (auto& f : itest::scenarioFiles()) {
    Scenario s;
    std::string err;
    REQUIRE_MESSAGE(Scenario::load(f, s, err), err);
    std::vector<itest::Transport> ts;
    if (s.fixedTransport()) ts.push_back({"fixed", LinkMode::Ble, 23, 0, false});
    else ts = itest::transports();
    for (auto& t : ts) {
      opz_desktop::SessionConfig sc;
      sc.rig.link.seed = 1;
      if (!s.fixedTransport()) {
        sc.rig.link.mode = t.mode;
        sc.rig.link.mtu = t.mtu;
        sc.rig.link.plainChunk = t.plainChunk;
        sc.rig.link.randomMtu = t.randomMtu;
      }
      s.applyTo(sc.rig);
      opz_desktop::Session session(sc);
      ScnResult r = session.runScenario(s);
      std::string all;
      for (auto& m : r.failures) all += "\n  " + m;
      INFO(s.name << " [" << std::string(t.name) << "] failures:" << all);
      CHECK(r.ok);
      CHECK(r.expects > 0);
      // the UI layer rendered something and stayed alive
      CHECK(session.frames() > 10);
      CHECK(session.renders() >= 1);
      g_hostIds.insert(r.hostIds.begin(), r.hostIds.end());
    }
  }
}

TEST_CASE("audit: the Companion only ever sends $00 $08 $0B $0F") {
  // runs after the scenario test case (doctest runs cases in file order); an empty set would be a vacuous pass
  REQUIRE(!g_hostIds.empty());
  for (int id : g_hostIds) {
    INFO("host frame id " << id);
    CHECK((id == 0x00 || id == 0x08 || id == 0x0B || id == 0x0F));
  }
  CHECK(g_hostIds.count(0x00));
  CHECK(g_hostIds.count(0x0B));
  CHECK(g_hostIds.count(0x08));
}

TEST_CASE("scenario flags without values configure the virtual link and device") {
  Scenario s;
  std::string err;
  REQUIRE(Scenario::parse("config randommtu\nconfig bumptransfer\nat 0 link up", s, err));
  RigConfig cfg;
  s.applyTo(cfg);
  CHECK(cfg.link.randomMtu);
  CHECK(cfg.device.bumpTransferOnRestart);
}

TEST_CASE("scenario checks reject unknown counters and invalid step positions") {
  Scenario s;
  std::string err;
  REQUIRE(Scenario::parse("expect stat x < 0\nexpect playhead kick 17", s, err));
  Rig rig;
  auto result = ScenarioRunner(rig).run(s);
  CHECK(result.failures.size() == 2);
}

TEST_CASE("desktop checks the rendered screen even without an external router") {
  Scenario s;
  std::string err;
  REQUIRE(Scenario::parse("at 0.1 expect ui screen Connection\nat 0.2 expect ui screen Mixer", s, err));
  opz_desktop::Session session;
  const auto result = session.runScenario(s);
  CHECK(result.expects == 2);
  REQUIRE(result.failures.size() == 1);
  CHECK(result.failures.front().find("Mixer") != std::string::npos);
}

TEST_CASE("bad scenario arguments fail on their own line without mutating the device") {
  Scenario s;
  std::string err;
  CHECK_FALSE(Scenario::parse("at inf play", s, err));
  REQUIRE(Scenario::parse("at 0 track lead\nat 0 track\nat 0 track bass bad\nat 0 raw 7f*-1", s, err));
  Rig rig;
  const auto result = ScenarioRunner(rig).run(s);
  CHECK(result.failures.size() == 3);
  CHECK(rig.dev().track() == 5);
}

TEST_CASE("a frame limit preserves earlier scenario failures and the host audit") {
  Scenario s;
  std::string err;
  REQUIRE(Scenario::parse("at 0 link up\nat 0 expect phase Connected\nat 10 play", s, err));
  Rig rig;
  rig.frameHook = [](double t) { if (t >= 1) throw ScenarioRunner::Stop{}; };
  const auto result = ScenarioRunner(rig).run(s);
  CHECK(result.stopped);
  CHECK_FALSE(result.ok);
  CHECK(result.failures.size() == 1);
  CHECK(result.hostIds.count(0));
  CHECK_FALSE(rig.dev().playing());
}
