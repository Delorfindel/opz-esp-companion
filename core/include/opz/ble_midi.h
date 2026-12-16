// SPDX-License-Identifier: MIT
// Bluetooth LE MIDI 1.0 packet codec (Apple/MMA BLE-MIDI spec). Portable: no BLE stack here.
#pragma once
#include <cstddef>
#include <cstdint>

namespace opz {

class MidiStreamParser;

struct BleMidiStats {
  uint32_t packets = 0;
  uint32_t malformed = 0;  // missing header/timestamp bits, truncated message
};

// Strips the BLE-MIDI header and timestamp bytes and forwards the MIDI byte stream to a MidiStreamParser.
// SysEx may span packets: continuation packets carry only the header byte then data bytes.
class BleMidiDecoder {
 public:
  explicit BleMidiDecoder(MidiStreamParser& out) : out_(out) {}
  void onPacket(const uint8_t* data, size_t len);
  void reset();
  const BleMidiStats& stats() const { return stats_; }

 private:
  MidiStreamParser& out_;
  bool inSysex_ = false;
  BleMidiStats stats_;
};

// Splits one complete MIDI message (typically a SysEx F0..F7) into BLE-MIDI packets of at most
// `maxPacket` bytes (ATT MTU - 3). Calls `emit` for each packet. Returns false if it cannot fit
// (maxPacket < 5) or emit fails.
using BlePacketEmit = bool (*)(void* ctx, const uint8_t* packet, size_t len);
bool bleMidiEncode(const uint8_t* msg, size_t len, size_t maxPacket, uint16_t timestampMs,
                   BlePacketEmit emit, void* ctx);

}  // namespace opz
