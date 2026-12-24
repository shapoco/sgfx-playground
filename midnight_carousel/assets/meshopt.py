"""Orders the triangles of a glb so that few vertices are computed twice (the renderer keeps the
last ones in a direct-mapped cache), merges equal vertices and numbers them in the order of use."""
import json, struct
import numpy as np
SIZE = {5120: 'i1', 5121: 'u1', 5122: '<i2', 5123: '<u2', 5125: '<u4', 5126: '<f4'}
DIM = {'SCALAR': 1, 'VEC2': 2, 'VEC3': 3, 'VEC4': 4, 'MAT4': 16}
def optimize(src, dst, window=28):
    b = open(src, 'rb').read(); n = struct.unpack('<I', b[12:16])[0]; j = json.loads(b[20:20 + n]); bin_ = bytearray(b[28 + n:])
    def view(a):
        a = j['accessors'][a]; v = j['bufferViews'][a['bufferView']]; t = np.dtype(SIZE[a['componentType']]); d = DIM[a['type']]
        assert v.get('byteStride', t.itemsize * d) == t.itemsize * d
        return np.frombuffer(bin_, t, a['count'] * d, v.get('byteOffset', 0) + a.get('byteOffset', 0)).reshape(a['count'], d)
    for m in j['meshes']:
        for p in m['primitives']:
            names = list(p['attributes']); at = [view(p['attributes'][k]) for k in names]; ix = view(p['indices'])[:, 0]
            # equal to what the packed format keeps
            q = [np.round(np.asarray(a, float) * (90 if k == 'NORMAL' else 4000 if k in ('POSITION', 'TEXCOORD_0') else 255 if a.dtype.kind == 'f' else 1)) for k, a in zip(names, at)]
            _, first, inv = np.unique(np.hstack(q), axis=0, return_index=True, return_inverse=True); inv = np.ravel(inv)
            tris = [tuple(t) for t in inv[ix].reshape(-1, 3)]; uses = {}
            for i, t in enumerate(tris):
                for v in t: uses.setdefault(v, set()).add(i)
            left = set(range(len(tris))); order = []; num = {}; new = []
            while left:
                recent = new[-window:]; pool = {i for v in recent for i in uses[v]}
                def cost(i):   # new vertices, then those about to leave the cache, then nearly finished ones
                    t = tris[i]; age = [len(new) - num[v] if v in num else 0 for v in t]
                    return (sum(v not in num or len(new) - num[v] > 60 for v in t), -max(age), sum(len(uses[v]) for v in t))
                i = min(pool, key=cost) if pool else min(left, key=lambda i: (sum(len(uses[v]) for v in tris[i]), i))
                left.discard(i); order.append(i)
                for v in tris[i]:
                    uses[v].discard(i)
                    if v not in num: num[v] = len(new); new.append(v)
            for a in at: a[:len(new)] = a[first[new]].copy()
            view(p['indices'])[:, 0] = [num[v] for i in order for v in tris[i]]
            for k in names: j['accessors'][p['attributes'][k]]['count'] = len(new)
            print(src.split('/')[-1], len(tris), 'triangles', len(at[0]), '->', len(new), 'vertices')
    js = json.dumps(j).encode(); js += b' ' * (-len(js) % 4)
    open(dst, 'wb').write(b[:8] + struct.pack('<I', 28 + len(js) + len(bin_)) + struct.pack('<II', len(js), 0x4E4F534A) + js + struct.pack('<II', len(bin_), 0x004E4942) + bytes(bin_))
