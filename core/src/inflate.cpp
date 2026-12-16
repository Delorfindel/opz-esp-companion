// SPDX-License-Identifier: MIT
// Port of Galax-z OPZLink/Inflate.swift (Copyright (c) 2026 Luis Tosado, MIT), which follows Mark Adler's puff;
// zlib framing after Galax-z SysEx.swift `Zlib` and OP-FREE core/src/zlib.ts (Copyright (c) 2026 Lourens Smit and
// the op-z-engines contributors, MIT).
#include "opz/inflate.h"

namespace opz {
namespace {

constexpr int kMaxBits = 15;
constexpr int kLitCodes = 288;
constexpr int kDistCodes = 30;

struct Huffman {
  uint16_t count[kMaxBits + 1];
  uint16_t symbol[kLitCodes];
};

// Builds a canonical code. Returns `left` (< 0 over-subscribed, > 0 incomplete, 0 complete).
int build(Huffman& h, const uint8_t* lengths, int n) {
  for (int i = 0; i <= kMaxBits; i++) h.count[i] = 0;
  for (int i = 0; i < n; i++) h.count[lengths[i]]++;
  if (h.count[0] == n) return 0;
  int left = 1;
  for (int len = 1; len <= kMaxBits; len++) {
    left <<= 1;
    left -= h.count[len];
    if (left < 0) return left;
  }
  uint16_t offs[kMaxBits + 1];
  offs[1] = 0;
  for (int len = 1; len < kMaxBits; len++) offs[len + 1] = static_cast<uint16_t>(offs[len] + h.count[len]);
  for (int sym = 0; sym < n; sym++)
    if (lengths[sym]) h.symbol[offs[lengths[sym]]++] = static_cast<uint16_t>(sym);
  return left;
}

const uint16_t kLenBase[29] = {3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258};
const uint8_t kLenExtra[29] = {0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0};
const uint16_t kDistBase[30] = {1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193, 257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577};
const uint8_t kDistExtra[30] = {0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6, 7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13};
const uint8_t kOrder[19] = {16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15};

struct State {
  const uint8_t* src;
  size_t n, at = 0;
  uint32_t buf = 0;
  int cnt = 0;
  uint8_t* out;
  size_t cap, written = 0;
  InflateStatus err = InflateStatus::Ok;

  bool fail(InflateStatus s) { if (err == InflateStatus::Ok) err = s; return false; }

  bool bits(int need, int* v) {
    while (cnt < need) {
      if (at >= n) return fail(InflateStatus::Truncated);
      buf |= static_cast<uint32_t>(src[at++]) << cnt;
      cnt += 8;
    }
    *v = static_cast<int>(buf & ((1u << need) - 1u));
    buf >>= need;
    cnt -= need;
    return true;
  }

  bool put(uint8_t b) {
    if (written >= cap) return fail(InflateStatus::TooLong);
    out[written++] = b;
    return true;
  }

  bool stored() {
    buf = 0;
    cnt = 0;
    if (n - at < 4 || at > n) return fail(InflateStatus::Truncated);
    unsigned len = src[at] | (src[at + 1] << 8), nlen = src[at + 2] | (src[at + 3] << 8);
    at += 4;
    if (len != (~nlen & 0xFFFFu)) return fail(InflateStatus::Corrupt);
    if (n - at < len) return fail(InflateStatus::Truncated);
    if (cap - written < len) return fail(InflateStatus::TooLong);
    for (unsigned i = 0; i < len; i++) out[written++] = src[at + i];
    at += len;
    return true;
  }

  bool decode(const Huffman& h, int* sym) {
    int code = 0, first = 0, index = 0;
    for (int len = 1; len <= kMaxBits; len++) {
      int b;
      if (!bits(1, &b)) return false;
      code |= b;
      int count = h.count[len];
      if (code - count < first) {
        *sym = h.symbol[index + (code - first)];
        return true;
      }
      index += count;
      first += count;
      first <<= 1;
      code <<= 1;
    }
    return fail(InflateStatus::Corrupt);
  }

  bool codes(const Huffman& lit, const Huffman& dist) {
    for (;;) {
      int sym;
      if (!decode(lit, &sym)) return false;
      if (sym < 256) { if (!put(static_cast<uint8_t>(sym))) return false; continue; }
      if (sym == 256) return true;
      sym -= 257;
      if (sym >= 29) return fail(InflateStatus::Corrupt);
      int extra;
      if (!bits(kLenExtra[sym], &extra)) return false;
      int len = kLenBase[sym] + extra;
      int dsym;
      if (!decode(dist, &dsym)) return false;
      if (dsym >= kDistCodes) return fail(InflateStatus::Corrupt);
      if (!bits(kDistExtra[dsym], &extra)) return false;
      size_t d = static_cast<size_t>(kDistBase[dsym] + extra);
      if (d > written) return fail(InflateStatus::Corrupt);
      if (cap - written < static_cast<size_t>(len)) return fail(InflateStatus::TooLong);
      for (int i = 0; i < len; i++) { out[written] = out[written - d]; written++; }
    }
  }

  bool fixedBlock() {
    uint8_t l[kLitCodes];
    int i = 0;
    for (; i < 144; i++) l[i] = 8;
    for (; i < 256; i++) l[i] = 9;
    for (; i < 280; i++) l[i] = 7;
    for (; i < kLitCodes; i++) l[i] = 8;
    Huffman lit, dist;
    build(lit, l, kLitCodes);
    uint8_t d[kDistCodes];
    for (i = 0; i < kDistCodes; i++) d[i] = 5;
    build(dist, d, kDistCodes);
    return codes(lit, dist);
  }

