// SPDX-License-Identifier: MIT
// Instrument, envelope, modulation and sends read the same semantic values as the four encoder readouts.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include "gfx/plot.h"
#include "screens/screens.h"

namespace ui {
namespace {

float fraction(const ParamView& p) { return p.value / 255.0f; }

void axes(const Plot& p) {
  p.stroke({{.02f, .07f}, {.02f, .88f}, {.97f, .88f}}, pal::kDim1);
  for (int col = 1; col <= 8; ++col) {
    const float x = .02f + col * .115f;
    p.line({x, .88f}, {x, .91f}, pal::kDim1);
    for (int row = 1; row <= 4; ++row) p.cross({x, row * .18f}, pal::kHair, 1.7f);
  }
}

void envelope(const Plot& p, const ParamView (&v)[4]) {
  axes(p);
  if (!v[0].valid || !v[1].valid || !v[2].valid || !v[3].valid) return;

  // Durations are relative since StateSync exposes raw values rather than calibrated times.
  const float a = .02f + .23f * fraction(v[0]);
  const float d = .02f + .23f * fraction(v[1]);
  const float r = .02f + .25f * fraction(v[3]);
  const float level = .87f - .71f * fraction(v[2]);
  const Point start{.03f, .88f}, peak{start.x + a, .16f}, decay{peak.x + d, level};
  const Point release{decay.x + .17f, level}, end{release.x + r, .88f};
  const Point junctions[] = {peak, decay, release, end};

  for (const Point pt : junctions) {
    for (float y = pt.y + .05f; y < .865f; y += .07f)
      p.line({pt.x, y}, {pt.x, std::min(y + .03f, .88f)}, pal::kDim1);
  }
  p.curve(start, {start.x + a*.55f, start.y}, {start.x + a*.52f, peak.y}, peak, pal::kEnc[0], 2.1f);
  p.curve(peak, {peak.x + d*.18f, peak.y}, {peak.x + d*.34f, level}, decay, pal::kEnc[1], 2.1f);
  p.line(decay, release, pal::kEnc[2], 2.1f);
  p.curve(release, {release.x + r*.23f, level}, {release.x + r*.24f, end.y}, end, pal::kEnc[3], 2.1f);
  for (int i = 0; i < 4; ++i) {
    p.node(junctions[i], pal::kEnc[i], 4.3f, true);
    p.node(junctions[i], pal::kEnc[i], 1.8f);
  }
}

void lfo(const Plot& p, const ParamView (&v)[4]) {
  axes(p);
  p.line({.02f, .48f}, {.97f, .48f}, pal::kDim1);
  if (!v[0].valid || !v[1].valid || !v[3].valid) return;
  const float swing = .33f * fraction(v[0]);
  const float cycles = .8f + 3.2f * fraction(v[1]);
  const float shape = fraction(v[3]);
  Point last[2]{};
  for (int i = 0; i <= 76; ++i) {
    const float u = static_cast<float>(i) / 76;
    for (int phase = 0; phase < 2; ++phase) {
      const float t = u * kTau * cycles + phase * .8f;
      const float wave = (sinf(t) + shape * .32f * sinf(3*t)) / 1.32f;
      const Point next{.03f + .94f*u, .48f - swing * wave * (phase ? .68f : 1)};
      const Color color = pal::kEnc[phase == 0 ? 0 : 1];
      if (i) p.line(last[phase], next, phase ? dim(color, 165) : color, phase ? 1.25f : 1.9f);
      if (i == 42 && !phase) {
        p.line(next, {next.x, .88f}, pal::kDim1);
        p.node(next, color, 4.2f, true);
      }
      last[phase] = next;
    }
  }
}

void routing(const Plot& p, const Layout& l, const ParamView (&v)[4]) {
  const Point origin{.06f, .48f}, junction{.31f, .48f};
  p.line(origin, junction, pal::kDim3, 1.5f);
  p.node(origin, pal::kInk, 3.4f, true);
  p.node(junction, pal::kInk, 3.1f);
  for (int i = 0; i < 4; ++i) {
    const float y = .17f + i * .23f;
    const Color color = v[i].valid ? pal::kEnc[i] : pal::kDim1;
    const float end = v[i].valid ? .61f + .33f * fraction(v[i]) : .61f;
    p.stroke({junction, {.50f, y}, {end, y}}, color, 1.6f);
    p.node({end, y}, color, 3.5f, true);
    const Point label = p.pixel({.53f, y});
    p.c.text(label.x, label.y - Canvas::textHeight(l.lab) - 4, v[i].name, l.lab, color);
  }
}

void sendLevels(Scene& s, Rect r, int fxTrack) {
  static constexpr int src[9] = {0, 1, 2, 3, 4, 5, 6, 7, 10};
  const int index = fxTrack == 8 ? opz::kFx1Send : opz::kFx2Send;
  const int lab = s.L.lab;
  Canvas& c = s.c;
  c.text(r.x, r.y, "TRACK SEND", lab, pal::kDim3);
  const bool stagger = r.w / 9 < Canvas::iconWidth(3,14) + 4;
  const int top = r.y + 26, bottom = r.y1() - (stagger ? 39 : 23);
  for (int i = 0; i < 9; ++i) {
    const int t = src[i];
    const TrackView& tv = s.m.tracks[t];
    const int x = r.x + (2*i + 1) * r.w / 18;
    c.vline(x, top, bottom - top + 1, pal::kDim1);
    c.icon(x, bottom + 7 + (stagger ? (i&1)*16 : 0), t, 14, pal::kDim3, Align::Center);
    if (!tv.soundKnown) continue;
    const int y = bottom - tv.sound[index] * (bottom - top) / 255;
    const Color ink = tv.muted ? pal::kRec : tv.audioMuted ? pal::kWarn : trackColor(fxTrack);
    c.ring(x, y, 3.8f, 1.4f, ink);
  }
}

void effects(Scene& s, Rect g, int track) {
  const auto& m = s.m;
  const int split = g.x + g.w * 55 / 100;
  const Rect left{s.L.sideBySide ? g.x : g.x + 8, g.y, s.L.sideBySide ? split - g.x - 12 : g.w - 16,
                  s.L.sideBySide ? g.h : g.h * 57 / 100};
  const Rect right = s.L.sideBySide ? Rect{split + 10, g.y, g.x1() - split - 10, g.h}
                                   : Rect{g.x, left.y1() + 10, g.w, g.y1() - left.y1() - 10};
  const bool hasParams = m.params[0].name && m.params[0].name[0];
  s.c.text(left.x, left.y, hasParams ? "FX PARAMETERS" : m.pageName, s.L.lab, pal::kDim3);
  const int cell = left.w / 4;
  if (hasParams) {
    for (int i = 0; i < 4; ++i) {
      ParamView param = m.params[i];
      if (param.index == opz::kFilter && Canvas::textWidth(param.name,s.L.lab) + 8 >= cell) param.name = "FLT";
      drawParam(s.c, s.L, {left.x + i*cell, left.y + 23, cell - 5, 61}, param, pal::kEnc[i], m.touched == i);
    }
  }
  const int graphTop = left.y + (hasParams ? 88 : 25);
  drawGraphic(s, {left.x, graphTop, left.w, left.y1() - graphTop}, track);
  if (s.L.sideBySide) s.c.vline(split, g.y + 16, g.h - 16, pal::kHair);
  sendLevels(s, right, track);
}

void performance(Scene& s, int track) {
  const Rect b = s.L.body;
  const bool wide = s.L.sideBySide;
  const int split = b.x + b.w * 76 / 100;
  const Rect pads{b.x, b.y + 24, wide ? split - b.x - 10 : b.w, wide ? b.h - 25 : b.h * 56 / 100};
  s.c.text(b.x, b.y, "NOTE ACTIVITY", s.L.lab, pal::kViolet);
  drawGraphic(s, pads, track);
  if (wide) s.c.vline(split, b.y + 9, b.h - 16, pal::kHair);
  const int x = wide ? split + 13 : b.x, y = wide ? b.y + 6 : pads.y1() + 8;
  const TrackView& tv = s.m.tracks[track];
  char note[16], velocity[8];
  if (tv.noteAge != 255) snprintf(velocity, sizeof velocity, "%02u", static_cast<unsigned>(tv.noteVelocity));
  else snprintf(velocity, sizeof velocity, "--");
  s.c.text(x, y, "LAST NOTE", s.L.lab, pal::kDim3);
  s.c.display(x, y + 20, tv.noteAge == 255 ? "--" : noteName(tv.noteValue, note), 39, pal::kViolet);
  const int vx = wide ? x : b.cx(), vy = wide ? y + 71 : y;
  s.c.text(vx, vy, "VELOCITY", s.L.lab, pal::kDim3);
  s.c.display(vx, vy + 21, velocity, 29, pal::kInk);
}

}  // namespace

void drawInstrumentLike(Scene& s, ScreenId id) {
  const UiModel& m = s.m;
  const Layout& l = s.L;
  Canvas& c = s.c;
  const int headerX = drawHeader(s);
  if (m.track < 0) {
    c.display(l.w / 2, l.h / 2 - 12, "NO TRACK", 24, pal::kDim3, Align::Center);
    return;
  }
  const int track = m.track;
  if (id == ScreenId::Effects) {
    effects(s, l.body, track);
  } else if (id == ScreenId::Perform) {
    performance(s, track);
  } else {
    // No top bar: the track name and page head the illustration column; the controls use the full height.
    const Rect b{l.body.x, 8, l.body.w, l.body.y1() - 8};
    const int split = b.x + b.w * 64 / 100;
    const int artTop = 40;
    const Rect art = l.sideBySide ? Rect{b.x, artTop, split - b.x - 16, b.y1() - artTop - 2}
                                 : Rect{b.x, artTop, b.w, (b.y1() - artTop) / 2 - 9};
    const Rect controls = l.sideBySide ? Rect{split + 16, b.y + 4, b.x1() - split - 16, b.h - 4}
                                       : Rect{b.x + 6, art.y1() + 8, b.w - 12, b.y1() - art.y1() - 8};

    // The page follows the track icon drawn by drawHeader.
    if (track <= 7 || track == 10 || track == 13)
      drawPageIndicator(c, headerX + 8, m.page, m.pageName, track == 10);
    else c.small(panelPx(headerX + 8), panelPx(5), m.pageName, kHeaderText, pal::kDim3);

    const Plot plot{c, art.inset(2)};
    const auto& first = m.params[0];
    const bool hasParams = first.name && first.name[0];
    if (hasParams && first.index == opz::kAttack) envelope(plot, m.params);
    else if (hasParams && first.index == opz::kLfoDepth && track != 6) lfo(plot, m.params);
    else if (hasParams && first.index == opz::kFx1Send) routing(plot, l, m.params);
    else drawGraphic(s, art, track);

    if (hasParams && l.sideBySide) {  // narrow column, the four encoders stacked
      const int height = std::min(60, controls.h / 4);
      const int top = controls.y + (controls.h - 4*height) / 2;
      for (int i = 0; i < 4; ++i)
        drawParam(c, l, {controls.x, top + i*height, controls.w, height - 10}, m.params[i], pal::kEnc[i], m.touched == i);
    } else if (hasParams) {
      const int width = controls.w / 2, height = std::min(74, controls.h / 2);
      const int top = controls.y + (controls.h - 2*height) / 2;
      for (int i = 0; i < 4; ++i) {
        const Rect r{controls.x + (i % 2)*width, top + (i / 2)*height, width - 12, height - 8};
        drawParam(c, l, r, m.params[i], pal::kEnc[i], m.touched == i);
      }
    } else {
      c.text(controls.x, controls.cy() - 18, track >= 14 ? "SCHEMATIC" : "PARAMETERS", l.lab, pal::kDim3);
      c.display(controls.x, controls.cy() + 5, "--", 29, pal::kDim2);
    }
  }
  drawStepStrip(s, l.steps, track);
}

}  // namespace ui
