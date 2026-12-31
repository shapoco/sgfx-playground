#!/bin/bash
# Build the firmware as one file to hand out: bootloader, partition table and
# application, to be written at 0x0 (M5Burner, esptool, ...). It goes to
# build_release/. IDF_PATH and SHAPOGFX_PATH as for build.sh.
set -eux
IDF_PATH="${IDF_PATH:-${HOME}/esp/esp-idf}"
export IDF_PATH
cd "$(dirname "$0")"
./build.sh
source "${IDF_PATH}/export.sh"
OUT="${PWD}/build_release/kagami-mochi-m5corep4x.bin"
mkdir -p build_release
rm -f "${OUT}"
# flash_args: the offsets and the flash settings of this build
(cd build && python -m esptool --chip esp32p4 merge-bin -o "${OUT}" @flash_args)
ls -l "${OUT}"
