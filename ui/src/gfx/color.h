// SPDX-License-Identifier: MIT
// RGB565 (host order) colour helpers. All integer maths; no floats in per-pixel paths.
#pragma once
#include <cstdint>

namespace ui {

using Color = uint16_t;

constexpr Color rgb(int r, int g, int b) { return (Color)(((r & 0xF8) << 8) | ((g & 0xFC) << 3) | ((b & 0xF8) >> 3)); }
constexpr Color hex(uint32_t v) { return rgb((v >> 16) & 255, (v >> 8) & 255, v & 255); }
constexpr int red8(Color c) { return ((c >> 8) & 0xF8) | ((c >> 13) & 7); }
constexpr int green8(Color c) { return ((c >> 3) & 0xFC) | ((c >> 9) & 3); }
constexpr int blue8(Color c) { return ((c << 3) & 0xF8) | ((c >> 2) & 7); }

// a*(256-t)+b*t over 256, t in [0,256].
inline Color mix(Color a, Color b, int t) {
  if (t <= 0) return a;
  if (t >= 256) return b;
  const int s = 256 - t;
  return rgb((red8(a) * s + red8(b) * t) >> 8, (green8(a) * s + green8(b) * t) >> 8, (blue8(a) * s + blue8(b) * t) >> 8);
}
// Scale towards black: t in [0,256] (256 = unchanged).
inline Color dim(Color c, int t) {
  if (t >= 256) return c;
  if (t <= 0) return 0;
  return rgb((red8(c) * t) >> 8, (green8(c) * t) >> 8, (blue8(c) * t) >> 8);
}

}  // namespace ui
