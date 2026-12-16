# Virtual OP-Z: what upstream emulates, and how to test our C++ core

Status: research, 2026-12-12. Upstream pins: `references/Galax-z` @ `cfc56d52`, `references/op-free` @ `3f0cc557`.
Nothing in `references/` was modified. Builds and probes ran in a scratch copy only.

Path shorthands used in citations:

- `GK/` = `references/Galax-z/Packages/GalaxzKit/`
- `GZ/` = `references/Galax-z/`
- `OF/` = `references/op-free/`

Evidence labels, as the upstream docs use them: **[unit]** = bytes from a real OP-Z, **[code]** = read in
the OS or TE app disassembly, **[fake]** = produced by op-free's fake OP-Z, i.e. a model of the device, not
a capture from one.

## 0. Summary

- There are **three** upstream "virtual OP-Z" implementations, and they share one source of truth.
  1. **op-free `FakeOpz`**: `OF/tools/fake_opz.py` (Python, used by `opz.py --fake`) and its byte-exact
     TypeScript port `OF/core/src/fake.ts`. It is a real protocol model: it builds the bank from a project,
     compresses it, gates parts on acks, and keeps a session clock. Every Galax-z fixture was recorded from it.
  2. **Galax-z `DemoOPZCore` / `DemoPort`** (`GK/Sources/OPZLink/DemoOPZ.swift`). It **replays frozen frames**
     recorded from (1) and adds a little reactive logic: hello freshness, ack gating, `$08`, and the file service.
  3. **Galax-z `galaxz-fakeopz`** (`GK/Sources/galaxz-fakeopz/main.swift`). It wraps (2) in CoreMIDI virtual
     endpoints named `OP-Z`, and plays a fixed 14 s wall-clock script of panel and edit messages.
- `OF/sim/` is **not** a protocol simulator. It is an engine DSP host (`opzsim`) that runs sound engines
  as dylibs and renders WAV (`OF/sim/README.md:1-6`). Its web UI explicitly ignores SysEx
  (`OF/sim/web/src/main.ts:555`, `OF/sim/web/src/keyboard.ts:3`). It is irrelevant to StateSync.
