#!/bin/bash
# Regenerates app/model/font_jp.hpp from the subset Noto Sans CJK JP Bold
# (assets/, SIL OFL 1.1; see https://github.com/notofonts/noto-cjk). The
# header is kept in the repository; this is for after a change of the strings.
# What is written on the way goes to assets/out/ (not kept in the repository).
#
#   ./make_models.sh
#
# Needs Node.js (font2cpp runs lv_font_conv via npx) and Python 3. If you add
# Japanese strings, first re-subset the font with the new characters
# (fontTools: pyftsubset) or point this at a full Noto TTF.
set -eu
cd "$(dirname "$0")"
: "${SHAPOGFX_PATH:?set SHAPOGFX_PATH to a clone of https://github.com/shapoco/shapo-gfx}"
export SHAPOGFX_PATH
PYTHON=${PYTHON:-python3}
mkdir -p assets/out
"$PYTHON" "$SHAPOGFX_PATH/bin/font2cpp" --size 16 --size 20 --size 24 --size 28 \
  --name Jp --chars-from 'app/*.cpp' --chars '°%/:.-+0123456789' \
  assets/NotoSansCJKjp-Bold-subset.ttf app/model/font_jp.hpp
"$PYTHON" "$SHAPOGFX_PATH/bin/font2cpp" --size 64 --name Big --no-ascii \
  --chars '0123456789.-°' assets/NotoSansCJKjp-Bold-subset.ttf assets/out/font_big.hpp
cat assets/out/font_big.hpp >> app/model/font_jp.hpp
echo "wrote app/model/font_jp.hpp"
