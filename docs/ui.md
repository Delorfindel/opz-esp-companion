# AMOLED UI

The desktop and ESP32-S3 render the same RGB565 framebuffer. `buildModel` reads the companion state,
`Router` chooses the screen, and the screen draws it from the semantic model. The FigCraft Noir study in
`design/OP-Z Companion AMOLED Noir.figcraft` sets the layout and illustration direction.

## Palette

The [OP-Z parameter guide](https://teenage.engineering/guides/op-z/parameter-pages) identifies the four dials
as green, blue, yellow and red. The AMOLED UI uses green (`#00ED95`), blue (`#698EFF`), yellow
(`#FFD21F`) and the requested orange-red accent (`#FF6238`) in that order. The OP-1 original remains
the visual reference for the typography and line art. The numeric values are sRGB design choices rendered
in RGB565.
The background is `#000000`. Violet marks parameter locks, warm white marks step components or audio mute,
and the reference pink-red `#FF3A5D` marks recording or link loss.

## Typography and layout

The mockup uses Univers Next Pro. The C++ renderer uses compact antialiased Inter atlases under the OFL,
with 14 px cap-height labels and lighter readouts. Large numerals use a separate higher-resolution atlas.
The diagnostics overlay uses the earlier 1× Galax-z 5×7 glyphs.

Wide screens place artwork next to two columns of encoder readouts. Portrait screens stack the artwork
above the readouts and split the sequence strip into two rows. The three capture targets are
536×240, 368×448 and 600×450. The transport header shows the selected track or view, project and pattern, BPM,
playback and recording. Temporary screens keep their existing physical-key routing.

## Screens

- **Instrument** displays the selected track, the active parameter page, raw encoder
  values and a 16-step strip. The ADSR uses cubic segments with separate attack, decay, sustain and release
  colours. Its times are relative to the raw StateSync values. LFO depth, rate and shape drive a schematic
  waveform. The Send page maps the four encoder values to four branches. Four page marks sit above the
  page name. The marks and the name take the page LED colour from OP-Z guide chart 4.3: SOUND white,
  ENVELOPE green, LFO purple, SEND yellow and ARP blue. There is no top bar: the track icon, name and page
  (same display face, vertical page marks on its left) head the illustration column. On landscape screens the
  four encoders stack in a narrow right column (name left, value right, a plain progress bar under them),
  with no separator line. Bipolar values (pan) fill from the centre.
- The sequencer strip follows the app: numbered cells in groups of four, one dot per step, a yellow frame on
  the playing step, then step count, step length and their sum in sixteenths. It is off by default
  (`kStepStrip` in `ui/src/theme/theme.h`) to leave the small screen to the instrument.
- Other screens show their name top left. A blinking record mark appears top right while recording.
  Tempo and project/pattern numbers appear on the Tempo and Project screens only.
- The held-step screen shows the 14 step components with the app's icons, in OP-Z manual order. It opens
  only after a step is held for 0.6 s (a tap that toggles a step never shows it) and closes on release.
- Holding TRACK (the OP-Z track menu, guide 5.1) keeps the track screen and swaps the page for TRACK: note
  length, note style, quantize and portamento on the four dials (DRY LEVEL on tape and module; raw bytes;
  note length and quantize come from the track record). Holding SCREEN shows the 16×16 track grid.
- Tracks are identified by the OP-Z app track icons (header, mixer, track grid and FX sends). See
  `docs/UPSTREAM.md` for their provenance and licence.
- **Track illustrations** use geometric drums, sample grains, a harmonic surface, an arp pitch path (programmed steps, else a schematic run from the ARP page: speed sets the note count, range the octave levels, pattern the direction; the bucket mapping is ours, not decoded). On the ARP page, PATTERN reads MANUAL, UP, DOWN, UP/DOWN, DOWN/UP or RANDOM from six equal bands of the raw byte (same mapping, unverified), chord
  voices, tape reels, a schematic module and schematic Lights/Motion. Sound values and note events drive the
  drawings. They represent instrument state at a glance. StateSync supplies no audio samples.
- **Tracks and Step** show the 16×16 pattern, selected lane, playhead, held-step notes, velocities, step
  components and locks. **Mixer** shows configured gain with separate note-activity dots and mute markers.
- **Project and Tempo** show the pattern bank, current selection, BPM, beat and swing. Swing displays
  `50%` at the neutral raw value of 127 and `RAW n` elsewhere.
- **Effects, Master and Performance** show sends per source track, a filter contour, and inferred
  performance-pad activity with last note and velocity.
- **Connection** shows the scan, link and bank-transfer stages, with a segmented progress indicator and
  a dedicated colour for a stalled or lost link.

Unknown parameter pages, gains, tempo and bank data use placeholders. The bank provides pattern data when
its project matches the active project. Parameter labels and page mappings follow the upstream conventions
listed in [the protocol coverage matrix](protocol.md).

A change starts a short fade and the renderer hashes dirty row bands for upload. Readouts and illustrations
use bounded stack or static data. Desktop capture times and an ESP32-S3 cross-build verify the software
path. Colour calibration, legibility and rendering time need measurements on the AMOLED board.
