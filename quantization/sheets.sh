#!/bin/bash
# Contact sheets, all at once:  ./sheets.sh OUT_DIR FROM:COUNT:STEP ...
# writes OUT_DIR/FROM.png for each, 4 pictures wide, and the renderer's load there.
# BOARD=m5corep4x for its screen.
set -eu
cd "$(dirname "$0")"
OUT="$1"; shift
./preview.sh -t 0.1 "$OUT/x.png" > /dev/null
P="./build_host/${BOARD:-cyd}/preview"
{ for s in "$@"; do
  IFS=: read -r from n step <<< "$s"
  "$P" -x "seek $from" -t 0.05 -n "$n" -i "$step" -g 4 "$OUT/$from.png" > /dev/null &
  for ((i = 0; i < n; i++)); do
    t=$(awk "BEGIN{print $from + $i * $step}")
    "$P" -x "seek $t" -t 0.05 -e stats "$OUT/.s_$t.png" | sed -n "s/^quantization: \([A-Z]*\): triangles \([0-9]*\).*dropped \(.*\), left.*/$t \1 \2 triangles, dropped \3/p" &
  done
done; wait; } | sort -n
rm -f "$OUT"/.s_*.png
