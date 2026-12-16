# Galax-z architecture study (for a C++ / ESP32-S3 AMOLED port)

Source: `references/Galax-z` @ cfc56d52 (Swift 6, MIT, (c) 2026 Luis Tosado). Paths below are relative to
`references/Galax-z/Packages/GalaxzKit/Sources` unless prefixed `docs/`. Citations are `file:line`.

**Key caveat up front.** Galax-z is NOT a clone of TE's official OP-Z app. It is an original "dot matrix of round lights" look
("none of their artwork, fonts or code", `docs/ARCHITECTURE.md` "Rules it was built by"; `THIRD_PARTY.md` teenage engineering section; `DISCLAIMER.md:77`).
We can port its data model, routing logic and drawing math, but not its look as "the official app's look". Several pages (FX machines, GROOVE,
LOAD) need Galax-z's patched OP-Z firmware and will never fill on a stock OP-Z.

---

## 1. Module structure and portability

`docs/ARCHITECTURE.md:1-14` (each part depends only on the ones above it):

| Module | LOC | Deps | Portable? | Relevance to us |
|---|---|---|---|---|
| `OPZModel` | ~1,055 (`docs/PORTING.md`) | Foundation only (JSON, Bundle) | Pure logic; Foundation use is limited to `Sounds.swift` (JSON decode) and `PackageFiles.swift` | Core: Bank, PanelState, Playhead, Sounds, MIDISettings, Machines, RedPage, LoadReport |
| `DotKit` | 438 | none (`DotKit/DotCanvas.swift:1-4`: "No frameworks") | Fully portable | Canvas, font, color, springs |
| `OPZPlay` | 1,251 | OPZModel | Pure (events in, MIDI out) | Skip (play/touch) |
| `ChopKit` | 691 | Foundation, Synchronization | Pure | Skip (sampler) |
| `OPZStage` | 2,304 | DotKit, OPZModel, OPZPlay, ChopKit (`Package.swift` target list) | Pure, but imports OPZPlay/ChopKit for PLAY/CHOPS/PERFORM | Core: Stage, Pages, Palette, Visuals, FXPage, SkyPage, Lights, StageInput |
| `OPZFirmware` | 1,167 | CryptoKit, serial port | Apple/serial specific | Skip |
| `OPZLink` | 1,315 | CoreMIDI, CoreBluetooth, Compression; `OPFree/` needs only zlib | Transport Apple-specific; `OPFree/{SysEx,StateSync,FileClient}.swift` portable | Reference for the wire protocol (we must port or reimplement) |
| `App/` | | SwiftUI, Metal, AVFoundation | Apple-only | Replace with LVGL-less custom renderer to AMOLED |

Apple-specific escape hatches inside "pure" modules: `@exclusivity(unchecked)` and `UnsafeMutablePointer` in `DotCanvas.swift:7-10`;
`Foundation.Bundle.module` for `engines.json` (`Sounds.swift:25`); Swift `Double` math (Turn table avoids libm: `DotCanvas.swift:175-193`).
`Windows/` and `Android/` folders prove the Swift core was already ported to other OSes (`docs/PORTING.md`), confirming the logic has no hidden platform deps.

Data flow: transport -> `StateSyncClient` (bank, `$02` edits, `$03/$05/$06/$12` panel, `$70/$71/$72` Galax-z OS) -> `StageInput` (value struct,
`OPZStage/StageInput.swift:4-35`) -> `Stage.input` setter -> `Stage.frame(canvas, time, dt)` draws one page (`Stage.swift:332-379`).
Everything on one thread (`Stage.swift:5-6`). The Stage is therefore a pure function of `(StageInput, clock)`: ideal for porting.

Licensing of lineage: `OPZModel/OPFree/Bank.swift:1-4` is MIT, derived from OP-FREE (Lourens Smit) and must keep both copyright lines
(`THIRD_PARTY.md`: OP-FREE MIT notice must travel with any copy). Machines/Tombola physics derive from the OS and "TO-2" (`OWNERSHIP.md`).

---

