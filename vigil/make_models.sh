#!/bin/bash
# Makes app/model/ again.   ./make_models.sh [all|chapel|characters|motions|sounds] [SAMPLES]
#   chapel: about 10 minutes of rendering with 96 samples on 16 threads; motions: seconds, without Blender
# Needs Blender (made with 4.0.2), numpy, Pillow, and the converters of ShapoGFX.
set -eu
cd "$(dirname "$0")/assets"
: "${SHAPOGFX_PATH:?set SHAPOGFX_PATH to a clone of https://github.com/shapoco/shapo-gfx}"
WHAT=${1:-all}; mkdir -p out/chapel out/chars ../app/model
blend() { blender -b --factory-startup --python "$@" > "out/$(basename "$1" .py).log" 2>&1; }
if [ $WHAT = all ] || [ $WHAT = chapel ]; then
  blend blender/chapel.py -- out/chapel "${2:-96}"
fi
if [ $WHAT = all ] || [ $WHAT = chapel ] || [ $WHAT = tiles ]; then python3 convert_chapel.py out/chapel ../app/model; fi
if [ $WHAT = all ] || [ $WHAT = characters ]; then
  for n in knight crawler stalker brute; do blender -b --factory-startup --python blender/characters.py -- out/chars $n "${2:-64}" > out/chars/$n.log 2>&1 & done; wait
fi
if [ $WHAT = all ] || [ $WHAT = characters ] || [ $WHAT = motions ]; then
  for n in knight crawler stalker brute; do
    # two sizes of the texture: 128 for the small screens, 256 for the CoreP4X
    for t in 128 256; do ( python3 motions.py out/chars $n $t > out/chars/${n}_$t.txt && python3 "$SHAPOGFX_PATH/bin/gltf2cpp" --vertex-format packed --max-influences 2 --rotation-tolerance 0.7 \
      --translation-tolerance 0.004 --dither diffusion --namespace ${n}_model out/chars/$n$t.glb ../app/model/${n}_$t.hpp >> out/chars/${n}_$t.txt 2>&1 ) & done
  done; wait; cat out/chars/*_128.txt
fi
if [ $WHAT = all ] || [ $WHAT = sounds ]; then python3 make_sounds.py ../app/model/sounds; fi
