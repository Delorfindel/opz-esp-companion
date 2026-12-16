# ESP32-S3 platform research: OP-Z AMOLED companion

Date: 2026-12-12. Target: ESP-IDF v5.5.6 (Git tag verified at `.toolchain/esp-idf`), C++17.
Legend: **[V]** verified from a primary source fetched today (URL given), **[I]** inferred, **[E]** estimate/theory, **[HW]** needs physical hardware validation.

## 0. Verdict

Your guess is confirmed: **Waveshare ESP32-S3-AMOLED-1.91 (non-touch, SKU 28872)**. RM67162 controller [V], 240x536 QSPI [V], ESP32-S3R8 (8 MB octal PSRAM) + 16 MB flash [V]. Waveshare's own ESP-IDF example drives it with Espressif's *SH8601* esp_lcd component (command-set compatible), already configured as 536x240 landscape via MADCTL 0xF0.

## 1. Board comparison

Sources: Waveshare wiki pages (`https://www.waveshare.com/wiki/<name>` for 1.8 / 1.43 / 1.64 / 2.06 / 2.41 / 1.75; the 1.91 wiki moved to `https://docs.waveshare.com/ESP32-S3-AMOLED-1.91` and its resources page `.../Resources-And-Documents`), and the 1.91 GitHub repo `https://github.com/waveshareteam/ESP32-S3-AMOLED-1.91`. "n/s" = not stated in the page text (dimensions appear only as drawings on all pages; none got numeric values).

| Board | Controller | Resolution / shape | Bus | PSRAM | Flash | Battery / charge | IMU | PMIC | Touch |
|---|---|---|---|---|---|---|---|---|---|
| **AMOLED-1.91** (also Touch-1.91, -M = headers) | **RM67162** [V datasheet link] | **240x536**, 1.91" rectangular, 65K colors | QSPI | 8 MB (S3R8, octal) | 16 MB (W25Q128 on schematic) | MX1.25 header, **PL4054 linear charger** (schematic), BAT_ADC on GPIO1 | QMI8658 | none (LDO + PL4054) | none; Touch variant: FT3168 (I2C 0x38) |
| Touch-AMOLED-1.8 | SH8601 | 368x448, rectangular | QSPI | 8 MB | 16 MB | MX1.25, AXP2101 | QMI8658 | AXP2101 | FT3168 |
| Touch-AMOLED-1.64 | CO5300 [I, datasheet listed] | 280x456, rectangular | QSPI | 8 MB | 16 MB | PH1.25/MX1.25 (page inconsistent) | QMI8658 | n/s | FT3168 [I] |
| Touch-AMOLED-1.43 | SH8601 [I] | 466x466 round | QSPI | 8 MB | 16 MB | PH1.25, charge LED | QMI8658 | n/s | FT3168 [I] |
| Touch-AMOLED-1.75 | CO5300 | 466x466 round | QSPI | 8 MB | 16 MB | MX1.25, AXP2101 | QMI8658 | AXP2101 | CST9217 or FT3168 (page contradicts itself) |
| Touch-AMOLED-2.06 | CO5300 | 410x502, rectangular | QSPI | 8 MB | 32 MB | MX1.25, AXP2101 | QMI8658 | AXP2101 | FT3168 |
| Touch-AMOLED-2.41 | RM690B0 | 600x450 (landscape-native), rectangular | QSPI | 8 MB | 16 MB | battery switch GPIO16, ADC GPIO17, no charger IC named | QMI8658 | n/s | FT6336 |