- **All StateSync fixtures are synthetic** (recorded from op-free's fake). The only real-unit bytes in either
  repo are the three `$02` payloads hard-coded in `GK/Tests/GalaxzKitTests/LiveEditTests.swift:14-38`. These
  were recorded on 2026-11-21. Hardware evidence for the protocol *structure* exists in the docs (see §5).
- `galaxz-fakeopz` **builds and runs on this Mac**. `swift build` finished in 13.6 s wall time. A 70-line C++
  CoreMIDI client completed a full session against it: 25 bank parts acked, 4,444 compressed bytes, and every
  scripted panel and edit message received (§3).
- Recommendation: build an **in-process C++ `VirtualOpz`** as the primary test double. Port FakeOpz's
  StateSync side and its tiny deflater `bankStream`. The Python equivalent reproduces all three bank
  fixtures byte for byte (verified, §3.3). Add a scenario runner and a BLE-framing link with fault injection.
  Keep `galaxz-fakeopz` as an optional, manual CoreMIDI smoke test. Do not use it in CI.

## 1. What each virtual device emulates

### 1.1 op-free `FakeOpz` (`OF/core/src/fake.ts`, `OF/tools/fake_opz.py`)

This is the reference model. Its StateSync scope is stated in `fake.ts:27-36` and `fake_opz.py:29-40`
("StateSync as on firmware 1.2.45").

| Host sends | Fake does | Source |
|---|---|---|
| `$00` hello (any payload) | Always queues `$01` = `95 F5` + the host's first two payload bytes (its client id, big-endian, echoed). If the session was not live (`now - lastHello > 5 s`), it also queues `$07`, `$0C` and bank part 0. | `fake.ts:401-413`, `OPZ_SESSION=0x95f5` at `fake.ts:51`, liveness at `fake.ts:275-277`, timeout at `fake.ts:50` |
| `$08` (any payload) | If live, it recompresses and restarts the bank at part 0. | `fake.ts:416-421` |
| `$0B` | If live, the payload is 8 bytes, `u16le@4 == transfer (0)` and `u16le@6 == next-1`, it queues the next part. Otherwise it ignores the frame. It has no timeout: a lost ack stalls the transfer forever. | `fake.ts:424-429` |
| `$0E` (19 bytes, track ≤ 15) | If live, it stores that track's 18 sound bytes. They go into the next bank. | `fake.ts:431-435`, `fake.ts:357-368` |
| `$51` / `$52` / `$35` / `$53` / `$55` | File service: `$34` (client id u16le, state CRC32), `$53` parts of 200 bytes each zlib-compressed, sync jobs, and similar. | `fake.ts:437-470` |

Bank data source. `activeProject()` (`fake.ts:357-368`) takes `projects/projectNN.opz` from the fake's
file map, or an empty project. It overwrites the active pattern's sound block with `sounds`
(default `DEFAULT_SOUND`, `fake.ts:55`). `sendBank` (`fake.ts:377-384`) compresses the 342,272-byte bank
with `bankStream` (`fake.ts:88-151`: one fixed-Huffman block, greedy 3-byte hash matches, header `78 01`,
Adler-32 big-endian). It then splits the result into 178-byte chunks (`BANK_CHUNK`, `fake.ts:52`).
Parts (`fake.ts:386-394`): `u16le address`, `u16le transfer = 0`, `u16le index`, then the chunk; `$0A` for the
last part, `$09` for the others. The address is `project << 4 | pattern` (`fake.ts:353-355`). The default is
project 8, pattern 2, "as on the user's unit" (`fake.ts:204-206`). `$0C` = `compress(global)`, which is
Python `zlib.compress` at level 6, header `78 9c` (`OF/core/src/sysex.ts:62-64`).

`$07` play state (`fake.ts:370-375`): 20 bytes. `[0]` = pattern (the live chain holds only the active pattern),
`[16]=1`, `[17]=address`, `[18]=0`, `[19]=project`.

Time (`fake.ts:241-254`): a virtual clock. `receive()` adds 1 ms when it returns a frame, adds the full
timeout when it returns nothing, and `elapse()` advances it explicitly. This is what makes op-free's
vectors deterministic.

Not emulated. FakeOpz has no playback at all. It sends no `$02` edits, `$03/$05/$06/$12` panel messages,
MIDI notes or clock. It has no project or pattern switching after the burst and sends no `$10` MIDI settings.
It has no BLE framing, no latency other than its 1 ms step, and no second client (the real OS keeps one
transfer and one client: `OF/research/patterns.md:114-116`). `soundBurst=true` models a *disproven*
variant (one `$0E` per track) and must not be used (`fake.ts:32-33`, `patterns.md:136-137`).

### 1.2 Galax-z `DemoOPZCore` (`GK/Sources/OPZLink/DemoOPZ.swift:8-90`)

This is a replay of FakeOpz frames, recorded by `GZ/Tools/fixtures/make-fixtures.mjs:140-164,203-211`.

- **Construction** (`:18-31`). It splits the frozen OP-Z frames by id: the first `$01` becomes `ack`, every
  `$07` and `$0C` becomes `burst`, every `$09` and `$0A` becomes `parts`, `$34` becomes `fileOpen`, and the
  `$53` frames are grouped by file id (`u32le` at payload offset 2).
- **Bank** (`:34-37`). It concatenates `payload[6...]` of every part and inflates the result to `OPZ.bankSize`.
  This is the "demo song": project 1 pattern 1, tempo 124 (`make-fixtures.mjs:59-80`).
- **`receive(raw, now)`** (`:49-73`):
  - `$00`: if `now - lastHello > 5` it returns `[ack] + burst + part0` and resets `next = 0`. Otherwise it
    returns `[ack]` only (`:52-57`).
  - `$08` within 5 s of the last hello: it restarts from part 0 (`:58-60`).
  - `$0B`, 8-byte payload, within 5 s: it reads `index = u16le@6`. If `index == next-1` it sends the next part.
    The transfer id is **not** checked (`:61-63`).
  - `$51`: it returns the frozen `$34`, even before any hello (unlike FakeOpz, `fake.ts:437-442`) (`:64-65`).
  - `$35`: it streams every `$53` of that file from `u16le@6` onward (`:66-69`).
- **Frozen artefacts.** `$01` always echoes `42 42`, whatever client id the host sends. The bank **never changes**:
  edits are not applied, so a `$08` after an edit returns the original bank. `$07` and `$0C` never change.
  The transfer id is always 0.

`DemoPort` (`:92-184`) is the in-app demo. It is not used by fakeopz. It adds the following:

- `play()`: `$03 [00 14]` every 256 sixteenths, and `$05` with 17 zero bytes every 16 sixteenths. The interval
  is `15e6/bpm` µs (`:108-121`).
- `machines()`: `$70`/`$71` (Galax-z OS v10 only) (`:124-139`).
- `dials()`: `$0E` sweeps (`:142-168`).
- Replies are delivered after 12 ms (`:175-183`).

### 1.3 `galaxz-fakeopz` (`GK/Sources/galaxz-fakeopz/main.swift`)

This is the CoreMIDI wrapper around `DemoOPZCore.bundled()` (`:65`).

- **Endpoints** (`:17-23`). It creates a virtual source **and** destination, both named `"OP-Z"`, with the MIDI 1.0
  UMP protocol. SysEx is sent as UMP words through `MIDITransport.umpWords` (`:59`). The receive block logs
  incoming notes (`:25-40`).
- **Arguments** (`:10,16,103,135`): `galaxz-fakeopz [seconds=60] [-clock]`. It exits after `seconds`. With
  `-clock` it sends `F8` every tick, 6 per sixteenth.
- **Connection lifecycle**: same as `DemoOPZCore` (`:71-76`). It replies to every frame immediately with no
  added latency. It never "unplugs": the endpoints disappear only when the process exits.
- **Script** (`:78-128`). It waits for the first hello, then 2 s (`:79-80`). Times below are relative to play
  start (t0), which is about 2 s after the hello. One tick is 20,161 µs, i.e. 1/6 sixteenth at 124 BPM
  (`:123`).

| t0 + | Bytes sent | Meaning | Line |
|---|---|---|---|
| 0 | `FA`, `$03 [00 14]` | Start. Playing, track 4 (bass) selected, octave 0. | `:82-83` |
| each pattern wrap (16 sixteenths, about 1.935 s) | `$05` = 17 × `00` | Positions all 0, pattern sixteenth 0. | `:90` |
| each sixteenth with `s%4==0` | `97 (60+s) 64`; `9D (53+s) 64`; `BD 05 40` | Notes on channel 8 (chord), channel 14 note and CC. | `:91-92` |
| `s%4==1` / `s%4==2` | `8D …` / `87 (58+s) 00` | Note-offs. | `:93-94` |
| > 2 s, every 3rd tick | `$71` (38 B), `$70` (36 B) every 48 ticks | Galax-z OS v10 tumbler/EUCLID (`GZ/docs/PROTOCOL.md:42-52`). | `:96-102` |
| 2 | `$03 [00 15]` | Track 5 (lead) selected. | `:107` |
| 3 | `$02 01 00 28 06 00 08 00 00 0a 00 00 38 64 00 00` | ts=1, offset 0x0628 (bass step 4, note slot), address 0, len 8, type 0, note record `{dur=0x00000a00, note=0x38, vel=0x64, micro=0, age=0}` | `:85,108` |
| 4 | `$0E 05 FA` + 17 × `64` | Lead sound, P1=250. | `:109` |
| 5 | `$06 40 1F 00 00` | Page 1 (the second page), no step held. | `:110` |
| 6 | 80 note on/off pairs on channel 1 | Galax-z OS "GZL1" load report (non-stock). | `:111-117` |
| 8 | `$02 02 00 00 00 00 03 05 00 00 01`, then `$02 04 00 …` | Two clear-step records, ts 2 and ts 4. The gap means a record was lost, so the client must refetch. | `:118` |
| 10 | `$02 05 00 00 00 03 00 02` | ts=5, address 3, type 2 "pattern replaced", so the client must refetch. | `:121` |
| 9, 11 | (`$70` page byte 4 then 5) | Galax-z OS pages. | `:119-120` |
| 14 | `FC`, `$03 [00 05]` | Stop. Track 5 selected, not playing. | `:125-126` |

Not emulated by any of the three:

- **BLE-MIDI packetisation.** CoreMIDI delivers whole SysEx messages.
- MTU limits and real latencies or jitter.
- Link loss, other than killing the process.
- `$07` on pattern or project change mid-session, and `$10` replies to `$0F`.
- `$04/$13/$1B`.
- Real per-track `$05` positions. The fake always sends zeros, which is only valid if every track has 16 steps
  of length 1.
- Applying its own edits to the served bank.
- Concurrent isolated instances. There is one global endpoint name, which collides with a real `OP-Z`.
  Galax-z guards against this with `MIDITransport.onlyVirtual` (`GK/Sources/OPZLink/MIDITransport.swift:31,173,179`)
  and `GZ/App/SelfTest.swift:50`.

### 1.4 How Galax-z uses them in tests

- `StateSyncTests.swift:12-45` `Vector.replay()` feeds every OP-Z frame of `statesync-vector.json` into the
  client. It asserts that every frame the client emits equals the next recorded host frame, byte for byte.
  This is the pattern to copy.
- `StateSyncTests.swift:130-167` checks the inflated bank against `reads`: tempo, in-use, track records,
  sounds, mutes, notes, step masks, components and locks.
- `StateSyncTests.swift:169-180`: a lost part leads to `$08 FF FF FF FF`. Then nothing happens at +0.5 s, and
  the request is retried by 3.0 s.
- `StateSyncTests.swift:182-198`: client ↔ `DemoOPZCore` loop with a fixed `now`. The demo bank must read as
  tempo 124, kick note 53, chord `[60,63,67,70]`, perc 12 steps, sample track muted.
- `LiveEditTests.swift`: `$02` parsing with **real-unit** payloads (`:12-24`), applying edits to bank offsets
  (`:26-40`), mute bits at 21,344 (`:42-53`), panel decoding (`:84-103`), refetch policy and edits during a
  transfer (`:120-159`). `:106-114` re-addresses the vector's parts to fake a different address or transfer.
- `FuzzTests.swift:11-26`: 6,000 random frames of known ids with biased lengths, plus 3,000 random raw buffers.
  Invariant: the bank stays at 342,272 bytes. `:71-86`: no unbounded growth over 6,000 frames.
- `StageTests.swift:340-363`: the playhead must match an OS-counting model (`TheOS`) over random step
  counts and lengths, with and without clock. `:365-385`: a `$05` corrects drift, and nonsense input is ignored.
- `TightnessTests.swift:6-83`: simulated arrival jitter (USB 4-30 ms, "bluetooth" 15-60 ms). It measures
  draw-vs-sound lateness against thresholds.
- `GZ/App/SelfTest.swift:45-105` + `GZ/docs/TESTING.md:10-25`: the Mac app runs against `galaxz-fakeopz` over
  real CoreMIDI and writes a report.

## 2. Existing fixtures

All fixtures are JSON. All SysEx bytes are **lower-case hex strings of complete wire frames**
(`f0 00 20 76 01 <id> <pack7 payload> f7`). No base64 is used anywhere. Pack7: each group of up to 7 bytes is
preceded by a mask byte, and bit *k* of the mask is the high bit of byte *k*
(`GK/Sources/OPZLink/OPFree/SysEx.swift:26-53`).

| File | Top-level fields | Contents | Origin |
|---|---|---|---|
| `GK/Tests/GalaxzKitTests/Fixtures/statesync-vector.json` (46 KB) | `source`, `address` (int, 0), `transcript` [{`from`: `"host"`\|`"opz"`, `hex`}] × 55, `reads` {`tempo`, `patternInUse`, `patternHasNotes`, `tracks`[16] {`record`{plug, step_count, timing, step_length, quantize, byte8, note_length, last_note, byte11}, `sound`[18], `muted`, `steps`[16] {`notes`[{note, velocity, duration, micro, age}], `mask`, `components`{name: v}, `locks`{name: v}}}} | Full opening: H`$00`, O`$01 $07 $0C`, then 25 × (O`$09`, H`$0B`), then O`$0A`. 26 parts, 4,457 compressed bytes (`78 01`), project 1 pattern 1. | [fake] `make-fixtures.mjs:198-202`, `vectorProject()` `:35-56` |
| `GK/Sources/OPZLink/Resources/OPFree/demo-session.json` (18 KB) | `source`, `frames`[hex] × 28 (OP-Z side only), `files`[hex] × 31 | `$01 $07 $0C`, 24 × `$09`, `$0A` (25 parts, 4,444 B). `files`: `$34` + `$53` parts of plugs.json and slotConfiguration.json. | [fake] `make-fixtures.mjs:203-211` |
| `GK/Tests/GalaxzKitTests/Fixtures/file-session.json` (15 KB) | `source`, `transcript`[{from, hex}] × 37, `plugs` (JSON text), `slots` (JSON text) | File-service pull: `$51 → $34`, `$52`, `$35` ×2 → `$53…`, `$52`, `$55`. | [fake] `make-fixtures.mjs:123-138,212-217` |
| `OF/core/test-vectors/watch.json`, `sound-set.json`, `audition.json` | `format`, `name`, `description`, `clock`{start, latency}, `device`{variant, client_id, files_before/after, state_before/after}, `inputs`, `result`, `logs`, `events`[{`send`: hex} \| {`recv`: hex\|null, `timeout`, `repeat`?}] | StateSession openings at **address `0x82`** (project 9, pattern 3), 24 parts, `$07` = `02 00…00 01 82 00 08`. They start with a still-live session, so the first hellos get no burst ("waiting 6.5 s for it to expire"). | [fake] `OF/core/test/vectors.test.ts:1-8` |
| `OF/core/test-vectors/session-pull.json` | same | Flaky-device file pull. Contains a bank part 0 that is never acked (not inflatable). | [fake] |
| `OF/core/test-vectors/deflate.json` (438 KB) | `zlib`: "1.2.12", `cases`: [[in_hex, zlib_hex]] × 309 | Inputs up to 16,000 B. First block type: 47 stored, 169 fixed, **93 dynamic**. | Python zlib 1.2.12 (real zlib output) |
| `OF/core/test-vectors/project.json` | sha256s, `size` 342,848, `reads`, `euclid` | Project-file layout checks (bank + global). | [fake] |
| `OF/core/test-vectors/traces/demo-first-run.json` | `kind`: "hardware-trace", `frames`[{event, dir, t, id, payload hex (unpacked)}], `events` | Despite its kind, the description says "demo mode (FakeOpz), not hardware". | [fake] `traces.test.ts:1-6` |
| `GK/Tests/GalaxzKitTests/LiveEditTests.swift:14,20,30,35` (inline) | space-separated hex of **unpacked `$02` payloads** | Step recorded over (3 records, ts 12-14, address 7); pattern replaced (ts 41, address 16); track 7 step 5 clear (3 records); `p8+0xd1 1d>d8` write. | **[unit]** 2026-11-21 (`LiveEditTests.swift:7-8`) |

Facts I verified while decoding:

- Wire `$09` is 218 bytes long (184-byte payload = 6 header + 178 data).
- `$01` wire is `f0 00 20 76 01 01 03 15 75 42 42 f7`, payload `95 f5 42 42`.
- Host hello is `f0 00 20 76 01 00 00 42 42 06 f7`.
- Ack *n* is `$0B` with payload `09 00 00 00 00 00 <n lo> <n hi>`.
- `$0C` inflates to 568 bytes. Its zlib header is `78 9c`, and it is exactly `zlib.compress` at level 6.
- The bank inflates to 342,272 bytes.

The fixture banks only ever use fixed-Huffman deflate (`78 01`). A real OP-Z's compressor is undocumented.
`patterns.md:117-122` names only "the compression". So **dynamic-Huffman coverage must come from
`deflate.json` and from generated streams**, not from the bank fixtures.

### 2.1 Loading strategy for C++ (no JSON dependency)

Vendor converted copies. Do not read `references/` at build time: it is untracked, and CI and other
machines will not have it. Use a stdlib-only script, `tools/fixtures/import_upstream.py` (run with
`python3 -I`, by hand, with its output committed), that writes:

```
tests/fixtures/upstream/statesync-vector.tx     # one frame per line
# SPDX-License-Identifier: MIT
# Source: Galax-z cfc56d52 Tests/GalaxzKitTests/Fixtures/statesync-vector.json (recorded from OP-FREE FakeOpz)
H f0002076010000424206f7
O f000207601010315754242f7
O f000207601070000…f7
…
tests/fixtures/upstream/statesync-vector.reads  # flat facts, one per line
tempo 97
pattern_in_use 1
pattern_has_notes 1
record 0 0 16 5 1 0 0 64 60 0           # track plug step_count timing step_length quantize byte8 note_length last_note byte11
sound 0 128 128 0 64 255 64 0 0 255 0 128 200 0 0 128 0 0 0
muted 3 1
note 0 0 53 110 6200 0 0                # track step note velocity duration micro age
mask 4 2 128
component 4 2 glide 7
lock 5 0 filter 200
tests/fixtures/upstream/demo-session.tx         # all O lines; files section as F lines
tests/fixtures/upstream/watch.tx                # from events: send→H, recv→O (null recvs dropped)
tests/fixtures/upstream/deflate.cases           # "<in_hex|-> <zlib_hex>" per line
tests/fixtures/upstream/live-edits.txt          # the 4 real-unit $02 payloads + expected records, hand-transcribed
```

The C++ loader is about 25 lines, using `<fstream>` and `<string>` and no third-party code:

```cpp
struct TxFrame { char dir; std::vector<uint8_t> bytes; };          // 'H' host, 'O' OP-Z, 'F' file service
inline std::vector<TxFrame> loadTx(const std::string& path) {
  std::ifstream in(path); std::string line; std::vector<TxFrame> out;
  while (std::getline(in, line)) {
    if (line.size() < 3 || line[0] == '#') continue;
    TxFrame f{line[0], {}};
    for (size_t i = 2; i + 1 < line.size(); i += 2) f.bytes.push_back((uint8_t)std::stoi(line.substr(i, 2), nullptr, 16));
    out.push_back(std::move(f));
  }
  return out;
}
```

CMake passes `OPZ_FIXTURE_DIR` as a compile definition to `opz_tests`. If on-target (ESP32) tests ever
need fixtures, the same script can also emit `const uint8_t[]` headers. That is not needed now.

## 3. galaxz-fakeopz on this Mac

### 3.1 Build (done, in scratch)

```
cp -R references/Galax-z/Packages/GalaxzKit $SCRATCH/GalaxzKit
swift build --package-path $SCRATCH/GalaxzKit --product galaxz-fakeopz
→ "Build of product 'galaxz-fakeopz' complete! (12.07s)"   (Swift 6.3.2, arm64, macOS 26; 13.6 s wall)
```

SwiftPM resolved the `swift-crypto` and `swift-asn1` pins from its local cache (`Package.swift:22`,
`Package.resolved`). Their only users are non-Apple platforms, but SwiftPM still resolves them. A machine
with a cold cache needs network access once.

### 3.2 C++ ↔ fakeopz over CoreMIDI (done)

I wrote a 70-line C++17 probe (legacy `MIDIInputPortCreate`/`MIDISend`, `clang++ -framework CoreMIDI`). It
sends `$00` every second, sends `$0B` after each `$09`, and logs everything for 16 s. Result:

```
found source+destination "OP-Z"
0.1s $01, $07(20 B), $0C(27 B), $09(184 B)       ← burst on first hello
2.0s $03: 00 14   $05 first                       ← play
2.5s $0A                                          ← bank complete: 25 parts, 4444 compressed bytes
4.0s $03: 00 15   4.4s $70   4.9s $02: 01 00 28 06 00 08 00 00 0a 00 00 38 64 00 00
5.8s $0E   6.8s $06: 40 1f 00 00
9.6s $02: 02 00 00 00 00 03 05 00 00 01   $02: 04 00 …   11.5s $02: 05 00 00 00 03 00 02
15.3s $03: 00 05
counts: $01=16 $02=4 $03=3 $05=6 $06=1 $07=1 $09=24 $0A=1 $0C=1 $0E=1 $70=10 $71=154
short: 90/80=80 (load report) 97=23 87=22 9D=23 8D=23 BD=23 FA=1 FC=1
```

Gotcha: the first run found no endpoints. The probe enumerated sources while fakeopz was still starting,
and it never ran a run loop, so it got no endpoint-change notifications. Start fakeopz first, or rescan
on `kMIDIMsgSetupChanged`.

So yes: a native C++ simulator *can* talk to it over CoreMIDI virtual ports. It would need a
`platform/desktop` CoreMIDI transport that feeds `Companion::onMidiBytes()` and implements `SysExSink`.
It must refuse non-virtual endpoints, as `MIDITransport.onlyVirtual` does.

### 3.3 Option comparison

| | galaxz-fakeopz over CoreMIDI | C++ in-process `VirtualOpz` |
|---|---|---|
| Effort | None for the device, plus about 150 lines for a CoreMIDI transport | About 400-600 lines, mostly ports of FakeOpz and the fakeopz script |
| Determinism | Wall clock, `Task.sleep`, 14 s fixed script | Virtual clock, exact and repeatable |
| Parallel or isolated sessions | No: one global `"OP-Z"` endpoint per process, and it collides with a real unit | Yes: any number of instances per test process |
| Exercises our BLE-MIDI decoder | No (CoreMIDI de-frames) | Yes: frame through `bleMidiEncode` at any MTU, then split, interleave and drop |
| Fault injection | Only the scripted lost edit | Drop, duplicate, reorder or truncate parts; stall acks; expire the session; corrupt zlib; oversize SysEx |
| Bank changes after edits / project switch | No (frozen frames) | Yes (mutable bank + `bankStream`) |
| Client id echo | Frozen `42 42` | Echoes the host's id, as FakeOpz does |
| Runs in Linux CI / ASan / on ESP32 | No / no / no | Yes / yes / yes (the same code could drive a demo mode on the device) |
| Independence from our own understanding | High (a different codebase) | Lower. Mitigated by golden fixtures from op-free, an independent implementation |

The port is trustworthy. Python `fake_opz.bank_stream(inflate(z)) == z` holds for the bank streams of
`statesync-vector.json`, `demo-session.json` and `watch.json`, and `zlib.compress(inflate(g)) == g` holds for
their `$0C` payloads (checked 2026-12-12). A C++ port of `bankStream` (`fake.ts:88-151`, 64 lines) can
therefore regenerate the fixture transcripts **byte for byte** from the inflated banks. That closes the loop.

## 4. Recommendation: C++ virtual OP-Z

Location: `sim/virtual/` (per `docs/ARCHITECTURE.md`). Depends on `core` framing helpers only.

### 4.1 Classes

```cpp
namespace opz::sim {

struct VirtualOpzConfig {
  uint8_t  project = 0, pattern = 0;   // address = project << 4 | pattern
  uint16_t sessionId = 0x95F5;         // $01 bytes 0-1 (FakeOpz constant)
  uint16_t transferId = 0;             // [unit] the user's OP-Z sent 0 (fake.ts:53, patterns.md:129-130)
  double   sessionTimeout = 5.0;       // [fake] fake.ts:50; GK StateSync.swift:16 "~5 s"
  bool     midiClock = false;          // [unit] "no MIDI clock comes" over BLE (GZ/docs/PROTOCOL.md:40)
  bool     knobAsSoundMsg = true;      // ASSUMPTION, see §5: knob turn → $0E
};

// Device model: bank + global + panel + playhead. Pure: bytes in, timestamped MIDI messages out.
class VirtualOpz {
 public:
  VirtualOpz(std::vector<uint8_t> bank /*342272*/, std::vector<uint8_t> global /*568*/, VirtualOpzConfig);
  void fromHost(const uint8_t* sysex, size_t len, double now);   // $00 $08 $0B $0E $0F; others ignored
  void advance(double now);                                      // playhead: $05 at wrap, F8, notes
  // device-side actions (what a person does on the unit)
  void play(bool on); void selectTrack(int t, int octave = 0);
  void panel06(uint8_t page, int heldStep /*-1*/, bool shift, bool rec, uint8_t keys);
  void levels(const uint8_t (&gain)[16]);                        // $12
  void write(uint16_t offset, std::initializer_list<uint8_t>);   // $02 type 0, also applied to the bank
  void clearStep(int track, int step);                           // $02 type 5, applied
  void replacePattern(uint8_t address, const uint8_t* newPattern /*21392*/); // $02 type 2, applied
  void loseNextEdit();                                           // skip one timestamp
  void turnKnob(int track, int param, uint8_t value);            // $0E (assumption flag)
  void switchPattern(int pattern); void switchProject(int project); // $07 (assumption)
  void unplug(); void plugIn();                                  // silence; session expires after the timeout
  std::deque<Timed> outbox;                                      // Timed{double at; std::vector<uint8_t> midi;}
  const std::vector<uint8_t>& bank() const;                      // truth for assertions
};

// Carries outbox → Companion with a transport model. Deterministic (seeded).
class Link {
 public:
  enum class Mode { RawStream, BleMidi };
  struct Faults { double dropFrame = 0, dupFrame = 0; size_t mtu = 23; double latency = 0.004, jitter = 0; uint32_t seed = 1; };
  void pump(VirtualOpz&, Companion&, double now);                // bleMidiEncode → split → BleMidiDecoder
};

// "at 2.0 play on" / "at 3.0 write 0x0628 00 0a 00 00 38 64 00 00" / "at 8.0 lose-edit" / "at 9 unplug" …
class Scenario { static Scenario parse(std::string_view text); void run(VirtualOpz&, Link&, Companion&, double dt = 0.02); };
}
```

Keep the device-side handlers as small free functions mirroring `fake.ts:401-435`. Scenario files live in
`tests/scenarios/*.scn`. Port `galaxz-fakeopz`'s script (§1.3) as `fakeopz-classic.scn` so the two
simulators can be compared.

### 4.2 Exact bytes it must generate

All frames are `F0 00 20 76 01 <id> pack7(payload) F7`. All multi-byte integers are little-endian unless
noted otherwise.

| Id | Payload | When | Evidence |
|---|---|---|---|
| `$01` | `95 F5` + host hello bytes 0-1 (client id, **big-endian**, echoed) | Every `$00` | [fake] `fake.ts:405`. Hello layout: `OF/core/src/sysex.ts:79-81` (`u16be clientId, version 6`) |
| `$07` | 20 B: `[0]`=pattern (live chain), `[16]`=1, `[17]`=address, `[18]`=0, `[19]`=project | Burst; on pattern/project change (assumption) | `fake.ts:370-375`; [code] `patterns.md:134-135` |
| `$0C` | zlib(568-byte global block) | Burst | [notes, proven] `patterns.md:104`; size `GK/Sources/OPZModel/OPFree/Bank.swift:15` |
| `$09`/`$0A` | `u16 address, u16 transfer, u16 index` + ≤178 B of `bankStream(bank)`. Non-final parts carry exactly 178 B. | Part 0 in the burst or after `$08`. Part n+1 only after `$0B` acks n. Never times out. | [code+unit] `patterns.md:123-130,146-148` |
| `$02` | Records: `u16 ts (+1 each), u16 offset, u8 address, u8 len, u8 type, data[len]` | On edits | [unit] `GZ/docs/PROTOCOL.md:6-19`, `GK/Sources/OPZModel/PatternChange.swift:1-40` |
| `$03` | 2 B: `[0]`=octave (int8), `[1]`=track \| 0x10 if playing | Start, stop, track select | [code] `PROTOCOL.md:25,31`; `PanelState.swift:28-31` |
| `$05` | 17 B: per track `step<<4 \| sixteenth-in-step`; `[16]&15` = pattern sixteenth | Start and each pattern wrap **only** | [code] `PROTOCOL.md:26,31-38` |
| `$06` | 4 B: `[0]>>6` page; `[1]&0x1F` held step (31 = none), `0x20` SHIFT, `0x40` TEMPO, `0x80` MIXER; `[2]&0x80` REC, `&0x20` SCREEN; `[3]&1` TRACK, `&2` PROJECT | On change | [code] `PROTOCOL.md:27`; `PanelState.swift:36-43` |
| `$12` | 18 B: 16 track gains (255 = full) + 2 unknown | On change | [code] `PROTOCOL.md:28` |
| `$0E` | 19 B: track (0-15) + 18 sound bytes | Knob turn (assumption, §5) | `PROTOCOL.md:18` vs `patterns.md:136-137` |
| `$10` | zlib(292 B MIDI settings) | Reply to `$0F` | [unit] `PROTOCOL.md:70-75` |
| `FA`/`FC`/`F8`, notes | Plain MIDI | Play/stop, optional clock | `main.swift:82,103,125` |

The host side (our `Companion`) may only send `$00` (`00 <cid_hi> <cid_lo> 06`, sent as `42 42 06`), `$0B`
(`09 00 00 00 <xfer u16> <index u16>`), `$08` (`FF FF FF FF`) and optionally `$0F`. `VirtualOpz` should record
everything the host sends, and tests should assert that no other id ever appears (read-only guarantee; cf.
`GZ/docs/SAFETY.md:65`).

Playhead model to port (for `advance()` and to cross-check our core): 24 ticks per sixteenth. At each
sixteenth, a track's low nibble increments. After the step length (track record byte 6; 0 and 10 count as 1,
9 as 16) the step advances, wrapping at the step count (`PROTOCOL.md:35-38`). Galax-z's reference model is
`TheOS` at `GK/Tests/GalaxzKitTests/StageTests.swift:329-338`.

