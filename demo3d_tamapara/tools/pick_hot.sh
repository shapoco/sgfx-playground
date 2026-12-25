#!/bin/bash
# よく使うコードと定数の置き場所を選び直す: 空の状態から、キャッシュミスがバイトあたりで多い順に
#   1. 4 シーン合計で、コードと共通の定数を PRAM へ (pram_hot.ld)
#   2. シーンごとに、そのシーンの定数を SRAM へ (sram_scene0.ld 〜 3.ld)
#   3. 残りから、もう一度 PRAM へ
# 移すと残りのミスの出方が変わるので、段ごとに測り直す。ShapoGFX、シーン、コンパイラを変えたとき、
# または PRAM が溢れたときに使う。GPL-3.0-or-later
set -eu
cd "$(dirname "$0")/.."
B="${BUILD_DIR:-build}"
export MS="${MS:-1100}"
MARGIN=600
SCENE_BYTES=12600   # link.ld の SCENE (12800) から端数の余裕を引いた値
SCENES=(plant_by_the_window snowy_mountain nightmare_city arowana_tank)

pick() { python3 tools/pram_pick.py --elf "$B/demo3d.elf" --map "$B/demo3d.map" "$@"; }
measure() {
  ./build.sh > out/build.log 2>&1 || { tail -20 out/build.log; exit 1; }
  tools/measure.sh
  python3 tools/merge_fills.py out/[0-3].txt > out/fills.txt
}

mkdir -p out
for f in pram_hot sram_scene0 sram_scene1 sram_scene2 sram_scene3; do : > $f.ld; done
measure
pick --sim out/fills.txt --room 36000 --no-scene-data > pram_hot.ld
measure
for i in 0 1 2 3; do pick --sim out/$i.txt --room $SCENE_BYTES --scene ${SCENES[$i]} > out/scene$i.ld; done
for i in 0 1 2 3; do cp out/scene$i.ld sram_scene$i.ld; done
measure
pick --sim out/fills.txt --room $((65536 - $(stat -c %s "$B/pram.bin") - MARGIN)) > out/picked.ld
cat out/picked.ld >> pram_hot.ld
./build.sh | tail -2
