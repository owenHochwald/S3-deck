# S3Deck

Ten-app firmware for the **Waveshare ESP32-S3-LCD-1.47B**. One build, no reflashing to
switch modes — press BOOT to cycle panels. Phosphor-green terminal aesthetic throughout,
updates over WiFi.

<sub>Everything here is verified on real hardware. If you own this board, it should work
out of the box once your WiFi is in `.env`.</sub>

## Panels

| # | Panel | Needs | What you get |
|---|---|---|---|
| 0 | **CLOCK** | WiFi | NTP watch face, millisecond readout, minute sweep bar |
| 1 | **SYS** | — | chip, memory and peripheral status |
| 2 | **MOTION** | IMU | live accel + gyro with a tilt bubble |
| 3 | **WEB** | WiFi | server status and route list |
| 4 | **IMG** | SD | PNG/JPEG gallery from `/images`, auto-advancing |
| 5 | **LOG** | SD | telemetry appended to `/telemetry.csv` |
| 6 | **MON** | — | dashboard auto-paging NET / SYS / SENSORS every 5s |
| 7 | **MUSIC** | WiFi + Mac | Apple Music track and album art, streamed live |
| 8 | **GAME** | IMU | DODGE — tilt to steer, difficulty ramps, auto-restarts |
| 9 | **MATRIX** | — | falling-glyph rain; also the idle screensaver |

Panels degrade instead of failing: no SD card shows a setup screen, no WiFi shows
`OFFLINE`. The HTTP server and telemetry logger run continuously in the background
regardless of which panel is on screen.

## Hardware

**Waveshare ESP32-S3-LCD-1.47B** — 16MB flash, 8MB OPI PSRAM, 1.47" ST7789 172×320 IPS,
QMI8658 6-axis IMU, WS2812 RGB LED, microSD (SDMMC), WiFi + BLE 5.

> [!IMPORTANT]
> **On the B variant the backlight is GPIO 46, not 48.** Nearly every pinout online —
> including the `esp-cpp/espp` BSP — documents the non-B board, where it is 48. On the B,
> GPIO 48 is I2C SDA. The wrong pin gives a totally black screen with **no glow and no
> error**, because `gfx->begin()` returns `true` regardless (there is no MISO line, so the
> driver cannot read the panel back).

There is **no touch panel** on this variant. An I2C scan shows `0x7E`, but it ACKs with
zero data and sits in the I2C reserved range (`0x78`–`0x7F`) — it is not a device.

Verified pinout, bring-up notes and the full gotcha list: **[docs/HARDWARE.md](docs/HARDWARE.md)**.

## Setup

Requires [`arduino-cli`](https://arduino.github.io/arduino-cli/) with the `esp32:esp32`
core, plus libraries `GFX Library for Arduino`, `Adafruit NeoPixel`, `PNGdec`, `JPEGDEC`.

```sh
git clone https://github.com/owenHochwald/S3-deck.git && cd S3-deck
cp .env.example .env          # WiFi SSID/password (2.4GHz only), timezone
./tools/build.sh --upload     # first flash, over USB
```

`.env` never enters git. `tools/build.sh` regenerates `secrets.h` from it before every
compile, so **always build through the wrapper**.

> [!TIP]
> The ESP32-S3 cannot see 5GHz networks at all — a 5GHz SSID is the most common reason
> "the password is right but it won't connect".

## Updating over the air

After the first USB flash you never need the cable again:

```sh
./tools/build.sh --ota                 # board advertises as s3deck.local
./tools/build.sh --ota 10.0.0.42       # or target it by IP
```

Or upload a built image from anywhere:

```sh
curl -F "firmware=@build/S3Deck.ino.bin" http://<board-ip>/api/ota
```

The screen shows a full-screen progress readout and the LED turns amber while flashing.
Updates write to the **inactive** partition slot, so a failed update cannot brick the
board — it boots the previous image. Set `OTA_PASSWORD` in `.env` to require a password.

> `espota.py` prints `Unexpected response from device: '384'` **on success** — the board
> reboots before its final ack. Confirm an update landed via `uptime_s` in `/api/status`.

## API

| Route | Purpose |
|---|---|
| `GET /` | live dashboard, styled to match the board |
| `GET /api/status` | full telemetry: chip, memory, net, storage, IMU, time, now-playing |
| `GET /api/ping` | liveness check |
| `GET /api/sd?path=/` | SD directory listing |
| `GET /api/log` | tail of `telemetry.csv` |
| `GET /api/led?c=RRGGBB` | set the RGB LED |
| `POST /api/nowplaying` | push track metadata (form-encoded) |
| `POST /api/art` | push album art (multipart PNG) |
| `POST /api/ota` | firmware update |

CORS is enabled, so browser clients can call the board directly.

`load_pct` is **loop utilisation** — the share of wall time `loop()` spends working rather
than idling. It is not a FreeRTOS-wide CPU figure.

## Companion tools

**`web/index.html`** — self-contained API console. Open it in a browser, enter the board's
IP (remembered locally). Live sparklines for loop load, heap, RSSI and accel magnitude,
plus controls for every endpoint.

**`tools/applemusic_bridge.py`** — pushes the current Apple Music track and album art from
a Mac. Standard library only; shells out to `osascript` and `sips`.

```sh
python3 tools/applemusic_bridge.py          # auto-discovers the board by MAC
python3 tools/applemusic_bridge.py --debug  # if it reports "nothing playing"
```

Artwork streams into PSRAM, so **the MUSIC panel needs no SD card**. macOS will prompt for
Automation permission the first time it drives Music.app.

## microSD (optional)

Only the IMG and LOG panels need it. Format **FAT32 / MS-DOS (FAT)**, scheme **Master Boot
Record** — exFAT (the default on cards over 32GB) mounts nothing. Put images in `/images`;
PNG and JPEG both work, and large photos are decoded at a reduced scale to fit the panel.

## Layout

```
S3Deck.ino          boot sequence, panel registry, button, heartbeat
board.{h,cpp}       pins, canvas, LED, SD, I2C, button, loop-load metric
ui.{h,cpp}          terminal UI primitives (auto-fitting text helpers)
imu.{h,cpp}         QMI8658 driver
nowplaying.{h,cpp}  track state + PSRAM album-art decode
ota.{h,cpp}         over-the-air updates with on-screen progress
app_*.cpp           one file per panel
tools/              build wrapper, secrets generator, Apple Music bridge
web/                API console
```

### Adding a panel

Subclass `App` (see `apps.h`), implement `name()` and `render()`, add a factory to
`apps.h`, and register it in the `gApps[]` array in `S3Deck.ino`.

Two rules that are easy to get wrong:

- **Use the auto-fitting text helpers** (`tPrintFit`, `tFieldFit`, `tStat`), not fixed
  sizes. The panel is 172px wide and the font is 6px/char/size — that is 27 characters at
  size 1, **13 at size 2**, 9 at size 3. Hand-counting is how wrapped lines ship.
- **Never call the WiFi stack per frame.** `WiFi.RSSI()` and `localIP().toString()` at
  25fps stall the render loop and allocate a `String` each frame. Cache at ~1Hz.

## License

MIT
