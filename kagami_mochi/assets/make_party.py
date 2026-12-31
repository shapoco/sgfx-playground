#!/usr/bin/env python3
"""Mt. Fuji and the four characters of the greeting, as pixels of blue, green, red (low byte red) and alpha"""
import sys
from common import *
from PIL import Image, ImageDraw, ImageFilter, ImageFont

FONT = "/usr/share/fonts/opentype/noto/NotoSerifCJK-Bold.ttc"   # SIL OFL 1.1
mix = lambda a, b, t: a + (b - a) * t[..., None]
C = lambda *v: np.array(v, float)


def write(name, rgb, a):
    out = np.clip(np.round(np.concatenate([rgb, a[..., None] * 255], -1)), 0, 255).astype(np.uint8)
    save(name, out)
    Image.fromarray(out).save(os.path.join(OUT, name.replace(".bin", ".png")))


def fuji():
    W, H, K = 480, 250, 2
    x, y = np.meshgrid((np.arange(W * K) + .5) / K - W / 2, (np.arange(H * K) + .5) / K)
    top, crater = 12.0, 21.0
    u = np.abs(x) * np.where(x < 0, 1.03, 0.97)
    line = top + 330 * (1 - np.exp(-np.maximum(u - crater, 0) / 235.0)) + 6 * smooth(crater - 3, crater + 5, u)
    flat = lambda f, z: np.stack([x * f, x * 0, x * 0 + z], -1)
    edge = line + np.where(u < crater + 6, 3.0 * noise(flat(1 / 8, 3), 4) + 1.0 * np.cos(x / crater * 3.1), 0) + 1.5 * fbm(flat(1 / 17, 0), 3, 5) * smooth(crater, 60, u)
    a = np.clip((y - edge) * K + .5, 0, 1)
    down = np.clip((y - top) / 238, 0, 1)
    # Ridges run down from the summit, spreading as the slope does, and wander
    fan = x / (crater + 1.05 * np.maximum(y - top, 0) + 6)
    wander = 0.10 * noise(np.stack([fan * 3, down * 5, x * 0], -1), 8)
    q = np.stack([(fan + wander * down) * 5.5, down * 2.2, x * 0], -1)
    ridge = 1 - 2 * np.abs(noise(q, 11)) - 0.9 * np.abs(noise(q * [2.3, 1.9, 1] + 5, 12)) - 0.45 * np.abs(noise(q * [5.1, 4.2, 1] + 9, 13))
    dx = np.gradient(ridge, axis=1) * K * (12 + 90 * down)
    light = np.clip(0.56 - 0.30 * np.tanh(dx * 0.55) - 0.30 * np.tanh(fan * 1.5), 0, 1)     # from the left
    rock = mix(C(26, 44, 98), C(74, 122, 190), light)
    rock = mix(rock, C(132, 170, 214), smooth(0.25, 1.0, down) * 0.6)
    snow = mix(C(138, 168, 218), C(255, 255, 255), np.clip(light * 1.5 - 0.05, 0, 1))
    low = 0.33 + 0.10 * (ridge + 0.4) + 0.05 * fbm(q * [2.2, 1, 1], 3, 21)
    s = smooth(-0.012, 0.016, low - down)
    streak = smooth(0.18, 0.42, ridge) * smooth(0.60, 0.40, down) * 0.8
    rgb = mix(rock, snow, np.maximum(s, streak))
    pre = rgb * a[..., None]
    # Bands of golden mist before the foot, open to one side or the other
    for cy, th, way, seed in ((150, 9, -1, 31), (181, 12, 1, 41), (207, 13, -1, 51), (244, 27, 0, 61)):
        c = cy + 3 * noise(flat(1 / 120, seed), seed)
        ends = smooth(130, -60, x * way) if way else 1.0
        w = th * (0.65 + 0.55 * np.clip(0.5 + noise(flat(1 / 60, seed), seed + 1), 0, 1.1)) * np.sqrt(np.maximum(ends, 0)) + 0.01
        d = np.abs(y - c) / w if way else np.where(y < c, (c - y) / w, 0)
        m = (1 - smooth(0.62, 1.0, d)) * smooth(0.0, 0.25, ends)
        gold = mix(C(255, 243, 200), C(222, 160, 60), np.clip((y - c) / w * .5 + .45, 0, 1))
        gold = gold * (1 + 0.05 * noise(np.stack([x * 1.1, y * 1.1, x * 0 + seed], -1), 60))[..., None]
        pre = gold * m[..., None] + pre * (1 - m)[..., None]
        a = m + a * (1 - m)
    f = lambda v: v.reshape(H, K, W, K, *v.shape[2:]).mean((1, 3))
    a = f(a)
    write("fuji.bin", f(pre) / np.maximum(a, 1e-3)[..., None], a)


def text():
    W, H, K = 120, 136, 4
    S, V = W * K, H * K
    cells = []
    for n, ch in enumerate("迎春成功"):
        font = ImageFont.truetype(FONT, 106 * K, index=0)
        def mask(grow):
            m = Image.new("L", (S, V), 0)
            d = ImageDraw.Draw(m)
            b = d.textbbox((0, 0), ch, font=font)
            d.text(((S - b[0] - b[2]) / 2, (V - b[1] - b[3]) / 2), ch, font=font, fill=255, stroke_width=int(grow * K), stroke_fill=255)
            return m
        arr = lambda m: np.asarray(m, float) / 255
        face, line, rim = mask(0.6), mask(3.4), mask(5.6)
        F, L, R = arr(face), arr(line), arr(rim)
        # A bevel: the blurred face as a height
        h = sum(arr(face.filter(ImageFilter.GaussianBlur(r * K))) for r in (0.7, 1.4, 2.4)) / 3
        gy, gx = np.gradient(h)
        bevel = np.clip((-gx * 0.5 - gy * 0.85) * K * -2.6, -1, 1)
        y = np.linspace(0, 1, V)[:, None] * np.ones((1, S))
        x = np.linspace(0, 1, S)[None] * np.ones((V, 1))
        t = (y - 0.12) / 0.76 + 0.05 * np.sin(x * 5 + n)
        stops = [(0.0, (255, 250, 205)), (0.22, (255, 224, 120)), (0.46, (236, 170, 40)), (0.52, (176, 104, 10)), (0.60, (232, 164, 40)), (0.80, (255, 226, 126)), (1.0, (214, 140, 26))]
        gold = np.stack([np.interp(t, [s[0] for s in stops], [s[1][c] for s in stops]) for c in range(3)], -1)
        gold = np.where(bevel[..., None] > 0, mix(gold, C(255, 255, 240), np.abs(bevel) * .9), mix(gold, C(112, 52, 0), np.abs(bevel) * .75))
        red = mix(C(150, 0, 22), C(70, 0, 14), y)
        rgb = mix(np.broadcast_to(C(255, 246, 214), (V, S, 3)), red, L)
        rgb = mix(rgb, gold, F)
        shadow = np.roll(arr(rim.filter(ImageFilter.GaussianBlur(2.2 * K))), (3 * K, 2 * K), (0, 1)) * 0.6
        a = R + shadow * (1 - R)
        pre = rgb * R[..., None]
        f = lambda v: v.reshape(H, K, W, K, *v.shape[2:]).mean((1, 3))
        a = f(a)
        cells.append((f(pre) / np.maximum(a, 1e-3)[..., None], a))
    write("text.bin", np.concatenate([c[0] for c in cells], 1), np.concatenate([c[1] for c in cells], 1))


for w in sys.argv[1:] or ["fuji", "text"]:
    globals()[w]()
