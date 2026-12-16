// SPDX-License-Identifier: MIT
// Seeded random user: drives a VirtualOpz (and optionally the link) like a person fiddling with the unit.
#pragma once
#include <cmath>

#include "virtual/rig.h"

namespace itest {

struct ChaosOptions {
  bool linkDrops = true;       // drop and restore the link now and then
  bool projectSwitch = true;   // switch project (forces a refetch)
  bool replace = true;         // type-2 pattern replacement edits
  bool loseEdits = true;       // timestamp gaps
  double meanGap = 0.4;        // mean seconds between actions
};

class Chaos {
 public:
  Chaos(opz::sim::Rig& r, uint64_t seed, ChaosOptions o = ChaosOptions()) : rig_(r), rng_(seed * 6364136223846793005ULL + 1442695040888963407ULL), o_(o) {
    nextAct_ = rig_.now() + gap();
    nextLink_ = rig_.now() + 60 + rng_.unit() * 60;
  }
  // Advance virtual time to `until`, acting as we go.
  void run(double until) {
    while (rig_.now() < until) {
      rig_.advanceBy(0.05);
      double now = rig_.now();
      if (down_ && now >= upAt_) { rig_.link().linkUp(now); down_ = false; }
      if (!down_ && o_.linkDrops && now >= nextLink_) {
        rig_.link().linkDown(now);
        down_ = true;
        upAt_ = now + 0.5 + rng_.unit() * 8;
        nextLink_ = upAt_ + 40 + rng_.unit() * 60;
      }
      while (now >= nextAct_) { act(); nextAct_ += gap(); }
    }
  }
  // Put every control into a known state with clean, explicit actions (a person wiggling each control).
  void settlePanel() {
    auto& d = rig_.dev();
    d.stop();
    d.record(false);
    d.holdKey(opz::sim::PanelKey::Mixer, false);
    d.holdKey(opz::sim::PanelKey::Project, false);
    d.holdKey(opz::sim::PanelKey::Tempo, false);
    d.holdKey(opz::sim::PanelKey::Track, false);
    d.holdKey(opz::sim::PanelKey::Screen, false);
    d.holdStep(-1);
    d.shift(true);
    d.shift(false);  // a full $06 with everything released
    d.setPage(d.page());
    d.selectTrack(d.track());
    for (int t = 0; t < 16; t++) d.setMixerLevel(t, d.level(t));
  }
  bool linkDown() const { return down_; }
  void restoreLink() {
    if (down_) { rig_.link().linkUp(rig_.now()); down_ = false; }
  }

 private:
  double gap() { return -std::log(1.0 - rng_.unit() * 0.999) * o_.meanGap; }
  void act() {
    using opz::sim::PanelKey;
    auto& d = rig_.dev();
    int t = rng_.range(0, 15);
    switch (rng_.below(100)) {
      case 0 ... 11: d.selectTrack(t, rng_.range(-2, 2)); break;
      case 12 ... 31: {
        int n = rng_.chance(0.1) ? rng_.range(20, 200) : rng_.range(1, 6);
        int p = rng_.range(0, 17), v = rng_.range(0, 255);
        for (int i = 0; i < n; i++) d.turnKnob(t, p, std::min(255, std::max(0, v + i)));
        break;
      }
      case 32 ... 36: d.setPage(rng_.range(0, 3)); break;
      case 37 ... 42: d.holdKey((PanelKey)rng_.range(0, 4), rng_.chance(0.5)); break;
      case 43 ... 46: d.holdStep(rng_.chance(0.3) ? -1 : rng_.range(0, 15)); break;
      case 47 ... 49: d.record(rng_.chance(0.5)); break;
      case 50 ... 54: d.shift(rng_.chance(0.5)); break;
      case 55 ... 60: d.setMixerLevel(t, rng_.range(0, 255)); break;
      case 61 ... 66: d.mute(t, rng_.range(0, 2)); break;
      case 67 ... 74: d.setStepNote(t, rng_.range(0, 15), rng_.range(0, 3), rng_.range(20, 100), rng_.range(1, 127)); break;
      case 75 ... 78: d.clearStep(t, rng_.range(0, 15)); break;
      case 79 ... 80: if (o_.replace && rng_.chance(0.5)) d.replacePattern(rng_.range(0, 15)); break;
      case 81 ... 83: d.selectPattern(rng_.range(0, 15)); break;
      case 84 ... 87: if (rng_.chance(0.5)) d.play(); else d.stop(); break;
      case 88 ... 89: d.setTempo(rng_.range(60, 180)); break;
      case 90: if (o_.projectSwitch && rng_.chance(0.3)) d.switchProject(rng_.range(0, 9)); break;
      case 91 ... 94: d.sendNote(t, rng_.range(30, 90), rng_.range(1, 127), 0.1); break;
      case 95: if (o_.loseEdits) d.loseEdit(); break;
      case 96 ... 97: {
        d.beginEdits();
        for (int i = rng_.range(2, 6); i > 0; i--) d.setStepNote(t, rng_.range(0, 15), 0, rng_.range(20, 100), 90);
        d.endEdits();
        break;
      }
      default: break;
    }
  }

  opz::sim::Rig& rig_;
  opz::sim::Rng rng_;
  ChaosOptions o_;
  double nextAct_ = 0, nextLink_ = 0, upAt_ = 0;
  bool down_ = false;
};

}  // namespace itest
