// SPDX-License-Identifier: MIT
// Golden framebuffer hashes of every fixture scenario at three sizes (tests/visual/golden.txt).
// OPZ_UPDATE_GOLDEN=1 rewrites the file.
#include <cstdio>
#include <cstdlib>
#include <map>
#include <string>
#include <vector>
#include "doctest.h"
#include "sample_states.h"
#include "ui/ui.h"

namespace {
const int kSizes[][2] = {{536, 240}, {368, 448}, {600, 450}};

uint32_t fnv(const std::vector<uint16_t>& v) {
  uint32_t h = 2166136261u;
  for (uint16_t p : v) { h ^= p & 255; h *= 16777619u; h ^= p >> 8; h *= 16777619u; }
  return h;
}
std::string goldenPath() { return std::string(OPZ_SOURCE_DIR) + "/tests/visual/golden.txt"; }
}  // namespace

TEST_CASE("visual: golden hashes and layout sanity") {
  opz_fixture::SampleWorld world;
  std::map<std::string, uint32_t> golden, now_;
  if (FILE* f = fopen(goldenPath().c_str(), "r")) {
    char key[128];
    unsigned h;
    while (fscanf(f, "%127s %x", key, &h) == 2) golden[key] = h;
    fclose(f);
  }
  const bool update = getenv("OPZ_UPDATE_GOLDEN") != nullptr;
  for (auto& sz : kSizes) {
    const int w = sz[0], h = sz[1];
    for (int i = 0; i < opz_fixture::scenarioCount(); i++) {
      double now;
      const opz::OpzState& st = world.build(i, &now);
      std::vector<uint16_t> px((size_t)w * h);
      ui::Ui ui({px.data(), w, h});
      CHECK(ui.update(st, now));
      const std::string key = std::to_string(w) + "x" + std::to_string(h) + "/" + opz_fixture::scenarioName(i);
      now_[key] = fnv(px);
      // layout sanity: a 2 px border and the rounded-corner boxes stay black
      int lit = 0;
      for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) {
          const bool edge = x < 2 || y < 2 || x >= w - 2 || y >= h - 2;
          const bool corner = (x < 8 || x >= w - 8) && (y < 8 || y >= h - 8);
          if ((edge || corner) && px[(size_t)y * w + x]) lit++;
        }
      INFO(key);
      CHECK(lit == 0);
      if (!update && golden.count(key)) CHECK_MESSAGE(golden[key] == now_[key], key, " changed");
      else if (!update) FAIL_CHECK("no golden for " << key << " (run with OPZ_UPDATE_GOLDEN=1)");
    }
  }
  if (update) {
    FILE* f = fopen(goldenPath().c_str(), "w");
    REQUIRE(f);
    for (auto& kv : now_) fprintf(f, "%s %08x\n", kv.first.c_str(), kv.second);
    fclose(f);
  }
}
