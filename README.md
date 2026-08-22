# ESP32-S3-LCD-1.47B Multi-App Firmware

Single firmware with **ten switchable apps** for the Waveshare ESP32-S3-LCD-1.47B —
press the BOOT button to cycle. Phosphor-green terminal aesthetic throughout.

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
./tools/build.sh --upload   # generates secrets.h, compiles, flashes over USB
```

After the first USB flash you never need the cable again:

```sh
./tools/build.sh --ota                 # finds the board at s3deck.local
./tools/build.sh --ota 10.0.0.42       # or target it directly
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
ota.{h,cpp}         over-the-air updates with on-screen progress
app_*.cpp           one file per app
tools/              build wrapper, secrets generator, Apple Music bridge
web/                API console
```

Secrets live in `.env` (gitignored) and are compiled in via a generated `secrets.h`.
Always build through `tools/build.sh` so that header stays current.

## Over-the-air updates

Two paths, both writing into the inactive OTA slot so a failed update can't brick
the board — it simply boots the previous image.

1. **Network port** — `./tools/build.sh --ota`. The board advertises itself as
   `s3deck.local` on port 3232. Set `OTA_PASSWORD` in `.env` to require a password.
2. **Web upload** — `POST` a firmware image to `/api/ota`:
   ```sh
   curl -F "firmware=@build/S3Deck.ino.bin" http://<board-ip>/api/ota
   ```

Either way the display switches to a full-screen progress readout ("DO NOT UNPLUG")
and the RGB LED turns amber, then the board reboots into the new firmware.

The `app3M_fat9M_16MB` partition scheme already provides `ota_0` and `ota_1` at 3MB
each, so no repartitioning is needed — the firmware currently uses ~39% of a slot.

## Notes

- **No touch panel.** The `0x7E` address seen in an I2C scan ACKs but returns no
  data — `0x78`–`0x7F` is the I2C reserved range, so that ACK is an artifact, not a
  device. This board is the non-touch variant.
- **Telemetry logs continuously**, driven from `loop()` rather than from the LOG
  screen's `render()` — a logger that only records while you're looking at it isn't a
  logger. Read it back with `GET /api/log`.
- **Screensaver** kicks in 90s after the last button press, but never over the clock,
  music, game, or matrix screens — those are things you watch on purpose.
