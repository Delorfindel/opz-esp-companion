# The virtual OP-Z

`sim/virtual/` is an in-process C++17 model of a stock OP-Z as a StateSync master. It speaks the real SysEx bytes, runs
on a virtual clock with seeded randomness, has no global state (any number of instances run in parallel threads) and
is the test double behind every integration test and the desktop simulator.

Research and citations: [research/virtual-opz.md](research/virtual-opz.md) (what OP-FREE's `FakeOpz`, Galax-z's
`DemoOPZ` and `galaxz-fakeopz` do) and [research/protocol.md](research/protocol.md) (byte layouts).

## Parts

| File (`sim/virtual/`) | What |
|---|---|
| `codec.{h,cpp}` | Own pack7 / SysEx framing / Adler-32 / zlib compressor, seeded `Rng`. Deliberately not shared with `core/` so one bug cannot hide behind the same bug in the double. |
| `layout.h` | Own copy of the pattern / global byte offsets. |
| `demo_bank.{h,cpp}` | Synthetic project (16 patterns) + global block + MIDI settings from a seed. |
| `fixture_bank.{h,cpp}` | Loads the recorded Galax-z demo bank (`tests/fixtures/demo-session.hex`) using the engine's inflater. |
| `virtual_opz.{h,cpp}` | `VirtualOpz`: session, bank transfer, panel, playhead, edits. |
| `link.{h,cpp}` | `VirtualLink`: plain MIDI or BLE-MIDI transport with fault injection and link up/down. |
| `rig.{h,cpp}` | `Rig`: device + link + `opz::Companion` + its storage, stepped by `advanceTo(t)`. |
| `scenario.{h,cpp}` | The `.scn` DSL parser and runner (`tests/scenarios/`). |
| `platform/desktop/common/session.*` | `Session` = `Rig` + `ui::Ui` + framebuffer (used by `opz_sim` and the tests). |

## Protocol behaviour

Evidence labels: **unit** = bytes seen from a real OP-Z (2026-11-21/22 in the upstream notes); **code** = layout read in the
OS disassembly by upstream, arrival confirmed on a unit but no captured bytes; **fake** = what OP-FREE's fake does (a model,
not a capture); **assumption** = nobody knows, chosen to be plausible, and flagged here so a hardware capture can replace it.

