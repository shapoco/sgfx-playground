#!/bin/bash
# Build the demo for the PC and write frames as PNG files (no board needed).
# BOARD=rp2350-touch-lcd-2: its 320x240 screen and tank; otherwise those of the
# CoreP4X. The arguments go to host/main.cpp:
#
#   ./preview.sh -x "pose 70 20" -t 2 shot.png               # held at a pitch of 70, a roll of 20 degrees
#   ./preview.sh -x "swing 25" -t 2 -n 8 -i 0.1 -g 4 sheet.png  # swung to and fro
set -eu
cd "$(dirname "$0")"
: "${SHAPOGFX_PATH:?set SHAPOGFX_PATH to a clone of https://github.com/shapoco/shapo-gfx}"
BOARD="${BOARD:-m5corep4x}"
B="build_host/${BOARD}"
mkdir -p "$B"
cmake -S host -B "$B" -DBOARD="$BOARD" -DCMAKE_BUILD_TYPE=Release > "$B/log.txt" 2>&1 \
  && cmake --build "$B" -j >> "$B/log.txt" 2>&1 \
  || { grep -E -A5 "error|Error" "$B/log.txt" | head -60 >&2; exit 1; }
"./$B/preview" "$@"
