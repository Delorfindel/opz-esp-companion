// SPDX-License-Identifier: MIT
#include <algorithm>
#include <vector>
#include "doctest.h"
#include "gfx/canvas.h"
#include "sample_states.h"
#include "ui/ui.h"

TEST_CASE("C6 diagonal strokes have fractional edge coverage and symmetric endpoints") {
  std::vector<uint16_t> px(320*170);
  ui::Canvas c({px.data(), 320, 170});
  c.line(20.3f, 18.1f, 170.7f, 75.4f, 1.65f, 0xffff);
  const auto forward = px;
  CHECK(std::count_if(px.begin(), px.end(), [](auto p) { return p && p != 0xffff; }) > 100);
  c.clear(0);
  c.line(170.7f, 75.4f, 20.3f, 18.1f, 1.65f, 0xffff);
  CHECK(px == forward);
}

TEST_CASE("C6 SPI windows reproduce the full native frame including the final partial tile") {
  constexpr int w = 320, h = 170;
  std::vector<uint16_t> px(w*h), panel(w*h, 0xabcd);
  ui::Ui display({px.data(), w, h});
  opz_fixture::SampleWorld world;
  for (int i = 0; i < opz_fixture::scenarioCount(); ++i) {
    INFO(opz_fixture::scenarioName(i));
    double now;
    const auto& state = world.build(i, &now);
    for (double t : {now, now + .25, now + .28}) {
      const bool changed = display.update(state, t);
      int n;
      const auto* rects = display.dirtyRects(n);
      CHECK(changed == (n > 0));
      for (int j = 0; j < n; ++j) {
        const auto& d = rects[j];
        REQUIRE((0 <= d.x0 && d.x0 < d.x1 && d.x1 <= w));
        REQUIRE((0 <= d.y0 && d.y0 < d.y1 && d.y1 <= h));
        CHECK(((d.y0 | d.y1) & 1) == 0);
        for (int y = d.y0; y < d.y1; ++y)
          std::copy_n(px.data() + y*w + d.x0, d.x1 - d.x0, panel.data() + y*w + d.x0);
      }
      REQUIRE(panel == px);
    }
  }
}
