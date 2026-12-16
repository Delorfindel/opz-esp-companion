// SPDX-License-Identifier: MIT
// Header-only loader for the text fixtures in tests/fixtures (see tools/import_fixtures.py). Host-side only
// (uses the heap). Used by the unit tests and the virtual OP-Z.
#pragma once
#include <cstdint>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

namespace opz_fixture {

inline bool parseHex(const std::string& s, std::vector<uint8_t>& out) {
  out.clear();
  if (s == "-") return true;
  if (s.size() % 2) return false;
  auto nib = [](char c) -> int {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
  };
  for (size_t i = 0; i < s.size(); i += 2) {
    int a = nib(s[i]), b = nib(s[i + 1]);
    if (a < 0 || b < 0) return false;
    out.push_back(static_cast<uint8_t>(a * 16 + b));
  }
  return true;
}

// Non-comment, non-blank lines split on whitespace. Empty result + ok=false if the file cannot be read.
inline std::vector<std::vector<std::string>> loadTokens(const std::string& path, bool* ok = nullptr) {
  std::vector<std::vector<std::string>> rows;
  std::ifstream f(path);
  if (ok) *ok = static_cast<bool>(f);
  std::string line;
  while (std::getline(f, line)) {
    if (!line.empty() && line.back() == '\r') line.pop_back();
    size_t a = line.find_first_not_of(" \t");
    if (a == std::string::npos || line[a] == '#') continue;
    std::istringstream is(line);
    std::vector<std::string> row;
    for (std::string w; is >> w;) row.push_back(w);
    rows.push_back(row);
  }
  return rows;
}

// One hex frame per line -> frames.
inline std::vector<std::vector<uint8_t>> loadFrames(const std::string& path, bool* ok = nullptr) {
  std::vector<std::vector<uint8_t>> frames;
  bool good = true;
  bool readable = false;
  for (const auto& row : loadTokens(path, &readable)) {
    std::vector<uint8_t> b;
    if (row.size() != 1 || !parseHex(row[0], b)) { good = false; break; }
    frames.push_back(std::move(b));
  }
  if (ok) *ok = readable && good;
  return frames;
}

inline std::string fixturePath(const std::string& name) {
#ifdef OPZ_FIXTURES_DIR
  return std::string(OPZ_FIXTURES_DIR) + "/" + name;
#elif defined(OPZ_SOURCE_DIR)
  return std::string(OPZ_SOURCE_DIR) + "/tests/fixtures/" + name;
#else
  return "tests/fixtures/" + name;
#endif
}

}  // namespace opz_fixture
