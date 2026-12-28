"""The hand that holds the phone: from one distance function a low-poly mesh with
baked light, the red core inside it and the cubes it turns into, at three sizes.

  blender -b --factory-startup --python make_hand.py -- ../../app/hand_model.hpp

Units: cm. The phone lies in the xy plane, screen towards +z, its center at the
origin. Cubes: cells of S, all on one lattice that the phone fits exactly.
"""
import sys
import os
import numpy as np
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
import lib
from lib import *

OUT = sys.argv[sys.argv.index("--") + 1]
S = 0.8
PHONE = np.array([3.6, 7.2, 0.4])
ORG = np.array([-3.6 - 8 * S, -7.2 - 24 * S, -0.4 - 8 * S])  # corner of cell (0, 0, 0)
DIM = (24, 48, 16)
TRIS, CORE_TRIS = 620, 150
rng = np.random.default_rng(5)

# --- The distance function -------------------------------------------------
FINGERS = [  # knuckle, middle joints, tip; radii
    ([-2.6, 1.1, -2.2], [1.5, 1.7, -2.0], [4.25, 1.6, -1.0], [4.05, 1.35, 0.85], (0.98, 0.86, 0.76, 0.62)),
    ([-2.9, -0.7, -2.4], [1.7, -0.3, -2.1], [4.45, -0.4, -1.1], [4.10, -0.55, 0.95], (1.00, 0.90, 0.80, 0.66)),
    ([-2.9, -2.6, -2.4], [1.5, -2.3, -2.1], [4.35, -2.35, -1.1], [4.05, -2.45, 0.85], (0.98, 0.86, 0.76, 0.62)),
    ([-2.6, -4.4, -2.2], [1.0, -4.3, -1.9], [4.05, -4.15, -1.0], [4.00, -4.15, 0.55], (0.88, 0.74, 0.64, 0.53)),
]
WRIST = [-2.7, -10.2, -3.0]
THUMB = [([-3.6, -8.0, -2.4], [-4.9, -3.9, -0.7], 1.75, 1.25), ([-4.9, -3.9, -0.7], [-4.15, -0.7, 0.75], 1.12, 0.86),
         ([-4.15, -0.7, 0.75], [-2.05, 1.05, 1.18], 0.88, 0.66)]


def sdf(p):
    d = None
    for i, (k, j1, j2, tip, r) in enumerate(FINGERS):
        f = capsule(p, k, j1, r[0], r[1])
        f = smin(f, capsule(p, j1, j2, r[1] * 1.03, r[2]), 0.25)
        f = smin(f, capsule(p, j2, tip, r[2] * 1.02, r[3]), 0.2)
        m = capsule(p, [WRIST[0] + 0.5 - 0.35 * i, WRIST[1] + 0.8, WRIST[2]], k, 1.35, 1.05)
        f = smin(f, m, 0.5)
        d = f if d is None else smin(d, f, 0.18)
    t = None
    for a, b, ra, rb in THUMB:
        c = capsule(p, a, b, ra, rb)
        t = c if t is None else smin(t, c, 0.25)
    d = smin(d, t, 0.7)
    d = smin(d, capsule(p, WRIST, [-3.4, -15, -3.9], 1.95, 2.25), 1.2)
    # Not through the phone
    q = np.abs(p) - PHONE
    box = np.linalg.norm(np.maximum(q, 0), axis=-1) + np.minimum(q.max(-1), 0)
    return np.maximum(d, -box)


def sleeve(p):
    return capsule(p, [-3.1, -13.6, -3.5], [-4.6, -27, -6.0], 2.85, 3.5)


def scene(p):
    return np.minimum(sdf(p), sleeve(p))


# --- Mesh: surface nets, then decimated -------------------------------------
hv, hf = nets(sdf, np.array([-7.5, -14.6, -6.6]), [6, 3.2, 2.6], 0.3)
hv, hf = decimate(hv, hf, TRIS - 60)
hv = onto(sdf, hv)
sv, sf = [], []  # the sleeve: a tube of 10 sides, with an edge
SIDES = 10
a0, a1 = np.array([-3.1, -13.6, -3.5]), np.array([-4.6, -27, -6.0])
ax = (a1 - a0) / np.linalg.norm(a1 - a0)
e1 = np.cross(ax, [0, 0, 1]); e1 /= np.linalg.norm(e1); e2 = np.cross(ax, e1)
for t, r in ((-0.10, 2.2), (-0.14, 2.75), (0.0, 2.95), (0.3, 3.1), (1.0, 3.5)):
    for i in range(SIDES):
        w = 2 * np.pi * i / SIDES
        rr = r * (1 + 0.05 * np.sin(3 * w + 9 * t))
        sv.append(a0 + (a1 - a0) * t + rr * (np.cos(w) * e1 + np.sin(w) * e2))
for j in range(4):
    for i in range(SIDES):
        a, b, c, d = j * SIDES + i, j * SIDES + (i + 1) % SIDES, (j + 1) * SIDES + (i + 1) % SIDES, (j + 1) * SIDES + i
        sf += [[a, b, c], [a, c, d]]
