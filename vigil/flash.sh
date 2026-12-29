#!/bin/bash
# While working on it: build one ESP board's directory without configuring it
# anew and flash the application alone.   ./flash.sh cyd /dev/ttyUSB0
# (a new .cpp file, or a board flashed for the first time: <board>/run.sh)
set -eu
cd "$(dirname "$0")/$1"
source "${IDF_PATH}/export.sh" > /dev/null 2>&1
idf.py build > build/log.txt 2>&1 || { grep -A3 " error: " build/log.txt | cut -c1-200 | head -30; exit 1; }
idf.py -p "$2" -b 921600 app-flash > build/flash.txt 2>&1 || { tail -5 build/flash.txt; exit 1; }
