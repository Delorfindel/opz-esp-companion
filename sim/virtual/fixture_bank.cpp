// SPDX-License-Identifier: MIT
#include "virtual/fixture_bank.h"

#include <charconv>
#include <fstream>

#include "opz/inflate.h"
#include "virtual/layout.h"

namespace opz::sim {

bool parseHex(const std::string& s, Bytes& out) {
  out.clear();
  if (s.size() % 2) return false;
  for (size_t i = 0; i < s.size(); i += 2) {
    uint8_t byte;
    const char* end = s.data() + i + 2;
    auto parsed = std::from_chars(end - 2, end, byte, 16);
    if (parsed.ec != std::errc{} || parsed.ptr != end) return false;
    out.push_back(byte);
  }
  return true;
}

bool loadRecordedSession(const std::string& path, RecordedSession& out, std::string& err) {
  std::ifstream f(path);
  if (!f) { err = "cannot open " + path; return false; }
  std::string line;
  out = RecordedSession();
  bool haveGlobal = false;
  while (std::getline(f, line)) {
    while (!line.empty() && (line.back() == '\r' || line.back() == ' ')) line.pop_back();
    if (line.empty() || line[0] == '#') continue;
    Bytes raw;
    ParsedFrame pf;
    if (!parseHex(line, raw) || !parseFrame(raw.data(), raw.size(), pf)) { err = "bad frame line in " + path; return false; }
    if (pf.id == 0x09 || pf.id == 0x0A) {
      if (pf.payload.size() < 7) { err = "short part"; return false; }
      if (out.compressedBank.empty()) out.address = pf.payload[0] | (pf.payload[1] << 8);
      out.compressedBank.insert(out.compressedBank.end(), pf.payload.begin() + 6, pf.payload.end());
    } else if (pf.id == 0x0C) {
      out.compressedGlobal = pf.payload;
      haveGlobal = true;
    }
  }
  out.bank.assign(layout::kBankSize, 0);
  if (opz::zlibInflateExact(out.compressedBank.data(), out.compressedBank.size(), out.bank.data(), out.bank.size()) != opz::InflateStatus::Ok) {
    err = "recorded bank does not inflate";
    return false;
  }
  out.global.assign(layout::kGlobalSize, 0);
  if (!haveGlobal || opz::zlibInflateExact(out.compressedGlobal.data(), out.compressedGlobal.size(), out.global.data(), out.global.size()) != opz::InflateStatus::Ok) {
    err = "recorded global block missing or does not inflate";
    return false;
  }
  return true;
}

}  // namespace opz::sim
