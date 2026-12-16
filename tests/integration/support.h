// SPDX-License-Identifier: MIT
// Shared helpers of the integration tests.
#pragma once
#include <algorithm>
#include <filesystem>
#include <set>
#include <string>
#include <vector>

#include "doctest.h"
#include "session.h"
#include "virtual/scenario.h"

namespace itest {

inline std::string scenarioDir() { return std::string(OPZ_SOURCE_DIR) + "/tests/scenarios"; }

inline std::vector<std::string> scenarioFiles() {
  std::vector<std::string> v;
  for (auto& e : std::filesystem::directory_iterator(scenarioDir()))
    if (e.path().extension() == ".scn") v.push_back(e.path().string());
  std::sort(v.begin(), v.end());
  return v;
}

struct Transport {
  const char* name;
  opz::sim::LinkMode mode;
  size_t mtu;
  size_t plainChunk;
  bool randomMtu;
};
inline const std::vector<Transport>& transports() {
  static const std::vector<Transport> t = {
      {"ble-mtu23", opz::sim::LinkMode::Ble, 23, 0, false},
      {"ble-mtu185-random", opz::sim::LinkMode::Ble, 185, 0, true},
      {"plain-whole", opz::sim::LinkMode::Plain, 23, 0, false},
      {"plain-chunk1", opz::sim::LinkMode::Plain, 23, 1, false},
  };
  return t;
}

}  // namespace itest
