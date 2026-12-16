// SPDX-License-Identifier: MIT
#include "session.h"

#include <cctype>
#include <cstdlib>

namespace opz_desktop {

Session::Session(const SessionConfig& cfg)
    : width_(cfg.width), height_(cfg.height), rig_(cfg.rig), fb_((size_t)width_ * height_, 0), ui_(framebuffer()) {
  rig_.frameHook = [this](double now) {
    frames_++;
    renderNow();
    if (observer) observer(now);
  };
}

bool Session::renderNow() {
  bool r = ui_.update(rig_.state(), rig_.now());
  if (r) renders_++;
  return r;
}

namespace {
std::string lower(std::string s) {
  for (auto& c : s) c = (char)std::tolower((unsigned char)c);
  return s;
}
bool yes(const std::string& s) { std::string l = lower(s); return l == "yes" || l == "on" || l == "true" || l == "1"; }
}  // namespace

opz::sim::ScnResult Session::runScenario(const opz::sim::Scenario& s) {
  opz::sim::ScenarioRunner runner(rig_);
  runner.uiExpect = [this](const std::vector<std::string>& a, std::string& err) {
    const auto& m = model();
    auto eq = [&](long got, long want, const char* what) {
      if (got == want) return true;
      err = std::string("ui ") + what + " is " + std::to_string(got) + ", wanted " + std::to_string(want);
      return false;
    };
    if (a.empty()) { err = "empty ui expectation"; return false; }
    if (a[0] == "rendered") { if (renders_ == 0) err = "no frame was ever rendered"; return renders_ > 0; }
    if (a.size() < 2) { err = "ui expectation needs a value"; return false; }
    if (a[0] == "phase" || a[0] == "screen") {
      const std::string got = a[0] == "phase" ? opz::phaseName(m.phase) : ui_.screenName();
      if (lower(got) == lower(a[1])) return true;
      err = "ui " + a[0] + " is " + got + ", wanted " + a[1];
      return false;
    }
    if (a[0] == "live") return eq(m.live, yes(a[1]), "live");
    if (a[0] == "playing") return eq(m.playing, yes(a[1]), "playing");
    if (a[0] == "recording") return eq(m.recording, yes(a[1]), "recording");
    if (a[0] == "track") return eq(m.track, std::atoi(a[1].c_str()), "track");
    if (a[0] == "page") return eq(m.page, std::atoi(a[1].c_str()), "page");
    if (a[0] == "key" && a.size() >= 3) {
      std::string k = lower(a[1]);
      bool got = k == "mixer" ? m.mixerKey : k == "project" ? m.projectKey : k == "tempo" ? m.tempoKey
               : k == "track" ? m.trackKey : k == "screen" ? m.screenKey : m.shift;
      return eq(got, yes(a[2]), k.c_str());
    }
    err = "unknown ui expectation " + a[0];
    return false;
  };
  return runner.run(s);
}

}  // namespace opz_desktop
