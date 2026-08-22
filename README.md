# S3Deck

S3Deck is firmware for the Waveshare ESP32-S3-LCD-1.47B, the little 1.47-inch display
board with an IMU and an RGB LED on the back. It turns the board into ten screens you flip
through with the BOOT button — a clock, a couple of telemetry dashboards, an album-art
display, a photo gallery, a game — all in one build, so you never reflash just to change
what it's showing. Everything is styled like an old phosphor terminal, and once it's on
your network you update it over WiFi instead of plugging it in.

If you own this board, it should work as soon as you put your WiFi credentials in `.env`.
Everything here has been verified on real hardware.

One thing to know before you start: this is the **B** variant, and its backlight is on
**GPIO 46**, not GPIO 48. Almost every pinout you'll find online — including the
`esp-cpp/espp` board support package — describes the non-B board, where it's 48. On the B,
GPIO 48 is the I2C data line to the IMU. If you wire it up wrong you get a completely black
screen with no glow and no error message, because `gfx->begin()` returns `true` either way
(there's no MISO line, so the driver can't read the panel back to check). The full verified
pinout is in [docs/HARDWARE.md](docs/HARDWARE.md). This variant has no touch panel, so
don't go looking for one.

## The panels

Press BOOT to move to the next screen. Anything that needs hardware you don't have degrades
gracefully rather than failing — without an SD card the gallery shows you how to set one up,
without WiFi the clock says `OFFLINE`. The web server and the telemetry logger both keep
running in the background no matter which panel is on screen.

**CLOCK** is an NTP-synced watch face with a millisecond readout and a bar that sweeps once
per minute. **SYS** shows what the chip is and how it's doing — cores, clock, memory,
what's plugged in. **MOTION** gives you live accelerometer and gyroscope numbers with a
tilt bubble that rolls around as you move the board. **MON** is the bigger dashboard; it
pages itself through network, system and sensor readings every five seconds so nothing has
to be crammed in at unreadable sizes.

**WEB** shows the board's IP and what routes it's serving. **MUSIC** displays whatever is
playing in Apple Music on your Mac, album art and all, streamed over WiFi. **IMG** is a
photo gallery that reads PNGs and JPEGs off the SD card and advances on its own, and
**LOG** quietly appends telemetry to a CSV on that same card.

**GAME** is DODGE — tilt the board to steer between falling blocks; it speeds up as you
survive and restarts itself when you crash. **MATRIX** is falling-glyph rain, which also
takes over as a screensaver after 90 seconds of no button presses (though never over the
clock, music, game or matrix screens, since those are things you're probably watching on
purpose).

## Setup

You'll need [`arduino-cli`](https://arduino.github.io/arduino-cli/) with the `esp32:esp32`
core installed, plus four libraries: `GFX Library for Arduino`, `Adafruit NeoPixel`,
`PNGdec` and `JPEGDEC`.

```sh
git clone https://github.com/owenHochwald/S3-deck.git && cd S3-deck
cp .env.example .env          # fill in your WiFi and timezone
./tools/build.sh --upload     # first flash, over USB
```

Your credentials live in `.env`, which is never committed. The build script turns it into a
generated header before every compile, so always build through `tools/build.sh` rather than
calling `arduino-cli` directly — otherwise you'll be flashing stale credentials.

Make sure the network you give it is 2.4GHz. The ESP32-S3 cannot see 5GHz networks at all,
and that's far and away the most common reason a board that looks correctly configured
refuses to connect.

If you want the gallery and the logger, format a microSD card as **FAT32** (MS-DOS (FAT),
Master Boot Record scheme). Cards over 32GB usually ship as exFAT, which the board can't
mount at all. Drop your pictures in a folder called `/images` — PNG and JPEG both work, and
large photos get scaled down as they decode so they fit the screen.

## The Mac music bridge and the web console

The board can't ask Apple Music what's playing, so a small script on your Mac does it and
pushes the answer over. It's standard library only — no `pip install` — and it leans on
`osascript` and `sips`, which you already have.

```sh
python3 tools/applemusic_bridge.py          # finds the board on its own
python3 tools/applemusic_bridge.py --debug  # if it says "nothing playing"
```

It polls once a second and re-sends artwork only when the track changes. The art streams
straight into PSRAM, so the MUSIC panel works fine with no SD card in the slot. The first
time you run it, macOS will ask permission for your terminal to control Music — if you
don't grant it, the bridge will keep reporting "nothing playing" while music is obviously
playing, and `--debug` will tell you that's what happened.

For poking at the board directly, open `web/index.html` in a browser and type in its IP
(it'll remember it). You get live sparklines for loop load, free heap, signal strength and
accelerometer magnitude, plus buttons for every endpoint — set the LED colour, push a fake
track, upload album art.

## Updating over the air

After that first USB flash you can leave the cable in a drawer.

```sh
./tools/build.sh --ota                 # the board answers to s3deck.local
./tools/build.sh --ota 10.0.0.42       # or give it the IP directly
```

You can also upload a built image over HTTP from anywhere on the network:

```sh
curl -F "firmware=@build/S3Deck.ino.bin" http://<board-ip>/api/ota
```

While it's flashing the screen switches to a big progress readout and the LED turns amber,
which is deliberate — a board that looks frozen mid-update is a board somebody unplugs.
Updates are written to the spare partition slot, so a failed one can't brick anything; it
just boots the previous firmware. Set `OTA_PASSWORD` in `.env` if you'd rather not leave it
open.

Two quirks worth knowing. `espota.py` prints `Unexpected response from device: '384'` when
it *succeeds*, because the board reboots before sending its final acknowledgement — that
warning is not a failure. And the surest way to confirm an update actually landed is to
check `uptime_s` in `/api/status`; a small number means it rebooted into your new build.

## API

CORS is enabled, so you can call any of this straight from a browser.

| Route | What it does |
|---|---|
| `GET /` | live dashboard, styled to match the board |
| `GET /api/status` | everything: chip, memory, network, storage, IMU, time, now playing |
| `GET /api/ping` | quick liveness check |
| `GET /api/sd?path=/` | list what's on the SD card |
| `GET /api/log` | tail of `telemetry.csv` |
| `GET /api/led?c=RRGGBB` | set the RGB LED |
| `POST /api/nowplaying` | push track metadata (form-encoded) |
| `POST /api/art` | push album art (multipart PNG) |
| `POST /api/ota` | firmware update |

One note on `/api/status`: the `load_pct` field is loop utilisation — how much of its time
the main loop spends working rather than idling. It's a useful number, but it isn't a
FreeRTOS-wide CPU figure, so don't read it as one.