Why 1.91 wins for a landscape strip on the OP-Z upper-left: the only strip-aspect panel (2.23:1) in the family; all others are near-square or round. Active area is about 44 x 20 mm [E, computed from 1.91" diagonal and 536:240]. 2.41 (600x450) is the only other rectangle with a landscape-native controller but is 4:3, so it is not a strip.
No PMIC is a plus for simplicity (no I2C power-up dance) but means **no fuel gauge**: battery level is a GPIO1 ADC read (see 2).
Dimensions: Waveshare publishes only a 3D model (`https://files.waveshare.com/wiki/ESP32-S3-AMOLED-1.91/Esp32-s3-amoled-1_91-M.zip`) and schematic (`https://files.waveshare.com/wiki/ESP32-S3-AMOLED-1.91/ESP32-S3-AMOLED-1.91.pdf`). Take board outline from the 3D model before designing the mount [HW/measure].

## 2. Chosen board: ESP32-S3-AMOLED-1.91 details

### 2.1 Pinout [V unless noted]
Source: `02_Example/ESP-IDF/03_LVGL_V8_Test/LVGL_Test/main/example_qspi_with_ram.c` and `.../components/i2c_bsp/i2c_bsp.c`, `.../adc_bsp/adc_bsp.c` in the GitHub repo above; schematic PDF.

| Signal | GPIO |
|---|---|
| LCD CS | 6 |
| LCD SCLK | 47 |
| LCD D0 / D1 / D2 / D3 | 18 / 7 / 48 / 5 |
| LCD RST | 17 |
| LCD TE | 9 [I: schematic net label "TE" sits on GPIO9; Waveshare examples never use it, TE sync disabled] |
| Backlight | none (AMOLED, `PIN_NUM_BK_LIGHT = -1`) |
| Display power enable | **none** (also stated by the crosser rm67162 component README: "Waveshare board does not have such pin"). The TPS65137 AMOLED supply has an `OL_EN` net on the schematic; no GPIO is toggled in any Waveshare example [I: strapped on] |
| I2C (IMU, touch) SDA / SCL | 40 / 39 |
| IMU INT1 / INT2 | 45 / 46 |
| Battery ADC | GPIO1 = ADC1_CH0, Waveshare code: `adc * 3.3/4096 * 2` (x2 divider; 100k/100k on schematic) with `ADC_ATTEN_DB_12`. Accuracy is raw, uncalibrated: use `esp_adc/adc_cali` [HW] |
| SD card (SPI mode) | SD_CLK/MOSI/MISO/CS on header-side pads (not needed) |
| Buttons | BOOT (GPIO0) and RESET only [I] |
| USB | native USB D+/D- (GPIO19/20) via Type-C; console: use `CONFIG_ESP_CONSOLE_USB_SERIAL_JTAG=y` |

Octal PSRAM reserves GPIO35-37 internally; none of the pins above collide.

### 2.2 Init sequence (Waveshare, verbatim, 16-bit landscape) [V]
```c
static const sh8601_lcd_init_cmd_t lcd_init_cmds[] = {
    {0x11, (uint8_t[]){0x00}, 0, 120},          // sleep out
    // {0x44, {0x01,0xD1}, 2, 0}, {0x35,{0x00},1,0}  // TE, commented out by Waveshare
    {0x36, (uint8_t[]){0xF0}, 1, 0},            // MADCTL: landscape (MY|MX|MV|ML)
    {0x3A, (uint8_t[]){0x55}, 1, 0},            // COLMOD: RGB565
    {0x2A, (uint8_t[]){0x00,0x00,0x02,0x17}, 4, 0}, // CASET 0..535
    {0x2B, (uint8_t[]){0x00,0x00,0x00,0xEF}, 4, 0}, // RASET 0..239
    {0x51, (uint8_t[]){0x00}, 1, 10},           // brightness 0
    {0x29, (uint8_t[]){0x00}, 0, 10},           // display on
    {0x51, (uint8_t[]){0xFF}, 1, 0},            // brightness max
};
```
- Source: same `example_qspi_with_ram.c` (and `03_LVGL_V8_Test.ino`). A LVGL9 variant lives in `.../LVGL_Test_90/` (referenced by the crosser component README).
- Reset: pulse RST (10 ms low, 150 ms high settle, as in esp_lcd_sh8601).
- No x/y gap/offset is applied by Waveshare (gap 0,0).
- **Landscape is done by MADCTL 0xF0 in the init table, not by esp_lcd.** The espressif sh8601 component's `swap_xy()` returns `ESP_ERR_NOT_SUPPORTED` and `mirror(y)` too (read in v3.0.0 source). Do not call `esp_lcd_panel_swap_xy/mirror` (Waveshare's LVGL rotate callback would error). Pick other orientation (e.g. flipped 180) by changing the 0x36 value in the init table [HW: try 0x30/0x50/0xA0 etc.].
- Color: RGB565, bits sent MSB first as big-endian bytes. Little-endian CPU RGB565 buffers need a byte swap (LVGL `LV_COLOR_16_SWAP` in Waveshare defaults; for a custom renderer, write `__builtin_bswap16` pixels or render swapped) [V from sdkconfig.defaults, I for custom path].
- Brightness: command **0x51**. Waveshare sends 1 byte (0x00-0xFF). Component v3.0.0 `set_brightness()` sends 2 bytes (10-bit) which the RM67162 may not expect [HW]; use `esp_lcd_panel_io_tx_param(io, 0x51, &v, 1)` with the 0x02 opcode packing yourself, or stay on component 2.0.1 and send 0x51 directly.
- **Alignment: CASET/RASET start must be even and end odd** (x1,y1 even; x2,y2 odd), i.e. every window is a multiple of 2 pixels in both axes. Documented in the esp_lcd_sh8601 README (`https://components-file.espressif.com/components/espressif/esp_lcd_sh8601/3.0.0/readme.md`) and Waveshare's `rounder_cb` in the example [V]. A custom renderer must round dirty rects outward to even boundaries.
- QSPI framing [V, component source]: command word = `(opcode<<24)|(cmd<<8)`; opcode 0x02 = register write (1-bit lines), 0x32 = pixel write (data on 4 lines), 0x03 = read. SPI mode 0, `lcd_cmd_bits=32`, `lcd_param_bits=8`, `quad_mode=true`, `dc_gpio_num=-1`.
- Max QSPI clock: Waveshare/Espressif macro uses **40 MHz** [V]. The ESP32-S3 SPI master supports up to 80 MHz; the RM67162 datasheet (`https://files.waveshare.com/wiki/common/RM67162.pdf`) limit was not read. Try 40 first, then 60-80 MHz with a pixel-pattern test [HW].
- Known caveat (crosser README): this Waveshare board draws considerable current in deep sleep after DISPOFF [V, third-party report]; for an always-on desk accessory this is irrelevant, for battery life test it [HW].