### 4.3 Golden truth for decoder tests

1. `statesync-vector.tx` + `.reads`. Our `Companion`, replayed against the O lines with a fixed `now`, must
   emit exactly the H lines (the `Vector.replay` pattern, `StateSyncTests.swift:27-44`). The inflated bank
   must match `.reads` (tempo, records, sounds, mutes, notes, masks, components, locks).
2. `watch.tx`: a non-zero address `0x82` with `$07` byte 19 = 8. It also covers a live session that sends no
   burst, so the client must issue `$08` itself.
3. `demo-session.tx`: the demo bank. Checks: tempo 124, chord `[60,63,67,70]`, perc 12 steps, track 3 muted
   (`StateSyncTests.swift:192-197`).
4. `deflate.cases`: the inflater against real zlib output, including 93 dynamic-Huffman streams. Also
   generate a few `zlib.compress(bank, 9)` and raw stored-block banks so the full 342,272-byte path is
   covered with dynamic Huffman.
5. `live-edits.txt`: the only real-unit bytes, with the expected records and bank offsets from
   `LiveEditTests.swift:12-40`.
6. Round-trip check of the port: `bankStream(inflate(fixture_z)) == fixture_z` for all three transcripts.

### 4.4 Licensing and attribution

Both upstreams are MIT:

