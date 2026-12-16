# OP-Z StateSync over BLE MIDI: protocol specification for a read-only replica

Status: research, 2026-12-12. Target: stock TE OS 1.2.45. Nothing here was run on an OP-Z by this project.

## 0. How to read this document

### Sources

| Prefix | Path | Commit |
|---|---|---|
| `GZ` | `references/Galax-z` | `cfc56d52` |
| `GZK` | `references/Galax-z/Packages/GalaxzKit` | same |
| `OF` | `references/op-free` | `3f0cc557` |

Citations use `prefix/path:line` or `:first-last`.

### Evidence labels

| Label | Meaning |
|---|---|
| **unit** | Verified on a real OP-Z (1.2.45) by an upstream project, as that project reports. This project has not repeated it. |
| **os-code** | Read in decompiled TE code. Upstream says `[code, device]` for `opz.ldr`, or `[code, app]` for TE's desktop `SnakePlugin`. The app runs the same StateSync class as the device (`OF/research/patterns.md:110-112`, `:142-144`). Where it matters, the text says which binary. |
| **impl** | Upstream implementation only. The code does this, but nobody cites unit or OS evidence. |
| **spec** | External standard (BLE-MIDI 1.0, zlib RFC 1950/1951). It is not in the upstream code. |
| **unknown** | Not established. |

Upstream evidence conflicts in places. Each conflict is stated where it appears, and §13 lists them all.

### Stock OS vs Galax-z OS

Galax-z also ships a patched OP-Z OS ("Galax-z OS v1-v14", `GZ/docs/STATUS.md:8-26`). Messages `$70`, `$71` and `$72` come only from that patched OS. Galax-z OS v14 also changes the SCREEN-dial behaviour. **A stock OP-Z never sends `$70`, `$71` or `$72`** (`GZ/docs/PROTOCOL.md:42-45`, `:58`). This spec targets stock firmware. Those messages are documented in §4.13 only so the parser can ignore them safely.

---

## 1. SysEx framing

### 1.1 Envelope

```
F0 00 20 76 01 <id> <pack7(payload)> F7
```

| Byte | Value | Meaning | Evidence |
|---|---|---|---|
| 0 | `F0` | SysEx start | spec |
| 1-3 | `00 20 76` | Teenage Engineering manufacturer ID (3-byte form) | impl, `GZK/Sources/OPZLink/OPFree/SysEx.swift:16`, `OF/core/src/sysex.ts:6`. Used on the unit by both projects |
| 4 | `01` | Product/device byte (OP-Z). Both upstreams use it as fixed, and neither treats it as a variable device ID | impl, same lines |
| 5 | `id` | Message ID, 7-bit (`0x00-0x7F`). The sender asserts `id <= 0x7F` | `SysEx.swift:56`, `sysex.ts:48-50` |
| 6..n-2 | packed payload | §1.2 | |
| n-1 | `F7` | SysEx end | |

Decoding rule, identical in both upstreams (`SysEx.swift:60-63`, `sysex.ts:54-60`):
- Require `len >= 7`.
- Require the first 5 bytes to equal `F0 00 20 76 01`.
- Require the last byte to be `F7`.
- Take `id = b[5]` and `payload = unpack7(b[6 .. len-2])`.
- Reject the frame if any packed byte is `> 0x7F`.

Edge case: a frame with no payload is valid. `$0F` is exactly `F0 00 20 76 01 0F F7`, 7 bytes (`GZK/Tests/GalaxzKitTests/MIDISettingsTests.swift:48`).

Other universal SysEx: op-free defines an identity inquiry, `F0 7E 7F 06 01 F7` (`OF/core/src/sysex.ts:7`). Neither upstream uses it in a session. Do not send it (unknown).

### 1.2 Packed-7 encoding ("pack7")

Encoder (`SysEx.swift:26-39`, `sysex.ts:23-33`):
- Split the 8-bit source into groups of up to 7 bytes.
- Emit one **mask byte** per group. Bit `i` (LSB = 0) is the MSB of source byte `i` in the group.
- Then emit the group's bytes with their MSB cleared.
- A short last group gives a mask byte plus `k < 7` bytes.

Encoded length is `n + ceil(n/7)`.

Decoder (`SysEx.swift:41-53`, `sysex.ts:36-45`):
- Read groups of up to 8 encoded bytes.
- The first byte is the mask. Output `byte | ((mask >> i) & 1) << 7` for each following byte `i`.

Test: `pack7([0x80, 0x01]) == [0x01, 0x00, 0x01]` (`GZK/Tests/GalaxzKitTests/StateSyncTests.swift:51`).

Evidence: **unit**. Every frame Galax-z and op-free exchanged with real units goes through this codec.

### 1.3 Checksums and integrity

- **No checksum at the SysEx layer** (impl: neither codec has one).
- Compressed payloads (`$09`/`$0A` bank, `$0C`, `$10`, `$53`) are **zlib (RFC 1950) members**. Their Adler-32 is checked. This is the only integrity check. See §3.4.
- `$02` edits carry a u16 timestamp that counts up by one, so a gap shows a lost edit (§4.2).
- Bank parts have size and index rules (§3.3).

### 1.4 Sizes

| Message (OP-Z to host) | Payload (unpacked) | On the wire (incl. F0..F7) | Evidence |
|---|---|---|---|
| `$09` bank part | exactly 184 (6 header + 178) | 218 | impl, computed from fixture (§12) |
| `$0A` last part | 7..184 | ≤ 218 | impl |
| `$0C` global | zlib of 568 B (37 B in fixture, up to ~580 stored) | ≤ ~670 | impl |
| `$10` MIDI settings | zlib of 292 B | ≤ ~350 | impl |
| `$53` file part | 9 + zlib(≤ 200 B) | ≤ ~260 | impl |
| `$02` edits | 7 + len per record, `len` ≤ 255. The number of records per message is unknown | unknown | unknown |

Neither upstream caps the reassembly buffer. **Recommendation:** use a 4 KiB SysEx reassembly buffer. Drop an overflowing frame. If it was `$02`, schedule a bank refetch (§4.2).

---

## 2. Session establishment

### 2.1 Roles

The OP-Z is the StateSync **master**; the client is a **replica**. The master keeps **one transfer and one connected client** (os-code, app, `OF/research/patterns.md:114-116`; `OF/research/presets.md:327-330`). Panel messages go only to a connected replica (os-code, device, `GZ/docs/PROTOCOL.md:31-33`, flag `+0x54afc`).

### 2.2 The handshake

```
host  $00 hello (every 1.0 s)                    -> OP-Z $01 (answers every hello)
first hello of a new session                      -> OP-Z also sends the opening burst:
                                                     $11 $14 $03 $04 $07 $0C and bank part 0 ($09, or $0A if one part)
host  $0B ack of part n                           -> OP-Z part n+1 ... $0A (last part)
host  $08                                         -> OP-Z starts the bank over from part 0 (new compression)
no hello for ~5-6.5 s                             -> the OP-Z ends the session
```

Sources:
- Flow: `GZK/Sources/OPZLink/OPFree/StateSync.swift:8-16`, `OF/core/src/session.ts:13-20`.
- Burst content: **unit**, `OF/research/OPEN_QUESTIONS.md:47` and `OF/research/presets.md:347-348`. On the user's 1.2.45 unit, the opening burst was `$11 $14 $03 $04 $07 $0C` plus the first `$09`, and **no `$0E`**.
- Ack gating: os-code (app) plus unit, `OF/research/patterns.md:123-130`.

The OP-Z's **`$01` reply** carries a 4-byte payload:
- u16 BE, the OP-Z's own session token. The fake uses `0x95F5`.
- u16 BE, the client ID echoed.