### 2.3 Memory / sdkconfig (from Waveshare `sdkconfig.defaults` and example sdkconfig) [V]
```
CONFIG_IDF_TARGET="esp32s3"
CONFIG_ESPTOOLPY_FLASHMODE_QIO=y
CONFIG_ESPTOOLPY_FLASHFREQ_80M=y
CONFIG_ESPTOOLPY_FLASHSIZE_16MB=y        # Waveshare defaults say 4MB; board has 16MB
CONFIG_SPIRAM=y
CONFIG_SPIRAM_MODE_OCT=y                  # S3R8 = octal PSRAM
CONFIG_SPIRAM_SPEED_80M=y
CONFIG_SPIRAM_FETCH_INSTRUCTIONS=y        # optional, Waveshare uses it
CONFIG_SPIRAM_RODATA=y                    # optional
CONFIG_ESP_DEFAULT_CPU_FREQ_MHZ_240=y
CONFIG_ESP32S3_DATA_CACHE_LINE_64B=y      # needed for good PSRAM DMA behavior
CONFIG_FREERTOS_HZ=1000
CONFIG_COMPILER_OPTIMIZATION_PERF=y
CONFIG_PARTITION_TABLE_CUSTOM=y
```
Waveshare partition table: nvs 0x6000, phy_init 0x1000, factory 6 MB. Add a larger NVS (bonds) if needed.

## 3. Panel driver component

Registry API (`https://components.espressif.com/api/components/espressif/esp_lcd_sh8601`) [V]:

| Version | Date | IDF requirement |
|---|---|---|
| 3.0.0 | 2026-11-26 | >=5.5.4, !=6.0.0 (adds runtime 10-bit brightness, 2-byte WRDISBV) |
| 2.0.1 | 2025-12-11 | >=5.3 (fixes draw_bitmap error propagation / deadlock) |
| 2.0.0 | 2025-11-25 | >=5.3 |
| 1.0.0 | 2023-11-08 | what Waveshare vendored |

Alternative `crosser/esp-lcd-panel-rm67162` 0.9.1 (`https://components.espressif.com/components/crosser/esp-lcd-panel-rm67162`): explicitly tested on Waveshare ESP32-S3-AMOLED-1.91, but 0.9.1 has ~60 downloads, single maintainer, and its README itself says the sh8601 driver is "apparently close enough".