- `OF/LICENSE`: "Copyright (c) 2026 Lourens Smit and the op-z-engines contributors".
- `GZ/LICENSE`: "Copyright (c) 2026 Luis Tosado".

The Galax-z fixtures are recordings of OP-FREE's fake and carry **both** notices (`GZ/REUSE.toml:12-22`). `DemoOPZ.swift` and `main.swift` are Galax-z's own. `StateSync.swift`, `SysEx.swift` and
`FileClient.swift` are "Derived from OP-FREE" (their lines 1-4). Required actions:

- Ported files (`bankStream`, FakeOpz handlers, fakeopz script) get an SPDX header. For example:
  `// SPDX-License-Identifier: MIT` / `// Derived from OP-FREE core/src/fake.ts (3f0cc557) and Galax-z DemoOPZ.swift (cfc56d52)`,
  followed by both copyright lines.
- Vendored fixtures get the same header as `#` comments.
- Add a `THIRD_PARTY.md` (or `third_party/NOTICES`) with both MIT texts and a sentence that the project is
  independent and not endorsed by either. `GZ/THIRD_PARTY.md:5-7` does the same for OP-FREE.

## 5. Test scenarios: verified vs assumed

**Supportable with verified protocol bytes** (structure confirmed on a unit or in TE code, and golden bytes
available):

