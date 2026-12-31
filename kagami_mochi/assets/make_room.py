#!/usr/bin/env python3
"""The empty box: light comes in through the glass from a wide lamp up on the left and a dim room, and
goes to and fro between the walls. Writes the picture of the walls (one byte of gray per pixel, seen from
the fixed eye) and the light in the space between them (for the parts)."""
import numpy as np
from common import *

LAMP = unit(np.array([-0.42, 0.70, 0.75]))
LIGHT, DARK = 0.52, 0.17                                # what the squares reflect
MEAN = (LIGHT + DARK) / 2
S, D = HALF, DEPTH
# origin, the two directions, normal of: left, right, bottom, top, back
WALLS = [([-S, -S, 0], [0, 0, -D], [0, 2 * S, 0], [1, 0, 0]), ([S, -S, 0], [0, 0, -D], [0, 2 * S, 0], [-1, 0, 0]),
         ([-S, -S, 0], [2 * S, 0, 0], [0, 0, -D], [0, 1, 0]), ([-S, S, 0], [2 * S, 0, 0], [0, 0, -D], [0, -1, 0]),
         ([-S, -S, -D], [2 * S, 0, 0], [0, 2 * S, 0], [0, 0, 1])]
WALLS = [tuple(np.array(v, float) for v in w) for w in WALLS]


def sky(way):                                            # what is seen through the glass
    c = np.maximum(way @ LAMP, 0)
    front = np.maximum(way[..., 2], 0)
    return 0.20 + 0.25 * front + 1.9 * c ** 5


G = 40
g = (np.arange(G) + 0.5) / G * 2 - 1
gx, gy = np.meshgrid(g * S, g * S)
GLASS = np.stack([gx.ravel(), gy.ravel(), np.zeros(G * G)], -1)
GLASS_A = (2 * S / G) ** 2


def direct(p, n):
    """irradiance / pi of places p (N, 3) with normals n"""
    out = np.zeros(len(p))
    for s in range(0, len(p), 2000):
        q, m = p[s:s + 2000], n[s:s + 2000]
        d = GLASS[None] - q[:, None]
        r2 = np.sum(d * d, -1) + 0.02
        w = d / np.sqrt(r2)[..., None]
        c = np.maximum(np.einsum("ijk,ik->ij", w, m), 0)
        out[s:s + 2000] = np.sum(c * np.maximum(w[..., 2], 0) / r2 * sky(w), 1) * GLASS_A / np.pi
    return out


# The walls as patches
P = 20
patches = []
for o, a, b, n in WALLS:
    u, v = np.meshgrid((np.arange(P) + 0.5) / P, (np.arange(P) + 0.5) / P)
    q = o + u.ravel()[:, None] * a + v.ravel()[:, None] * b
    patches.append((q, np.broadcast_to(n, q.shape), np.full(P * P, np.linalg.norm(np.cross(a, b)) / P ** 2)))
Q = np.concatenate([p[0] for p in patches])
QN = np.concatenate([p[1] for p in patches])
QA = np.concatenate([p[2] for p in patches])


def gather(p, n, B):
    out = np.zeros(len(p))
    for s in range(0, len(p), 1000):
        q, m = p[s:s + 1000], n[s:s + 1000]
        d = Q[None] - q[:, None]
        r2 = np.sum(d * d, -1)
        # (a patch close by counts as what it is: a disk, not a point)
        w = d / np.sqrt(r2 + 1e-9)[..., None]
        c = np.maximum(np.einsum("ijk,ik->ij", w, m), 0) * np.maximum(-np.einsum("ijk,jk->ij", w, QN), 0)
        out[s:s + 1000] = np.sum(c * QA / (np.pi * r2 + QA) * B, 1)
    return out


E0 = direct(Q, QN)
E = E0
for _ in range(6):
    E = E0 + gather(Q, QN, E * MEAN)
