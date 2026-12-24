#!/usr/bin/env python3
"""Turns what Blender wrote (assets/out) into the headers of app/model."""
import math, os, subprocess, sys
import numpy as np
from PIL import Image, ImageFilter
HERE = os.path.dirname(os.path.abspath(__file__)); OUT = HERE + '/out'; GEN = HERE + '/../app/model'
BIN = os.environ['SHAPOGFX_PATH'] + '/bin'; os.makedirs(GEN, exist_ok=True)
only = sys.argv[1:]
def want(n): return not only or n in only
procs = []
def run(*a): procs.append((a, subprocess.Popen([sys.executable if False else a[0], *a[1:]], stdout=subprocess.PIPE, stderr=subprocess.STDOUT)))
def png(name, rgb):
    p = f'{OUT}/t_{name}.png'; Image.fromarray((np.clip(rgb, 0, 1) * 255 + .5).astype(np.uint8)).save(p); return p
def image(name, rgb, dither='diffusion'):
    run(f'{BIN}/img2cpp', '--compress', '-d', dither, '--name', name, '--namespace', 'gen', png(name, rgb), f'{GEN}/{name}.hpp')
def tone(a, k): return (1 - np.exp(-np.maximum(a, 0) * k)) ** (1 / 2.2)
def tile_noise(n, cells, seed):
    r = np.random.default_rng(seed); T = r.random((cells, cells)); g = (np.arange(n) + .5) / n * cells
    i = np.floor(g).astype(int); f = g - i; f = f * f * (3 - 2 * f); a, b = i % cells, (i + 1) % cells
    A = T[a][:, a] * (1 - f) + T[a][:, b] * f; B = T[b][:, a] * (1 - f) + T[b][:, b] * f; return A * (1 - f[:, None]) + B * f[:, None]
def fbm(n, c, o, s): return sum(tile_noise(n, c * 2 ** i, s + i) * .5 ** i for i in range(o)) / sum(.5 ** i for i in range(o))

PW, PH, TAN = 4096, 512, 0.785     # the strip: 360 degrees, elevations up to atan(TAN)
MOON_PHI, MOON_EL = -math.radians(169.6), math.radians(21)
def panorama():
    A = np.load(f'{OUT}/panorama.npy'); h, w, _ = A.shape
    A = np.asarray([np.roll(A, 0, 1)])[0]
    # rows of equal elevation -> rows of equal tangent, the top one first
    t = TAN * (1 - (np.arange(PH) + .5) / PH); el = np.arctan(t); r = np.clip(el / math.radians(39) * h - .5, 0, h - 1.001)
    i = r.astype(int); f = (r - i)[:, None, None]; B = A[i] * (1 - f) + A[i + 1] * f
    if w != PW:
        x = (np.arange(PW) + .5) / PW * w - .5; j = np.floor(x).astype(int); g = (x - j)[None, :, None]; B = B[:, j % w] * (1 - g) + B[:, (j + 1) % w] * g
    B[..., :3] = np.minimum(B[..., :3], 3)
    phi = 2 * math.pi * ((np.arange(PW) + .5) / PW - .5)
    e = el[:, None]; k = np.clip(e / math.radians(38), 0, 1) ** .6
    sky = np.array([.030, .062, .125]) * (1 - k[..., None]) + np.array([.0035, .0075, .024]) * k[..., None]
    sky = np.repeat(sky, PW, 1) * .55
    rng = np.random.default_rng(5)
    band = np.exp(-((e - .52 - .28 * np.sin(phi[None] * 1.0 + 1.0)) / .13) ** 2) * (.35 + fbm(PW, 24, 5, 9)[:PH] ** 2 * 1.6)
    sky += band[..., None] * np.array([.010, .012, .020])
    for _ in range(5200):
        x, y = rng.integers(PW), rng.integers(PH - 30); m = .012 * rng.pareto(1.6); m = min(m, 1.1) * (1 + 1.5 * band[y, x])
        c = np.array([1, .86, .72]) if rng.random() < .3 else np.array([.75, .86, 1]); sky[y, x] += c * m
        if m > .25: sky[y, (x + 1) % PW] += c * m * .35; sky[y + 1, x] += c * m * .35
    dphi = (phi[None] - MOON_PHI + math.pi) % (2 * math.pi) - math.pi
    d = np.sqrt((dphi * np.cos(MOON_EL)) ** 2 + (e - MOON_EL) ** 2)
    halo = .16 * np.exp(-d / .055) + .055 * np.exp(-d / .22)
    e_ = np.clip((.0185 - d) / .0045, 0, 1); disc = e_ * e_ * (3 - 2 * e_) * (.42 + .75 * fbm(PW, 340, 3, 31)[:PH])
    sky += (halo + disc)[..., None] * np.array([.80, .90, 1.0])
    a = B[..., 3:]; c = B[..., :3] * .8 + sky * (1 - a) + (halo * .25)[..., None] * a * np.array([.7, .85, 1])
    # Shown at about 0.8 of its size: twigs and lit windows of one texel would flicker as the camera turns
    soft = .56 * c + .22 * (np.roll(c, 1, 1) + np.roll(c, -1, 1)); q = np.pad(soft, ((1, 1), (0, 0), (0, 0)), 'edge'); soft = .60 * soft + .20 * (q[:-2] + q[2:])
    low = np.clip((.36 - e) / .06, 0, 1)[..., None]; c = c + (soft - c) * low
    c = tone(c, 2.6); return c