## 2. Pages: what each shows and exactly what it reads

`Stage.Page` enum: track, grid, mix, play, chops, perform, fx, song, notes, load, sky, show (`Stage.swift:8-13`). Page dispatch `Stage.swift:357-370`.
Layout shell (`Stage.swift:354-372`): header 15 px, footer tab bar 13 px, body = rest with 4 px margin; `Stage.smallest = 180x140` (`Stage.swift:56`);
design size 360x240 (`docs/ARCHITECTURE.md` "How it stays fast"; `galaxz-shots/main.swift:27`).

### Shared inputs (StageInput, `StageInput.swift:4-35`)
`link` (searching/hello/loading(n)/live/lost), `linkName`, `bank: Bank?`, `revision`, `address: PatternAddress?` (project*16+pattern, `Bank.swift:72-77`),
`tempo`, `swing`, `panel: PanelState`, `machines`, `sounds[16]`, `slots[16]`, `load`, `red`, `midi`, `notice`, `out`.
`PanelState` (`OPZModel/PanelState.swift:3-21`): `track` (`$03`), `playing`, `octave`, `positions[16]`, `step`, `told` (`$05`), `page` 0-3, `heldStep`, `shift`,
`recording`, key-held flags `screen/trackKey/projectKey/mixerKey/tempoKey` (`$06`), `levels[16]` (`$12`).
Derived once per bank change into `PatternGrid` (`StageInput.swift:38-77`): 256 `Cell{velocity,notes,low,high,component,lock}`, `tracks[16]` (step count/length),
`muted[]`, `audioMuted[]`, `sound[16][18]` (0-255 -> 0-1), `noteCount[]`, `notes[t]=[(step,Note)]`.

### Header (every page) `Stage.swift:404-454`
Reads `playhead.playing`, `pulse`, `input.address` (PRJ, PAT), `input.tempo` (BPM), `panel.recording` (red blinking dot), `input.link/linkName`, `input.out`, `input.notice`.
Touch bits (`.action(.sound)`, `.action(.hub)`) are not relevant.

### Footer tabs `Stage.swift:462-488`: 12 pages + SETTINGS; labels adapt 99 -> 3 -> 2 chars (`Page.short`, `Stage.swift:10-12`). Touch only.

### TRACK (`Pages.swift:8-50`) - relevant, the main monitoring page
Reads: `track` (selected), `input.sounds[t]` (name, origin, engine p1/p2 labels), `input.slots[t]`, `hitFlashes[t]`, `levels[t]`, `lastNote/lastVelocity/strikes[t]`,
`grid.muted/audioMuted`, `input.midi` (deaf warning, `Pages.swift:74-79`), `knobs[t][0..17]` (springs toward `grid.sound`), `input.panel.page` (which of the 4 param pages),
`input.panel.heldStep`, `grid.cells/notes/lengths`, `playhead.steps[t]`, plus `input.machines/red` when OP-Z on pink/teal/green page.
Layout (landscape): number (big font, track colour) + NAME + origin line at top-left; sound name right-aligned; left "glass" box with the engine animation
(`Pages.swift:31-42`); right column (>=96 px or 30% width) holding 4 dial gauges for the active param page (`dialRow` `Pages.swift:97-138`); bottom strip (44-58 px)
16-step mini piano roll with playhead tick, held-step frame, component (yellow) and lock (purple) dots (`stepRow` `Pages.swift:182-205`).
Dial gauge = 270-degree dot arc, value 0-255 text, label under (`gauge` `Pages.swift:157-174`); pan shows `L<n>/MID/R<n>` (`Pages.swift:176-179`).

### GRID (`Pages.swift:209-248`) - relevant
Reads `grid.cells[t*16+s]` (velocity -> brightness 0.3-1.0, notes count, component -> yellow corner, lock -> white underline), `grid.lengths/muted/noteCount`,
`playhead.steps[t]` (white playhead flash), `hitFlashes[t]`, `levels[t]` (18-dot meter beside name when names wide), `track` (highlighted row). 16 rows x 16 cols,
beat gaps every 4 steps, row names 7 chars (or 4 when narrow). Fully read-only apart from `touches .track(t)`.

