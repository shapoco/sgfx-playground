"""How much of the surroundings each texel of the sanpo sees, a quarter of the texels per process:
blender --background --factory-startup --python sanpo_light.py -- PART"""
import os, sys
import numpy as np
from mathutils import Vector
from mathutils.bvhtree import BVHTree

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
from sanpo_texels import texels
part = int(sys.argv[-1])
m = np.load(os.path.join(HERE, "out", "sanpo_mesh.npz"))
who, P, N = texels(m)
tree = BVHTree.FromPolygons([tuple(v) for v in m["pos"].reshape(-1, 3)], [(3 * i, 3 * i + 1, 3 * i + 2) for i in range(len(m["pos"]))], epsilon=0.0)
RAYS, REACH = 32, 4.5
i = np.arange(RAYS) + 0.5                                # cosine weighted
r, a = np.sqrt(i / RAYS), i * 2.399963
D = np.stack([r * np.cos(a), r * np.sin(a), np.sqrt(1 - r * r)], -1)
rng = np.random.default_rng(part)
out = np.zeros(who.shape)
ys, xs = np.nonzero(who >= 0)
for y, x in zip(ys[part::4], xs[part::4]):
    n = N[y, x]
    t = np.cross(n, [1, 0, 0] if abs(n[0]) < .7 else [0, 1, 0])
    t /= np.linalg.norm(t)
    b = np.cross(n, t)
    c, s = np.cos(k := rng.uniform(0, 6.3)), np.sin(k)
    way = (D[:, :1] * c - D[:, 1:2] * s) * t + (D[:, :1] * s + D[:, 1:2] * c) * b + D[:, 2:] * n
    o = Vector(P[y, x] + n * 0.02)
    seen = 0.0
    for w in way:
        d = tree.ray_cast(o, Vector(w), REACH)[3]
        seen += 1.0 if d is None else (d / REACH) ** 2 + 0.18   # (what is met is wood, not black)
    out[y, x] = min(seen / RAYS, 1)
np.save(os.path.join(HERE, "out", f"sanpo_light{part}.npy"), out)
