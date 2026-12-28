"""The growth inside the computer: cubes only, in the order they divide.
  blender -b --factory-startup --python make_tumor.py -- ../app/tumor_model.hpp"""
import os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import numpy as np
import lib
S, N = 1.0, 16
ORG = np.array([-8.5, -8.5, -8.5])
g = np.stack(np.meshgrid(*[np.arange(N)] * 3, indexing="ij"), -1)
P = ORG + (g + 0.5) * S
rng = np.random.default_rng(8)
LOBES = [((0, 0, 0), 4.2, 0.0), ((3.2, 1.8, 1.0), 3.0, 0.22), ((-3.0, 2.2, 0.6), 2.9, 0.30), ((-1.2, -3.4, 1.4), 3.0, 0.26), ((2.6, -2.2, 2.8), 2.6, 0.38), ((-0.6, 3.8, 2.6), 2.5, 0.42), ((0, 0.4, 4.2), 2.5, 0.34)]
T = np.full((N,) * 3, 99.0)
for c, r, t0 in LOBES:
    d = np.linalg.norm(P - np.array(c), axis=-1)
    T = np.where(d < r, np.minimum(T, 0.02 + t0 + d * 0.105), T)
T = np.where(T < 90, T + rng.uniform(0, 0.09, T.shape), T)
T[8, 8, 8] = 0.0
occ = [T < 90]; TS = [np.where(occ[0], T, 0)]
for l in (1, 2):
    n = N >> l
    blk = lambda a: a.reshape(n, 2, n, 2, n, 2).transpose(0, 2, 4, 1, 3, 5).reshape(n, n, n, 8)
    b, t = blk(occ[-1]), blk(TS[-1])
    occ.append(b.sum(-1) >= (6 if l == 1 else 7))
    TS.append(np.where(occ[-1], np.where(b, t, 0).max(-1) + (0.16 if l == 1 else 0.22), 0))
cells = []
for l in range(3):
    o, t = occ[l], TS[l]
    pt = np.pad(np.where(o, t, 99.0), 1, constant_values=99.0)
    hid = np.max([np.roll(pt, tuple(-x for x in d), (0, 1, 2)) for d in lib.DIRS], 0)[1:-1, 1:-1, 1:-1] + 0.05
    end = np.where(hid > 50, 9.0, hid)
    if l < 2:
        up = np.where(occ[l + 1], TS[l + 1], 9.0)
        for ax in range(3):
            up = np.repeat(up, 2, ax)
        end = np.minimum(end, up)
    out = []
    for i in np.argwhere(o):
        m = sum((not (o[tuple(np.clip(i + d, 0, o.shape[0] - 1))] and (0 <= i + d).all() and (i + d < o.shape[0]).all())) << k for k, d in enumerate(lib.DIRS))
        tm, e = t[tuple(i)], end[tuple(i)]
        if e > tm:
            depth = np.linalg.norm(ORG + (i + 0.5) * (1 << l)) / 8
            # (64: not all its neighbors are there from the start)
            out.append((*i, 63, tm, e, 0.3, min(1, 0.35 + 0.65 * depth)))
    out.sort(key=lambda c: c[4])
    cells.append(out)
none = np.zeros((0, 3))
lib.write(sys.argv[-1], "TUMOR", S, ORG, none, np.zeros((0, 3), int), none, [], [], [], none, np.zeros((0, 3), int), [], cells)
with open(sys.argv[-1]) as f:
    h = f.read()
t0 = np.where(occ[0], np.clip(np.round(TS[0] * 120), 0, 254), 255).astype(int).ravel()
grid = "// When each cell of the smallest size is taken, [x][y][z]\ninline constexpr uint8_t TUMOR_TIME[%d] = {%s};\n" % (len(t0), ", ".join(map(str, t0)))
with open(sys.argv[-1], "w") as f:
    f.write(h.replace("}  // namespace demo", grid + "}  // namespace demo"))
print("cells", [len(c) for c in cells], "last", max(c[4] for c in cells[2]) if cells[2] else 0)
