// SPDX-License-Identifier: MIT
// zlib (RFC 1950) / raw deflate (RFC 1951) decoder into a caller buffer. No heap, bounded stack (~2 KiB),
// never reads or writes out of bounds, rejects malformed input. After Galax-z OPZLink/Inflate.swift
// (Copyright (c) 2026 Luis Tosado, MIT; after Mark Adler's puff) and OP-FREE core/src/zlib.ts
// (Copyright (c) 2026 Lourens Smit and the op-z-engines contributors, MIT).
#pragma once
#include <cstddef>
#include <cstdint>

namespace opz {

enum class InflateStatus : uint8_t {
  Ok,
  BadHeader,    // not a zlib header we accept (method, window, check bits, preset dictionary)
  Truncated,    // input ended early
  Corrupt,      // invalid block, code, length or distance
  TooLong,      // output would exceed the capacity
  SizeMismatch, // inflated fine but not to the exact size asked for
  BadChecksum,  // Adler-32 differs, or bytes are missing/extra after the stream
};

uint32_t adler32(const uint8_t* data, size_t n, uint32_t seed = 1);

// Raw deflate. `consumed` (optional) = input bytes used. On any failure the contents of `dst` are unspecified.
InflateStatus rawInflate(const uint8_t* src, size_t n, uint8_t* dst, size_t cap, size_t* outLen, size_t* consumed = nullptr);

// zlib member: header, deflate stream, Adler-32 (checked) and nothing after it. Output up to `cap` bytes.
InflateStatus zlibInflate(const uint8_t* src, size_t n, uint8_t* dst, size_t cap, size_t* outLen);

// Same, but the output must be exactly `size` bytes.
InflateStatus zlibInflateExact(const uint8_t* src, size_t n, uint8_t* dst, size_t size);

const char* inflateStatusName(InflateStatus s);

}  // namespace opz
