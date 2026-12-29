# The characters' meshes, weights and painted textures.
#   blender -b --factory-startup --python characters.py -- OUT_DIR NAME [SAMPLES]
# Writes OUT_DIR/NAME.npz (vertices, triangles, weights; near and far versions) and NAME.png (256 x 256).
import bpy, bmesh, sys, os, math, random
import numpy as np
from mathutils import Vector, Matrix
from mathutils.kdtree import KDTree
sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
from skeletons import ALL, TIPS
argv = sys.argv[sys.argv.index("--") + 1:]
OUT, NAME = argv[0], argv[1]; SPP = int(argv[2]) if len(argv) > 2 else 48
os.makedirs(OUT, exist_ok=True); random.seed(3)
BONES = ALL[NAME]; J = {n: Vector(p) for n, (_, p) in BONES.items()}; NAMES = list(BONES)
TIP = {}
for n, p in TIPS.get(NAME, {}).items(): TIP[n] = Vector(p); TIP[n[:-1] + "R"] = Vector((-p[0], p[1], p[2]))
bpy.ops.wm.read_factory_settings(use_empty=True)
sc = bpy.context.scene
B = lambda v: Vector((v[0], -v[2], v[1]))
UB = lambda v: Vector((v[0], v[2], -v[1]))

def material(name, build):
    m = bpy.data.materials.new(name); m.use_nodes = True; t = m.node_tree; t.nodes.clear()
    def N(kind, **kw):
        n = t.nodes.new("ShaderNode" + kind)
        for k, v in kw.items():
            if k.startswith("i_"): n.inputs[k[2:].replace("_", " ")].default_value = v
            else: setattr(n, k, v)
        return n
    def ramp(fac, stops):
        r = N("ValToRGB"); e = r.color_ramp.elements
        while len(e) < len(stops): e.new(.5)
        for el, (p, c) in zip(e, stops): el.position = p; el.color = (*(c if isinstance(c, tuple) else (c, c, c)), 1)
        t.links.new(fac, r.inputs[0]); return r.outputs[0]
    def mix(f, a, b, mode="MIX"):
        x = N("MixRGB", blend_type=mode)
        for i, v in enumerate((f, a, b)):
            if isinstance(v, (int, float)): x.inputs[i].default_value = v if i == 0 else (v, v, v, 1)
            elif isinstance(v, tuple): x.inputs[i].default_value = (*v, 1)
            else: t.links.new(v, x.inputs[i])
        return x.outputs[0]
    color, height, emit = build(N, ramp, mix, t.links.new)
    b = N("BsdfDiffuse"); t.links.new(color, b.inputs[0])
    if height is not None:
        bp = N("Bump", i_Strength=1.0, i_Distance=.02); t.links.new(height, bp.inputs["Height"]); t.links.new(bp.outputs[0], b.inputs["Normal"])
    s = b.outputs[0]
    if name == "flesh":     # wet: what shines is painted in
        n = N("TexNoise", i_Scale=7.0, i_Detail=1.0); q = N("Bump", i_Strength=.55, i_Distance=.03); t.links.new(n.outputs["Fac"], q.inputs["Height"])     # broad ripples, not the fine pores
        g = N("BsdfGlossy", i_Roughness=.30); g.inputs[0].default_value = (.15, .155, .165, 1); t.links.new(q.outputs[0], g.inputs["Normal"]); a = N("AddShader"); t.links.new(s, a.inputs[0]); t.links.new(g.outputs[0], a.inputs[1]); s = a.outputs[0]
    if emit is not None:
        e = N("Emission"); t.links.new(emit, e.inputs[0]); a = N("AddShader"); t.links.new(s, a.inputs[0]); t.links.new(e.outputs[0], a.inputs[1]); s = a.outputs[0]
    o = N("OutputMaterial"); t.links.new(s, o.inputs[0]); return m

def noise(N, L, scale, detail=6, rough=.6, stretch=None):
    g = N("NewGeometry"); v = g.outputs["Position"]
    if stretch: mp = N("Mapping"); mp.inputs["Scale"].default_value = stretch; L(v, mp.inputs[0]); v = mp.outputs[0]
    n = N("TexNoise", i_Scale=scale, i_Detail=float(detail), i_Roughness=rough); L(v, n.inputs["Vector"]); return n.outputs["Fac"]

# steel plate: param uv (u around, v along) places the gilt rims and the rivets; worn edges, rust and grime
def steel(base=(.17, .18, .20), rim=(.50, .34, .12), rims=True, dark=1.0):
    def f(N, ramp, mix, L):
        uv = N("UVMap", uv_map="param"); s = N("SeparateXYZ"); L(uv.outputs[0], s.inputs[0])
        c = mix(.85, base, ramp(noise(N, L, 9, 8, .7), [(.3, .55), (.5, 1.0), (.72, 1.5)]), "MULTIPLY")
        c = mix(.6, c, ramp(noise(N, L, 30, 4, .6, (1, 1, .15)), [(.35, .6), (.65, 1.35)]), "MULTIPLY")
        rust = ramp(noise(N, L, 5, 8, .75), [(.56, 0.0), (.70, 1.0)]); c = mix(rust, c, (.17, .085, .04))
        h = noise(N, L, 26, 5)
        if rims:
            tri = N("Math", operation="PINGPONG"); tri.inputs[1].default_value = .5; L(s.outputs[1], tri.inputs[0])   # 0 at both ends
            band = ramp(tri.outputs[0], [(.0, 1.0), (.10, 1.0), (.115, 0.0)]); line = ramp(tri.outputs[0], [(.10, 0.0), (.115, 1.0), (.14, 1.0), (.16, 0.0)])
            c = mix(band, c, mix(.8, rim, ramp(noise(N, L, 22), [(.35, .5), (.6, 1.4)]), "MULTIPLY")); c = mix(line, c, (.03, .03, .035))
            u8 = N("Math", operation="MULTIPLY"); u8.inputs[1].default_value = 12; L(s.outputs[0], u8.inputs[0])
            fr = N("Math", operation="PINGPONG"); fr.inputs[1].default_value = .5; L(u8.outputs[0], fr.inputs[0])
            rv = mix(1.0, ramp(fr.outputs[0], [(.0, 1.0), (.14, 1.0), (.2, 0.0)]), ramp(tri.outputs[0], [(.17, 0.0), (.19, 1.0), (.225, 1.0), (.245, 0.0)]), "MULTIPLY")
            c = mix(rv, c, (.75, .72, .62)); h = mix(.5, h, mix(.5, band, rv, "ADD"), "ADD")
        ao = N("AmbientOcclusion", i_Distance=.09, samples=8); c = mix(ramp(ao.outputs["AO"], [(.35, 1.0), (.8, 0.0)]), c, (.035, .03, .028))

        if dark != 1: c = mix(1.0, c, dark, "MULTIPLY")
        return c, h, None
    return f
