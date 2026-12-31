"""The texels of the sanpo's texture: which triangle covers each, and where on the sanpo it lies"""
import numpy as np

SIZE = 768


def texels(m):
    """triangle (-1: none), place and normal of every texel; the islands are 3 texels larger than they are"""
    pos, nor, uv = m["pos"], m["nor"], m["uv"] * SIZE
    who = np.full((SIZE, SIZE), -1)
    P, N = np.zeros((SIZE, SIZE, 3)), np.zeros((SIZE, SIZE, 3))
    far = np.full((SIZE, SIZE), 1e9)
    for t in range(len(uv)):
        a, b, c = uv[t]
        lo, hi = np.floor(uv[t].min(0) - 3).astype(int), np.ceil(uv[t].max(0) + 3).astype(int)
        lo, hi = np.maximum(lo, 0), np.minimum(hi, SIZE)
        x, y = np.meshgrid(np.arange(lo[0], hi[0]) + .5, np.arange(lo[1], hi[1]) + .5)
        det = (b[0] - a[0]) * (c[1] - a[1]) - (c[0] - a[0]) * (b[1] - a[1])
        if abs(det) < 1e-9:
            continue
        w1 = ((x - a[0]) * (c[1] - a[1]) - (c[0] - a[0]) * (y - a[1])) / det
        w2 = ((b[0] - a[0]) * (y - a[1]) - (x - a[0]) * (b[1] - a[1])) / det
        w = np.stack([1 - w1 - w2, w1, w2], -1)
        k = np.clip(w, 0, None)
        k /= k.sum(-1, keepdims=True)
        q = k @ uv[t]
        d = np.hypot(q[..., 0] - x, q[..., 1] - y)
        box = (slice(lo[1], hi[1]), slice(lo[0], hi[0]))
        at = (d < 3) & (d < far[box])
        far[box] = np.where(at, d, far[box])
        who[box] = np.where(at, t, who[box])
        P[box] = np.where(at[..., None], k @ pos[t], P[box])
        N[box] = np.where(at[..., None], k @ nor[t], N[box])
    return who, P, N / np.maximum(np.linalg.norm(N, axis=-1, keepdims=True), 1e-9)
