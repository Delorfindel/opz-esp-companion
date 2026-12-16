// SPDX-License-Identifier: MIT
#pragma once

#include <CoreMIDI/CoreMIDI.h>

#include <array>
#include <mutex>
#include <vector>

#include "opz/companion.h"

namespace opz_desktop {

// Only the desktop thread calls the companion and sends MIDI. CoreMIDI's
// receive thread copies bytes into a bounded mailbox.
class UsbMidi final : private opz::SysExSink {
 public:
  UsbMidi();
  ~UsbMidi();
  bool open();
  void step(double now);
  const opz::OpzState& state() const { return companion_.state(); }

 private:
  bool sendSysEx(const uint8_t* frame, size_t len) override;
  static void read(const MIDIPacketList* packets, void* context, void* connection);
  void scan(double now);
  void detach();

  MIDIClientRef client_ = 0;
  MIDIPortRef input_ = 0, output_ = 0;
  MIDIEndpointRef source_ = 0, destination_ = 0;
  double nextScan_ = 0;
  bool ambiguous_ = false;

  std::mutex mutex_;
  uintptr_t generation_ = 0;
  bool receiving_ = false, overflow_ = false;
  size_t pendingSize_ = 0;
  std::array<uint8_t, 16 * 1024> pending_, drain_;

  std::vector<uint8_t> bank_, scratch_, compressed_, sysex_;
  opz::Companion companion_;
};

}  // namespace opz_desktop