def cloth(col, trim=None):
    def f(N, ramp, mix, L):
        uv = N("UVMap", uv_map="param"); s = N("SeparateXYZ"); L(uv.outputs[0], s.inputs[0])
        c = mix(.9, col, ramp(noise(N, L, 7, 8, .7), [(.3, .45), (.7, 1.5)]), "MULTIPLY")
        fold = N("TexWave", i_Scale=2.4, i_Distortion=2.0, i_Detail=2.0); L(uv.outputs[0], fold.inputs[0])
        c = mix(.55, c, ramp(fold.outputs["Color"], [(0, .4), (1, 1.4)]), "MULTIPLY")
        c = mix(ramp(s.outputs[1], [(.60, 0.0), (1.0, .75)]), c, (.05, .035, .025))          # dirty hem (v = 1)
        if trim:
            tri = N("Math", operation="PINGPONG"); tri.inputs[1].default_value = .5; L(s.outputs[0], tri.inputs[0])
            c = mix(ramp(tri.outputs[0], [(.05, 1.0), (.07, 0.0)]), c, trim)
        return c, fold.outputs["Fac"], None
    return f
def flesh(c0, c1, c2, vein, wet=.35, scale=6, glow=None):
    def f(N, ramp, mix, L):
        n = noise(N, L, scale, 8, .65); c = ramp(n, [(.28, c1), (.5, c0), (.72, c2)])
        g = N("NewGeometry"); w = N("TexVoronoi", feature="DISTANCE_TO_EDGE", i_Scale=scale * 1.9)
        wn = N("TexNoise", i_Scale=4.0); L(g.outputs["Position"], wn.inputs[0]); L(mix(.18, g.outputs["Position"], wn.outputs["Color"]), w.inputs["Vector"])
        v = ramp(w.outputs["Distance"], [(.0, 1.0), (.018, .7), (.06, 0.0)]); c = mix(mix(1.0, v, .42, "MULTIPLY"), c, vein)
        muscle = noise(N, L, 26, 4, .6, (1, 1, .22)); c = mix(.5, c, ramp(muscle, [(.35, .5), (.65, 1.5)]), "MULTIPLY")
        s = N("SeparateXYZ"); L(g.outputs["Normal"], s.inputs[0])                           # a pale belly, a dark back
        c = mix(.8, c, ramp(s.outputs[2], [(.0, 1.35), (.45, 1.0), (.95, .60)]), "MULTIPLY")
        ao = N("AmbientOcclusion", i_Distance=.12, samples=8); c = mix(ramp(ao.outputs["AO"], [(.3, .9), (.75, 0.0)]), c, tuple(x * .3 for x in vein))
        spec = ramp(noise(N, L, 40, 3), [(.62, 0.0), (.70, 1.0)]); c = mix(mix(1.0, spec, wet, "MULTIPLY"), c, (.85, .85, .80))
        e = None
        if glow: e = mix(1.0, ramp(w.outputs["Distance"], [(.0, 1.0), (.05, 0.0)]), glow, "MULTIPLY")
        return c, mix(.5, muscle, v, "ADD"), e
    return f
def bone_mat(col):
    def f(N, ramp, mix, L):
        c = mix(.9, col, ramp(noise(N, L, 18, 6, .7), [(.3, .4), (.7, 1.4)]), "MULTIPLY")
        uv = N("UVMap", uv_map="param"); s = N("SeparateXYZ"); L(uv.outputs[0], s.inputs[0]); return mix(ramp(s.outputs[1], [(0, .8), (.5, 0.0)]), c, (.08, .03, .02)), None, None
    return f
def glowing(col, k=1.0):
    def f(N, ramp, mix, L): r = N("RGB"); r.outputs[0].default_value = (*(x * k for x in col), 1); return r.outputs[0], None, r.outputs[0]
    return f

