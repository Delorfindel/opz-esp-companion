// SPDX-License-Identifier: MIT
// C++ port of Galax-z OPFree/SysEx.swift (Copyright (c) 2026 Luis Tosado), derived from OP-FREE core/src/sysex.ts
// (Copyright (c) 2026 Lourens Smit and the op-z-engines contributors). Both MIT.
#include "opz/sysex.h"

namespace opz {
namespace sysex {

bool pack7(const uint8_t* src, size_t n, uint8_t* dst, size_t cap, size_t* outLen) {
  const size_t size = pack7Size(n);
  if ((n && (!size || !src || !dst)) || size > cap) return false;
  size_t o = 0;
  for (size_t i = 0; i < n; i += 7) {
    size_t m = n - i < 7 ? n - i : 7;
    uint8_t mask = 0;
    for (size_t b = 0; b < m; b++) mask |= static_cast<uint8_t>((src[i + b] >> 7) << b);
    dst[o++] = mask;
    for (size_t b = 0; b < m; b++) dst[o++] = src[i + b] & 0x7F;
  }
  if (outLen) *outLen = o;
  return true;
}

bool unpack7(const uint8_t* src, size_t n, uint8_t* dst, size_t cap, size_t* outLen) {
  const size_t size = unpack7Size(n);
  if ((n && !src) || (size && !dst) || size > cap) return false;
  for (size_t i = 0; i < n; i++)
    if (src[i] > 0x7F) return false;
  size_t o = 0;
  for (size_t i = 0; i < n; i += 8) {
    size_t end = n - i < 8 ? n - i : 8;
    uint8_t mask = src[i];
    for (size_t b = 1; b < end; b++) dst[o++] = static_cast<uint8_t>(src[i + b] | (((mask >> (b - 1)) & 1) << 7));
  }
  if (outLen) *outLen = o;
  return true;
}

bool frame(uint8_t id, const uint8_t* payload, size_t n, uint8_t* dst, size_t cap, size_t* outLen) {
  if (id > 0x7F || !dst || cap < kMinFrame) return false;
  size_t m = 0;
  if (!pack7(payload, n, dst + 6, cap - kMinFrame, &m)) return false;
  for (size_t i = 0; i < sizeof kHeader; i++) dst[i] = kHeader[i];
  dst[5] = id;
  dst[6 + m] = 0xF7;
  if (outLen) *outLen = 7 + m;
  return true;
}

bool decode(const uint8_t* data, size_t n, uint8_t* payload, size_t cap, uint8_t* id, size_t* payloadLen) {
  if (!data || n < kMinFrame || data[n - 1] != 0xF7) return false;
  for (size_t i = 0; i < 5; i++)
    if (data[i] != kHeader[i]) return false;
  if (data[5] > 0x7F) return false;
  size_t m = 0;
  if (!unpack7(data + 6, n - 7, payload, cap, &m)) return false;
  if (id) *id = data[5];
  if (payloadLen) *payloadLen = m;
  return true;
}

}  // namespace sysex
}  // namespace opz