**Recommendation:** use `espressif/esp_lcd_sh8601` pinned **`==2.0.1`** with Waveshare's init table (above). Rationale: the same driver code path Waveshare ships (1.0.0 code is functionally the same; 2.0.1 adds the draw_bitmap error fix), Espressif-maintained, does the QSPI opcode framing and `quad_mode` for you, and 2.0.1 brightness does not send the 2-byte WRDISBV that is untested on RM67162. A "direct" driver would only re-implement ~150 lines (opcode framing + CASET/RASET + `esp_lcd_panel_io_tx_color`) for no gain. If you later want driver independence, vendoring `esp_lcd_sh8601.c` (Apache-2.0 header, "Custom" license file in the registry package: check) into `components/` is a 1-file copy.
```yaml
# main/idf_component.yml
dependencies:
  idf: ">=5.5.0"
  espressif/esp_lcd_sh8601: "==2.0.1"
```
Commit `dependencies.lock`. Confirm 2.0.1 builds against IDF 5.5.6 [HW/CI not yet done].
Bus setup (from Waveshare): `SH8601_PANEL_BUS_QSPI_CONFIG(47,18,7,48,5,max_transfer_sz)`, host `SPI2_HOST`, `SPI_DMA_CH_AUTO`; IO `SH8601_PANEL_IO_QSPI_CONFIG(6, cb, ctx)` (40 MHz, queue depth 10); panel dev config `reset_gpio_num=17, rgb_ele_order=RGB, bits_per_pixel=16, vendor_config{init_cmds, use_qspi_interface=1}`.

## 4. BLE MIDI central with NimBLE (ESP-IDF 5.5)

### 4.1 Reference code (local)
- `.toolchain/esp-idf/examples/bluetooth/nimble/blecent/main/main.c` (scan, connect, discover, subscribe, `ble_gap_security_initiate` at line ~764 under `CONFIG_EXAMPLE_ENCRYPTION`, `BLE_GAP_EVENT_MTU` ~886, `BLE_GAP_EVENT_REPEAT_PAIRING` ~893).
- `.toolchain/esp-idf/examples/bluetooth/nimble/common/nimble_central_utils/peer.c` (service/char/descriptor discovery cache; blecent links it).
- `blecent/sdkconfig.ci.central` shows a central-only config.
- Docs: `https://docs.espressif.com/projects/esp-idf/en/v5.5.6/esp32s3/api-reference/bluetooth/nimble/index.html`, NimBLE host API `https://mynewt.apache.org/latest/network/ble_hs/ble_hs.html`.

### 4.2 GATT facts [V from spec / task statement]
- Service `03B80E5A-EDE8-4B33-A751-6CE34EC4C700` (Apple/MMA BLE MIDI; also listed in Microsoft MIDI Services docs `https://microsoft.github.io/MIDI/kb/ble-midi-transport-architecture/`).
- I/O characteristic `7772E5DB-3868-4112-A1A9-F2669D106BF3`: read, write-without-response, notify. Subscribe by writing 0x0001 to its CCCD (0x2902); send with `ble_gattc_write_no_rsp_flat()`.
- In NimBLE, `BLE_UUID128_DECLARE` takes bytes **little-endian**: 03B80E5A-EDE8-4B33-A751-6CE34EC4C700 becomes `0x00,0xC7,0xC4,0x4E,0xE3,0x6C,0x51,0xA7,0x33,0x4B,0xE8,0xED,0x5A,0x0E,0xB8,0x03`; characteristic 7772E5DB-... becomes `0xF3,0x6B,0x10,0x9D,0x66,0xF2,0xA9,0xA1,0x12,0x41,0x68,0x38,0xDB,0xE5,0x72,0x77`. (Derived by byte reversal; unit-test it.)

