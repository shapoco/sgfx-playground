"""Shared by the generators of models: distance functions, meshes from them, light, cubes."""
import bpy, bmesh
import numpy as np


def capsule(p, a, b, ra, rb):
    a, b = np.array(a, float), np.array(b, float)
    d = b - a
    t = np.clip(((p - a) @ d) / (d @ d), 0, 1)
    return np.linalg.norm(p - a - t[..., None] * d, axis=-1) - (ra + (rb - ra) * t)


def smin(a, b, k):
    h = np.clip(0.5 + 0.5 * (b - a) / k, 0, 1)
    return b + (a - b) * h - k * h * (1 - h)


def grad(f, p, e=0.05):
    g = np.stack([f(p + np.eye(3)[i] * e) - f(p - np.eye(3)[i] * e) for i in range(3)], -1)
    return g / np.maximum(np.linalg.norm(g, axis=-1, keepdims=True), 1e-9)


def nets(f, lo, hi, h):
    n = np.ceil((np.array(hi) - lo) / h).astype(int) + 1
    g = np.stack(np.meshgrid(*[lo[i] + h * np.arange(n[i]) for i in range(3)], indexing="ij"), -1)
    v = f(g)
    acc, cnt = np.zeros(tuple(n - 1) + (3,)), np.zeros(tuple(n - 1))
    corners = [(i, j, k) for i in (0, 1) for j in (0, 1) for k in (0, 1)]
    at = lambda c: v[c[0]:n[0] - 1 + c[0], c[1]:n[1] - 1 + c[1], c[2]:n[2] - 1 + c[2]]
    for a in corners:
        for ax in range(3):
            if a[ax]:
                continue
            b = list(a); b[ax] = 1
            va, vb = at(a), at(tuple(b))
            m = (va < 0) != (vb < 0)
            t = np.where(m, va / np.where(m, va - vb, 1), 0)
            for i in range(3):
                acc[..., i] += m * (a[i] + (t if i == ax else 0))
            cnt += m
    ids = -np.ones(cnt.shape, int)
    idx = np.argwhere(cnt > 0)
    ids[tuple(idx.T)] = np.arange(len(idx))
    verts = lo + h * (idx + acc[tuple(idx.T)] / cnt[tuple(idx.T)][:, None])
    faces = []
    for ax in range(3):
        u, w = (ax + 1) % 3, (ax + 2) % 3
        s0 = [slice(1, n[i] - 1) for i in range(3)]; s1 = list(s0)
        s0[ax], s1[ax] = slice(0, n[ax] - 1), slice(1, n[ax])
        a, b = v[tuple(s0)] < 0, v[tuple(s1)] < 0
        for e in np.argwhere(a != b):
            c = e + 1; c[ax] = e[ax]
            q = []
            for du, dw in ((1, 1), (0, 1), (0, 0), (1, 0)):
                k = c.copy(); k[u] -= du; k[w] -= dw
                q.append(ids[tuple(k)])
            faces.append(q if a[tuple(e)] else q[::-1])
    return verts, faces


def decimate(verts, faces, tris):
    me = bpy.data.meshes.new("m")
    me.from_pydata(verts.tolist(), [], faces)
    ob = bpy.data.objects.new("m", me)
    bpy.context.collection.objects.link(ob)
    bpy.context.view_layer.objects.active = ob
    md = ob.modifiers.new("d", "DECIMATE")
    md.ratio = tris / (2 * len(faces))
    e = ob.evaluated_get(bpy.context.evaluated_depsgraph_get()).to_mesh()
    bm = bmesh.new(); bm.from_mesh(e); bmesh.ops.triangulate(bm, faces=bm.faces)
    v = np.array([x.co[:] for x in bm.verts]); f = np.array([[x.index for x in t.verts] for t in bm.faces])
    return v, f


def onto(f, v, level=0.0, n=4):
    for _ in range(n):
        v = v - (f(v) - level)[:, None] * grad(f, v)
    return v




DIRS = [(1, 0, 0), (-1, 0, 0), (0, 1, 0), (0, -1, 0), (0, 0, 1), (0, 0, -1)]