if want('panorama') or want('envmap'):
    P = panorama()
    if want('panorama'): image('panorama', P)
    if want('envmap'):  # what gold sees: the night, the lit canopy above, bulbs
        n = 128; u, v = np.meshgrid((np.arange(n) + .5) / n * 2 - 1, (np.arange(n) + .5) / n * 2 - 1); r2 = np.minimum(u * u + v * v, 1)
        k = 2 * np.sqrt(1 - r2); d = np.stack([u * k, 2 * r2 - 1, v * k], -1); d[u * u + v * v >= 1] = (0, 1, 0)
        el = np.arcsin(np.clip(d[..., 1], -1, 1)); ph = np.arctan2(d[..., 2], d[..., 0])
        t = np.tan(np.clip(np.abs(el), 0, .66)); py = np.clip(((1 - t / TAN) * PH), 0, PH - 1).astype(int); px = ((ph / (2 * math.pi) + .5) * PW).astype(int) % PW
        S = np.asarray(Image.fromarray((P * 255).astype(np.uint8)).filter(ImageFilter.GaussianBlur(9))) / 255.
        c = S[py, px] * np.where(el < 0, .6, 1.)[..., None] * .8
        warm = np.array([1., .62, .24])
        c += np.clip((el - .15) / .5, 0, 1)[..., None] * warm * .62 * (.65 + .35 * np.cos(ph * 16))[..., None]
        c += np.exp(-((el + .30) / .16) ** 2)[..., None] * warm * .30
        for q in range(24):
            for e0, s in ((.42, .055), (.85, .06)):
                a = 2 * math.pi * (q + (e0 > .5) * .5) / 24; b = np.array([math.cos(e0) * math.cos(a), math.sin(e0), math.cos(e0) * math.sin(a)])
                c += np.exp(-((1 - (d @ b)) * 2) / s ** 2)[..., None] * np.array([1, .9, .7])
        image('envmap', c)
if want('carousel_tex'):
    A = np.load(f'{OUT}/carousel_bake.npy'); n = A.shape[0]
    # empty texels at the borders of the bands take their neighbors' color
    for _ in range(12):
        z = A.sum(-1) <= 1e-6
        if not z.any(): break
        up, dn = np.roll(A, 1, 0), np.roll(A, -1, 0); A = np.where(z[..., None], np.maximum(up, dn), A)
    c = tone(A, 1.25)
    im = Image.fromarray((np.clip(c, 0, 1) * 255).astype(np.uint8)).resize((512, 1024) if n >= 1024 else (512, 512), Image.LANCZOS)
    image('carousel_tex', np.asarray(im) / 255.)
