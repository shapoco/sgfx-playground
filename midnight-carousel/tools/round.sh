#!/bin/bash
# A whole round on the board: round.sh PORT LOG; then the mean frame rate of each shot
[ "$1" = - ] || { a=(); for i in $(seq 1 68); do a+=(stats +1.25); done; python3 "$(dirname "$0")/board.py" "$1" 98 "${a[@]}" > "$2" 2>&1; }
python3 - "$2" <<'P'
import re, sys
s = open(sys.argv[1], errors='replace').read()
v = [(float(a), float(b)) for a, b in re.findall(r'show: t ([\d.]+), ([\d.]+) fps', s)]
# (each figure is the mean of up to two seconds before it)
for a, b in ((0, 13), (13, 24), (24, 35), (35, 46), (46, 54.5), (54.5, 64), (64, 76), (76, 93)):
    q = [f for t, f in v if a + 1.6 < t < b and f > 1]
    if q: print(f'{a:5}-{b:<5} mean {sum(q)/len(q):5.1f}  min {min(q):5.1f}  ({len(q)})')
q = [f for t, f in v if f > 1]; print(f'round       mean {sum(q)/len(q):5.1f}  min {min(q):5.1f}')
print('dropped', sum(map(int, re.findall(r'dropped (\d+)', s))), 'crashes', len(re.findall('Guru|panic|abort', s)))
P
