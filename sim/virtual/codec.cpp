// SPDX-License-Identifier: MIT
// bankStream port: Copyright (c) 2026 Lourens Smit and the op-z-engines contributors (OP-FREE core/src/fake.ts, MIT).
#include "virtual/codec.h"

#include <algorithm>
#include <unordered_map>

#include "opz/inflate.h"

namespace opz::sim {

Bytes pack7(const uint8_t* p, size_t n) {
  Bytes out;
  out.reserve(n + n / 7 + 1);
  for (size_t i = 0; i < n; i += 7) {
    size_t k = std::min<size_t>(7, n - i);
    uint8_t mask = 0;
    for (size_t j = 0; j < k; j++) mask |= (p[i + j] >> 7) << j;
    out.push_back(mask);
    for (size_t j = 0; j < k; j++) out.push_back(p[i + j] & 0x7F);
  }
  return out;
}

bool unpack7(const uint8_t* p, size_t n, Bytes& out) {
  out.clear();
  for (size_t i = 0; i < n; i += 8) {
    uint8_t mask = p[i];
    if (mask > 0x7F) return false;
    for (size_t j = 1; j < 8 && i + j < n; j++) {
      if (p[i + j] > 0x7F) return false;
      out.push_back((uint8_t)(p[i + j] | (((mask >> (j - 1)) & 1) << 7)));
    }
  }
  return true;
}

Bytes makeFrame(uint8_t id, const uint8_t* payload, size_t n) {
  Bytes f = {0xF0, kTeId0, kTeId1, kTeId2, kOpzDevice, (uint8_t)(id & 0x7F)};
  Bytes packed = pack7(payload, n);
  f.insert(f.end(), packed.begin(), packed.end());
  f.push_back(0xF7);
  return f;
}

bool parseFrame(const uint8_t* p, size_t n, ParsedFrame& out) {
  if (n < 7 || p[0] != 0xF0 || p[1] != kTeId0 || p[2] != kTeId1 || p[3] != kTeId2 || p[4] != kOpzDevice ||
      p[n - 1] != 0xF7)
    return false;
  out.id = p[5];
  return unpack7(p + 6, n - 7, out.payload);
}

namespace {

const int kLengthBase[29] = {3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258};
const int kLengthExtra[29] = {0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0};
const int kDistBase[30] = {1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193, 257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577};
const int kDistExtra[30] = {0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6, 7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13};

struct BitWriter {
  Bytes& out;
  uint32_t acc = 0;
  int nbits = 0;
  explicit BitWriter(Bytes& o) : out(o) {}
  void bits(uint32_t v, int k) {  // LSB first
    acc |= v << nbits;
    nbits += k;
    while (nbits >= 8) {
      out.push_back(acc & 0xFF);
      acc >>= 8;
      nbits -= 8;
    }
  }
  void align() {
    if (nbits) out.push_back(acc & 0xFF);
    acc = 0;
    nbits = 0;
  }
  static uint32_t reversed(uint32_t c, int n) {
    uint32_t r = 0;
    for (int k = 0; k < n; k++) r = (r << 1) | ((c >> k) & 1);
    return r;
  }
  void code(int sym) {  // fixed Huffman code, written MSB first
    if (sym < 144) bits(reversed(0x30 + sym, 8), 8);
    else if (sym < 256) bits(reversed(0x190 + sym - 144, 9), 9);
    else if (sym < 280) bits(reversed(sym - 256, 7), 7);
    else bits(reversed(0xC0 + sym - 280, 8), 8);
  }
};

}  // namespace

Bytes zlibCompress(const uint8_t* data, size_t n, Compression mode) {
  Bytes out = {0x78, 0x01};
  BitWriter bw(out);
  std::unordered_map<uint32_t, size_t> head;  // last position of each three-byte key
  auto key = [&](size_t j) { return ((uint32_t)data[j] << 16) | ((uint32_t)data[j + 1] << 8) | data[j + 2]; };
  constexpr size_t kSegment = 32 * 1024, kStoredSegment = 512;
  size_t i = 0;
  size_t segIndex = 0;
  do {
    const bool stored = mode == Compression::Stored || (mode == Compression::Mixed && (segIndex & 1));
    const size_t segment = stored && mode == Compression::Mixed ? kStoredSegment : kSegment;
    const size_t end = mode == Compression::Fixed ? n : std::min(n, i + segment);
    bw.bits(end == n, 1);  // BFINAL
    if (stored) {
      // Both segment sizes fit a single stored block.
      const size_t len = end - i;
      bw.bits(0, 2);
      bw.align();
      out.push_back(len & 0xFF); out.push_back(len >> 8);
      out.push_back(~len & 0xFF); out.push_back((~len >> 8) & 0xFF);
      if (len) out.insert(out.end(), data + i, data + end);
      if (mode == Compression::Mixed)
        for (size_t j = i; j + 3 <= n && j < end; j++) head[key(j)] = j;
      i = end;
    } else {
      bw.bits(1, 2);  // BTYPE 01: fixed Huffman
      while (i < end) {
        size_t length = 0;
        auto match = i + 3 <= end ? head.find(key(i)) : head.end();
        if (match != head.end() && i - match->second <= 32768) {
          size_t most = std::min<size_t>(258, end - i);
          while (length < most && data[match->second + length] == data[i + length]) length++;
        }
        if (length >= 3) {
          int lc = 28;
          while (kLengthBase[lc] > (int)length) lc--;
          bw.code(257 + lc);
          bw.bits((uint32_t)(length - kLengthBase[lc]), kLengthExtra[lc]);
          size_t dist = i - match->second;
          int dc = 29;
          while (kDistBase[dc] > (int)dist) dc--;
          bw.bits(BitWriter::reversed((uint32_t)dc, 5), 5);
          bw.bits((uint32_t)(dist - kDistBase[dc]), kDistExtra[dc]);
        } else {
          bw.code(data[i]);
          length = 1;
        }
        size_t stop = std::min(i + length, n >= 2 ? n - 2 : 0);
        for (size_t j = i; j < stop; j++) head[key(j)] = j;
        i += length;
      }
      bw.code(256);
    }
    segIndex++;
  } while (i < n);
  bw.align();
  const uint32_t a = opz::adler32(data, n);
  out.push_back(a >> 24); out.push_back((a >> 16) & 0xFF); out.push_back((a >> 8) & 0xFF); out.push_back(a & 0xFF);
  return out;
}

}  // namespace opz::sim