sv, sf = np.array(sv), np.array(sf)
c = sv[sf]; nn = np.cross(c[:, 1] - c[:, 0], c[:, 2] - c[:, 0])
mid = c.mean(1); out = mid - (a0 + ((mid - a0) @ ax)[:, None] * ax)
if (np.einsum("ij,ij->i", nn, out) < 0)[20:].mean() > 0.5:
    sf = sf[:, ::-1]
# Nails: patches just above the skin
nv, nf = [], []
def nail(tip, prev, up, w, l):
    tip, prev, up = (np.array(x, float) for x in (tip, prev, up))
    f = tip - prev; f /= np.linalg.norm(f)
    up = up - f * (up @ f); up /= np.linalg.norm(up); s = np.cross(f, up)
    base = len(nv)
    for v_ in (-0.55, 0.15, 0.75):
        for u_ in (-1, 0, 1):
            k = 1 - 0.25 * (v_ > 0.5) * abs(u_)
            nv.append(tip + f * (v_ * l + 0.0) + s * u_ * w * k + up * 0.55)
    for j in range(2):
        for i in range(2):
            a = base + j * 3 + i
            nf.extend([[a, a + 1, a + 4], [a, a + 4, a + 3]])
nail(THUMB[2][1], THUMB[2][0], [-0.25, 0.45, 1], 0.44, 0.62)
for k, j1, j2, tip, r in FINGERS:
    nail(tip, j2, [1, 0, 0.25], 0.36, 0.5)
nv, nf = np.array(nv), np.array(nf)
nv = onto(sdf, nv, 0.035)
c = nv[nf]; g = grad(sdf, c.mean(1))
flip = np.einsum("ij,ij->i", np.cross(c[:, 1] - c[:, 0], c[:, 2] - c[:, 0]), g) < 0
nf[flip] = nf[flip][:, ::-1]

V = np.concatenate([hv, sv, nv])
F = np.concatenate([hf, sf + len(hv), nf + len(hv) + len(sv)])
KIND = np.array([0] * len(hv) + [1] * len(sv) + [2] * len(nv))
fk = KIND[F[:, 0]]
# Vertices in the order of use (vertex cache): triangles along the arm
order = np.argsort(np.round(-V[F].mean(1)[:, 1] / 1.2) * 100 + np.arctan2(V[F].mean(1)[:, 2] + 2, V[F].mean(1)[:, 0]) , kind="stable")
F = F[order]
remap, new = {}, []
for t in F:
    for v in t:
        if v not in remap:
            remap[v] = len(new); new.append(v)
F = np.vectorize(remap.get)(F); V, KIND = V[new], KIND[new]

# --- Light -------------------------------------------------------------------
Nrm = np.where((KIND == 1)[:, None], grad(sleeve, V), grad(sdf, V))


def occlusion(p, n):
    o = np.zeros(len(p))
    q = lambda x: np.minimum(scene(x), np.linalg.norm(np.maximum(np.abs(x) - PHONE, 0), axis=-1))
    for h, w in ((0.25, 0.9), (0.6, 0.6), (1.2, 0.35), (2.2, 0.18)):
        o += w * np.clip(h - q(p + n * h), 0, h) / h
    return np.clip(1 - o * 0.75, 0.05, 1)


def shadow(p, d, far=14):
    s, t = np.ones(len(p)), np.full(len(p), 0.35)
    for _ in range(40):
        x = p + d * t[:, None]
        h = np.minimum(scene(x), np.linalg.norm(np.maximum(np.abs(x) - PHONE, 0), axis=-1))
        s = np.minimum(s, np.clip(6 * h / t, 0, 1)); t = np.minimum(t + np.clip(h, 0.08, 1.0), far)
    return s


def light(p, n):
    ao = occlusion(p, n)
    glow = np.zeros(len(p))
    for y in np.linspace(-6.4, 6.4, 9):
        for x in np.linspace(-2.8, 2.8, 5):
            d = np.array([x, y, 0.4]) - p
            r2 = (d ** 2).sum(-1) + 0.25; d = d / np.sqrt(r2)[:, None]
            # (wrapped: skin lets some light through)
            glow += np.clip(-d[:, 2], 0, 1) * np.clip((np.einsum("ij,ij->i", d, n) + 0.25) / 1.25, 0, 1) / r2
    rim = np.array([-0.62, 0.62, -0.30]); rim /= np.linalg.norm(rim)
    side = np.clip(n @ rim, 0, 1) * shadow(p + n * 0.05, np.repeat(rim[None], len(p), 0))
    key = np.array([-0.55, 0.30, 0.78])
    amb = ao * (0.30 + 0.70 * np.clip(n @ key, 0, 1) ** 1.3)
    return np.clip(glow * 0.75 * (0.35 + 0.65 * ao), 0, 1), np.clip(side, 0, 1), np.clip(amb, 0, 1)


L = np.stack(light(V, Nrm), -1)


