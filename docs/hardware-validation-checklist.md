# Hardware validation checklist

For the first run on a physical board with a real OP-Z. Sections A-C were written for the Waveshare
ESP32-S3-AMOLED-1.91; section X replaces A for the XIAO boards with the ST7789 (the PSRAM and 2/3 filter notes apply to the S3 only). Record each result
in the table at the end (or a copy of it): date, firmware git hash, board serial/lot, measured value, pass/fail.
Enable `OPZ_DIAGNOSTICS` for measurements (log line every 2 s: fps, frame ms, flush ms, heap, PSRAM, BLE packets, MTU, drops, battery mV).
The TE app (and any other BLE MIDI central) must be closed on every device that could grab the OP-Z.

## A. Board and display

| # | Step | Expected | Record |
|---|---|---|---|
| A1 | Flash `opz_companion_merged.bin` at 0x0, open the monitor | Boot log, "free heap/PSRAM" line; PSRAM about 8 MB free before allocations; no panic/reset loop | PSRAM free, heap free |
| A2 | Display init | Screen turns on, no garbage; init takes < 1 s | |
| A3 | Orientation | Text readable, top-left at the corner next to the USB-C side as in the sim; if rotated/mirrored try MADCTL `0x30/0x50/0xA0` in `BOARD_LCD_MADCTL` | final MADCTL |
| A4 | Colors | Red, green, blue, white test fills (temporary) show correct colors; wrong colors means byte order or RGB/BGR (`rgb_ele_order`) | |
| A5 | Byte order | Anti-aliased text has no color fringing/noise | |
| A6 | Alignment | Partial updates (one animating widget) leave no stripes, shifted rows, or one-pixel seams at dirty-rect edges | |
| A7 | Full-frame flush time | `flushMs` for a full redraw; expect about 13-20 ms at 40 MHz | ms |
| A8 | QSPI clock | Raise `BOARD_LCD_CLK_HZ` to 60, then 80 MHz; look for noise/tearing/color errors | max stable MHz |
| A9 | Brightness | Test 20, 100, 160, 255 via `CONFIG_OPZ_BRIGHTNESS`; command `0x51` one byte works, no flashing | |
| A10 | PSRAM stability | Run 30 min with BLE linked at 240 MHz: no resets, no heap errors | |

## X. XIAO + ST7789

Wiring and power: [hardware.md](hardware.md#xiao-esp32-s3--19-st7789).

| # | Step | Expected | Record |
|---|---|---|---|
| X1 | Flash over USB-C, `make monitor` | Boot log, PSRAM about 8 MB | |
| X2 | Display init | Backlight comes on after a black frame, no garbage | |
| X3 | Orientation | Text upright. Upside down: `OPZ_LCD_FLIP`. Mirrored: swap the `mirror` arguments in `display.c` | final setting |
| X4 | Offset | No noise band at the top or bottom edge; if shifted, adjust `BOARD_LCD_GAP` (35) | |
| X5 | Colours | Green readouts green, orange accent orange. Red/blue swapped: `BOARD_LCD_BGR` 1. Negative image: `BOARD_LCD_INVERT` 0 | |
| X6 | Legibility | The smallest labels stay readable at arm's length (1.5x render filtered to 320x170) | |
| X7 | Flush time | With `OPZ_DIAGNOSTICS`, switch screens repeatedly (full redraws): `flushMs` includes the 2/3 filter and the SPI transfer (21.8 ms at 40 MHz); idle and partial frames lower the average. Then try 60 and 80 MHz | max stable MHz |
| X8 | BLE without a button | Fresh board (no bond): BLE on at the OP-Z, no back button. Does it connect? | yes / needs button once |

## B. BLE and OP-Z

| # | Step | Expected | Record |
|---|---|---|---|
| B1 | Discovery | With OP-Z BLE on, device finds it (name "OP-Z" and/or MIDI service UUID); log shows scan result | adv name, UUID in adv or scan response |
| B2 | Pairing | Press the back button on the OP-Z (blinking blue); companion connects, LED turns solid green | needed encryption? bonding? |
| B3 | Bond persistence | Power-cycle the companion: reconnects without the button | |
| B4 | Reconnect | Power-cycle the OP-Z / walk out of range and back: link recovers, UI leaves instrument screens on loss | time to recover |
| B5 | Negotiated link | MTU, connection interval, data length from diagnostics/log | MTU, interval ms |
| B6 | Session coexistence | TE app closed everywhere: companion syncs. Open the TE app while connected: expect the OP-Z to prefer one link; record which wins | behavior |
| B7 | Bank transfer | Time from Linked to bank valid (`SyncStats.lastBankSeconds`); progress shown on the connection screen | seconds |
| B8 | Queue overflow | `drops` stays 0 during the transfer. If > 0, the app restarts the session (log "queue overflow"); raise slots or fix | drops |
| B9 | Live edits | Change a parameter, a step, the tempo, the pattern on the OP-Z: UI follows within about 100 ms; no stale values after refetch | latency |
| B10 | Panel context | Hold MIXER/PROJECT/TEMPO/TRACK keys, hold a step: router shows matching screen (unverified `$06` key bits) | which work |
| B11 | Playhead | Record audio of the OP-Z and screen (phone video at 60 fps): playhead step vs audible beat; drift over 5 min and across tempo changes | offset ms, drift |
| B12 | Idle behavior | No OP-Z activity: no redraws, CPU mostly idle (diagnostics fps 0) | |

## C. Power, thermal, endurance

| # | Step | Expected | Record |
|---|---|---|---|
| C1 | Battery ADC (Waveshare only; XIAO has no sense) | Compare `battery_millivolts()` with a multimeter at 3.3, 3.7, 4.1 V; fix `BOARD_BAT_DIVIDER` | measured vs reported |
| C2 | Charging | Plug USB with battery: charge LED on. Waveshare: ADC rises. XIAO: measure BAT with a multimeter before and after 30 min | |
| C3 | Current | USB current meter: idle linked, animating, full brightness | mA |
| C4 | Thermal | 1 h animating at 240 MHz: case/board temperature, no throttling or resets | deg C |
| C5 | Burn-in | Static elements on black: check brightness cap and dimming policy after 8 h; avoid static high-brightness UI | |
| C6 | Frame timing | Diagnostics: `frameMs` (render), `flushMs`, fps while animating; target render < 10 ms, 30+ fps | ms, fps |
| C7 | Soak | 24 h with the OP-Z playing: heap and PSRAM free stable, no reconnect loops | min free heap |

## Results

| Date | FW hash | ID | Result | Notes |
|---|---|---|---|---|
| | | | | |
