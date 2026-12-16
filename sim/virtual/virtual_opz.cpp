// SPDX-License-Identifier: MIT
// Session / bank-transfer logic follows OP-FREE core/src/fake.ts (Copyright (c) 2026 Lourens Smit and the
// op-z-engines contributors, MIT) and Galax-z DemoOPZ.swift (Copyright (c) 2026 Luis Tosado, MIT).
#include "virtual/virtual_opz.h"

#include <algorithm>
#include <cstring>

#include "virtual/demo_bank.h"
#include "virtual/fixture_bank.h"

namespace opz::sim {
using namespace layout;

namespace {
void append16(Bytes& out, unsigned v) {
  out.push_back(v & 255);
  out.push_back((v >> 8) & 255);
}
}  // namespace

VirtualOpz::VirtualOpz(const VirtualConfig& cfg) : cfg_(cfg), rng_(cfg.seed * 31 + 5) {
  project_ = std::max(0, std::min(9, cfg.project));
  pattern_ = cfg.pattern & 15;
  RecordedSession rs;
  std::string err;
  recorded_ = !cfg.bankFixture.empty() && loadRecordedSession(cfg.bankFixture, rs, err);
  if (recorded_) {
    bank_ = std::move(rs.bank);
    global_ = std::move(rs.global);
    project_ = rs.address >> 4;
    pattern_ = rs.address & 15;
  } else {
    DemoBankOptions o{cfg.seed, project_, cfg.tempo};
    bank_ = makeDemoBank(o);
    global_ = makeDemoGlobal(o);
  }
  midi_ = makeDemoMidiSettings();
  std::memset(levels_, 255, sizeof levels_);
  transfer_ = cfg.transferId;
}

int VirtualOpz::tempo() const { return global_[kTempoAt] | (global_[kTempoAt + 1] << 8); }

double VirtualOpz::sixteenthPeriod() const {
  int bpm = std::max(20, std::min(400, tempo()));
  return 60.0 / (4.0 * bpm);
}

void VirtualOpz::emit(double at, Bytes bytes) {
  auto it = outbox_.end();
  while (it != outbox_.begin() && (it - 1)->at > at) --it;
  outbox_.insert(it, TimedMsg{at, std::move(bytes)});
}

void VirtualOpz::emitFrame(uint8_t id, const Bytes& payload, double at) {
  emit(at < 0 ? now_ : at, makeFrame(id, payload));
}

void VirtualOpz::drain(double now, std::vector<TimedMsg>& out) {
  while (!outbox_.empty() && outbox_.front().at <= now) {
    out.push_back(std::move(outbox_.front()));
    outbox_.pop_front();
  }
}

// ---------------------------------------------------------------------------------------------------------------
// host -> device

void VirtualOpz::receive(const uint8_t* frame, size_t len, double now) {
  advance(now);
  ParsedFrame pf;
  const bool valid = parseFrame(frame, len, pf);
  hostLog_.push_back({now_, pf.id, std::move(pf.payload), valid});
  if (!valid) return;
  const auto& h = hostLog_.back();
  idCount_[h.id & 0x7F]++;
  switch (h.id) {
    case 0x00:
      if (!cfg_.deafToHello) onHello(h.payload);
      break;
    case 0x08:  // restart the bank [fake.ts:416-421]
      if (live(now_)) startBank();
      break;
    case 0x0B:
      if (live(now_) && !cfg_.ackStall) onAck(h.payload);
      break;
    case 0x0E:  // FakeOpz stores the sound; a stock unit's behaviour is unknown
      if (live(now_) && cfg_.applyHostSound && h.payload.size() == 19 && h.payload[0] <= 15)
        std::memcpy(bank_.data() + pattern_ * kPatternSize + kSoundAt + h.payload[0] * kParams, h.payload.data() + 1, kParams);
      break;
    case 0x0F:
      if (live(now_)) emitFrame(0x10, zlibCompress(midi_.data(), midi_.size(), cfg_.compression));
      break;
    default:
      break;
  }
}

void VirtualOpz::onHello(const Bytes& p) {
  bool was = live(now_);
  lastHello_ = now_;
  wasLive_ = true;
  uint8_t c0 = p.size() > 0 ? p[0] : 0, c1 = p.size() > 1 ? p[1] : 0;
  emitFrame(0x01, {(uint8_t)(cfg_.sessionToken >> 8), (uint8_t)(cfg_.sessionToken & 0xFF), c0, c1});
  if (was) return;
  if (cfg_.unitBurst) {
    emitFrame(0x11, {0, 0, 0, 0});
    emitFrame(0x14, {0, 0, 0, 0});
  }
  emitFrame(0x03, panel03());
  if (cfg_.unitBurst) emitFrame(0x04, {0, 0, 0, 0});
  emitFrame(0x07, play07());
  Bytes g = zlibCompress(global_.data(), global_.size(), cfg_.compression);
  emitFrame(0x0C, g);
  startBank();
}

void VirtualOpz::startBank() {
  Bytes z = zlibCompress(bank_.data(), bank_.size(), cfg_.compression);
  if (cfg_.corruptNextBank > 0 && z.size() > 10) {
    z[z.size() / 2] ^= 0x55;
    cfg_.corruptNextBank--;
  }
  compressedSize_ = z.size();
  if (bankStarts_ > 0 && cfg_.bumpTransferOnRestart) transfer_ = (uint16_t)(transfer_ + 1);
  bankStarts_++;
  parts_.clear();
  const size_t chunk = std::max<size_t>(1, cfg_.chunk);
  for (size_t from = 0; from < z.size(); from += chunk) {
    Bytes pl;
    append16(pl, address());
    append16(pl, transfer_);
    append16(pl, parts_.size());
    pl.insert(pl.end(), z.begin() + from, z.begin() + std::min(z.size(), from + chunk));
    parts_.push_back(std::move(pl));
  }
  nextPart_ = 1;
  sendPart(0);
}

void VirtualOpz::sendPart(size_t i) {
  emitFrame(i + 1 == parts_.size() ? 0x0A : 0x09, parts_[i]);
  if (i + 1 == parts_.size()) banksSent_++;
}

void VirtualOpz::onAck(const Bytes& p) {
  if (p.size() != 8 || nextPart_ == 0) return;
  unsigned xfer = p[4] | (p[5] << 8), idx = p[6] | (p[7] << 8);
  if (xfer != transfer_ || idx != nextPart_ - 1) return;  // fake.ts:424-429: anything else is ignored, no timeout
  if (nextPart_ < parts_.size()) sendPart(nextPart_++);
}

// ---------------------------------------------------------------------------------------------------------------
// time

void VirtualOpz::advance(double now) {
  if (now < now_) return;
  tickPlayhead(now);
  now_ = now;
  if (wasLive_ && !live(now_)) {  // the unit ended the session: a half-sent bank is forgotten
    wasLive_ = false;
    parts_.clear();
    nextPart_ = 0;
  }
}

int VirtualOpz::trackSteps(int t) const {
  int c = bank_[pattern_ * kPatternSize + t * kTrackRecord + 4];
  return (c < 1 || c > 16) ? 16 : c;
}
int VirtualOpz::trackLength(int t) const {
  int l = bank_[pattern_ * kPatternSize + t * kTrackRecord + 6];
  if (l == 0 || l == 10) return 1;
  if (l == 9) return 16;
  return std::min(l, 16);
}

Bytes VirtualOpz::positions(uint64_t n) const {
  Bytes b(17, 0);
  for (int t = 0; t < 16; t++) {
    int L = trackLength(t), C = trackSteps(t);
    uint64_t s = n % (uint64_t)(C * L);
    b[t] = (uint8_t)(((s / L) << 4) | (s % L));
  }
  b[16] = (uint8_t)(n & 15);
  return b;
}

int VirtualOpz::playStep(int t) const {
  if (!playing_ || tickIndex_ == 0 || t < 0 || t > 15) return 0;
  return positions(tickIndex_ - 1)[t] >> 4;
}

uint8_t VirtualOpz::channelOf(int t) const { return midi_[16 + t] & 15; }

void VirtualOpz::noteOn(int t, int note, int vel, double at, double dur) {
  uint8_t ch = channelOf(t);
  emit(at, {(uint8_t)(0x90 | ch), (uint8_t)(note & 0x7F), (uint8_t)(vel & 0x7F)});
  emit(at + std::max(0.005, dur), {(uint8_t)(0x80 | ch), (uint8_t)(note & 0x7F), 0});
}

void VirtualOpz::tickPlayhead(double upTo) {
  while (playing_ && nextTick_ <= upTo) {
    uint64_t k = tickIndex_;
    double at = nextTick_;
    if (k > 0 && k % 16 == 0 && live(at)) emitFrame(0x05, positions(k), at);
    if (cfg_.playNotes) {
      const uint8_t* pat = bank_.data() + pattern_ * kPatternSize;
      for (int t = 0; t < 16; t++) {
        if (!midi_[t]) continue;
        int L = trackLength(t), C = trackSteps(t);
        uint64_t s = k % (uint64_t)(C * L);
        if (s % L != 0) continue;
        int step = (int)(s / L);
        int mutebits = (pat[kMutesAt + std::min<int>(pat[kMuteGroupAt], 9) * 4 + (t >> 2)] >> ((t & 3) * 2)) & 3;
        if (mutebits == 2) continue;
        for (int slot = 0; slot < kNotesPerStep[t]; slot++) {
          const uint8_t* n = pat + noteSlotOffset(t, step, slot);
          if (n[4] == 0xFF) continue;
          int32_t dur = (int32_t)(n[0] | (n[1] << 8) | (n[2] << 16) | ((uint32_t)n[3] << 24));
          noteOn(t, n[4], n[5], at, dur / 6200.0 * L * sixteenthPeriod());
        }
      }
    }
    tickIndex_++;
    nextTick_ += sixteenthPeriod();
  }
}

// ---------------------------------------------------------------------------------------------------------------
// panel

Bytes VirtualOpz::panel03() const { return {(uint8_t)(int8_t)octave_, (uint8_t)((track_ & 15) | (playing_ ? 0x10 : 0))}; }

Bytes VirtualOpz::panel06() const {
  Bytes b(4, 0);
  b[0] = (uint8_t)(page_ << 6);
  b[1] = (uint8_t)((heldStep_ < 0 ? 31 : heldStep_) | (shift_ ? 0x20 : 0) | (keys_[(int)PanelKey::Tempo] ? 0x40 : 0) |
                   (keys_[(int)PanelKey::Mixer] ? 0x80 : 0));
  b[2] = (uint8_t)((rec_ ? 0x80 : 0) | (keys_[(int)PanelKey::Screen] ? 0x20 : 0));
  b[3] = (uint8_t)((keys_[(int)PanelKey::Track] ? 1 : 0) | (keys_[(int)PanelKey::Project] ? 2 : 0));
  return b;
}

Bytes VirtualOpz::play07() const {
  Bytes b(20, 0);
  b[0] = (uint8_t)pattern_;
  b[16] = 1;
  b[17] = (uint8_t)address();
  b[18] = 0;
  b[19] = (uint8_t)project_;
  return b;
}

void VirtualOpz::selectTrack(int t, int octave) {
  track_ = t & 15;
  octave_ = octave;
  emitIfLive(0x03, panel03());
}

void VirtualOpz::play() {
  if (playing_) return;
  playing_ = true;
  tickIndex_ = 0;
  nextTick_ = now_;
  if (cfg_.midiStartStop) emit(now_, {0xFA});
  emitIfLive(0x03, panel03());
  emitIfLive(0x05, positions(0));
  tickPlayhead(now_);
}

void VirtualOpz::stop() {
  if (!playing_) return;
  playing_ = false;
  if (cfg_.midiStartStop) emit(now_, {0xFC});
  emitIfLive(0x03, panel03());
}

void VirtualOpz::setPage(int page) {
  page_ = page & 3;
  emitIfLive(0x06, panel06());
}

void VirtualOpz::setButton(bool& button, bool on) {
  if (button == on) return;
  button = on;
  emitIfLive(0x06, panel06());
}

void VirtualOpz::holdKey(PanelKey k, bool on) { setButton(keys_[(int)k], on); }
void VirtualOpz::shift(bool on) { setButton(shift_, on); }
void VirtualOpz::record(bool on) { setButton(rec_, on); }

void VirtualOpz::holdStep(int step) {
  int s = (step < 0 || step > 15) ? -1 : step;
  if (heldStep_ == s) return;
  heldStep_ = s;
  emitIfLive(0x06, panel06());
}

void VirtualOpz::turnKnob(int track, int param, int value) {
  track &= 15;
  if (param < 0 || param >= (int)kParams) return;
  uint8_t* snd = bank_.data() + pattern_ * kPatternSize + kSoundAt + track * kParams;
  snd[param] = (uint8_t)std::max(0, std::min(255, value));
  Bytes p(1 + kParams);
  p[0] = (uint8_t)track;
  std::memcpy(p.data() + 1, snd, kParams);
  emitIfLive(0x0E, p);
}

void VirtualOpz::setMixerLevel(int track, int level) {
  levels_[track & 15] = (uint8_t)std::max(0, std::min(255, level));
  Bytes p(18, 0);
  std::memcpy(p.data(), levels_, 16);
  emitIfLive(0x12, p);
}

// ---------------------------------------------------------------------------------------------------------------
// $02 edits

void VirtualOpz::beginEdits() { batching_ = true; }
void VirtualOpz::endEdits() {
  batching_ = false;
  flushEdits();
}
void VirtualOpz::loseEdit() { ts_++; }

void VirtualOpz::edit(int pattern, uint16_t offset, uint8_t type, const Bytes& data) {
  if (type == 0) {
    if (offset + data.size() > kPatternSize) return;
    std::memcpy(bank_.data() + pattern * kPatternSize + offset, data.data(), data.size());
  }
  // Append directly in wire order, including the target address at the time of this edit.
  append16(batch_, ts_++);
  append16(batch_, offset);
  batch_.push_back(project_ * 16 + pattern);
  batch_.push_back(data.size());
  batch_.push_back(type);
  batch_.insert(batch_.end(), data.begin(), data.end());
  if (!batching_) flushEdits();
}

void VirtualOpz::flushEdits() {
  if (!batch_.empty()) emitIfLive(0x02, batch_);
  batch_.clear();
}

void VirtualOpz::mute(int t, int mode) {
  t &= 15;
  int group = std::min<int>(bank_[pattern_ * kPatternSize + kMuteGroupAt], 9);
  size_t off = kMutesAt + group * 4 + (t >> 2);
  uint8_t cur = bank_[pattern_ * kPatternSize + off];
  int shift = (t & 3) * 2;
  cur = (uint8_t)((cur & ~(3 << shift)) | ((mode & 3) << shift));
  edit(pattern_, off, 0, {cur});
}

void VirtualOpz::setStepNote(int t, int step, int slot, int note, int vel, int32_t dur) {
  t &= 15; step &= 15;
  slot = std::max(0, std::min<int>(slot, kNotesPerStep[t] - 1));
  size_t off = noteSlotOffset(t, step, slot);
  Bytes d = {(uint8_t)(dur & 0xFF), (uint8_t)((dur >> 8) & 0xFF), (uint8_t)((dur >> 16) & 0xFF), (uint8_t)((dur >> 24) & 0xFF),
             (uint8_t)note, (uint8_t)vel, 0, 0};
  edit(pattern_, off, 0, d);
}

void VirtualOpz::clearStep(int t, int step) {
  t &= 15; step &= 15;
  for (int slot = 0; slot < kNotesPerStep[t]; slot++)
    bank_[pattern_ * kPatternSize + noteSlotOffset(t, step, slot) + 4] = 0xFF;
  edit(pattern_, 0, 5, {(uint8_t)t, (uint8_t)step, 0});
}

void VirtualOpz::replacePattern(int pattern) {
  pattern &= 15;
  Bytes other = makeDemoBank({cfg_.seed + 1000 + rng_.below(1000000), project_});
  std::memcpy(bank_.data() + pattern * kPatternSize, other.data() + pattern * kPatternSize, kPatternSize);
  edit(pattern, 0, 2, {});
}

void VirtualOpz::selectPattern(int p) {
  pattern_ = p & 15;
  emitIfLive(0x07, play07());
}

void VirtualOpz::switchProject(int project) {
  project_ = std::max(0, std::min(9, project));
  pattern_ = 0;
  bank_ = makeDemoBank({cfg_.seed + 77 * (uint64_t)(project_ + 1), project_, tempo()});
  emitIfLive(0x07, play07());
}

void VirtualOpz::setTempo(int bpm) {
  bpm = std::max(40, std::min(200, bpm));
  global_[kTempoAt] = (uint8_t)(bpm & 0xFF);
  global_[kTempoAt + 1] = (uint8_t)(bpm >> 8);
  if (cfg_.announceTempo) emitIfLive(0x0C, zlibCompress(global_.data(), global_.size(), cfg_.compression));
}

void VirtualOpz::sendNote(int t, int note, int vel, double dur) { noteOn(t & 15, note, vel, now_, dur); }

void VirtualOpz::sendRaw(const Bytes& midi) { emit(now_, midi); }
void VirtualOpz::sendFrame(uint8_t id, const Bytes& payload) { emitFrame(id, payload); }

}  // namespace opz::sim