Payload example: `95 F5 42 42`. Sources: `OF/core/src/sysex.ts:83-85` (`stateSyncMasterClaim`), `OF/core/src/fake.ts:51`, and the demo frame `f000207601010315754242f7` (`GZK/Sources/OPZLink/Resources/OPFree/demo-session.json`). Galax-z ignores the payload and treats any `$01` as "alive" (`StateSync.swift:142-144`). Evidence: impl (`95F5` is the fake's constant, unknown on a unit).

### 2.3 Exact outgoing frames

| Purpose | Payload (unpacked) | Exact wire bytes | Evidence |
|---|---|---|---|
| `$00` hello | `u16 BE clientId`, `u8 protocolVersion = 6` | `F0 00 20 76 01 00 00 42 42 06 F7` (clientId `0x4242`) | **unit**. `StateSync.swift:97-99`, `sysex.ts:79-81`, `OF/core/test/protocol.test.ts:20` |
| `$0B` bank ack | `09 00 00 00` `u16 LE transfer` `u16 LE partIndex` (8 B) | transfer 0, part 0: `F0 00 20 76 01 0B 00 09 00 00 00 00 00 00 00 00 F7` (17 B) | **unit** + os-code. `StateSync.swift:101-104`, `OF/research/patterns.md:125-128`. The OP-Z reads only bytes 4-7 |
| `$08` bank request | `FF FF FF FF` (ignored by the OP-Z) | `F0 00 20 76 01 08 0F 7F 7F 7F 7F F7` | os-code (app `0x29bd0`). `StateSync.swift:106-107`, `OF/research/patterns.md:131-133` |
| `$0F` MIDI-settings query | empty | `F0 00 20 76 01 0F F7` | **unit** (`GZ/docs/PROTOCOL.md:70`). `GZ/App/Live.swift:276-280` |

**Client ID.** Both upstreams use `0x4242`, op-free's `SERVER_ID` (`StateSync.swift:20`, `OF/core/src/session.ts:44`). The hello encodes it **big-endian**. The file service (§8) encodes the same ID **little-endian**. `0x4242` hides this mismatch. Recommendation: keep `0x4242`. It is proven on units. A patched Galax-z OS treats `0x4242` specially, but that only adds `$70` and `$71`, which a stock unit never sends.

Protocol version `6` is the only value used anywhere (impl).

A separate `heartbeat(token)` helper, vendored from `opzsysex` (`OF/core/src/sysex.ts:75-77`), is not used by any session. Ignore it.

### 2.4 Timers (Galax-z `StateSyncClient`, `GZK/Sources/OPZLink/OPFree/StateSync.swift:27-40`)

| Constant | Value | Use |
|---|---|---|
| `helloEvery` | 1.0 s | Send a hello at this period. Galax-z calls `tick()` every 60 ms (`GZ/App/Live.swift:102-109`) |
| `ackLost` | 3.0 s | The session counts as "live" while the last `$01` is newer than this (`:93`). Display only |
| `partWait` | 1.0 s | A transfer in progress with no part for this long counts as stalled: send `$08` (`:129-130`) |
| `burstWait` | 1.5 s | After the first `$01`, if no bank has started, the session was already open (no burst): send `$08` (`:131-132`) |
| `requestsPerBank` | 3 | Maximum `$08` sends per bank. The counter resets when a bank lands (`:206-207`, `:274`). op-free uses 2 (`OF/core/src/session.ts:61`) |
| `editQuiet` / `editMax` | 0.15 s / 0.6 s | Debounce for edit-driven refetches (§4.2) |
| `askAgain` | 2.0 s | Repeat an edit-driven `$08` that got no bank |
| `editsKept` | 512 | Maximum edits buffered while a bank is in flight. Overflow forces a refetch |

**Session expiry on the OP-Z side.** Reported values:
- "~5 s after the last hello": the fake uses 5.0 s, `OF/core/src/fake.ts:50`.
- "6.25 s reliably ends a session": notes repo, op-free uses `STATE_EXPIRY = 6.5`, `OF/core/src/session.ts:49-50`.

Evidence: the notes repo's own unit tests. Treat it as unit-ish, value uncertain.

**The OP-Z never times out a transfer.** Without an ack it waits forever (os-code, app `0x2a260-0x2a278`; **unit**: a client that did not ack got only part 0, `OF/research/patterns.md:125-130`).

### 2.5 What a read-only monitor must send, in order

1. `$00` hello, immediately on link-up, then every 1.0 s for as long as the companion runs.
2. On every non-final `$09`, send `$0B` with that part's transfer ID and index.
3. `$08` only to recover: part out of order or malformed, transfer stalled, no burst within 1.5 s of the first `$01`, project changed, or an edit that cannot be applied (§3, §4.2).
4. Optional: `$0F`, once after the bank has arrived. Repeat every ~20 s, because the user can change MIDI settings on the device without the OP-Z announcing it (`GZ/App/Live.swift:276-280`, `:548`).
5. Optional, for sound names: a file-service read session (§8): `$51`, `$52` with active = `0`, `$35`, `$55`.

### 2.6 Outgoing messages that can change instrument state. NEVER send these.

| Message | Effect | Evidence |
|---|---|---|
| `$0E` set sound | Writes 18 sound bytes of the **active pattern** in RAM, and the live sound. Saved with the project | os-code (app `0x29854`). Device-proven by the notes repo, `OF/research/presets.md:27`, `:338-343` |
| `$09`/`$0A` (host to OP-Z) | Replaces patterns 1..N of project `address >> 4` in RAM. **No bounds check**: an address ≥ `0xA0` writes past the ten projects. A failed inflate leaves a half-written bank | os-code (device `0x8011445c`, `0x801141a8`), `OF/research/patterns.md:146-152` |
| `$0C` (host to OP-Z) | Writes the global block (tempo, chains, levels) | `OF/research/patterns.md:104` |
| `$07` (host to OP-Z) | Selects the live chain, pattern and project | `OF/research/patterns.md:106` |
| `$06` (host to OP-Z) | "It writes the held keys" | `GZ/docs/SAFETY.md:65` |
| `$02` (host to OP-Z) | Refused or ignored by the device | `GZ/docs/SAFETY.md:65`, `OF/research/patterns.md:107` |
| `$13` | Carries the runtime autosave flag (direction and writability unknown) | `OF/research/patterns.md:41` |
| `$15`, `$61` | Unknown op-free constants (`SAMPLE_VISUALIZATION_QUERY`, `GATE_SEQUENCER_STEP`) | `OF/core/src/sysex.ts:10-11` (unknown) |
| `$52` with sync-active = `1` | Starts a **file-service sync job**. The OP-Z then pulls `syncjob.json` and the listed files from the host, and **writes them to flash** | `OF/core/src/session.ts:7-8`, `:263-264` |
| `$53` (host to OP-Z) | File upload parts | `OF/core/src/fileprotocol.ts:91-115` |
| Plain MIDI: notes, CC 1-63, 102, 103, PC, start/stop, pitch bend | Plays, changes sounds, mutes, patterns and transport. Persists once the project is saved | `GZK/Sources/OPZModel/Control.swift:1-48`, `OF/research/manual-notes.md:288-295` |
| Update-mode console (serial) | Can format the NAND | `GZ/docs/SAFETY.md:57-61` |

**Minimal safe set:** `$00`, `$0B`, `$08`, `$0F`. Add `$51`, `$52 <active=0>`, `$35` and `$55` if the file service is used.

`$0B` and `$08` change no pattern data. They only move the sender's cursor (os-code, app, `OF/research/patterns.md:133`). `$0F` "only reads" (**unit**, `GZ/App/Live.swift:276`, `GZ/docs/PROTOCOL.md:70-75`).

The hello is not completely free of side effects. It takes the OP-Z's one replica slot, so it **breaks TE's app session** (§11).

---

## 3. Bank download (the active project's 16 patterns)

### 3.1 Trigger

- Automatic on the first hello of a session: part 0 comes in the burst.
- Any time on `$08`. The OP-Z re-compresses from the current RAM, so the data is fresh.

On a new session, or when the client's change cursor is more than 20 changes behind, the OP-Z sends the full bank (os-code, app `0x2a224-0x2a248`, `OF/research/patterns.md:117-122`).

### 3.2 Part framing (`$09` non-final, `$0A` final)

Unpacked payload, little-endian:

| Offset | Size | Field |
|---|---|---|
| 0 | u16 | `address` = `project*16 + activePattern`, both zero-based. Project 9, pattern 3 is `0x82` (**unit**) |
| 2 | u16 | `transfer` ID. The unit sent `0` (**unit**, `OF/core/src/fake.ts:53`). It may vary, so match it rather than assume it |
| 4 | u16 | `partIndex`, counting from 0 |
| 6 | ≤178 | Compressed bytes. **Exactly 178 in every `$09`**, 1..178 in the final `$0A` |

Sources: os-code (app `0x2a050`), `OF/research/patterns.md:123-124`; `StateSync.swift:235-249`. The unit header `82 00 00 00 00 00` is at `OF/research/patterns.md:129-130`.

The address in the header is captured when the OP-Z starts compressing. The bank always holds all 16 patterns of the project `address >> 4`. The compression source is `patterns + (address & 0xFFF0) * 21392` (os-code, app `0x2b150`, `OF/research/patterns.md:117-122`).

### 3.3 Receiver rules (TE's own receiver and Galax-z)

From `StateSync.swift:235-249`, mirroring TE's receiver (app `0x2b67c`, `OF/research/patterns.md:146-148`):

1. Payload `< 7`, or a compressed chunk `> 178`, or a non-final chunk `!= 178`: malformed. Send `$08`.
2. `partIndex == 0`: start a new reassembly for (address, transfer).
3. Otherwise, require the same transfer and `partIndex == chunksSoFar`. If not, the part is out of order: send `$08`.
4. Append the chunk. For `$09`, reply `$0B(transfer, partIndex)` **immediately**.
5. For `$0A`, concatenate the chunks and zlib-inflate (§3.4). The output must be **exactly 342,272 bytes**, or send `$08`.

### 3.4 Compression

- The data is a **zlib member (RFC 1950)**: 2-byte header, raw deflate stream, 4-byte **big-endian Adler-32** of the uncompressed data (**unit**).
- Galax-z accepts a header when all of these hold (`SysEx.swift:76-77`): `CMF & 0x0F == 8`, `(CMF<<8 | FLG) % 31 == 0`, and `FLG & 0x20 == 0` (no preset dictionary).
- After inflating, Galax-z requires `adler32(out) == last 4 bytes` (`SysEx.swift:83-84`) and an exact size (`:69-72`).
- Fixtures use header `78 01` for the bank and `78 9C` for the global block. Unit headers are unknown. Accept any valid header.
- ESP32 note (design, not evidence): ESP-IDF's ROM `tinfl` with `TINFL_FLAG_PARSE_ZLIB_HEADER | TINFL_FLAG_COMPUTE_ADLER32` can inflate straight into a 342,272-byte PSRAM buffer. The window is the output buffer itself, so no extra 32 KiB is needed.

### 3.5 Sizes and timing

| Quantity | Value | Evidence |
|---|---|---|
| Uncompressed bank | 16 × 21,392 = **342,272 B** | **unit**, `GZK/Sources/OPZModel/OPFree/Bank.swift:10-14` |
| Compressed, real projects | Project 9, pattern 1 came in **18 parts** (≈ 3.0-3.2 KB) | **unit**, `OF/research/OPEN_QUESTIONS.md:47` |
| Compressed, fixtures | 4,457 B in 26 parts (`statesync-vector.json`); 4,142 B in 24 parts (`OF/core/test-vectors/watch.json` log) | impl |
| Worst case | Unknown. A dense project compresses worse. The part index is u16, so the hard cap is 65,535 parts | unknown |
| Time per bank | **Unknown over BLE.** Each part costs one round trip (part, ack, next part) | unknown |

Over BLE, each round trip is about 2-3 connection intervals. Estimate: 18-50 parts × ~30-90 ms ≈ **0.5-4.5 s**. Galax-z notes that a 3.4 MB backup over BLE "takes minutes" (`GZ/App/Live.swift:68-69`).

### 3.6 Failure and retry

| Event | Galax-z action | Source |
|---|---|---|
| Part malformed or out of order | `$08`, drop the reassembly | `StateSync.swift:236-245` |
| No part for 1.0 s mid-transfer | `$08` | `:129-130` |
| Live session, no bank 1.5 s after the first `$01` (the old session never ended) | `$08` | `:131-132` |
| Inflate fails or size ≠ 342,272 | `$08` | `:254-256` |
| More than 3 `$08` without success | Stop asking. The counter resets when a bank lands | `:206`, `:274` |

The test `aLostPartIsAskedForAgain` (`GZK/Tests/GalaxzKitTests/StateSyncTests.swift:169-180`) checks this behaviour.

### 3.7 Edits that arrive while a bank is in flight

The OP-Z may have compressed the bank before those edits. Galax-z therefore keeps every `$02` record and `$0E` it receives from the moment `$08` is sent, or from part 0, until the bank lands. It then **replays them on the new bank**. All of them are idempotent writes. Overflow above 512 forces another refetch (`StateSync.swift:193-197`, `:259-271`; test `editsWhileABankIsOnItsWayStay`, `LiveEditTests.swift:130-143`).

---

## 4. Incoming messages

All payloads are shown unpacked. "Size" is the exact unpacked length that Galax-z requires. Messages of any other size are ignored.

### 4.1 `$01` session ack

4 bytes: u16 BE OP-Z session token, then u16 BE client ID (§2.2). Record the time and treat the link as live (`StateSync.swift:142-144`). Evidence: **unit** (presence), impl (layout).

### 4.2 `$02` pattern edits (deltas)

A sequence of records that runs to the end of the payload (`GZK/Sources/OPZModel/PatternChange.swift:1-40`, `GZ/docs/PROTOCOL.md:6-19`):

| Offset in record | Size | Field |
|---|---|---|
| 0 | u16 LE | `timestamp`. It increments by exactly 1 per record, across messages. A gap means a record was lost |
| 2 | u16 LE | `offset` inside the 21,392-byte pattern |
| 4 | u8 | Pattern `address` (project × 16 + pattern) |
| 5 | u8 | `length` of the data |
| 6 | u8 | `type` |
| 7 | `length` | Data |

The payload is invalid if a record header runs past the end, or `7 + length` overruns. In that case, refetch.

| Type | Data | Meaning | Replica action | Evidence |
|---|---|---|---|---|
| 0 | bytes | Write `data` at `pattern(address) + offset` | Apply. If `offset + len > 21392`, refetch | **unit** |
| 5 | `track, step, flag` (len 3, track < 16, step < 16) | Clear the step's notes: set the note byte (+4) of each of the track's slots at that step to `0xFF` | Apply | **unit** |
| 2 | none | Whole pattern replaced (copy, clear, load) | Refetch | **unit**, os-code `0x8011391c` |
| 1, 3, 4, 6 | ? | Track, step or sound copied | Refetch | os-code `0x8011384c`, `0x801139b4`, `0x80113a60`, `0x80113bbc` |
| other | | | Refetch | impl |

Unit example (`GZK/Tests/GalaxzKitTests/LiveEditTests.swift:14-19`): `0c 00 00 00 07 03 05 01 00 00` = ts 12, address 7, type 5, clear track 1, step 0. Next `0d 00 d0 00 07 08 00 30 00 00 00 38 64 00 00` = ts 13, write 8 bytes at offset `0xD0`, which is note slot 2 of step 0, the snare's first slot.

Refetch triggers (`StateSync.swift:181-191`):
- A timestamp gap.
- Parse failure.
- An edit whose `address >> 4` is not the bank's project (the user switched project).
- Non-applicable types.

Refetch is **debounced**:
- Wait until the edits pause for 0.15 s, or 0.6 s after the first edit, whichever comes first.
- Never interrupt a transfer in progress.
- Repeat after 2 s if no bank comes.

Code: `StateSync.swift:122-128`. Test: `editsBringAFreshBank`, `StateSyncTests.swift:107-128`.

Galax-z exposes each raw payload (`onDelta`) for logging (`StateSync.swift:69-70`, `:147-149`).

Galax-z observed that knob turns do **not** come as `$02` (`GZ/docs/PROTOCOL.md:18`, no evidence label). See §6.

### 4.3 `$03` track and transport

2 bytes (`GZK/Sources/OPZModel/PanelState.swift:28-31`; os-code `0x80108a48`, applied at `0x8010983c`; **unit** 2026-11-22 over Bluetooth):

| Byte | Bits | Field |
|---|---|---|
| 0 | all | Octave of the selected track, **signed i8** |
| 1 | 0-3 | Selected track (0-15) |
| 1 | 4 | Playing |
| 1 | 5-7 | Unknown |

When it is sent (os-code, `GZ/docs/PROTOCOL.md:31-32`):
- On start: `$03` and `$05`.
- On stop: `$03`.
- On track select: `$03`.

Example `[0xFF, 0x15]` decodes to track 5, playing, octave -1 (`LiveEditTests.swift:87-88`).

### 4.4 `$04` "synth state"

4 bytes, layout unknown (os-code `0x80108a9e`, `GZ/docs/PROTOCOL.md:29`). It is part of the opening burst (**unit**). Ignore it; log it.

### 4.5 `$05` playhead positions

17 bytes (`PanelState.swift:32-35`; os-code `0x8011762a`, `0x80108f74`; **unit**):

| Byte | Field |
|---|---|
| 0-15 | Per track: bits 4-7 = current **step** (0-15), bits 0-3 = **sixteenths elapsed within** that step |
| 16 | Bits 0-3: the pattern's own sixteenth (0-15) |

It is sent **only at start and each time the pattern comes round**, never per step (os-code: the flag is set only at `0x80107ec8` and `0x801109f8`; `GZ/docs/PROTOCOL.md:26`). The replica counts between messages (§7).

### 4.6 `$06` page, held step, keys

4 bytes (`PanelState.swift:36-43`; os-code `0x801087e6`, `0x80107a44`; **unit**):

| Byte | Bits | Field |
|---|---|---|
| 0 | 6-7 | **Parameter page** 0-3 (stock: 0 = white/sound, 1 = green/envelope, 2 = purple/LFO, 3 = yellow/send) |
| 0 | 0-5 | Unknown |
| 1 | 0-4 | Held step (0-15). `31` (≥16) = none |
| 1 | 5 | SHIFT |
| 1 | 6 | TEMPO key held |
| 1 | 7 | MIXER key held |
| 2 | 5 | SCREEN key held |
| 2 | 7 | Recording |
| 3 | 0 | TRACK key held |
| 3 | 1 | PROJECT key held |

Field sources: the key-bit names are "read in the OS, op-free's names" (`PanelState.swift:18`). SHIFT, held step and recording are in `GZ/docs/PROTOCOL.md:27`.

It is sent whenever it changes, polled in the OP-Z's main loop (os-code `0x80113c68`). Examples (`LiveEditTests.swift:91-94`):
- `[0x80, 0x3F, 0x80, 0]` = page 2, no held step, SHIFT on, recording.
- `[0x00, 0x05, 0x00, 0]` = held step 5.

Only 2 bits carry the page (`GZ/docs/KNOWN-ISSUES.md:27`).

### 4.7 `$07` play state

20 bytes (os-code, app `0x2a42c-0x2a45c`; `OF/research/patterns.md:134-135`; `StateSync.swift:154-160`):

| Byte | Field |
|---|---|
| 0-15 | Live chain: zero-based pattern numbers. The fake puts the active pattern at [0] and zeros after it. The real terminator is unknown; global chains use `FF` |
| 16 | Not traced. The fake sends `1` |
| 17 | **Active pattern address** = project × 16 + pattern (same encoding as the bank header) |
| 18 | Not traced. The fake sends `0` |
| 19 | Current project (0-9) |

Fake builder: `OF/core/src/fake.ts:370-375`.

Replica actions:
- Set `playAddress` from byte 17. The pattern the UI shows is `playAddress & 15`. Patterns of the same project need no refetch, because the bank holds all 16.
- If `playAddress >> 4` is not the bank's project: send `$08` if nothing is in flight, else schedule a refetch (`StateSync.swift:157-159`).

When `$07` is sent outside the burst (pattern change, chain advance) is unknown. Galax-z handles it at any time (impl).

### 4.8 `$0C` global block

zlib member that inflates to **568 bytes** (`StateSync.swift:152-153`, `Bank.swift:15`). Layout (`OF/research/patterns.md:87-94`; os-code (app) plus notes-repo proven):

| Offset | Size | Field |
|---|---|---|
| 0 | 16 × 32 | Chain records (15 saved + the live one). Zero-based pattern entries up to the first `FF` |
| 512 | 4 | Levels: drum, synth, punch, master |
| 516 | u16 LE | **Tempo**. Galax-z treats it as whole BPM, 40-200 (`Bank.swift:204`; manual tempo range p.35) |
| 518-560 | | Opaque |
| 561 | u8 | **Swing** (fixture value 127. The manual says 50 % = none, with a centre dead zone) |
| 562 | u8 | Metronome level |
| 563 | u8 | Metronome sound |
| 564 | u8 | Selected chain (`FF` = none) |
| 565-567 | | Opaque |

It is sent in the opening burst (**unit**). Whether the OP-Z re-sends `$0C` when the tempo changes is **unknown**. Galax-z says "a tempo change is picked up as it comes" (`GZ/docs/KNOWN-ISSUES.md:26`) but cites no mechanism. Fractional tempo encoding is unknown.

### 4.9 `$0E` sound (one track's 18 parameter bytes)

19 bytes: `track (0-15)`, then 18 bytes in `OPZ.params` order (§5.5). Each value is 0-255. Galax-z requires `count == 19 && p[0] <= 15` (`StateSync.swift:161-167`; `OF/core/src/session.ts:340-344`).

Replica action (Galax-z): store `sounds[track]`. If the current address is in the bank's project, write the bytes into `bank[pattern = playAddress & 15].sound[track]` at pattern offset `21056 + 18*track` (`PatternChange.swift:60-65`).

**Conflicting evidence on whether the stock OP-Z sends `$0E`:**
- For: the sender runs in `updateSlaveDevice` on the master, "for each track whose parameters changed it sends `[track, 18 values]`, at most every 31 ms" (os-code, app `0x2a75c-0x2a7c4`, `OF/research/presets.md:327-330`). The path is `parameterChangeEx` → `setTrackParameter` → `StateSync::addParameterChange` (`:409-410`).
- For: Galax-z treats `$0E` as the knob channel. `GZ/docs/PROTOCOL.md:18` says "A knob's value does not come this way but as `$0E`", and LinkCheck lists "DIALS: turn a dial" as a required, non-optional item (`GZK/Sources/OPZLink/LinkCheck.swift:9-19`, `:96`).
- Against: "The OP-Z sends no `$0E`. Nothing in the sending side builds a `$0E`" (`OF/research/patterns.md:136-137`; `OF/research/OPEN_QUESTIONS.md:47`).
- Not in dispute: the opening burst on 1.2.45 has **no** `$0E` (**unit**).

Verdict: **unknown, likely yes on change**. Galax-z's later and more specific claim, together with op-free's own app-code reading in `presets.md`, outweighs the blanket "never". The first hardware test must confirm it (§13).

### 4.10 `$10` MIDI settings (reply to `$0F`)

zlib member that inflates to **292 bytes** (`GZK/Sources/OPZModel/MIDISettings.swift:1-19`; `GZ/docs/PROTOCOL.md:70-75`; **unit** 2026-11-22):

| Offset | Size | Field |
|---|---|---|
| 0 | 16 | Per-track MIDI enabled (0 or 1). Galax-z validates each value < 16 |
| 16 | 16 | Per-track channel, 0-15 |
| 32 | 256 | 16 × 16 parameter CC numbers ("1-16 as made"). Row/column order unknown; probably `[track][param]` |
| 288 | 1 | Flags (bits below) |
| 289 | 3 | Padding |

Flag bits:

| Bit | Value | Meaning |
|---|---|---|
| 0 | 1 | Channel 1 goes to the selected track |
| 1 | 2 | MIDI in |
| 2 | 4 | MIDI out |
| 3 | 8 | Clock in |
| 4 | 16 | Clock out |
| 5 | 32 | Alt program change |
| 6 | 64 | Echo |
| 7 | 128 | Program change |

The author's unit had flags `0x97`, with **the kick on channel 16** (`channels[0] = 15`, the same as motion). Map incoming notes by channel with `MIDISettings.track(channel:selected:)`: if several tracks share a channel, the selected track wins, otherwise the first (`MIDISettings.swift:21-25`).

### 4.11 `$12` mixer

18 bytes. Bytes 0-15 are each track's mixer gain, where `255` = full. Bytes 16-17 are unknown (os-code `0x80108644`, `0x80107a08`; `PanelState.swift:44-45`). It is sent whenever it changes (os-code).

### 4.12 `$11`, `$13`, `$14`, `$1B` (and any other ID)

| ID | Size | What is known |
|---|---|---|
| `$11`, `$14` | ? | In the opening burst (**unit**). Meaning unknown |
| `$13` | 4 | "Pattern state" (os-code `0x80108c6c`). op-free says `$13` carries the runtime autosave flag |
| `$1B` | 4 | "Meter state" (os-code `0x80108ec0`) |

Sources: `GZ/docs/PROTOCOL.md:29`, `OF/research/patterns.md:41`.

Galax-z ignores all of them and counts every ID in `seen[]` for diagnostics (`StateSync.swift:66-67`, `:140`). Do the same: count, log a sample, never fail. The fuzz test feeds random payloads for `01 02 03 04 05 06 07 09 0A 0C 0E 12 13 1B` (`GZK/Tests/GalaxzKitTests/FuzzTests.swift:11-27`).

### 4.13 `$70`, `$71`, `$72` (Galax-z OS only; never sent by stock OS)

These are sent only when the session client ID is `0x4242` **and** the OP-Z runs Galax-z OS v10 or later (`GZ/docs/PROTOCOL.md:42-62`).

| ID | Size | Layout |
|---|---|---|
| `$70` | `20 + 4*rings` | `[0]` version, = 1. `[1]` page 0-5. `[2]` track. `[3]` tracks-with-balls mask. `[4]` EUCLID mask. `[5]` b0 MORE, b1 waiting. `[6]` picked ring. `[7]` ring count ≤ 8. `[8..19]` 12 dials 0-255. Then 4 bytes per ring: key, steps, pulses, rotation |
| `$71` | `8 + 6*balls` | Track, ball count ≤ 8, u16 LE turn (65536 = 1 rev), u32 LE EUCLID steps. Then 6 bytes per ball: i8 x, i8 y (/128), i8 vx, i8 vy (/16), note, flash/255 |
| `$72` | `12 + notes` | Track, note count, b0 MORE / b1 waiting, groove step (255 = none), 8 dials, then the notes |

Parsers: `GZK/Sources/OPZModel/Machines.swift:44-74`; RedPage at `GZK/Sources/OPZModel/RedPage.swift:13-20`. Parse defensively, or ignore.

### 4.14 Bank parts `$09` and `$0A`

See §3.

### 4.15 File service `$34` and `$53`

See §8.

---

## 5. Pattern layout (21,392 bytes, little-endian)

Pattern `p` of the bank starts at `p * 21392`. Sources: `GZK/Sources/OPZModel/OPFree/Bank.swift:9-39`, `OF/research/patterns.md:53-85`, `OF/core/src/project.ts:8-37`. Evidence:
- Offsets: notes-repo **unit** plus os-code (app setters).
- Galax-z's reader: checked byte for byte against op-free's reader through `statesync-vector.json` (`StateSyncTests.swift:142-167`).

| Offset | Size | Contents |
|---:|---:|---|
| 0 | 16 × 12 = 192 | Track records (§5.1) |
| 192 | 880 × 8 = 7,040 | Note records (§5.2) |
| 7,232 | 256 × 54 = 13,824 | Step records, track-major (§5.3) |
| 21,056 | 16 × 18 = 288 | Sound: 18 parameter bytes per track (§5.5) |
| 21,344 | 10 × 4 = 40 | Mute groups, 2 bits per track (§5.4) |
| 21,384 | u16 | Tape routing mask (bit = track) |
| 21,386 | u16 | Low byte: master routing mask. **Bit `0x0800` = pattern in use**: the OP-Z plays and lights the pattern only when it is set. Bit `0x1000` seen once, meaning unknown |
| 21,388 | u8 | Active mute group (0-9; Galax-z clamps to 9) |
| 21,389 | 3 | Unknown (0 in all user files) |

### 5.1 Track record (12 B) at `p*21392 + t*12`

| +off | Type | Field | Notes |
|---|---|---|---|
| 0 | u32 | **Active plug ID** (0 = empty) | Key to sound names (§8) |
| 4 | u8 | **Step count** 1-16 | The OS repairs 0 to 16 on load |
| 5 | u8 | "Timing" | 0/3/5/9/16 seen; default 5. Probably the FX/LFO timing note value (inferred) |
| 6 | u8 | **Step length** | Raw 1, 2, 4, 8 seen. The OS repairs 0 and >10 to 1. Galax-z maps 0 and 10 to 1 sixteenth, 9 to 16, otherwise raw (`GZK/Sources/OPZModel/Playhead.swift:12-16`) |
| 7 | u8 | Quantize | |
| 8 | u8 | Byte the 73.4 upgrade remaps | 0 in every user file |
| 9 | u8 | Note length | Default 64 |
| 10 | u8 | Last note played | Runtime value |
| 11 | u8 | Unknown | 0 |

Pattern length: there is **no pattern-level length field**. Each track loops independently over `stepCount × stepLength` sixteenths. The pattern's own sixteenth counter (`$05` byte 16) runs 0-15.

### 5.2 Note records (8 B)

`noteIndex = step*55 + NOTE_OFFSET[track] + slot`, with `slot < NOTES_PER_STEP[track]`. Address: `p*21392 + 192 + noteIndex*8`.

```
NOTES_PER_STEP = [2,2,2,2, 4,4,8,4, 1,1,1,4, 6,6,4,4]        // tracks 0..15
NOTE_OFFSET    = [0,2,4,6, 8,12,16,24, 28,29,30,31, 35,41,47,51]   // sum = 55 slots per step
```

| +off | Type | Field |
|---|---|---|
| 0 | i32 | Duration: 6,200 units = one step. The OS itself stores −256 for some notes ("open") |
| 4 | u8 | MIDI note. **`0xFF` = slot unused** |
| 5 | u8 | Velocity |
| 6 | i8 | Micro timing. Raw = ticks × 8; −96..+88 means −12..+11 of 24 ticks per step |
| 7 | u8 | Age |

Defaults for unused slots: duration 2,560, velocity 100. Drum keys use MIDI notes 53-76.

### 5.3 Step records (54 B) at `p*21392 + 7232 + (track*16 + step)*54`

| +off | Size | Field |
|---|---|---|
| 0 | u16 | Component mask. Bits 0-13: pulse, spark, jump, velocity, ramp_up, ramp_down, random, glide, multiply, sweep, pulse_hold, tonality, trigger_spark, component_spark. Bits 14-15 reserved |
| 2 | 16 | Component values. Indices 0-13 are used. Values 1-10 = keys 1-0; sparks use high-nibble modes |
| 18 | 18 | Parameter-lock values, in `params` order |
| 36 | 18 | Lock enables. `FF` = on; Galax-z tests `!= 0` |

### 5.4 Mutes

Group `g` = `byte[21388]`. Field = `(byte[21344 + g*4 + (t>>2)] >> ((t%4)*2)) & 3`:
- `2` = **muted**: notes not played. Galax-z tests the upper bit, so 3 also counts as muted.
- `1` = **audio mute**: notes go on, sound off.

Mute state changes arrive as `$02` type-0 writes into this region (os-code `0x80108528`, `0x80108644`, `0x8010d0c6`; `Bank.swift:162-179`; `LiveEditTests.swift:42-53`).

### 5.5 Sound block (18 B per track) at `p*21392 + 21056 + 18*t`

| Idx | Name | Galax-z label | MIDI CC (in) |
|---|---|---|---|
| 0 | p1 | P1 (engine-specific) | 1 |
| 1 | p2 | P2 | 2 |
| 2 | attack | ATTACK | 5 |
| 3 | decay | DECAY | 6 |
| 4 | sustain | SUSTAIN | 7 |
| 5 | release | RELEASE | 8 |
| 6 | fx1 | FX 1 (send) | 13 |
| 7 | fx2 | FX 2 (send) | 14 |
| 8 | filter | FILTER | 3 |
| 9 | resonance | RESO | 4 |
| 10 | pan | PAN | 15 |
| 11 | level | LEVEL | 16 |
| 12 | portamento | GLIDE | 17 |
| 13 | lfo_depth | DEPTH | 9 |
| 14 | lfo_speed | RATE | 10 |
| 15 | lfo_value (target) | DEST | 11 |
| 16 | lfo_shape | SHAPE | 12 |
| 17 | note_style | STYLE | 18 |

Sources:
- Names and order: `Bank.swift:22-24` and `GZK/Sources/OPZStage/Palette.swift:52-53`.
- CC numbers: `GZK/Sources/OPZModel/Control.swift:17-18` and `OF/research/manual-notes.md:96-100`, `:289-291`.

The values are bytes 0-255. The manual shows 0-127. Neutral defaults in the fake: `[128,128,0,64,255,64,0,0,255,0,128,200,0,0,128,0,0,0]` (`OF/core/src/fake.ts:55`).

### 5.6 Useful predicates

| Predicate | Definition | Source |
|---|---|---|
| `patternInUse(p)` | `u16(21386) & 0x0800` | `Bank.swift:181-185` |
| `patternHasNotes(p)` | Any of the 880 note bytes `!= 0xFF` | `Bank.swift:187-192` |
| `brief(p,t,s)` | Notes count, max velocity, low and high note, has components, has locks. Allocation-free | `Bank.swift:137-153` |

---

## 6. Encoder values and names (4 dials × 4 pages)

### 6.1 Page to parameter mapping

Encoder order is green, blue, yellow, red = index 0-3. The page comes from `$06` byte 0 bits 6-7.

Sources: `GZK/Sources/OPZStage/Palette.swift:36-51`, after TE's manual p.21, which `OF/research/manual-notes.md:72-90` reproduces. Evidence: impl plus the manual.

| Track(s) | Page 0 (white) | Page 1 (green) | Page 2 (purple) | Page 3 (yellow) |
|---|---|---|---|---|
| 0-3 drums | SOUND `[0,1,8,9]`. With a sample pack, P1/P2 are labelled PITCH/REVERSE | ENVELOPE `[2,3,4,5]` | LFO `[13,14,15,16]` | SEND `[6,7,10,11]` |
| 4, 5, 7, 8, 9, 12-15 | SOUND `[0,1,8,9]` | ENVELOPE | LFO | SEND |
| 6 arp | SOUND | ENVELOPE | **ARP** `[13,14,15,16]` labelled SPEED/PATTERN/STYLE/RANGE (blue) | SEND |
| 10 tape | SOUND `[0,1,8,9]` labelled SPEED/FINE | SEND `[6,7,10,11]` | — | — |
| 11 master | SOUND `[0,1,8,9]` labelled CHORUS/DRIVE | — | — | — |

Galax-z clamps the page to the track's page count: `min(page & 3, pages.count - 1)` (`GZK/Sources/OPZStage/Pages.swift:118`, `GZK/Sources/OPZStage/Grip.swift:95-100`).

Uncertainties:
- FX tracks 8 and 9: the manual chart shows one page, but other manual text says they have LFO and send pages (`OF/research/manual-notes.md:86-90`). Galax-z gives them all 4 (impl).
- Selecting another track resets the page to 0 unless `disable_param_page_reset` is set (manual p.73). `$06` reports the page either way.

### 6.2 Dial values

Galax-z's value for dial `i` is `bank[pattern].sound[track][page.params[i]]`. It is shown 0-255, and pan as L/R (`GZK/Sources/OPZStage/Stage.swift:104-107`, `Pages.swift:150-154`). The sound block stays current through three paths:

1. The bank at session start, and after every refetch (**unit**).
2. Incoming `$0E` writes (§4.9; status disputed).
3. Any `$02` type-0 write that touches offsets 21,056-21,343. Whether knob turns produce these is unknown; Galax-z says they do not.

**Fallback channel: parameter CC out** (**unit**, listen-only, `OF/research/OPEN_QUESTIONS.md:40`):
- With MIDI out on, each tick the OP-Z sends a CC for every parameter whose 7-bit value changed.
- That covers 16 of the 18 parameters, all except portamento and note style. The LFO and smoothing are not reflected.
- The CC goes on the track's channel, CC 1-16 "in dial-page order".
- On the unit: lead on channel 6, CC 1-16; kick channel 1; FX1 channel 9.

Ordering: the 16 CCs follow the manual's incoming order, P1, P2, filter, reso, A, D, S, R, LFO ×4, FX1, FX2, pan, level. That suggests `CC n` → page `(n-1)/4`, encoder `(n-1)%4`. The per-track CC numbers are configurable in `$10` bytes 32-287.

Factory defaults are unknown. Code reference: `OF/research/param-paths.md:153-160`.

Use CC out as a 7-bit cross-check if `$0E` does not arrive.

Parameter locks: a step lock overrides the sound value while that step plays (`step.locks`, §5.3). Parameter locks "go out while playing" as CCs (**unit**, `OF/research/OPEN_QUESTIONS.md:40`).

### 6.3 Dial names

| Parameter | Name source |
|---|---|
| P1/P2, community engine | `EngineCatalogue.byPlug[plug].p1/p2.name` from `GZK/Sources/OPZModel/Resources/OPFree/engines.json` (op-free engines; `GZK/Sources/OPZModel/Sounds.swift:21-30`, `:79-80`) |
| P1/P2, TE engine | Shown as "P1"/"P2". **Upstream has no TE P1/P2 name table.** The manual has some, e.g. drums: pitch/reverse; `crush`, `delay`, `dist`, `rymd`: amount/cutoff; `reverb`: decay/tone (`OF/research/manual-notes.md:91-94`). Build a table per engine path (§13) |
| All other parameters | Fixed labels (`Palette.paramNames`) |

### 6.4 SCREEN + dial

While SCREEN is held, the four dials do not change the sound. Each click goes out as **CC 105 (green), 106, 107 or 108 on MIDI channel 16**: value `1` for one direction, `127` for the other. Sources: os-code `0x8010a360`, `0x8011e516`, `0x800422d0`; `GZ/docs/PROTOCOL.md:63-68`.

TE's app used this to turn its own pages. Galax-z's handler is at `GZ/App/Live.swift:183`: zero-based channel 15, CC 105-108. Galax-z OS v14 changes the blue dial (it turns the OP-Z's own pages), but stock 1.2.45 sends all four. A companion can use these as **UI input without writing anything**.

---

## 7. Playhead counting (`GZK/Sources/OPZModel/Playhead.swift`)

The model is the OS's own counter (os-code `0x8010a5a4`, tick `0x801106e6`, `GZ/docs/PROTOCOL.md:35-38`). The OS ticks 24 times per sixteenth; MIDI clock gives 6 per sixteenth. The test `thePlayheadCountsAsTheOSDoes` (`GZK/Tests/GalaxzKitTests/StageTests.swift:328-363`) checks it against a reference model over random step counts, step lengths and tempos, with and without clock.

### 7.1 State

```
playing; steps[16] (current step per track); step (pattern sixteenth 0..15); begun[16] (step-start counters)
from[16]  = last $05 bytes (step<<4 | sub);  fromStep = $05[16] & 15;  since = time of last anchor
ticks     = MIDI clock ticks since anchor;  lastTick = time of last clock tick
pace      = tempo the count runs at (BPM);  lateness[≤6] = recent $05 lateness samples
Track{count = clamp(stepCount,1,16), length = stepLength∈{0,10}→1, 9→16, else raw}
clockLost = 0.6 s;  quickest = 0.012 s;  sixteenth = 15 / max(1,pace) seconds
```

The track parameters come from the bank's track records for the active pattern: `Playhead.Track(record:)` (`Playhead.swift:13-16`).

### 7.2 Events

- **`play(on, now)`**, from `$03` bit 4 or MIDI `FA`/`FB`/`FC`. It is ignored if the state is unchanged.
  - Set `playing`.
  - Clear `lateness`.
  - If on: `told(all zeros, step 0, now)` (`:40-45`).
- **`told(pos, s, now)`**, from `$05`, needs `pos.count == 16`.
  - Set `from = pos`, `fromStep = s & 15`, `since = now`, `ticks = 0`.
  - For each track: `steps[t] = pos[t] >> 4`, `on[t] = 0`, `begun[t] += 1`.
  - Set `step = fromStep` (`:93-101`).
- **`tick(now)`**, on each MIDI clock `F8`: `lastTick = now`, `ticks += 1` (`:104-107`).
- **`heardPosition(pos, s, now)`**: the `$05` handler in the stage, `GZK/Sources/OPZStage/Stage.swift:113-114`, implemented at `Playhead.swift:53-66`.
  - If not playing, or `pace == 0`, or a clock is active: `told(...)`.
  - Otherwise compute `ahead = (now - since)/sixteenth + (fromStep - (s&15))`, wrapped to (−8, 8] by subtracting `round(ahead/16)*16`.
  - If `ahead <= -0.5` or `ahead >= min(0.75, 0.09/sixteenth)`, the count is off. Clear `lateness` and `told(pos, s, now)`.
  - Otherwise the `$05` is consistent but late. Append `ahead*sixteenth` to `lateness`, keeping 6. Then pick the correction `back`:
    - If `ahead < 0`: `back = ahead*sixteenth`. The count was late, so correct at once.
    - Else if there are 6 samples and `min > 0.012`: `back = (min - 0.012) * 0.5`, and subtract `back` from every sample.
    - Else `back = 0`.
  - Then `told(pos, s, now - ahead*sixteenth + back)`. If `back < 0`, clear `lateness`.
- **`hurry(early)`**: one of the OP-Z's own notes arrived `early` seconds before the count's step. Only if `0 < early < 0.5*sixteenth`: `since -= early`, and add `early` to every `lateness` sample (`:72-76`).
- **`advance(now, tempo, tracks) -> changed`**: call it every frame (`:110-130`).
  1. Return false if not playing or `tracks.count != 16`. Clamp `tempo` to 1..999.
  2. If `tempo != pace`: when `pace > 0` and `0 < now - since < 1e5`, rescale `since = now - (now - since) * pace / tempo` so the count continues from here at the new tempo. Then set `pace = tempo`.
  3. Elapsed sixteenths `n`:
     - If a clock is active (`now - lastTick < 0.6`): `n = ticks / 6`.
     - Otherwise `n = max(0, Int(min(1e6, (now - since) * tempo / 15)))`.
  4. For each track `t`, with `L = max(1, length)` and `C = max(1, count)`:
     - `inner = (from[t] & 15) + n`
     - `s = ((from[t] >> 4) + inner / L) % C`
     - If `inner / L != on[t]`: set `on[t] = inner / L`, `begun[t] += 1`, changed. A 1-step track still "begins" each step.
     - If `s != steps[t]`: set `steps[t] = s`, changed.
  5. `step = (fromStep + n) % 16`. If it changed, changed.
- **`place(now)`** gives the fractional pattern position, `fromStep + ticks/6` or `fromStep + (now - since)/sixteenth` (`:79-83`). **`untilNext(now)`** gives the time to the next sixteenth (`:86-90`).

Tempo source: `$0C` u16 at 516. Galax-z defaults to 120 when it is unknown (`GZK/Sources/OPZStage/Stage.swift:162`). **No MIDI clock reaches the app in practice** (**unit**, `GZ/docs/STATUS.md:40`, `GZ/docs/KNOWN-ISSUES.md:26`), so the tempo path is the one that runs.

Reference implementation for the OS counter (test model, `StageTests.swift:328-338`):

```
on each sixteenth: step = (step+1)%16;
  per track: sub = pos&15, s = pos>>4;
             pos = sub < length-1 ? (s<<4 | sub+1) : ((s+1)%count)<<4
```

---

## 8. Engine and instrument identity

### 8.1 Where names come from

The track record +0 (u32) is the **active plug ID** of that track in that pattern. Galax-z names it (`GZK/Sources/OPZModel/Sounds.swift:82-106`), checking in order:

1. Plug `0`: no sound.
2. Plug in the op-free community catalogue (`engines.json`, by `plug`): `label.uppercased()`, with P1/P2 knob names. Origin `community`.
3. Plug in `settings/plugs.json`:
   - `samples` not empty: split the base name of the samples path at case changes, e.g. `"samplepacks/AlainKicks.aif"` → `"ALAIN KICKS"`. Origin `samples`.
   - Otherwise the base name of the `engine` path, uppercased, or `"BUILT-IN"` if empty. Origin `teenageEngineering`.
4. Otherwise `"PLUG <id>"`.

The slot key (1-10) on the track comes from `settings/slotConfiguration.json`: `tracks[].index`, `packs[]{id, slot}` (`Sounds.swift:34-66`).

File formats, from fixtures (`GZK/Tests/GalaxzKitTests/Fixtures/file-session.json` and the `OF/core/test-vectors/watch.json` `files_before` field):

```json
plugs.json: {"engines":[{"memoryslot":27,"path":"engines/analoga.engine","version":2},...],
             "plugs":[{"engine":"engines/analoga.engine","flags":20,"id":10,"samples":"","version":25},...]}
slotConfiguration.json: {"tracks":[{"index":0,"packs":[{"id":121,"slot":1},...]},...]}
```

### 8.2 File service (read path)

Sources: `GZK/Sources/OPZLink/OPFree/FileClient.swift`; `OF/core/src/session.ts:105-235`; `OF/core/src/fileprotocol.ts:8-33`. op-free proved this on a unit over USB. Galax-z runs it on units. Over BLE it is impl.

```
(prerequisite: a StateSync $00 hello must be flowing. The fake answers nothing before a hello: OF/core/src/fake.ts:6)
host $51 advertise (repeat every 1.5 s until answered; give up after 12 s)   -> OP-Z $34
host $52 sync-active=0 (keep-alive, every 1.0 s while the session is open)
host $35 request(fileId, fromPart)                                          -> OP-Z $53 parts, auto-streaming
  a stream pause > 0.3 s after progress, or 2.5 s with nothing: re-request from the first missing part (3 tries)
host $52 sync-active=0, then $55 close
```

| ID | Dir | Payload (LE) | Evidence |
|---|---|---|---|
| `$51` | host → OP-Z | `u16 serverId` (`0x4242`): `F0 00 20 76 01 51 00 42 42 F7` | unit (op-free) |
| `$34` | OP-Z → host | `u16 clientId` (assigned by the OP-Z, e.g. 21899), `u32 stateCrc` (≥ 6 B). The fake computes the CRC as `crc32(plugs.json ‖ slotConfiguration.json)` (`OF/core/src/fake.ts:348-350`) | unit |
| `$52` | host → OP-Z | `u16 serverId`, `u8 syncActive`. **Always 0 for read-only**: `F0 00 20 76 01 52 00 42 42 00 F7` | unit |
| `$35` | host → OP-Z | `u16 serverId`, `u32 fileId`, `u16 fromPart` (8 B). Plugs.json from part 0: `F0 00 20 76 01 35 00 42 42 01 00 00 00 00 00 00 F7` | unit |
| `$53` | OP-Z → host | `u16 clientId` (match the `$34` value), `u32 fileId`, `u16 part`, `u8 isLast`, then a **zlib member** inflating to ≤ 200 B of file data | unit |
| `$55` | host → OP-Z | `u16 serverId` | unit |

File IDs (`OF/core/src/fileprotocol.ts:9-33`):

| ID | File | Evidence |
|---|---|---|
| 0 | `settings/slotConfiguration.json` | unit |
| 1 | `settings/plugs.json` | unit |
| 2 | `syncjob.json` | Push path only. Never request it |
| 3-12 | Projects 1-10, the **last saved file** | **unit**, `OF/research/patterns.md:21`, `:253-254`; ~1,715 parts each |
| other | `crc32(lowercase(path))` | Only 0, 1 and 3-12 are known to be served |

Read-only safety:
- `$51`, `$52 <0>`, `$35` and `$55` read only. op-free and Galax-z both use them for backups (`GZ/App/Live.swift:303-337`).
- The danger is `$52` with `1`, and serving `$53`.
- If the OP-Z itself sends `$35` (a stale sync job, Q-89, `OF/research/OPEN_QUESTIONS.md:62`), a read-only client **must ignore** it.
- Re-opening a file session after `$55` takes ~6.5 s (**unit**, Q-86, `OF/research/OPEN_QUESTIONS.md:59`).

Order used by Galax-z: bank first, then files ("one transfer at a time on a slow link", `GZ/App/Live.swift:544-548`, `GZK/Sources/galaxz-probe/main.swift:45-48`).

Over BLE, `plugs.json` is a few KB to tens of KB, so 20-100 parts. Feasible, but run it after the bank. Cache it by `$34.stateCrc`: when the CRC is unchanged, keep the cached names.

---

## 9. MIDI-level events used

| Event | Use | Source |
|---|---|---|
| Note on/off, any channel | Map channel to track with `$10` (§4.10). Used for hit animation and to correct the playhead (`hurry`). Note-on with velocity 0 counts as note-off | `GZ/App/Live.swift:174-191`, `GZK/Sources/OPZLink/MIDITransport.swift:249-251` |
| `F8` clock | `Playhead.tick` (6 per sixteenth). Not received in practice | `MIDITransport.swift:248`; **unit** none received |
| `FA`/`FB` start/continue, `FC` stop | `play(true/false)`, a stand-in when `$03` is missing | `MIDITransport.swift:246-247`; `GZ/docs/PROTOCOL.md:40` |
| CC 105-108, channel 16 | SCREEN + dial clicks (§6.4) | `GZ/App/Live.swift:183` |
| CC 1-16 on the track channel | Parameter CC out (§6.2) | `OF/research/OPEN_QUESTIONS.md:40` (**unit**) |
| Short note on a track select | "Selecting a track does send a short note on its channel" | same (**unit**) |
| CC 123 on all 16 channels on stop | All notes off | same (**unit**) |
| Track 13 (module) and 14 (lights) notes/CCs | Galax-z visuals only | `GZ/App/Live.swift:177-188` |
| Notes 24-87 with velocity 1-16 | Galax-z OS load-meter report ("GZL1"). Not stock | `GZK/Sources/OPZModel/LoadReport.swift` |

MIDI out must be on (flags bit 2) for notes and CCs to arrive. It was on for the author's unit.

---

## 10. BLE specifics

### 10.1 Does StateSync work over BLE MIDI?

**Yes (unit).** Evidence:
- "They arrive as read [unit, 2026-11-22, over Bluetooth]" for `$03`, `$05`, `$06` and `$12` (`GZ/docs/PROTOCOL.md:40`).
- "Screen over USB and Bluetooth: Unit: panel, playhead, edits ... arrive as read" (`GZ/docs/STATUS.md:40`).
- Android over Bluetooth, unit: "the project read" (`GZ/docs/STATUS.md:58`), so the bank download works over BLE.
- op-free states the file session works over USB or BLE MIDI (`OF/core/src/session.ts:2`). Its BLE proof is not in this clone.

**Caveat:** every upstream used an OS BLE-MIDI stack (CoreMIDI, Android MidiManager, WinRT). None parses raw BLE-MIDI packets, so the packet handling in §10.3 comes from the spec.

### 10.2 GATT, discovery, pairing

| Item | Value | Evidence |
|---|---|---|
| MIDI service UUID | `03B80E5A-EDE8-4B33-A751-6CE34EC4C700` | spec. `GZK/Sources/OPZLink/BluetoothLink.swift:21`, `GZ/Android/app/src/main/java/org/galaxz/app/MidiLink.kt:324` |
| MIDI I/O characteristic | `7772E5DB-3868-4112-A1A9-F2669D106BF3` (read, write-without-response, notify) | spec. `BluetoothLink.swift:22` |
| Discovery | Scan with a filter on the MIDI service UUID, then match the name case-insensitively against `"op-z"`. Android first normalises en-dash `–` and non-breaking hyphen `‑` to `-` | impl. `BluetoothLink.swift:58`, `:62`, `:93-98`; `MidiLink.kt:276-280`, `:292` |
| Advertised name | Contains "OP-Z". Windows names the ports "OP-Z (Bluetooth MIDI IN)". The exact string and suffix are unknown | impl. `GZ/Windows/Sources/GalaxzWindows/BluetoothMIDI.swift:202-214` |
| An already-connected OP-Z | **No longer advertises.** Galax-z checks `retrieveConnectedPeripherals` first | impl. `BluetoothLink.swift:54-57` |
| Connections | "A Bluetooth OP-Z takes one link". A second central cannot connect while one holds it. "Over Bluetooth the OP-Z seems to take one link" | impl / user report. `GZ/App/Live.swift:364-365`, `GZ/docs/SAFETY.md:32` |
| Pairing | iOS connects "with no pairing screen" (CoreBluetooth, then `MIDIBluetoothDriverActivateAllConnections`). Windows pairs with `ConfirmOnly \| DisplayPin \| ConfirmPinMatch` and auto-accepts: "nothing to show or type on an OP-Z". Android uses `openBluetoothDevice` without an explicit bond. So Just Works at most, no passkey | impl. `BluetoothLink.swift:5-7`, `:123`; `GZ/Windows/Sources/CGalaxzBluetooth/bluetooth.cpp:130-144`; `MidiLink.kt:308-319` |
| Encryption/bonding required for the characteristic? | **Unknown.** Implement: on ATT "Insufficient Authentication/Encryption", start Just Works pairing and bond | unknown |
| Bond keys required on reconnect? | "The first Bluetooth pairing can need Apple's list by hand. Afterwards it links by itself" | `GZ/docs/KNOWN-ISSUES.md:25` |
| MTU / connection interval | **Unknown** for the OP-Z (nRF52832, `OF/research/OPZ_FIRMWARE_MAP.md:38`). Request MTU 247; the nRF52832 can support it | unknown |

### 10.3 BLE-MIDI packet format (spec, BLE-MIDI 1.0; not in upstream)

```
packet := header (timestamp msg)+
header     = 0b10hhhhhh             (bit7=1, bit6=0, h = timestamp bits 12..7)
timestamp  = 0b1lllllll             (bit7=1, l = timestamp bits 6..0; 13-bit ms counter, wraps at 8192)
msg        = MIDI status + data; running status allowed (a timestamp byte before a data byte means "same status");
             system real-time (F8..FF) may be inserted anywhere, each preceded by its own timestamp byte.
SysEx      : ts F0 d d d ...            (fills the packet)
continuation packet: header d d d ...  (NO timestamp after the header: data bytes, < 0x80)
end        : ... d ts F7               (F7 is preceded by a timestamp byte)
max packet = ATT_MTU - 3               (20 bytes at the default MTU 23)
```

Receiver algorithm:
- Track an `inSysEx` flag across packets.
- In SysEx, a byte with bit 7 set is a timestamp (`0x80-0xFF`, except as below). If the next byte is `F7`, end the SysEx. If it is `F8-FF`, it is a real-time message: dispatch it and stay in SysEx. Any other status means the previous SysEx was truncated: drop it.
- Data bytes (`< 0x80`) are appended to the SysEx.
- Outside SysEx, standard parsing with timestamps.

Packet loss is not signalled, so a lost notification shows up as a malformed SysEx frame or a failed inflate. §3.6 recovers from both. op-free's byte-stream parser (`OF/core/src/sysex.ts:89-116`) and Galax-z's `MIDIBytes` (`GZ/Android/core/Sources/GalaxzAndroid/MIDIBytes.swift:14-43`) show the post-BLE MIDI 1.0 stream semantics: real-time inside SysEx is allowed and a new `F0` restarts.

**Outgoing frames fit in one 20-byte packet:**
- Hello: 11 + 3 = 14 B.
- `$0B`: 17 + 3 = **20 B exactly**.
- `$08`: 15 B.
- `$0F`: 10 B.

Example `$0B` packet: `80 80 F0 00 20 76 01 0B 00 09 00 00 00 00 00 00 00 00 80 F7` (timestamp 0). Send with write-without-response. Incoming bank parts (218 B) span ~12 notifications at MTU 23, or one at MTU ≥ 225.

### 10.4 USB note, for reference only

Over USB the OP-Z exposes two MIDI input ports, and only one carries the session. Galax-z tries each in turn (`MidiLink.kt:114-118`, `:152-167`). This is not relevant to BLE.

---

## 11. Multiple clients, reconnection, resync

- **One replica at a time.** "TE's app, or a second Galax-z, breaks the session of the first" (`GZ/docs/KNOWN-ISSUES.md:24`; `GZ/docs/ARCHITECTURE.md:31`; os-code: the master keeps one client, `OF/research/patterns.md:115-116`). The companion's hellos will break the phone app's StateSync, and the reverse. Tell the user to close TE's app. Over BLE, the single link already excludes a second BLE central (§10.2), but a USB client could still compete.
- **Link loss.** Call `reset()` (`StateSync.swift:213-232`): drop the transfer, pending edits, panel, MIDI settings and machines. Keep the last bank for display, but treat it as stale.
- **Reconnect within the OP-Z's session lifetime (~5-6.5 s).** The next hello gets `$01` but **no burst**. After 1.5 s with no bank, send `$08` (test: `afterASessionIsLostTheProjectIsReadAgain`, `LiveEditTests.swift:145-153`). op-free instead waits for expiry, 6.5 s, and says hello again (`OF/core/src/session.ts:512-521`). Galax-z's `$08` is faster.
- **Reconnect after expiry.** Normal burst.
- **Resync triggers while live:**
  - `$02` gap or unparseable record, or type ∉ {0, 5}.
  - `$02` for another project.
  - `$07` with another project.
  - A malformed part, or a stalled transfer.
- **Re-ask `$0F`** every ~20 s, and after reconnect.
- **The file service** is a separate session. If the link drops mid-pull, restart the pull after reconnect. Expect the ~6.5 s re-open delay.

---

## 12. Protocol coverage table

| Feature | Upstream support | Evidence | Notes |
|---|---|---|---|
| SysEx frame and pack7 | GZ + OF | unit | §1 |
| Hello / `$01` session | GZ + OF | unit | clientId `0x4242`, proto 6 |
| Opening burst | GZ + OF | unit | `$11 $14 $03 $04 $07 $0C $09` |
| Bank download + `$0B` acks | GZ + OF | unit (USB and BLE) | 178-byte chunks, zlib, 342,272 B |
| `$08` re-request | GZ + OF | os-code (app) | Payload ignored |
| Pattern decode (notes, steps, sound, mutes, in-use) | GZ + OF | unit + os-code | §5 |
| `$02` live edits, types 0/5 applied | GZ | unit (312 edits) | Others refetch |
| `$03` track, play, octave | GZ | unit + os-code | |
| `$05` positions | GZ | unit + os-code | Once per pattern loop |
| `$06` page, keys, held step, recording | GZ | unit + os-code | 2-bit page |
| `$07` active pattern/project | GZ + OF | os-code (app) | When sent outside the burst: unknown |
| `$0C` global (tempo, swing) | GZ | unit (burst) | Updates on change: unknown |
| `$0E` sound from the OP-Z | GZ | **conflicting** | §4.9 |
| `$0F`/`$10` MIDI settings | GZ | unit | 292 B. CC table order unknown |
| `$12` mixer | GZ | os-code (+ unit presence) | 2 trailing bytes unknown |
| `$04`, `$11`, `$13`, `$14`, `$1B` | none | os-code names only | Ignore |
| `$70`-`$72` | GZ | unit, **Galax-z OS only** | Never on stock |
| Playhead counter | GZ | os-code + tests | §7 |
| Sound names (`plugs.json`, slots) | GZ + OF | unit (USB) / impl (BLE) | File service ids 0/1 |
| P1/P2 names, community engines | GZ (`engines.json`) | impl | |
| P1/P2 names, TE engines | none | unknown | Needs a table |
| Parameter CC out | OF research | unit (listen-only) | Fallback for dials |
| SCREEN + dial CC 105-108 ch16 | GZ | os-code | Read-only UI input |
| MIDI clock | GZ handles | unit: **not received** | Use tempo |
| Raw BLE-MIDI parsing | none | spec | Must be written |
| BLE pairing/encryption | GZ via OS stacks | impl | Just Works at most |
| Multi-client | GZ + OF warn | os-code + unit | One replica |

### Fixtures available for tests

| Path | Format | How to use |
|---|---|---|
| `GZK/Tests/GalaxzKitTests/Fixtures/statesync-vector.json` | `{source, address, transcript:[{from:"host"/"opz", hex}], reads:{tempo, patternInUse, patternHasNotes, tracks[16]:{record, sound[18], muted, steps[16]:{notes[], mask, components{}, locks{}}}}}` | Replay the `opz` frames into the client. Each host frame the client sends must equal the next `host` frame: hello, then one `$0B` per part, 0 to 24 (§3; `StateSyncTests.swift:26-44`). Then compare decoded pattern 0 with `reads`. Fake bank: 26 parts, 4,457 B compressed, header `78 01`. Global block tempo 97, swing 127 |
| `GZK/Tests/GalaxzKitTests/Fixtures/file-session.json` | `{source, transcript:[{from, hex}], plugs (string), slots (string)}` | File-service pull of ids 1 then 0: `$51`, `$52`, `$35` ×2, `$52`, `$55`. Reassemble the `$53` parts and compare with `plugs` and `slots` |
| `GZK/Sources/OPZLink/Resources/OPFree/demo-session.json` | `{source, frames:[hex] (OP-Z side of a StateSync opening), files:[hex] ($34 + $53 parts)}` | A "demo OP-Z": answer hello with `$01` + burst, each `$0B` with the next part, `$08` with part 0 (`GZK/Sources/OPZLink/DemoOPZ.swift:49-79`). Tempo 124; kick notes 53 |
| `GZK/Sources/OPZModel/Resources/OPFree/engines.json` | `{engines:[{dir,label,kind,plug,summary,p1:{name,help},p2,presets[]}]}` | Plug ID to community engine name and P1/P2 names |
| `GZK/Tests/GalaxzKitTests/LiveEditTests.swift:14-53` | Inline hex | **Real unit** `$02` payloads with the expected bank effects. Port them as C++ test vectors |
| `GZK/Tests/GalaxzKitTests/StageTests.swift:328-385` | Code | Playhead reference model and expectations |
| `OF/core/test-vectors/project.json` | `{sha256, size: 342848, default_pattern_sha256, default_global_sha256, reads, euclid, problems}` | Project-file and pattern decode cross-check. A file is `u32 73` + 568 global + bank + `u32 7` |
| `OF/core/test-vectors/deflate.json` | `{zlib, cases:[[inputHex, zlibHex]]}` | Inflate conformance for the zlib port |
| `OF/core/test-vectors/watch.json`, `session-pull.json` (and other flows) | `{device:{client_id, files_before, state_before…}, inputs, result, logs, events:[{send}/{recv, timeout, repeat}]}` | Recorded against op-free's Python **fake**, not a unit. Gives exact host frames for hello, ack and file pulls. `watch` is the read-only flow |
| `OF/core/test-vectors/traces/demo-first-run.json` | Trace frames | The fake's, per `OF/core/test/traces.test.ts:1-6` |

All fixtures are generated from op-free's **fake** OP-Z (`GZ/Tools/fixtures/make-fixtures.mjs:6-16`). The only real-unit bytes are the inline `LiveEditTests` payloads and the `$01` and `$07` shapes. Licence: MIT (OP-FREE and Galax-z, `GZ/REUSE.toml:15-21`). Keep the attribution when copying fixtures into this repo.

Recommended C++ test approach:
- Load the JSON hex.
- Feed the frames through the BLE-MIDI encoder, then the decoder with random packet splits at MTU 23 and 247, to test §10.3 reassembly.
- Then feed them into the replica, and assert the exact host frames and the decoded fields.

---

## 13. Uncertainties and open questions

1. **Does stock 1.2.45 send `$0E` when a dial turns?** The sources conflict (§4.9). The first hardware check should turn a dial and log the SysEx IDs. If no `$0E` arrives, check `$02` writes to 21,056-21,343, then parameter CC out.
2. **When `$07` and `$0C` are sent outside the burst** (pattern change, chain advance, tempo edit). How fractional tempo is stored at global offset 516.
3. **Meaning of `$04`, `$11`, `$13`, `$14`, `$1B`**, and of `$06` byte 0 bits 0-5, `$03` byte 1 bits 5-7, `$12` bytes 16-17, `$07` bytes 16 and 18 and the live-chain terminator.
4. **Order of `$10`'s 16 × 16 CC table**, and the factory defaults for CC out and channels.
5. **TE engine P1/P2 names**: no table upstream. Build one keyed by `plugs.json` engine path (manual p.21-45 via `OF/research/manual-notes.md`).
6. **BLE: whether the characteristic requires encryption/bonding**; the exact advertised name; the MTU and connection interval the OP-Z accepts; real bank download time over BLE; whether MIDI clock and CC out are forwarded over BLE as over USB.
7. **Compressed bank size distribution** on real dense projects (BLE latency budget). Only "18 parts" is known.
8. **Session expiry**: 5.0 s (fake) vs 6.25-6.5 s (notes repo).
9. **`$01` payload semantics** on a unit. `95F5` is the fake's constant.
10. **FX tracks' page count** (manual chart shows 1; Galax-z assumes 4) and `disable_param_page_reset`.
11. **Step-length codes 3, 5, 6, 7** and the manual's "0 = trig driven" (`OF/research/patterns.md:68-69`). Galax-z uses them raw.
12. **`$02` per-message size bound** and whether one message can carry many records (buffer sizing).
13. **Track record `+5`, `+8`, `+11`, note duration −256, global 518-560, master bit `0x1000`** (op-free Q-40, Q-90).
14. **Whether a hello from the companion while TE's app is connected over USB is benign** for TE's app beyond breaking its session (no data change is expected: `$00`, `$0B` and `$08` move only cursors).
15. **op-free's own BLE proof** (`device-tests.md`, `opz-as-controller.md`) is referenced but **not present** in this clone.