### MIX (`Pages.swift:252-289`) - relevant (read side)
12 columns (tracks 0-11 only; perform/module/lights/motion omitted). Reads `grid.muted/audioMuted`, `input.sounds[t].name`, `gain(t)` (`Grip.swift:53`: local gain else `panel.levels[t]/127`),
`levels[t]` (note-hit decay, NOT real audio level: derived from note-on velocity, `Stage.swift:222-232`), `knobs[t][6]`/`[7]` (FX1/FX2 send, only t<8 or >=10), `knobs[t][10]` (pan).
Vertical fader dotted line + white cap, level ladder coloured track/yellow>0.7/red>0.85, send bars in FX1/FX2 colours, pan tick yellow, bottom text = % or MUTE/AUD.
Touch grips (gain/send/pan/mute) not relevant.

### FX (`FXPage.swift:6-221`) - relevant read-only
Left: tumbler/EUCLID machines panel (needs Galax-z OS v10 `$70/$71`, `Machines.swift`); right: FX1/FX2 effect panels (tracks 8,9): animation by effect kind,
4 dials of SOUND page, name, MUTE chip; `sent(to:)` computes how loud each track feeds each FX from `levels[t]*send` (`FXPage.swift:26-34`);
bottom: 8 tracks x 2 send bars from `knobs[t][6/7]`. Reads `input.sounds[8/9]`, `knobs`, `levels`, `strikes`, `grid.muted`, `input.machines`.
The machine half is stock-OP-Z-useless: shows "SHOW FROM GALAX-Z V10" when `input.machines == nil` (`FXPage.swift:98`).

### SONG (`Pages.swift:293-340`) - relevant
Reads `bank.patternInUse(p)` for 16 tiles (4x4, thumbnails of tracks 0-9 x 16 steps, `Thumbnails` cache `Pages.swift:436-445`), `input.address.pattern` (active, yellow frame, pulse),
`input.address.project` (huge font), `input.tempo` (yellow, huge, pulses with beat), `playhead.step` (16 dot step row), `grid.noteCount` (TRACKS/NOTES counts),
`input.swing` (shown if != 127). Pattern tap = touch, skip.
Needs the full bank (342,272 B) to draw thumbnails/in-use.

### NOTES (`Pages.swift:344-385`) - relevant, but needs MIDI note feed
Scrolling piano roll (4 s window) + keyboard (3-7 octaves, centred on C4 = 60) reading `trail.notes` (fed by `Stage.noteOn/noteOff` from OP-Z MIDI or by
pattern prediction in `stepped()` `Stage.swift:133-158`), track colour per note, chord name from tracks 4-7 (`Chord.name` `Pages.swift:447-465`, 18-shape table).
We cannot rely on MIDI notes from a passive observer; Galax-z predicts from pattern+playhead (`Stage.swift:139-157`) which we could keep.

### LOAD (`Pages.swift:389-432`) - NOT relevant on stock firmware
Needs Galax-z OS v8+ load figures (`LoadReport`, `GZL1` magic, 40-byte report via note-encoded nibbles, `LoadReport.swift:3-41`). Skip.

### PLAY, CHOPS, PERFORM, SHOW - not relevant
PLAY/PERFORM (`PlayPage.swift`) are touch instruments; CHOPS is a sampler (`ChopsPage.swift`, ChopKit); SHOW (`ShowPage.swift`) is a visualizer (5 scenes: WARP STAGE HORIZON BLOOM REEL,
`ShowPage.swift:6`) reading `hitFlashes[0/1]`, `levels`, `strikes[15]`, `playhead`. Skip.

### SKY (`SkyPage.swift:25-44`) - optional eye candy
Galaxy; each note throws a star; reads `levels[t]`, `sky.hit` (from `sounded`). Cheap (~114 LOC) but low value for "official app" goal.

### Connect screen (`SkyPage.swift:75+`)
Shown while `linkFade<0.98` (`Stage.swift:351-353`); good template for our "no OP-Z" splash.

