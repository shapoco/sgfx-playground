"""The carousel horse: sculpted from distance functions, reduced to a few hundred
triangles, painted by a Cycles bake, rigged and animated. Run in assets/:
  blender -b --factory-startup --python horse.py -- OUT_DIR
Writes horse.glb (LOD 0, skin, animations), horse_mid.glb, horse_far.glb, *_coat0..3.png, and preview_*.png with --preview
"""
import bpy, sys, math, os
import numpy as np
from mathutils import Matrix, Vector

OUT = sys.argv[sys.argv.index('--') + 1]
PREVIEW = '--preview' in sys.argv
os.makedirs(OUT, exist_ok=True)
bpy.ops.wm.read_factory_settings(use_empty=True)
scene = bpy.context.scene

# --- the shape ---------------------------------------------------------------
H = 0.0135
lo = np.array([-1.50, -0.44, -0.10]); hi = np.array([1.62, 0.44, 2.30])
dims = np.ceil((hi - lo) / H).astype(int)
ax = [lo[i] + H * np.arange(dims[i]) for i in range(3)]
X, Y, Z = np.meshgrid(*[a.astype(np.float32) for a in ax], indexing='ij')

def cone(x, y, z, a, b, ra, rb, ys=1.0):
    ax_, ay, az = a; bx, by, bz = b
    d = np.array([bx - ax_, (by - ay) / ys, bz - az]); l2 = float(d @ d) + 1e-9
    px, py, pz = x - ax_, (y - ay) / ys, z - az
    t = np.clip((px * d[0] + py * d[1] + pz * d[2]) / l2, 0, 1)
    return np.sqrt((px - t * d[0]) ** 2 + (py - t * d[1]) ** 2 + (pz - t * d[2]) ** 2) - (ra + (rb - ra) * t)

def smin(a, b, k):
    h = np.maximum(k - np.abs(a - b), 0) / k
    return np.minimum(a, b) - h * h * k * 0.25

def chain(f, x, y, z, pts, k, ys=1.0):
    for (p, r), (q, s) in zip(pts, pts[1:]):
        f = smin(f, cone(x, y, z, p, q, r, s, ys), k)
    return f

LEG = {
    'F': [((0.47, .15, 1.16), .165), ((0.42, .155, .90), .098), ((0.46, .15, .53), .055),
          ((0.45, .15, .19), .040), ((0.50, .15, .075), .052)],
    'H': [((-0.58, .15, 1.20), .235), ((-0.46, .165, .90), .135), ((-0.76, .155, .56), .056),
          ((-0.70, .15, .19), .043), ((-0.65, .15, .075), .054)],
}
def hoof(x, y, z, cx, cy):
    r = np.sqrt((x - cx - (0.075 - z) * 0.35) ** 2 + (y - cy) ** 2)
    return np.maximum(r - (0.074 - z * 0.25), np.maximum(z - 0.085, -z)) 

def body_sdf(x, y, z):
    f = cone(x, y, z, (-0.52, 0, 1.24), (0.38, 0, 1.22), .285, .295, .88)
    f = smin(f, cone(x, y, z, (-0.62, 0, 1.31), (-0.42, 0, 1.33), .255, .23, .95), .12)
    f = smin(f, cone(x, y, z, (0.50, 0, 1.17), (0.58, 0, 1.30), .235, .20, .95), .12)
    f = smin(f, cone(x, y, z, (0.12, 0, 1.46), (0.42, 0, 1.52), .06, .09, .8), .14)
    ay = np.abs(y)
    for k in 'FH':
        f = chain(f, x, ay, z, LEG[k], .075)
        # knees, hocks, fetlocks
        for j, r in ((2, .064), (3, .052)):
            p = LEG[k][j][0]
            f = smin(f, cone(x, ay, z, p, (p[0] + .012, p[1], p[2] - .03), r, r * .9), .03)
    # neck: a proud arch
    f = chain(f, x, y, z, [((0.50, 0, 1.36), .235), ((0.76, 0, 1.62), .175), ((0.90, 0, 1.86), .125),
                           ((1.00, 0, 1.98), .098)], .13, .62)
    # head
    f = smin(f, cone(x, y, z, (1.02, 0, 1.97), (1.16, 0, 1.82), .105, .110, .72), .06)
    f = smin(f, cone(x, y, z, (1.14, 0, 1.80), (1.36, 0, 1.56), .096, .056, .72), .05)
    f = smin(f, cone(x, y, z, (1.37, 0, 1.555), (1.41, 0, 1.51), .062, .050, .85), .03)
    f = smin(f, cone(x, ay, z, (1.12, .062, 1.885), (1.15, .062, 1.865), .026, .022), .02)   # brow
    f = smin(f, cone(x, ay, z, (0.985, .045, 2.05), (1.005, .058, 2.185), .036, .008, .7), .02)  # ears
    return f

