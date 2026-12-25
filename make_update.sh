#!/bin/bash
# Builds the firmware and puts a ready-to-upload update file on your Desktop.
# Usage (in Terminal, inside the ats25x1_retro folder):   bash make_update.sh
set -e
cd "$(dirname "$0")"
export PATH="$PATH:$HOME/.platformio/penv/bin"

if ! command -v pio >/dev/null 2>&1; then
  echo "PlatformIO ('pio') was not found. Follow Part 2 of INSTALL_MAC.md first."
  exit 1
fi

pio run

VER=$(grep -m1 '#define FW_VERSION' src/main.cpp | sed 's/.*"\(.*\)".*/\1/')
OUT="$HOME/Desktop/ats25x1_update_v${VER}.bin"
cp .pio/build/ats25x1/firmware.bin "$OUT"

echo
echo "Done!  Update file:  $OUT"
echo "On the radio: MENU > WIFI > FIRMWARE UPDATE, then open the address shown in Chrome, Edge, Firefox or Safari"
echo "and upload that file."
