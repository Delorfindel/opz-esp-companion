// SPDX-License-Identifier: MIT
// Shared helpers for the core tests (not a test file itself).
#pragma once
#include <cstdint>
#include <cstring>
#include <memory>
#include <string>
#include <vector>
#include "doctest.h"
#include "fixture_loader.h"
#include "opz/companion.h"
#include "opz/inflate.h"
#include "opz/outgoing.h"
#include "opz/sysex.h"

namespace rig {
using Bytes = std::vector<uint8_t>;

inline Bytes mk(uint8_t id, const Bytes& payload = {}) {
  Bytes out(opz::sysex::pack7Size(payload.size()) + 8);
  size_t n = 0;
  REQUIRE(opz::sysex::frame(id, payload.data(), payload.size(), out.data(), out.size(), &n));
  out.resize(n);
  return out;
}

inline Bytes unwrap(const Bytes& f, uint8_t* id = nullptr) {
  Bytes p(f.size());
  uint8_t i = 0;
  size_t n = 0;
  REQUIRE(opz::sysex::decode(f.data(), f.size(), p.data(), p.size(), &i, &n));
  p.resize(n);
  if (id) *id = i;
  return p;
}
inline int idOf(const Bytes& f) { return f.size() > 5 ? f[5] : -1; }

inline std::vector<Bytes> frames(const char* name) {
  bool ok = false;
  auto f = opz_fixture::loadFrames(opz_fixture::fixturePath(name), &ok);
  REQUIRE_MESSAGE(ok, name);
  return f;
}

struct Sink : opz::SysExSink {
  std::vector<Bytes> sent;
  bool sendSysEx(const uint8_t* f, size_t n) override {
    sent.emplace_back(f, f + n);
    return true;
  }
  size_t count(int id) const {
    size_t n = 0;
    for (auto& f : sent) n += idOf(f) == id;
    return n;
  }
};

struct Rig {
  Bytes bank = Bytes(opz::kBankSize), scratch = Bytes(opz::kBankSize), comp = Bytes(opz::kCompressedBankMax),
        sx = Bytes(opz::kSysexMax);
  Sink sink;
  std::unique_ptr<opz::Companion> c;
  double now = 100;
  Rig() {
    opz::SyncStorage s;
    s.bank = bank.data(); s.bankScratch = scratch.data();
    s.compressed = comp.data(); s.compressedCapacity = comp.size();
    s.sysex = sx.data(); s.sysexCapacity = sx.size();
    c.reset(new opz::Companion(s, sink));
  }
  void link() { c->setLinkState(opz::LinkState::Linked, now); }
  void feed(const Bytes& f) { c->onMidiBytes(f.data(), f.size(), now); }
  void feedAll(const std::vector<Bytes>& fs, double dt = 0.002) {
    for (auto& f : fs) { now += dt; feed(f); }
  }
  void tick(double dt) { now += dt; c->tick(now); }
  const opz::OpzState& st() const { return c->state(); }
  // link up, hello, whole fixture opening
  void sync(const char* file = "statesync-vector-opz.hex") {
    link();
    tick(0);
    feedAll(frames(file));
  }
};

// Deterministic xorshift for the seeded fuzzers.
struct Rng {
  uint64_t s;
  explicit Rng(uint64_t seed) : s(seed * 0x9E3779B97F4A7C15ull + 1) {}
  uint32_t next() { s ^= s << 13; s ^= s >> 7; s ^= s << 17; return static_cast<uint32_t>(s >> 16); }
  uint32_t below(uint32_t n) { return n ? next() % n : 0; }
  double unit() { return next() / 4294967296.0; }
};

}  // namespace rig
