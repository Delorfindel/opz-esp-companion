# Development

## Setup

On macOS, with the Xcode Command Line Tools and Homebrew:

```sh
make bootstrap       # CMake, Ninja, SDL2, ESP-IDF v5.5.6 in .toolchain/, upstream references
make build-desktop   # needs only CMake, Ninja and SDL2
make run-simulator   # SIZE=480x255 previews the layout of the 1.9" panel
make test
make test-asan
make capture-screenshots
```

`make capture-screenshots` writes to `out/screenshots/` at 536×240, 368×448 and 600×450. The `virtual-opz/` images
come from a scripted session over BLE-MIDI packets. The `fixtures/` images come from the renderer states used by the
golden image tests. The C6 uses a different line rasterizer, covered by its own test (`c6_ui`).

## Simulator

The keyboard operates the virtual OP-Z: number row for tracks, arrows for the encoders, Tab for the parameter page,
Space for playback, Backspace for recording. Hold M for mixer, P for project, T for tempo, K for the track overview.
B drops and restores the virtual BLE link. See [all controls and scenario commands](testing.md).

```sh
./build/platform/desktop/opz_sim --scenario tests/scenarios/06_playback.scn \
  --headless-frames 760 --every 250 --out out/playback
```

### With a real OP-Z over USB

Connect the OP-Z to the Mac in normal instrument mode and close any other OP-Z companion app:

```sh
make build-desktop
./build/platform/desktop/opz_sim --usb
```

Change tracks, pages or playback on the OP-Z. Esc closes the window. `--usb-check 12` runs a timed check without a
window, prints diagnostics and succeeds if the bank is synchronized at the end.

## Firmware

| Board | Build | Flash | Logs |
|---|---|---|---|
| XIAO ESP32-C6 | `make build-c6` | `make flash-c6 PORT=...` | `make monitor-c6 PORT=...` |
| ESP32-S3 boards | `make build-firmware` | `make flash-firmware PORT=...` | `make monitor PORT=...` |

`make menuconfig-c6` changes the brightness, the rotation and the diagnostics of the C6 build. For the S3, run
`idf.py menuconfig` in `firmware/`, where you also pick the board. Each target has its own build directory, settings
and partition table. The merged image for address `0x0` is `opz_companion_merged.bin` in `firmware/build-c6/` or
`firmware/build/`. The C6 app uses the upper 2 MiB of flash for project snapshots.

On a system without `make bootstrap`, install
[ESP-IDF v5.5.6](https://docs.espressif.com/projects/esp-idf/en/v5.5.6/esp32c6/get-started/) yourself (not tested):

```sh
cd firmware
idf.py -B build-c6 -DIDF_TARGET=esp32c6 -DSDKCONFIG="$PWD/sdkconfig.c6" -p PORT flash
```

## Diagrams

The diagrams of the README are drawn in `docs/diagrams/*.html`. Edit the HTML file, then save its `<svg>` as a PNG at
twice its size in `docs/images/`.

## Repository

| Path | Contents |
|---|---|
| `core/` | Portable C++17 BLE-MIDI framing, MIDI, SysEx, StateSync and pattern bank |
| `ui/` | Context router and RGB565 renderer shared by the simulator and firmware |
| `firmware/` | ESP-IDF app, NimBLE central, board configuration and display drivers |
| `sim/virtual/` | Deterministic C++ port of the upstream virtual OP-Z |
| `platform/desktop/` | SDL2 simulator with a macOS USB MIDI mode and two headless capture tools |
| `tests/` | Unit, integration and visual tests, upstream fixtures and scenario scripts |
| `tools/` | Bootstrap, reference checkout, fixture import, font and icon generation |
| `design/` | FigCraft mockups of the screens |
| `docs/research/` | Notes written before the implementation. They may be out of date |
