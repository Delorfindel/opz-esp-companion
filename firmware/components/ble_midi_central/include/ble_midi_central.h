// SPDX-License-Identifier: MIT
// BLE MIDI central (client) for the OP-Z, on NimBLE. Owns scanning, connection, MTU, service
// discovery, notification subscription, bonding and automatic reconnection. It does not parse
// MIDI: received BLE-MIDI packets are handed over raw; the app task decodes them with
// opz::BleMidiDecoder. Callbacks run on the NimBLE host task and must only copy data / post events.
#pragma once
#include <cstddef>
#include <cstdint>
#include "esp_err.h"
#include "opz/companion.h"  // opz::LinkState

namespace blemidi {

struct Stats {
  uint32_t packetsIn = 0, bytesIn = 0, packetsOut = 0, writeErrors = 0;
  uint32_t connects = 0, disconnects = 0, scans = 0;
  uint16_t mtu = 23;
  int lastDisconnectReason = 0;
};

using PacketCallback = void (*)(void* ctx, const uint8_t* packet, size_t len);  // NimBLE task
using LinkCallback = void (*)(void* ctx, opz::LinkState state);                 // NimBLE task

struct Config {
  // First pairing requires this advertised-name prefix ("OP-Z" by default).
  // A null or empty prefix allows discovery by the generic MIDI service instead.
  const char* namePrefix = "OP-Z";
  PacketCallback onPacket = nullptr;
  LinkCallback onLink = nullptr;
  void* ctx = nullptr;
};

// Initializes NVS-backed bonding, the NimBLE host and starts scanning. Call once.
esp_err_t start(const Config& cfg);

// Sends one complete MIDI message (e.g. a SysEx F0..F7) as BLE-MIDI packets sized to the
// negotiated MTU, write-without-response. Safe to call from the app task. False if not linked.
bool send(const uint8_t* msg, size_t len);

bool linked();

// True if at least one OP-Z bond is stored in NVS (UI: no bond => show "press the back button on the OP-Z").
bool hasBond();
// Deletes all stored bonds (next connection pairs from scratch).
void clearBonds();
Stats stats();

}  // namespace blemidi
