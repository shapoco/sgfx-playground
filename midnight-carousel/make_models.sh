#!/bin/bash
# Regenerates the models and pictures: the Blender scripts write into
# assets/out/ (not kept in the repository), assets/convert.py turns that into
# app/model/*.hpp. The headers are kept in the repository; this is for after a
# change of a generator.
#
#   ./make_models.sh                 # everything: about 8 minutes on 16 threads
#   ./make_models.sh ice logo ...    # only convert these from assets/out/ (names: assets/convert.py)
#
# Needs Blender (made with 4.0.2), Node.js, and Python 3 with numpy, Pillow and fontTools.
set -eu
cd "$(dirname "$0")"
: "${SHAPOGFX_PATH:?set SHAPOGFX_PATH to a clone of https://github.com/shapoco/shapo-gfx}"
export SHAPOGFX_PATH
PYTHON=${PYTHON:-python3}
BLENDER=${BLENDER:-blender}
mkdir -p assets/out
if [ $# -eq 0 ]; then
  for script in horse panorama carousel; do
    echo "blender: $script"
    "$BLENDER" -b --factory-startup --python-exit-code 1 --python assets/blender/$script.py -- assets/out \
      > assets/out/$script.log 2>&1 || { tail -n 20 assets/out/$script.log >&2; exit 1; }
  done
fi
"$PYTHON" assets/convert.py "$@"
