# Status

Updated 2026-12-16.

## Confirmed on hardware

| What | Where | Evidence |
|---|---|---|
| Full project sync over BLE | XIAO ESP32-C6, stock OP-Z, 2026-12-14 | 342,272 bytes verified, no retry ([bench notes](hardware.md#c6-bench-check)) |
| ST7789 picture, colours and top bar | XIAO ESP32-C6 | Checked on the panel |
| Frame rate | XIAO ESP32-C6 | 30 FPS while searching, 22 to 25 on the KICK page |
| Power: USB-C from the OP-Z, USB-C charger, expansion bay | Stock OP-Z | In real use. No current measured |
| Full project sync over USB | macOS simulator, stock OP-Z, 2026-12-12 | 18 parts in 0.36 s, no malformed frame |

## Not confirmed yet

- Reconnection with a stored bond after a power cycle of either device.
- Pairing without the button on the back of the OP-Z.
- Long sessions, sustained playback and flash wear on the C6.
- Every context screen with real key events. See the [protocol coverage](protocol.md).
- Power from a separate LiPo cell. The maximum current of the bay is not measured.
- Both ESP32-S3 boards. They build, but have not run.

Use the [validation checklist](hardware-validation-checklist.md) to record a bench session.

## Out of scope for now

- Data over USB or through the expansion bay. The C6 has no USB host or MIDI device mode.
- Plug and sample names. The numeric plug ID is shown when available.
- Any edit sent to the OP-Z.
