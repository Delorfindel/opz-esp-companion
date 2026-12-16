// SPDX-License-Identifier: MIT
#include "opz/outgoing.h"
#include <cstring>
#include "opz/sysex.h"

namespace opz {

namespace {
struct OutgoingMessage {
  uint8_t id;
  size_t size;
  const uint8_t* prefix;
  size_t prefixSize;
};

const OutgoingMessage* outgoingMessage(uint8_t id) {
  static constexpr OutgoingMessage messages[] = {
      {kOutHello, sizeof kHelloPayload, kHelloPayload, sizeof kHelloPayload},
      {kOutBankRequest, sizeof kBankRequestPayload, kBankRequestPayload, sizeof kBankRequestPayload},
      {kOutBankAck, 8, kBankAckPrefix, sizeof kBankAckPrefix},
      {kOutMidiQuery, 0, nullptr, 0},
  };
  for (const auto& message : messages)
    if (message.id == id) return &message;
  return nullptr;
}

bool allowedPayload(uint8_t id, const uint8_t* p, size_t n) {
  const auto* message = outgoingMessage(id);
  return message && n == message->size &&
         (message->prefixSize == 0 || (p && std::memcmp(p, message->prefix, message->prefixSize) == 0));
}
}  // namespace

bool outgoingAllowed(uint8_t id) { return outgoingMessage(id) != nullptr; }

bool sendAudited(SysExSink& sink, uint8_t id, const uint8_t* payload, size_t n, uint32_t* framesOut, uint32_t* refused) {
  if (!allowedPayload(id, payload, n)) {
    if (refused) (*refused)++;
    return false;
  }
  uint8_t buf[64];
  size_t len = 0;
  if (!sysex::frame(id, payload, n, buf, sizeof buf, &len)) {
    if (refused) (*refused)++;
    return false;
  }
  bool ok = sink.sendSysEx(buf, len);
  if (ok && framesOut) (*framesOut)++;
  return ok;
}

}  // namespace opz