# --- hard parts: lofts of rings, one bone each (or a mix), kept as they are in the low mesh
class Part: pass
parts = []
def loft(rings, bones, mat, sides=None, cap0=False, cap1=False, group=0, closed=True, double=False, uvflip=False):
    """rings: lists of points (equal counts); bones: per ring {bone: weight}"""
    p = Part(); p.v, p.f, p.uv, p.w = [], [], [], []; n = len(rings[0]); m = len(rings); p.mat, p.group = mat, group
    for r, b in zip(rings, bones):
        for q in r: p.v.append(Vector(q)); p.w.append(b)
    cols = n if closed else n - 1
    for j in range(m - 1):
        for i in range(cols):
            k = (i + 1) % n; p.f.append((j * n + i, j * n + k, (j + 1) * n + k, (j + 1) * n + i))
            p.uv.append(((i / cols, j / (m - 1)), ((i + 1) / cols, j / (m - 1)), ((i + 1) / cols, (j + 1) / (m - 1)), (i / cols, (j + 1) / (m - 1))))
    for on, j, rev in ((cap0, 0, True), (cap1, m - 1, False)):
        if on:
            f = [j * n + i for i in range(n)]; f = f[::-1] if rev else f; p.f.append(tuple(f)); p.uv.append(tuple((.5 + .3 * math.cos(a), .5 + .25 * math.sin(a)) for a in np.linspace(0, 6.28, n, False)))
    if closed:                                                                      # the faces outwards
        c = sum(p.v, Vector()) / len(p.v); nrm = lambda f: sum(((p.v[f[i]] - p.v[f[0]]).cross(p.v[f[(i + 1) % len(f)]] - p.v[f[0]]) for i in range(1, len(f) - 1)), Vector())
        side = 0
        for k in range((m - 1) * n):
            j = k // n; rc = (sum(p.v[j * n:(j + 2) * n], Vector())) / (2 * n); f = p.f[k]; side += nrm(f).dot(sum((p.v[q] for q in f), Vector()) / 4 - rc)
        for k in range(len(p.f)):
            f = p.f[k]; bad = side < 0 if k < (m - 1) * n else nrm(f).dot(sum((p.v[q] for q in f), Vector()) / len(f) - c) < 0
            if bad: p.f[k] = f[::-1]; p.uv[k] = p.uv[k][::-1]
    parts.append(p); return p
def ring(c, rx, rz, n=8, tilt=0.0, phase=.5, axis=None):
    """around y (or along `axis`), from above counterclockwise seen from its end, starting at the back"""
    c = Vector(c); R = Matrix.Rotation(tilt, 3, "X")
    if axis is not None: R = Vector((0, 1, 0)).rotation_difference(Vector(axis).normalized()).to_matrix()
    return [c + R @ Vector((math.sin(-(i + phase) * 2 * math.pi / n) * rx, 0, -math.cos((i + phase) * 2 * math.pi / n) * rz)) for i in range(n)]
def both(fn):
    for s, t in ((1, "L"), (-1, "R")): fn(s, t)
def spike(base, tip, r, bone, mat, n=4, group=0, bend=None):
    a = (Vector(tip) - Vector(base)); rings = [ring(base, r, r, n, axis=-a)]
    if bend is not None: rings.append(ring(Vector(base) + a * .55 + Vector(bend), r * .62, r * .62, n, axis=-a))
    rings.append([Vector(tip)] * n); loft(rings, [{bone: 1}] * len(rings), mat, group=group)

# --- organic parts: volumes that melt into one skin
vol = []
def blob(c, r, rot=None): vol.append(("e", Vector(c), Vector(r) if not isinstance(r, (int, float)) else Vector((r, r, r)), rot))
def limb(a, b, r0, r1):
    a, b = Vector(a), Vector(b); n = max(3, math.ceil((b - a).length / (min(r0, r1) * .5)))
    for i in range(n): t = i / (n - 1); k = r0 + (r1 - r0) * t; blob(a.lerp(b, t), k)
SEG = {}                                                                             # bone -> (from, to, radius) for the weights

MATS = {}
def mat(name, build): MATS[name] = material(name, build); return name

