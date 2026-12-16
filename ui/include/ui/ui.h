// SPDX-License-Identifier: MIT
// UI entry point shared by the ESP32 firmware and the desktop simulator. Pure C++17: renders into a
// caller-owned RGB565 framebuffer from the read-only OP-Z state. No display or OS dependencies.
#pragma once
#include <cstdint>
#include "opz/companion.h"

namespace ui {

// RGB565, host byte order, stride == width. Width/height are any size >= 160x120; layouts adapt.
struct Framebuffer {
  uint16_t* px = nullptr;
  int width = 0;
  int height = 0;
};

// Rows [y0, y1) changed by the last update; empty when y0 >= y1.
struct Dirty {
  int y0 = 0, y1 = 0;
  int x0 = 0, x1 = 0;  // [x0,x1) when horizontal damage is tracked, otherwise full width
  bool empty() const { return y0 >= y1; }
};

// Optional platform diagnostics shown in the (normally hidden) overlay.
struct Diagnostics {
  bool enabled = false;
  float frameMs = 0, flushMs = 0, fps = 0;
  uint32_t heapFree = 0, psramFree = 0;
  uint32_t blePackets = 0, bleMalformed = 0, bleBytesPerSec = 0;
};

struct UiModel;

// Box-filters a frame rendered at 1.5x (width and height `3/2` of dst) into dst, two output pixels
// per three input pixels on each axis. `srcRows` are the changed source rows; returns the dst rows
// written. Lets a low-density panel keep the reference layout at the same physical size.
Dirty downscale2of3(const Framebuffer& src, const Framebuffer& dst, Dirty srcRows);

class Ui {
 public:
  explicit Ui(Framebuffer fb);
  // fb describes the full layout, but px holds only stripRows rows (multiple of 8).
  // Consume each changed strip synchronously before its buffer is reused.
  using StripSink = void (*)(void*, int y, Framebuffer strip);
  Ui(Framebuffer fb, int stripRows, StripSink sink, void* context);
  ~Ui();
  Ui(const Ui&) = delete;
  Ui& operator=(const Ui&) = delete;

  // Builds the semantic UI model from `s`, routes to the screen for the current OP-Z context and
  // renders when something visible changed or an animation runs. Returns true if pixels changed.
  bool update(const opz::OpzState& s, double now);
  // Render an immutable snapshot when the engine and display use separate tasks.
  bool updateModel(const UiModel& model, double now);
  Dirty dirty() const;
  // Changed rectangles valid until the next update. x1 == 0 means full width.
  const Dirty* dirtyRects(int& count) const;
  // Read-only view of the last update, including frames that produced no dirty rows.
  const UiModel& model() const;
  const char* screenName() const;
  // True while an animation needs frames even without state changes (playback, transitions).
  bool animating() const;
  void setDiagnostics(const Diagnostics& d);

  struct Impl;

 private:
  Impl* impl_;  // allocated once in the constructor
};

}  // namespace ui
