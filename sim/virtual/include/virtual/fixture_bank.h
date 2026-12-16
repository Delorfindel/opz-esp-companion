// SPDX-License-Identifier: MIT
// Loads the recorded demo bank (Galax-z demo-session, recorded from OP-FREE's FakeOpz; tests/fixtures/demo-session.hex,
// MIT, Copyright (c) 2026 Luis Tosado / Lourens Smit and the op-z-engines contributors) by inflating its $09/$0A parts
// and $0C frame with the engine's inflater.
#pragma once
#include <string>

#include "virtual/codec.h"

namespace opz::sim {

bool parseHex(const std::string& s, Bytes& out);

struct RecordedSession {
  Bytes bank;                 // 342,272 bytes
  Bytes global;               // 568 bytes
  Bytes compressedBank;       // the recorded zlib stream, exactly as sent
  Bytes compressedGlobal;     // the recorded $0C payload
  int address = 0;
};
bool loadRecordedSession(const std::string& hexFramesPath, RecordedSession& out, std::string& err);

}  // namespace opz::sim
