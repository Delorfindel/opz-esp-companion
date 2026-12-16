// SPDX-License-Identifier: MIT
// Independent SysEx / zlib helpers for the virtual OP-Z. Deliberately NOT shared with core/ so a bug in the
// engine's pack7 or inflate cannot hide behind the same bug in the test double.
//
// bankStream (zlibFixed / zlibMixed) is a C++ port of OP-FREE core/src/fake.ts `bankStream` / tools/fake_opz.py.
//   Copyright (c) 2026 Lourens Smit and the op-z-engines contributors (OP-FREE, MIT)
//   Copyright (c) 2026 Luis Tosado (Galax-z DemoOPZ.swift, which replays frames recorded from it, MIT)
#pragma once
#include <cstddef>
#include <cstdint>
#include <vector>

namespace opz::sim {

using Bytes = std::vector<uint8_t>;

constexpr uint8_t kTeId0 = 0x00, kTeId1 = 0x20, kTeId2 = 0x76, kOpzDevice = 0x01;

Bytes pack7(const uint8_t* p, size_t n);
// false if any packed byte has the high bit set.
bool unpack7(const uint8_t* p, size_t n, Bytes& out);

// F0 00 20 76 01 <id> pack7(payload) F7
Bytes makeFrame(uint8_t id, const uint8_t* payload, size_t n);
inline Bytes makeFrame(uint8_t id, const Bytes& payload) { return makeFrame(id, payload.data(), payload.size()); }

struct ParsedFrame {
  uint8_t id = 0;
  Bytes payload;
};
bool parseFrame(const uint8_t* p, size_t n, ParsedFrame& out);

enum class Compression : uint8_t {
  Fixed,   // one fixed-Huffman block (OP-FREE fake, byte for byte)
  Stored,  // stored blocks only (valid zlib, no compression): worst case for the staging buffer
  Mixed,   // alternating 32 KiB fixed-Huffman and 512-byte stored blocks: exercises block boundaries
};
Bytes zlibCompress(const uint8_t* p, size_t n, Compression mode = Compression::Fixed);

// Deterministic PRNG (splitmix64 seeded xorshift); no global state.
class Rng {
 public:
  explicit Rng(uint64_t seed = 1) { seed_(seed); }
  uint64_t next() {
    uint64_t x = s_;
    x ^= x >> 12; x ^= x << 25; x ^= x >> 27;
    s_ = x;
    return x * 0x2545F4914F6CDD1DULL;
  }
  uint32_t below(uint32_t n) { return n ? (uint32_t)((next() >> 11) % n) : 0; }
  int range(int lo, int hi) { return lo + (int)below((uint32_t)(hi - lo + 1)); }  // inclusive
  double unit() { return (next() >> 11) * (1.0 / 9007199254740992.0); }
  bool chance(double p) { return p > 0 && unit() < p; }

 private:
  void seed_(uint64_t z) {
    z += 0x9E3779B97F4A7C15ULL;
    z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ULL;
    z = (z ^ (z >> 27)) * 0x94D049BB133111EBULL;
    s_ = (z ^ (z >> 31)) | 1;
  }
  uint64_t s_;
};

}  // namespace opz::sim
