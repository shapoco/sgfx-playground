#!/usr/bin/env python3
"""The two cakes and the daidai: a sphere made of the 6 faces of a cube, pressed into shape by functions in
space, and a texture for each kind.

A texel is 32 bits: the shade (0..255, 200 is as it is), the place in the palette, and the slope of the
surface along u and v (signed). The palette (256 colors) follows the texture."""
import sys
import numpy as np
from common import *

FACES = [([1, 0, 0], [0, 0, -1], [0, 1, 0]), ([-1, 0, 0], [0, 0, 1], [0, 1, 0]), ([0, 1, 0], [1, 0, 0], [0, 0, -1]),
         ([0, -1, 0], [1, 0, 0], [0, 0, 1]), ([0, 0, 1], [1, 0, 0], [0, 1, 0]), ([0, 0, -1], [-1, 0, 0], [0, 1, 0])]
FACES = [tuple(np.array(v, float) for v in f) for f in FACES]
CELL = 128                                              # texels of a face, 4 faces a row; one texel all round is border


def direction(face, s, t):
    n, a, b = FACES[face]
    s, t = np.tan(s * np.pi / 4)[..., None], np.tan(t * np.pi / 4)[..., None]
    return unit(n + a * s + b * t)


def surface(shape, face, s, t):
    """position, normal and tangent (along s) of the places s, t (-1..1) of a face"""
    e = 0.012
    p = shape(direction(face, s, t))
    ds = shape(direction(face, s + e, t)) - shape(direction(face, s - e, t))
    dt = shape(direction(face, s, t + e)) - shape(direction(face, s, t - e))
    n = unit(np.cross(ds, dt))
    return p, n, unit(ds - n * np.sum(ds * n, -1, keepdims=True)), np.linalg.norm(ds, axis=-1) / (2 * e), np.linalg.norm(dt, axis=-1) / (2 * e)


