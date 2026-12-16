// SPDX-License-Identifier: MIT
// Outgoing-message safety audit. The companion is read-only: the only SysEx ids it may ever put on the wire are the
// StateSync session messages below. Every outgoing frame goes through sendAudited(); anything else is refused and
// counted (see docs/protocol.md, outgoing-message audit table).
#pragma once
#include <cstddef>
#include <cstdint>
#include "opz/companion.h"

namespace opz {

constexpr uint8_t kOutHello = 0x00;        // $00 hello (client id 0x4242, protocol 6)
constexpr uint8_t kOutBankRequest = 0x08;  // $08 resend bank
constexpr uint8_t kOutBankAck = 0x0B;      // $0B ack of one bank part
constexpr uint8_t kOutMidiQuery = 0x0F;    // $0F MIDI-settings query
constexpr uint8_t kHelloPayload[] = {0x42, 0x42, 6};
constexpr uint8_t kBankRequestPayload[] = {0xFF, 0xFF, 0xFF, 0xFF};
constexpr uint8_t kBankAckPrefix[] = {0x09, 0, 0, 0};

// The single static allow-list.
bool outgoingAllowed(uint8_t id);

// Frames (id, payload) and sends through `sink` only if allowed. Increments *framesOut on success, *refused when the
// id or payload is refused (the frame is then not even built). Returns true if the sink accepted the frame.
bool sendAudited(SysExSink& sink, uint8_t id, const uint8_t* payload, size_t n, uint32_t* framesOut, uint32_t* refused);

}  // namespace opz
