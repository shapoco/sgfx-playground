#!/bin/bash
# Build the application for the PC and write frames as PNG files (no board
# needed). The arguments go to host/main.cpp:
#
#   ./preview.sh                       # preview.png, the frame at 1 second
#   ./preview.sh -t 12.5 shot.png      # the frame at 12.5 seconds
#   ./preview.sh -n 4 -i 0.5 anim.png  # anim_000.png .. anim_003.png, 0.5 s apart
#   ./preview.sh -n 8 -i 0.1 -g 4 sheet.png  # the 8 frames in one picture, 4 per row
#   ./preview.sh -n 30 -i 0.033 -a anim.png  # an animated PNG (plays in a browser)
#   ./preview.sh -p 240,240            # with the screen touched at (240, 240)
#   ./preview.sh -c 2026-12-19T21:00   # with the clock at 21:00 at time 0
set -eu
cd "$(dirname "$0")"
: "${SHAPOGFX_PATH:?set SHAPOGFX_PATH to a clone of https://github.com/shapoco/shapo-gfx (1.27.0 or newer)}"
export SHAPOGFX_PATH
cmake -S host -B build_host -DCMAKE_BUILD_TYPE=Release > build_host.log 2>&1 \
  && cmake --build build_host -j >> build_host.log 2>&1 \
  || { cat build_host.log >&2; exit 1; }
./build_host/preview "$@"
