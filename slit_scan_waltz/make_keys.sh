#!/bin/bash
# Make app/model/keys.cpp, the table of key poses, from the choreography
# (assets/choreography.cpp). Needs a C++ compiler for the PC.
set -eu
cd "$(dirname "$0")"
: "${SHAPOGFX_PATH:?set SHAPOGFX_PATH to a clone of https://github.com/shapoco/shapo-gfx}"
mkdir -p build_host app/model
"${CXX:-g++}" -std=c++17 -O1 -Wall -Wextra -I "$SHAPOGFX_PATH/include" assets/choreography.cpp -o build_host/choreography
./build_host/choreography > app/model/keys.cpp
ls -l app/model/keys.cpp
