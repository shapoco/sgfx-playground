#!/usr/bin/env python3
"""PRAM に追加で置くものを選ぶ: Flash の窓のキャッシュミス (行の読み直し) がバイトあたりで多い
コードと定数を、空きが埋まるまで。pram_hot.ld に入れるリストを出力する。

tools/pick_hot.sh から使う (手順もそちら)。--room は PRAM に足せるバイト数。

シミュレータの出力にはシンボルごとの行の読み直しの割合があり (sim.py --cache)、map からは各シンボル
の入力セクションとオブジェクトが分かる。GPL-3.0-or-later (このディレクトリ。../hw/NOTICE.md)
"""
import argparse, re, subprocess, sys

ap = argparse.ArgumentParser()
ap.add_argument('--sim', required=True); ap.add_argument('--elf', required=True); ap.add_argument('--map', required=True)
ap.add_argument('--room', type=int, required=True, help='足せるバイト数')
ap.add_argument('--scene', default='', help='このシーンのソース (例: snowy_mountain) の定数だけから選ぶ (SRAM 用)')
ap.add_argument('--no-scene-data', action='store_true', help='シーンの定数を除いて選ぶ')
A = ap.parse_args()

size = {}
for l in subprocess.run(['arm-none-eabi-nm', '-S', A.elf], capture_output=True, text=True).stdout.splitlines():
    p = l.split()
    if len(p) == 4: size[p[3]] = int(p[1], 16)

# map の " .text.<名前>" / " .rodata.<名前>" の行。アドレス、サイズ、オブジェクトが続く (名前が長いと次の行)
where = {}
for sec, name, addr, obj in re.findall(r'^ (\.text|\.rodata)\.(\S+)\s+0x([0-9a-f]+)\s+0x[0-9a-f]+\s+(\S+)$', open(A.map).read(), re.M):
    if 0x10000000 <= int(addr, 16) < 0x18000000: where[name] = (sec, obj)

fills = []
on = False
for l in open(A.sim):
    if l.startswith('cache line fills by symbol'): on = True; continue
    m = re.match(r'\s+([0-9.]+)%\s+[0-9a-f]{8}\s+(\S+)', l) if on else None
    if m: fills.append((float(m.group(1)), m.group(2)))
if not fills: sys.exit('no "cache line fills by symbol" list in ' + A.sim)

SCENES = ('plant_by_the_window', 'snowy_mountain', 'nightmare_city', 'arowana_tank')
def wanted(name):
    sec, obj = where[name]
    data = sec == '.rodata' and any(s + '.cpp' in obj for s in SCENES)
    if A.scene:   # (vtable は他のシーンの表示中にも読まれうる)
        return data and A.scene + '.cpp' in obj and not name.startswith('_ZT')
    return not (data and A.no_scene_data)

cand = sorted(((p / max(size.get(n, 0), 32), p, size.get(n, 0), n) for p, n in fills
               if n in where and size.get(n, 0) > 0 and wanted(n)), reverse=True)
used = got = 0
picks = {}
for _, p, sz, n in cand:
    if used + sz > A.room: continue
    used += sz; got += p
    sec, obj = where[n]
    m = re.match(r'.*/(lib\w+\.a)\((.+)\)$', obj) or re.match(r'.*/()([^/]+)$', obj)
    lib, member = m.group(1), m.group(2)
    # オブジェクト名の末尾はジェネレータによって .o か .obj
    member = re.sub(r'\.obj$', '.o*', member) if member.endswith('.obj') else member
    picks.setdefault('*%s:%s' % (lib, member) if lib else '*' + member, []).append(sec + '.' + n)
print('/* tools/pram_pick.py: %d symbols, %d bytes, %.1f%% of the line fills of the run it was given */' % (
    sum(len(v) for v in picks.values()), used, got))
for obj in sorted(picks):
    print('%s(' % obj)
    for s in sorted(picks[obj]): print('    %s' % s)
    print(')')