---

## 3. How Stage decides which page to show

**There is almost no contextual routing.** The page is a user-selected state (`public var page`, `Stage.swift:19`), changed by:
- tap on tab (`Stage.swift:312`) or `turn(by)` (`Stage.swift:270-273`) wrapping across all 12 pages;
- the OP-Z: SCREEN held + first encoder -> CC 105-108 on channel 16 -> `screenDial` (`Stage.swift:241-249`; 4 clicks per page, `jogClicks` `Stage.swift:249`);
- a new LOAD report forces `.load` (`Stage.swift:107-111`);
- track tap while on a non-TRACK page and re-tapping the same track returns to TRACK (`Stage.swift:281`).

What the OP-Z panel DOES drive automatically (`Stage.changed(from:)` `Stage.swift:68-112`):
- `panel.track` change -> `select(track:)` (selected row/TRACK content follows the unit, `Stage.swift:78, 234-237`);
- `panel.playing` change -> `play()` start/stop of the local playhead;
- `panel.told` (`$05`) -> `playhead.heardPosition` resync;
- `panel.levels` change -> clears local gain overrides;
- `panel.page` (0-3 SHIFT page) picks which of the track's param pages the TRACK dials show (`Pages.swift:118`, `Grip.swift:96-98`); if `input.machines.page` is 4/5 (pink/teal) the TRACK glass shows tumbler/EUCLID (`machinePage` `FXPage.swift:89-92`), if red/GROOVE page 6 (`redPage` `Pages.swift:53-56`);
- `panel.heldStep` highlights step on TRACK; `panel.recording` draws record dot; `panel.screen/shift/mixerKey/trackKey/projectKey/tempoKey` are parsed (`PanelState.swift:36-43`) but Stage barely uses them (only `screen` to reset jog, `Stage.swift:76`).

So for us a **context-routing policy must be designed by us** (e.g. mixerKey held -> MIX, projectKey -> SONG, trackKey -> GRID/TRACK, tempoKey -> tempo, shift -> param-page labels). The flags are
available for free in `$06` (`PanelState.swift:36-43`) but Galax-z never exploits them for routing; whether the official app does is outside this repo.

`still` (`Stage.swift:291-295`) = page can skip redraw when nothing animates: relevant to AMOLED refresh policy.

---

## 4. The 16 tracks

Names/order: `OPZ.trackNames` (`OPZModel/OPFree/Bank.swift:17-18`) = kick, snare, perc, sample, bass, lead, arp, chord, fx1, fx2, tape, master, perform, module, lights, motion.
Short names (`Palette.swift:54`): KD SD PC SM BS LD AR CH F1 F2 TP MA PF MO LI MT. Notes per step per track `OPZ.notesPerStep` = [2,2,2,2,4,4,8,4,1,1,1,4,6,6,4,4] (`Bank.swift:19`).
Track colours (`Palette.swift:17-23`, hex RGB):

| # | Track | Kind | Hex |
|---|---|---|---|
| 1 | kick | drum | FF4A2E |
| 2 | snare | drum | FF6A2E |
| 3 | perc | drum | FF8A34 |
| 4 | sample | drum/sample | FFA63F |
| 5 | bass | synth | 2F63FF |
| 6 | lead | synth | 2F8CFF |
| 7 | arp | synth | 38B2FF |
| 8 | chord | synth | 52D6F5 |
| 9 | fx1 | fx | 2FD18B |
| 10 | fx2 | fx | 6FE06A |
| 11 | tape | tape | FFD23F |
| 12 | master | master | FFE58A |
| 13 | perform | perform | FF5FA8 |
| 14 | module | module | C58BFF |
| 15 | lights | lights | F2F0EA |
| 16 | motion | motion | A9A59C |

