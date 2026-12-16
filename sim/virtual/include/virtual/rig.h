// SPDX-License-Identifier: MIT
// A complete headless session: VirtualOpz <-> VirtualLink <-> Companion with its storage buffers, driven by a
// virtual clock. No UI here (platform/desktop/common/session.h adds ui::Ui on top). One Rig = one isolated
// universe: no shared mutable state, so any number can run on separate threads.
#pragma once
#include <functional>
#include <memory>

#include "virtual/link.h"
#include "virtual/virtual_opz.h"

namespace opz::sim {

struct RigConfig {
  VirtualConfig device;
  LinkConfig link;
  double tickPeriod = 0.02;       // Companion::tick cadence (the firmware runs >= 20 Hz)
  double quantum = 0.005;         // transport resolution
  double frameInterval = 1.0 / 30;  // cadence of the frame hook (UI)
  void setSeed(uint64_t s) { device.seed = s; link.seed = s; }
};

class Rig {
 public:
  explicit Rig(const RigConfig& cfg = RigConfig());
  Rig(const Rig&) = delete;
  Rig& operator=(const Rig&) = delete;

  VirtualOpz& dev() { return dev_; }
  VirtualLink& link() { return link_; }
  Companion& comp() { return comp_; }
  const OpzState& state() const { return comp_.state(); }
  double now() const { return now_; }
  const RigConfig& config() const { return cfg_; }

  void advanceTo(double t);
  void advanceBy(double dt) { advanceTo(now_ + dt); }
  // Called at the frame cadence with the current time (the UI renders here).
  std::function<void(double)> frameHook;
  // True when the Companion's replica bank equals the device's bank, byte for byte.
  bool bankMatches() const;

 private:
  RigConfig cfg_;
  std::vector<uint8_t> bank_, scratch_, compressed_, sysex_;
  VirtualOpz dev_;
  VirtualLink link_;
  Companion comp_;
  double now_ = 0, nextTick_ = 0, nextFrame_ = 0;
};

}  // namespace opz::sim