def hair_sdf(x, y, z):
    f = np.full_like(x, 9.0)
    crest = [((1.06, 2.075), .045), ((0.98, 2.10), .060), ((0.86, 2.03), .070), ((0.74, 1.90), .075),
             ((0.63, 1.76), .075), ((0.52, 1.64), .060), ((0.42, 1.57), .035)]
    f = chain(f, x, y, z, [((p[0], 0, p[1]), r) for p, r in crest], .05, .55)
    # locks blown back, falling on both sides
    for i, ((cx, cz), r) in enumerate(crest[1:-1]):
        for s in (1, -1):
            w = 0.5 + 0.5 * math.sin(i * 2.4 + s)
            a = (cx, s * .03, cz); b = (cx - .10 - .05 * w, s * (.115 + .02 * w), cz - .13)
            c = (cx - .21 - .08 * w, s * (.150 + .03 * w), cz - .20 - .06 * w)
            f = chain(f, x, y, z, [(a, .052), (b, .044), (c, .010)], .03)
    f = chain(f, x, y, z, [((1.05, 0, 2.08), .040), ((1.14, .01, 2.03), .034), ((1.20, .02, 1.92), .008)], .03)  # forelock
    # tail: high, then a long sweep
    t = [((-0.84, 0, 1.46), .050), ((-0.98, 0, 1.50), .075), ((-1.12, 0, 1.38), .100), ((-1.21, 0, 1.14), .115),
         ((-1.24, 0, .88), .100), ((-1.32, 0, .66), .055), ((-1.43, 0, .54), .008)]
    f = chain(f, x, y, z, t, .06, .72)
    for s in (1, -1):
        f = chain(f, x, y, z, [((-1.10, s * .05, 1.34), .05), ((-1.17, s * .10, .98), .05),
                               ((-1.18, s * .09, .72), .035), ((-1.27, s * .10, .56), .006)], .04)
    return f

def strands(x, y, z):          # along the flow of the tail and of the mane
    ph = np.where(x < -.7, x * 52 + np.abs(y) * 60 + z * 14, x * 40 - z * 56 + np.abs(y) * 22)
    return ph + 1.3 * np.sin(ph * .37)

def tack_sdf(x, y, z, body):
    ay = np.abs(y)
    # blanket: a shell over the back, its hem in scallops
    hem = 0.98 + 0.045 * np.abs(np.cos((x + .06) * 11.0))
    blanket = np.maximum(body - .022, np.maximum(np.abs(x + .06) - .36, hem - z))
    seat = cone(x, y, z, (-0.22, 0, 1.575), (0.14, 0, 1.575), .085, .080, 1.35)
    seat = smin(seat, cone(x, ay, z, (-0.30, .0, 1.66), (-0.30, .10, 1.62), .055, .045), .06)
    seat = smin(seat, cone(x, y, z, (0.19, 0, 1.64), (0.23, 0, 1.73), .050, .034), .06)
    flap = np.maximum(body - .040, np.maximum(np.sqrt((x + .03) ** 2 + ((z - 1.36) * .62) ** 2) - .17, 1.10 - z))
    seat = smin(seat, flap, .03)
    # straps: breast, crupper, bridle
    strap = np.maximum(body - .022, np.maximum(np.abs(z - 1.24 - (x - .6) * .35) - .034, np.maximum(.30 - x, 1.06 - z)))
    crup = np.maximum(body - .020, np.maximum(np.abs(z - 1.36 + (x + .7) * .25) - .028, x + .40))
    d1 = (x - 1.27) * .70 - (z - 1.665) * .72      # along the head
    nose = np.maximum(body - .016, np.abs(d1) - .017)
    d2 = (x - 1.07) * .70 - (z - 1.93) * .72
    cheek = np.maximum(body - .016, np.maximum(np.abs(d2) - .017, 1.0 - x))
    ck = np.maximum(body - .014, np.maximum(np.abs((x - 1.17) * .72 + (z - 1.80) * .70) - .013,
                                            np.maximum(-d2, d1)))
    straps = np.minimum(np.minimum(np.minimum(strap, crup), np.minimum(nose, cheek)), ck)
    return blanket, seat, straps

body = body_sdf(X, Y, Z)
hooves = np.minimum(hoof(X, np.abs(Y), Z, .505, .15), hoof(X, np.abs(Y), Z, -.645, .15))
hair = hair_sdf(X, Y, Z)
carved = hair - .006 * np.sin(strands(X, Y, Z))
bl, se, st = tack_sdf(X, Y, Z, body); SEAT = se
F = smin(smin(body, hooves, .02), carved, .035)
F = np.minimum(np.minimum(np.minimum(F, bl), se), st)

