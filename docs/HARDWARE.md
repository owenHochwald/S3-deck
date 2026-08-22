# Hardware Reference — ESP32-S3-LCD-1.47B

Everything here was verified on-device. Do not trust generic web search results
for this board; see Gotchas for why.

## The board

**Waveshare ESP32-S3-LCD-1.47B** — the **"B" variant**. This matters enormously (see
Gotchas). Verified on-device 2026-08-22:

- ESP32-S3 rev 0.2, dual-core Xtensa LX7 @ 240MHz
- 16MB flash, 8MB embedded **OPI** PSRAM
- 1.47" ST7789 IPS LCD, 172×320, 262K color
- QMI8658 6-axis IMU (accel + gyro) on I2C — **only the B variant has this**
- WS2812 RGB LED
- microSD (TF) slot via SDMMC
- WiFi 2.4GHz + BLE 5, USB-C with native USB-Serial/JTAG
- MAC `20:6e:f1:9b:b6:7c`

## Verified pinout

Do **not** trust generic web search results for this board — see Gotchas.

| Function | GPIO |
|---|---|
| LCD MOSI | 45 |
| LCD SCLK | 40 |
| LCD CS | 42 |
| LCD DC | 41 |
| LCD RST | 39 |
| **LCD backlight** | **46** |
| RGB LED (WS2812) | 38 |
| BOOT button | 0 (active low) |
| I2C SDA / SCL | 48 / 47 |
| microSD CLK / CMD | 14 / 15 |
| microSD D0/D1/D2/D3 | 16 / 18 / 17 / 21 |

Panel geometry: native **172 wide × 320 tall** portrait, **column offset 34**, row offset 0, IPS.

I2C devices found: `0x6B` = QMI8658 IMU. `0x7E` = unidentified (possibly a touch
controller — unconfirmed).

Reserved / avoid: GPIO 26–37 (flash + octal PSRAM), 19/20 (USB).

## Updating firmware

Prefer OTA once the board is on the network:

```sh
./tools/build.sh --ota                # s3deck.local
./tools/build.sh --ota 10.0.0.42      # or by IP
./tools/build.sh --upload             # USB fallback
```

`espota.py` prints `Unexpected response from device: '384'` **on success** — the board
reboots before its final ack, so that warning is not a failure. Confirm an update landed
by checking `uptime_s` in `/api/status`.

`app3M_fat9M_16MB` already provides `ota_0` and `ota_1` at 3MB each, so OTA needs no
repartitioning. Updates write to the inactive slot; a failure leaves the previous image
bootable.

## Gotchas (each of these cost real debugging time)

1. **Backlight is GPIO 46, not 48.** Nearly every online pinout — including the
   `esp-cpp/espp` BSP — documents the *non-B* board, where backlight is 48. On the B,
   GPIO 48 is I2C SDA. Wrong backlight pin = completely black screen with no glow.
   Authoritative B pinout:
   `calumroy/death_stick` → `part_docs/mcu_controller/ESP32-S3-LCD_1.47B_specs.md`.

2. **`gfx->begin()` returning `true` proves nothing.** There is no MISO line, so the
   driver cannot read the panel back. It returns OK even with entirely wrong pins.
   Always verify visually.

3. **Use hardware SPI (`Arduino_ESP32SPI`), not `Arduino_SWSPI`.** Software SPI bit-bangs
   silently into whatever pins you name.

4. **Native USB CDC needs `delay(3000)` in `setup()`** before the host attaches, or all
   early `Serial` output is lost. Print a repeating heartbeat rather than one-shot
   messages, so there's no timing window to miss.

5. **USB port naming is not a bootloader indicator.** Hardware CDC (`USBMode=hwcdc`)
   enumerates as `/dev/cu.usbmodem101`; a TinyUSB build enumerates MAC-derived
   (`usbmodem206EF19BB67C1`). The name changes when the *USB mode* changes.

6. **Upload failures.** "No serial data received" → hold BOOT, tap RESET, release BOOT.
   esptool's `--after hard-reset` and `watchdog-reset` do not reliably exit download mode
   on this board. "Resource busy" → Arduino IDE's `serial-monitor` helper is holding the
   port; find via `lsof /dev/cu.usbmodem*` and kill it.

7. **Reading serial:** `arduino-cli monitor` proved unreliable. Use a pyserial loop that
   reconnects on `[Errno 6] Device not configured`, run in the **foreground** with a
   bounded duration.

## Project goals

Single firmware with **switchable apps** (no reflashing to change modes), cycled via the
BOOT button and/or IMU gestures. Planned apps, in priority order:

1. **Watch face** — NTP time over WiFi
2. **Now playing / album art** (may require a host connection — confirm before building)
3. **Image viewer** from microSD
4. **Data logger** to microSD
5. **Web server** on-device and/or MQTT client for home automation

Constraint: **no external components to wire up.** Everything must use onboard
peripherals — but Owen **does have a microSD card** for the slot, so SD-backed features
(image viewer, data logger, cached album art) are on the table.

## UI text sizing

The panel is **172px wide** and the built-in font is **6px per char per size step**.
Starting at the standard `x = 8` margin, a single line holds:

| Size | px/char | Max chars at x=8 | Use for |
|---|---|---|---|
| 1 | 6 | **27** | headers, hex stream, tiny captions only |
| 2 | 12 | **13** | body text, data values — the default |
| 3 | 18 | **9** | emphasis: big day/date, track title |
| 5 | 30 | **5** | the clock's HH:MM (exactly 150px) |

Text that exceeds the budget **wraps and looks broken**. Every wrapping bug so far came
from counting characters by hand and getting it wrong — `[UPTM] 00:12:34` is 15 chars,
`[HTTP] SERVING` is 14, `[SD  ] NO CARD` is 14. All three overflowed.

**So don't count by hand. Use the auto-fitting helpers:**
- `tPrintFit(x, y, maxSize, color, fmt, ...)` — largest size that fits, down to 1
- `tFieldFit(x, y, maxSize, tag, value, color)` — same for `[TAG] value`
- `tStat(x, y, label, value, size, color)` — dim small label with a big value beneath;
  use when the value deserves to be large and `[TAG] value` would have to shrink

Rules of thumb: **keep tags to 2–4 chars** (`SD`, `CPU`, `TMP`, `NET`) and never pad them
for alignment — spaces cost width. Prefer `tStat` over a long `[TAG] value`. Owen's stated
preference is **bigger text**: default to size 2, reach for size 3 on the things that
matter, and treat size 1 as a last resort.


## Performance rules

1. **`Serial.setTxTimeoutMs(0)` is load-bearing.** USB CDC writes block until a host drains
   the port; without this, every log line can freeze the render loop.
2. **Never call the WiFi stack per frame.** `WiFi.RSSI()` / `localIP().toString()` at 25fps
   caused visible stalls plus a `String` allocation each frame. Cache and refresh ~1Hz.
3. Each frame pushes ~110KB over SPI (~11ms). Keep per-frame work cheap.

