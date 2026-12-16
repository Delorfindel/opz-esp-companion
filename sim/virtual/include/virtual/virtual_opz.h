// SPDX-License-Identifier: MIT
// In-process virtual OP-Z: the StateSync master as a stock unit behaves, as far as it is documented.
// Modelled on OP-FREE core/src/fake.ts + tools/fake_opz.py (Copyright (c) 2026 Lourens Smit and the op-z-engines
// contributors, MIT) and Galax-z DemoOPZ.swift / galaxz-fakeopz (Copyright (c) 2026 Luis Tosado, MIT).
//
// No global mutable state, no wall clock, no real randomness: one instance per session, any number in parallel.
// Time is a virtual clock: the owner calls advance(now) / receive(..., now) with monotonically increasing seconds.
// Everything the device says is appended to an outbox of timed MIDI messages; the transport (VirtualLink) carries it.
// docs/virtual-opz.md lists, per action, which bytes are verified on a unit, derived from OS code, or assumed.
#pragma once
#include <deque>
#include <functional>
#include <string>
#include <vector>

#include "virtual/codec.h"
#include "virtual/layout.h"

namespace opz::sim {

struct VirtualConfig {
  uint64_t seed = 1;
  int project = 0, pattern = 0;           // zero-based; address = project * 16 + pattern
  int tempo = 124;
  uint16_t sessionToken = 0x95F5;         // $01 bytes 0-1 [fake: fake.ts:51]
  uint16_t transferId = 0;                // [unit] the user's unit sent 0
  bool bumpTransferOnRestart = false;     // vary the transfer id on every restarted bank (receivers must match, not assume 0)
  double sessionTimeout = 5.0;            // [fake: fake.ts:50]
  size_t chunk = 178;                     // [unit] exactly 178 compressed bytes in every non-final part
  Compression compression = Compression::Fixed;
  bool unitBurst = true;                  // also send $11 $14 $03 $04 in the opening burst (unit-reported ids, assumed content)
  bool midiStartStop = true;              // FA / FC on play / stop (galaxz-fakeopz does; real unit: assumption)
  bool playNotes = true;                  // emit the pattern's notes on the track channels while playing
  bool applyHostSound = true;             // a host $0E overwrites the track's sound (FakeOpz does; stock unit unknown)
  bool announceTempo = true;              // setTempo() re-sends $0C (assumption: real unit behaviour unknown)
  bool ackStall = false;                  // fault: never answer $0B (a stalled transfer, like a lost ack forever)
  int corruptNextBank = 0;                // fault: flip a byte in the compressed stream of the next N banks (Adler-32 must catch it)
  bool deafToHello = false;               // fault: ignore hellos entirely (a unit that is gone but link still up)
  std::string bankFixture;                // path of a demo-session hex file: start from the recorded demo bank instead of the synthetic one
};

struct TimedMsg {
  double at = 0;
  Bytes bytes;  // one complete MIDI message: F0..F7 SysEx, a channel message, or one realtime byte
};

enum class PanelKey : uint8_t { Mixer, Project, Tempo, Track, Screen };

struct HostFrame {
  double at = 0;
  uint8_t id = 0;
  Bytes payload;
  bool valid = false;
};

class VirtualOpz {
 public:
  explicit VirtualOpz(const VirtualConfig& cfg = VirtualConfig());

  // ---- device <-> host -------------------------------------------------------------------------------------
  // One complete SysEx from the host (F0..F7). Anything else is ignored, as a real unit would.
  void receive(const uint8_t* frame, size_t len, double now);
  // Advances the virtual clock: session expiry, playhead, scheduled notes.
  void advance(double now);
  // Messages due (at <= now) are moved to `out` in order.
  void drain(double now, std::vector<TimedMsg>& out);
  bool sessionLive() const { return live(now_); }
  double now() const { return now_; }

