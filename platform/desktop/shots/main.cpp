// SPDX-License-Identifier: MIT
// opz_shots OUTDIR [WxH ...]: renders every fixture scenario to PNG and prints render times.
#include <chrono>
#include <cstdio>
#include <string>
#include <vector>
#include "png_writer.h"
#include "sample_states.h"
#include "ui/ui.h"

static int run(const std::string& dir, int w, int h) {
  opz_fixture::SampleWorld world;
  int failed = 0;
  std::vector<uint16_t> px((size_t)w * h);
  double worst = 0, total = 0;
  for (int i = 0; i < opz_fixture::scenarioCount(); i++) {
    double now = 0;
    const opz::OpzState& st = world.build(i, &now);
    ui::Ui ui({px.data(), w, h});
    auto t0 = std::chrono::steady_clock::now();
    ui.update(st, now);
    auto t1 = std::chrono::steady_clock::now();
    const double ms = std::chrono::duration<double, std::milli>(t1 - t0).count();
    worst = ms > worst ? ms : worst;
    total += ms;
    const std::string path = dir + "/" + opz_fixture::scenarioName(i) + ".png";
    if (!opz_desktop::writePng565(path.c_str(), px.data(), w, h)) { fprintf(stderr, "cannot write %s\n", path.c_str()); failed++; }
    printf("%dx%d %-18s %.3f ms\n", w, h, opz_fixture::scenarioName(i), ms);
  }
  printf("%dx%d: mean %.3f ms, worst %.3f ms over %d scenes\n", w, h, total / opz_fixture::scenarioCount(), worst, opz_fixture::scenarioCount());
  return failed;
}

int main(int argc, char** argv) { return opz_desktop::runCaptures(argc, argv, run); }
