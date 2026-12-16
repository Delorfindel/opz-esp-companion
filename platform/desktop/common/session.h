// SPDX-License-Identifier: MIT
// Desktop wiring helper: one isolated universe = VirtualOpz + VirtualLink + Companion + storage buffers (sim::Rig)
// + ui::Ui rendering into its own RGB565 framebuffer. Used by opz_sim, the integration tests and (later) opz_shots.
#pragma once
#include <functional>
#include <string>
#include <vector>

#include "ui/model.h"
#include "ui/ui.h"
#include "virtual/rig.h"
#include "virtual/scenario.h"

namespace opz_desktop {

struct SessionConfig {
  opz::sim::RigConfig rig;
  int width = 536, height = 240;
};

class Session {
 public:
  explicit Session(const SessionConfig& cfg = SessionConfig());
  Session(const Session&) = delete;
  Session& operator=(const Session&) = delete;

  opz::sim::Rig& rig() { return rig_; }
  opz::sim::VirtualOpz& dev() { return rig_.dev(); }
  const opz::OpzState& state() const { return rig_.state(); }
  ui::Ui& ui() { return ui_; }
  ui::Framebuffer framebuffer() { return {fb_.data(), width_, height_}; }
  const std::vector<uint16_t>& pixels() const { return fb_; }
  double now() const { return rig_.now(); }

  // Advances virtual time; the UI renders at the rig's frame cadence (~30 Hz) when something changed.
  void step(double now) { rig_.advanceTo(now); }
  // Renders one frame right now (used by headless dumps).
  bool renderNow();

  const ui::UiModel& model() const { return ui_.model(); }
  uint32_t frames() const { return frames_; }    // frame hook calls
  uint32_t renders() const { return renders_; }  // Ui::update returned true
  // Called after rendering a frame at this virtual time.
  std::function<void(double)> observer;

  opz::sim::ScnResult runScenario(const opz::sim::Scenario& s);

 private:
  const int width_, height_;
  opz::sim::Rig rig_;
  std::vector<uint16_t> fb_;
  ui::Ui ui_;
  uint32_t frames_ = 0, renders_ = 0;
};

}  // namespace opz_desktop