# --- When it is taken: 0..1 over the scene, from the screen outwards ----------
def noise(p, k):
    i = np.floor(p * k).astype(int)
    return ((i[..., 0] * 73856093 ^ i[..., 1] * 19349663 ^ i[..., 2] * 83492791) & 1023) / 1023.0


def when(p):
    return np.clip(0.05 + 0.046 * np.linalg.norm(p - [0.8, 1.5, 0.4], axis=-1), 0, 1.12)


VT = when(V)
W = np.zeros(len(V))  # moves with the thumb
a = np.array(THUMB[1][0]); b = np.array(THUMB[2][1])
dt = np.minimum(capsule(V, *THUMB[1][:2], 1.12, 0.86), capsule(V, *THUMB[2][:2], 0.88, 0.66))
W = np.clip(1 - np.maximum(dt, 0) / 0.25, 0, 1) * np.clip(np.linalg.norm(V - a, axis=-1) / 2.6 - 0.25, 0, 1)

# --- The core ------------------------------------------------------------------
cv, cf = decimate(hv, hf.tolist(), CORE_TRIS)
cv = onto(sdf, cv, -0.40, 6)
cs = np.concatenate([a0 + (a1 - a0) * t + 2.2 * np.array([np.cos(w) * e1 + np.sin(w) * e2 for w in np.arange(6) * np.pi / 3]) for t in (-0.1, 0.35, 1.0)])
csf = np.array([t for j in range(2) for i in range(6) for t in ([j * 6 + i, j * 6 + (i + 1) % 6, j * 6 + 6 + (i + 1) % 6], [j * 6 + i, j * 6 + 6 + (i + 1) % 6, j * 6 + 6 + i])])
c = cs[csf]; mid = c.mean(1); out = mid - (a0 + ((mid - a0) @ ax)[:, None] * ax)
if np.einsum("ij,ij->i", np.cross(c[:, 1] - c[:, 0], c[:, 2] - c[:, 0]), out).mean() < 0:
    csf = csf[:, ::-1]
CV = np.concatenate([cv, cs]); CF = np.concatenate([cf, csf + len(cv)])
CT = when(CV)

# --- The cubes --------------------------------------------------------------------
g = np.stack(np.meshgrid(*[np.arange(n) for n in DIM], indexing="ij"), -1)
P0 = ORG + (g + 0.5) * S
inph = np.all(np.abs(P0) < PHONE, axis=-1)
occ = [(scene(P0) < 0.10) | inph]
T = [np.where(occ[0], when(P0) + 0.05 * (noise(P0, 1.7) - 0.5), 0)]
for l in (1, 2):
    o, t = occ[-1], T[-1]
    s = tuple(d >> l for d in DIM)
    blk = lambda a: a.reshape(s[0], 2, s[1], 2, s[2], 2).transpose(0, 2, 4, 1, 3, 5).reshape(s + (8,))
    b, tb = blk(o), blk(t)
    full = b.sum(-1) >= (3 if l == 1 else 3)
    occ.append(full)
    T.append(np.where(full, np.where(b, tb, 0).max(-1) + (0.42 if l == 1 else 0.40), 0))
cells = []
DIRS = [(1, 0, 0), (-1, 0, 0), (0, 1, 0), (0, -1, 0), (0, 0, 1), (0, 0, -1)]
for l in range(3):
    o = occ[l]; size = S * (1 << l)
    pad = np.pad(o, 1)
    # A cell whose parent is not taken up stays for good
    end = np.full(o.shape, 9.0)
    if l < 2:
        up = np.repeat(np.repeat(np.repeat(T[l + 1] * occ[l + 1] + 9.0 * ~occ[l + 1], 2, 0), 2, 1), 2, 2)
        end = up[:o.shape[0], :o.shape[1], :o.shape[2]]
    idx = np.argwhere(o)
    mask = sum((~pad[tuple((idx + 1 + d).T)]).astype(int) << k for k, d in enumerate(DIRS))
    pos = ORG + (idx + 0.5) * size
    keep = (mask != 0) & (pos[:, 1] >= -21)
    idx, mask, pos = idx[keep], mask[keep], pos[keep]
    ph = np.all(np.abs(pos) < PHONE, axis=1) & (l == 0)
    n = grad(scene, pos + 1e-3)
    q = pos + n * np.clip(-scene(pos), 0, size)[:, None]
    glow, _, amb = light(q + n * size * 0.3, n)
    glow, amb = np.where(ph, 1, glow), np.where(ph, 1, amb)
    out = [(*i, m | (64 if h else 0), 0.03 if h else T[l][tuple(i)], end[tuple(i)], gl, am)
           for i, m, h, gl, am in zip(idx, mask, ph, glow, amb)]
    out.sort(key=lambda c: c[4])
    cells.append(out)

# --- Out -----------------------------------------------------------------------------
lib.write(OUT, "HAND", S, ORG, V, F, L, KIND, VT, W, CV, CF, CT, cells)
print("verts", len(V), "tris", len(F), "core", len(CF), "cells", [len(c) for c in cells])