1. Session opening and full bank read: hello, `$01`, `$07`, `$0C`, parts with acks, inflate, layout reads.
   Goldens: vector, demo, watch.
2. Ack-gated transfer. A missing ack stalls forever, and the client recovers with `$08 FF FF FF FF`
   (`patterns.md:125-133`).
3. Malformed or out-of-order parts: a non-final part not exactly 184 B, a transfer id change, an index skip.
   Each must trigger `$08` (`patterns.md:146-148`, `StateSync.swift:236-245`).
4. Transfer id ≠ 0 accepted (`LiveEditTests.swift:120-143` uses 77-79).
5. `$02` type 0 writes and type 5 clears applied in place. Real payloads cover multi-record frames and
   addresses 7 and 16.
6. `$02` type 2 (real) and types 1/3/4/6 ([code]) cause a refetch. A timestamp gap causes a refetch. An edit
   for another project causes a refetch (`LiveEditTests.swift:75-82,155-159`).
7. Edits arriving during a transfer are re-applied on top of the new bank (`LiveEditTests.swift:130-143`).
8. A still-live session after a reconnect produces no burst, so the client must request with `$08`
   (`watch.json`; `LiveEditTests.swift:145-153`).
9. Parser robustness: random frames and garbage, with the bank size invariant and bounded memory
   (`FuzzTests.swift`).
