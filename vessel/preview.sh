#!/bin/bash
# Build the demo for the PC and write frames as PNG files (no board needed).
# BOARD=m5corep4x: its 480x480 screen; otherwise 320x240 with the CYD's memory.
# The arguments go to host/main.cpp:
#
#   ./preview.sh -t 12.5 shot.png           # the frame at 12.5 seconds
#   ./preview.sh -x "seek 60" -t 1 a.png    # at 61 seconds, without computing the minute before
#   ./preview.sh -x "seek 60" -n 12 -i 1.5 -g 4 sheet.png   # 12 frames in one picture
#   ./preview.sh -n 30 -i 0.033 -a anim.png # an animated PNG (plays in a browser)
set -eu
cd "$(dirname "$0")"
: "${SHAPOGFX_PATH:?set SHAPOGFX_PATH to a clone of https://github.com/shapoco/shapo-gfx}"
BOARD="${BOARD:-cyd}"
B="build_host/${BOARD}"
mkdir -p "$B"
cmake -S host -B "$B" -DBOARD="$BOARD" -DCMAKE_BUILD_TYPE=Release > "$B/log.txt" 2>&1 \
  && cmake --build "$B" -j >> "$B/log.txt" 2>&1 \
  || { grep -E -A5 "error|Error" "$B/log.txt" | head -60 >&2; exit 1; }
"./$B/preview" "$@"
