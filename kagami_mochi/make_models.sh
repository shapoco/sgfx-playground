#!/bin/bash
# Makes the files of app/model/ again. Needs Blender 4.0, Python 3 with NumPy
# and Pillow, and the font Noto Serif CJK Bold. About two minutes; what
# the scripts write on the way goes to assets/out/.
set -eu
cd "$(dirname "$0")/assets"
mkdir -p out
blender="${BLENDER:-blender} --background --factory-startup --python-exit-code 1"

python3 make_room.py & jobs=($!)
python3 make_parts.py & jobs+=($!)
python3 make_party.py & jobs+=($!)
python3 make_sounds.py & jobs+=($!)
for j in "${jobs[@]}"; do wait "$j"; done

# The stand: its shape, its light in four parts at once, its texture
$blender --python make_sanpo_blender.py > out/sanpo.log 2>&1
jobs=()
for part in 0 1 2 3; do
  $blender --python sanpo_light.py -- "$part" > "out/light$part.log" 2>&1 & jobs+=($!)
done
for j in "${jobs[@]}"; do wait "$j"; done
python3 make_sanpo.py
