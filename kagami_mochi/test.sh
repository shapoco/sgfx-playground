#!/bin/bash
# Tests of the motion on the PC (host/simtest.cpp): rest, hold, and games
# played by shaking with so many g
set -eu
cd "$(dirname "$0")"
: "${SHAPOGFX_PATH:?set SHAPOGFX_PATH to a clone of https://github.com/shapoco/shapo-gfx}"
mkdir -p build_host
g++ -std=c++17 -O2 -ffast-math -Wall -Wextra -DSHAPOGFX3D_SHADER=1 -Iapp -I"$SHAPOGFX_PATH/include" host/simtest.cpp app/sim.cpp -o build_host/simtest
T=build_host/simtest
what="${1:-all}"
if [ "$what" = all ]; then $T rest | tail -3 & $T hold & wait; fi
for g in 0.7 1.2 1.8 3; do $T play $g 3.5 24 & done; wait
