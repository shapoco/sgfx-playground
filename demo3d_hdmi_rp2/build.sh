#!/bin/bash
# build/demo3d.uf2 と build/demo3d.elf を作る。引数は cmake の configure に渡す
set -eu
cd "$(dirname "$0")"
cmake -S . -B build -G Ninja "$@"
cmake --build build
