# Project protocol spec and coverage matrix

What `core/` implements, what it sends, and how far each claim is backed. Byte-level research with full citations is in
[research/protocol.md](research/protocol.md) (cited here as R§n). Upstream paths: `GZK` = `references/Galax-z/Packages/GalaxzKit`
(commit cfc56d52), `OF` = `references/op-free` (commit 3f0cc557). Where the research doc and the Swift source disagreed, the
source won; the one case is noted under "Deviations".

Evidence words used below:
**unit-evidenced** = upstream reports it on a real OP-Z (1.2.45), and our test replays the same bytes (the recorded transcripts are from
op-free's fake OP-Z, the `$02` edits in `LiveEditTests` are from a unit); **implemented, awaiting physical validation** = coded and unit
tested here, never run against hardware by this project.

## 1. Framing

`F0 00 20 76 01 <id> pack7(payload) F7`, id 7-bit. pack7: each group of up to 7 bytes becomes one mask byte (bit i = high bit of
byte i) plus the bytes with bit 7 cleared. `core/src/sysex.cpp` (port of `GZK/Sources/OPZLink/OPFree/SysEx.swift:20-70`). Decode
rejects: wrong header, missing `F7`, any 8-bit byte between header and `F7` (an interior `F7` included), id >= 0x80, frame < 7 bytes.
MIDI-stream layer (`midi_stream.cpp`): running status, real-time bytes anywhere (also inside SysEx), SysEx buffer bounded (overflow drops
the whole message and counts it), a status byte inside SysEx aborts it (counted), stray `F7` ignored, system common messages
(`F1 F2 F3` data skipped, they cancel running status). BLE-MIDI packet framing is in `ble_midi.cpp` (docs/ble.md).

## 2. Session

```
host  $00 hello {clientId 0x4242 BE, protocol 6}  every 1.0 s while the link is Linked   -> OP-Z $01
first hello of a session                           -> OP-Z $07 (play state), $0C (global), $09 part 0 (+ others we ignore)
host  $0B ack of part n (non-final)                -> OP-Z part n+1 ... $0A (final, not acked: nothing follows it)
host  $08 (FF FF FF FF)                            -> OP-Z restarts the bank from part 0
```
Timers (based on `StateSync.swift:27-40`): helloEvery 1.0 s; ackLost 3.0 s; partWait 1.0 s; burstWait 1.5 s;
requestsPerBank 3; editQuiet 0.15 s / editMax 0.6 s; askAgain 2.0 s.

`$08` re-requests are sent for: a transfer stalled > 1 s; no bank 1.5 s after the first `$01`; a part malformed or out of order; a bank
that does not inflate to exactly 342,272 bytes; a project change seen in `$07`; an edit that cannot be followed (`$02` of type
other than 0/5, write past the pattern end, other project than the bank's, timestamp gap, payload that does not add up).
Edit-driven requests wait until edits pause (0.15 s, at most 0.6 s) and never cut a transfer short.

Link loss or 3 s without a valid `$01`: the bank is invalidated and the session, parser, global/MIDI settings, panel,
playhead, and notes are reset. The next hello restarts synchronization. A quick reconnect can get an acknowledgement
without a new opening burst, so the replica asks for the bank with `$08`. Panel values such as the active track or page
can stay unknown until a fresh panel message arrives.

## 3. Messages handled (unpacked payloads)

| Id | Dir | Layout | Handling | Evidence |
|---|---|---|---|---|
| `$01` | in | 4 bytes (OP-Z token, client id echo); layout not used | marks session live | `StateSync.swift:142`; unit-evidenced presence |
| `$07` | in | 20 bytes; byte 17 = pattern address (project*16+pattern) | `playAddress`; project differs from bank's -> `$08` | `StateSync.swift:154-160`; R§4 |
| `$0C` | in | zlib of 568 bytes (global block; tempo u16 LE at 516 = BPM, swing at 561) | `global` | `StateSync.swift:152`, `Bank.swift:200-206`; unit |
| `$09`/`$0A` | in | u16 LE address, u16 LE transfer, u16 LE index, then <= 178 bytes (non-final exactly 178) | staged in `SyncStorage::compressed`, final part -> zlib inflate (exactly 342,272 B, Adler-32 verified) into `bankScratch`, pending edits replayed on it, then copied into the live bank | `StateSync.swift:219-275` |
| `$02` | in | records: u16 LE timestamp (+1 each), u16 LE offset, u8 address, u8 length, u8 type, data | type 0 write, type 5 {track, step, flag} clear step (note byte -> FF); other types and failures refetch | `PatternChange.swift`, unit (312 edits) |
| `$0E` | in | 19 bytes: track (0-15) + 18 sound bytes | `sound[t]`, written into the live bank's active pattern (as Galax-z) | `StateSync.swift:161`; **conflicting upstream evidence whether stock OP-Z sends it** (R§4.9) |
| `$10` | in | zlib of 292 bytes: 16 enables, 16 channels (0-15), 16x16 CC table (not used), flags at 288 | `midi` | `MIDISettings.swift`; unit |
| `$03 $05 $06 $12` | in | 2, 17, 4, 18 bytes | `PanelState`; `$03` playing bit and `$05` positions drive `Playhead` | `PanelState.swift:26-50`; unit + os-code |
| `$70 $71 $72` | in | Galax-z patched OS only | ignored, counted (`ignoredFrames`) | R§4.13 |
| other ids | in | | counted (`unknownFrames`) | |
| MIDI notes, ch 1-16 | in | on/off on each track's channel (`$10`, else channel = track) | `notes[t]` | R§9 |
| MIDI parameter CC | in | CC per sound param, table `soundCC = [1,2,5,6,7,8,13,14,3,4,15,16,17,9,10,11,12,18]` (index = param) on the track's channel | `sound[t][param] = v*2 + (v>>6)`, `soundValid`, never written into the bank. **Assumption**: the table is Galax-z's host->OP-Z control map (`Control.swift:18`); that the OP-Z emits the same numbers outward, on the track channel, at 7 bits, is unit-reported only as "CC 1-16 in dial-page order" (R§6.2). Scaling v*2+(v>>6) is ours (0->0, 127->255). If the row is not known yet it is seeded from the bank first; a CC equal to the known value at 7 bits keeps the exact 8-bit value | assumption |
| CC 105-108, ch 16 | in | SCREEN + dial | counted (`screenDialCcs`), no state change | R§6.4 |
| `FA/FB/FC`, `F8` | in | MIDI start/continue/stop/clock | playing fallback; clock counts the playhead | `Playhead.swift`, R§9 |

Tempo: the global block's u16 at 516 is used as BPM directly (Galax-z `Stage.swift:162`; op-free research: "u16 40-200").

Playhead: adapted from `GZK/Sources/OPZModel/Playhead.swift`. It counts six MIDI clocks per sixteenth or extrapolates
at `15/tempo` seconds per sixteenth between `$05` reports when BPM is available. Track step count and length come
from the current pattern's track records. Length 0 and 10 use one sixteenth, and 9 uses sixteen. Note-based nudging is deferred.

## 4. Outgoing-message audit

Every outgoing MIDI frame goes through `sendAudited()` (`core/src/outgoing.cpp`), which checks the ID and payload
against the four session messages below. Refusals are counted before framing. Tests cover all 256 IDs and invalid payloads.
The BLE stack also performs service discovery, bonding when requested by the peer, and a standard CCCD notification subscription.

| Id | Purpose | When sent | Modifies persistent instrument state? |
|---|---|---|---|
| `$00` | hello, client 0x4242, protocol 6 (upstream reports a single replica slot) | on link up, then every 1.0 s while Linked | no |
| `$0B` | ack of one bank part (`09 00 00 00`, transfer u16 LE, index u16 LE) | after each non-final `$09` | no (moves the sender's cursor only; R§2.6) |
| `$08` | ask for the bank again (`FF FF FF FF`) | recovery cases in section 2, with a 3 s cooldown after exhausting 3 attempts | no |
| `$0F` | MIDI-settings query, empty payload | once after the first bank of a session, then every 20 s while the phase is Connected | no (read only; unit) |

## 5. Deviations from Galax-z

- Bank lands in a scratch buffer and is copied into the live bank only after size and Adler-32 verified; pending edits are replayed on the
  scratch copy first. Galax-z swaps a Swift array.
- Pending edits are stored as raw `$02` payloads in an 8 KiB buffer (Galax-z keeps 512 parsed edits); overflow drops them and refetches.
- The research doc suggests acking the final part; Galax-z and the recorded transcript do not (`StateSync.swift:243`). We follow the transcript.
- After `requestsPerBank` is used up we re-arm after 3 s of silence.
- `muted(p,t)` tests the upper mute bit like Galax-z (value 3 also counts), the header comment in `bank.h` says "== 2".
- Link loss marks the bank invalid (Galax-z keeps the last bank).
- Phase shows Reconnecting also while the transport searches/connects again after a Connected session.
- `$0F` repeated every 20 s while Connected (Galax-z `App/Live.swift:276`).

## 6. PROTOCOL COVERAGE MATRIX

Statuses: **Verified** = upstream unit evidence plus our tests replaying that data; **Implemented, awaiting physical validation**;
**Unsupported upstream**; **Unknown-ambiguous**; **Deferred**.

| Area | Status | Notes / upstream |
|---|---|---|
| Discovery (BLE scan, advertised name) | Implemented, awaiting physical validation | NimBLE central scans for OP-Z by name or stored bond, then checks the BLE-MIDI service and characteristic |
| Session (hello, `$01`, burst, expiry) | Verified (hello bytes, flow) | `StateSync.swift:97-160`; unit via Galax-z; expiry 5 vs 6.5 s unknown (R§13.8) |
| BLE-MIDI framing | Implemented, awaiting physical validation | `ble_midi.cpp` (spec only upstream; R§10) |
| Timestamps (BLE-MIDI) | Implemented, awaiting physical validation | stripped, not used |
| SysEx assembly | Verified (bounded, running status, realtime inside) | `midi_stream.cpp`, our fuzz |
| Fragmentation (parts) | Verified | 178-byte parts, ack gating, transcript replay |
| StateSync init (`$07 $0C` burst) | Verified | fixture transcript; hardware burst also has `$11 $14 $03 $04` (ignored) |
| Snapshot (bank) | Verified | zlib 342,272 B; fake-OP-Z fixture; on unit: part 0 only proven (R§3) |
| Incremental updates `$02` types 0 and 5 | Verified | 312 unit edits (`LiveEditTests`), our tests |
| `$02` other types (1,2,3,4,6) | Implemented (refetch) | meaning of data unknown, never parsed |
| Pattern/project sync (`$07`, project change) | Implemented, awaiting physical validation | `$07` outside the burst: unknown (R§13.2) |
| Compression (zlib/deflate) | Verified | 286 python-zlib cases + fixture bank + fuzz |
| Selected track (`$03`) | Verified | os-code + unit |
| Instrument/engine identity | Plug ID decoded and displayed; names deferred | track record +0. Names require file-service metadata (`plugs.json`) |
| Encoder params (values) | `$0E`: Unknown-ambiguous (upstream conflict); CC fallback: Implemented as assumption | R§6, R§13.1; bank values are Verified |
| Page (`$06` bits 6-7) | Verified | os-code + unit |
| Playback state (`$03` bit 4, MIDI FA/FC) | Verified / fallback Implemented | |
| Playhead (`$05` + counting) | Verified (counting vs OS model, `StageTests`) ; Implemented against hardware | `$05` once per pattern loop |
| Tempo (global u16 at 516, BPM) | Verified in fixture (97, 124); units Unknown-ambiguous for fractional tempo (R§13.2) | |
| Notes/steps (note records, step mask, locks) | Verified | decoded fixture bank equals op-free's reads |
| Mixer (`$12`) | Implemented, awaiting physical validation | 2 trailing bytes unknown |
| Mutes (two bit kinds) | Verified (unit bytes `LiveEditTests`) | |
| Effects (FX sends, fx tracks) | Verified as sound bytes; FX tracks' pages Unknown-ambiguous | R§6.1 |
| Sample metadata | Unsupported upstream | not in StateSync |
| Contextual key events (`$06` key bits) | Implemented, awaiting physical validation | upstream reads them from OS code only |
| MIDI settings (`$0F`/`$10`) | Verified | unit; CC table order unknown (not used) |
| `$70-$72`, `$04 $11 $13 $14 $1B` | Unsupported on stock / Unknown | ignored, counted |
| Reconnection | Implemented, awaiting physical validation | reset + new session; transport retries |
| Multi-client | Unknown on hardware | Upstream indicates a single replica slot. Close the TE app during bench validation. |