# --- surface nets ------------------------------------------------------------
def surface_nets(F):
    s = F < 0
    nx, ny, nz = F.shape
    c = [(i, j, k) for i in (0, 1) for j in (0, 1) for k in (0, 1)]
    cs = [s[i:nx - 1 + i, j:ny - 1 + j, k:nz - 1 + k] for i, j, k in c]
    n = sum(a.astype(np.int8) for a in cs)
    act = (n > 0) & (n < 8)
    I = np.argwhere(act)
    vals = np.stack([F[I[:, 0] + i, I[:, 1] + j, I[:, 2] + k] for i, j, k in c], 1)
    P = np.zeros((len(I), 3)); W = np.zeros(len(I))
    for a in range(8):
        for b in range(a + 1, 8):
            d = [abs(c[a][m] - c[b][m]) for m in range(3)]
            if sum(d) != 1: continue
            m = (vals[:, a] < 0) != (vals[:, b] < 0)
            t = np.where(m, vals[:, a] / np.where(m, vals[:, a] - vals[:, b], 1), 0)
            p = np.array(c[a]) + t[:, None] * (np.array(c[b]) - np.array(c[a]))
            P += p * m[:, None]; W += m
    V = lo + H * (I + P / W[:, None])
    idx = -np.ones(act.shape, int); idx[tuple(I.T)] = np.arange(len(I))
    faces = []
    for axis in range(3):
        u, v = [(1, 2), (2, 0), (0, 1)][axis]
        sl0 = [slice(None)] * 3; sl1 = [slice(None)] * 3
        sl0[axis] = slice(0, -1); sl1[axis] = slice(1, None)
        a, b = s[tuple(sl0)], s[tuple(sl1)]
        for flip, m in ((False, a & ~b), (True, ~a & b)):
            E = np.argwhere(m)
            ok = (E[:, u] > 0) & (E[:, v] > 0) & (E[:, u] < F.shape[u] - 1) & (E[:, v] < F.shape[v] - 1)
            E = E[ok]
            q = []
            for du, dv in ((0, 0), (1, 0), (1, 1), (0, 1)):
                e = E.copy(); e[:, u] -= du; e[:, v] -= dv
                q.append(idx[tuple(e.T)])
            q = np.stack(q, 1)
            faces.append(q[:, ::-1] if flip else q)
    return V, np.concatenate(faces)

V, Fc = surface_nets(F)
print('high poly', len(V), len(Fc))

# --- colors of the sculpture, by what is nearest --------------------------------
def at(V):
    x, y, z = [V[:, i].astype(np.float32) for i in range(3)]
    b = body_sdf(x, y, z)
    ho = np.minimum(hoof(x, np.abs(y), z, .505, .15), hoof(x, np.abs(y), z, -.645, .15))
    return x, y, z, b, ho, hair_sdf(x, y, z), tack_sdf(x, y, z, b)

PALETTES = [  # coat, muzzle/legs, hair, blanket, seat
    ((.86, .82, .76), (.52, .44, .42), (.93, .88, .78), (.42, .012, .03), (.20, .035, .02)),   # ivory, crimson
    ((.60, .34, .12), (.80, .68, .52), (.90, .80, .58), (.012, .05, .30), (.14, .03, .015)),   # palomino, royal blue
    ((.055, .05, .06), (.03, .028, .03), (.16, .15, .18), (.30, .01, .16), (.35, .06, .03)),   # black, magenta
    ((.50, .50, .55), (.20, .20, .23), (.88, .88, .92), (.01, .20, .13), (.18, .05, .02)),     # dapple grey, emerald
]
GOLD = np.array((.95, .56, .13)); LEATHER = np.array((.16, .035, .018))
rng = np.random.default_rng(4); DAPPLES = V[rng.integers(0, len(V), 320)].astype(np.float32)
def smooth(a, b, x): t = np.clip((x - a) / (b - a), 0, 1); return t * t * (3 - 2 * t)
def over(C, c, m): return C + (c - C) * np.clip(m, 0, 1)[:, None]

