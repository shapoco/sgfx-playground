#!/bin/bash
# Build the firmware: build/slit_scan_waltz.uf2 and build/slit_scan_waltz.elf. Arguments go to the
# cmake configure step, e.g. ./build.sh -DBOARD_LCD_FLIP=ON
# The Pico SDK (2.3 or later) comes from $PICO_SDK_PATH, default
# ~/pico/pico-sdk; the compiler is arm-none-eabi-gcc from the PATH.
set -eu
cd "$(dirname "$0")"
: "${SHAPOGFX_PATH:?set SHAPOGFX_PATH to a clone of https://github.com/shapoco/shapo-gfx}"
# Configured every time: the source list of app/ is globbed, so a new file
# is seen then
cmake -S . -B build -G Ninja "$@"
cmake --build build
