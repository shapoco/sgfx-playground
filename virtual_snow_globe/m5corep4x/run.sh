#!/bin/bash
# Build and flash. Pass the port as the first argument, or let esptool find it.
set -eux
IDF_PATH="${IDF_PATH:-${HOME}/esp/esp-idf}"
cd "$(dirname "$0")"
: "${SHAPOGFX_PATH:?set SHAPOGFX_PATH to a clone of https://github.com/shapoco/shapo-gfx (1.27.0 or newer)}"
export SHAPOGFX_PATH
source "${IDF_PATH}/export.sh"
# reconfigure: the source lists are globbed, so a new file is seen only then
idf.py reconfigure build
if [ $# -ge 1 ]; then idf.py -p "$1" flash; else idf.py flash; fi
