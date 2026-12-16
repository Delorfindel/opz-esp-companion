// SPDX-License-Identifier: MIT
#include "opz/midi_stream.h"

namespace opz {

MidiStreamParser::MidiStreamParser(uint8_t* sysexBuffer, size_t capacity, MidiHandler& handler)
    : buf_(sysexBuffer), cap_(sysexBuffer ? capacity : 0), handler_(handler) {}

void MidiStreamParser::reset() {
  len_ = 0;
  inSysex_ = false;
  overflow_ = false;
  running_ = 0;
  dataCount_ = 0;
  skip_ = 0;
}

void MidiStreamParser::feed(const uint8_t* data, size_t len) {
  if (!data) return;
  for (size_t i = 0; i < len; i++) feedByte(data[i]);
}

void MidiStreamParser::feedByte(uint8_t b) {
  if (b >= 0xF8) {  // real-time: allowed anywhere, changes nothing else
    handler_.onRealtime(b);
    return;
  }
  if (b & 0x80) {
    if (inSysex_) {
      if (b == 0xF7) {
        inSysex_ = false;
        if (overflow_) {
          stats_.sysexOverflow++;
        } else {
          buf_[len_++] = 0xF7;  // room is reserved for it
          stats_.sysexComplete++;
          handler_.onSysEx(buf_, len_);
        }
        len_ = 0;
        overflow_ = false;
        return;
      }
      stats_.sysexAborted++;  // any other status ends it; handled below as a new message
      inSysex_ = false;
      len_ = 0;
      overflow_ = false;
    }
    dataCount_ = 0;
    skip_ = 0;
    if (b == 0xF0) {
      running_ = 0;
      inSysex_ = true;
      len_ = 0;
      overflow_ = cap_ < 2;
      if (!overflow_) buf_[len_++] = 0xF0;
    } else if (b == 0xF7) {
      // stray EOX: ignored
    } else if (b >= 0xF0) {  // system common: cancels running status
      running_ = 0;
      if (b == 0xF1 || b == 0xF3) skip_ = 1;
      else if (b == 0xF2) skip_ = 2;
    } else {
      running_ = b;
    }
    return;
  }
  // data byte
  if (inSysex_) {
    if (overflow_) return;
    if (len_ + 2 > cap_) {  // this byte plus the closing F7 must fit
      overflow_ = true;
      return;
    }
    buf_[len_++] = b;
    return;
  }
  if (skip_) { skip_--; return; }
  if (!running_) { stats_.strayDataBytes++; return; }
  data_[dataCount_++] = b;
  uint8_t need = ((running_ & 0xF0) == 0xC0 || (running_ & 0xF0) == 0xD0) ? 1 : 2;
  if (dataCount_ >= need) {
    uint8_t d1 = data_[0], d2 = need == 2 ? data_[1] : 0;
    dataCount_ = 0;
    handler_.onChannelMessage(running_, d1, d2);
  }
}

}  // namespace opz
