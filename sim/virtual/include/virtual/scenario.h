// SPDX-License-Identifier: MIT
// Scenario scripts (tests/scenarios/*.scn): a tiny line-based DSL that drives the VirtualOpz and the link, and
// asserts on the Companion's state. Grammar and command list: docs/testing.md.
//
//   # comment
//   config <key> <value...>        before the first `at`: mtu, mode, seed, tempo, latency, fixed, tail, ...
//   at <seconds> <command...>      do something at that virtual time
//   expect <what> <args...>        check, at the next `at` time (just before it runs) or at the end
//   at <seconds> expect ...        check at exactly that time
#pragma once
#include <functional>
#include <set>
#include <string>
#include <vector>

#include "virtual/rig.h"

namespace opz::sim {

struct ScnLine {
  double at = 0;
  int lineNo = 0;
  bool expect = false;
  bool pinned = false;            // `at T expect ...`: check exactly at T
  std::vector<std::string> args;  // command words (first = verb)
};

struct Scenario {
  std::string name, description;
  std::vector<std::pair<std::string, std::vector<std::string>>> config;
  std::vector<ScnLine> lines;

  static bool parse(const std::string& text, Scenario& out, std::string& err);
  static bool load(const std::string& path, Scenario& out, std::string& err);
  // Applies `config` directives to a RigConfig. `fixed` = true when the scenario pins its transport
  // (tests otherwise rerun the scenario over several transports).
  void applyTo(RigConfig& rc) const;
  bool fixedTransport() const;
  double tail() const;  // extra simulated time after the last line
};

struct ScnResult {
  bool ok = true;
  int expects = 0, commands = 0;
  double endTime = 0;
  std::vector<std::string> failures;  // "file:line: message"
  std::set<int> hostIds;              // ids of every frame the Companion sent
  bool stopped = false;              // frame limit reached before the end of the script
};

class ScenarioRunner {
 public:
  explicit ScenarioRunner(Rig& rig) : rig_(rig) {}
  // Optional hook for `expect ui ...` lines (set by the code that owns a ui::Ui).
  std::function<bool(const std::vector<std::string>& args, std::string& message)> uiExpect;
  // A frame observer may interrupt virtual time without losing earlier failures or the TX audit.
  struct Stop {};
  ScnResult run(const Scenario& s);

 private:
  bool command(const ScnLine& l, std::string& err);
  bool check(const ScnLine& l, std::string& err);
  Rig& rig_;
  uint8_t marked_[16] = {};
};

// Names accepted by the DSL.
int parseTrack(const std::string& s);   // 0-15 or kick..motion; -1 on error
int parseParam(const std::string& s);   // 0-17 or p1..note_style; -1 on error

}  // namespace opz::sim
