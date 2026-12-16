// SPDX-License-Identifier: MIT
#include "opz/ble_midi.h"

#include <cstring>

#include "opz/midi_stream.h"

namespace opz {

void BleMidiDecoder::reset() {
  inSysex_ = false;
  out_.reset();
}

void BleMidiDecoder::onPacket(const uint8_t* data, size_t len) {
  stats_.packets++;
  auto malformed = [&] {
    stats_.malformed++;
    if (inSysex_) reset();  // discard a truncated SysEx without delivering F7
  };
  // Header: bit7=1, bit6=0. Need at least header + one more byte.
  if (!data || len < 2 || (data[0] & 0xC0) != 0x80) return malformed();
  // Only a SysEx continuation can start with data rather than a timestamp.
  if (!(data[1] & 0x80) && !inSysex_) return malformed();
  size_t i = 1;
  while (i < len) {
    uint8_t b = data[i++];
    if (b & 0x80) {  // timestamp-low, even when it looks like F7 or F8
      if (i == len) return malformed();
      b = data[i++];
      if (b >= 0x80 && b < 0xF8) inSysex_ = b == 0xF0;  // realtime preserves SysEx
    }
    out_.feedByte(b);
  }
}

namespace {
constexpr size_t kMaxPacket = 520;  // > max ATT MTU 517 - 3
}

bool bleMidiEncode(const uint8_t* msg, size_t len, size_t maxPacket, uint16_t timestampMs, BlePacketEmit emit,
                   void* ctx) {
  if (msg == nullptr || emit == nullptr || len == 0 || maxPacket < 5) return false;
  if (maxPacket > kMaxPacket) maxPacket = kMaxPacket;
  const uint8_t hdr = static_cast<uint8_t>(0x80 | ((timestampMs >> 7) & 0x3F));
  const uint8_t ts = static_cast<uint8_t>(0x80 | (timestampMs & 0x7F));
  uint8_t buf[kMaxPacket];

  if (msg[0] != 0xF0) {  // short message: single packet
    if (len > maxPacket - 2) return false;
    buf[0] = hdr;
    buf[1] = ts;
    memcpy(buf + 2, msg, len);
    return emit(ctx, buf, len + 2);
  }
  if (len < 2 || msg[len - 1] != 0xF7) return false;
  const uint8_t* d = msg + 1;
  size_t nd = len - 2;
  for (size_t k = 0; k < nd; ++k)
    if (d[k] & 0x80) return false;

  buf[0] = hdr;
  buf[1] = ts;
  buf[2] = 0xF0;
  size_t n = 3;
  for (;;) {
    size_t take = maxPacket - n;
    if (take > nd) take = nd;
    memcpy(buf + n, d, take);
    n += take;
    d += take;
    nd -= take;
    if (nd == 0 && n + 2 <= maxPacket) {
      buf[n++] = ts;
      buf[n++] = 0xF7;
      return emit(ctx, buf, n);
    }
    if (!emit(ctx, buf, n)) return false;
    n = 1;  // header stays in buf[0], even for a final packet containing only ts F7
  }
}

}  // namespace opz