def paint(P):
    """The colors at the points P, for each of the palettes"""
    x, y, z, b, ho, ha, (bl, se, st) = at(P); ay = np.abs(y); n = len(P)
    part = np.stack([b, ho - .002, ha, bl, se, st], 1).argmin(1)
    d = np.full(n, 9.0, np.float32)
    for q in DAPPLES: d = np.minimum(d, ((P - q) ** 2).sum(1))
    d = np.clip(1 - np.sqrt(d) / .05, 0, 1) * 2 - .6
    leg = smooth(.66, .25, z); muzzle = smooth(1.24, 1.40, x) * (z > 1.3)
    s1 = np.sin(strands(x, y, z)); s2 = np.sin(strands(x, y, z) * 2.7 + 1)
    hem = 0.98 + 0.045 * np.abs(np.cos((x + .06) * 11.0)); edge = np.minimum(z - hem, .36 - np.abs(x + .06))
    # each strap: along it, and across from -1 to 1
    d1 = (x - 1.27) * .70 - (z - 1.665) * .72; d2 = (x - 1.07) * .70 - (z - 1.93) * .72; ck = (x - 1.17) * .72 + (z - 1.80) * .70
    bands = [(x + ay * .8, (z - 1.24 - (x - .6) * .35) / .034, (x > .28) & (x < .95) & (z > 1.0)), (x + ay * .5, (z - 1.36 + (x + .7) * .25) / .028, x < -.38),
             (ay * 1.3, d1 / .017, x > 1.1), (ay * 1.3, d2 / .017, (x > .98) & (np.abs(d2) < .03)), (d1, ck / .013, x > 1.0)]
    along = np.zeros(n); across = np.full(n, 9.0)
    for u, v, ok in bands:
        m = ok & (np.abs(v) < np.abs(across)); along = np.where(m, u, along); across = np.where(m, v, across)
    wide = np.where(x > .98, .017, .031)
    stud = np.sqrt((((along / (wide * 2.6)) % 1 - .5) * 2.6) ** 2 + across ** 2)
    out = []
    for k, pal in enumerate(PALETTES):
        coat, dark, hairc, blanket, seatc = [np.array(c) for c in pal]
        c = np.repeat(coat[None], n, 0); c = over(c, dark, np.maximum(leg * .85, muzzle * .8))
        c = c * (1 + (.17 if k == 3 else .035) * d)[:, None]
        C = c.copy()
        C[part == 1] = GOLD * .75
        C[part == 2] = (hairc * (.80 + .20 * s1 + .10 * s2)[:, None])[part == 2]
        # the cloth: a border of gold with a thin line inside it, a woven pattern, a row of lozenges
        weave = np.abs(((x + z) / .075) % 1 - .5) + np.abs(((x - z) / .075) % 1 - .5)
        bc = blanket * (.86 + .30 * (weave < .42))[:, None]
        line = np.maximum(edge < .034, (edge > .046) & (edge < .054))
        u = ((x + .06) / .12) % 1 - .5; w = (z - 1.13) / .12; dia = np.abs(u) + np.abs(w)
        orn = ((dia < .32) & (dia > .20)) | (dia < .09)
        rope = .82 + .18 * np.sin((x + z) * 220)
        bc = np.where((line | orn)[:, None], GOLD * np.where(edge < .034, rope, 1)[:, None], bc)
        C[part == 3] = bc[part == 3]
        # the saddle: leather, darker towards its rim, a gilded edge and a seam
        q = np.sqrt((x + .03) ** 2 + ((z - 1.36) * .62) ** 2)
        sc = seatc * (1.25 - .5 * smooth(.08, .17, q))[:, None]
        sc = np.where(((q > .155) & (z < 1.52))[:, None], GOLD * .9, sc)
        sc = np.where(((q > .136) & (q < .141) & (z < 1.52) & (np.sin(np.arctan2(z - 1.36, x + .03) * 60) > -.2))[:, None], GOLD * .6, sc)
        sc = np.where((np.abs(z - 1.655) < .010)[:, None], GOLD, sc)
        C[part == 4] = sc[part == 4]
        # straps: leather between two gilded edges, with studs
        tc = np.where((np.abs(across) > .62)[:, None], GOLD, LEATHER if k != 2 else np.array((.30, .02, .03)))
        tc = np.where((stud < .52)[:, None], GOLD * 1.05, tc)
        tc = np.where((np.abs(across) > 1.5)[:, None], c, tc)
        C[part == 5] = tc[part == 5]
        e = np.sqrt((x - 1.152) ** 2 + (z - 1.852) ** 2) + 9 * (ay < .04)
        C = over(C, np.array((.05, .03, .025)), smooth(.036, .027, e))
        C = over(C, np.array((.012, .008, .008)), smooth(.026, .022, e))
        C = over(C, np.array((.9, .9, .9)), smooth(.0075, .005, np.sqrt((x - 1.158) ** 2 + (z - 1.861) ** 2) + 9 * (ay < .04)))
        nos = np.sqrt((x - 1.425) ** 2 + (ay - .035) ** 2 + (z - 1.545) ** 2)
        C = over(C, np.array((.05, .02, .02)), smooth(.021, .014, nos))
        out.append(np.clip(C, 0, 1))
    return out

def make_mesh(name, V, F):
    me = bpy.data.meshes.new(name); me.from_pydata(V.tolist(), [], F.tolist()); me.update()
    ob = bpy.data.objects.new(name, me); scene.collection.objects.link(ob); return ob

def active(ob, *sel):
    bpy.ops.object.select_all(action='DESELECT')
    for o in sel: o.select_set(True)
    ob.select_set(True); bpy.context.view_layer.objects.active = ob

