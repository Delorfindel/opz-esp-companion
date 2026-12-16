# BLE MIDI transport

Code: `core/src/ble_midi.cpp` (portable packet codec, host-tested), `firmware/components/ble_midi_central/` (NimBLE central).
Status legend: **[T]** covered by host unit tests, **[B]** compiles for esp32s3 (IDF v5.5.6), **[HW]** not verified on real hardware.

## Layers

OP-Z notify -> `blemidi` (copies raw packet, NimBLE task) -> app task `BleMidiDecoder::onPacket` -> `MidiStreamParser` -> SysEx/StateSync.
The component never parses MIDI; the app owns the decoder, so USB MIDI or the simulator reuse the same parser.

## Codec rules (`BleMidiDecoder`) [T]

- Byte 0 is the header (`10tttttt`). Anything else, or len < 2: counted in `stats().malformed`, packet skipped.
- Any byte with bit7 set inside a packet is a timestamp-low byte and always stamps the *next* byte. This makes `ts F7` and `ts F8` unambiguous even when the timestamp value itself looks like `F7`/`F8`.
- A byte after a timestamp with bit7 clear is running-status data. A bit7 status after a timestamp is fed as is: `F0` opens SysEx, `F7` closes it, `F8..FF` (realtime) is forwarded without touching SysEx state, any other status interrupts a SysEx (the parser counts `sysexAborted`).
- A packet whose first byte after the header is a data byte is a SysEx continuation. If no SysEx is open it is malformed.
- Malformed input while a SysEx is open (bad header, truncated, trailing timestamp) aborts it with `MidiStreamParser::reset()`. We never feed `F7` to close it: that would deliver a truncated message as complete. Reset also drops running status.
- `bleMidiEncode`: short message = one packet `[hdr, ts, msg...]`. SysEx = `[hdr, ts, F0, data...]`, continuation `[hdr, data...]`, end `ts F7` (own packet `[hdr, ts, F7]` if the last packet has no room). Rejects data bytes with bit7 set and `maxPacket < 5`.

## Central behaviour (`ble_midi_central`) [B][HW]

1. `start()`: NVS init, NimBLE init, bond store (`ble_store_config_init`, NVS persisted), Just Works + bonding + SC (`NO_INPUT_OUTPUT`), preferred ATT MTU 247. On host sync: active scan, 60 ms interval / 30 ms window, no duplicate filter. Link state `Searching`.
2. Match a stored bond or the default `OP-Z` name prefix in an advertisement or scan response. Allow a new OP-Z after 3 s if a bond already exists. The generic MIDI service can match other instruments, so the default first pairing requires the name.
3. Connect (`Connecting`) with interval 7.5-15 ms, latency 0, supervision 2 s. Data length extension requested (251). MTU exchange (247).
4. If the peer is already bonded: `ble_gap_security_initiate` first and wait for `ENC_CHANGE`. Otherwise try GATT directly; on ATT insufficient authentication/encryption/authorization/key-size, initiate security (pairing, Just Works) and retry discovery after `ENC_CHANGE`.
5. Discover service `03B80E5A-EDE8-4B33-A751-6CE34EC4C700` and characteristic `7772E5DB-3868-4112-A1A9-F2669D106BF3` with notify and write-without-response flags. Find its CCCD and write `0x0001`, then report `Linked`. If the peer chose an interval > 15 ms, request 7.5-15 ms.
6. `ENC_CHANGE` failure (typically the OP-Z forgot the bond): delete that bond, disconnect, rescan, re-pair next time. `REPEAT_PAIRING`: delete old bond and retry.
7. Disconnect or failed connect: `Lost`, rescan after 250 ms, doubling up to 5 s; never gives up. A 20 s watchdog drops a connection that never reaches subscribed.
8. `send()` frames with `bleMidiEncode` to `mtu-3` and uses write-without-response. The app reads an atomic write endpoint, MTU, and diagnostic counters. On mbuf exhaustion it retries up to 20 ticks per packet.
The receive callback copies packets on the NimBLE host task. Notifications are tagged with their connection generation before they are queued.

## sdkconfig

Fragment: `firmware/components/ble_midi_central/sdkconfig.fragment` (all keys checked against `components/bt/host/nimble/Kconfig.in`; the scratch project built with them):

```
CONFIG_BT_ENABLED=y
CONFIG_BT_BLUEDROID_ENABLED=n
CONFIG_BT_NIMBLE_ENABLED=y
CONFIG_BT_NIMBLE_ROLE_CENTRAL=y
CONFIG_BT_NIMBLE_ROLE_OBSERVER=n      # central already includes scanning
CONFIG_BT_NIMBLE_ROLE_PERIPHERAL=y
CONFIG_BT_NIMBLE_GATT_SERVER=y
CONFIG_BT_NIMBLE_ROLE_BROADCASTER=n
CONFIG_BT_NIMBLE_MAX_CONNECTIONS=1
CONFIG_BT_NIMBLE_ATT_PREFERRED_MTU=247
CONFIG_BT_NIMBLE_SECURITY_ENABLE=y
CONFIG_BT_NIMBLE_SM_LEGACY=y
CONFIG_BT_NIMBLE_SM_SC=y
CONFIG_BT_NIMBLE_NVS_PERSIST=y
CONFIG_BT_NIMBLE_MAX_BONDS=3
CONFIG_BT_NIMBLE_HOST_TASK_STACK_SIZE=5120
```

