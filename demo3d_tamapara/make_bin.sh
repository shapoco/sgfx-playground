#!/bin/bash
# ビルドして、たまパラの Flash のダンプに組み込む:
#
#   ./make_bin.sh [dump.bin]      (既定は roms/golden.bin)
#
# -> roms/demo3d.bin。Paramix Studio で本体に書き込む (README.md)。
# ダンプと出来た ROM はリポジトリに含めない (.gitignore)
set -eu
ROM="$(realpath -m "${1:-$(dirname "$0")/roms/golden.bin}")"
cd "$(dirname "$0")"
if [ ! -f "$ROM" ]; then
  echo "make_bin.sh: $ROM not found (put your own backup of the Paradise's flash there)"
  exit 1
fi
./build.sh
node tools/mkrom.js --rom "$ROM" --pram build/pram.bin --xip build/xip.bin --out roms/demo3d.bin
