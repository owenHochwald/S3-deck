# ESP32-S3-LCD-1.47B Multi-App Firmware

Single firmware with **ten switchable apps** for the Waveshare ESP32-S3-LCD-1.47B —
press the BOOT button **or double-tap the case** to cycle. Phosphor-green terminal aesthetic throughout.

| # | App | Needs | What it does |
|---|---|---|---|
| 0 | CLOCK | WiFi | NTP watch face with millisecond readout and minute sweep |
| 1 | SYS | — | chip / memory / peripheral telemetry |
| 2 | MOTION | IMU | live accel + gyro with a tilt bubble |
| 3 | WEB | WiFi | HTTP server status and routes |
| 4 | IMG | SD | PNG/JPEG gallery from `/images`, auto-advancing |
| 5 | LOG | SD | appends telemetry to `/telemetry.csv` |
| 6 | MON | — | telemetry dashboard, auto-paging NET / SYS / SENSORS |
| 7 | MUSIC | WiFi | Apple Music now playing + album art, streamed from a Mac |
| 8 | GAME | IMU | DODGE — tilt to steer between falling blocks |
| 9 | MATRIX | — | falling-glyph rain; also the idle screensaver |

## Hardware

Waveshare **ESP32-S3-LCD-1.47B** — the *B* variant. 16MB flash, 8MB OPI PSRAM,
1.47" ST7789 172x320 IPS, QMI8658 6-axis IMU, WS2812 RGB LED, microSD, WiFi + BLE 5.

> **The B variant's backlight is GPIO 46, not 48.** Almost every pinout online — including
> the `esp-cpp/espp` BSP — documents the non-B board. On the B, GPIO 48 is I2C SDA.
> Wrong backlight pin gives a completely black screen with no glow and no error.

Full verified pinout and debugging notes: **[docs/HARDWARE.md](docs/HARDWARE.md)**.

## Quick start

```sh
cp .env.example .env        # add your 2.4GHz WiFi credentials and timezone
./tools/build.sh --upload   # generates secrets.h, compiles, flashes
```

Requires `arduino-cli` with the `esp32:esp32` core, plus these libraries:
`GFX Library for Arduino`, `Adafruit NeoPixel`, `PNGdec`, `JPEGDEC`.

## Companions

- **`web/index.html`** — self-contained API console. Open it in a browser, enter the
  board's IP: live sparklines for loop load / heap / RSSI / accel, plus controls for every
  endpoint.
- **`tools/applemusic_bridge.py`** — pushes the current Apple Music track and album art
  from a Mac. Standard library only; needs no SD card since art streams into PSRAM.

  ```sh
  python3 tools/applemusic_bridge.py          # auto-discovers the board
  python3 tools/applemusic_bridge.py --debug  # if it says "nothing playing"
  ```

## API

`GET /` dashboard · `GET /api/status` full telemetry JSON · `GET /api/ping` ·
`GET /api/led?c=RRGGBB` · `POST /api/nowplaying` · `POST /api/art` ·
`GET /api/sd?path=/` (directory listing) · `GET /api/log` (telemetry CSV tail) ·
`GET /api/i2c?addr=6B` (raw register dump)

CORS is enabled so the local console can reach the board.

## Layout

```
S3Deck.ino     boot sequence, app registry, button, heartbeat
board.{h,cpp}       pins, canvas, LED, SD, I2C, button, loop-load metric
ui.{h,cpp}          terminal UI primitives (auto-fitting text helpers)
imu.{h,cpp}         QMI8658 driver
nowplaying.{h,cpp}  track state + PSRAM album-art decode
gesture.{h,cpp}     double-tap detection from the IMU
app_*.cpp           one file per app
tools/              build wrapper, secrets generator, Apple Music bridge
web/                API console
```

Secrets live in `.env` (gitignored) and are compiled in via a generated `secrets.h`.
Always build through `tools/build.sh` so that header stays current.

## Notes

- **No touch panel.** The `0x7E` address seen in an I2C scan ACKs but returns no
  data — `0x78`–`0x7F` is the I2C reserved range, so that ACK is an artifact, not a
  device. This board is the non-touch variant.
- **Telemetry logs continuously**, driven from `loop()` rather than from the LOG
  screen's `render()` — a logger that only records while you're looking at it isn't a
  logger. Read it back with `GET /api/log`.
- **Screensaver** kicks in after 90s idle (detected via the IMU), but never over the
  clock, music, game, or matrix screens — those are things you watch on purpose.