if NAME == "knight":
    S = mat("steel", steel()); H = mat("helm", steel((.20, .21, .23))); D = mat("mail", steel((.07, .07, .075), rims=False)); C = mat("cape", cloth((.34, .025, .03), (.5, .33, .09)))
    T = mat("tabard", cloth((.40, .035, .035), (.55, .38, .12))); BL = mat("blade", steel((.42, .45, .50), rims=False)); G = mat("gilt", steel((.36, .23, .07), rims=False)); K = mat("dark", glowing((.004, .004, .005))); LE = mat("leather", cloth((.12, .065, .03)))
    hp, spn, ch, hd = {"hips": 1}, {"spine": 1}, {"chest": 1}, {"head": 1}
    loft([ring((0, 1.13, 0), .150, .112), ring((0, .98, 0), .185, .150), ring((0, .80, 0), .225, .190)], [{"hips": .5, "spine": .5}, hp, hp], S)                 # fauld
    loft([[(-.085, 1.10, .155), (.085, 1.10, .155)][::1], [(-.10, .84, .215), (.10, .84, .215)], [(-.115, .56, .20), (.115, .56, .20)]], [hp] * 3, T, closed=False)   # tabard
    loft([ring((0, 1.50, -.005), .115, .09), ring((0, 1.44, 0), .215, .140), ring((0, 1.30, .012), .205, .158), ring((0, 1.10, 0), .148, .112)], [ch, ch, {"chest": .7, "spine": .3}, spn], S, cap0=True)
    loft([ring((0, 1.60, .0), .082, .082), ring((0, 1.48, .0), .125, .108)], [{"head": .5, "chest": .5}, ch], D)
    loft([[(0, 1.90, .0)] * 8, ring((0, 1.855, .0), .075, .092), ring((0, 1.76, .005), .108, .130), ring((0, 1.65, .012), .110, .138), ring((0, 1.565, .02), .092, .112)], [hd] * 5, H)
    loft([[(-.088, 1.735, .118), (0, 1.735, .152), (.088, 1.735, .118)], [(-.088, 1.712, .119), (0, 1.708, .153), (.088, 1.712, .119)]], [hd] * 2, K, closed=False)                       # the slit
    loft([[(0, 1.98, .10), (0, 1.86, .07)], [(0, 2.05, -.02), (0, 1.88, -.02)], [(0, 1.98, -.17), (0, 1.82, -.10)], [(0, 1.76, -.27), (0, 1.70, -.16)]], [hd] * 4, C, closed=False, group=1)     # plume
    def arm(s, t):
        x = .215 * s; up, fo, ha = {"upperarm" + t: 1}, {"forearm" + t: 1}, {"hand" + t: 1}
        ph = .5
        loft([[(x + .015 * s, 1.585, 0)] * 6, ring((x + .02 * s, 1.55, 0), .085, .095, 6), ring((x + .035 * s, 1.40, 0), .110, .112, 6)], [{"upperarm" + t: .6, "chest": .4}, {"upperarm" + t: .7, "chest": .3}, up], S)
        loft([ring((x + .008 * s, 1.44, 0), .062, .066, 5), ring((x + .02 * s, 1.17, 0), .052, .056, 5)], [up, up], D, group=0)
        loft([ring((x + .02 * s, 1.235, 0), .066, .075, 6), ring((x + .024 * s, 1.15, .0), .068, .070, 6), ring((x + .03 * s, .955, 0), .047, .047, 6)], [{"upperarm" + t: .5, "forearm" + t: .5}, fo, fo], S, group=2)
        loft([ring((x + .03 * s, .985, 0), .062, .062, 6), ring((x + .03 * s, .90, .005), .046, .055, 6), ring((x + .03 * s, .83, .012), .032, .046, 6)], [ha] * 3, S, cap1=True, group=2)
        th, sh, fe = {"thigh" + t: 1}, {"shin" + t: 1}, {"foot" + t: 1}; x = .11 * s
        loft([ring((x, .93, 0), .092, .100, 6), ring((x * 1.03, .56, .012), .066, .074, 6)], [{"thigh" + t: .7, "hips": .3}, th], S)
        loft([ring((x * 1.03, .60, .02), .072, .088, 6), ring((x * 1.04, .50, .02), .070, .080, 6), ring((x * 1.04, .36, .002), .066, .076, 6), ring((x * 1.04, .09, -.005), .046, .054, 6)], [{"shin" + t: .5, "thigh" + t: .5}, sh, sh, sh], S)
        loft([ring((x * 1.05, .13, -.005), .058, .066, 6), [(x * 1.05 + a * .056, .035, b) for a, b in ((.6, -.095), (-.6, -.095), (-1, .06), (-.35, .21), (.35, .21), (1, .06))][::1],
              [(x * 1.05 + a * .06, 0, b) for a, b in ((.6, -.10), (-.6, -.10), (-1, .06), (-.35, .225), (.35, .225), (1, .06))]], [fe] * 3, S)
    both(arm)
    hx, hy = -.245, .885; ha = {"handR": 1}                                                                       # the sword: along +z out of the right fist
    dia = lambda z, w, h: [(hx + w, hy, z), (hx, hy + h, z), (hx - w, hy, z), (hx, hy - h, z)]
    loft([[(hx, hy, 1.16)] * 4, dia(1.02, .010, .040), dia(.15, .013, .050)], [ha] * 3, BL, group=3)
    loft([dia(.155, .022, .150), dia(.115, .022, .150)], [ha] * 2, G, cap0=True, cap1=True, group=3)
    loft([dia(.115, .017, .017), dia(-.10, .015, .015)], [ha] * 2, LE, group=3); loft([dia(-.09, .032, .032), [(hx, hy, -.16)] * 4], [ha] * 2, G, cap0=True, group=3)
    cz = lambda y: -.150 - (1.47 - y) * .10
    loft([[(-.20 + .10 * i, 1.49, -.115 - .03 * (1 - abs(i - 2) / 2)) for i in range(5)][::-1], [(-.26 + .13 * i, 1.13, cz(1.13) - (.02 if i % 2 else 0)) for i in range(5)][::-1],
          [(-.31 + .155 * i, .79, cz(.79) - (.03 if i % 2 else 0)) for i in range(5)][::-1], [(-.34 + .17 * i, .40 + (.05 if i % 2 else 0), cz(.42) - (.04 if i % 2 else 0)) for i in range(5)][::-1]],
         [{"cape1": .5, "chest": .5}, {"cape1": .5, "cape2": .5}, {"cape2": .5, "cape3": .5}, {"cape3": 1}], C, closed=False, group=1)
    TARGET = None
