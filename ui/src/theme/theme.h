// SPDX-License-Identifier: MIT
// Palette, per-track colours and the spacing grid. Pure black background; every lit pixel carries
// information. Track colours are our own grouping (drums warm, synths cool, fx green...), not TE's.
#pragma once
#include "gfx/canvas.h"
#include "ui/model.h"

namespace ui {

namespace pal {
constexpr Color kBlack = 0x0000;
constexpr Color kHair = hex(0x202640);  // grid
constexpr Color kDim1 = hex(0x425078);
constexpr Color kDim2 = hex(0x74819E);
constexpr Color kDim3 = hex(0x9DA6C2);  // labels
constexpr Color kInk = hex(0xEDF0FF);
constexpr Color kBlue = hex(0x698EFF);
constexpr Color kGreen = hex(0x00ED95);
constexpr Color kWhite = hex(0xFFFFFF);
constexpr Color kYellow = hex(0xFFD21F);
constexpr Color kOrange = hex(0xFF6238);
constexpr Color kViolet = hex(0xAE8FFF);
constexpr Color kWarn = hex(0xF2DBAA);
constexpr Color kRec = hex(0xFF3A5D);   // recording, independent of encoder ownership
constexpr Color kOk = kGreen;
constexpr Color kEnc[4] = {kGreen, kBlue, kYellow, kOrange};  // OP-Z dial order with an orange fourth accent
}  // namespace pal

inline Color trackColor(int t) {
  static constexpr Color c[16] = {pal::kOrange, pal::kOrange, pal::kOrange, pal::kOrange, pal::kBlue, pal::kBlue,
                                 pal::kBlue, pal::kBlue, pal::kGreen, pal::kGreen, pal::kWarn, pal::kWhite,
                                 pal::kViolet, pal::kViolet, pal::kViolet, pal::kViolet};
  return (t >= 0 && t < 16) ? c[t] : pal::kDim2;
}

// The standard label scale gives a 14 px cap height at the reference AMOLED density.
// The 1x diagnostic font remains available separately.
constexpr int kMinTextScale = 2;
// Sequencer strip under the instrument views. Off: a small screen needs the room more than the app does.
constexpr bool kStepStrip = false;

// Geometry derived from the screen size. The label scale stays legible at the reference density.
struct Layout {
  int w = 0, h = 0;
  bool sideBySide = true;   // graphic left / controls right (landscape and 4:3); stacked on portrait
  int m = 16;               // margin
  int lab = kMinTextScale;
  Rect header, body, steps;
};

inline Layout makeLayout(int w, int h) {
  Layout l;
  l.w = w; l.h = h;
  l.sideBySide = w * 4 >= h * 5;
  l.m = w >= 460 ? 16 : 12;
  const int hh = 36;
  l.header = {0, 0, w, hh};
  const bool tall = !l.sideBySide;
  const int stepsH = kStepStrip ? (tall ? 86 : 56) : 0;  // cells (one or two rows) and the length line
  l.steps = {l.m, h - 6 - stepsH, w - 2 * l.m, stepsH};
  l.body = {l.m, hh + 8, w - 2 * l.m, l.steps.y - hh - 14};
  return l;
}

}  // namespace ui