high = make_mesh('high', V, Fc)
high.data.polygons.foreach_set('use_smooth', np.ones(len(high.data.polygons), bool))
# --- low poly: the outline without the relief of the tack, which the bake paints ---
G = smin(smin(body, hooves, .02), hair, .05)
G = np.minimum(G, np.maximum(SEAT - .004, 1.42 - Z))
CV, CF = surface_nets(G)
clean = make_mesh('clean', CV, CF)
from mathutils.kdtree import KDTree
kd = KDTree(len(clean.data.vertices))
for i, v in enumerate(clean.data.vertices): kd.insert(v.co, i)
kd.balance(); CN = np.array([v.normal[:] for v in clean.data.vertices])
def soften(ob, tris):     # the normals of the sculpture around each vertex, instead of those of its few faces
    N = []
    for v in ob.data.vertices:
        near = [i for _, i, _ in kd.find_range(v.co, .9 / math.sqrt(tris))] or [kd.find(v.co)[1]]
        q = CN[near].sum(0); own = np.array(v.normal[:]); q = q / (np.linalg.norm(q) + 1e-6)
        q = q if q @ own > .2 else own
        N.append(q / (np.linalg.norm(q) + 1e-6))
    ob['normals'] = [float(c) for q in N for c in q]
def overlap(ob, n=256):   # the share of the texture that two faces would fight for
    uv = ob.data.uv_layers[0].data; C = np.zeros((n, n), int)
    for q in ob.data.polygons:
        a, b, c = [np.array(uv[i].uv[:]) * n for i in q.loop_indices]
        lo_, hi_ = np.floor(np.minimum(np.minimum(a, b), c)).astype(int), np.ceil(np.maximum(np.maximum(a, b), c)).astype(int)
        X_, Y_ = np.meshgrid(np.arange(max(lo_[0], 0), min(hi_[0], n)) + .5, np.arange(max(lo_[1], 0), min(hi_[1], n)) + .5)
        s = [(q_[0] - p_[0]) * (Y_ - p_[1]) - (q_[1] - p_[1]) * (X_ - p_[0]) for p_, q_ in ((a, b), (b, c), (c, a))]
        m = ((s[0] > 0) & (s[1] > 0) & (s[2] > 0)) | ((s[0] < 0) & (s[1] < 0) & (s[2] < 0))
        C[Y_[m].astype(int), X_[m].astype(int)] += 1
    return (C > 1).sum() / max(1, (C > 0).sum())
def decimated(name, tris):
    ob = clean.copy(); ob.data = clean.data.copy(); ob.name = name; scene.collection.objects.link(ob)
    g = ob.vertex_groups.new(name='keep')
    for v in ob.data.vertices:
        x, y, z = v.co
        w = .80 if z < .72 else (.80 if x > 1.05 else (.55 if x > .85 or x < -1.0 else .25))
        g.add([v.index], w, 'REPLACE')
    active(ob)
    ob.modifiers.new('tri', 'TRIANGULATE'); bpy.ops.object.modifier_apply(modifier='tri')
    for goal in (tris * 5, tris):
        m = ob.modifiers.new('dec', 'DECIMATE'); m.ratio = goal / len(ob.data.polygons)
        m.vertex_group = 'keep'; m.invert_vertex_group = True; m.vertex_group_factor = .5
        bpy.ops.object.modifier_apply(modifier='dec')
    ob.vertex_groups.clear()
    ob.data.validate(); ob.data.update()
    bpy.ops.object.shade_smooth()
    soften(ob, tris)
    print(name, len(ob.data.polygons), 'tris', len(ob.data.vertices), 'verts')
    # Few seams, for every seam doubles its vertices: a left and a right half, unfolded
    import bmesh
    bm = bmesh.new(); bm.from_mesh(ob.data); bm.faces.ensure_lookup_table()
    side = {f.index: f.normal.y for f in bm.faces}
    for _ in range(3):
        side = {f.index: side[f.index] + .5 * sum(side[g.index] for e in f.edges for g in e.link_faces if g is not f) / 3 for f in bm.faces}
    for e in bm.edges:
        e.seam = len(e.link_faces) != 2 or (side[e.link_faces[0].index] > 0) != (side[e.link_faces[1].index] > 0)
    bm.to_mesh(ob.data); bm.free()
    if not ob.data.uv_layers: ob.data.uv_layers.new(name='UVMap')
    bpy.ops.object.mode_set(mode='EDIT'); bpy.ops.mesh.select_all(action='SELECT')
    first = [e.use_seam for e in ob.data.edges]; tried = []
    def unfold(method, cut):
        bpy.ops.object.mode_set(mode='OBJECT')
        for e, s in zip(ob.data.edges, first):
            z0, z1 = [ob.data.vertices[i].co.z for i in e.vertices]; e.use_seam = s
        if cut:      # the legs apart
            low_ = [sum(ob.data.vertices[i].co.z for i in q.vertices) / 3 < cut for q in ob.data.polygons]
            faces = {}
            for q in ob.data.polygons:
                for k in q.edge_keys: faces.setdefault(k, []).append(low_[q.index])
            for e in ob.data.edges:
                if len(set(faces[e.key])) > 1: e.use_seam = True
        bpy.ops.object.mode_set(mode='EDIT'); bpy.ops.mesh.select_all(action='SELECT')
        bpy.ops.uv.unwrap(method=method, fill_holes=False, margin=.012)
        bpy.ops.uv.select_all(action='SELECT')
        bpy.ops.uv.average_islands_scale(); bpy.ops.uv.pack_islands(margin=.012)
        bpy.ops.object.mode_set(mode='OBJECT'); return overlap(ob)
    ways = [(m, c) for c in (0, .95, .80, 1.05) for m in ('ANGLE_BASED', 'CONFORMAL')]
    for way in ways:
        tried.append((unfold(*way), way))
        if tried[-1][0] < .0025: break
    else: unfold(*min(tried, key=lambda q: q[0])[1])
    print(name, 'overlap', [(round(float(o), 4), w) for o, w in tried])
    # The horse is seen from its side, so its length must run along the rows of the texture:
    # across them each pixel would be another line of the cache
    uv = ob.data.uv_layers[0].data; along = [0., 0.]
    for q in ob.data.polygons:
        L = list(q.loop_indices)
        for a, b in zip(L, L[1:] + L[:1]):
            dx = abs(ob.data.vertices[ob.data.loops[a].vertex_index].co.x - ob.data.vertices[ob.data.loops[b].vertex_index].co.x)
            for c in (0, 1): along[c] += dx * abs(uv[a].uv[c] - uv[b].uv[c])
    print(name, 'length along u, v', along)
    if along[1] > along[0]:
        for l in uv: l.uv = (l.uv[1], 1 - l.uv[0])
    ob.data.use_auto_smooth = True; ob.data.auto_smooth_angle = math.pi
    ob.data.normals_split_custom_set_from_vertices(np.array(ob['normals'][:]).reshape(-1, 3).tolist()); del ob['normals']
    return ob
