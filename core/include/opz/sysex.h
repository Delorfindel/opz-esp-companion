// SPDX-License-Identifier: MIT
// OP-Z SysEx framing and packed-7 encoding, into caller buffers (no allocation).
// C++ port of Galax-z OPFree/SysEx.swift (Copyright (c) 2026 Luis Tosado), itself derived from OP-FREE
// core/src/sysex.ts (Copyright (c) 2026 Lourens Smit and the op-z-engines contributors). Both MIT.
#pragma once
#include <cstddef>
#include <cstdint>

namespace opz {
namespace sysex {

constexpr uint8_t kHeader[5] = {0xF0, 0x00, 0x20, 0x76, 0x01};
constexpr size_t kMinFrame = 7;  // header + id + F7

// Packed length of n raw bytes, or zero if the length cannot be represented.
constexpr size_t pack7Size(size_t n) {
  const size_t masks = n / 7 + (n % 7 != 0);
  return masks > SIZE_MAX - n ? 0 : n + masks;
}
// Unpacked length of n packed bytes (n >= 0, any value; a trailing lone mask byte holds no data).
constexpr size_t unpack7Size(size_t n) { return n - n / 8 - (n % 8 != 0); }

// Both return false if `cap` is too small (or, for unpack7, if a source byte has bit 7 set).
bool pack7(const uint8_t* src, size_t n, uint8_t* dst, size_t cap, size_t* outLen);
bool unpack7(const uint8_t* src, size_t n, uint8_t* dst, size_t cap, size_t* outLen);

// F0 00 20 76 01 <id> pack7(payload) F7. id must be <= 0x7F.
bool frame(uint8_t id, const uint8_t* payload, size_t n, uint8_t* dst, size_t cap, size_t* outLen);

// Validates (header, trailing F7, 7-bit data, id <= 0x7F) and unpacks the payload.
bool decode(const uint8_t* data, size_t n, uint8_t* payload, size_t cap, uint8_t* id, size_t* payloadLen);

}  // namespace sysex
}  // namespace opz
