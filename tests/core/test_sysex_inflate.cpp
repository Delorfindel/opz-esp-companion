// SPDX-License-Identifier: MIT
// Tests after Galax-z StateSyncTests (SysExTests), InflateTests, FuzzTests (MIT, Copyright (c) 2026 Luis Tosado).
#include <algorithm>
#include "rig.h"

using namespace opz;
using rig::Bytes;

TEST_CASE("pack7 round trips and matches the known vector") {
  Bytes data(300);
  for (size_t i = 0; i < data.size(); i++) data[i] = static_cast<uint8_t>((i * 37 + 11) & 0xFF);
  Bytes packed(sysex::pack7Size(data.size()));
  size_t n = 0;
  REQUIRE(sysex::pack7(data.data(), data.size(), packed.data(), packed.size(), &n));
  CHECK(n == packed.size());
  for (uint8_t b : packed) CHECK(b <= 0x7F);
  Bytes back(data.size());
  size_t m = 0;
  REQUIRE(sysex::unpack7(packed.data(), n, back.data(), back.size(), &m));
  CHECK(back == data);
  const uint8_t two[] = {0x80, 0x01};
  uint8_t out[3];
  REQUIRE(sysex::pack7(two, 2, out, 3, &n));
  CHECK(n == 3);
  CHECK(out[0] == 0x01); CHECK(out[1] == 0x00); CHECK(out[2] == 0x01);
  // every length 0..40 round trips
  for (size_t len = 0; len <= 40; len++) {
    Bytes d(len, 0xA5), p(sysex::pack7Size(len)), r(len);
    size_t pn = 0, rn = 0;
    REQUIRE(sysex::pack7(d.data(), len, p.data(), p.size(), &pn));
    REQUIRE(sysex::unpack7(p.data(), pn, r.data(), r.size(), &rn));
    CHECK(rn == len);
    CHECK(r == d);
  }
}

TEST_CASE("pack7/unpack7 reject bad input and small buffers") {
  uint8_t out[8];
  size_t n = 0;
  const uint8_t eight[] = {0x00, 0x80};
  CHECK_FALSE(sysex::unpack7(eight, 2, out, sizeof out, &n));
  const uint8_t ok[] = {0x01, 0x05, 0x06};
  CHECK(sysex::pack7Size(SIZE_MAX) == 0);
  CHECK_FALSE(sysex::pack7(ok, SIZE_MAX, out, sizeof out, &n));
  CHECK_FALSE(sysex::frame(0, ok, SIZE_MAX, out, sizeof out, &n));
  CHECK_FALSE(sysex::unpack7(ok, 3, out, 1, &n));  // needs 2
  CHECK_FALSE(sysex::unpack7(ok, 3, nullptr, 2, &n));
  CHECK(sysex::unpack7(ok, 3, out, 2, &n));
  CHECK(n == 2);
  CHECK(out[0] == 0x85);
  CHECK_FALSE(sysex::pack7(ok, 3, out, 3, &n));  // needs 4
  CHECK_FALSE(sysex::pack7(nullptr, 3, out, 8, &n));
  const uint8_t lone[] = {0x7F};  // a mask with no data
  CHECK(sysex::unpack7(lone, 1, out, 0, &n));
  CHECK(n == 0);
}

TEST_CASE("frame and decode") {
  Bytes hello = rig::mk(0x00, {0x42, 0x42, 0x06});
  CHECK(hello == rig::frames("statesync-vector-host.hex")[0]);  // as op-free's stateSyncClientHello
  CHECK(rig::mk(0x0F) == Bytes{0xF0, 0x00, 0x20, 0x76, 0x01, 0x0F, 0xF7});
  uint8_t id = 0;
  Bytes p = rig::unwrap(hello, &id);
  CHECK(id == 0);
  CHECK(p == Bytes{0x42, 0x42, 0x06});
  uint8_t buf[16];
  size_t n = 0;
  CHECK_FALSE(sysex::frame(0x80, nullptr, 0, buf, sizeof buf, &n));  // id must be 7-bit
  CHECK_FALSE(sysex::frame(1, p.data(), p.size(), buf, 10, &n));     // too small
  // rejects
  Bytes bad = hello;
  uint8_t pl[8];
  bad[1] = 0x01;
  CHECK_FALSE(sysex::decode(bad.data(), bad.size(), pl, 8, &id, &n));  // wrong header
  bad = hello; bad.back() = 0x00;
  CHECK_FALSE(sysex::decode(bad.data(), bad.size(), pl, 8, &id, &n));  // no F7
  bad = hello; bad[7] = 0x90;
  CHECK_FALSE(sysex::decode(bad.data(), bad.size(), pl, 8, &id, &n));  // 8-bit data
  bad = hello; bad[6] = 0xF7;
  CHECK_FALSE(sysex::decode(bad.data(), bad.size(), pl, 8, &id, &n));  // F7 inside
  bad = hello; bad[5] = 0x90;
  CHECK_FALSE(sysex::decode(bad.data(), bad.size(), pl, 8, &id, &n));  // id 8-bit
  CHECK_FALSE(sysex::decode(hello.data(), 6, pl, 8, &id, &n));         // too short
  CHECK_FALSE(sysex::decode(hello.data(), hello.size(), pl, 1, &id, &n));  // payload capacity
  CHECK_FALSE(sysex::decode(nullptr, 0, pl, 8, &id, &n));
}

