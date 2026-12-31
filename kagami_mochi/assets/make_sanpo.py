#!/usr/bin/env python3
"""The sanpo's mesh and texture from what the Blender scripts wrote to out/: planks of cypress"""
import numpy as np
from common import *
from sanpo_texels import SIZE, texels

m = dict(np.load(os.path.join(OUT, "sanpo_mesh.npz")))
light = sum(np.load(os.path.join(OUT, f"sanpo_light{p}.npy")) for p in range(4))
turn = lambda v: np.stack([v[..., 0], v[..., 2], -v[..., 1]], -1)   # Blender's axes to ours
m["pos"], m["nor"] = turn(m["pos"]), turn(m["nor"])
rng = np.random.default_rng(3)

# --- the mesh: a vertex for each place, normal and texel that differ
pos, nor, uv = m["pos"].reshape(-1, 3), unit(m["nor"].reshape(-1, 3)), m["uv"].reshape(-1, 2) * SIZE
key = np.round(np.concatenate([pos * 500, nor * 60, uv * 8], 1)).astype(np.int64)
_, first, back = np.unique(key, axis=0, return_index=True, return_inverse=True)
back = back.reshape(-1)
tri = back.reshape(-1, 3)
tan, bit = np.zeros((len(first), 3)), np.zeros((len(first), 3))
for t in range(len(tri)):
    p, q = m["pos"][t], m["uv"][t] * SIZE
    e, f, a, b = p[1] - p[0], p[2] - p[0], q[1] - q[0], q[2] - q[0]
    det = a[0] * b[1] - b[0] * a[1]
    if abs(det) < 1e-6:
        continue
    T, U = (e * b[1] - f * a[1]) / det * abs(det), (f * a[0] - e * b[0]) / det * abs(det)
    for i in tri[t]:
        tan[i] += T
        bit[i] += U
P, N = pos[first], nor[first]
tan = unit(tan - N * np.sum(tan * N, -1, keepdims=True))
hand = np.where(np.sum(np.cross(N, tan) * bit, -1) < 0, -1.0, 1.0)
good = (tri[:, 0] != tri[:, 1]) & (tri[:, 1] != tri[:, 2]) & (tri[:, 0] != tri[:, 2])
mesh_file("sanpo.mesh", P, N, tan, hand, uv[first], order(tri[good]))

# --- the texture
who, Q, M = texels(m)
board = np.where(who >= 0, m["board"][who], 0)
# The side of the octagon a place belongs to: the grain runs along it
half = np.array([0, 3.9, 2.62])[board]
cut = np.array([0, 1.15, 0.72])[board]
best, side = np.full(who.shape, -9.0), np.zeros(who.shape, int)
for k in range(8):
    n = np.array([np.cos(k * np.pi / 4), 0, np.sin(k * np.pi / 4)])
    off = half if k % 2 == 0 else (2 * half - cut) / np.sqrt(2)
    d = Q @ n - off
    side = np.where(d > best, k, side)
    best = np.maximum(best, d)
a = side * np.pi / 4
along = np.where(board == 0, Q[..., 0], -Q[..., 0] * np.sin(a) + Q[..., 2] * np.cos(a))
across = np.where(board == 0, Q[..., 2], Q[..., 1])
deep = np.where(board == 0, Q[..., 1], best)
seed = np.where(board == 0, 0, 3.7 * side + 31 * board)

def wood(along, across, deep):
    """how far into the year (0..1), and the fibers, of a place in a plank"""
    p = np.stack([along * 0.16, across * 0.55, deep * 0.55 + seed], -1)
    # A plank cut beside the heart of the tree: arches in the middle, straight at the sides
    r = np.where(board == 0, np.hypot(across - 0.8, 3.2 + 0.20 * along + 0.25 * noise(p, 1)) * 2.8, (across + 0.05 * along * np.sin(seed) + 0.10 * noise(p, 2)) * 3.6 + 0.6 * deep)
    r = r + 0.55 * noise(p * [1, 1.6, 1.6], 3)
    year = r - np.floor(r)
    width = _hash_line(np.floor(r))
    fiber = fbm(np.stack([along * 1.3, across * 26, deep * 9 + seed], -1), 3, 9)
    pores = fbm(np.stack([along * 3.5, across * 60, deep * 9 + seed], -1), 1, 19)
    return year, width, fiber, pores

def _hash_line(i):
    return np.modf(np.abs(np.sin(i * 12.9898 + 4.1) * 43758.5))[0]

def look(along, across, deep):
    year, width, fiber, pores = wood(along, across, deep)
    late = smooth(0.25, 0.86, year) * (1 - smooth(0.86, 1.0, year)) * (0.25 + 0.75 * width)
    return late, fiber, pores

late, fiber, pores = look(along, across, deep)
large = noise(np.stack([along * 0.25, across * 0.4, deep + seed], -1), 27)
tint = 62 + 92 * late + 26 * fiber + 34 * large
shade = 1.0 - 0.05 * late + 0.030 * fiber - 0.05 * smooth(0.25, 0.8, pores)
fill = np.zeros(who.shape, bool)
# Each board its own piece of the tree
shade = shade * (1 + 0.03 * np.sin(seed * 5.1))
shade = shade * srgb(np.clip(light, 0, 1))
# (what lies between the islands takes after the nearest of them, and so does
# what is buried in another board: it would show as black dots along the joints)
who = np.where(light < 0.35, -1, who)
for _ in range(SIZE):
    empty = who < 0
    if not empty.any():
        break
    for a, d in ((0, 1), (0, -1), (1, 1), (1, -1)):
        q = np.roll(who, d, a)
        take = (who < 0) & (q >= 0)
        for x in (shade, tint):
            x[take] = np.roll(x, d, a)[take]
        fill[take] = True
        who = np.where(take, q, who)
who = np.where(fill, -1, who)
# Slopes along u and v: the late wood stands a little proud. By difference of neighbors within an island
H = 0.0035 * late + 0.0030 * fiber
def slope(axis):
    f, g = np.roll(H, -1, axis), np.roll(H, 1, axis)
    d = np.linalg.norm(np.roll(Q, -1, axis) - np.roll(Q, 1, axis), axis=-1)
    ok = (np.roll(who, -1, axis) >= 0) & (np.roll(who, 1, axis) >= 0) & (d < 0.12) & (d > 1e-6)
    return np.where(ok, (f - g) / np.maximum(d, 1e-6), 0)
gu, gv = slope(1), slope(0)
out = np.zeros((SIZE, SIZE, 4), np.uint8)
out[..., 0] = np.clip(shade * 200 + rng.uniform(0, 1, who.shape), 0, 255)
out[..., 1] = np.clip(tint + rng.uniform(0, 1, who.shape), 0, 255)
out[..., 2] = np.clip(np.round(-gu * 160), -127, 127).astype(np.int8).view(np.uint8)
out[..., 3] = np.clip(np.round(-gv * 160), -127, 127).astype(np.int8).view(np.uint8)
stops = [(0, (240, 213, 168)), (70, (235, 203, 153)), (130, (222, 180, 124)), (200, (203, 154, 98)), (255, (182, 130, 78))]
pal = np.zeros((256, 4), np.uint8)
for c in range(3):
    pal[:, c] = np.interp(np.arange(256), [s[0] for s in stops], [s[1][c] for s in stops])
save("sanpo.tex", np.concatenate([out.reshape(-1, 4), pal]))
from PIL import Image
Image.fromarray(np.clip(pal[out[..., 1], :3] * (out[..., :1] / 200.0), 0, 255).astype(np.uint8)[::-1]).save(os.path.join(OUT, "sanpo.png"))
