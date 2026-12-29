#!/bin/bash
# While working on it: build and flash several boards at once.   tools/flash2.sh m5cores3:/dev/ttyACM1 m5corep4x:/dev/ttyACM2
cd "$(dirname "$0")/.."
source "${IDF_PATH}/export.sh" > /dev/null 2>&1
for a in "$@"; do (
  b=${a%%:*}; p=${a#*:}; cd "$b"; mkdir -p build
  idf.py reconfigure build > build/log.txt 2>&1 || { echo "$b: build failed"; grep -E -A3 "error:|Error" build/log.txt | cut -c1-220 | head -30; exit 1; }
  grep -o "vigil.bin binary size.*" build/log.txt
  idf.py -p "$p" -b 921600 flash > build/flash.txt 2>&1 && echo "$b: flashed" || { echo "$b: flash failed"; tail -4 build/flash.txt; }
) & done; wait
