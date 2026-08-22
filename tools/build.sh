#!/usr/bin/env bash
# Build/flash helper. Regenerates secrets.h from .env first, so credentials
# always come from the environment rather than tracked source.
#
#   ./tools/build.sh              compile only
#   ./tools/build.sh --upload     compile then flash
#   ./tools/build.sh --gen-only   just regenerate secrets.h
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
cd "$ROOT"

FQBN="esp32:esp32:esp32s3:USBMode=hwcdc,CDCOnBoot=cdc,FlashMode=qio,FlashSize=16M,PartitionScheme=app3M_fat9M_16MB,PSRAM=opi,UploadSpeed=921600"

python3 tools/gen_secrets.py
[ "${1:-}" = "--gen-only" ] && exit 0

arduino-cli compile -b "$FQBN" .

if [ "${1:-}" = "--upload" ]; then
  PORT="${2:-$(ls /dev/cu.usbmodem* 2>/dev/null | head -n1)}"
  if [ -z "$PORT" ]; then
    echo "No /dev/cu.usbmodem* found. Plug the board in, or pass the port explicitly." >&2
    exit 1
  fi
  echo "Uploading to $PORT"
  arduino-cli upload -b "$FQBN" -p "$PORT" .
fi