The pinned NimBLE version enables scanning under the Central role. S3 uses external NimBLE
buffers and C6 uses internal memory, selected in the target defaults.

The OP-Z also sends an ATT Exchange MTU Request (opcode 0x02) immediately after connection.
In ESP-IDF 5.5.6, NimBLE only builds the handler with GATT server support, which depends on
the peripheral role. The companion still connects as a central and never starts advertising.
An older generated `firmware/sdkconfig.c6` or `firmware/sdkconfig` overrides the defaults.
Enable both options above in that file and rebuild if the compiler flags the missing server.

On the C6, `ATT handler not found; op=0x02` was followed by a successful local MTU exchange
and subscription, zero MIDI notifications, then a remote disconnect after about 30 seconds.
The 20-second UI warning does not terminate the link. Check the serial `sync` counters for
the StateSync reply (`live`), the current part count (`-1` when idle), and verified banks.
With the handler enabled, the same C6 logged both MTU events at 247 and verified a live
bank without a retry. See the [C6 bench notes](hardware.md#c6-bench-check).

## Connection strategy: BLE without a button

The companion has no pairing button and needs none. The central scans continuously from boot, connects
to the first device advertising `OP-Z`, pairs with Just Works (no PIN) and stores the bond in NVS. After
that it reconnects by itself after power cycles and range loss. USB-C only powers and flashes the board.

What the OP-Z does is not verified yet:

- TE's guide asks for the back button when pairing with the TE app (blinking blue = available).
  Galax-z reports that an advertising OP-Z links "within a second or two" and that only the first
  pairing may need help from the OS. If the OP-Z only advertises after the button press, press it
  **once** for the first bond. Every later connection is automatic.
- An OP-Z already connected to another central (phone, computer) stops advertising. Close the TE app
  first. The companion then holds the single BLE link, so the TE app cannot connect while it runs.

Official procedure for the TE app: [OP-Z guide](https://teenage.engineering/guides/op-z/app).

## Throughput estimate (labelled estimate, not measured)

- Per notification: MTU 247 gives 244 bytes of BLE-MIDI payload, about 240 bytes of SysEx data after header/timestamps.
- SysEx carries 7 bits per byte, so 342 KB of 8-bit data becomes about 391 KB on the wire (x8/7).
- Notifications per connection event are decided by the OP-Z, not us: 1 per 15 ms is about 16 KB/s, so about 25 s for 391 KB; 3 per event about 48 KB/s, about 8 s. If the OP-Z keeps 20-byte packets (MTU 23): 1 per 15 ms is about 1.3 KB/s, about 5 min, which is consistent with the "minutes" reported in the Galax-z notes. Compression of the bank reduces these proportionally.
- The receive callback copies at most 244 bytes per packet with this MTU configuration.

## Unverified on hardware [HW]

- OP-Z advertised name and whether the service UUID is in the primary advertisement.
- Encryption requirement, bond reuse, resolvable private address handling (bonded preference only works if NimBLE reports the identity address).
- Data length extension, connection parameter updates and sustained notification rate.
- Reconnect after OP-Z power cycle / factory reset; coexistence with a phone already connected (the OP-Z reportedly accepts one BLE link).
- `BT_NIMBLE_MEM_ALLOC_MODE_EXTERNAL` timing/latency; revert to internal if BLE timing issues appear.

## Hardware test procedure

1. Flash firmware, open the serial log (tag `blemidi`). Expect `scanning`.
2. Forget the board on the phone/computer and make sure nothing else is connected to the OP-Z.
3. Enable BLE on the OP-Z. Wait 10 s without pressing anything and note whether the companion connects.
   If not, press the back button (blue blink). Expect `OP-Z candidate`, `connected, bonded=0`, `link encrypted` (if required), `mtu=...`, `linked`. Record the MTU and whether pairing was needed.
4. Check the UI reaches Connected and a StateSync bank transfer completes. Note `blemidi::stats()` (packetsIn, bytesIn) and elapsed time to refine the estimate above.
5. Power-cycle the OP-Z: expect `disconnected`, rescans with growing backoff (250 ms to 5 s), then `connected, bonded=1` and `linked` without pressing the button.
6. If testing bond repair, clear the stored bond on the display board and pair again with the back button on the OP-Z.
7. Walk away until the link drops and come back: it must relink without a reset.
