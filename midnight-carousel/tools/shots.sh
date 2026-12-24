#!/bin/bash
# Pictures of the show at the given seconds, side by side: shots.sh OUT.png COLUMNS T...
set -eu
out=$1 cols=$2; shift 2; d=$(mktemp -d)
i=0
for t in "$@"; do "$(dirname "$0")/../build_host/preview" -t "$t" "$d/$(printf %02d $i).png" ${SHOT_ARGS:-} > /dev/null & i=$((i+1)); done; wait
python3 - "$out" "$cols" "$d" <<'P'
import sys, glob
from PIL import Image
o, c, d = sys.argv[1], int(sys.argv[2]), sys.argv[3]
im = [Image.open(f) for f in sorted(glob.glob(d + '/*.png'))]; w, h = im[0].size
s = Image.new('RGB', (w * c, h * ((len(im) + c - 1) // c)))
for i, a in enumerate(im): s.paste(a, (i % c * w, i // c * h))
s.save(o)
P
rm -r "$d"
