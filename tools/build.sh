#!/usr/bin/env bash
# Build/flash helper. Regenerates secrets.h from .env first, so credentials
# always come from the environment rather than tracked source.
#
#   ./tools/build.sh                compile only
#   ./tools/build.sh --upload       compile then flash over USB
#   ./tools/build.sh --ota [host]   compile then flash over WiFi
#   ./tools/build.sh --gen-only     just regenerate secrets.h
#
# --ota resolves the target from, in order: the argument, ESP32_HOST in the
# environment, ESP32_HOST in .env, then s3deck.local.
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
cd "$ROOT"

FQBN="esp32:esp32:esp32s3:USBMode=hwcdc,CDCOnBoot=cdc,FlashMode=qio,FlashSize=16M,PartitionScheme=app3M_fat9M_16MB,PSRAM=opi,UploadSpeed=921600"
BUILD_DIR="$ROOT/build"

python3 tools/gen_secrets.py
[ "${1:-}" = "--gen-only" ] && exit 0

arduino-cli compile -b "$FQBN" --output-dir "$BUILD_DIR" .

case "${1:-}" in
  --upload)
    PORT="${2:-$(ls /dev/cu.usbmodem* 2>/dev/null | head -n1)}"
    if [ -z "$PORT" ]; then
      echo "No /dev/cu.usbmodem* found. Plug the board in, or pass the port." >&2
      exit 1
    fi
    echo "Uploading to $PORT"
    arduino-cli upload -b "$FQBN" -p "$PORT" --input-dir "$BUILD_DIR" .
    ;;

  --ota)
    HOST="${2:-${ESP32_HOST:-}}"
    if [ -z "$HOST" ] && [ -f .env ]; then
      HOST="$(grep -E '^ESP32_HOST=' .env | head -n1 | cut -d= -f2- | tr -d '"'"'"' ' || true)"
    fi
    HOST="${HOST:-s3deck.local}"

    BIN="$BUILD_DIR/$(basename "$ROOT").ino.bin"
    if [ ! -f "$BIN" ]; then
      echo "Firmware image not found at $BIN" >&2
      exit 1
    fi

    ESPOTA="$(find "$HOME/Library/Arduino15/packages/esp32/hardware/esp32" \
              -name espota.py -maxdepth 3 2>/dev/null | head -n1)"
    if [ -z "$ESPOTA" ]; then
      echo "espota.py not found in the installed esp32 core." >&2
      exit 1
    fi

    PW=""
    if [ -f .env ]; then
      PW="$(grep -E '^OTA_PASSWORD=' .env | head -n1 | cut -d= -f2- | tr -d '"'"'"' ' || true)"
    fi

    echo "OTA -> $HOST  ($(wc -c < "$BIN" | tr -d ' ') bytes)"
    if [ -n "$PW" ]; then
      python3 "$ESPOTA" -i "$HOST" -p 3232 -f "$BIN" -a "$PW" -r
    else
      python3 "$ESPOTA" -i "$HOST" -p 3232 -f "$BIN" -r
    fi
    ;;
esac
