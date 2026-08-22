# ESP32-S3-LCD-1.47B Project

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

## Build and flash

`arduino-cli` is installed and is the primary workflow (not the Arduino IDE GUI).

```sh
FQBN="esp32:esp32:esp32s3:USBMode=hwcdc,CDCOnBoot=cdc,FlashMode=qio,FlashSize=16M,PartitionScheme=app3M_fat9M_16MB,PSRAM=opi,UploadSpeed=921600"

arduino-cli compile -b "$FQBN" .
arduino-cli upload  -b "$FQBN" -p /dev/cu.usbmodem101 .
```

Libraries in use (already installed under `~/Documents/Arduino/libraries`):
`GFX Library for Arduino` 1.6.5, `Adafruit NeoPixel`, `lvgl` 9.5.0, `PNGdec`, `TFT_eSPI`.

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

## Architecture

Single firmware, six apps. The **BOOT button (GPIO 0) cycles between them** — no
reflashing to change modes. Apps degrade gracefully when hardware is missing (no SD card
shows an instruction screen rather than crashing).

| # | App | Needs | What it does |
|---|---|---|---|
| 0 | CLOCK | WiFi | NTP watch face, ms readout, minute sweep |
| 1 | SYS | — | chip/memory/peripheral telemetry |
| 2 | MOTION | IMU | live accel/gyro + tilt bubble |
| 3 | WEB | WiFi | HTTP server status; routes listed on screen |
| 4 | IMG | SD | PNG gallery from `/images`, auto-advances |
| 5 | LOG | SD | appends telemetry to `/telemetry.csv` every 5s |
| 6 | MON | — | full telemetry dashboard, auto-pages NET/SYS/SENSORS every 5s |
| 7 | MUSIC | WiFi | Apple Music now playing + album art, pushed from the Mac |
| 8 | GAME | IMU | DODGE — tilt to steer, auto-restarts after a crash |

The HTTP server runs whenever WiFi is up, independent of the visible app — `webServerTick()`
is pumped from `loop()`.

### API

| Route | Purpose |
|---|---|
| `GET /` | live dashboard, styled to match the board |
| `GET /api/status` | full telemetry JSON (see below) |
| `GET /api/led?c=RRGGBB` | set the RGB LED |
| `POST /api/nowplaying` | form-encoded track metadata |
| `POST /api/art` | multipart PNG album art, streamed into PSRAM |
| `GET /api/ping` | liveness check for the console |

CORS is enabled so `web/index.html` can talk to the board from `file://`.

`load_pct` is **loop utilisation** — the share of wall time `loop()` spends working rather
than idling in its delay. It is not a FreeRTOS-wide CPU figure; don't present it as one.

`/api/status` returns nested sections: `chip` (model, revision, cores, MHz, SDK, die temp,
reset reason), `memory` (heap free/total/min/max-alloc, PSRAM, flash, sketch), `net` (SSID,
IP, gateway, subnet, DNS, BSSID, RSSI, channel, MAC), `storage`, `imu` (accel, gyro, pitch,
roll, temp), `time`, `nowplaying`, plus `uptime_s` and `requests`.

### UI conventions

Phosphor-green terminal aesthetic. **Use `ui.h` primitives, not raw GFX calls**, so every
app looks like one system: `tPrint`, `tRule`, `tField`, `tBar`, `tCorners`, `tScanlines`
(call LAST), `tCursor`, `tHexStream`. Palette is `C_PHOS` / `C_PHOS_MID` / `C_PHOS_DARK`
/ `C_AMBER` / `C_ALERT` in `board.h`. Body text at size 2–3; size 1 only for headers and
the hex stream. RGB LED stays green.

Rendering goes through a **PSRAM-backed canvas** (`Arduino_Canvas`): draw everything, then
`gfxFlush()` pushes one clean frame. Never draw straight to the panel.

### Text sizing — READ THIS BEFORE ADDING UI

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

## Files