elif NAME == "crawler":
    F = mat("flesh", flesh((.060, .034, .034), (.026, .014, .016), (.105, .062, .056), (.050, .006, .010), .3, 7)); O = mat("bone", bone_mat((.62, .55, .40))); R = mat("maw", glowing((.30, .015, .02))); E = mat("eye", glowing((1.0, .55, .05)))
    blob((0, .52, -.36), (.16, .14, .19)); blob((0, .58, -.12), (.135, .115, .22)); blob((0, .58, .14), (.185, .165, .22)); blob((0, .58, .34), (.095, .09, .15))
    for i in range(5): blob((0, .66 - .01 * abs(i - 2), -.30 + i * .13), (.022, .035, .035))
    blob((0, .65, .60), (.105, .090, .20)); blob((0, .69, .40), (.085, .07, .18)); blob((0, .500, .67), (.065, .030, .14))
    limb(J["tail1"], J["tail2"], .075, .048); limb(J["tail2"], (0, .70, -1.12), .046, .024)
    def legs(s, t):
        for a, b in (("arm", "forearm"), ("leg", "shin")):
            limb(J[a + t], J[b + t], .080, .050); k = TIP[b + t]; limb(J[b + t], J[b + t].lerp(k, .93), .052, .030); blob(J[b + t], .060); blob(J[a + t], .105)
            d = (k - J[b + t]); f = Vector((d.x * .4, 0, d.z)).normalized() * (1 if a == "arm" else 1)
            for w in (-.5, .5): q = J[b + t].lerp(k, .88); spike(q, k + (f + Vector((0, 0, 1)).cross(Vector((0, 1, 0))) * w * -.9) * .09 + Vector((0, .005, 0)), .02, b + t, O, 3)
    both(legs)
    for i in range(4):
        for s in (-1, 1): spike((s * (.052 - .010 * i), .585, .62 + i * .045), (s * (.048 - .010 * i), .52, .635 + i * .047), .013, "head", O, 3)
    for i in range(3):
        for s in (-1, 1): spike((s * (.040 - .008 * i), .515, .66 + i * .045), (s * (.040 - .008 * i), .570, .67 + i * .045), .011, "jaw", O, 3)
    for i in range(3): spike((0, .67, -.22 + i * .17), (0, .80 - .02 * i, -.32 + i * .17), .026, ("hips", "spine", "chest")[i], O, 3)
    loft([[(-.05, .560, .56), (.05, .560, .56)], [(-.03, .562, .76), (.03, .562, .76)]][::-1], [{"head": 1}] * 2, R, closed=False, group=1)
    SEG = dict(hips=(J["hips"], (0, .55, -.2), .1), spine=((0, .56, -.18), (0, .56, .06), .1), chest=((0, .56, .08), (0, .57, .28), .12), neck=((0, .58, .34), (0, .6, .46), .07), head=((0, .64, .50), (0, .62, .78), .07),
               jaw=((0, .50, .62), (0, .50, .78), .025), tail1=(J["tail1"], J["tail2"], .05), tail2=(J["tail2"], (0, .70, -1.12), .03)); TARGET = (300, 150)
elif NAME == "stalker":
    F = mat("flesh", flesh((.036, .042, .050), (.015, .018, .024), (.070, .080, .086), (.012, .020, .034), .3, 5)); O = mat("bone", bone_mat((.60, .56, .45))); R = mat("maw", glowing((.28, .02, .03))); E = mat("eye", glowing((.35, 1.0, .45)))
    blob((0, 1.12, -.06), (.125, .13, .12)); blob((0, 1.30, -.03), (.10, .14, .10)); blob((0, 1.54, .06), (.185, .17, .15), .4); blob((0, 1.42, .06), (.13, .14, .13)); blob((0, 1.68, .18), (.075, .08, .13))
    blob((0, 1.80, .36), (.085, .085, .15)); blob((0, 1.86, .18), (.07, .07, .20), .25); blob((0, 1.76, .50), (.055, .045, .10)); blob((0, 1.685, .46), (.045, .022, .10))
    for i in range(5): blob((0, 1.20 + i * .11, -.17 + .035 * i), (.025, .04, .05))
    for i in range(3):
        for s in (-1, 1): blob((s * .12, 1.36 + .075 * i, .10), (.05, .016, .07))
    limb(J["tail1"], J["tail2"], .072, .046); limb(J["tail2"], J["tail3"], .048, .036); limb(J["tail3"], (0, 1.02, -1.30), .036, .024)
    spike((0, .98, -1.24), (0, 1.17, -1.62), .034, "tail3", O, 4, bend=(0, -.03, 0))
    def limbs(s, t):
        limb(J["upperarm" + t], J["forearm" + t], .066, .046); limb(J["forearm" + t], TIP["forearm" + t], .050, .038); blob(J["upperarm" + t], (.085, .08, .08)); blob(TIP["forearm" + t], (.05, .05, .055))
        k = TIP["forearm" + t]
        for i, (dx, dz) in enumerate(((.035, .10), (0, .13), (-.035, .10))): spike(k + Vector((dx * s, -.01, .01)), k + Vector((dx * 1.8 * s, -.34 + .03 * abs(i - 1), dz + .02)), .017, "forearm" + t, O, 3, bend=(0, 0, .04))
        spike(J["forearm" + t] + Vector((0, .02, -.02)), J["forearm" + t] + Vector((.05 * s, .14, -.18)), .024, "forearm" + t, O, 3)
        limb(J["thigh" + t], J["shin" + t], .098, .050); limb(J["shin" + t], J["foot" + t], .058, .040); limb(J["foot" + t], TIP["foot" + t], .040, .038); blob(TIP["foot" + t] + Vector((0, .035, .02)), (.05, .035, .08))
        for d in (-.05, .0, .05): spike(TIP["foot" + t] + Vector((d * .7, .03, .06)), TIP["foot" + t] + Vector((d * 1.5, .0, .21)), .017, "foot" + t, O, 3)
    both(limbs)
    for i in range(3):
        for s in (-1, 1): spike((s * (.042 - .012 * i), 1.745, .46 + i * .045), (s * (.040 - .012 * i), 1.665, .475 + i * .05), .012, "head", O, 3)
    for s in (-1, 1): loft([ring((s * .072, 1.80, .455), .018, .018, 4, axis=(s, .35, .8)), [(s * .083, 1.805, .468)] * 4][::-1], [{"head": 1}] * 2, E)
    loft([[(-.04, 1.715, .38), (.04, 1.715, .38)], [(-.022, 1.718, .56), (.022, 1.718, .56)]][::-1], [{"head": 1}] * 2, R, closed=False, group=1)
    SEG = dict(hips=((0, 1.05, -.06), (0, 1.18, -.05), .1), spine=((0, 1.25, -.04), (0, 1.36, 0), .1), chest=((0, 1.46, .05), (0, 1.60, .10), .14), neck=((0, 1.68, .18), (0, 1.73, .27), .06), head=((0, 1.86, .1), (0, 1.77, .55), .07),
               jaw=((0, 1.685, .42), (0, 1.685, .55), .022), tail1=(J["tail1"], J["tail2"], .06), tail2=(J["tail2"], J["tail3"], .04), tail3=(J["tail3"], (0, 1.02, -1.3), .02)); TARGET = (300, 150)