10. Inflater conformance against real zlib (`deflate.json`).
11. Mute bits at 21,344, two bits per track ([code]+[data], `LiveEditTests.swift:42-53`).

**Layout from OS code, arrival confirmed on a unit, but no captured bytes** (synthesize them, and label the
tests "code-derived"):

12. `$03` track, playing, octave. `$05` positions at start and at wraps, with the playhead counting between
    them. `$06` page, held step, SHIFT, REC. `$12` levels (`PROTOCOL.md:21-40`: "arrive as read [unit,
    2026-11-22, over Bluetooth]").
13. `$10` MIDI settings, 292 B ([unit] layout, `PROTOCOL.md:70-75`).

**Require assumptions** (no upstream evidence or contradictory evidence; capture on hardware before relying
on them):

14. **Knob turn → `$0E`.** Galax-z says a knob value "comes as `$0E`" (`PROTOCOL.md:18`). op-free says "the
    OP-Z sends no `$0E`" ([proven] for the burst, `patterns.md:136-137`). The two claims contradict each
    other. The alternative is a `$02` type 0 write at `21,056 + 18·track + param`.
15. `$07` sent mid-session on a pattern or project switch, and its timing. Only burst emission is modelled.
    Galax-z reacts to it (`StateSync.swift:154-160`) without documenting when it comes.