- `Hello_World.ino` — entry point: boot sequence, app registry, button, heartbeat
- `board.h` / `board.cpp` — pins, canvas, LED, SD, I2C, button debounce
- `ui.h` / `ui.cpp` — terminal UI primitives
- `imu.h` / `imu.cpp` — QMI8658 driver (±8g / ±512dps; verified 1g flat)
- `config.h` — WiFi credentials, timezone, clock format
- `apps.h` + `app_*.cpp` — one file per app
- `nowplaying.h` / `nowplaying.cpp` — now-playing state + PSRAM album-art decode
- `app_game.cpp` — DODGE, the tilt-controlled game
- `tools/applemusic_bridge.py` — Mac-side Apple Music bridge
- `tools/gen_secrets.py`, `tools/build.sh` — .env -> secrets.h, build wrapper
- `web/index.html` — local API console
- `.env.example` — template for `.env`
- `../BoardCheck/BoardCheck.ino` — no-display liveness test: serial info dump, I2C scan,
  RGB LED cycle. Use this first when something seems dead.

## Configuration and secrets

Credentials live in **`.env`** (gitignored), never in tracked source.
`tools/gen_secrets.py` turns `.env` into `secrets.h` (also gitignored), which `config.h`
includes. **Always build through the wrapper** so the header is regenerated:

```sh
./tools/build.sh              # compile
./tools/build.sh --upload     # compile + flash (auto-detects the port)
./tools/build.sh --gen-only   # just refresh secrets.h
```

Start from `.env.example`. `ESP32_HOST` is optional — leave it blank and the Mac bridge
finds the board by MAC in the ARP table.

## API console

`web/index.html` is a self-contained local client — open it in a browser, enter the board
IP (remembered in localStorage). It polls `/api/status`, renders live sparklines for loop
load / heap / RSSI / accel magnitude, and can drive every endpoint: set the LED, push
now-playing metadata, upload album art. It runs from `file://`, which is why the firmware
sends CORS headers.

## Now Playing bridge (Apple Music)

The ESP32 cannot query Music.app directly, so `tools/applemusic_bridge.py` runs on the Mac
and pushes to the board. Stdlib only — it shells out to `osascript` and `sips`, so there is
nothing to install.

```sh
python3 tools/applemusic_bridge.py            # auto-discovers the board via ARP
python3 tools/applemusic_bridge.py --host IP  # or point it explicitly
```

It polls every 2s, pushes metadata each tick, and re-sends artwork **only when the track
changes** (that's the expensive part). Artwork is resized host-side to 160x160 PNG by
`sips`, then decoded once on-device into a PSRAM RGB565 buffer — `NP_ART_DIM` in
`nowplaying.h` must match `ART_DIM` in the script.

**macOS will prompt for Automation permission** the first time it drives Music.app. If the
bridge reports "nothing playing" while music is audible, run it with `--debug` — it now
surfaces AppleScript errors instead of swallowing them, and a denied permission shows up
as error `-1743`.

**AppleScript gotchas that already bit us:**
1. A raw control character (`\x1f`) as a field delimiter is a **syntax error** inside an
   AppleScript string literal. Use a printable delimiter (`|@@|`).
2. The `¬` line-continuation gets mangled through `osascript -e`. Build long strings with
   successive `set out to out & ...` lines instead.
3. Wrap every property read in its own `try` — Apple Music cloud tracks don't always expose
   `database ID`, and one failure used to lose the whole record.

**Album art needs no SD card** — it streams over WiFi straight into PSRAM.

## microSD

Not yet working. All four mount attempts (4-bit/1-bit, 40MHz→400kHz) fail at
`mount_to_vfs (0xffffffff)` — the card is *detected* but the filesystem won't mount, which
points to **exFAT rather than FAT32**. Fix: Disk Utility → Erase → **MS-DOS (FAT)**,
scheme **Master Boot Record**. The IMG and LOG apps light up automatically once it mounts.
