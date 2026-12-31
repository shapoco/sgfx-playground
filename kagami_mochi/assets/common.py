"""What the generators share: the box, noise in space, files for the program."""
import os
import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
MODEL = os.path.join(HERE, "..", "app", "model")
OUT = os.path.join(HERE, "out")
os.makedirs(OUT, exist_ok=True)

# The box, in centimeters: x right, y up, z towards the viewer; the glass is z = 0
# (keep in step with app/world.hpp)
HALF = 10.0
DEPTH = 13.0
EYE = 36.0
SCREEN = 480
TILES, TILES_Z = 8, 5


def save(name, a):
    a = np.ascontiguousarray(a)
    a.tofile(os.path.join(MODEL, name))
    print(f"{name}: {a.nbytes} bytes")


def _hash(i, j, k, seed):
    h = (i.astype(np.int64) * 73856093) ^ (j.astype(np.int64) * 19349663) ^ (k.astype(np.int64) * 83492791) ^ (seed * 2654435761)
    h &= 0xFFFFFFFF
    h = ((h ^ (h >> 15)) * 2246822519) & 0xFFFFFFFF
    h = ((h ^ (h >> 13)) * 3266489917) & 0xFFFFFFFF
    return (h ^ (h >> 16)) & 0xFFFFFFFF


def noise(p, seed=0):
    """Gradient noise, about -1..1; p: (..., 3)"""
    i = np.floor(p).astype(np.int64)
    f = p - i
    w = f * f * f * (f * (f * 6 - 15) + 10)
    out = 0
    for c in range(8):
        o = np.array([c & 1, c >> 1 & 1, c >> 2])
        h = _hash(i[..., 0] + o[0], i[..., 1] + o[1], i[..., 2] + o[2], seed)
        g = np.stack([(h & 1023) / 511.5 - 1, (h >> 10 & 1023) / 511.5 - 1, (h >> 20 & 1023) / 511.5 - 1], -1)
        k = np.prod(np.where(o == 1, w, 1 - w), -1)
        out = out + k * np.sum(g * (f - o), -1)
    return out * 1.3


def fbm(p, octaves=4, seed=0, gain=0.5):
    s, a = 0, 1.0
    for o in range(octaves):
        s = s + a * noise(p * 2.0 ** o + 17.3 * o, seed + o)
        a *= gain
    return s


def cells(p, seed=0):
    """Distance to the nearest of scattered points, one per unit cube"""
    i = np.floor(p).astype(np.int64)
    best = np.full(p.shape[:-1], 9.0)
    who = np.zeros(p.shape[:-1])
    for dx in (-1, 0, 1):
        for dy in (-1, 0, 1):
            for dz in (-1, 0, 1):
                c = i + np.array([dx, dy, dz])
                h = _hash(c[..., 0], c[..., 1], c[..., 2], seed)
                q = c + np.stack([(h & 1023) / 1023, (h >> 10 & 1023) / 1023, (h >> 20 & 1023) / 1023], -1)
                d = np.sqrt(np.sum((q - p) ** 2, -1))
                who = np.where(d < best, (h >> 7 & 255) / 255, who)
                best = np.minimum(best, d)
    return best, who


def smooth(a, b, x):
    t = np.clip((x - a) / (b - a), 0, 1)
    return t * t * (3 - 2 * t)


def unit(v):
    return v / np.maximum(np.linalg.norm(v, axis=-1, keepdims=True), 1e-9)


def srgb(x):
    x = np.clip(x, 0, None)
    return np.where(x < 0.0031308, x * 12.92, 1.055 * np.maximum(x, 1e-9) ** (1 / 2.4) - 0.055)


def mesh_file(name, pos, nor, tan, hand, uv, tri):
    """vertices: position, normal, tangent (x hand), uv in texels; then the triangles"""
    v = np.concatenate([pos, nor, tan, hand[:, None], uv], 1).astype("<f4")
    head = np.array([len(v), len(tri)], "<u4")
    with open(os.path.join(MODEL, name), "wb") as f:
        f.write(head.tobytes()), f.write(v.tobytes()), f.write(np.asarray(tri, "<u2").tobytes())
        if len(tri) & 1:
            f.write(b"\0\0")
    print(f"{name}: {len(v)} vertices, {len(tri)} triangles")


def order(tri, size=24):
    """Triangles in an order that uses vertices again soon (Forsyth, simplified)"""
    tri = [tuple(int(i) for i in t) for t in tri]
    by = {}
    for n, t in enumerate(tri):
        for i in t:
            by.setdefault(i, set()).add(n)
    left, cache, out = set(range(len(tri))), [], []
    while left:
        cand = {n for i in cache for n in by[i]} or {min(left)}
        def score(n):
            s = 0
            for i in tri[n]:
                if i in cache:
                    s += 1.0 - cache.index(i) / size * 0.7
                s += 1.2 / len(by[i]) ** 0.5
            return s
        n = max(cand, key=lambda n: (score(n), -n))
        left.discard(n)
        out.append(tri[n])
        for i in tri[n]:
            by[i].discard(n)
            if i in cache:
                cache.remove(i)
            cache.insert(0, i)
        del cache[size:]
    return np.array(out)