else:
    F = mat("flesh", flesh((.052, .048, .034), (.022, .021, .016), (.092, .084, .056), (.045, .010, .018), .3, 3.2)); O = mat("bone", bone_mat((.58, .50, .36))); R = mat("maw", glowing((.55, .70, .06))); E = mat("eye", glowing((1.0, .85, .15))); P = mat("pustule", glowing((.75, .62, .10), .8))
    blob((0, .82, .0), (.36, .26, .32)); blob((0, 1.10, .10), (.47, .40, .42)); blob((0, 1.42, -.04), (.45, .32, .33)); blob((0, 1.66, -.12), (.30, .20, .25)); blob((0, 1.60, .24), (.13, .13, .18)); blob((0, 1.70, .40), (.095, .10, .13)); blob((0, .92, .46), (.20, .05, .09))
    blob((.24, 1.62, -.24), (.15, .15, .15)); blob((-.22, 1.40, -.32), (.14, .14, .12)); blob((.10, 1.24, -.34), (.12, .12, .1)); blob((-.36, 1.72, .0), (.13, .12, .13))
    def limbs(s, t):
        limb(J["thigh" + t], J["shin" + t], .175, .125); limb(J["shin" + t], TIP["shin" + t], .13, .115); blob(TIP["shin" + t] + Vector((0, .06, .07)), (.14, .07, .18))
        k = 1.25 if s < 0 else .82                                                                # one arm is a club
        limb(J["upperarm" + t], J["forearm" + t], .15 * k, .115 * k); limb(J["forearm" + t], TIP["forearm" + t], .12 * k, .15 * k); blob(TIP["forearm" + t], .17 * k); blob(J["upperarm" + t], .19 * k)
        q = TIP["forearm" + t]
        for d in ((.08, -.10, .10), (0, -.13, .13), (-.08, -.10, .10)): v = Vector((d[0] * s, d[1], d[2])) * k; spike(q + v * .8, q + v * 2.2, .042 * k, "forearm" + t, O, 3)
        for d in (-.07, .03, .12): spike(TIP["shin" + t] + Vector((d * s, .05, .20)), TIP["shin" + t] + Vector((d * 1.2 * s, 0, .32)), .034, "shin" + t, O, 3)
    both(limbs)
    for i in range(6): a = -1 + 2 * (i + .5) / 6; spike((a * .24, 1.17 - .05 * a * a, .50 - .10 * a * a), (a * .22, 1.03, .56 - .10 * a * a), .030, "chest", O, 3)
    for i in range(5): a = -1 + 2 * (i + .5) / 5; spike((a * .20, .94, .52 - .08 * a * a), (a * .19, 1.07, .575 - .08 * a * a), .028, "jaw", O, 3)
    loft([[(.235, 1.15, .44), (0, 1.17, .525), (-.235, 1.15, .44)], [(.215, .95, .455), (0, .94, .53), (-.215, .95, .455)]][::1], [{"chest": 1}, {"jaw": 1}], R, closed=False, group=1)
    for s, y in ((-1, 1.74), (1, 1.735), (-.35, 1.785)): loft([ring((s * .062, y, .50 - abs(s) * .012), .020, .020, 4, axis=(s * .6, .3, 1)), [(s * .068, y + .003, .525 - abs(s) * .012)] * 4][::-1], [{"head": 1}] * 2, E)
    for c, r in (((.30, 1.70, -.26), .055), ((-.27, 1.47, -.41), .05), ((-.42, 1.80, .02), .045)): loft([ring(c, r, r, 5, axis=(c[0], .8, c[2])), [Vector(c) + Vector((c[0], .8, c[2])).normalized() * r]* 5][::-1], [{"chest": 1}] * 2, P)
    SEG = dict(hips=((0, .76, 0), (0, .88, 0), .28), chest=((0, 1.12, .08), (0, 1.56, -.06), .38), head=((0, 1.62, .28), (0, 1.70, .46), .11), jaw=((-.12, .92, .47), (.12, .92, .47), .05)); TARGET = (300, 150)
for n in NAMES:
    if n in SEG: a, b, r = SEG[n]; SEG[n] = (Vector(a), Vector(b), r)
    elif n[-1] in "LR" and TARGET:
        kid = [m for m in NAMES if BONES[m][0] == n]; b = J[kid[0]] if kid else TIP[n]; SEG[n] = (J[n], b, .05 if NAME != "brute" else .13)

def new_object(name, verts, faces):
    me = bpy.data.meshes.new(name); me.from_pydata([B(v) for v in verts], [], faces); ob = bpy.data.objects.new(name, me); sc.collection.objects.link(ob); return ob
def activate(ob, *others):
    bpy.ops.object.select_all(action="DESELECT")
    for o in (*others, ob): o.select_set(True)
    bpy.context.view_layer.objects.active = ob

def skin_weights(p):
    d = []
    for n, (a, b, r) in SEG.items():
        ab = b - a; t = max(0, min(1, (p - a).dot(ab) / max(ab.dot(ab), 1e-9))); d.append((max((p - a - ab * t).length - r, .004), n))
    d.sort(); x = d[0][0]; w = {d[0][1]: 1.0}
    if d[1][0] < 3 * x + .03: w[d[1][1]] = (x / d[1][0]) ** 2.2
    s = sum(w.values()); return {k: v / s for k, v in w.items()}

