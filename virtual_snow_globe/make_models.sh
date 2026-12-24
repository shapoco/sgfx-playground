#!/bin/bash
# Regenerates the model: assets/make_diorama_blender.py writes the diorama
# into assets/out/ (diorama.blend, diorama.glb, textures/*.png; not kept in
# the repository), gltf2cpp turns the .glb into app/model/diorama_model.hpp.
# The header is kept in the repository; this is for after a change of the
# Blender script.
#
#   ./make_models.sh
#
# Needs Blender and gltf2cpp's Python dependencies
# (python3 -m pip install -r $SHAPOGFX_PATH/bin/requirements.txt;
# PYTHON=/path/to/python overrides the interpreter).
set -eu
cd "$(dirname "$0")"
: "${SHAPOGFX_PATH:?set SHAPOGFX_PATH to a clone of https://github.com/shapoco/shapo-gfx}"
export SHAPOGFX_PATH
PYTHON=${PYTHON:-python3}
BLENDER=${BLENDER:-blender}
mkdir -p assets/out
echo "blender: make_diorama_blender"
"$BLENDER" -b --factory-startup -noaudio --python-exit-code 1 --python assets/make_diorama_blender.py -- assets/out \
  > assets/out/make_diorama_blender.log 2>&1 || { tail -n 20 assets/out/make_diorama_blender.log >&2; exit 1; }
"$PYTHON" "${SHAPOGFX_PATH}/bin/gltf2cpp" --vertex-format packed \
  --namespace diorama_model assets/out/diorama.glb app/model/diorama_model.hpp