  // ---- what a person does on the unit ---------------------------------------------------------------------
  void selectTrack(int t, int octave = 0);                     // $03                [code, unit-arrival]
  void play();                                                 // $03 + $05 (+FA)    [code]
  void stop();                                                 // $03 (+FC)          [code]
  void setPage(int page);                                      // $06                [code, unit-arrival]
  void holdKey(PanelKey k, bool on);                           // $06 bits           [code only]
  void shift(bool on);                                         // $06 bit            [code, unit-arrival]
  void holdStep(int step);                                     // $06; -1 releases   [code, unit-arrival]
  void record(bool on);                                        // $06 byte 2 bit 7   [code, unit-arrival]
  void turnKnob(int track, int param, int value);              // $0E                [ASSUMPTION: sources disagree]
  void setMixerLevel(int track, int level);                    // $12                [code, unit-arrival]
  void mute(int track, int mode);                              // $02 type 0, 0 off / 1 audio / 2 mute  [unit layout]
  void setStepNote(int track, int step, int slot, int note, int velocity, int32_t duration = 6200);  // $02 type 0
  void clearStep(int track, int step);                         // $02 type 5         [unit]
  void replacePattern(int pattern);                            // $02 type 2         [unit]; bank content is regenerated
  void selectPattern(int pattern);                             // $07 byte 17        [ASSUMPTION: when it is sent]
  void switchProject(int project);                             // $07 + new bank     [ASSUMPTION]
  void setTempo(int bpm);                                      // global block + $0C [ASSUMPTION]
  void sendNote(int track, int note, int velocity, double duration = 0.2);  // note on/off on the track's channel
  void loseEdit();                                             // consume a $02 timestamp without sending it
  void beginEdits();                                           // collect following edits into one $02 message
  void endEdits();
  void sendRaw(const Bytes& midi);                             // anything at all (unknown ids, malformed frames)
  void sendFrame(uint8_t id, const Bytes& payload);            // a well-formed frame with any id

  // ---- truth for assertions ---------------------------------------------------------------------------------
  const Bytes& bank() const { return bank_; }
  const Bytes& global() const { return global_; }
  const Bytes& midiSettings() const { return midi_; }
  int project() const { return project_; }
  int pattern() const { return pattern_; }
  int address() const { return project_ * 16 + pattern_; }
  int track() const { return track_; }
  bool playing() const { return playing_; }
  bool recording() const { return rec_; }
  int page() const { return page_; }
  int tempo() const;
  uint8_t level(int t) const { return levels_[t & 15]; }
  // Step the OP-Z itself shows for a track at the current virtual time (as its own playhead counts).
  int playStep(int track) const;
  size_t transferParts() const { return parts_.size(); }
  size_t compressedSize() const { return compressedSize_; }
  const std::vector<HostFrame>& hostLog() const { return hostLog_; }
  uint32_t counted(uint8_t id) const { return idCount_[id & 0x7F]; }
  uint32_t banksSent() const { return banksSent_; }
  uint32_t bankStarts() const { return bankStarts_; }
  void setConfig(const VirtualConfig& c) { cfg_ = c; }
  VirtualConfig& config() { return cfg_; }
  bool bankIsRecorded() const { return recorded_; }
  Bytes& mutableBank() { return bank_; }  // tests that corrupt the truth deliberately

 private:
  bool live(double t) const { return lastHello_ > -1e8 && t - lastHello_ <= cfg_.sessionTimeout; }
  void emit(double at, Bytes bytes);
  void emitFrame(uint8_t id, const Bytes& payload, double at = -1);
  void emitIfLive(uint8_t id, const Bytes& payload) { if (live(now_)) emitFrame(id, payload); }
  void onHello(const Bytes& p);
  void onAck(const Bytes& p);
  void startBank();
  void sendPart(size_t i);
  Bytes panel03() const;
  Bytes panel06() const;
  Bytes play07() const;
  Bytes positions(uint64_t sixteenth) const;
  void setButton(bool& button, bool on);
  void edit(int pattern, uint16_t offset, uint8_t type, const Bytes& data);
  void flushEdits();
  void tickPlayhead(double upTo);
  void noteOn(int track, int note, int vel, double at, double dur);
  uint8_t channelOf(int track) const;
  double sixteenthPeriod() const;
  int trackSteps(int t) const;
  int trackLength(int t) const;

  VirtualConfig cfg_;
  Bytes bank_, global_, midi_;
  int project_ = 0, pattern_ = 0;
  double now_ = 0;
  double lastHello_ = -1e9;
  bool wasLive_ = false;
  // bank transfer
  std::vector<Bytes> parts_;  // payload (header + chunk) of each part
  size_t nextPart_ = 0;
  size_t compressedSize_ = 0;
  uint16_t transfer_ = 0;
  uint32_t banksSent_ = 0, bankStarts_ = 0;
  bool recorded_ = false;
  // panel
  int track_ = 0, octave_ = 0, page_ = 0, heldStep_ = -1;
  bool playing_ = false, shift_ = false, rec_ = false;
  bool keys_[5] = {false, false, false, false, false};
  uint8_t levels_[16];
  // playhead
  double nextTick_ = 0;
  uint64_t tickIndex_ = 0;
  // edits
  uint16_t ts_ = 1;
  bool batching_ = false;
  Bytes batch_;
  // outbox, ordered by time (stable)
  std::deque<TimedMsg> outbox_;
  std::vector<HostFrame> hostLog_;
  uint32_t idCount_[128] = {};
  Rng rng_;
};

}  // namespace opz::sim