hi = None
if vol:
    bm = bmesh.new()
    for _, c, r, rot in vol:
        M = Matrix.Translation(B(c)) @ (Matrix.Rotation(rot, 4, "X") if rot else Matrix.Identity(4)) @ Matrix.Diagonal((r[0], r[2], r[1], 1)); bmesh.ops.create_icosphere(bm, subdivisions=3, radius=1, matrix=M)
    me = bpy.data.meshes.new("hi"); bm.to_mesh(me); hi = bpy.data.objects.new("hi", me); sc.collection.objects.link(hi); activate(hi)
    m = hi.modifiers.new("r", "REMESH"); m.mode = "VOXEL"; m.voxel_size = .011 if NAME != "brute" else .018; bpy.ops.object.modifier_apply(modifier="r")
    m = hi.modifiers.new("s", "SMOOTH"); m.iterations = 7; m.factor = .5; bpy.ops.object.modifier_apply(modifier="s")
    hi.data.materials.append(MATS["flesh"]); [setattr(p, "use_smooth", True) for p in hi.data.polygons]

def build(target, hard_scale):
    obs = []
    if hi:
        lo = hi.copy(); lo.data = hi.data.copy(); lo.name = "skin"; sc.collection.objects.link(lo); activate(lo)
        m = lo.modifiers.new("d", "DECIMATE"); m.ratio = target / (len(hi.data.polygons) * 2); m.use_collapse_triangulate = True; m.use_symmetry = NAME != "brute"; m.symmetry_axis = "X"; bpy.ops.object.modifier_apply(modifier="d")
        for l in ("param", "atlas"): lo.data.uv_layers.new(name=l)
        for v in lo.data.vertices:
            for n, w in skin_weights(UB(v.co)).items(): (lo.vertex_groups.get(n) or lo.vertex_groups.new(name=n)).add([v.index], w, "REPLACE")
        at = lo.data.attributes.new("group", "INT", "FACE"); obs.append(lo)
    for i, p in enumerate(parts):
        ob = new_object("part%d" % i, p.v, p.f); me = ob.data; me.materials.append(MATS[p.mat])
        for l in ("param", "atlas"):
            u = me.uv_layers.new(name=l); u.data.foreach_set("uv", np.array([q for f in p.uv for q in f], np.float32).ravel())
        for k, w in enumerate(p.w):
            for n, x in w.items(): (ob.vertex_groups.get(n) or ob.vertex_groups.new(name=n)).add([k], x, "REPLACE")
        at = me.attributes.new("group", "INT", "FACE"); at.data.foreach_set("value", [p.group] * len(me.polygons))
        for q in me.polygons: q.use_smooth = p.mat not in ("blade", "gilt")
        bm = bmesh.new(); bm.from_mesh(me); bmesh.ops.remove_doubles(bm, verts=bm.verts, dist=1e-5); bmesh.ops.dissolve_degenerate(bm, edges=bm.edges, dist=1e-6); bm.to_mesh(me); bm.free()
        obs.append(ob)
    activate(obs[0], *obs[1:]); bpy.ops.object.join(); o = bpy.context.view_layer.objects.active; o.name = "low"; o.data.uv_layers.active = o.data.uv_layers["atlas"]
    bpy.ops.object.mode_set(mode="EDIT"); bpy.ops.mesh.select_all(action="SELECT"); bpy.ops.mesh.quads_convert_to_tris()
    bpy.ops.object.mode_set(mode="OBJECT"); return o
low = build(TARGET[0] if TARGET else 0, 1)
activate(low); bpy.ops.object.mode_set(mode="EDIT"); bpy.ops.mesh.select_mode(type="FACE")
if hi:   # unfold the skin along few seams: where the limbs meet the trunk, under the belly and inside the limbs
    bpy.ops.object.mode_set(mode="OBJECT"); k = low.data.materials.find("flesh"); bm = bmesh.new(); bm.from_mesh(low.data); dl = bm.verts.layers.deform.verify(); vg = [v.name for v in low.vertex_groups]
    def chain(n):
        while n[-1] in "LR" and BONES[n][0][-1] in "LR" and BONES[n][0] not in ("neck",) and BONES[BONES[n][0]][0]: n = BONES[n][0]
        return n if n[-1] in "LR" else "trunk"
    def place(f):
        w = {}
        for v in f.verts:
            for i, x in v[dl].items(): w[vg[i]] = w.get(vg[i], 0) + x
        n = max(w, key=w.get); a, b, _ = SEG[n]; ax = (b - a).normalized(); c = UB(f.calc_center_median()) - a
        cut = Vector((0, -1, 0)) if chain(n) == "trunk" else Vector((-1 if n[-1] == "L" else 1, 0, 0)); cut = (cut - ax * cut.dot(ax)).normalized(); s = ax.cross(cut)
        return chain(n), math.atan2(c.dot(s), c.dot(cut))
    info = {f: place(f) for f in bm.faces if f.material_index == k}
    for e in bm.edges:
        fs = [f for f in e.link_faces if f in info]
        if len(fs) == 2: (g0, t0), (g1, t1) = info[fs[0]], info[fs[1]]; e.seam = g0 != g1 or (t0 * t1 < 0 and abs(t0) < 1.5 and abs(t1) < 1.5)
    bm.to_mesh(low.data); bm.free(); [setattr(p, "select", p.material_index == k) for p in low.data.polygons]
    bpy.ops.object.mode_set(mode="EDIT"); bpy.ops.uv.unwrap(method="ANGLE_BASED", margin=0)
bpy.ops.mesh.select_all(action="SELECT"); bpy.ops.uv.select_all(action="SELECT"); bpy.ops.uv.average_islands_scale(); bpy.ops.uv.pack_islands(rotate=True, margin=.012); bpy.ops.object.mode_set(mode="OBJECT")