### 4.3 Scan / connect / MTU / params
1. `ble_gap_disc()` with filter-duplicates; match in `BLE_GAP_EVENT_DISC` by 128-bit service UUID in the advertisement (`ble_hs_adv_parse_fields`, `fields.uuids128`). BLE MIDI spec requires the service UUID in the advert; also accept a name match as fallback (OP-Z advertised name not verified [HW]).
2. `ble_gap_connect()` (central only; set `CONFIG_BT_NIMBLE_MAX_CONNECTIONS=1`).
3. MTU: `ble_att_set_preferred_mtu(185..247)` then `ble_gattc_exchange_mtu()` after connect; handle `BLE_GAP_EVENT_MTU`. Default `CONFIG_BT_NIMBLE_ATT_PREFERRED_MTU` is 256 [V Kconfig]. Max payload per packet = MTU-3; the BLE MIDI parser must not assume 20 bytes. SysEx StateSync arrives as many notifies, so a big MTU and data-length extension (`ble_gap_set_data_len`) cut overhead [E].
4. Connection parameters: Apple's BLE MIDI guidance is an interval of 15 ms or less; ask for 7.5-15 ms (itvl 6-12), latency 0, supervision timeout ~2 s (`ble_gap_update_params`) [E; the peripheral can reject]. Receive-heavy traffic does not need faster.
5. Security: see 4.4.

### 4.4 Pairing / bonding / OP-Z [mostly [HW]]
- TE's own procedure (app, not generic MIDI): turn on BLE, in the OP-Z app open devices > scan, **press the button on the back of the OP-Z**, tap connect. LED: **blinking blue = available for pairing, solid green = paired**. Source: `https://teenage.engineering/guides/op-z/quick-guide`. The TE MIDI guide (`https://teenage.engineering/guides/op-z/midi`) has no Bluetooth section.
- Whether the OP-Z BLE MIDI characteristic requires encryption/bonding is **not documented anywhere I could find**. Evidence from the local reference repo `references/Galax-z`: first pairing "can need Apple's list by hand, afterwards it links by itself" (`docs/KNOWN-ISSUES.md`), which suggests the OP-Z does bond; and "over Bluetooth the OP-Z seems to take one link" (`docs/SAFETY.md`); a Pixel/Android central over BLE works (`Android/README.md`), and a full 3.4 MB project over BLE takes minutes (`docs/SAFETY.md`). Treat all of this as user-reported, unverified.
- Robust plan: connect, try discovery + CCCD write. If an ATT error `BLE_ATT_ERR_INSUFFICIENT_AUTHEN/ENCRYPTION/AUTHOR` appears, call `ble_gap_security_initiate()` and retry on `BLE_GAP_EVENT_ENC_CHANGE`. Configure Just Works + bonding + SC:
```c
ble_hs_cfg.sm_io_cap = BLE_HS_IO_NO_INPUT_OUTPUT;
ble_hs_cfg.sm_bonding = 1;
ble_hs_cfg.sm_mitm = 0;
ble_hs_cfg.sm_sc = 1;
ble_hs_cfg.sm_our_key_dist   = BLE_SM_PAIR_KEY_DIST_ENC | BLE_SM_PAIR_KEY_DIST_ID;
ble_hs_cfg.sm_their_key_dist = BLE_SM_PAIR_KEY_DIST_ENC | BLE_SM_PAIR_KEY_DIST_ID;
```
- UX: pairing needs the user to press the back button while the device scans (blue blink). The firmware should show "PRESS BACK BUTTON ON OP-Z" while scanning with no bond.
- Bond persistence: `CONFIG_BT_NIMBLE_NVS_PERSIST=y` (default n) and `CONFIG_BT_NIMBLE_MAX_BONDS` (default 3) [V Kconfig.in lines 185-193]; call `ble_store_config_init()` and `nvs_flash_init()`; set `ble_hs_cfg.store_status_cb = ble_store_util_status_rr`. Reconnect by looking up the stored peer (`ble_store_util_bonded_peers`) and `ble_gap_connect()` to its address; if the OP-Z uses a resolvable private address you need the stored IRK (key distribution ID flag above) and a resolving list [HW]. Handle `BLE_GAP_EVENT_REPEAT_PAIRING` (delete old bond and retry, as blecent does) because the user may factory-reset the OP-Z.

