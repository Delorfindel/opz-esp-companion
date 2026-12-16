// SPDX-License-Identifier: MIT
#include "sample_states.h"
#include <cstring>

namespace opz_fixture {
using namespace opz;

namespace {

const char* const kNames[] = {
    "conn_searching", "conn_connecting", "conn_sync", "conn_sync_stalled", "conn_connected", "conn_reconnecting", "conn_disconnected",
    "inst_kick", "inst_snare", "inst_perc", "inst_sample", "inst_bass", "inst_bass_env", "inst_lead_sound",
    "inst_lead_lfo", "inst_lead_send", "inst_lead_unknown",
    "inst_arp", "inst_arp_page", "inst_arp_live", "inst_track_settings", "inst_chord", "inst_tape", "inst_nobank", "inst_notrack",
    "fx1", "fx2", "fx2_unknown", "master", "perform", "module", "lights", "motion",
    "playing", "recording", "held_step", "held_step_empty", "param_touch", "mixer", "mixer_nolevels", "project", "tempo", "tracks", "tracks_nobank",
};
constexpr int kCount = sizeof(kNames) / sizeof(kNames[0]);

const int kNoteOffset[16] = {0, 2, 4, 6, 8, 12, 16, 24, 28, 29, 30, 31, 35, 41, 47, 51};

struct Rngx { uint32_t s = 12345; uint32_t next() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return s; } };

void put16(uint8_t* b, size_t o, uint16_t v) { b[o] = v & 255; b[o + 1] = v >> 8; }
void put32(uint8_t* b, size_t o, int32_t v) { for (int i = 0; i < 4; i++) b[o + i] = (uint8_t)((uint32_t)v >> (8 * i)); }

void setNote(uint8_t* pat, int t, int step, int slot, int note, int vel) {
  const size_t o = 192 + (size_t)(step * 55 + kNoteOffset[t] + slot) * 8;
  put32(pat, o, 6200);
  pat[o + 4] = (uint8_t)note;
  pat[o + 5] = (uint8_t)vel;
}

void fillPattern(uint8_t* pat, bool notes, bool inUse, int variant) {
  memset(pat, 0, kPatternSize);
  for (int t = 0; t < 16; t++) {
    pat[t * 12 + 4] = 16;
    pat[t * 12 + 6] = 1;
    pat[t * 12 + 9] = 64;
  }
  pat[10 * 12 + 4] = 16;
  pat[6 * 12 + 4] = 12;  // arp: 12 steps, to show step count handling
  for (int i = 0; i < 880; i++) { const size_t o = 192 + (size_t)i * 8; put32(pat, o, 2560); pat[o + 4] = 0xFF; pat[o + 5] = 100; }
  const int def[18] = {128, 128, 0, 64, 255, 64, 0, 0, 255, 0, 128, 200, 0, 0, 128, 0, 0, 0};
  Rngx r;
  r.s += variant * 7919;
  for (int t = 0; t < 16; t++)
    for (int i = 0; i < 18; i++) pat[21056 + t * 18 + i] = (uint8_t)def[i];
  // distinct sound values per track so graphics differ
  for (int t = 0; t < 16; t++) {
    pat[21056 + t * 18 + 0] = (uint8_t)(40 + (r.next() % 180));
    pat[21056 + t * 18 + 1] = (uint8_t)(30 + (r.next() % 200));
    pat[21056 + t * 18 + 8] = (uint8_t)(120 + (r.next() % 135));
    pat[21056 + t * 18 + 9] = (uint8_t)(r.next() % 140);
    pat[21056 + t * 18 + 6] = (uint8_t)(t < 8 ? (r.next() % 200) : 0);
    pat[21056 + t * 18 + 7] = (uint8_t)(t < 8 ? (r.next() % 160) : 0);
    pat[21056 + t * 18 + 10] = (uint8_t)(100 + (r.next() % 56));
    pat[21056 + t * 18 + 3] = (uint8_t)(50 + (r.next() % 120));
  }
  pat[21056 + 4 * 18 + 10] = 40;
  pat[21056 + 10] = 200;
  if (notes) {
    const int kick[] = {0, 4, 8, 12}, snare[] = {4, 12}, perc[] = {2, 6, 10, 14}, samp[] = {0, 6, 10};
    for (int s : kick) setNote(pat, 0, s, 0, 60, 110);
    for (int s : snare) setNote(pat, 1, s, 0, 62, 100 - variant);
    for (int s : perc) setNote(pat, 2, s, 0, 64, 70 + s * 3);
    for (int s : samp) setNote(pat, 3, s, 0, 66, 90);
    const int bs[] = {0, 3, 7, 10, 12};
    for (int s : bs) setNote(pat, 4, s, 0, 36 + (s % 5), 100);
    const int ld[] = {2, 5, 6, 9, 13, 15};
    for (int s : ld) setNote(pat, 5, s, 0, 60 + (s % 7), 80 + s * 3);
    for (int s = 0; s < 12; s += 2) setNote(pat, 6, s, 0, 55 + s, 90);
    for (int s : {0, 8}) { setNote(pat, 7, s, 0, 48, 90); setNote(pat, 7, s, 1, 52, 90); setNote(pat, 7, s, 2, 55, 90); }
    setNote(pat, 8, 4, 0, 60, 100);
    setNote(pat, 10, 0, 0, 60, 100);
    setNote(pat, 11, 0, 0, 60, 100);
    for (int s : {1, 5, 9}) setNote(pat, 12, s, 0, 60 + s, 100);
    // components / locks
    put16(pat, 7232 + (0 * 16 + 4) * 54, 0x0001);
    pat[7232 + (0 * 16 + 4) * 54 + 2] = 3;
    put16(pat, 7232 + (4 * 16 + 7) * 54, 0x0108);
    pat[7232 + (4 * 16 + 7) * 54 + 2 + 3] = 5; pat[7232 + (4 * 16 + 7) * 54 + 2 + 8] = 2;
    pat[7232 + (4 * 16 + 7) * 54 + 18 + 8] = 200; pat[7232 + (4 * 16 + 7) * 54 + 36 + 8] = 0xFF;
    pat[7232 + (4 * 16 + 7) * 54 + 18 + 10] = 20; pat[7232 + (4 * 16 + 7) * 54 + 36 + 10] = 0xFF;
    pat[7232 + (4 * 16 + 7) * 54 + 18 + 0] = 99; pat[7232 + (4 * 16 + 7) * 54 + 36 + 0] = 0xFF;
    pat[7232 + (5 * 16 + 9) * 54 + 36 + 9] = 0xFF;
  }
  if (inUse) put16(pat, 21386, 0x0800);
  // mutes (group 0): snare audio-mute? perc muted: field=2 bits at (t%4)*2
  pat[21388] = 0;
  pat[21344 + 0 * 4 + 0] = (uint8_t)((2 << 4));           // track 2 (perc) muted
  pat[21344 + 0 * 4 + 1] = (uint8_t)((1 << 2));           // track 5 (lead) audio-muted
}

void setNoteHit(OpzState& st, int t, double now, double ago, int note, int vel) {
  st.notes[t].lastOn = now - ago;
  st.notes[t].note = (uint8_t)note;
  st.notes[t].velocity = (uint8_t)vel;
}

}  // namespace

