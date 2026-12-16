// SPDX-License-Identifier: MIT
#include "virtual/rig.h"

#include <cstring>

namespace opz::sim {

Rig::Rig(const RigConfig& cfg)
    : cfg_(cfg), bank_(kBankSize), scratch_(kBankSize), compressed_(kCompressedBankMax), sysex_(kSysexMax),
      dev_(cfg.device), link_(dev_, cfg.link),
      comp_({bank_.data(), scratch_.data(), compressed_.data(), compressed_.size(), sysex_.data(), sysex_.size()}, link_) {
  link_.attach(comp_);
}

void Rig::advanceTo(double target) {
  while (now_ < target - 1e-12) {
    now_ = std::min(now_ + cfg_.quantum, target);
    link_.pump(now_);
    if (now_ >= nextTick_) {
      comp_.tick(now_);
      nextTick_ = now_ + cfg_.tickPeriod - 1e-9;
    }
    if (frameHook && now_ >= nextFrame_) {
      frameHook(now_);
      nextFrame_ = now_ + cfg_.frameInterval - 1e-9;
    }
  }
}

bool Rig::bankMatches() const {
  const OpzState& s = comp_.state();
  return s.bankValid && s.bank.attached() && std::memcmp(s.bank.data(), dev_.bank().data(), kBankSize) == 0;
}

}  // namespace opz::sim
