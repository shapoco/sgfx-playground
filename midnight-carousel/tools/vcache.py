#!/usr/bin/env python3
"""Vertices computed per triangle with the renderer's direct-mapped cache, for generated models."""
import re, sys
for f in sys.argv[1:]:
    s = open(f).read()
    for m in re.finditer(r'uint16_t (\w*[iI]nd\w*)\[[^\]]*\]\s*=\s*\{([^}]*)\}', s):
        ix = [int(x) for x in re.findall(r'\d+', m[2])]
        o = [f'{f.split("/")[-1]} {m[1]}: {len(ix)//3} tris, {len(set(ix))} vertices;']
        for n in (16, 32, 64, 128, 256):
            tag = {}; miss = 0
            for i in ix:
                if tag.get(i % n) != i: tag[i % n] = i; miss += 1
            o.append(f'{n}: {miss}')
        print(*o)