LODS = [('horse', 940, 512), ('horse_mid', 420, 256), ('horse_far', 210, 128), ('horse_hero', 1750, 1024)]
lows = [decimated(n, t) for n, t, _ in LODS]
clean.hide_render = True; clean.hide_set(True)
low = lows[0]

# --- bake: which point of the sculpture is seen at each texel, and its crevices; the
# colors are then computed there, four per texel -----------------------------------
scene.render.engine = 'CYCLES'; scene.cycles.use_denoising = False
mat = bpy.data.materials.new('paint'); mat.use_nodes = True
nt = mat.node_tree; nt.nodes.clear()
geo = nt.nodes.new('ShaderNodeNewGeometry')
ao = nt.nodes.new('ShaderNodeAmbientOcclusion'); ao.samples = 6
em = nt.nodes.new('ShaderNodeEmission'); out = nt.nodes.new('ShaderNodeOutputMaterial')
nt.links.new(em.outputs[0], out.inputs['Surface'])
high.data.materials.append(mat)
lm = bpy.data.materials.new('coat'); lm.use_nodes = True; lt = lm.node_tree
texn = lt.nodes.new('ShaderNodeTexImage'); lt.nodes.active = texn
scene.render.bake.use_selected_to_active = True
scene.render.bake.cage_extrusion = .06; scene.render.bake.max_ray_distance = .16; scene.render.bake.margin = 8
imgs = []
for o in lows: o.hide_render = True
def bake(ob, size, source, samples):
    im = bpy.data.images.new('b', size, size, float_buffer=True); im.colorspace_settings.name = 'Non-Color'; texn.image = im
    for l in list(em.inputs['Color'].links): nt.links.remove(l)
    nt.links.new(source, em.inputs['Color']); scene.cycles.samples = samples
    active(ob, high); bpy.ops.object.bake(type='EMIT')
    a = np.array(im.pixels[:], np.float32).reshape(size, size, 4)[..., :3]; bpy.data.images.remove(im); return a
for ob, (name, _, size) in zip(lows, LODS):
    ob.hide_render = False
    ob.data.materials.clear(); ob.data.materials.append(lm)
    P = bake(ob, size * 2, geo.outputs['Position'], 1).reshape(-1, 3)
    used = np.abs(P).sum(1) > 1e-6
    ao.inputs['Distance'].default_value = .35; wide = bake(ob, size, ao.outputs['Color'], 48)[..., 0]
    ao.inputs['Distance'].default_value = .045; fine = bake(ob, size, ao.outputs['Color'], 32)[..., 0]
    shade = np.clip(.12 + .88 * wide, 0, 1) * np.clip(.35 + .65 * fine, 0, 1)
    # light that has bounced off the paint: shadows keep a warm tone
    shade = shade[..., None] ** np.array([.80, 1.0, 1.18])
    coats = paint(P[used])
    for k, c in enumerate(coats):
        A = np.zeros((size * size * 4, 3)); A[used] = c
        A = A.reshape(size, 2, size, 2, 3); W = used.reshape(size, 2, size, 2, 1).astype(float)
        A = (A * W).sum((1, 3)) / np.maximum(W.sum((1, 3)), 1) * shade
        # texels no ray found, and those around the islands: from their neighbors
        ok = (W.sum((1, 3))[..., 0] > 0) & (wide > .02); A[~ok] = 0; ok = ok.astype(float)
        for _ in range(24):
            sa, sw = np.zeros_like(A), np.zeros_like(ok)
            for dy, dx in ((0, 1), (0, -1), (1, 0), (-1, 0)): sa += np.roll(A * ok[..., None], (dy, dx), (0, 1)); sw += np.roll(ok, (dy, dx), (0, 1))
            new = (ok == 0) & (sw > 0); A[new] = sa[new] / sw[new][:, None]; ok[new] = 1
        A = np.where(A <= .0031308, A * 12.92, 1.055 * np.maximum(A, 1e-9) ** (1 / 2.4) - .055)
        im = bpy.data.images.new(f'{name}_coat{k}', size, size); im.pixels.foreach_set(np.concatenate([A, np.ones((size, size, 1))], 2).astype(np.float32).ravel())
        im.filepath_raw = f'{OUT}/{name}_coat{k}.png'; im.file_format = 'PNG'; im.save()
        if ob is low: imgs.append(im)
    print('painted', name, flush=True)
    ob.hide_render = True