Kinds are encoded in `VisualKind.init` track switch (`Visuals.swift:12-28`): 10 tape, 11 master, 12 punch (perform), 13 module, 14 lights, 15 motion, 8-9 fx, else instrument.
Track-kind split also in `Stage.swift:91` (`m.track < 8` instruments) and `Pages.swift:16` (`t < 12` have sounds).
Other palette: ink EDEBE6, yellow FFD23F, red FF4A2E, green 2FD18B, blue 3D7BFF, purple 9B6BFF, pink FF3D8B, lime A6FF6B, teal 1FE5C0, orange FF8A34 (`Palette.swift:5-15, 35`).
Pure black background; ink is the default dim UI colour at 0.05-0.95 alpha.

### Parameter pages and "encoder colours" (`Palette.swift:26-51`)
The 18 sound values (indices into `OPZ.params`, `Bank.swift:22-24`; 0-255 in bank, 0-127 over MIDI CC `OPZCommand.soundCC` `Control.swift:18`):
0 P1, 1 P2, 2 ATTACK, 3 DECAY, 4 SUSTAIN, 5 RELEASE, 6 FX1, 7 FX2, 8 FILTER, 9 RESO, 10 PAN, 11 LEVEL, 12 GLIDE, 13 DEPTH, 14 RATE, 15 DEST, 16 SHAPE, 17 STYLE (`Palette.paramNames` `Palette.swift:52-53`).

| Page (SHIFT order) | Colour | 4 dials = value indices | Notes |
|---|---|---|---|
| SOUND | ink EDEBE6 (white) | 0,1,8,9 = P1 P2 FILTER RESO | P1/P2 labels come from engine catalogue `Sound.p1/p2` (`Pages.swift:152`); samples tracks 0-3 relabel PITCH, REVERSE (`Palette.swift:45`) |
| ENVELOPE | green 2FD18B | 2,3,4,5 = ATTACK DECAY SUSTAIN RELEASE | |
| LFO | purple 9B6BFF | 13,14,15,16 = DEPTH RATE DEST SHAPE | |
| SEND | orange FF8A34 | 6,7,10,11 = FX1 FX2 PAN LEVEL | |
| ARP (track 6 only) | blue 3D7BFF | 13-16 relabelled SPEED PATTERN STYLE RANGE | replaces LFO (`Palette.swift:46`) |
| tape (track 10) | SOUND (SPEED, FINE) + SEND | | `Palette.swift:47` |
| master (track 11) | SOUND only (CHORUS, DRIVE) | | `Palette.swift:48` |
| fx1/fx2, tracks 4,5,7, 12-15 | default 4 pages | | `Palette.swift:49` |