if want('coats'):
    for name, tag, size in (('horse', 'near', 512), ('horse_mid', 'mid', 256), ('horse_far', 'far', 128)):
        for k in range(4):
            image(f'coat_{tag}{k}', np.asarray(Image.open(f'{OUT}/{name}_coat{k}.png').convert('RGB')) / 255.)
if want('coats'):
    image('coat_hero', np.asarray(Image.open(f'{OUT}/horse_hero_coat0.png').convert('RGB')) / 255.)
if want('ice'):             # R: snow lying on the ice; G, B: the slope that bends the reflection
    # The snow is drawn out by the wind: noise with fewer cells along it, its lanes bent by another
    n = 512
    def drawn(cx, cy, o, s):
        def layer(ax, ay, sd):
            r = np.random.default_rng(sd); T = r.random((ay, ax)); out = 0
            gx = (np.arange(n) + .5) / n * ax; gy = ((np.arange(n)[:, None] + .5) / n + .055 * (fbm(n, 3, 3, 21) - .5) * 2) * ay
            ix = np.floor(gx).astype(int); iy = np.floor(gy).astype(int); fx = gx - ix; fy = gy - iy; fx = fx * fx * (3 - 2 * fx); fy = fy * fy * (3 - 2 * fy)
            ix = np.broadcast_to(ix, (n, n)); fx = np.broadcast_to(fx, (n, n)); t = lambda a, b: T[a % ay, b % ax]
            return (t(iy, ix) * (1 - fx) + t(iy, ix + 1) * fx) * (1 - fy) + (t(iy + 1, ix) * (1 - fx) + t(iy + 1, ix + 1) * fx) * fy
        return sum(layer(cx * 2 ** i, cy * 2 ** i, s + i) * .56 ** i for i in range(o)) / sum(.56 ** i for i in range(o))
    norm = lambda a: (a - a.min()) / (a.max() - a.min())
    f = norm(drawn(2, 7, 6, 3)); q = norm(drawn(4, 28, 4, 60)); ripple = norm(drawn(10, 64, 3, 90))
    lay = np.quantile(f, .52)     # about half of the ice lies free
    snow = np.clip((f - lay) / .10, 0, 1) * (.70 + .30 * ripple) + np.clip((q - .40) / .45, 0, 1) * .30
    rng = np.random.default_rng(8); cr = Image.new('L', (n * 3, n * 3)); from PIL import ImageDraw; dr = ImageDraw.Draw(cr)
    for _ in range(26):     # cracks healed white
        x, y = rng.uniform(n, 2 * n, 2); a = rng.uniform(0, 6.28); pts = [(x, y)]
        for _ in range(rng.integers(8, 30)): a += rng.normal(0, .30); x += 11 * math.cos(a); y += 11 * math.sin(a); pts.append((x, y))
        for ox in (-n, 0, n):
            for oy in (-n, 0, n): dr.line([(p + ox, s + oy) for p, s in pts], fill=int(rng.uniform(50, 130)), width=1)
    snow = np.maximum(snow, np.asarray(cr)[n:2 * n, n:2 * n] / 255. * .8); h = fbm(n, 26, 2, 90)
    gx = (np.roll(h, -1, 1) - np.roll(h, 1, 1)) * 11; gy = (np.roll(h, -1, 0) - np.roll(h, 1, 0)) * 9
    S = np.clip(snow * 255, 0, 255).astype(np.uint16); G = np.clip(gx * 127 + 128, 0, 255).astype(np.uint16)
    D = (S << 8 | G).astype('<u2').ravel()
    with open(f'{GEN}/ice.hpp', 'w') as o:
        o.write('// snow << 8 | slope, 512 x 512, tileable (assets/convert.py)\n#pragma once\n#include <cstdint>\nnamespace gen {\nstatic const uint16_t iceMap[512 * 512] = {\n')
        for i in range(0, len(D), 24): o.write(','.join(map(str, D[i:i + 24])) + ',\n')
        o.write('};\n}\n')
