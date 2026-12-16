// SPDX-License-Identifier: MIT
// TEST FIXTURE (not the virtual OP-Z): hand-built OpzState values for screenshots and visual tests.
// Bank bytes follow docs/research/protocol.md section 5; nothing here talks to a device.
#pragma once
#include <memory>
#include <vector>
#include "opz/companion.h"

namespace opz_fixture {

int scenarioCount();
const char* scenarioName(int index);

class SampleWorld {
 public:
  SampleWorld();
  // Rebuilds the state for scenario `index`; `*now` receives the scenario's time (seconds).
  const opz::OpzState& build(int index, double* now);

 private:
  std::vector<uint8_t> bank_;
  opz::OpzState st_;
};

}  // namespace opz_fixture