| Behaviour | Evidence | Notes |
|---|---|---|
| `$01` answers every `$00`, payload `95 F5` + the host's client id | fake (token), unit (presence) | `fake.ts:405` |
| First hello of a session: `$11 $14 $03 $04 $07 $0C` + bank part 0 | unit (the ids and order on 1.2.45), assumption (`$11 $14 $04` content: 4 zero bytes) | `VirtualConfig::unitBurst=false` gives the shorter FakeOpz burst `$07 $0C part0` |
| `$07` = 20 B: `[0]` pattern, `[16]`=1, `[17]` address, `[18]`=0, `[19]` project | fake (layout), code (byte 17) | |
| `$0C` = zlib of the 568-byte global block (tempo u16 LE at 516) | unit (presence), fake (content) | |
| Bank: `$09`/`$0A`, header `u16 address, u16 transfer, u16 index`, exactly 178 data bytes per non-final part | unit | |
| Part n+1 only after `$0B` with `u16le@4 == transfer` and `u16le@6 == n`; anything else ignored; no timeout | fake, code | a lost ack stalls forever |
| `$08` (live session) recompresses the current bank and restarts at part 0 | fake | not live: ignored |
| Session ends 5 s after the last hello (`>`: exactly 5.0 s is still live) | fake; boundary is assumption | within 5 s of a drop there is no new burst, as in OP-FREE's `watch.json` |
| Compression: one fixed-Huffman block, byte-identical to OP-FREE `bankStream` | fake | verified: reproduces the recorded demo stream byte for byte (`test_virtual_opz.cpp`). The real unit's compressor is unknown; `Stored` and `Mixed` modes add other valid streams. Dynamic Huffman coverage comes from the engine's own `deflate-cases` fixtures. |
| `$0F` -> `$10` zlib(292 B): tracks on, channels 0-15 (kick and motion on 15), flags 0x97 | unit (layout, values from the author's unit) | answered only while the session is live |
| Host `$0E` overwrites the track's sound (FakeOpz does) | fake | stock unit unknown; `applyHostSound=false` disables. The Companion never sends it (audited). |

### Instrument actions

Each emits only the bytes listed. All panel messages (`$03 $05 $06 $12 $0E $07`) go out only while the session is live ("only to a
connected replica", OS code); `$02` records consume a timestamp even when nobody listens.

| Action (`VirtualOpz::`) | Emits | Evidence |
|---|---|---|
| `selectTrack(t, octave)` | `$03 [octave, t \| 0x10 if playing]` | code, arrival on unit |
| `play()` | `FA`, `$03` (playing bit), `$05` positions; then `$05` at every pattern wrap (16 sixteenths at the unit tempo) and nothing in between | code (`PROTOCOL.md`), `FA`/`FC` from galaxz-fakeopz (assumption for a real unit: upstream says no MIDI clock comes) |
| `stop()` | `$03` (not playing), `FC` | code |
| `setPage(p)` | `$06 [p<<6, ...]` | code, arrival on unit |
| `shift(on)`, `holdStep(s)`, `record(on)` | `$06` (bit 5 of byte 1, held step in bits 0-4 with 31 = none, bit 7 of byte 2) | code, arrival on unit |
| `holdKey(mixer/tempo/project/track/screen)` | `$06` (byte 1 bits 7/6, byte 3 bits 1/0, byte 2 bit 5) | **code only**, never seen on a unit |
| `turnKnob(t, param, v)` | the bank's sound byte changes, `$0E` = track + all 18 sound bytes | **assumption / disputed**: Galax-z says knobs come as `$0E`, OP-FREE says the unit sends no `$0E`. Replace once captured. |
| `setMixerLevel(t, v)` | `$12` 16 gains + 2 zero bytes (255 = full) | code (layout); the last 2 bytes are unknown |
| `mute(t, 0/1/2)` | `$02` type 0, 1 byte at `21344 + group*4 + (t>>2)`, two bits per track (1 audio mute, 2 mute) | layout from unit data and code; the write granularity (1 byte) is an assumption |
| `setStepNote(...)` | `$02` type 0, 8-byte note slot (duration i32 LE, note, velocity, micro, age) | unit (record layout), reproduces galaxz-fakeopz's record byte for byte |
| `clearStep(t, s)` | `$02` type 5, data `[t, s, 0]`; note bytes become `FF` | unit |
| `replacePattern(p)` | `$02` type 2, no data, address = the replaced pattern; the host must refetch | unit |
| `beginEdits()/endEdits()` | several records in one `$02` | unit shows 3-record frames |
| `loseEdit()` | consumes a timestamp, sends nothing: the next `$02` shows a gap | unit semantics |
| `selectPattern(p)` | `$07`, byte 17 = `project*16 + p` | **assumption**: when the unit sends `$07` outside the burst is unknown |
| `switchProject(p)` | `$07` and a new bank (the host must refetch) | **assumption** |
| `setTempo(bpm)` | global block changes, `$0C` re-sent | **assumption** (`announceTempo=false` to disable) |
| `sendNote(t, n, v, dur)` | note on/off on the track's channel from the MIDI settings | code (`playNote` uses the table's channel); the default table is the author's unit |
| playing notes | while playing, every note slot of the active pattern is sent on its track's channel, skipped for muted tracks | assumption (galaxz-fakeopz sends scripted notes) |
| `sendRaw`, `sendFrame` | anything: unknown ids, malformed frames | for robustness tests |

Positions in `$05` follow the OS counting model (`PROTOCOL.md`): each track steps after its step length (0 and 10 count as 1,
9 as 16), wraps at its step count, so 12-step or half-speed tracks differ from the pattern sixteenth.

### Fault switches

`ackStall` (never answer `$0B`), `deafToHello`, `corruptNextBank` (flip a byte so the Adler-32 fails), `bumpTransferOnRestart`
(transfer id changes after each restart), `compression` mode, plus the link's drop / corrupt / duplicate / delay per
packet and link up/down.

## Transport model

`VirtualLink` carries the device's messages to `Companion` and the Companion's frames back.

- **Ble**: every MIDI message goes through `opz::bleMidiEncode` at `mtu - 3` bytes per packet (23 by default; optionally a
  random packet size per message), packets are paced 3 ms apart and delayed by the latency (15 ms one way), then decoded by
  `opz::BleMidiDecoder` into `Companion::midiParser()`. The host-to-device direction is encoded and decoded the same way.
- **Plain**: MIDI bytes straight into `Companion::onMidiBytes`, optionally cut into random chunks of 1..n bytes.
- Faults (per packet, per direction): drop, corrupt one byte, duplicate, delay (which reorders). `FaultSpec::uniform(p)` splits a
  total rate 40/30/15/15.
- `linkUp()` goes Connecting, then Linked after 250 ms; `linkDown()` drops everything in flight and reports Lost.

## Limitations (what the model does not know)

- Real BLE timing, connection intervals, jitter, and how the unit packs SysEx into notifications are modelled, not measured.
  BLE itself retransmits at the link layer; a 1% loss per ATT packet is far harsher than a real link and exists to stress recovery.
- The unit's compressor output, the size of a dense project, and the time one bank takes over BLE are unknown.
- Only one client; the real unit's behaviour with TE's own app connected at the same time is not modelled.
- `$04 $11 $13 $14 $1B` contents are unknown (zero payloads are sent for the burst ones).
- The synthetic bank is not a project captured from a unit. The recorded demo bank (`config bank recorded`, `--bank recorded`) is
  itself a recording of OP-FREE's fake.
- Knob turns and pattern/project switches use assumptions marked above; tests that depend on them say so.