low.hide_render = False
high.hide_render = True
texn.image = imgs[0]
bsdf = next(n for n in lt.nodes if n.type == 'BSDF_PRINCIPLED')
lt.links.new(texn.outputs['Color'], bsdf.inputs['Base Color'])
bsdf.inputs['Roughness'].default_value = .5

# --- the skeleton ----------------------------------------------------------------
arm = bpy.data.armatures.new('rig'); rig = bpy.data.objects.new('rig', arm); scene.collection.objects.link(rig)
active(rig); bpy.ops.object.mode_set(mode='EDIT')
def bone(n, a, b, parent=None):
    e = arm.edit_bones.new(n); e.head = a; e.tail = b; e.roll = 0
    if parent: e.parent = arm.edit_bones[parent]
bone('hips', (-.25, 0, 1.25), (-.72, 0, 1.30))
bone('chest', (-.10, 0, 1.25), (.48, 0, 1.24), 'hips')
bone('neck1', (.50, 0, 1.38), (.76, 0, 1.64), 'chest')
bone('neck2', (.76, 0, 1.64), (.99, 0, 1.98), 'neck1')
bone('head', (1.01, 0, 1.97), (1.40, 0, 1.53), 'neck2')
bone('tail1', (-.86, 0, 1.46), (-1.12, 0, 1.36), 'hips')
bone('tail2', (-1.12, 0, 1.36), (-1.23, 0, .95), 'tail1')
bone('tail3', (-1.23, 0, .95), (-1.40, 0, .55), 'tail2')
for s, sy in (('L', 1), ('R', -1)):
    for k, par in (('F', 'chest'), ('H', 'hips')):
        P = [Vector((p[0], p[1] * sy, p[2])) for p, r in LEG[k]]
        P[4].z = .0
        prev = par
        for j in range(4):
            bone(f'{k}{s}{j}', P[j], P[j + 1], prev); prev = f'{k}{s}{j}'
bpy.ops.object.mode_set(mode='OBJECT')
for ob in lows: active(rig, ob); bpy.ops.object.parent_set(type='ARMATURE_AUTO')
# saddle and blanket stay stiff with the chest
print('unweighted', sum(1 for v in low.data.vertices if not v.groups))

# --- motions -----------------------------------------------------------------------
rest = {b.name: b.matrix_local.to_3x3() for b in arm.bones}
def turn(name, deg, axis='Y'):
    r = rest[name]
    pb = rig.pose.bones[name]; pb.rotation_mode = 'QUATERNION'
    pb.rotation_quaternion = (r.inverted() @ Matrix.Rotation(math.radians(deg), 3, axis) @ r).to_quaternion()
def lift(v):
    pb = rig.pose.bones['hips']; pb.location = rest['hips'].inverted() @ Vector(v)
def reset():
    for pb in rig.pose.bones: turn(pb.name, 0); pb.location = (0, 0, 0)
def key(f):
    for pb in rig.pose.bones:
        pb.keyframe_insert('rotation_quaternion', frame=f)
    rig.pose.bones['hips'].keyframe_insert('location', frame=f)
def front(s, p):
    f = math.cos(2 * math.pi * p); fl = max(0, math.sin(2 * math.pi * (p - .5))) ** .8
    turn(f'F{s}0', -(34 * f + 10 + 26 * fl)); turn(f'F{s}1', -(6 * f)); turn(f'F{s}2', 100 * fl); turn(f'F{s}3', 48 * fl + 14 * max(0, -f))
def hind(s, p):
    f = math.cos(2 * math.pi * p); fl = max(0, math.sin(2 * math.pi * (p - .5))) ** .8
    turn(f'H{s}0', -(31 * f + 4 + 20 * fl)); turn(f'H{s}1', 14 * f + 42 * fl - 8); turn(f'H{s}2', -(52 * fl) + 8 - 10 * f); turn(f'H{s}3', 55 * fl + 12 * max(0, -f))