  bool dynamicBlock() {
    int nlen, ndist, ncode;
    if (!bits(5, &nlen) || !bits(5, &ndist) || !bits(4, &ncode)) return false;
    nlen += 257; ndist += 1; ncode += 4;
    if (nlen > 286 || ndist > kDistCodes) return fail(InflateStatus::Corrupt);
    uint8_t lengths[320] = {};
    for (int i = 0; i < ncode; i++) {
      int v;
      if (!bits(3, &v)) return false;
      lengths[kOrder[i]] = static_cast<uint8_t>(v);
    }
    Huffman lencode;
    if (build(lencode, lengths, 19) != 0) return fail(InflateStatus::Corrupt);
    uint8_t all[320] = {};
    int i = 0;
    while (i < nlen + ndist) {
      int sym;
      if (!decode(lencode, &sym)) return false;
      if (sym < 16) { all[i++] = static_cast<uint8_t>(sym); continue; }
      int rep, extra;
      uint8_t val = 0;
      if (sym == 16) {
        if (i == 0) return fail(InflateStatus::Corrupt);
        val = all[i - 1];
        if (!bits(2, &extra)) return false;
        rep = 3 + extra;
      } else if (sym == 17) {
        if (!bits(3, &extra)) return false;
        rep = 3 + extra;
      } else {
        if (!bits(7, &extra)) return false;
        rep = 11 + extra;
      }
      if (i + rep > nlen + ndist) return fail(InflateStatus::Corrupt);
      while (rep--) all[i++] = val;
    }
    if (all[256] == 0) return fail(InflateStatus::Corrupt);
    Huffman lit, dist;
    int left = build(lit, all, nlen);
    if (left < 0 || (left > 0 && nlen - lit.count[0] != 1)) return fail(InflateStatus::Corrupt);
    left = build(dist, all + nlen, ndist);
    if (left < 0 || (left > 0 && ndist - dist.count[0] != 1)) return fail(InflateStatus::Corrupt);
    return codes(lit, dist);
  }
};

}  // namespace

uint32_t adler32(const uint8_t* data, size_t n, uint32_t seed) {
  uint32_t a = seed & 0xFFFF, b = seed >> 16;
  size_t i = 0;
  while (i < n) {
    size_t end = n - i > 5552 ? i + 5552 : n;
    for (; i < end; i++) { a += data[i]; b += a; }
    a %= 65521;
    b %= 65521;
  }
  return (b << 16) | a;
}

InflateStatus rawInflate(const uint8_t* src, size_t n, uint8_t* dst, size_t cap, size_t* outLen, size_t* consumed) {
  if ((n && !src) || (cap && !dst)) return InflateStatus::Corrupt;
  State s;
  s.src = src; s.n = n; s.out = dst; s.cap = cap;
  bool last = false;
  while (!last) {
    int v, type;
    if (!s.bits(1, &v) || !s.bits(2, &type)) return s.err;
    last = v == 1;
    bool ok = false;
    switch (type) {
      case 0: ok = s.stored(); break;
      case 1: ok = s.fixedBlock(); break;
      case 2: ok = s.dynamicBlock(); break;
      default: ok = s.fail(InflateStatus::Corrupt); break;
    }
    if (!ok) return s.err;
  }
  if (outLen) *outLen = s.written;
  if (consumed) *consumed = s.at;
  return InflateStatus::Ok;
}

InflateStatus zlibInflate(const uint8_t* src, size_t n, uint8_t* dst, size_t cap, size_t* outLen) {
  if (!src || n < 6) return InflateStatus::BadHeader;
  if ((src[0] & 0x0F) != 8 || (src[0] >> 4) > 7 || ((src[0] << 8) | src[1]) % 31 != 0 || (src[1] & 0x20))
    return InflateStatus::BadHeader;
  size_t m = 0, used = 0;
  InflateStatus st = rawInflate(src + 2, n - 2, dst, cap, &m, &used);
  if (st != InflateStatus::Ok) return st;
  if (n - 2 - used != 4) return InflateStatus::BadChecksum;
  const uint8_t* t = src + 2 + used;
  uint32_t want = (static_cast<uint32_t>(t[0]) << 24) | (static_cast<uint32_t>(t[1]) << 16) | (static_cast<uint32_t>(t[2]) << 8) | t[3];
  if (adler32(dst, m) != want) return InflateStatus::BadChecksum;
  if (outLen) *outLen = m;
  return InflateStatus::Ok;
}

InflateStatus zlibInflateExact(const uint8_t* src, size_t n, uint8_t* dst, size_t size) {
  size_t m = 0;
  InflateStatus st = zlibInflate(src, n, dst, size, &m);
  if (st == InflateStatus::Ok && m != size) return InflateStatus::SizeMismatch;
  return st;
}

const char* inflateStatusName(InflateStatus s) {
  switch (s) {
    case InflateStatus::Ok: return "ok";
    case InflateStatus::BadHeader: return "bad header";
    case InflateStatus::Truncated: return "truncated";
    case InflateStatus::Corrupt: return "corrupt";
    case InflateStatus::TooLong: return "too long";
    case InflateStatus::SizeMismatch: return "size mismatch";
    case InflateStatus::BadChecksum: return "bad checksum";
  }
  return "?";
}

}  // namespace opz
