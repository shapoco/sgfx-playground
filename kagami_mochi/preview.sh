#!/bin/bash
# Build the demo for the PC and write frames as PNG files (no board needed).
# The arguments go to host/main.cpp; -x gives a command of the serial console:
#
#   ./preview.sh -t 3 shot.png                              # 3 s after the start
#   ./preview.sh -x "make 0" -t 2 -n 8 -i 0.25 -g 4 sheet.png  # the finished work
#   ./preview.sh -x "shake 1.8 3.5" -t 20 -n 60 -i 0.1 -a anim.png
set -eu
cd "$(dirname "$0")"
: "${SHAPOGFX_PATH:?set SHAPOGFX_PATH to a clone of https://github.com/shapoco/shapo-gfx}"
B=build_host
mkdir -p "$B"
cmake -S host -B "$B" -DCMAKE_BUILD_TYPE=Release > "$B/log.txt" 2>&1 \
  && cmake --build "$B" -j4 >> "$B/log.txt" 2>&1 \
  || { grep -E -A5 "error|Error" "$B/log.txt" | head -60 >&2; exit 1; }
"./$B/preview" "$@"
