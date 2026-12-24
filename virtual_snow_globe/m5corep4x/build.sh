#!/bin/bash
# Build the firmware. IDF_PATH is the ESP-IDF directory (the one that holds
# export.sh); v5.5 is what this is built against.
set -eux
IDF_PATH="${IDF_PATH:-${HOME}/esp/esp-idf}"
cd "$(dirname "$0")"
: "${SHAPOGFX_PATH:?set SHAPOGFX_PATH to a clone of https://github.com/shapoco/shapo-gfx (1.27.0 or newer)}"
export SHAPOGFX_PATH
source "${IDF_PATH}/export.sh"
# reconfigure: the source lists are globbed, so a new file is seen only then
idf.py reconfigure build