int scenarioCount() { return kCount; }
const char* scenarioName(int i) { return (i >= 0 && i < kCount) ? kNames[i] : "?"; }

SampleWorld::SampleWorld() : bank_(kBankSize, 0) {}

const OpzState& SampleWorld::build(int index, double* nowOut) {
  const double now = 100.0;
  if (nowOut) *nowOut = now;
  const char* nm = scenarioName(index);
  auto is = [&](const char* n) { return strcmp(nm, n) == 0; };
  auto starts = [&](const char* n) { return strncmp(nm, n, strlen(n)) == 0; };

  st_ = OpzState();
  const int inUse[] = {0, 1, 2, 3, 5, 7};
  for (int p = 0; p < 16; p++) {
    bool u = false;
    for (int q : inUse) u |= q == p;
    fillPattern(bank_.data() + (size_t)p * kPatternSize, u && p != 7, u, p);
  }
  st_.bank = Bank(bank_.data());
  st_.bankValid = true;
  st_.bankAddress.raw = 0x12;  // project 2, pattern 3
  st_.hasPlayAddress = true;
  st_.playAddress.raw = 0x12;
  st_.phase = ConnectionPhase::Connected;
  st_.sessionLive = true;
  st_.stats.connectedAt = now - 30;
  st_.stats.syncedAt = now - 20;
  st_.global.valid = true;
  st_.global.bytes[516] = 124;
  st_.global.bytes[561] = 127;
  st_.panel.track = 4;
  st_.panel.pageKnown = true;

  if (starts("conn_")) {
    st_.bankValid = false;
    st_.sessionLive = false;
    st_.hasPlayAddress = false;
    st_.global.valid = false;
    st_.stats.syncedAt = -1;
    st_.stats.connectedAt = -1;
    if (is("conn_searching")) st_.phase = ConnectionPhase::Searching;
    else if (is("conn_connecting")) st_.phase = ConnectionPhase::Connecting;
    else if (is("conn_sync") || is("conn_sync_stalled")) {
      st_.phase = ConnectionPhase::Synchronizing;
      st_.stats.connectedAt = is("conn_sync") ? now - 6 : now - 40;
      if (is("conn_sync")) { st_.partsIncoming = 18; st_.partsExpected = 48; }
    } else if (is("conn_connected")) {
      st_.phase = ConnectionPhase::Connected;
      st_.sessionLive = true;
      st_.bankValid = true;
      st_.hasPlayAddress = true;
      st_.stats.syncedAt = now - 0.3;
    } else if (is("conn_reconnecting")) st_.phase = ConnectionPhase::Reconnecting;
    else st_.phase = ConnectionPhase::Disconnected;
    return st_;
  }

  auto hit = [&](int t, double ago, int note, int vel) { setNoteHit(st_, t, now, ago, note, vel); };
  auto sound = [&](int t) {
    st_.bank.sound(st_.bankAddress.pattern(), t, st_.sound[t]);
    st_.soundValid[t] = true;
    return st_.sound[t];
  };
  if (is("inst_kick")) { st_.panel.track = 0; hit(0, 0.12, 60, 110); }
  else if (is("inst_snare")) { st_.panel.track = 1; hit(1, 0.10, 62, 100); }
  else if (is("inst_perc")) { st_.panel.track = 2; hit(2, 0.20, 64, 90); }
  else if (is("inst_sample")) { st_.panel.track = 3; hit(3, 0.35, 66, 90); }
  else if (is("inst_bass")) { st_.panel.track = 4; hit(4, 0.15, 36, 100); }
  else if (is("inst_bass_env")) {
    st_.panel.track = 4;
    st_.panel.page = 1;
    hit(4, 0.8, 36, 100);
    auto* v = sound(4);
    v[kAttack] = 118;
    v[kDecay] = 154;
    v[kSustain] = 139;
    v[kRelease] = 192;
  }
  else if (is("inst_lead_sound")) st_.panel.track = 5;
  else if (is("inst_lead_lfo")) {
    st_.panel.track = 5;
    st_.panel.page = 2;
    auto* v = sound(5);
    v[kLfoDepth] = 187;
    v[kLfoSpeed] = 118;
    v[kLfoShape] = 55;
  }
  else if (is("inst_lead_send")) { st_.panel.track = 5; st_.panel.page = 3; hit(5, 0.4, 64, 90); }
  else if (is("inst_lead_unknown")) { st_.panel.track = 5; st_.panel.pageKnown = false; }
  else if (is("inst_arp")) { st_.panel.track = 6; hit(6, 0.1, 58, 90); }
  else if (is("inst_arp_page")) { st_.panel.track = 6; st_.panel.page = 2; hit(6, 0.1, 57, 90); }
  else if (is("inst_arp_live")) {  // arp playing held keys with no programmed step
    uint8_t* pat = st_.bank.data() + (size_t)st_.bankAddress.pattern() * kPatternSize;
    for (int s = 0; s < 16; s++)
      for (int slot = 0; slot < kNoteOffset[7] - kNoteOffset[6]; slot++)
        pat[192 + (size_t)(s * 55 + kNoteOffset[6] + slot) * 8 + 4] = 0xFF;  // empty note slot
    st_.panel.track = 6;
    st_.panel.page = 2;
    hit(6, 0.1, 62, 90);
  }
  else if (is("inst_track_settings")) { st_.panel.track = 4; st_.panel.trackKey = true; }
  else if (is("inst_chord")) { st_.panel.track = 7; hit(7, 0.2, 48, 90); st_.notes[7].held = 3; }
  else if (is("inst_tape")) { st_.panel.track = 10; st_.panel.playing = true; st_.playhead.play(true, now); }
  else if (is("inst_nobank")) { st_.bankValid = false; st_.panel.track = 4; }
  else if (is("inst_notrack")) st_.panel.track = -1;
  else if (is("fx1")) st_.panel.track = 8;
  else if (is("fx2")) st_.panel.track = 9;
  else if (is("fx2_unknown")) { st_.panel.track = 9; st_.panel.pageKnown = false; }
  else if (is("master")) st_.panel.track = 11;
  else if (is("perform")) { st_.panel.track = 12; hit(12, 0.25, 63, 100); }
  else if (is("module")) st_.panel.track = 13;
  else if (is("lights")) st_.panel.track = 14;
  else if (is("motion")) st_.panel.track = 15;
  else if (is("playing") || is("recording") || is("tempo") || is("tracks") || starts("tracks_")) {
    st_.panel.track = 4;
    st_.panel.playing = true;
    st_.playhead.play(true, now);
    uint8_t pos[kTracks];
    for (size_t t = 0; t < kTracks; t++) pos[t] = (uint8_t)(((t == 6 ? 3 : 5) << 4));
    st_.playhead.told(pos, 5, now);
    st_.sound[4][0] = 0;
    hit(0, 0.2, 60, 110);
    hit(4, 0.4, 36, 100);
    if (is("recording")) { st_.panel.recording = true; st_.panel.track = 0; }
    if (is("tempo")) { st_.panel.tempoKey = true; st_.playhead.told(pos, 4, now); }
    if (starts("tracks")) st_.panel.screenKey = true;
    if (is("tracks_nobank")) { st_.bankValid = false; st_.panel.playing = false; st_.playhead.play(false, now); }
  }
  else if (is("held_step")) { st_.panel.heldStep = 7; }
  else if (is("held_step_empty")) { st_.panel.heldStep = 1; }
  else if (is("param_touch")) {
    st_.soundValid[4] = true;
    const uint8_t v[18] = {90, 160, 0, 64, 255, 64, 30, 10, 190, 40, 128, 200, 0, 0, 128, 0, 0, 0};
    memcpy(st_.sound[4], v, 18);
    st_.lastParamTrack = 4;
    st_.lastParamChanged = 8;
    st_.lastParamChange[4] = now - 0.3;
    hit(4, 1.0, 36, 100);
  }
  else if (is("mixer") || is("mixer_nolevels")) {
    st_.panel.mixerKey = true;
    if (is("mixer")) {
      st_.panel.hasLevels = true;
      for (size_t t = 0; t < kTracks; t++) st_.panel.levels[t] = (uint8_t)(255 - (t * 37) % 140);
    }
    hit(0, 0.1, 60, 110);
    hit(5, 0.3, 64, 100);
  }
  else if (is("project")) { st_.panel.projectKey = true; }
  return st_;
}

}  // namespace opz_fixture