if want('aurora'):
    w, h = 512, 64; r = np.random.default_rng(2); x = np.arange(w)
    rays = sum(tile_noise(w, c, 40 + c)[7] * a for c, a in ((16, .5), (64, .32), (128, .25))); rays = np.clip((rays - .30) * 1.8, .05, 1.2)
    y = (np.arange(h) + .5) / h; up = 1 - y            # v = 0: the top
    low = np.clip(up / .06, 0, 1); prof = low * np.exp(-up * 3.1)[:] ; tall = low * np.exp(-up * 1.7) * .55 * np.clip((1 - up) * 3, 0, 1)
    c = (prof[:, None] * rays[None] ** 1.2)[..., None] * np.array([.10, .95, .50]) + (tall[:, None] * rays[None])[..., None] * np.array([.30, .22, .62])
    c *= np.clip((1 - up) * 4, 0, 1)[:, None, None]; image('aurora', c * .9)
if want('models'):
    from meshopt import optimize
    for m, extra in (('horse', []), ('horse_mid', []), ('horse_far', []), ('horse_hero', []), ('carousel', []), ('carousel_mid', []), ('carousel_far', [])):
        optimize(f'{OUT}/{m}.glb', f'{OUT}/{m}_opt.glb')
        run(f'{BIN}/gltf2cpp', '--vertex-format', 'packed', '--max-influences', '2', '--rotation-tolerance', '0.6', '--namespace', f'{m}_model', f'{OUT}/{m}_opt.glb', f'{GEN}/{m}.hpp')
if want('fonts'):
    run(f'{BIN}/font2cpp', '--size', '18', '--size', '30', '--name', 'Cinzel', f'{HERE}/fonts/Cinzel.ttf', f'{GEN}/fonts.hpp')
if want('logo'):
    from fontTools.ttLib import TTFont; from fontTools.varLib.instancer import instantiateVariableFont; from fontTools.pens.svgPathPen import SVGPathPen; from fontTools.pens.transformPen import TransformPen
    f = instantiateVariableFont(TTFont(f'{HERE}/fonts/Cinzel.ttf'), {'wght': 600}); gs = f.getGlyphSet(); cm = f.getBestCmap(); x = 0; k = 72 / f['head'].unitsPerEm; d = ''
    for ch in 'ShapoGFX':
        g = cm[ord(ch)]; p = SVGPathPen(gs); gs[g].draw(TransformPen(p, (k, 0, 0, -k, x, 70))); d += p.getCommands(); x += gs[g].width * k + 1.5
    open(f'{OUT}/logo.svg', 'w').write(f'''<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 {x:.1f} 90" width="{x:.1f}" height="90"><defs><linearGradient id="g" x1="0" y1="16" x2="0" y2="74" gradientUnits="userSpaceOnUse">
<stop offset="0" stop-color="#fff6d8"/><stop offset=".42" stop-color="#f2c35a"/><stop offset=".5" stop-color="#8a4d12"/><stop offset=".62" stop-color="#e8a83a"/><stop offset="1" stop-color="#fff0b8"/></linearGradient></defs>
<path d="{d}" fill="url(#g)"/></svg>'''); print('logo width', x)
    run(f'{BIN}/svg2cpp', '--namespace', 'gen_logo', f'{OUT}/logo.svg', f'{GEN}/logo.hpp')
for a, p in procs:
    o = p.communicate()[0].decode()
    if p.returncode: print('FAILED', a, o[-900:]); 
    elif 'models' in only or 'fonts' in only: print(o[-300:])