### 4.5 BLE MIDI packet format (MMA/Apple BLE-MIDI 1.0) [V from spec knowledge; spec PDF not fetched]
- Byte 0 = **header**: `1 0 t12 t11 t10 t9 t8 t7` (bit7=1, bit6=0, 6 high bits of 13-bit ms timestamp).
- Each MIDI event is preceded by a **timestamp-low byte**: `1 t6..t0`. Data bytes (bit7=0) follow. A new timestamp byte is required before each message's status byte, and a timestamp byte followed by data bytes (no status) is **running status** inside the packet.
- Real-time messages (0xF8-0xFF) may appear between any bytes with their own timestamp byte.
- Multiple messages may share one packet; one message must not span non-SysEx packet boundaries.
- **SysEx**: first packet: header, timestamp, `F0`, data bytes... If the SysEx continues, the next packet has a header byte only (no leading timestamp) then more data bytes. The **end** is a timestamp-low byte (bit7 set) immediately followed by `F7` (so `0x80|ts` precedes F7). Parser rule: inside SysEx, a byte with bit7 set that is not F7 and is followed by F7 is the timestamp; a header at start of a continuation packet is identified by position (byte 0 of packet). Realtime bytes may interrupt a SysEx.
- Timestamp wrap: 13 bits, 8192 ms; ignore timestamps on RX for display purposes except to order events.
- Write path: build packets <= MTU-3; split SysEx across packets as above.
- Reference implementations to compare against: the local `references/Galax-z` and `references/op-free` SysEx/StateSync code; not reviewed here.

### 4.6 sdkconfig [V option names in `components/bt/host/nimble/Kconfig.in`]
```
CONFIG_BT_ENABLED=y
CONFIG_BT_NIMBLE_ENABLED=y
CONFIG_BT_BLUEDROID_ENABLED=n
CONFIG_BT_NIMBLE_ROLE_CENTRAL=y
CONFIG_BT_NIMBLE_ROLE_PERIPHERAL=n
CONFIG_BT_NIMBLE_ROLE_BROADCASTER=n
CONFIG_BT_NIMBLE_ROLE_OBSERVER=n
CONFIG_BT_NIMBLE_MAX_CONNECTIONS=1
CONFIG_BT_NIMBLE_ATT_PREFERRED_MTU=247
CONFIG_BT_NIMBLE_SECURITY_ENABLE=y
CONFIG_BT_NIMBLE_SM_LEGACY=y
CONFIG_BT_NIMBLE_SM_SC=y
CONFIG_BT_NIMBLE_NVS_PERSIST=y
CONFIG_BT_NIMBLE_MAX_BONDS=3
CONFIG_BT_NIMBLE_MSYS_1_BLOCK_COUNT=24    # raise if notify bursts drop (default 24 on ESP controllers)
CONFIG_BT_NIMBLE_HOST_TASK_STACK_SIZE=5120
```
Note: `blecent/sdkconfig.ci.central` (Espressif CI) builds a central that scans with Observer, Broadcaster and Peripheral all off, so `ROLE_OBSERVER=n` is the verified-by-CI shape. Menuconfig names still need confirming by a real build.

## 5. Renderer: LVGL vs custom

Numbers (all [E], theory):
- Frame: 536x240x2 = 257,280 B (251 KB) RGB565.
- QSPI throughput = clk x 4 bits: 40 MHz -> 20 MB/s -> **12.9 ms/full frame (~77 fps ceiling)**; 80 MHz -> 40 MB/s -> 6.4 ms (~155 fps). Assume 60-70% real efficiency (command/window overhead, per-transaction DMA chaining, CPU render time) -> **~45-50 fps at 40 MHz** full-frame; dirty-rect updates are far cheaper. The OP-Z UI (state sync, ~30 fps is plenty) is well within budget.
- DMA: S3 SPI DMA descriptors are 4092 B each; esp_lcd/spi_master chain them (Waveshare sets `max_transfer_sz` = full frame, which allocates ~63 descriptors, fine). DMA can read PSRAM on S3 (needs cache-line-aligned buffer; set 64 B line), otherwise the driver bounces through internal RAM. Internal SRAM is 512 KB total with ~300 KB usable heap after BT stack; a full 251 KB frame in internal RAM is not realistic; use PSRAM for the full frame, internal DMA RAM for strips (e.g. 536x40 = 43 KB x2) [HW: measure bounce vs direct PSRAM DMA].
- LVGL option: Waveshare example uses LVGL 8 with 2 x 1/4-screen partial buffers (536x60 each) in `MALLOC_CAP_DMA`; registry has `lvgl/lvgl` 9.6.0 and `espressif/esp_lvgl_port` 2.9.3 [V registry].