16. `$06` key bits MIXER, PROJECT, TEMPO, TRACK, SCREEN: [code] only. The architecture doc already flags this.
17. Session timeout value (5 s) and the exact boundary (`>` vs `>=`). Both fakes model it; no hardware
    citation.
18. **BLE-MIDI packetization by the OP-Z**: ATT MTU, how one SysEx is split across notifications, timestamp
    bytes, realtime bytes interleaved inside SysEx (op-free's stream parser tolerates them:
    `OF/core/src/sysex.ts:88-90`), and running status. Neither upstream decodes BLE-MIDI itself: both
    rely on CoreMIDI or WinRT (`GK/Sources/OPZLink/BluetoothLink.swift`,
    `GZ/Windows/Sources/GalaxzWindows/BluetoothMIDI.swift`). Test against the BLE-MIDI spec at several MTUs,
    and capture real notifications early.
19. Real timing: per-part latency over BLE ("minutes over Bluetooth" for ten projects, `GZ/docs/SAFETY.md:33`),
    burst spacing, `$05` arrival jitter. TightnessTests' 15-60 ms "bluetooth" range is a model.
20. The real OP-Z's compressor output: dynamic Huffman? Size of a dense project's compressed bank? The
    receiver must accept any valid zlib up to `kCompressedBankMax`.
21. Note channel mapping per track (depends on the unit's MIDI settings; "kick on channel 16" on one unit,
    `PROTOCOL.md:73-74`). Also `$04/$13/$1B` content.
22. A second client (TE's app) on the same session: "two clients on one session break both"
    (`GZ/docs/ARCHITECTURE.md:31`). The behaviour is not modelled anywhere.
