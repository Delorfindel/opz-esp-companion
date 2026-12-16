# Testing

## Run everything

```sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
./build/opz_core_tests            # unit
./build/opz_ui_tests              # UI unit
./build/opz_integration_tests     # Companion <-> virtual OP-Z (this document)
ctest --test-dir build
```

Sanitizers: `make test-asan`, or configure with `cmake -S . -B build-asan -G Ninja -DOPZ_SANITIZE=ON -DOPZ_BUILD_SDL=OFF -DCMAKE_BUILD_TYPE=RelWithDebInfo`
then build and run the same executables. For races (there is no global mutable state in `core/`, `sim/`; see the note on the
glyph table below) build with `-DCMAKE_CXX_FLAGS=-fsanitize=thread -DCMAKE_EXE_LINKER_FLAGS=-fsanitize=thread` and run
`./opz_integration_tests -tc="isolation*"`.

Useful: `OPZ_SOAK_SECONDS=60 ./opz_integration_tests -tc="soak*"` shortens the soak; `-tc="scenarios*"` runs only the scenarios.
A Release (or RelWithDebInfo) build is advised: the default unoptimised build takes about 50 s for the integration tests.

## Layers

| Layer | Where | What it proves |
|---|---|---|
| Unit | `tests/core`, `tests/ui` | Parsers, inflate, bank/panel model, `$02` edits, router, canvas. Byte-exact goldens from upstream fixtures. |
| Virtual device | `tests/integration/test_virtual_opz.cpp` | The double itself: pack7 and frame bytes equal upstream's; the compressor reproduces the recorded OP-FREE bank stream byte for byte; every compression mode inflates with the engine's inflater; session / ack / `$08` / expiry rules; the exact bytes of every instrument action. |
| Scenarios | `tests/scenarios/*.scn` run by `test_scenarios.cpp` | 34 scripts, each run over BLE MTU 23, BLE MTU 185 with random packet sizes, plain MIDI, and plain MIDI in 1-byte chunks (scripts marked `config fixed` run once with their own transport): semantic assertions on `Companion::state()`, the UI model and the routed screen. |
| Outgoing audit | `test_scenarios.cpp`, `test_robustness.cpp` | Every host frame the Companion sent in every scenario and soak has id in {00, 08, 0B, 0F}. |
| Fault / determinism | `test_robustness.cpp` | Seeded fault injection is repeatable and really injects; delayed (reordered) packets are survived. |
| Isolation | `test_robustness.cpp` | 8 independent sessions (with UI, different seeds/transports/faults) on 8 threads all converge; their histories differ. |
| Fuzz | `test_robustness.cpp` | 4000 random frames / MIDI bytes / BLE packets thrown at a connected session; it converges afterwards (run under ASan). |
| Soak | `test_robustness.cpp` | 10 virtual minutes of random use (tracks, knobs, keys, mutes, edits, pattern replacement, pattern/project switches, play/stop, tempo, notes, lost edits, link drops) with faults at MTU 23. See below. |
| UI | `test_ui.cpp` | Real `ui::Ui` over a live session: renders, `update()` returns true on change and false when idle, routed screen for every track type and held key (mixer > project > tempo > track > step), leaves the instrument screens when the link drops, other framebuffer sizes. |
| Simulator | `opz_sim --headless-frames` | End to end through the SDL front end's code path: scenario -> PNGs. |
| Visual | `tests/visual/test_visual.cpp`, `make capture-screenshots` | Golden hashes for 39 fixture states at each of three sizes. A second capture tool runs a 27-stop virtual OP-Z session through BLE-MIDI and saves the real renderer output. |

### The soak assertion

After the random phase the faults are switched off, the link restored, one type-2 edit forces a refetch (a lost `$0E` or the tail
of a `$02` burst cannot be detected by the protocol itself), every panel control is exercised once, and 45 virtual seconds pass.
Then: phase Connected, **the Companion's bank equals the virtual OP-Z's bank byte for byte**, and the panel state (track, page,
playing, recording, keys, held step, 16 mixer levels) equals the device's.

Two runs: 1% faults at MTU 23 (seed 42; availability is only ~6% because any lost or corrupt part restarts a 25+ part transfer and a
1% loss per 20-byte packet makes a clean transfer rare, so the test asserts recovery) and 0.05% (seed 43; the test also
asserts that the device spends most of the time connected).

## Scenario DSL

```
# name: ...           # description: ...         (comments; these two are metadata)
config mtu 23 | mode ble|plain | plainchunk N | randommtu | seed N | tempo N | latency S | jitter S
       project N | pattern N | transfer ID | bumptransfer | compression fixed|stored|mixed | bank recorded
       fixed | tail SECONDS
at 12.5 <command>             do it at that virtual time
at 12.5 expect <check>        check exactly then
expect <check>                (bare) check just before the next `at` line runs, or at the end (after `tail`, default 2 s)
```

