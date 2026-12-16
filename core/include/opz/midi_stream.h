// SPDX-License-Identifier: MIT
// Transport-independent MIDI 1.0 byte-stream parser. Every transport (BLE MIDI now, USB MIDI later,
// the in-process virtual OP-Z) turns its framing into a plain MIDI byte stream and feeds it here.
#pragma once
#include <cstddef>
#include <cstdint>

namespace opz {

class MidiHandler {
 public:
  virtual ~MidiHandler() = default;
  // A complete SysEx message, F0 ... F7 inclusive. `data` is only valid during the call.
  virtual void onSysEx(const uint8_t* data, size_t len) = 0;
  // Channel voice message (status 0x80-0xEF) with its 1 or 2 data bytes (d2 = 0 when absent).
  virtual void onChannelMessage(uint8_t status, uint8_t d1, uint8_t d2) = 0;
  // System real-time byte (0xF8 clock, 0xFA start, 0xFB continue, 0xFC stop, ...).
  virtual void onRealtime(uint8_t byte) = 0;
};

struct MidiStreamStats {
  uint32_t sysexComplete = 0;
  uint32_t sysexOverflow = 0;   // messages dropped because they exceeded the buffer
  uint32_t sysexAborted = 0;    // a status byte interrupted a SysEx
  uint32_t strayDataBytes = 0;  // data bytes with no running status
};

// Bounded: SysEx longer than the caller-provided buffer is dropped (counted), never truncated-and-delivered.
class MidiStreamParser {
 public:
  MidiStreamParser(uint8_t* sysexBuffer, size_t capacity, MidiHandler& handler);
  void feed(const uint8_t* data, size_t len);
  void feedByte(uint8_t b);
  void reset();  // drop partial messages and running status (call on disconnect)
  const MidiStreamStats& stats() const { return stats_; }

 private:
  uint8_t* buf_;
  size_t cap_;
  MidiHandler& handler_;
  size_t len_ = 0;
  bool inSysex_ = false;
  bool overflow_ = false;
  uint8_t running_ = 0;
  uint8_t data_[2] = {0, 0};
  uint8_t dataCount_ = 0;
  uint8_t skip_ = 0;  // data bytes of a system common message still to skip
  MidiStreamStats stats_;
};

}  // namespace opz