namespace {
Bytes hx(const char* s) {
  Bytes out;
  opz_fixture::parseHex(s, out);
  return out;
}
// made with Python's zlib, raw deflate (wbits -15): Galax-z InflateTests
const char* kStored = "012c01d3fea54dca182530bb1d6d132cded6237b2ed91e3f721fcb1971174494d6493c9d5c3460be31201e69fedaa0eee8b9997f5c7c2999fdafe593253cd654af4dfad71427a0aeb3fee9232f8af2211f9ee491c5b10becb5563bfc1e6f93427ecbc8fe2955e5cd8e46dc8ed4b7c2764d2a5a4d767706f85d8690024ad6bda3401be9c8cbccc935f6cd1f61226ae15338ae1a34004d33ba0d246ac04c81b1baf23e3bf9eef5f79f2b4934af87f5520b69b94b0d982e85bb55b672a872637acd7466fcb60e0e8ff18463b0e4b2ba29703474f064ac68f700f5b02b3dc666f45bdeaa2ccaedcd2b5157410e4dee4af2b34f430a073447de636c0e806c957ba684d6431fb5ead7424d09e15d024c5848f23d1fa6f7361d7f618d1532e70e20e2a6668de7f47e8467e546d53ec8e2a1257bdb";
const char* kFixed = "cb48cdc9c957c840277514fc0374a31401";
const char* kDynamic = "0dc9d10980300c045047b9057401a7097a345235c50bb438bdbedf974e449b5f54b2093a469237f2b1ad6a45b1d3c6bff2e8423a2f98b0476ac1f401";

InflateStatus raw(const Bytes& b, size_t cap, Bytes* out = nullptr) {
  Bytes o(cap + 1);
  size_t n = 0;
  InflateStatus s = rawInflate(b.data(), b.size(), o.data(), cap, &n);
  if (out && s == InflateStatus::Ok) out->assign(o.begin(), o.begin() + n);
  return s;
}
}  // namespace

TEST_CASE("raw inflate: stored, fixed, dynamic blocks") {
  Bytes out, s = hx(kStored);
  REQUIRE(raw(s, 300, &out) == InflateStatus::Ok);
  CHECK(out == Bytes(s.begin() + 5, s.end()));
  REQUIRE(raw(hx(kFixed), 100, &out) == InflateStatus::Ok);
  const char* hello = "hello hello hello hello, OP-Z!";
  CHECK(out == Bytes(hello, hello + strlen(hello)));
  Bytes dyn = hx(kDynamic);
  CHECK(((dyn[0] >> 1) & 3) == 2);
  REQUIRE(raw(dyn, 100, &out) == InflateStatus::Ok);
  const char* t = "the op-z keeps sixteen tracks; galax-z shows them as dots. ";
  Bytes want(t, t + strlen(t));
  want.push_back(0);
  CHECK(out == want);
}

TEST_CASE("raw inflate: too long, cut short, bad distance") {
  CHECK(raw(hx(kFixed), 10) == InflateStatus::TooLong);
  CHECK(raw(hx(kStored), 10) == InflateStatus::TooLong);
  Bytes dyn = hx(kDynamic);
  for (size_t n : {size_t(0), size_t(1), size_t(5), dyn.size() / 2, dyn.size() - 1}) {
    Bytes cut(dyn.begin(), dyn.begin() + n);
    CHECK(raw(cut, 100) != InflateStatus::Ok);
  }
  // fixed block: length code 257 at distance code 0 with nothing written yet -> 0x03 0x02 0x00 style stream
  // bits: final 1, type 01, 257 = 0000001 (7 bits MSB first), dist 00000, end 0000000
  Bytes bits;
  int n = 0;
  auto put = [&](uint32_t v, int count, bool msbFirst) {
    for (int i = 0; i < count; i++) {
      int bit = msbFirst ? (v >> (count - 1 - i)) & 1 : (v >> i) & 1;
      if (n % 8 == 0) bits.push_back(0);
      bits.back() |= static_cast<uint8_t>(bit << (n % 8));
      n++;
    }
  };
  put(1, 1, false); put(1, 2, false); put(1, 7, true); put(0, 5, true); put(0, 7, true);
  CHECK(raw(bits, 10) == InflateStatus::Corrupt);
  // reserved block type 3
  CHECK(raw(Bytes{0x07}, 10) == InflateStatus::Corrupt);
}