**Recommendation: custom framebuffer renderer in the portable `/ui` library** (software, RGB565, black default, dirty-rect list rounded to even coords, one full-size PSRAM framebuffer + a flush task that sends the dirty strips in <=64 KB chunks). Reasons: the UI is a fixed, known design on pure black (a few primitives: filled rects, lines/arcs, bitmap text, maybe dots); it must also run on host (tests/sim) with the same code; no extra 150+ KB flash/RAM, no widget framework, no LVGL version churn (v8->v9 API break); full control of even-aligned partial updates and byte order. Keep the flush interface tiny (`flush(x1,y1,x2,y2,const uint16_t*)`) so LVGL 9 + esp_lvgl_port can be dropped in as a fallback if rich text/animations balloon. Fonts: pre-rasterized bitmap fonts generated offline.

## 6. Toolchain and project structure

**ESP-IDF directly, not PlatformIO.** The IDF version is pinned in `.toolchain/esp-idf` (v5.5.6), managed-component versions pinned by `dependencies.lock`, config by `sdkconfig.defaults` (commit; do not commit `sdkconfig`). PlatformIO's espressif32 platform tracks IDF with lag and often via Arduino-based forks [I, not re-verified today]; for a pinned IDF 5.5.6 + merged-binary workflow, plain `idf.py` is more reproducible.

Layout:
```
/CMakeLists.txt            # project(), includes project.cmake
/sdkconfig.defaults
/firmware/main/            # app_main, BLE, display driver glue, idf_component.yml
/firmware/components/opz_core/CMakeLists.txt   # glue component, SRCS live in ../../../core
/core/ /ui/                # plain C++17, no ESP headers, own host CMake/tests
```
Two ways to consume `/core` and `/ui`:
1. **Glue component with outside SRCS (recommended; keeps core free of IDF CMake):**
```cmake
# firmware/components/opz_core/CMakeLists.txt
get_filename_component(ROOT "${CMAKE_CURRENT_LIST_DIR}/../../.." ABSOLUTE)
file(GLOB_RECURSE SRCS CONFIGURE_DEPENDS "${ROOT}/core/src/*.cpp" "${ROOT}/ui/src/*.cpp")
idf_component_register(SRCS ${SRCS}
                       INCLUDE_DIRS "${ROOT}/core/include" "${ROOT}/ui/include")
target_compile_options(${COMPONENT_LIB} PRIVATE -std=gnu++17 -fno-exceptions -fno-rtti)
```
   Absolute source paths outside the component dir are accepted by `idf_component_register` (objects land in the build tree). IDF's default C++ standard is `gnu++2b` (picked in `tools/cmake/build.cmake`), so force 17 per component with the option above (a later `-std` wins; confirm in build log).
2. `set(EXTRA_COMPONENT_DIRS ${CMAKE_SOURCE_DIR}/core ${CMAKE_SOURCE_DIR}/ui)` in the root CMakeLists **before** `project.cmake`, only if `core/` and `ui/` each carry an `idf_component_register` CMakeLists (then guard with `if(ESP_PLATFORM)` if the same file is used for host builds).

Root file:
```cmake
cmake_minimum_required(VERSION 3.16)
set(EXTRA_COMPONENT_DIRS "${CMAKE_SOURCE_DIR}/firmware/components")
set(SDKCONFIG_DEFAULTS "${CMAKE_SOURCE_DIR}/sdkconfig.defaults")
include($ENV{IDF_PATH}/tools/cmake/project.cmake)
project(opz_companion)
```
(Put `main` at `/firmware/main` via `set(COMPONENTS ...)`/`EXTRA_COMPONENT_DIRS`, or keep `main` in `/main`; IDF requires a component named `main` in the project root or in EXTRA_COMPONENT_DIRS.)

