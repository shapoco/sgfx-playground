#!/bin/bash
# build/demo3d.elf、build/pram.bin (PRAM の 64 KB のイメージ)、build/xip.bin (Flash 部) を作る。
# 引数は cmake の configure に渡す
set -e
cd "$(dirname "$0")"
BUILD_DIR="${BUILD_DIR:-build}"
cmake -S . -B "${BUILD_DIR}" -G Ninja "$@"
cmake --build "${BUILD_DIR}"
PRAM_USED=$(stat -c %s "${BUILD_DIR}/pram.bin")
if [ "$PRAM_USED" -gt 65536 ]; then
  echo "build.sh: the PRAM image is over 64 KB ($PRAM_USED): run tools/pick_hot.sh"
  exit 1
fi
ls -l "${BUILD_DIR}/pram.bin" "${BUILD_DIR}/xip.bin"
