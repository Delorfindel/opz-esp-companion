# UX / UI research: OP-Z companion display (pure-black AMOLED)

Date: 2026-12-12. The reference images are linked for review.

## 0. Honesty note on evidence

- Official OP-Z guide pages were read through a web-fetch summarizer, so charts that are images or flattened text (LED page colors, some tables) did not come through. Such items are marked **[unverified]**.
- The final review inspected real screenshots of the official app's Kick and Mixer views. The remaining screens draw on the official text guide and the secondary examples below.

## Official app screenshots reviewed

- The Kick screen places sequencer steps along the bottom, groups related controls, and shows the envelope as a color-coded line with four edit points. The companion retains the step strip and adds an envelope drawing driven by the received parameters. A single parameter page fits beside the graphic on the 1.91-inch panel. [CDM screenshot](https://cdm.link/app/uploads/2018/10/op-z-screen-1.png)
- The mixer uses vertical faders, configured level numbers, and track group colors. The companion uses fader positions, a numeric value for the selected track, and a separate note activity dot. [Sound Technology screenshot](https://www.soundtech.co.uk/img/general/IMG_0242.png)
- The manual confirms track-dependent page assignments. The companion shows mapped controls when their layout is known and leaves unmapped controls absent. [Teenage Engineering parameter chart](https://teenage.engineering/guides/op-z/parameter-pages)
- Galax-z (MIT, `references/Galax-z`) is an independent app with its own dot-matrix look; it is NOT the official TE look. Useful as a data-model and layout reference only.

## 1. Visual reference inventory

| # | Source | What it shows (factual) |
|---|---|---|
| 1 | https://teenage.engineering/guides/op-z/app (23.4 Screen) | Text only. App screen = "external screen and main interface". Parameter indicators grouped into pages mirroring hardware; dial LEDs change to page color; touch pad area for fine edits; a "wiring diagram" appears briefly while editing step components; the performance track shows visual punch-in effects, and holding shift overlays them on audio-track screens. |
| 2 | https://teenage.engineering/guides/op-z/app (23.3, 23.5-23.8) | Navigation: hold Screen + turn any dial = main menu. Configurator: ten round slots at bottom matching the ten value keys, drag plugs into them, Commit/Revert. Photomatic: 10 rolls x 24 slots, navigation arrows, Library/Camera/Flip/Snap/Edit buttons. Motion: videopak name in status bar. |
| 3 | https://teenage.engineering/guides/op-z/mixer | App mixer page appears when Mixer is held: draggable faders like a desk, buttons below faders mute/unmute, a muted track's fader turns grey. |
| 4 | https://teenage.engineering/guides/op-z/project | With app paired, holding Project shows a project page: overview, button-combination hints, visual progress for operations (bounce etc.). |
| 5 | https://teenage.engineering/guides/op-z/interface-overview | Hardware: 4 index buttons (Project, Mixer, Tempo, Screen), 4 endless color dials (green, blue, yellow, red), parameter LEDs beside each dial (brightness ramp / neutral green at 50% / color segments), 16 top-row buttons, 2-octave keyboard (white = component keys, black = value keys). |
| 6 | https://apps.apple.com/us/app/op-z/id1088232296 | Store text: "real-time numbers and graphs", mixer view showing balance and effect amount, multi-touch faders, touch pad for effects/filters. Changelog: 1.2.15 added parameter info to tape/master/tempo screens; 1.2.14 fixed "LFO curve visualization" (so LFO shape is drawn as a curve). Screenshots not retrievable. |
| 7 | https://teenage.engineering/products/op-z | Product copy: "see the numbers and graphs behind the music in real time", Photomatic up to 10 sequences x 24 pictures, Unity/videolab 3D worlds. No visual descriptions. |
| 8 | https://github.com/seb-glbd/OP-Z-Windows (text) | Third-party clone claiming "same layout, colours and screens". Describes per-track screens: sound/envelope/LFO/sends/pan/level, note length/style, quantize, portamento, 16-step sequencer with playhead, parameter locks, step components; FX hatched where an effect lacks a param; Tape = spinning reels + waveform following tape speed; Master = chorus, drive, HP/LP filter response curve, transposition, per-track follow toggles; Perform = 2 octaves of 12 punch-in effects (drums left, synths right); Module = 16 values with CC numbers; Lights = 16-fixture preview; Motion = color adjust + 24 slot keys. Secondary, unverified against the official app. |
| 9 | https://github.com/un1tz3r0/vcvopxyz/pull/3 (text) | VCV Rack module "mirroring the app's view": top line engine/page/tempo; last-turned dial's name+value in that dial's color; middle = page picture (Sound: output scope + filter response; Envelope: ADSR curve with a dot per voice; LFO: shape at current depth with phase dot; Mix: sends, pan, meters, level; Track: note style, glide, 14 quick slots); bottom = every dial as an arc, current page's arcs lit. Secondary. |
| 10 | https://www.musicradar.com/reviews/teenage-engineering-op-z | App described as "really nicely designed", "eye-catching graphics"; step-component view called well designed; no layout detail. |
| 11 | https://www.soundonsound.com/reviews/teenage-engineering-op-z | "interactive visual UI for the sound modules and sequencer"; Configurator manages sound sets (10 slots per track). Colour coding mentioned, not specified. |
| 12 | https://cdm.link/op-z-vj-app-from-teenage-engineering-adds-video-powers/ | Photomatic/Motion video view: 10 rolls x 24 slots, track-16 dials = color/fade effects, effect list (kill RGB, invert, flip, punch zoom, white/black out). |
| 13 | `references/Galax-z/docs/screens/track.gif` | Independent app, 600x400 dot-matrix on near-black. Top bar: project/pattern/BPM/play glyph; big track number + name; left panel ~2/3 width with an animated orbit/ring graphic per sound (kick = orange ring with orbiting dots); right: 4 circular dials with value + label (RATIO/SWEEP/FILTER/RESO) and 4 page dots; mini level bars; bottom: 16 step cells with orange tick for active steps; footer tab row. |
| 14 | `.../mix.jpg` | 12 vertical level meters in track-group colors (reds/oranges for drums, blues/cyans for synths, greens, yellows), yellow peak caps, small fader handles, numeric value below ("100"), red "MUTE" label on a muted track. |
| 15 | `.../song.jpg`, `.../perform.jpg`, `.../play.jpg` | 16 pattern tiles in a 4x4 grid with current tile outlined in yellow; huge Project and Tempo numerals; 16-dot step strip with one green dot as playhead. Perform: 4x4 pads, each effect with its own hue, scope label in bottom ("ALL", "DRUMS", "SYNTHS", "KD"). |
| 16 | `references/Galax-z/Packages/.../OPZStage/Palette.swift` | Independent author's palette: ink EDEBE6, yellow FFD23F, green 2FD18B, blue 3D7BFF, purple 9B6BFF, per-track list; page colors SOUND=ink, ENVELOPE=green, LFO=purple, SEND=orange, ARP=blue. These are Galax-z's interpretation, **not** TE-documented. |
| 17 | `references/Galax-z/docs/PROTOCOL.md` | Not visual, but defines what the OP-Z tells a display: selected track + playing + octave, per-track playhead position (sent at start and each pattern wrap, display must count ticks itself, 24 ticks per sixteenth), parameter page (2 bits), held step, SHIFT, recording flag, mixer gain per track, mutes (in pattern data), plus parameter values via `$0E` and MIDI settings. |

## 2. The OP-Z app: screens and behavior

### 2.1 Core model (documented)

- The app is the OP-Z's missing screen ("Screen" page, reached with Screen button or app menu). It **follows the hardware**: selecting a track changes the screen; pressing Shift to turn the parameter page changes the page; dial LEDs change to the page color. Touch edits are possible in the real app; ours is display-only.
- Hardware state that drives the view: active track (1-16), active page (up to 4 per track), held step, Shift held, record state, play state, tempo, pattern/project, mute states, mixer gains, last-turned dial value.
- Index buttons produce overlay pages when the app is paired: hold **Project** = project page; hold **Mixer** = mixer page; hold **Tempo** = tempo page (parameter info added in app 1.2.15); hold **Screen** = battery / app navigation; hold **Shift** (on audio tracks) = punch-in effects overlay; hold a step + component key = step-component "wiring diagram".
- Hold Screen + turn dial = app main menu (pages: screen, configurator, photomatic, motion, devices, MIDI, guide...). Galax-z reports this arrives as CC 105-108 on MIDI channel 16 (green..red) [secondary].

### 2.2 Per-track screens (documented in text, look unverified)

- Tracks 1-8 (audio): sound/envelope/LFO (arp page on track 7)/send pages, 4 parameters each; LFO shown as a curve; envelope as ADSR; filter as a response curve; a sequencer strip of 16 steps with playhead; note length/style, quantize, portamento when Track is held.
- FX1/FX2: param1/param2/filter/res + LFO page; engine = crush, delay, dist, rymd, reverb, chorus-80.
- Tape: speed coarse/fine, filter, resonance; buffer start (white keys), loop length (black keys).
- Master: chorus, drive, HP/LP filter, transpose, per-track follow toggles, chord progression, note style Latch/Free.
- Perform: punch-in effects shown visually when triggered.
- Module: 16 CC values, module status, input settings.
- Lights: color, alt color, pattern speed, intensity; DMX knobs 1-8.
- Motion: color/crossfade/zoom controls, 24 slot keys (Photomatic or Unity "videopak").
- Instrument graphic: the TE app shows an animated graphic for the playing sound (from general knowledge, unverified). Store text only confirms "numbers and graphs". Treat as our creative freedom (section 5).

### 2.3 Behavior mapping we can implement (display-only)

| OP-Z action | Display reaction |
|---|---|
| Press Track + track key | Cross-cut (instant or 120 ms) to that track's screen; accent color switches to track color. |
| Tap Shift | Page changes; page name/title flashes ~500 ms in page color; the 4 encoder bars re-label. |
| Turn a dial | That bar highlights, shows value numerically for ~1.2 s then relaxes; last-touched label stays. |
| Hold a step | Step cell highlights; page shows locked-parameter values for that step (wiring view). |
| Hold Shift | Punch-in overlay (12 effect icons x 2 octaves), pressed ones lit. |
| Hold Mixer | Mixer screen; mute states, 4 mixer params (drum grp, synth grp, punch, master). |
| Hold Tempo | Large BPM, swing %, metronome; tap/nudge indicator. |
| Hold Project | Project 1-10 / pattern 1-16 grid; chain (up to 32 patterns); bounce/snapshot progress. |
| Play/Stop/Rec | Transport glyph, playhead movement; REC = red dot. |
| Idle | Dim to ~40% after N s, screen-saver micro-shift (burn-in guard). |

## 3. OP-Z hardware facts relevant to UI

- 16 tracks, 16 steps each, 24 ticks per step; 10 projects x 16 patterns; 14 pattern chains per project (guide) with up to 32 patterns in a chain; 14 step components; 10 mute groups.
- Track order: 1 kick, 2 snare, 3 perc, 4 sample (drum group, 2-note poly), 5 bass (mono), 6 lead (3-note), 7 arp (mono), 8 chord (4-note) (synth group); 9 fx1, 10 fx2, 11 tape, 12 master, 13 perform, 14 module, 15 lights, 16 motion (control tracks).
- **Track colors: not documented by TE in any page reached.** Do not claim official colors. Our proposal is group-based (section 4.1).
- Encoders: four endless dials, green, blue, yellow, red (documented). Each dial controls one parameter per page; up to four pages per track; page LED color differs per page (exact page colors **[unverified]**; Galax-z guesses white/green/purple/orange).
- Parameter pages (page = 4 params, dial order green, blue, yellow, red; the guide chart is flattened so the grouping is inferred but matches the known hardware):

| Track | Page 1 | Page 2 | Page 3 | Page 4 |
|---|---|---|---|---|
| Kick/Snare/Perc/Sample | Pitch, Reverse, Filter, Resonance | Attack, Decay, Sustain, Release | LFO amount, LFO speed, LFO target, LFO shape | FX1 send, FX2 send, Pan, Level |
| Bass/Lead/Chord/Module | Param 1, Param 2, Filter, Resonance | Attack, Decay, Sustain, Release | LFO amount, LFO speed, LFO target, LFO shape | FX1 send, FX2 send, Pan, Level |
| Arp | Param 1, Param 2, Filter, Resonance | Attack, Decay, Sustain, Release | Arp speed, Arp pattern, Arp style, Arp range | FX1 send, FX2 send, Pan, Level |
| FX1/FX2 | Param 1, Param 2, Filter, Resonance | LFO amount, LFO speed, LFO target, LFO shape | n/a | n/a |
| Tape | Speed (coarse), Speed (fine), Filter, Resonance | FX1 send, FX2 send, Pan, Level (listed in flattened chart; **unverified**) | n/a | n/a |
| Master | Chorus, Drive, Filter (yellow+red = combined HP/LP), Resonance | "Motion" listed, unclear | n/a | n/a |
| Lights | Main color, Alt color, Pattern speed, Intensity | DMX knobs 1-4 (p1), knobs 5-8 (p2) | n/a | n/a |
| Perform / Motion | No pages documented (Motion: dials = hue, saturation, brightness, contrast; with Shift: crossfade, zoom, double, woozy) | | | |

- LFO: depth (center = off), rate (left of center tempo-synced 1/64..2/1, right free), destination (8 targets), shape (12; first six free-run, last six retrigger per note).
- Hold Track + dials (all tracks): green = note length (1/64..bar, drone at max), blue = note style (drums: retrig/mono/gate/loop; synths: poly/mono/legato; master: latch/free), yellow = quantize 0-100%, red = portamento 0-100 (dry level on tape/module).
- Synth engines (P1/P2): bow tension/chorus; cluster tone/gravity; digital octave/feedback; electric cross mod/x mod; saw envelope/tone; smooth piano detune/drive; sample crush; uranus osc variation/osc modulation; clean bass tone/feedback; analog osc mix/envelope amount; organ osc algorithm/algorithm tweak; ep algorithm/tone (some boundaries uncertain, per fetch note). FX engines: crush, delay, dist, rymd (amount/cutoff), reverb (decay/tone), chorus-80 (speed/depth).
- Mixer: Mixer button = 2nd index. Four mixer params: drum group gain (tracks 1-4), synth group gain (5-8), punch (master compressor), master gain. Hold Mixer + track key = mute toggle (lit = active). Mixer+Shift = audio-only mute (muted keys light red). 10 mute groups (value keys 1-0), stored per pattern. App mixer: draggable faders, muted fader grey.
- Tempo: 40-200 BPM; green dial = BPM, blue = swing (50% = none), red = metronome level, yellow = metronome sound (click + 5 voices); tap tempo, nudge +/-, lock with Shift; MIDI clock in = external sync (track LEDs blink green in groups of 4).
- Project: 10 projects (hold Project + value keys 1-0), 16 patterns (hold Project + track keys), chain up to 32 patterns, bounce (10 s, max 5; red LED flash if exceeded), snapshot, copy/clear, auto-save by default (manual save mode toggle).
- Step components (hold step + shift... selected with white keys, values on keys 1-0): pulse, pulse hold, multiply, broken chord, velocity/quantize-ish, ramp, portamento, direct/random/sweep group (filter, synth, pan, long variants), tonality, jump, parameter spark, component spark, trigger spark (the guide chart lists ~13; official count 14, labels ambiguous).
- Punch-in effects (Shift + key; low octave = current track, high octave = current group): F duck, F# filter sweep, G loop 1, G# stereo, A loop 2, A# pitch, B follow/echo, C ramp up/fill 1, C# short, D ramp down/fill 2, D# long, E random (12 effects; the TE page's own table lists C# twice, the community wiki disambiguates D# = long). Recorded to the Perform track (13).
- Index-button colors/LED behaviors: blue blink = ready to pair, solid green = paired; battery shown with up to 16 LEDs; purple LED beside a step = micro-timing offset (brighter = further).

## 4. Design system proposal (pure black AMOLED)

### 4.1 Palette

Rules: background strictly `#000000`; every lit pixel should carry information; average lit area < ~15% to save power and avoid burn-in; no large bright fills; saturated colors only for small shapes.

| Role | Hex | Note |
|---|---|---|
| Background | `#000000` | true off |
| Hairline / grid | `#1C1C1C` | separators, empty step outlines |
| Dim 1 (inactive fill) | `#2A2A2A` | empty step cell, unused slot |
| Dim 2 (secondary label) | `#6B6B6B` | secondary text |
| Dim 3 (labels) | `#A8A8A8` | normal labels |
| Ink (primary) | `#F2F2F2` | big numerals, active text; avoid `#FFFFFF` fills |
| Encoder green | `#2EE36F` | dial 1 |
| Encoder blue | `#3D8BFF` | dial 2 |
| Encoder yellow | `#FFD21F` | dial 3 |
| Encoder red | `#FF3B30` | dial 4 |
| Playhead | `#FFFFFF` (small) | |
| Record | `#FF3B30` | pulsing dot |
| Page accents (if needed) | page1 `#F2F2F2`, p2 green, p3 yellow... | **choose after checking real LEDs** |
| Perform/lights/motion/module | purple `#A87CFF`, magenta `#FF4FA3`, cyan `#35D7E8`, warm white `#FFE9B8` | |

Track colors by group (our own, not TE's): drums warm (kick `#FF4A2E`, snare `#FF7A2E`, perc `#FFA52E`, sample `#FFC93F`), synths cool (bass `#2F63FF`, lead `#2F9CFF`, arp `#35C8FF`, chord `#6FE3F0`), fx `#2EE36F` / `#7BE060`, tape `#FFD21F`, master `#F2F2F2`, perform `#FF4FA3`, module `#A87CFF`, lights `#FFE9B8`, motion `#35D7E8`. Rationale: group by hue lets you read group at a glance; neighbours keep contrast >= 3:1 against black (all do) and are distinguishable at ~12 px. Avoid reusing encoder colors as track identity inside the 4-bar area (use track color only for the header chip and graphic; bars use encoder colors).

Low-gray caution: gamma/PWM on small AMOLED panels can flicker or band below ~#101010; keep dim levels >= `#1C1C1C` if visible, else fully off **[hardware-dependent, test]**.

### 4.2 Typography

Recommendation: **a custom bitmap font that we draw ourselves** for everything <= 16 px, plus 1-2 large numeric sizes in the same style.
- Why: pixel-exact on a ~200 ppi panel (536x240 ~ 2.2 in, ~270 ppi class), zero licensing risk, tiny flash cost, no anti-alias blur, perfectly legible geometric look, and avoids imitating TE's proprietary type.
- Sizes: 5x7 caps (small labels, 8 px line), 7x11 (values, 12 px line), 11x17 (title), 20x30 digits-only (BPM/track number). Letterspacing 1 px, uppercase only for labels (TE-like), digits tabular. Draw on an 8-px-friendly grid; all shapes built from straight strokes and quarter circles (geometric, round 0/O).
- Fallback if hand-drawing the lowercase is too costly: rasterize **Jost (OFL, geometric Futura-style)** or **Space Grotesk (OFL)** at build time to 1-bit/4-bit glyph atlases at fixed sizes (e.g. 10, 14, 24, 48 px); hint at build with a TTF tool. Check each font's OFL notice and ship it in `LICENSES/`.
- Do NOT use TE's fonts or lookalikes traced from screenshots.

### 4.3 Iconography principles

Geometric, 1 stroke weight (2 px at 536x240), circles/squares/triangles/lines only, 16x16 and 24x24 sizes, no gradients, filled only for "active". Icons: play (triangle), stop (square), rec (circle), mixer, metronome, screen, project (grid), tracks as short mnemonic caps (KD SD PC SM BS LD AR CH F1 F2 TP MA PF MO LI MT) rather than pictograms. Punch-in effects: 12 tiny abstract waveform glyphs (duck = dip, sweep = diagonal, loop = bracket, stereo = two bars, ramp = stair...).

### 4.4 Layout grids

Base unit 8 px (536 = 67x8, 240 = 30x8; 368 = 46x8, 448 = 56x8). Safe margin 8 px (round corners of AMOLED modules: keep text >= 12 px from corners; **verify the real panel's corner radius**).

**536x240 landscape**
- Header 24 px: `PRJ 01 / PAT 01` left, big BPM + transport glyph center, track chip right.
- Body y=24..200 (176 px).
  - Left graphic panel 176x176 at x=8.
  - Right: page title row (16 px) + 4 encoder rows each 36 px (label 5x7, value 7x11, horizontal bar 160 px) x=192..528.
- Step strip y=208..232: 16 cells 28x16, gap 4 (16x28+15x4=508; margin 14).
- Overlay screens use the whole body.

**368x448 portrait**
- Header 32 (BPM, project/pattern, track chip).
- Graphic panel 352x176.
- Page title 20.
- Encoders as 2x2 cards 172x64 (arc + value + label) or four 352x40 rows (prefer rows: same as landscape code).
- Step strip 2 rows of 8 cells 40x24 (y ~ 400..448 area), playhead outline.

### 4.5 Per-screen wireframes

```
CONNECTION (536x240)            TRACK / INSTRUMENT
+--------------------------+    +--------------------------------------------------+
|                          |    | PRJ01 PAT03    124 >             [05 BASS]       |
|    OP-Z  (dot ring)      |    |+----------+  SOUND                              |
|    SEARCHING / PAIR      |    ||  anim    |  PARAM 1 [======    ] 128  (green)   |
|    hold pair on back     |    ||  graphic |  PARAM 2 [===       ]  64  (blue)    |
|    (blink blue->green)   |    ||  176x176 |  FILTER  [========= ] 200  (yellow)  |
|    USB / BLE status      |    ||          |  RESO    [=         ]  20  (red)     |
+--------------------------+    |+----------+                                      |
                                | [][][][][][][][] [][][][][][][][]  steps          |
                                +--------------------------------------------------+
```

- **Connection**: black screen, small ring of 8 dots rotating slowly (searching), solid ring (connected), cross (lost). One line status. No animation when connected.
- **Track view**: as above. Header chip color = track color; page name shown top right of bars (e.g. `1/4 SOUND`), page dots. ENVELOPE page: bars replaced by ADSR curve + the 4 values; LFO page: curve with phase dot; SEND page: mini FX1/FX2 + pan + level meters.
- **Sequencer (16 steps)**: strip under every track view; also full screen "grid" (16 steps x up to 4 notes) when Shift held or step held: held step shows its parameter locks and step components (wiring view). Active step = track color filled 28x16, playhead = white 2 px underline; micro-timing = small purple tick.
- **Mixer** (hold Mixer): 16 narrow vertical meters (20 px wide each -> 16x28 = 448 px) colored by group, mute = grey outline with red cap if audio-only mute; 4 labelled rotary/bars for drum group, synth group, punch, master on the right. At 536 px width: meters 16x24 + gap 4, fits with 4 bars below.
- **Project/pattern** (hold Project): 16 pattern tiles (8x2 grid of 56x40) with current/active outlined in ink, chain numbers listed; project number 1-10 big on the left; bounce/snapshot progress bar in ink.
- **Tempo** (hold Tempo): giant BPM, swing %, metronome level/sound, tap pulse.
- **Effects** (FX1/FX2 tracks): engine name, 4 param bars, LFO curve, small "send" list showing which tracks feed it.
- **Performance**: 2 rows of 12 effect glyphs (low octave = track, high octave = group), pressed glyphs lit, recorded step markers.
- Tape: two reels + buffer window; Master: key/mode + chord line + filter curve; Module: 16 mini CC bars; Lights: 16 small color squares; Motion: roll/slot grid 24 with current slot lit.

### 4.6 Animation guidelines (restrained)

- Max 30 fps, usually event-driven; idle = nearly static. Time constants: page change flash 500 ms, track switch 120 ms crossfade or instant cut, value highlight fade 1.2 s, playhead = step jump (no sliding).
- Motion tied to musical events only (triggers, playhead, LFO phase); ease-out, no bounce.
- Dim to 40% after 30 s idle; pixel-shift 1 px every minute; screen off after long idle, wake on any state change.
- Burn-in: avoid static bright elements; header uses dim greys, accents only on small areas.

### 4.7 What to avoid

Proprietary TE fonts/icons/logos, traced graphics; gray backgrounds; long gradients and glow (cost power and blur low-res); thin 1-px bright lines on bright; relying on color alone (always label); animation on every trigger across all 16 tracks at once; dense text smaller than 5x7; unverified claims about TE's colors in marketing/docs; portrait text smaller than landscape (keep same logical sizes).

## 5. Instrument graphic ideas (original, geometric)

Each graphic lives in the 176x176 panel, uses the track color + ink, driven by track triggers and the first parameters (P1/P2, filter, envelope).

| Type | Idea |
|---|---|
| Kick | Concentric circle that pulses outward on trigger; size ~ pitch; ring thickness ~ decay. A single dot orbits at tempo. |
| Snare | Square that shatters into 4-8 short line segments flying outward, randomized by P2; segments fade with decay. |
| Perc | Small cluster of 3-5 dots that scatter/hop on each hit, positions seeded from pitch. |
| Sample | Waveform of the loaded kit sound (or a stylized wave), a cursor line at playback; reverse flips direction. |
| Bass | Wide sine/triangle cross-section scrolling slowly, amplitude ~ level, thickness ~ filter. |
| Lead | Thin-line glide path with note marker rising/falling with pitch; envelope ADSR as an outline dot trail. |
| Arp | Polygon (3-8 sides by arp range) with a runner dot hopping vertices at arp speed. |
| Chord | Stacked horizontal bars (one per voice, up to 4) lit per held note, width = envelope. |
| FX1/FX2 | Engine-specific: delay = repeating fading echoes of a dot; reverb = expanding rings; dist = clipped sine; crush = stair-stepped sine; chorus = two detuned sines. |
| Tape | Two reels rotating with tape speed (stop = decelerate), buffer window bar showing loop start/length. |
| Master | Key wheel (12 notes on a circle) with the current key/mode highlighted and chord chips; HP/LP curve underneath. |
| Perform | 12-cell effect icons, active ones brighten and a ripple line sweeps. |
| Module | 16 vertical CC ticks, or a connector glyph (ZM-1/2/4 icon from letters) with signal dots. |
| Lights | 4x4 or 1x16 squares showing predicted color, with a scrolling pattern; label "simulated". |
| Motion | Slot grid 6x4 (24) with current slot box, plus a crossfade bar and hue swatch. |

Idea set: all graphics are cheap vector ops (circles, lines, polygons) suitable for a software renderer on an ESP32-class MCU; avoid per-pixel shaders.

## 6. Open questions

1. Collect real app screenshots (see section 0).
2. Confirm page LED colors per page on the hardware (record a short video of Shift taps on tracks).
3. Confirm tape/master/lights page layouts on the hardware or in the app.
4. Confirm panel corner radius, gamma behavior at low gray, and whether 536x240 uses a safe-area inset.
5. Decide bitmap vs OFL font after a 5x7 / 7x11 prototype render on the real panel.
