#!/bin/bash
# Build and flash with picotool (load -f -x: it reboots a running program
# that logs over USB into BOOTSEL, writes and starts the new one). Or hold
# BOOT while plugging the USB cable in and copy build/slit_scan_waltz.uf2 to the RPI-RP2
# drive that appears.
set -eu
cd "$(dirname "$0")"
./build.sh
PICOTOOL=${PICOTOOL:-$(command -v picotool || ls -d "$HOME"/.pico-sdk/picotool/*/picotool/picotool 2>/dev/null | sort | tail -1)}
"$PICOTOOL" load -f -x build/slit_scan_waltz.uf2
