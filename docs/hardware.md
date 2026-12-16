# Hardware

Use `make build-c6` for the C6. For the two S3 boards, pick one in `idf.py menuconfig` -> OP-Z Companion -> Display board.
Every pin and panel constant lives in `firmware/components/board/include/board_config.h`.

| Board | Status |
|---|---|
| **Seeed Studio XIAO ESP32-C6** + 1.9" IPS module (ST7789, 170x320, 4-wire SPI) | Recommended. Live OP-Z bank sync verified, display confirmed on the panel |
| Seeed Studio XIAO ESP32-S3 + the same module | Builds; bench test pending |
| Waveshare ESP32-S3-AMOLED-1.91 (non-touch, SKU 28872) | Alternative, see below. Builds; bench test pending |

## XIAO ESP32-C6

The [Seeed pinout and antenna instructions](https://wiki.seeedstudio.com/xiao_esp32c6_getting_started/)
map the display pads to different GPIOs than the S3. RES is on D2 here and on D3 on the S3,
where D2 is a strapping pin. GPIO3 and GPIO14 select the onboard ceramic antenna.
Use 3V3 and GND for the same ST7789 module described below. Keep USB-C for power, flashing and logs.

| ST7789 | SCL | SDA | RES | DC | CS | BLK |
|---|---|---|---|---|---|---|
| XIAO pad | D8 | D10 | D2 | D9 | D1 | D0 |
| C6 GPIO | 19 | 18 | 2 | 20 | 1 | 0 |

### C6 bench check

Use `make flash-c6 C6_REPLAY=ON PORT=/dev/cu.usbmodemXXXX` for a test image.
At boot, before BLE starts, it feeds the recorded StateSync fixture to the engine, edits all
16 patterns and repeats the transfer with a bad checksum. Look for `PASS: full bank, all 16 edits,
corrupt snapshot rejected` over USB serial at 115200 baud. Reflash with `make flash-c6 PORT=...`
to remove the test. The test writes to the banks partition on each boot.

On 2026-12-14, esptool identified an ESP32-C6FH4 rev 0.2 with 4 MB flash. With ESP-IDF
v5.5.6, the board verified 342,272 bytes from 4,457 compressed bytes in 26 parts. The first
fixture pass took 329 ms without radio transport. The invalid refresh preserved all edits.
The normal build occupied 851,264 bytes of the 1,966,080-byte app partition. During a short
BLE scan the minimum free internal heap was 139,712 bytes, with zero PSRAM. The search
animation sustained about 7.5 FPS including SPI writes, below the 30 FPS cap.
No panel was connected for that initial measurement. The write-only driver cannot detect an absent panel.

Later on the same day with the ST7789 connected, the display worked.
With the [peer MTU handler](ble.md#sdkconfig) enabled, the C6 verified a live OP-Z bank
(3,012 compressed bytes, 342,272 decoded) in 2.01 seconds with no retries. This is one project,
not a duration guarantee. The link stayed up for over three minutes until the next flash.
Bond reuse, long-term wear and sustained playback still need separate checks.

With the C6 stroke cache and integer rasterizer, the search animation reached 21–22 FPS
and minimum free internal heap was 126,612 bytes. A second live bank (3,021 compressed bytes)
verified in 0.73 seconds. Unchanged flash sectors skip erase/write, so different transfers
are not a renderer benchmark. The serial `last paint` value measures the latest changed
frame in microseconds, including filtering and SPI. It stays constant while idle.

## XIAO ESP32-S3 + 1.9" ST7789

The XIAO ESP32-S3 has an ESP32-S3R8 (8 MB octal PSRAM), 8 MB flash and one USB-C port on the native
USB pins. The plain XIAO and the Sense variant both work. The display module is the common blue
"1.9inch IPS Module": 170x320, ST7789, 4-wire SPI, 8-pin header `GND VCC SCL SDA RES DC CS BLK`.

### Wiring

| Module pin | XIAO pad | GPIO | Role |
|---|---|---|---|
| GND | GND | | |
| VCC | 3V3 | | 3.3 V supply |
| SCL | D8 | 7 | SPI clock |
| SDA | D10 | 9 | SPI MOSI |
| RES | D3 | 4 | Reset |
| DC | D9 | 8 | Data/command |
| CS | D1 | 2 | Chip select |
| BLK | D0 | 1 | Backlight PWM. On this module BLK drives the Q1 transistor, so the GPIO carries no LED current |

D4/D5 (I2C), D6/D7 (UART0 TX/RX) and D2 stay free. D2 (GPIO3) is a strapping pin, so it is kept off the display lines.

### Display

| Item | Value |
|---|---|
| Controller | ST7789, Espressif's built-in `esp_lcd` driver |
| Panel | 170x320 portrait, shown in landscape as 320x170 (swap XY + mirror X) |
| Offset | The 170 visible lines start at 35 in the controller's 240 (`BOARD_LCD_GAP`) |
| Colours | IPS: inversion on (`BOARD_LCD_INVERT`). Red and blue swapped: set `BOARD_LCD_BGR` to 1 |
| Upside down | menuconfig -> `OPZ_LCD_FLIP` (mirror Y instead of X) |
| Bus | SPI2, 40 MHz (`BOARD_LCD_CLK_HZ`; 60-80 MHz may work with short wires) |
| Brightness | LEDC PWM on BLK, 20 kHz, `CONFIG_OPZ_BRIGHTNESS`. Off until the first black frame is sent |
| Rendering | The UI renders at 480x255, then `ui::downscale2of3` box-filters it to 320x170 |

The 1.9" panel is about the same physical size as the 536x240 reference AMOLED but has 62 % of its
pixel density. Rendering at 1.5x and filtering down keeps the reference layout at its real size, with
anti-aliased text, instead of a second layout. Preview it with `make run-simulator SIZE=480x255`.

Full-frame SPI transfer at 40 MHz: 320x170x2 bytes = 21.8 ms (estimate), plus the 2/3 filter. Dirty rows only are sent.

Switching boards: the generated `firmware/sdkconfig` keeps the old flash size (16 MB for Waveshare). An 8 MB
XIAO then fails flash initialisation at boot. Delete `firmware/sdkconfig` (and `firmware/build`) before
the first XIAO build, or check `Serial flasher config -> Flash size` = 8 MB in menuconfig.

### USB-C: power, flashing and logs

The USB-C port powers the XIAO and carries the USB serial console (flashing, `make monitor`). It never
powers or talks to the OP-Z: the OP-Z link is BLE only. The XIAO never sources 5 V.
The [README](../README.md#step-4-choose-how-to-power-it) lists the ways to power the board.

### Battery

The XIAO has a LiPo charger on its BAT pads but no voltage divider to read the battery.
`battery_millivolts()` returns -1. Add a divider to a free ADC pad (D4 = GPIO5 = ADC1_CH4) and define
`BOARD_BAT_*` to enable it.

### Memory

8 MB PSRAM holds the two banks (2 x 342,272 B), the compressed staging (384 KiB), the 480x255 render
buffer (244,800 B) and the 320x170 panel buffer (108,800 B). Flash is configured as 8 MB for both boards.

## Alternative: Waveshare ESP32-S3-AMOLED-1.91

Research and sources: `docs/research/esp32-platform.md`.

### Why this board

- Only strip-aspect panel in the Waveshare AMOLED family (536x240 = 2.23:1, 1.91", ~44 x 20 mm active area, estimated), which matches an OP-1-style readout on the OP-Z.
- ESP32-S3R8 (8 MB octal PSRAM) and 16 MB flash: enough for two 334 KiB banks, 384 KiB staging and a 251 KiB framebuffer in PSRAM.
- No PMIC (LDO + PL4054 charger), so no I2C power-up sequence. Battery level is a plain ADC read.
- Waveshare publishes a working ESP-IDF example with the exact init table.

### Display

| Item | Value |
|---|---|
| Controller | RM67162 (driven with Espressif `esp_lcd_sh8601`, command compatible) |
| Panel native | 240 x 536, 65K colors (RGB565) |
| Logical (firmware) | 536 x 240 landscape, via MADCTL `0xF0` in the init table (`BOARD_LCD_MADCTL`) |
| Bus | QSPI on SPI2_HOST, 40 MHz (`BOARD_LCD_CLK_HZ`; 60-80 MHz to be tested) |
| Driver | `espressif/esp_lcd_sh8601 ==2.0.1` (pinned, `firmware/dependencies.lock` committed) |
| Update rule | CASET/RASET start even, end odd: `display_flush_rows` widens ranges to even rows |
| Pixel order | UI renders host-order RGB565; `display_flush_rows` byte-swaps into DMA bounce buffers |
| Brightness | command `0x51`, one byte (`display_set_brightness`), default `CONFIG_OPZ_BRIGHTNESS` = 160 |

### Pinout

| Signal | GPIO |
|---|---|
| LCD CS | 6 |
| LCD SCLK | 47 |
| LCD D0 / D1 / D2 / D3 | 18 / 7 / 48 / 5 |
| LCD RST | 17 |
| LCD TE | 9 (not used) |
| Battery ADC | 1 (ADC1_CH0), divider x2 (100k/100k per schematic; PROVISIONAL) |
| I2C SDA / SCL (IMU, unused) | 40 / 39 |
| USB | native USB-Serial-JTAG (GPIO19/20), console and flashing |

All of this is in `firmware/components/board/include/board_config.h`. Octal PSRAM uses GPIO35-37 internally; no conflict.

### Memory map

| What | Size | Where |
|---|---|---|
| Live bank | 342,272 B | PSRAM (`heap_caps_calloc(MALLOC_CAP_SPIRAM)`) |
| Inflate scratch bank | 342,272 B | PSRAM |
| Compressed staging | 384 KiB | PSRAM |
| Framebuffer 536x240x2 | 257,280 B | PSRAM |
| Flush bounce buffers | 2 x 17,152 B (16 rows) | internal, DMA-capable |
| SysEx assembly | 1 KiB | internal |
| BLE packet queue | 64 × 264 B (payload and link generation) | app task queue |
| NimBLE host buffers | | PSRAM (`BT_NIMBLE_MEM_ALLOC_MODE_EXTERNAL`, from the BLE fragment) |

`CONFIG_SPIRAM_USE_MALLOC` with `SPIRAM_MALLOC_ALWAYSINTERNAL=4096` (smaller allocations stay internal). Data cache line 64 B. 240 MHz, tick 1000 Hz, performance optimization, C++ exceptions and RTTI disabled.

Flash (QIO 80 MHz, configured as 8 MB for both boards; the upper 8 MB stay unused): bootloader 0x0, partition table 0x8000, `nvs` 0x9000 (64K, bonds), `phy_init` 0x19000, `factory` app 0x20000 (4 MB). Table: `firmware/partitions.csv`.

### Power / battery

- Battery on the MX1.25 header, PL4054 linear charger, no charge-state GPIO exposed.
- `battery_millivolts()` reads GPIO1 with ADC oneshot + curve-fitting calibration (12 dB) and multiplies by `BOARD_BAT_DIVIDER` (2.0). Treat as provisional until measured against a multimeter.
- Third-party reports note high current in deep sleep after DISPOFF; irrelevant for an always-on accessory, measure if battery life matters.

## Adapting to another board

1. Copy the pin/constant block in `board_config.h` to a new board section (or header) and change pins, `BOARD_LCD_W/H`, MADCTL and clock.
2. If the controller differs (e.g. CO5300, RM690B0): change the init table in `components/board/display.c` (same esp_lcd_sh8601 family) or add a driver behind `display_init/display_flush_rows`.
3. Adjust `sdkconfig.defaults` for flash size / PSRAM mode and `partitions.csv`.
4. `app_main.cpp` only uses `BOARD_LCD_W/H`, `BOARD_UI_W/H` and the `board.h` API. The UI adapts to any framebuffer >= 160x120.
   A low-density panel can render at 1.5x (`BOARD_UI_W/H`) like the XIAO board.

## Build and flash

```
make build-firmware                     # idf.py build + merge-bin
make flash-firmware PORT=/dev/cu.usbmodemXXXX
make monitor PORT=/dev/cu.usbmodemXXXX
```

Artifacts in `firmware/build/`: `opz_companion.bin` (app), `bootloader/bootloader.bin`, `partition_table/partition-table.bin`, `opz_companion_merged.bin`.

Merged image (flash at 0x0), without IDF:

```
esptool.py --chip esp32s3 -p PORT -b 460800 --before default_reset --after hard_reset \
  write_flash --flash_mode dio --flash_freq 80m --flash_size 8MB 0x0 firmware/build/opz_companion_merged.bin
```

Separate images: `0x0 bootloader.bin  0x8000 partition-table.bin  0x20000 opz_companion.bin` (`build/flasher_args.json` is authoritative).

New source files in `core/src` or `ui/src` are picked up at configure time (no `CONFIGURE_DEPENDS`): run `idf.py reconfigure` (or `touch firmware/CMakeLists.txt`) after adding files. Diagnostics: `idf.py menuconfig` -> OP-Z Companion -> `OPZ_DIAGNOSTICS`.

If the board does not enumerate for flashing: hold BOOT while plugging USB-C.

## Upstream documents

- https://docs.waveshare.com/ESP32-S3-AMOLED-1.91 and `.../Resources-And-Documents`
- https://github.com/waveshareteam/ESP32-S3-AMOLED-1.91 (ESP-IDF example `02_Example/ESP-IDF/03_LVGL_V8_Test`)
- Schematic: https://files.waveshare.com/wiki/ESP32-S3-AMOLED-1.91/ESP32-S3-AMOLED-1.91.pdf
- RM67162 datasheet: https://files.waveshare.com/wiki/common/RM67162.pdf
- 3D model (mechanical outline): https://files.waveshare.com/wiki/ESP32-S3-AMOLED-1.91/Esp32-s3-amoled-1_91-M.zip
- https://components.espressif.com/components/espressif/esp_lcd_sh8601
- XIAO ESP32-S3: https://wiki.seeedstudio.com/xiao_esp32s3_getting_started/
