#!/bin/bash
# Build the web page into docs/kagami_mochi/ of the repository, which GitHub
# Pages serves. Needs Emscripten (em++) and SHAPOGFX_PATH.
set -eu
cd "$(dirname "$0")"
: "${SHAPOGFX_PATH:?set SHAPOGFX_PATH to a clone of https://github.com/shapoco/shapo-gfx}"
OUT=../../docs/kagami_mochi
mkdir -p "$OUT"
# The options of the library as in ../host/CMakeLists.txt
"${EMCC:-em++}" -O3 -ffast-math -std=c++17 -Wall -Wextra -Wno-unused-function \
  -DSHAPOGFX_FORMAT_GRAY1=0 -DSHAPOGFX_FORMAT_RGB444=0 \
  -DSHAPOGFX3D_SHADER=1 -DSHAPOGFX3D_CORRECT_PERSPECTIVE=0 -DSHAPOGFX3D_COMPACT_RECORDS=0 \
  -DSHAPOGFX3D_DEPTH_BITS=16 -DSHAPOGFX3D_LINES=0 -DSHAPOGFX3D_POINTS=0 -DSHAPOGFX3D_VCACHE_SIZE=1024 \
  -DMODEL_DIR="\"$(realpath --relative-to=. ../app/model)\"" \
  -I ../host -I ../app -I "$SHAPOGFX_PATH/include" \
  main.cpp ../app/*.cpp "$SHAPOGFX_PATH"/src/gfx2d/*.cpp "$SHAPOGFX_PATH"/src/gfx2d/font/*.cpp "$SHAPOGFX_PATH"/src/gfx3d/*.cpp \
  --no-entry -sSTANDALONE_WASM=1 -sSTACK_SIZE=1MB -sALLOW_MEMORY_GROWTH=1 -o "$OUT/kagami_mochi.wasm"
cp index.html kagami.js ogp.jpg "$OUT/"
ls -l "$OUT"