def ball(shape, N):
    pos, nor, tan, uv, tri = [], [], [], [], []
    k = np.linspace(-1, 1, N + 1)
    s, t = np.meshgrid(k, k)
    for f in range(6):
        p, n, a, _, _ = surface(shape, f, s, t)
        base = f * (N + 1) ** 2
        pos.append(p.reshape(-1, 3)), nor.append(n.reshape(-1, 3)), tan.append(a.reshape(-1, 3))
        inner = CELL - 2
        uv.append(np.stack([(f % 4) * CELL + 1 + (s.ravel() + 1) / 2 * inner, (f // 4) * CELL + 1 + (t.ravel() + 1) / 2 * inner], -1))
        for j in range(N):
            for i in range(N):
                q = [base + j * (N + 1) + i, base + j * (N + 1) + i + 1, base + (j + 1) * (N + 1) + i + 1, base + (j + 1) * (N + 1) + i]
                # the shorter diagonal
                P = pos[f]
                d0, d1 = np.sum((P[q[0] - base] - P[q[2] - base]) ** 2), np.sum((P[q[1] - base] - P[q[3] - base]) ** 2)
                tri += [(q[0], q[1], q[2]), (q[0], q[2], q[3])] if d0 <= d1 else [(q[0], q[1], q[3]), (q[1], q[2], q[3])]
    pos, nor, tan, uv = (np.concatenate(v) for v in (pos, nor, tan, uv))
    return pos, nor, tan, np.ones(len(pos)), uv, order(tri)


def texture(name, shape, height, paint, palette, extra=None):
    """height(p): bumps in cm; paint(p, d): shade 0..1 and place in the palette 0..255"""
    out = np.zeros((2 * CELL, 4 * CELL, 4), np.uint8)
    out[..., 0] = 200
    k = ((np.arange(CELL) + 0.5) - 1) / (CELL - 2) * 2 - 1
    s, t = np.meshgrid(k, k)
    e = 2 / (CELL - 2)
    for f in range(6):
        p, n, _, ls, lt = surface(shape, f, s, t)
        H = lambda a, b: height(shape(direction(f, a, b)))
        # slopes over a texel, the mean of what lies in it
        gu = (H(s + e * .5, t) - H(s - e * .5, t)) / (e * ls)
        gv = (H(s, t + e * .5) - H(s, t - e * .5)) / (e * lt)
        shade, tint = paint(p, direction(f, s, t))
        cell = out[(f // 4) * CELL:(f // 4 + 1) * CELL, (f % 4) * CELL:(f % 4 + 1) * CELL]
        cell[..., 0] = np.clip(shade * 200 + rng.uniform(0, 1, shade.shape), 0, 255)
        cell[..., 1] = np.clip(tint + rng.uniform(0, 1, shade.shape), 0, 255)
        cell[..., 2] = np.clip(np.round(-gu * 160), -127, 127).astype(np.int8).view(np.uint8)
        cell[..., 3] = np.clip(np.round(-gv * 160), -127, 127).astype(np.int8).view(np.uint8)
    if extra:
        extra(out)
    pal = np.zeros((256, 4), np.uint8)
    pal[:, :3] = np.clip(palette, 0, 255)
    save(name, np.concatenate([out.reshape(-1, 4), pal]))


rng = np.random.default_rng(1)
ramp = lambda stops: np.stack([np.interp(np.arange(256), [s[0] for s in stops], [s[1][c] for s in stops]) for c in range(3)], -1)


# --- the cakes: pressed balls, a little fuller below than above, no two alike
def cake(R, h, seed):
    def shape(d):
        P = 2.45
        q = np.sqrt(d[..., 0] ** 2 + d[..., 2] ** 2)
        k = (np.abs(q / R) ** P + np.abs(d[..., 1] / h) ** P + 1e-12) ** (-1 / P)
        p = d * k[..., None]
        y = p[..., 1] / h
        sag = 1 - 0.055 * y - 0.02 * y * y
        lumps = 1 + (0.030 * noise(d * 1.3, seed) + 0.012 * noise(d * 2.9, seed + 1)) * (1 - 0.6 * y ** 4)
        flat = 1 - 0.0 * y
        out = p * lumps[..., None]
        out[..., 0] *= sag
        out[..., 2] *= sag
        out[..., 1] = np.clip(out[..., 1] * flat, -h * 0.985, None)
        return out
    return shape


def cake_height(p):
    # Kneaded by hand: soft hollows; and the flour on it, fine and in patches
    dust = smooth(-0.15, 0.5, fbm(p * 1.1, 3, 31))
    return 0.024 * fbm(p * 1.3, 2, 21) + 0.0060 * (0.5 + 0.5 * dust) * fbm(p * 10, 2, 41) + 0.002 * noise(p * 22, 51)


def cake_paint(p, d):
    dust = smooth(-0.15, 0.5, fbm(p * 1.1, 3, 31))
    shade = 1.0 + 0.012 * dust * (0.6 + fbm(p * 11, 2, 41)) + 0.010 * fbm(p * 0.8, 2, 61)
    return shade, 90 + 90 * dust + 25 * noise(p * 6, 71)


# --- the daidai: pores in the peel, flat and dimpled at the ends, a green breath near the stalk
RD = 1.75


def daidai(d):
    y = d[..., 1]
    q = np.sqrt(np.maximum(1 - y * y, 0))
    r = RD * (1 + 0.012 * noise(d * 1.6, 5) + 0.010 * noise(d * 4, 6))
    p = d * r[..., None]
    a = np.arctan2(d[..., 2], d[..., 0])
    top = np.exp(-(q / 0.26) ** 2) * (y > 0)
    ribs = 0.020 * np.cos(a * 9 + 0.7) * np.exp(-((q - 0.30) / 0.17) ** 2) * (y > 0)
    p[..., 1] = p[..., 1] * 0.94 - RD * 0.10 * top - RD * 0.03 * np.exp(-(q / 0.2) ** 2) * (y < 0) * -1 + RD * ribs
    return p


def pores(p):
    c1, w1 = cells(p * 4.6, 11)
    c2, w2 = cells(p * 8.0, 12)
    return (1 - smooth(0.10, 0.42, c1)) * (0.55 + 0.45 * w1), (1 - smooth(0.1, 0.40, c2)) * (0.4 + 0.6 * w2)


def daidai_height(p):
    a, b = pores(p)
    return -0.036 * a - 0.013 * b + 0.018 * fbm(p * 2.1, 2, 81)


def daidai_paint(p, d):
    a, b = pores(p)
    q = np.sqrt(np.maximum(1 - d[..., 1] ** 2, 0))
    stalk = np.exp(-(q / 0.30) ** 2) * (d[..., 1] > 0)
    shade = 1 - 0.07 * a - 0.03 * b - 0.25 * np.exp(-(q / 0.12) ** 2)
    # scars and freckles
    s, w = cells(p * 1.5, 13)
    spot = (1 - smooth(0.02, 0.07, s)) * (w > 0.45)
    shade = shade - 0.22 * spot
    tint = 48 + 26 * fbm(p * 0.9, 3, 91) + 14 * a - 6 * b + 66 * stalk * (0.8 + 0.4 * noise(p * 5, 95)) + 20 * spot
    return shade, np.clip(tint, 0, 120)


# The leaf and the stalk share the texture: cells 6 and 7
def leaf_texture(out):
    v, u = np.meshgrid((np.arange(CELL) + .5) / CELL, (np.arange(CELL) + .5) / CELL, indexing="ij")
    c = np.abs(v - 0.5) * 2                              # from the middle rib to the rim
    p = np.stack([u * 9, v * 6, np.zeros_like(u)], -1)
    side = (u * 8.5 - c * 2.6) + 0.10 * noise(p, 3)
    near = np.abs(side - np.round(side))
    vein = np.exp(-(near / 0.055) ** 2) * (1 - smooth(0.80, 1.0, c)) * 0.55
    rib = np.exp(-(c / 0.045) ** 2)
    H = -0.030 * vein * 2 - 0.05 * rib + 0.035 * np.cos(side * 2 * np.pi) * smooth(0.02, .3, c) * -0.35 + 0.006 * fbm(p * 5, 2, 8)
    g = np.gradient(H)
    cell = out[CELL:, 2 * CELL:3 * CELL]
    cell[..., 0] = np.clip(200 * (1 + 0.10 * fbm(p * 1.3, 3, 4) + 0.05 * fbm(p * 8, 2, 7)), 0, 255)
    cell[..., 1] = np.clip(170 + 30 * vein + 62 * rib + 16 * fbm(p * .8, 3, 14) + 14 * smooth(.85, 1, c), 130, 250)
    cell[..., 2] = np.clip(np.round(-g[1] * CELL / 3.4 * 160), -127, 127).astype(np.int8).view(np.uint8)
    cell[..., 3] = np.clip(np.round(-g[0] * CELL / 1.5 * 160), -127, 127).astype(np.int8).view(np.uint8)
    cell = out[CELL:, 3 * CELL:]
    q = np.stack([u * 5, v * 28, np.zeros_like(u)], -1)
    cell[..., 0] = np.clip(200 * (0.92 + 0.14 * fbm(q, 3, 16)), 0, 255)
    cell[..., 1] = np.clip(238 + 14 * fbm(q * .7, 2, 17), 226, 255)


def join(*meshes):
    base, out = 0, [[], [], [], [], [], []]
    for m in meshes:
        for k in range(5):
            out[k].append(m[k])
        out[5].append(m[5] + base)
        base += len(m[0])
    return [np.concatenate(o) for o in out]


def grid(P, U, V, two_sided=False):
    """a sheet of points P (rows, columns, 3) with texels U, V"""
    r, c, _ = P.shape
    du, dv = np.gradient(P, axis=1), np.gradient(P, axis=0)
    n = unit(np.cross(du, dv))
    t = unit(du)
    tri = [q for j in range(r - 1) for i in range(c - 1) for a in [j * c + i] for q in ((a, a + 1, a + c + 1), (a, a + c + 1, a + c))]
    flat = lambda a: a.reshape(-1, a.shape[-1])
    uv = np.stack([U.ravel(), V.ravel()], -1)
    m = (flat(P), flat(n), flat(t), np.ones(r * c), uv, np.array(tri))
    if not two_sided:
        return m
    back = (flat(P), -flat(n), flat(t), -np.ones(r * c), uv, np.array(tri)[:, ::-1])
    return join(m, back)


def daidai_mesh(N):
    peel = ball(daidai, N)
    top = daidai(np.array([[0.0, 1, 0]]))[0, 1]
    # The stalk: a short stub with its cap of five points
    a, h = np.meshgrid(np.linspace(0, 2 * np.pi, 11), np.arange(6))
    star = 1 + 0.42 * np.cos(5 * a)
    R = np.choose(h, [0.50 * star, 0.36 * (1 + .22 * np.cos(5 * a)), 0.135, 0.115, 0.13, 0.0])
    Yq = np.choose(h, [0.055, 0.085, 0.13, 0.40, 0.56, 0.575])
    lean = np.choose(h, [0, 0, 0, 0.05, 0.10, 0.10])
    # (the cap follows the dimple of the peel)
    q = np.clip(R / RD, 0, .9)
    skin = daidai(np.stack([q * np.cos(-a), np.sqrt(1 - q * q), q * np.sin(-a)], -1).reshape(-1, 3))[:, 1].reshape(R.shape)
    Y = np.where(h < 2, skin + [[0.018], [0.045], [0], [0], [0], [0]], top + Yq)
    stalk = grid(np.stack([R * np.cos(-a) + lean, Y, R * np.sin(-a)], -1), 3 * CELL + 4 + a / (2 * np.pi) * 120, CELL + 6 + h * 22.0)
    # The leaf: on its own little stalk, folded along the rib, arched, its rim in soft waves
    L, W = 3.3, 1.42
    u, v = np.meshgrid(np.linspace(0, 1, 9), np.linspace(-1, 1, 5))
    wide = np.maximum(np.sin(np.pi * u ** 0.80) ** 0.85, 0) * W / 2 * (1 - 0.12 * u)
    wide = np.where((u == 0) | (u == 1), 0.02, wide)
    x = 0.10 + u * L * 0.93
    y = top + 0.36 + 0.62 * np.sin(u * 2.0) - 0.75 * u * u + np.abs(v) ** 1.3 * wide * 0.42 + 0.05 * np.sin(u * 13 + v * 2) * np.abs(v) * (u > .05)
    z = v * wide + 0.18 * u * u
    turn = 0.55
    P = np.stack([x * np.cos(turn) + z * np.sin(turn), y, -x * np.sin(turn) + z * np.cos(turn)], -1)[::-1]
    # (the texture is as wide as the leaf everywhere)
    leaf = grid(P, 2 * CELL + 1.5 + u * 125, (CELL + 64 + v * 62)[::-1], True)
    return join(peel, stalk, leaf)


def do(what):
    if what == "cakes":
        mesh_file("cake1.mesh", *ball(cake(3.3, 1.45, 100), 7))
        mesh_file("cake2.mesh", *ball(cake(2.45, 1.2, 200), 6))
    elif what == "cake_texture":
        # warm white: bare rice towards the yellow, flour towards the blue
        texture("cake.tex", cake(3.0, 1.35, 100), cake_height, cake_paint, ramp([(0, (244, 239, 226)), (90, (247, 243, 233)), (180, (250, 247, 240)), (255, (252, 250, 246))]))
    elif what == "daidai":
        mesh_file("daidai.mesh", *daidai_mesh(6))
    else:
        texture("daidai.tex", daidai, daidai_height, daidai_paint,
                ramp([(0, (247, 156, 34)), (45, (243, 132, 18)), (80, (232, 112, 12)), (100, (196, 128, 24)), (122, (128, 128, 36)),
                      (130, (34, 58, 22)), (170, (46, 84, 30)), (205, (74, 112, 44)), (235, (128, 146, 78)), (243, (116, 112, 62)), (255, (94, 82, 48))]), leaf_texture)


if __name__ == "__main__":
    for w in sys.argv[1:] or ["cakes", "cake_texture", "daidai", "daidai_texture"]:
        do(w)