def gallop(t):
    c = 2 * math.pi * t
    front('L', t); front('R', t - .13)
    hind('L', t - .52); hind('R', t - .63)
    pitch = 6 * math.cos(c + .4)
    turn('hips', -pitch - 1); turn('chest', pitch * .35)
    lift((0, 0, .075 * math.cos(2 * math.pi * (t - .30))))
    turn('neck1', 9 * math.cos(c + 1.0) + 7); turn('neck2', 5 * math.cos(c + .6) + 3); turn('head', -6 * math.cos(c + .8) - 6)
    turn('tail1', 14 + 9 * math.cos(c - .5)); turn('tail2', 26 + 12 * math.cos(c - 1.4)); turn('tail3', 14 + 16 * math.cos(c - 2.3))
def jumper(t):
    s = math.sin(2 * math.pi * t)
    for b, d in dict(FL0=-62, FL1=-8, FL2=104, FL3=40, FR0=-40, FR1=0, FR2=82, FR3=34,
                     HL0=24, HL1=-6, HL2=14, HL3=26, HR0=6, HR1=4, HR2=2, HR3=18).items():
        turn(b, d + 1.5 * s)
    turn('hips', -5); turn('chest', -2); lift((0, 0, 0))
    turn('neck1', 2 + 2 * s); turn('neck2', 5 + 2 * s); turn('head', 9 - 3 * s)
    turn('tail1', 4); turn('tail2', 6 + 3 * s); turn('tail3', 8 + 5 * s)
rig.animation_data_create()
def action(name, fn, frames, step):
    reset(); act = bpy.data.actions.new(name); rig.animation_data.action = act
    for f in range(0, frames + 1, step): fn((f % frames) / frames); key(f)
    for fc in act.fcurves:
        for kp in fc.keyframe_points: kp.interpolation = 'LINEAR'
    rig.animation_data.action = None
    tr = rig.animation_data.nla_tracks.new(); tr.name = name; tr.strips.new(name, 0, act)
    tr.mute = True
scene.render.fps = 30
action('gallop', gallop, 20, 1)
action('jumper', jumper, 60, 15)
reset()

# --- pictures to look at ------------------------------------------------------------
def shot(path, yaw, res=(520, 420)):
    cam = bpy.data.objects.get('cam') or bpy.data.objects.new('cam', bpy.data.cameras.new('cam'))
    if cam.name not in scene.collection.objects: scene.collection.objects.link(cam)
    d = Vector((math.sin(yaw), -math.cos(yaw), .12)).normalized()
    cam.location = Vector((0, 0, 1.05)) + d * 6.4; cam.rotation_euler = (-d).to_track_quat('-Z', 'Y').to_euler()
    cam.data.lens = 60; scene.camera = cam
    if not bpy.data.objects.get('sun'):
        l = bpy.data.objects.new('sun', bpy.data.lights.new('sun', 'SUN')); l.data.energy = 3.2
        l.rotation_euler = (.75, .3, .6); scene.collection.objects.link(l)
        w = bpy.data.worlds.new('w'); scene.world = w; w.use_nodes = True
        w.node_tree.nodes['Background'].inputs[0].default_value = (.35, .4, .5, 1)
    scene.render.resolution_x, scene.render.resolution_y = res
    scene.cycles.samples = 24; scene.render.filepath = path; bpy.ops.render.render(write_still=True)
if PREVIEW:
    scene.view_settings.view_transform = 'Standard'
    for ob in lows[1:]: ob.hide_render = True
    jumper(.2); texn.image = imgs[0]; shot(f'{OUT}/preview_0.png', .75)
    low.hide_render = True; lows[1].hide_render = False; texn.image = bpy.data.images['horse_mid_coat0']; shot(f'{OUT}/preview_1.png', .4)
    lows[1].hide_render = True; low.hide_render = False
    for i in range(4):
        gallop(i / 4); texn.image = imgs[i]; bpy.context.view_layer.update(); shot(f'{OUT}/preview_{2 + i}.png', .15)
    reset(); texn.image = imgs[0]

# --- export --------------------------------------------------------------------------
high.hide_set(True)
def export(ob, path, anims):
    active(rig, ob)
    bpy.ops.export_scene.gltf(filepath=path, export_format='GLB', use_selection=True, export_animations=anims,
                              export_animation_mode='NLA_TRACKS', export_def_bones=True, export_yup=True,
                              export_image_format='NONE' if False else 'AUTO', export_texcoords=True, export_normals=True)
texn.image = None
for l in list(lt.links):
    if l.to_socket == bsdf.inputs['Base Color']: lt.links.remove(l)
for ob, (name, _, _) in zip(lows, LODS):
    ob.hide_render = False
    export(ob, f'{OUT}/{name}.glb', True)
