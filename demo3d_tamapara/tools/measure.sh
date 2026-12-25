#!/bin/bash
# 4 シーンを並列にシミュレータで走らせ、fps の見積もり (キャッシュミス込み) を出す。結果は out/
#   tools/measure.sh [カメラワーク 0..5]
set -eu
cd "$(dirname "$0")/.."
B="${BUILD_DIR:-build}"
mkdir -p out
for i in 0 1 2 3; do
  python3 tools/sim.py --elf "$B/demo3d.elf" --pram "$B/pram.bin" --xip "$B/xip.bin" --ms "${MS:-2300}" \
    --poke g_startAt=$((0x80 + i + 256 * ${1:-0})) --cache --prof --prof-from 0.5 --out "out/$i" > "out/$i.txt" 2>&1 &
done
wait
for i in 0 1 2 3; do grep -E "uart.*fps|^cache:|error|[Ff]ault at|unmapped" "out/$i.txt" || { echo "scene $i: no result"; tail -3 "out/$i.txt"; }; done