B = E * MEAN
print("light on the back wall, middle and corner:", E[-P * P // 2 + P // 2], E[-1])

# The picture. Light on each wall in 61 x 61 places, then every pixel in 4 x 4
M = 61
maps = []
for o, a, b, n in WALLS:
    u, v = np.meshgrid(np.linspace(0.004, 0.996, M), np.linspace(0.004, 0.996, M))
    q = o + u.ravel()[:, None] * a + v.ravel()[:, None] * b + n * 0.02
    m = np.broadcast_to(n, q.shape)
    maps.append((direct(q, m) + gather(q, m, B)).reshape(M, M))
SS = 4
k = (np.arange(SCREEN * SS) + 0.5) / (SCREEN * SS) * 2 - 1
X, Y = np.meshgrid(k * S, -k * S)
way = np.stack([X, Y, np.full_like(X, -EYE)], -1)          # from the eye through the glass
tz = np.full_like(X, D / EYE)
with np.errstate(divide="ignore"):
    tx = (S / np.abs(X) - 1)
    ty = (S / np.abs(Y) - 1)
t = np.minimum(np.minimum(tx, ty), tz)
hit = np.stack([X, Y, np.zeros_like(X)], -1) + way * t[..., None]
wall = np.where(tz <= np.minimum(tx, ty), 4, np.where(tx <= ty, np.where(X < 0, 0, 1), np.where(Y < 0, 2, 3)))
image = np.zeros_like(X)
for w, (o, a, b, n) in enumerate(WALLS):
    at = wall == w
    q = hit[at] - o
    u, v = q @ a / (a @ a), q @ b / (b @ b)
    fu, fv = np.clip(u, 0, 1) * (M - 1.001), np.clip(v, 0, 1) * (M - 1.001)
    i, j = fu.astype(int), fv.astype(int)
    fu, fv = fu - i, fv - j
    m = maps[w]
    e = (m[j, i] * (1 - fu) + m[j, i + 1] * fu) * (1 - fv) + (m[j + 1, i] * (1 - fu) + m[j + 1, i + 1] * fu) * fv
    nu, nv = (TILES_Z if w < 2 else TILES), (TILES_Z if w in (2, 3) else TILES)
    odd = (np.floor(u * nu).astype(int) + np.floor(v * nv).astype(int) + (w == 3) + (w == 1)) & 1
    refl = np.where(odd, DARK, LIGHT)
    # Fine-grained, like coated board: a breath of unevenness
    at3 = hit[at]
    refl = refl * (1 + 0.035 * fbm(at3 * 0.9, 3, 5) + 0.02 * noise(at3 * 9, 9))
    # The joints between the squares
    ju, jv = np.abs(u * nu - np.round(u * nu)) / nu * np.linalg.norm(a), np.abs(v * nv - np.round(v * nv)) / nv * np.linalg.norm(b)
    refl = refl * (1 - 0.35 * (1 - smooth(0.0, 0.05, np.minimum(ju, jv))))
    image[at] = e * refl
EXPOSURE = 1.0 / np.percentile(maps[4], 80)              # light 1: a well lit place of the back wall
picture = image.reshape(SCREEN, SS, SCREEN, SS).mean((1, 3)) * EXPOSURE
gray = np.clip(srgb(picture) * 255 + 0.5, 0, 255).astype(np.uint8)
save("room.bin", gray)

# The light in the space: from each of 6 directions, at 7 x 7 x 5 places
NX, NY, NZ = 7, 7, 5
xs, ys, zs = np.linspace(-S * 0.93, S * 0.93, NX), np.linspace(-S * 0.93, S * 0.93, NY), np.linspace(-D * 0.95, -D * 0.05, NZ)
probe = np.zeros((NZ, NY, NX, 6), "<f4")
for d in range(6):
    n = np.zeros(3)
    n[d // 2] = 1 - 2 * (d & 1)
    z, y, x = np.meshgrid(zs, ys, xs, indexing="ij")
    q = np.stack([x.ravel(), y.ravel(), z.ravel()], -1)
    m = np.broadcast_to(n, q.shape)
    probe[..., d] = ((direct(q, m) + gather(q, m, B)) * EXPOSURE).reshape(NZ, NY, NX)
save("probe.bin", probe)
print("in the middle, +x -x +y -y +z -z:", np.round(probe[2, 3, 3], 2))
from PIL import Image
Image.fromarray(gray).save(os.path.join(OUT, "room.png"))