# --- paint
sc.render.engine = "CYCLES"; sc.cycles.samples = SPP; sc.cycles.use_denoising = False
w = bpy.data.worlds.new("w"); sc.world = w; w.use_nodes = True; w.node_tree.nodes["Background"].inputs[0].default_value = (.8, .85, 1, 1); w.node_tree.nodes["Background"].inputs[1].default_value = .75 if NAME == "knight" else .30
for rot, e in (((.5, .2, 0), 2.0), ((-.9, -.4, 0), .9)):
    l = bpy.data.lights.new("l", "SUN"); l.energy = e; l.angle = .8; o = bpy.data.objects.new("l", l); o.rotation_euler = rot; sc.collection.objects.link(o)
img = bpy.data.images.new("paint", 256, 256, float_buffer=True); img.colorspace_settings.name = "Linear Rec.709"
def bake(target, sources=None, only=None):
    for m in target.data.materials:
        n = m.node_tree.nodes.new("ShaderNodeTexImage"); n.image = img; m.node_tree.nodes.active = n
    r = sc.render.bake; r.margin = 5; r.use_clear = False
    if sources: activate(target, sources); r.use_selected_to_active = True; r.cage_extrusion = .05; r.max_ray_distance = .12
    else: activate(target); r.use_selected_to_active = False
    bpy.ops.object.bake(type="COMBINED")
if hi:
    # the parts from themselves, the skin from the fine one: bake all, then the skin over it
    hi.hide_render = True; bake(low); px = np.empty(256 * 256 * 4, np.float32); img.pixels.foreach_get(px); first = px.copy()
    tmp = low.copy(); tmp.data = low.data.copy(); sc.collection.objects.link(tmp); bm = bmesh.new(); bm.from_mesh(tmp.data); k = tmp.data.materials.find("flesh")
    bmesh.ops.delete(bm, geom=[f for f in bm.faces if f.material_index != k], context="FACES"); bm.to_mesh(tmp.data); bm.free()
    hi.hide_render = False; low.hide_render = True; bake(tmp, hi); bpy.data.objects.remove(tmp); low.hide_render = False
else: bake(low)
px = np.empty(256 * 256 * 4, np.float32); img.pixels.foreach_get(px); a = np.maximum(px.reshape(256, 256, 4)[::-1, :, :3], 0)
a = np.clip(a * 1.25, 0, None); a = np.clip(a / (1 + a * .25), 0, 1) ** (1 / 2.2)
np.save(os.path.join(OUT, NAME + "_tex.npy"), a)

def export(o):
    me = o.data; me.calc_loop_triangles(); me.calc_normals_split(); uv = me.uv_layers["atlas"].data; g = me.attributes["group"].data; names = [v.name for v in o.vertex_groups]
    out = dict(p=[], n=[], t=[], w=[], j=[], g=[])
    for tr in me.loop_triangles:
        out["g"].append(g[tr.polygon_index].value)
        for li, vi in zip(tr.loops, tr.vertices):
            v = me.vertices[vi]; out["p"].append(UB(v.co)); out["n"].append(UB(me.loops[li].normal)); out["t"].append((uv[li].uv[0], 1 - uv[li].uv[1]))
            q = sorted(((e.weight, NAMES.index(names[e.group])) for e in v.groups if e.weight > .02), reverse=True)[:2]; q += [(0, 0)] * (2 - len(q)); s = q[0][0] + q[1][0]
            out["w"].append((q[0][0] / s, q[1][0] / s)); out["j"].append((q[0][1], q[1][1]))
    return {k: np.array(v) for k, v in out.items()}
res = {"near_" + k: v for k, v in export(low).items()}
# the far version: fewer triangles, the same texture
far = low.copy(); far.data = low.data.copy(); sc.collection.objects.link(far); activate(far)
m = far.modifiers.new("d", "DECIMATE"); m.ratio = .5; m.use_collapse_triangulate = True; bpy.ops.object.modifier_apply(modifier="d")
res.update({"far_" + k: v for k, v in export(far).items()})
np.savez(os.path.join(OUT, NAME + ".npz"), names=NAMES, **res)
print("RESULT", NAME, "near", len(res["near_g"]), "far", len(res["far_g"]))
# a look at it
far.hide_render = True
if hi: hi.hide_render = True
m = bpy.data.materials.new("show"); m.use_nodes = True; t = m.node_tree; t.nodes.clear(); x = t.nodes.new("ShaderNodeTexImage"); x.image = img; x.interpolation = "Closest"; uvn = t.nodes.new("ShaderNodeUVMap"); uvn.uv_map = "atlas"; t.links.new(uvn.outputs[0], x.inputs[0])
e = t.nodes.new("ShaderNodeEmission"); t.links.new(x.outputs[0], e.inputs[0]); o = t.nodes.new("ShaderNodeOutputMaterial"); t.links.new(e.outputs[0], o.inputs[0])
for i in range(len(low.data.materials)): low.data.materials[i] = m
w.node_tree.nodes["Background"].inputs[0].default_value = (.12, .13, .15, 1); sc.view_settings.view_transform = "Standard"; sc.cycles.samples = 8
cam = bpy.data.cameras.new("c"); cam.type = "ORTHO"; cam.ortho_scale = 2.4; co = bpy.data.objects.new("c", cam); sc.collection.objects.link(co); sc.camera = co
sc.render.resolution_x = sc.render.resolution_y = 420; fs = []
for i, yaw in enumerate((.5, 1.57, 3.6)):
    d = Vector((math.sin(yaw), .25, math.cos(yaw))).normalized(); co.location = B(Vector((0, 1.0, -.1)) + d * 5); co.rotation_euler = B(d).to_track_quat("Z", "Y").to_euler(); f = os.path.join(OUT, "look_%s_%d.png" % (NAME, i)); sc.render.filepath = f; bpy.ops.render.render(write_still=True)
