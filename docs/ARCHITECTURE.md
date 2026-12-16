# Architecture

OP-Z Companion is a read-only display for a stock Teenage Engineering OP-Z. It joins the OP-Z as a
StateSync replica (the role TE's own app plays), keeps a copy of the open project, follows the panel,
and draws an OP-1-style screen on an ESP32 display. The OP-Z stays the only source of truth.

## Data flow

```
OP-Z ──BLE MIDI──▶ transport (NimBLE central, firmware/components/ble_midi_central)
                     │ raw BLE-MIDI packets (bounded queue, BLE task ─▶ app task)
                     ▼
                   BleMidiDecoder        core/src/ble_midi.cpp
                     │ MIDI 1.0 byte stream
                     ▼
                   MidiStreamParser      core/src/midi_stream.cpp  (bounded SysEx assembly)
                     │ SysEx frames / channel msgs / realtime
                     ▼
                   Companion             core/src/companion.cpp    (StateSync session + state model)
                     │ OpzState (read-only), revision counter       ─▶ SysExSink (hello/ack/request only)
                     ▼
                   ui::buildModel        ui/src/model.cpp          (semantic UI model, no protocol details)
                     ▼
                   Router                ui/src/router.cpp         (contextual screen choice)
                     ▼
                   Screens + Canvas      ui/src/screens, ui/src/gfx (RGB565 framebuffer)
                     ▼
                   Display driver        firmware/components/board (SPI LCD / QSPI AMOLED)  |  desktop PNG / SDL
```

## Modules and ownership

| Path | What | Depends on |
|---|---|---|
| `core/` | Protocol + state engine: SysEx pack7, zlib inflate, MIDI stream, BLE-MIDI codec, bank/panel/playhead model, StateSync session (`Companion`) | C++17 standard library headers only. No heap after construction. |
| `ui/` | Canvas, font, theme, screens, router, semantic model (`ui::Ui`) | `core` (read-only `OpzState`) |
| `sim/virtual/` | In-process virtual OP-Z: speaks the real protocol bytes, deterministic, one instance per session | `core` (framing helpers) |
| `platform/desktop/` | PNG writer, headless capture tools (`opz_shots`, `opz_tour`), SDL2 simulator (`opz_sim`) | `core`, `ui`, `sim/virtual`, SDL2 |
| `firmware/` | ESP-IDF v5.5.6 project: board support, display drivers, NimBLE BLE-MIDI central, app task | `core`, `ui` as IDF components |
| `tests/` | doctest unit, integration (Companion ↔ virtual OP-Z), visual (golden screenshot hashes) | all host libs |

The core and UI compile unchanged on macOS (clang), ESP32-S3 (Xtensa GCC) and ESP32-C6 (RISC-V GCC). They contain no
ESP-IDF, FreeRTOS, NimBLE, SDL or Apple code.

## Public contracts

- `opz::Companion` (`core/include/opz/companion.h`): `setLinkState`, `onMidiBytes`, `tick(now)`, `state()`.
  Time is monotonic seconds supplied by the platform. Outgoing frames go through `SysExSink`.
- `opz::BleMidiDecoder` / `bleMidiEncode` (`core/include/opz/ble_midi.h`): BLE framing ⇄ MIDI stream.
  The firmware link is BLE only. USB MIDI exists only in the macOS simulator (CoreMIDI bytes into `Companion::onMidiBytes`).
- `ui::Ui` (`ui/include/ui/ui.h`): `update(state, now)` renders into a caller-owned RGB565 framebuffer
  and reports the dirty row range; `animating()` tells the platform whether to keep the frame clock running.

## Concurrency (ESP32)

- NimBLE host task publishes link states and copies notification payloads into a bounded FreeRTOS queue of 64 slots.
  Each packet carries the link generation. A packet from an earlier connection is discarded, and overflow triggers
  a resync.
- S3 app task (one owner of `Companion` and `Ui`): drains the queue, feeds the decoder, calls `tick`
  (40 ms idle wake interval), renders when `revision` changed or `animating()` with a 30 FPS cap, and
  flushes dirty rows to the panel.
- On C6, the app task owns the engine and builds immutable UI models. A one-element overwrite
  queue gives the latest model to a lower-priority rendering task. Rendering can skip intermediate
  display updates while the engine continues processing MIDI. Flash operations can still stall the CPU.
- Outgoing SysEx: the app task calls the BLE write-without-response API directly (NimBLE GATT client
  calls are safe from other tasks). Nothing blocks inside BLE callbacks.
- Desktop: a single thread runs virtual OP-Z, Companion and UI with a virtual or real clock.

## Memory

### XIAO C6

The S3 XIAO bank buffers and two framebuffers alone require 1,431,360 bytes. The C6 has no PSRAM.
Its `StreamingBank` uses ROM tinfl with a 32 KiB dictionary and a 4 KiB staging page. Each part
continues the same zlib stream, bounded by the original 384 KiB input and exact output size.
Only the final part with a valid checksum and no trailing data can publish a snapshot. The engine
replays pending edits before building the next UI model.

The 2 MiB memory-mapped banks partition holds five rotating slots of 16 × 24 KiB. Each pattern
occupies six independent erase sectors. All 21,392 bytes survive, including unknown fields.
One writable pattern stays in RAM. Switching the edited pattern writes back only changed sectors.
Reads use the cache or the mapping directly. Failed staging triggers a refetch. A failed dirty
eviction restarts the board to resync. The firmware never trusts a previous boot's bank. Snapshot
bytes remain in flash after power-off. Frequent changes across patterns can increase flash wear.

On the C6, the canvas maps the 480 × 255 layout grid to physical coordinates before
drawing into one 320 × 170 RGB565 framebuffer (108,800 bytes). Each scene runs once.
Lines use integer steps at panel resolution. Circles retain subpixel coverage and text
uses the glyph atlas at its target size. There is no full-frame resampling pass.
When the panel height divides an atlas cap exactly, glyphs are laid out in atlas texels and
box-filtered k × k, so they land on the pixel grid without per-glyph rounding drift.
The top bar uses this: geometry is written in panel pixels (`panelPx()` in
`ui/src/screens/screens.h`), titles use the label face at its baked 14 px cap (1:1), and the
instrument screens show the track icon at 16 px (exactly half its 32 px atlas) instead of the
track name, then 3 px page marks 3 px apart and the page name.
The renderer compares 16 × 8 tile hashes and sends the bounding rectangle of changed
tiles through two DMA buffers. The last tile row is two pixels tall. The C6 FPS log counts
frames sent to the display, so static scenes can report zero while MIDI remains active.

### S3 reference AMOLED

Everything is allocated once at boot; nothing in the hot path allocates.

| Buffer | Size | Where (ESP32) |
|---|---|---|
| Live bank | 342,272 B | PSRAM |
| Inflate scratch bank | 342,272 B | PSRAM |
| Compressed bank staging | 384 KiB | PSRAM |
| Framebuffer (536 × 240 RGB565) | 257,280 B | PSRAM |
| Flush bounce buffers | 2 × (536 × 16 × 2) B | internal DMA RAM |
| SysEx assembly | 1 KiB | internal |
| BLE packet queue | 64 slots, 256 payload bytes plus metadata per slot | internal |

## State and synchronization

See [protocol.md](protocol.md) for bytes. The session: hello `$00` every second → OP-Z `$01`;
first hello of a session triggers `$07` (play state), `$0C` (global block), and bank parts
`$09…$0A` (zlib, 178-byte chunks, each acked with `$0B`). Edits arrive as `$02` and are applied to
the local bank; an edit that cannot be applied (or a timestamp gap) schedules a bank refetch `$08`.
Panel messages `$03 $05 $06 $12` update `PanelState`; `$0E` updates a track's 18 sound values.
The playhead counts between `$05` reports exactly as the OS does.

On link loss the engine resets the session, marks the bank stale and the UI leaves the instrument
screens (no stale values are shown as live). After reconnect the next hello starts a new session
and a full bank transfer.

## UI routing (contextual)

The router picks a screen from verified panel state only, highest priority first:

1. Not connected / not synchronized → Connection screen (phase, progress, errors).
2. MIXER key held (`$06`) → Mixer.
3. PROJECT key held → Project / pattern view.
4. TEMPO key held → Tempo view.
5. SCREEN key held → Track overview (all 16 tracks × 16 steps). TRACK held keeps the track view with the TRACK settings page.
6. A step held → Step detail for the selected track.
7. Selected track: fx1/fx2 → Effects view; master → Master view; perform → Performance view;
   otherwise Instrument view (instrument graphic, 4 parameters of the current page, 16-step strip).

Temporary views linger 0.6 s after the key is released to avoid flicker, then the previous view
returns. Recording is an overlay indicator on every screen. Key-held bits in `$06` are read in the
OS code by upstream but not verified on a unit: see the coverage matrix.

## Rendering

A small custom renderer (no LVGL): RGB565 canvas with clip rect, rectangles, lines, filled and
anti-aliased circles/arcs, and an original bitmap font scaled ×1–×4. Each frame is rendered whole
into the framebuffer (cheap: ~130k pixels); the UI hashes 8-row bands and reports only the changed
range, so the panel receives partial updates. Idle (no change, no animation) renders nothing.

## Build targets

- Host: `make build-desktop` → four test executables, `opz_shots`, `opz_tour`, and `opz_sim`.
- Firmware: `firmware/` with ESP-IDF v5.5.6 → `firmware/build/opz_companion.bin` and a merged image.
- Top-level `Makefile` wraps both (see README).

## Testing

- Unit: framing, pack7, inflate, BLE-MIDI, MIDI stream bounds, bank/panel/playhead, `$02` edits, router.
- Integration: `Companion` ↔ virtual OP-Z through real bytes (optionally BLE-framed and fragmented at
  small MTUs), scenario scripts, semantic assertions on `OpzState` and the UI model.
- Robustness: seeded fuzzing of every parser, ASan/UBSan build (`make test-asan`).
- Visual: deterministic screenshots of every screen at 536×240 plus alternative sizes; golden hashes.