TEST_CASE("zlib: header, adler, size") {
  Bytes z = hx("789c4b4c4a0600024d0127");  // "abc"
  uint8_t out[8];
  size_t n = 0;
  CHECK(zlibInflate(z.data(), z.size(), out, sizeof out, &n) == InflateStatus::Ok);
  CHECK(n == 3);
  CHECK(zlibInflateExact(z.data(), z.size(), out, 3) == InflateStatus::Ok);
  CHECK(zlibInflateExact(z.data(), z.size(), out, 4) == InflateStatus::SizeMismatch);
  CHECK(zlibInflate(z.data(), z.size(), out, 2, &n) == InflateStatus::TooLong);
  Bytes b = z; b.back() ^= 1;
  CHECK(zlibInflate(b.data(), b.size(), out, sizeof out, &n) == InflateStatus::BadChecksum);
  b = z; b.push_back(0);
  CHECK(zlibInflate(b.data(), b.size(), out, sizeof out, &n) == InflateStatus::BadChecksum);
  b = z; b[1] = 0x9d;  // fails the header check
  CHECK(zlibInflate(b.data(), b.size(), out, sizeof out, &n) == InflateStatus::BadHeader);
  b = z; b[0] = 0x79; b[1] = 0x01;  // method 9? 0x79&15=9
  CHECK(zlibInflate(b.data(), b.size(), out, sizeof out, &n) == InflateStatus::BadHeader);
  b = z; b[1] = static_cast<uint8_t>(0x9c | 0x20);  // preset dictionary bit (check bits invalid too)
  CHECK(zlibInflate(b.data(), b.size(), out, sizeof out, &n) == InflateStatus::BadHeader);
  CHECK(zlibInflate(z.data(), 5, out, sizeof out, &n) == InflateStatus::BadHeader);
  CHECK(adler32(reinterpret_cast<const uint8_t*>("Wikipedia"), 9) == 0x11E60398u);
}

TEST_CASE("zlib conformance against op-free's python-zlib cases") {
  bool ok = false;
  auto rows = opz_fixture::loadTokens(opz_fixture::fixturePath("deflate-cases.txt"), &ok);
  REQUIRE(ok);
  REQUIRE(rows.size() > 100);
  for (auto& r : rows) {
    REQUIRE(r.size() == 2);
    Bytes in, z;
    REQUIRE(opz_fixture::parseHex(r[0], in));
    REQUIRE(opz_fixture::parseHex(r[1], z));
    Bytes out(in.size() + 1);
    size_t n = 0;
    InflateStatus s = zlibInflate(z.data(), z.size(), out.data(), in.size(), &n);
    REQUIRE_MESSAGE(s == InflateStatus::Ok, inflateStatusName(s));
    CHECK(n == in.size());
    CHECK(std::equal(in.begin(), in.end(), out.begin()));
    // one byte short of capacity must refuse
    if (!in.empty()) CHECK(zlibInflate(z.data(), z.size(), out.data(), in.size() - 1, &n) == InflateStatus::TooLong);
  }
}

TEST_CASE("the fixture bank inflates to exactly 342,272 bytes with a valid Adler-32") {
  Bytes z;
  for (auto& f : rig::frames("statesync-vector-opz.hex")) {
    int id = rig::idOf(f);
    if (id == 0x09 || id == 0x0A) { Bytes p = rig::unwrap(f); z.insert(z.end(), p.begin() + 6, p.end()); }
  }
  CHECK(z.size() > 4000);
  CHECK(z[0] == 0x78);
  Bytes out(kBankSize);
  CHECK(zlibInflateExact(z.data(), z.size(), out.data(), out.size()) == InflateStatus::Ok);
  // a corrupt copy never crashes or succeeds
  Bytes o2(kBankSize);
  rig::Rng r(7);
  for (int i = 0; i < 300; i++) {
    Bytes b = z;
    for (int k = 0, m = 1 + r.below(4); k < m; k++) b[r.below(b.size())] ^= static_cast<uint8_t>(1 + r.below(255));
    if (r.below(4) == 0) b.resize(r.below(b.size()));
    CHECK(zlibInflateExact(b.data(), b.size(), o2.data(), o2.size()) != InflateStatus::Ok);
  }
}

TEST_CASE("inflate fuzz: garbage never crashes (fixed seed)") {
  rig::Rng r(1);
  Bytes seeds[3] = {hx(kStored), hx(kFixed), hx(kDynamic)};
  uint8_t out[512];
  for (int i = 0; i < 6000; i++) {
    Bytes b = seeds[r.below(3)];
    for (uint32_t k = 0, m = 1 + r.below(6); k < m; k++) b[r.below(b.size())] ^= static_cast<uint8_t>(1 + r.below(255));
    size_t n = 0;
    (void)rawInflate(b.data(), b.size(), out, sizeof out, &n);
    Bytes g(r.below(200));
    for (auto& x : g) x = static_cast<uint8_t>(r.next());
    (void)rawInflate(g.data(), g.size(), out, 400, &n);
    // as zlib members, with a valid header in front
    Bytes z = {0x78, 0x01};
    z.insert(z.end(), g.begin(), g.end());
    (void)zlibInflate(z.data(), z.size(), out, sizeof out, &n);
  }
  for (int first = 0; first < 256; first++) {
    Bytes b(41, 0xFF);
    b[0] = static_cast<uint8_t>(first);
    size_t n = 0;
    (void)rawInflate(b.data(), b.size(), out, 64, &n);
  }
  CHECK(true);
}