def write(path, name, S, ORG, V, F, L, KIND, VT, W, CV, CF, CT, cells):
    """The header of a model (app/model.hpp). Lengths are stored in 1/32000 of its size."""
    unit = max(np.abs(V).max() if len(V) else 0, np.abs(CV).max() if len(CV) else 0, 1e-3) / 32000
    if name == "HAND":
        unit = 0.001
    q = lambda x: int(np.clip(round(float(x) * 255), 0, 255))
    qt = lambda x: 255 if x > 5 else int(np.clip(round(float(x) * 120), 0, 254))
    mm = lambda p: "{%d, %d, %d}" % tuple(int(round(x / unit)) for x in p)
    with open(path, "w") as f:
        w = f.write
        w("// Made by assets/: do not edit\n#ifndef %s_MODEL_HPP\n#define %s_MODEL_HPP\n#include \"model.hpp\"\n\nnamespace demo {\n" % (name, name))
        def arr(ty, n, rows):
            w("inline constexpr %s %s_%s[] = {\n" % (ty, name, n))
            for i in range(0, max(len(rows), 1), 6):
                w(" " + "".join(" " + r + "," for r in (rows[i:i + 6] or ["{}"])) + "\n")
            w("};\n")
        arr("ModelVert", "VERT", ["{%s, %d, %d, %d, %d, %d, %d}" % (mm(V[i]), q(L[i, 0]), q(L[i, 1]), q(L[i, 2]), KIND[i], qt(VT[i]), q(W[i])) for i in range(len(V))])
        arr("uint16_t", "TRI", ["%d, %d, %d" % tuple(t) for t in F])
        arr("ModelCore", "CORE", ["{%s, %d}" % (mm(CV[i]), qt(CT[i])) for i in range(len(CV))])
        arr("uint16_t", "CORE_TRI", ["%d, %d, %d" % tuple(t) for t in CF])
        for l in range(3):
            arr("ModelCell", "CELLS%d" % l, ["{%d, %d, %d, %d, %d, %d, %d, %d}" % (c[0], c[1], c[2], c[3], qt(c[4]), qt(c[5]), q(c[6]), q(c[7])) for c in cells[l]])
        w("inline constexpr Model %s = {%.5ff, %.8gf, {%.5ff, %.5ff, %.5ff}, %d, %d, %d, %d,\n    %s_VERT, %s_TRI, %s_CORE, %s_CORE_TRI, {%d, %d, %d}, {%s_CELLS0, %s_CELLS1, %s_CELLS2}};\n" % (
            name, S, unit, *ORG, len(V), len(F), len(CV), len(CF), name, name, name, name, *[len(c) for c in cells], name, name, name))
        w("}  // namespace demo\n\n#endif\n")


def box(p, c, h, r=0.0):
    q = np.abs(p - np.array(c, float)) - (np.array(h, float) - r)
    return np.linalg.norm(np.maximum(q, 0), axis=-1) + np.minimum(q.max(-1), 0) - r


def ellipsoid(p, c, r):
    r = np.array(r, float)
    q = (p - np.array(c, float)) / r
    k = np.linalg.norm(q, axis=-1)
    return (k - 1) * r.min()


def occlusion_of(f, size):
    def g(p, n):
        o = np.zeros(len(p))
        for h, w in ((0.3, 0.9), (0.8, 0.6), (1.6, 0.35), (3.0, 0.18)):
            o += w * np.clip(h * size - f(p + n * h * size), 0, h * size) / (h * size)
        return np.clip(1 - o * 0.75, 0.05, 1)
    return g


def cubes(f, when, light, S, ORG, DIM, near=0.12, merge=(0.42, 0.40), least=(3, 3), jitter=0.05):
    """The cells of f < near at three sizes, as model.hpp has them. light(p, n): (glow, rim, amb)"""
    g = np.stack(np.meshgrid(*[np.arange(n) for n in DIM], indexing="ij"), -1)
    P = np.array(ORG) + (g + 0.5) * S
    rng = np.random.default_rng(3)
    occ = [f(P) < near]
    T = [np.where(occ[0], np.maximum(when(P) + jitter * (rng.random(P.shape[:3]) - 0.5), 0), 0)]
    for l in (1, 2):
        s = tuple(d >> l for d in DIM)
        blk = lambda a: a.reshape(s[0], 2, s[1], 2, s[2], 2).transpose(0, 2, 4, 1, 3, 5).reshape(s + (8,))
        b, t = blk(occ[-1]), blk(T[-1])
        occ.append(b.sum(-1) >= least[l - 1])
        T.append(np.where(occ[-1], np.where(b, t, 0).max(-1) + merge[l - 1], 0))
    cells = []
    for l in range(3):
        o, size, pad = occ[l], S * (1 << l), np.pad(occ[l], 1)
        end = np.full(o.shape, 9.0)
        if l < 2:
            up = np.where(occ[l + 1], T[l + 1], 9.0)
            for ax in range(3):
                up = np.repeat(up, 2, ax)
            end = up
        idx = np.argwhere(o)
        mask = sum((~pad[tuple((idx + 1 + d).T)]).astype(int) << k for k, d in enumerate(DIRS))
        idx, mask = idx[mask != 0], mask[mask != 0]
        pos = np.array(ORG) + (idx + 0.5) * size
        n = grad(f, pos + 1e-3, 0.05 * S)
        q = pos + n * np.clip(-f(pos), 0, size)[:, None]
        glow, _, amb = light(q + n * size * 0.3, n)
        cells.append(sorted([(*i, m, T[l][tuple(i)], end[tuple(i)], a, b) for i, m, a, b in zip(idx, mask, glow, amb)], key=lambda c: c[4]))
    return cells
