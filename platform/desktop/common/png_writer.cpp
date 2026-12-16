// SPDX-License-Identifier: MIT
#include "png_writer.h"
#include <array>
#include <charconv>
#include <cstdio>
#include <filesystem>
#include <vector>
#include "opz/inflate.h"

namespace opz_desktop {
namespace {

uint32_t crcUpdate(uint32_t crc, const uint8_t* p, size_t n) {
  static constexpr auto crcTable = [] {
    std::array<uint32_t, 256> table{};
    for (uint32_t i = 0; i < table.size(); ++i) {
      uint32_t c = i;
      for (int k = 0; k < 8; k++) c = (c & 1) ? 0xEDB88320u ^ (c >> 1) : c >> 1;
      table[i] = c;
    }
    return table;
  }();
  for (size_t i = 0; i < n; i++) crc = crcTable[(crc ^ p[i]) & 255] ^ (crc >> 8);
  return crc;
}
void be32(std::vector<uint8_t>& v, uint32_t x) {
  v.push_back(x >> 24); v.push_back(x >> 16); v.push_back(x >> 8); v.push_back(x);
}
void chunk(FILE* f, const char* type, const std::vector<uint8_t>& data) {
  std::vector<uint8_t> h;
  be32(h, (uint32_t)data.size());
  fwrite(h.data(), 1, 4, f);
  uint32_t crc = crcUpdate(0xFFFFFFFFu, (const uint8_t*)type, 4);
  fwrite(type, 1, 4, f);
  if (!data.empty()) { crc = crcUpdate(crc, data.data(), data.size()); fwrite(data.data(), 1, data.size(), f); }
  std::vector<uint8_t> t;
  be32(t, ~crc);
  fwrite(t.data(), 1, 4, f);
}

}  // namespace

bool parseSize(const std::string& size, int& w, int& h) {
  const char* end = size.data() + size.size();
  auto width = std::from_chars(size.data(), end, w);
  if (width.ec != std::errc{} || width.ptr == end || *width.ptr != 'x') return false;
  auto height = std::from_chars(width.ptr + 1, end, h);
  return height.ec == std::errc{} && height.ptr == end && w >= 160 && h >= 120 && w <= 4096 && h <= 4096;
}

int runCaptures(int argc, char** argv, int (*render)(const std::string&, int, int)) {
  if (argc < 2) { fprintf(stderr, "usage: %s OUTDIR [WxH ...]\n", argv[0]); return 2; }
  std::vector<std::pair<int, int>> sizes;
  for (int i = 2; i < argc; ++i) {
    int w, h;
    if (!parseSize(argv[i], w, h)) { fprintf(stderr, "invalid framebuffer size: %s\n", argv[i]); return 2; }
    sizes.emplace_back(w, h);
  }
  if (sizes.empty()) sizes = {{536, 240}, {368, 448}, {600, 450}};
  int failures = 0;
  for (auto [w, h] : sizes) {
    const std::string dir = std::string(argv[1]) + "/" + std::to_string(w) + "x" + std::to_string(h);
    std::error_code ec;
    std::filesystem::create_directories(dir, ec);
    if (ec) { fprintf(stderr, "%s: %s\n", dir.c_str(), ec.message().c_str()); return 1; }
    failures += render(dir, w, h);
  }
  return failures ? 1 : 0;
}

bool writePng565(const char* path, const uint16_t* px, int w, int h, int scale) {
  if (!px || w <= 0 || h <= 0 || scale < 1) return false;
  const int W = w * scale, H = h * scale;
  std::vector<uint8_t> raw;
  raw.reserve((size_t)H * (W * 3 + 1));
  for (int y = 0; y < H; y++) {
    raw.push_back(0);  // filter: none
    const uint16_t* row = px + (size_t)(y / scale) * w;
    for (int x = 0; x < W; x++) {
      const uint16_t c = row[x / scale];
      raw.push_back((uint8_t)(((c >> 8) & 0xF8) | ((c >> 13) & 7)));
      raw.push_back((uint8_t)(((c >> 3) & 0xFC) | ((c >> 9) & 3)));
      raw.push_back((uint8_t)(((c << 3) & 0xF8) | ((c >> 2) & 7)));
    }
  }
  std::vector<uint8_t> z = {0x78, 0x01};
  for (size_t off = 0; off < raw.size() || off == 0;) {
    const size_t n = raw.size() - off > 65535 ? 65535 : raw.size() - off;
    const bool last = off + n >= raw.size();
    z.push_back(last ? 1 : 0);
    z.push_back(n & 255); z.push_back(n >> 8); z.push_back(~n & 255); z.push_back((~n >> 8) & 255);
    z.insert(z.end(), raw.begin() + off, raw.begin() + off + n);
    off += n;
    if (last) break;
  }
  be32(z, opz::adler32(raw.data(), raw.size()));

  FILE* f = fopen(path, "wb");
  if (!f) return false;
  static const uint8_t sig[8] = {0x89, 'P', 'N', 'G', 0x0D, 0x0A, 0x1A, 0x0A};
  fwrite(sig, 1, 8, f);
  std::vector<uint8_t> ihdr;
  be32(ihdr, (uint32_t)W); be32(ihdr, (uint32_t)H);
  ihdr.push_back(8); ihdr.push_back(2); ihdr.push_back(0); ihdr.push_back(0); ihdr.push_back(0);
  chunk(f, "IHDR", ihdr);
  chunk(f, "IDAT", z);
  chunk(f, "IEND", {});
  const bool ok = !ferror(f);
  return fclose(f) == 0 && ok;
}

}  // namespace opz_desktop