Flashable artifacts [V from `docs/en/api-guides/tools/idf-py.rst` in local IDF]:
```
idf.py set-target esp32s3
idf.py build
idf.py merge-bin -o opz_companion_merged.bin -f raw      # output in build/, flash at 0x0 (default)
esptool.py --chip esp32s3 -p <PORT> -b 460800 --before default_reset --after hard_reset \
  write_flash --flash_mode dio --flash_freq 80m --flash_size 16MB 0x0 build/opz_companion_merged.bin
```
Offsets for the unmerged set (default IDF layout for ESP32-S3, custom partition table may move the app): bootloader **0x0**, partition table **0x8000**, app **0x10000** (`idf.py build` prints the exact `esptool write_flash` line and writes `build/flasher_args.json`; use that as truth). `merge-bin --flash-offset` only if the merged file is to be written at a non-zero offset; `--fill-flash-size 16MB` rewrites the whole chip. Use `--flash_mode dio` for the merged binary header unless set to QIO in sdkconfig (esptool reads the header from the image; the explicit flags are optional). Also usable: `idf.py uf2`.

## 7. Risks / hardware validation checklist

1. **OP-Z BLE security**: does the BLE MIDI characteristic require encryption; is pairing only possible while the back-button blue-blink mode is active; does it use RPA; does it accept a second central (Galax-z notes one link). [HW]
2. **Advertisement content**: UUID in adv vs scan response; advertised name. [HW]
3. **Throughput/latency of SysEx over BLE**: MTU actually granted, conn interval accepted, data-length extension; StateSync full-sync time. [HW]
4. **RM67162 vs SH8601 driver differences**: brightness (0x51 one vs two bytes), gamma/ColorOrder (RGB vs BGR), MADCTL variants for the other orientation, odd/even alignment behavior, any burn-in / ghost at partial updates. [HW]
5. **QSPI clock ceiling** above 40 MHz and PSRAM-source DMA behavior with 64 B cache lines (bounce buffer fallback, tearing without TE; TE on GPIO9 unverified). [HW]
6. **Octal PSRAM + BLE + 240 MHz stability**, internal RAM headroom (NimBLE host + controller + LVGL-less renderer buffers). [HW]
7. **Battery**: GPIO1 ADC scale (100k/100k assumed), PL4054 charging behavior, no charge-state GPIO exposed [I]; deep-sleep leakage after DISPOFF (crosser report). [HW]
8. **Display OLED care**: static content burn-in on pure black strip, brightness cap and dimming policy.
9. **Build verification not yet done**: esp_lcd_sh8601 2.0.1 on IDF 5.5.6, C++17 override flag, NimBLE Kconfig names (`ROLE_OBSERVER` interplay).
10. **Mechanical**: no numeric board dimensions in text; take from the 3D model/measurement before mounting design.
11. USB console: native USB-Serial-JTAG on this board; `idf.py monitor` and reflash entry (hold BOOT while plugging) [I].

## Source index
- `https://docs.waveshare.com/ESP32-S3-AMOLED-1.91` (spec, QSPI pins), `.../Resources-And-Documents` (RM67162 datasheet `https://files.waveshare.com/wiki/common/RM67162.pdf`, schematic PDF)
- `https://github.com/waveshareteam/ESP32-S3-AMOLED-1.91` (ESP-IDF examples: `02_Example/ESP-IDF/03_LVGL_V8_Test/LVGL_Test/`)
- `https://www.waveshare.com/wiki/ESP32-S3-Touch-AMOLED-1.8`, `-1.64`, `-1.43`, `-2.41`, `-1.75`, `-2.06`
- `https://components.espressif.com/api/components/espressif/esp_lcd_sh8601` and `https://components-file.espressif.com/components/espressif/esp_lcd_sh8601/3.0.0/{readme,changelog}.md`
- `https://components.espressif.com/components/crosser/esp-lcd-panel-rm67162` (readme: `https://components-file.espressif.com/components/crosser/esp-lcd-panel-rm67162/0.9.1/readme.md`)
- `https://teenage.engineering/guides/op-z/quick-guide`, `https://teenage.engineering/guides/op-z/midi`
- `https://microsoft.github.io/MIDI/kb/ble-midi-transport-architecture/`
- Local: `.toolchain/esp-idf` (v5.5.6): `examples/bluetooth/nimble/blecent`, `components/bt/host/nimble/Kconfig.in`, `docs/en/api-guides/tools/idf-py.rst`, `tools/cmake/build.cmake`; `references/Galax-z/docs/{KNOWN-ISSUES,SAFETY}.md`
