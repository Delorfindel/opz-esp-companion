// SPDX-License-Identifier: MIT
// Transport between a VirtualOpz and an opz::Companion, both directions, deterministic.
//   Plain: MIDI bytes (optionally cut into random chunks).
//   Ble  : opz::bleMidiEncode at a configurable MTU -> packets -> opz::BleMidiDecoder.
// Faults are injected per packet/chunk: drop, corrupt one byte, duplicate, delay (which reorders).
// Link up/down events are forwarded to Companion::setLinkState.
#pragma once
#include <map>
#include <memory>

#include "opz/ble_midi.h"
#include "opz/companion.h"
#include "opz/midi_stream.h"
#include "virtual/virtual_opz.h"

namespace opz::sim {

enum class LinkMode : uint8_t { Plain, Ble };

struct FaultSpec {
  double drop = 0, corrupt = 0, dup = 0, delay = 0;
  double delayMax = 0.08;  // seconds of extra latency for a delayed packet
  bool any() const { return drop > 0 || corrupt > 0 || dup > 0 || delay > 0; }
  static FaultSpec uniform(double total) { FaultSpec f; f.drop = total * 0.4; f.corrupt = total * 0.3; f.dup = total * 0.15; f.delay = total * 0.15; return f; }
};

struct LinkConfig {
  LinkMode mode = LinkMode::Ble;
  size_t mtu = 23;            // ATT MTU; BLE-MIDI packets carry at most mtu - 3 bytes
  bool randomMtu = false;     // every message is cut with a random packet size in [8, mtu - 3]
  size_t plainChunk = 0;      // Plain mode: 0 = whole messages, n = random chunks of 1..n bytes
  double latency = 0.015;     // one way, seconds
  double jitter = 0.0;        // extra uniform latency, order preserved unless a delay fault hits
  double packetGap = 0.003;   // minimum spacing of packets in one direction (connection-event pacing)
  double connectDelay = 0.25; // Connecting -> Linked
  FaultSpec down, up;         // device->host, host->device
  uint64_t seed = 1;
};

struct LinkStats {
  uint32_t packetsDown = 0, packetsUp = 0;
  uint32_t dropped = 0, corrupted = 0, duplicated = 0, delayed = 0;
  uint32_t framesRejected = 0;  // host frames offered while the link was not up
};

class VirtualLink : public SysExSink {
 public:
  VirtualLink(VirtualOpz& dev, const LinkConfig& cfg);
  void attach(Companion& c) {
    comp_ = &c;
    dec_ = std::make_unique<BleMidiDecoder>(c.midiParser());
  }

  void linkUp(double now);       // Connecting now, Linked after connectDelay
  void linkDown(double now);     // Lost: in-flight data is gone
  void searching(double now);
  bool linked() const { return linked_; }

  // SysExSink: the Companion's outgoing path.
  bool sendSysEx(const uint8_t* frame, size_t len) override;

  // Runs the device up to `now`, then delivers everything due in both directions.
  void pump(double now);

  // Raw injection toward the host (a packet exactly as it would arrive; no faults, no encoding).
  void injectToHost(const Bytes& packet, double at);

  LinkConfig& config() { return cfg_; }
  const LinkStats& stats() const { return stats_; }
  const std::vector<Bytes>& hostFrames() const { return hostFrames_; }  // every frame the Companion tried to send
  const BleMidiStats& decoderStats() const { return dec_->stats(); }

 private:
  struct Item { bool down; Bytes data; };
  void ship(bool down, const Bytes& msg, double at);
  void post(bool down, Bytes data, double at);
  void deliver(const Item& it, double now);

  struct DevHandler : MidiHandler {
    VirtualLink* l = nullptr;
    void onSysEx(const uint8_t* d, size_t n) override { l->dev_.receive(d, n, l->curNow_); }
    void onChannelMessage(uint8_t, uint8_t, uint8_t) override {}
    void onRealtime(uint8_t) override {}
  };

  VirtualOpz& dev_;
  LinkConfig cfg_;
  Companion* comp_ = nullptr;
  Rng rng_;
  bool linked_ = false, connecting_ = false;
  double linkAt_ = 0;
  double curNow_ = 0;
  double lastAt_[2] = {0, 0};
  std::multimap<double, Item> queue_;  // equal times retain insertion order
  std::vector<Bytes> hostFrames_;
  LinkStats stats_;
  Bytes devBuf_;
  DevHandler devHandler_;
  MidiStreamParser devParser_;
  BleMidiDecoder devDec_;
  // host side decoder: feeds Companion::midiParser()
  std::unique_ptr<BleMidiDecoder> dec_;
};

}  // namespace opz::sim
