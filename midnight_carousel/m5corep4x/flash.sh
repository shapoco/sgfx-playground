#!/bin/bash
# Build what changed and flash it: flash.sh PORT [app]   ("app": the application alone)
set -eu
cd "$(dirname "$0")"
: "${SHAPOGFX_PATH:?set SHAPOGFX_PATH to a clone of https://github.com/shapoco/shapo-gfx}"
export SHAPOGFX_PATH
IDF_PATH="${IDF_PATH:-${HOME}/esp/esp-idf}"
source "${IDF_PATH}/export.sh" > /dev/null 2>&1
if [ "${2:-}" = app ]; then
  if ! ninja -C build all > build/flash.log 2>&1; then grep -E "error:|FAILED" build/flash.log | cut -c1-300; exit 1; fi
  idf.py -p "$1" app-flash 2>&1 | grep -E "error|Wrote|Hash|FAILED"
else
  idf.py -p "$1" flash 2>&1 | tail -4
fi