Tracks are `0`-`15` or `kick snare perc sample bass lead arp chord fx1 fx2 tape master perform module lights motion`; params are
`0`-`17` or `p1 p2 attack decay sustain release fx1 fx2 filter resonance pan level portamento lfo_depth lfo_speed lfo_value lfo_shape note_style`.
Tracks are 0-based like the state.

Commands: `link up|down|searching`, `track T [octave]`, `page N`, `play`, `stop`, `hold mixer|project|tempo|track|screen on|off`,
`shift on|off`, `holdstep S|none`, `rec on|off`, `knob T P V`, `burst knob T P FROM TO COUNT [INTERVAL]`, `mixer T V`,
`mute T off|audio|mute`, `step T S NOTE [VEL [SLOT]]`, `clearstep T S`, `replace P`, `pattern P`, `project P`, `tempo BPM`,
`note T N [VEL [SECONDS]]`, `loseedit`, `edits begin|end`, `fault down|up|both drop X corrupt X dup X delay X`, `fault all P`,
`fault off`, `mtu N`, `mode ble|plain`, `raw HEX...` (`7f*1500` repeats a byte), `frame ID HEX...`, `rawble HEX...`,
`ackstall on|off`, `deaf on|off`, `corruptbank [N]`, `mark`.

Checks: `phase NAME`, `track N`, `octave N`, `playing on|off`, `page N`, `heldstep N|none`, `shift|rec on|off`,
`key mixer|project|tempo|track|screen on|off`, `level T V`, `sound T P V`, `banksound T P V`, `mute T off|audio|mute`,
`step T S notes N`, `step T S note N`, `pattern N`, `project N`, `bankaddress N`, `tempo N`, `bankvalid yes|no`, `live yes|no`,
`bank match|differs`, `midi valid`, `midi channel T N`, `playhead T S [TOL]`, `follows [TOL]` (replica playhead equals the device's
on all tracks), `moved`, `idle` (against `mark`), `noteon T [NOTE]`, `stat NAME OP N` (`framesIn framesOut unknownFrames malformedFrames
banksReceived bankRequests refetches editsApplied partsReceived revision bankRevision`), `device banksent|bankstarts|live|hostframes OP N`,
`ui rendered|phase N|live y|playing y|recording y|track N|page N|key K y|screen NAME`.

`opz_sim --scenario FILE` runs a script in real time (window) or with `--headless-frames N --out DIR`. `ui screen` checks the screen
selected by the renderer in both `opz_sim` and the integration tests. A headless frame limit preserves any failures
and outgoing-message audit results collected before the limit.

## `opz_sim`

```
opz_sim [--size WxH] [--scale X] [--mtu N] [--mode ble|plain] [--seed N] [--faults P] [--speed X] [--bank recorded] [--scenario FILE]
        [--headless-frames N --out DIR [--every K]]
```
The window shows exactly the device framebuffer (default 536x240, x2). The keyboard drives the **virtual OP-Z**, never the UI. Keys
are physical QWERTY positions; the full list is printed at the top of `platform/desktop/sim/main.cpp`:
`1..0 - =` tracks 1-12, `Q W E R` tracks 13-16 (Alt + key: hold step), arrows or `A S D F / Z X C V` encoders, `Tab` page,
`Left Shift` SHIFT, `Space` play/stop, `Backspace` record, hold `M`/`P`/`T`/`K`/`J` mixer/project/tempo/track/screen keys,
`B` link drop/reconnect, `G` mute cycle, `N` note, `[ ]` pattern, `; '` project, `F2 F3` tempo, `F5` 1% faults, `F6` replace pattern,
`F7` lose an edit, `F8` random mixer level. With `--headless-frames` no window or display is needed (CI): it runs the given scenario
or a built-in demo and writes `frame_NNNNN.png` every K frames plus `final.png`.

## Verified vs assumed

Verified against independent data: SysEx framing and the hello/`$01` frames (upstream hex), the fixed-Huffman compressor (byte-equal to the
recorded OP-FREE stream), inflate of every compression mode, `$02` record layout (equals galaxz-fakeopz's scripted record), the bank-gating
protocol rules (OP-FREE/Galax-z behaviour). The Companion's bank equality with the unit's after sync, edits, refetch, link loss and faults.

**Assumed** (see [virtual-opz.md](virtual-opz.md); tests that depend on them say so in their header): knob turn -> `$0E`; `$07` on
pattern/project change; `$0C` re-sent on tempo change; held-key bits in `$06` (OS code only); `FA`/`FC` on play/stop; contents of
`$04 $11 $14`; note emission while playing; session timeout boundary; any BLE timing; faults at the stated rates.

Nothing here proves behaviour on a real unit. First hardware session checklist: capture a knob turn (`$0E` or `$02`?), a pattern switch,
a held mixer key, the packetisation of one bank part, and one complete bank transfer time.

The glyph lookup uses a thread-safe function-local static. The isolation test renders eight independent sessions on separate
threads. Under heavy packet loss, a missing part restarts the whole bank transfer.
