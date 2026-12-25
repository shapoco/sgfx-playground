#!/usr/bin/env python3
"""sim.py --cache の結果 (シーンごと) を 1 つにまとめ、pram_pick.py が読む形で出力する。
1 フレームあたりのミスの回数で重み付けし、1 シーンが突出しないよう 6000 回で頭打ちにする。
GPL-3.0-or-later (このディレクトリ。../hw/NOTICE.md)"""
import collections, re, sys

total = collections.Counter()
for path in sys.argv[1:]:
    text = open(path).read()
    fills = re.search(r'^cache: (\d+) line', text, re.M)
    if not fills: sys.exit('no cache result in ' + path)
    listed = text.split('cache line fills by symbol', 1)[1]
    for pct, addr, name in re.findall(r'^\s+([0-9.]+)%\s+([0-9a-f]{8})\s+(\S+)', listed, re.M):
        total[addr, name] += float(pct) / 100 * min(int(fills.group(1)), 6000)
whole = sum(total.values())
print('cache line fills by symbol')
for (addr, name), n in total.most_common():
    print('  %.4f%%  %s  %s' % (100 * n / whole, addr, name))
