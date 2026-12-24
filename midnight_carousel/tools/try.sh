#!/bin/bash
# Preview sheet, then build, flash and measure: try.sh "SECONDS OF THE SHEET" ["SECONDS TO MEASURE"]
# Needs SHAPOGFX_PATH and IDF_PATH; PORT is the serial port (default /dev/ttyACM0).
cd "$(dirname "$0")/.."
PORT=${PORT:-/dev/ttyACM0}; B=m5corep4x
./preview.sh -t 1 build_host/one.png || exit 1
[ -n "${1:-}" ] && tools/shots.sh build_host/sheet.png 4 $1
[ -n "${2:-}" ] || exit 0
$B/build.sh > build_host/firmware.log 2>&1 || { grep -E "error:" build_host/firmware.log | cut -c1-250; exit 1; }
$B/flash.sh "$PORT" app | tail -1
set -- $2; f=$1; shift; q=(); for t in "$@"; do q+=("seek $t"); done; tools/bench.sh "$PORT" "$f" "${q[@]}"