Galax-z OS-only extra pages 5-7: TUMBLER pink FF3D8B, EUCLID teal 1FE5C0, GROOVE lime A6FF6B (`Palette.swift:11-15`, `Machines.dialNames` `Machines.swift:21`: GRAVITY BOUNCE SPIN SCATTER / STEPS PULSES ROTATE RATE / GATE ACCENT CHANCE OCTAVES; `RedPage.dialNames` `RedPage.swift:4`: GROOVE RATE GATE ORDER PROGRESSION KEY LENGTH SWING).
**Important:** Galax-z uses ONE colour per page, not per encoder: all four dials in a page share `page.colour`. No separate "4 encoder colours" table exists in the code. The OP-Z's physical
encoder LED colours (green/blue/yellow/red in TE's manual) appear only in `Firmware/notes/leds.md` (not examined here); do not assume them from Palette. Page-order by SHIFT is TE's manual p.21 (comment `Palette.swift:41`).
`PanelState.page` is 0-3 (stock) - Galax-z OS pages read as 0/1 (`PanelState.swift:13`).

---

## 5. Per-engine "looks" (data tables to port)

`VisualKind` (`Visuals.swift:5-30`) selected by substring match on `sound.engine.dir` (community engine id) or `sound.name`, lowercased:

| Track(s) | Kind chosen |
|---|---|
| 10 / 11 / 12 / 13 / 14 / 15 | tape / master / punch / module / lights / motion (fixed) |
| 8, 9 (FX) | "ott","glue" comp; "filter","resonator" filter; "dist","crush","lofi","fold" dist; "cloud","repeat","harmon" grain; "swirl","chorus","shift" swirl; "echo","delay","tape" echo; else space |
| 0-7 instruments | "dx","fm2","fmperc","fm003","oper" fm; "pluck","string" string; "modal","mallet","kalimba" bars; "vowel" vowel; "chip","8bit","digital" chip; "piano","electric","organ","grand" or n=="ep" piano; "hat","cymbal" hats; "snap","clap" snap; else: sample pack -> (track<3 drum else sample); else track<4 drum else wave |

Sound name resolution (`Sounds.swift:71-106`): plug id -> community catalogue (`engines.json`, OP-FREE) -> `plugs.json` samples/engine path -> "PLUG n". Needs file-service reads of
`settings/plugs.json` and `slotConfiguration.json` (`OPZSettings` `Sounds.swift:34-67`), which is a heavy dependency for a passive display. On a stock OP-Z, TE engine names come from the
engine file basename (`Sounds.swift:97`), which is exactly what the VisualKind substrings are tuned for.

Drawing: one `switch` of 23 cases (`Visuals.swift:69-311`), each 5-25 lines of procedural drawing from `VisualInput{values[18], colour, hit, level, note, velocity, strikes[], seed}` (`Visuals.swift:32-43`).
P1 and P2 modulate each (comments name effect: e.g. `.wave` P1 morphs sine->saw->square, P2 folds, `Visuals.swift:70-80`). This is a table of ~23 cheap procedural animations ported by rewriting the maths; no assets.
Helper drawing deps: `Field.drift` (`Visuals.swift:316-326`, deterministic specks), `DotRandom` xorshift (`Motion.swift:42-52`), `Turn` sine table (`DotCanvas.swift:175-193`), `rig/rigNow` for lights (`Lights.swift`), `reel` for motion (`Photos.swift`, 285 LOC photo-booth; likely skip, replace with simple placeholder).
Lights gels (12 keys, one per pitch class, `Lights.swift:7-8`): F4F1E8 FF3B2F FF7A1F FFB13B FFE14D 8DFF5A 2FE6A8 35D3FF 3D6BFF 8A5CFF E04CFF FF4F9A.

---

## 6. DotKit canvas / font

- Canvas: `DotCanvas` class, `UnsafeMutablePointer<UInt32>` RGBA8888 (R lowest byte), `width x height`, default 360x240 (`galaxz-shots/main.swift:27`), minimum 180x140 (`Stage.swift:56`).
  Memory 345 KB RGBA at 360x240 (173 KB if packed RGB565). Operations: `set/add/glow` (bilinear sub-dot light splat), `fill`, `pill`, `frame`, `rule`, `column`, `line`, `disc` (AA coverage), `arc`, `text`, `clipped` (`DotCanvas.swift:53-171`). Integer alpha maths 8.8 (`DotCanvas.swift:60-63`). Black = no light: natural fit for AMOLED.
- A canvas pixel is a "dot": the app (Metal) renders round lights + glow/afterglow (`docs/ARCHITECTURE.md:"How it stays fast"`, `App/DotShaders.swift`). On the AMOLED we would draw dots 1:1 (or 2x2 scale); the glow post-pass is optional.
- Font (`DotKit/DotFont.swift`, 144 lines): **bitmap hex art**, glyph rows as hex bytes, leftmost dot = highest bit (`:20`).
  - `tiny` 5 wide x 5 rows (figures 4 wide), `smallArt` 5x7. `big` = small scaled x2, `huge` = x4 via a "round pen" that joins lit cells with lines and anti-aliases (`penned`, `:50-75`) - i.e. generated at runtime; in C++ pre-render once into a 1-bit/alpha atlas.
  - Glyph set: A-Z (lowercase folded to caps, `:80`), 0-9, `. , : ; - + / # % ! ? ( ) [ ] & ' " * = _ < > · × … @ $ | ° ~ ▶ ■ ● ○ ↑ ↓ → ← ✓`.
  - Data size: small ~91 glyph entries x 7 B = ~640 B; tiny ~70 x 5 B = ~350 B (`:97-135`). ~1 KB total source data, trivially fits flash; proportional advance computed from used columns (`:30-36`), figures fixed width.
  - API worth keeping: `width(String)`, `fitted(String, w)` (ellipsis "." fit, `:90-95`).
- Licence: all Galax-z-own code is MIT (`LICENSE`). `OWNERSHIP.md` lists DotKit as "Galax-z's own (MIT)" ("The dot matrix, its type, its motion"). The font is original art, not TE's (`DISCLAIMER.md:77`, `THIRD_PARTY.md`).
  **Yes, port with attribution**: keep "MIT, (c) 2026 Luis Tosado" plus MIT text in a `THIRD_PARTY`/NOTICE file in our repo (MIT requires the notice in copies/substantial portions). Bank-derived code additionally needs the OP-FREE notice.
- Motion helpers (`Motion.swift`): `Spring` (stiffness/damping, sub-stepped 1/240, `:14-23`), `Flash` (exponential decay, `:30-39`), `DotRandom`, `Ease.out/inOut`. All trivial in C++.

---

## 7. Rendering performance approach

From `docs/ARCHITECTURE.md` "How it stays fast" and code:
- CPU draws the whole page into a ~360x240 matrix each frame: 0.02-0.1 ms/frame on Apple silicon, "nothing allocated per dot". GPU only upscales and glows.
- Stills are not redrawn: `Stage.still` (`Stage.swift:291-295`) true when link live, not playing, no spring/flash active and page not in {sky, fx, chops, show}; idle drift capped at 30 fps; stops when covered.
- Per-change precompute: `PatternGrid` built once per bank `revision`/address (`Stage.swift:70-75`), thumbnails cached per revision (`Pages.swift:436-445`); live edits `$02` patched in the local copy rather than refetching 342 KB (`docs/ARCHITECTURE.md` table).
- Tricks: sine/cos 4096-entry table (`DotCanvas.swift:176-182`), seeded deterministic noise instead of stored state, `@inline(__always)`, integer blending, clip rect, "page wipes in row by row" 0.22 s animation (`Stage.swift:374-378`).
- Pitfalls for ESP32-S3: `glow` (4 adds/point) and `disc`/`arc` called thousands of times in `.fm`, `.swirl`, `.piano` (e.g. `Visuals.swift:86-91`, `232-235`) will cost much more on a 240 MHz in-order core (floating point is single precision FPU only: use `float`, not `double`); budget the animations (reduce counts) and draw into an RGB565 or 8-bit-indexed framebuffer in PSRAM; partial-redraw regions via `still`.

---

## 8. Recommended C++ port list

### Port (core)
| Swift | ~LOC Swift | C++ estimate | Notes |
|---|---|---|---|
| `DotKit/DotCanvas.swift` | 210 | 250-350 | RGB565 or RGBA; float; keep `set/add/glow/fill/pill/frame/rule/column/line/disc/arc/text/clipped` |
| `DotKit/DotColor.swift`, `Motion.swift` | 84 | 100 | Color mix, hue, Spring, Flash, DotRandom, Ease |
| `DotKit/DotFont.swift` | 144 | 120 + ~1 KB data | Hex tables as `constexpr uint8_t`; pre-render big/huge pen glyphs offline into a bitmap atlas |
| `OPZStage/Palette.swift` | 57 | 80 | Colours, pages, names: copy tables verbatim |
| `OPZStage/StageInput.swift` | 77 | 120 | `StageInput`, `PatternGrid` (fixed arrays, no heap) |
| `OPZStage/Stage.swift` (frame/header/tabs/playhead glue, minus touch/play/machines) | ~330 of 526 | 350-450 | Keep `changed(from:)`, `stepped`, `sounded`, `frame`, `header`, `Trail`, `still` |
| `OPZStage/Pages.swift` TRACK, GRID, MIX, SONG, NOTES (skip LOAD) | ~400 | 450-600 | Drop `touches`/`.grip` lines |
| `OPZStage/Visuals.swift` | 327 | 450-550 | Port `VisualKind.init` table + 23 draws; start with the 6 most iconic (wave, drum, piano, fm, comp, space) |
| `OPZStage/FXPage.swift` (effects + sends only) | ~120 of 222 | 180 | Machines half only if we support Galax-z OS |
| `OPZModel/PanelState.swift` | 51 | 60 | Straight bit parse |
| `OPZModel/Playhead.swift` | 131 | 140 | Sync logic is subtle; keep the tests (`StageTests.swift:340-387`) as cases |
| `OPZModel/OPFree/Bank.swift` (read side: track, brief, notes, sound, muted, audioMuted, patternInUse, tempo, swing) | ~200 | 250 | Operate on raw 342 KB blob or a trimmed `PatternGrid` only (RAM!: 342 KB bank may require PSRAM; store only derived grid) |
| `OPZModel/Sounds.swift` (Sound + OPZSettings) | 125 | 150 | Plus `engines.json` (OP-FREE catalogue) as a compact table in flash |
| `OPZModel/MIDISettings.swift` | 42 | 40 | Optional ("deaf" warning) |
| `OPZStage/SkyPage.swift`, `Lights.swift` | 114 + 193 | optional | Cheap eye-candy; LIGHTS/MOTION tracks need it for `.lights`/`.motion` looks |
| Tests: `StageTests.swift` | 21.7 KB | reuse cases | Port `thePlayheadCountsAsTheOSDoes`, `everyPageAndEverySoundDrawsAtEverySize`, `everyKindOfEngineHasItsLook` as host (desktop) tests |
| `galaxz-shots/main.swift` | 11.7 KB | 150 (desktop PNG dumper) | Excellent idea: render pages to PNG on a PC for visual QA (also contains bloom/dot-shading reference, lines 31-64) |

Total core port: roughly 2,500-3,500 C++ LOC (including headers).

### Wire protocol (needed, from OPZLink; port or reimplement)
`OPFree/SysEx.swift`, `StateSync.swift` (13.7 KB), `FileClient.swift` (6.9 KB), `Inflate.swift` (zlib; use ESP-IDF's miniz/zlib). Bank sync is 16 x 21,392 B in acked parts (`docs/ARCHITECTURE.md`).
Even "read-only" display is a StateSync replica: it acks each bank part with `$0B` (`docs/ARCHITECTURE.md` table), so it is a session client and conflicts with TE's own app ("two clients on one session break both"). Not verified in `docs/PROTOCOL.md`; out of scope here.

### Skip
`OPZPlay/*`, `ChopKit/*`, `OPZFirmware/*`, `OPZStage/{PlayPage,ChopsPage,Grip,Picker,ShowPage,Photos}.swift` (touch/play/sampler/visualizer; Photos 285 LOC only if we want MOTION reel),
`App/*`, `Machines.swift`/`Tombola` (only with Galax-z OS), `RedPage.swift`, `LoadReport.swift` (Galax-z OS only), `KeyTest.swift`, `PatternChange.swift`, `Control.swift` (MIDI out, though `soundCC` mapping is useful reference).

### Design risks / open questions
1. Stock OP-Z visible data: bank, `$03/$05/$06/$12`, file service. No MIDI clock comes from OP-Z (`docs/STATUS.md` "Screen over USB and Bluetooth"), so tracks are counted by software (`Playhead`).
2. `levels[t]` MIX/GRID meters are synthetic (from notes), only `panel.levels` (`$12`, 16 bytes) is the real mixer value; our UI should label accordingly.
3. Per-step "which notes sound" is predicted from the pattern (`Stage.stepped`); step components/chance/micro-timing cannot be predicted exactly (`Stage.swift:148-156`).
4. Images checked: `docs/screens/mix.jpg` (12 faders, 124 BPM header, tabs at bottom) and `song.jpg` (4x4 pattern tiles, huge PROJECT/TEMPO, STEP dots) confirm the layouts described. GIFs not rendered.
5. Galax-z's look is its own, not TE's. If "reproduce the official app" is the goal we need our own screenshots/spec of the TE app; Galax-z only gives us structure, data plumbing and an excellent set of procedural animations.
