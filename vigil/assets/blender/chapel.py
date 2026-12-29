# The chapel: a detailed scene (stones, ivy, grass, glass) lit by the sun through the stained glass,
# rendered by Cycles straight onto the few large quads the demo draws.
#
#   blender -b --factory-startup --python chapel.py -- OUT_DIR [SAMPLES]
#
# Every quad is planar, so its texture is an orthographic picture of it. Writes OUT_DIR/<name>.npy
# (linear RGB, float) and OUT_DIR/chapel.json (the quads). Coordinates below are the demo's:
# x right, y up, the altar at -z. Blender's are (x, -z, y).
import bpy, sys, os, json, math, random
import numpy as np
from mathutils import Vector, Matrix

argv = sys.argv[sys.argv.index("--") + 1:]
OUT, SPP = argv[0], int(argv[1]) if len(argv) > 1 else 96
ONLY = argv[2].split(",") if len(argv) > 2 else None
os.makedirs(OUT, exist_ok=True)
random.seed(7); np.random.seed(7)
HX, HZ, WALL = 5.0, 9.0, 5.5
VAULT = [(5.0, 5.5), (3.2, 7.6), (0.0, 8.8)]
BAYS = [-6.75, -2.25, 2.25, 6.75]
WIN_W, WIN_Y0, WIN_Y1, WIN_TOP = 0.68, 1.9, 4.0, 5.05   # half width, sill, spring, apex
SUN = Vector((-1.4, -1.0, -0.22)).normalized()

def B(p): return Vector((p[0], -p[2], p[1]))

bpy.ops.wm.read_factory_settings(use_empty=True)
sc = bpy.context.scene
groups = {}
def add(name, verts, faces, mat, group, uvs=None):
    me = bpy.data.meshes.new(name)
    me.from_pydata([B(v) for v in verts], [], faces)
    if uvs is not None:
        l = me.uv_layers.new()
        l.data.foreach_set("uv", np.asarray(uvs, np.float32).ravel())
    me.materials.append(mat)
    ob = bpy.data.objects.new(name, me)
    sc.collection.objects.link(ob)
    groups.setdefault(group, []).append(ob)
    return ob

# --- materials -------------------------------------------------------------
def nodes(name):
    m = bpy.data.materials.new(name); m.use_nodes = True
    t = m.node_tree; t.nodes.clear()
    return m, t, (lambda kind, **kw: mk(t, kind, **kw))
def mk(t, kind, **kw):
    n = t.nodes.new("ShaderNode" + kind)
    for k, v in kw.items():
        if k.startswith("i_"): n.inputs[k[2:].replace("_", " ")].default_value = v
        else: setattr(n, k, v)
    return n
def ramp(t, stops):
    r = t.nodes.new("ShaderNodeValToRGB"); e = r.color_ramp.elements
    while len(e) < len(stops): e.new(0.5)
    for el, (p, c) in zip(e, stops): el.position = p; el.color = (*c, 1)
    return r
def mix(t, fac, a, b, mode="MIX"):
    m = t.nodes.new("ShaderNodeMixRGB"); m.blend_type = mode
    for i, v in enumerate((fac, a, b)):
        if isinstance(v, (float, int)): m.inputs[i].default_value = v
        elif isinstance(v, tuple): m.inputs[i].default_value = (*v, 1)
        else: t.links.new(v, m.inputs[i])
    return m.outputs[0]

def stone(name, base, dark, moss, grime_axis=True):
    m, t, N = nodes(name); L = t.links.new
    geo = N("NewGeometry"); 
    tone = ramp(t, [(0.0, tuple(c * .62 for c in base)), (0.5, base), (1.0, tuple(min(1, c * 1.32) for c in base))])
    L(geo.outputs["Random Per Island"], tone.inputs[0])
    n1 = N("TexNoise", i_Scale=2.3, i_Detail=8.0, i_Roughness=0.65); L(geo.outputs["Position"], n1.inputs["Vector"])
    n2 = N("TexNoise", i_Scale=17.0, i_Detail=6.0, i_Roughness=0.7); L(geo.outputs["Position"], n2.inputs["Vector"])
    v = N("TexVoronoi", feature="DISTANCE_TO_EDGE", i_Scale=1.1)
    warp = mix(t, 0.12, geo.outputs["Position"], n2.outputs["Color"]); L(warp, v.inputs["Vector"])
    crack = ramp(t, [(0.0, (0.12,) * 3), (0.012, (1, 1, 1))]); L(v.outputs["Distance"], crack.inputs[0])
    st = ramp(t, [(0.36, (1, 1, 1)), (0.62, (0, 0, 0))]); L(n1.outputs["Fac"], st.inputs[0])
    c = mix(t, st.outputs[0], tone.outputs[0], dark)
    sp = ramp(t, [(0.3, (.55, .55, .55)), (0.7, (1.35, 1.35, 1.35))]); L(n2.outputs["Fac"], sp.inputs[0])
    c = mix(t, 0.8, c, sp.outputs[0], "MULTIPLY")
    c = mix(t, 0.75, c, crack.outputs[0], "MULTIPLY")
    ao = N("AmbientOcclusion", i_Distance=0.12, samples=8)
    ar = ramp(t, [(0.35, (1, 1, 1)), (0.85, (0, 0, 0))]); L(ao.outputs["AO"], ar.inputs[0])
    n3 = N("TexNoise", i_Scale=1.1, i_Detail=5.0); L(geo.outputs["Position"], n3.inputs["Vector"])
    mr = ramp(t, [(0.44, (0, 0, 0)), (0.6, (1, 1, 1))]); L(n3.outputs["Fac"], mr.inputs[0])
    c = mix(t, ar.outputs[0], c, tuple(x * .35 for x in dark))
    c = mix(t, mix(t, 1.0, mr.outputs[0], (moss[3],) * 3, "MULTIPLY"), c, mix(t, sp.outputs[0], moss[:3], tuple(x * .5 for x in moss[:3])))
    if grime_axis:   # damp, dark foot of the walls
        s = N("SeparateXYZ"); L(geo.outputs["Position"], s.inputs[0])
        g = ramp(t, [(0.0, (.42, .45, .38)), (0.22, (1, 1, 1))])
        mm = N("Math", operation="DIVIDE"); mm.inputs[1].default_value = 5.0; L(s.outputs["Z"], mm.inputs[0]); L(mm.outputs[0], g.inputs[0])
        c = mix(t, 0.85, c, g.outputs[0], "MULTIPLY")
    b = N("BsdfPrincipled", i_Roughness=0.9); L(c, b.inputs["Base Color"])
    bump = N("Bump", i_Strength=0.7, i_Distance=0.02); L(n2.outputs["Fac"], bump.inputs["Height"]); L(bump.outputs[0], b.inputs["Normal"])
    o = N("OutputMaterial"); L(b.outputs[0], o.inputs[0])
    return m

def plain(name, col, var=0.5, rough=0.8, metal=0.0, translucent=0.0, grain=None):
    m, t, N = nodes(name); L = t.links.new
    geo = N("NewGeometry")
    r = ramp(t, [(0, tuple(c * (1 - var) for c in col)), (1, tuple(min(1, c * (1 + var)) for c in col))])
    L(geo.outputs["Random Per Island"], r.inputs[0]); c = r.outputs[0]
    if grain:
        mp = N("Mapping"); mp.inputs["Scale"].default_value = grain; L(geo.outputs["Position"], mp.inputs[0])
        n = N("TexNoise", i_Scale=6.0, i_Detail=8.0, i_Roughness=.7); L(mp.outputs[0], n.inputs["Vector"])
        g = ramp(t, [(0.3, (.3, .3, .3)), (0.7, (1.4, 1.4, 1.4))]); L(n.outputs["Fac"], g.inputs[0])
        c = mix(t, 0.9, c, g.outputs[0], "MULTIPLY")
    b = N("BsdfPrincipled", i_Roughness=rough, i_Metallic=metal); L(c, b.inputs["Base Color"])
    s = b.outputs[0]
    if translucent:
        tr = N("BsdfTranslucent"); L(c, tr.inputs[0]); mx = N("MixShader"); mx.inputs[0].default_value = translucent
        L(s, mx.inputs[1]); L(tr.outputs[0], mx.inputs[2]); s = mx.outputs[0]
    o = N("OutputMaterial"); L(s, o.inputs[0]); return m

WALL_M = stone("wall", (.50, .46, .38), (.17, .155, .12), (.10, .14, .05, .55))
FLOOR_M = stone("floor", (.40, .375, .33), (.13, .12, .10), (.09, .13, .04, .8), False)
MORTAR = plain("mortar", (.10, .09, .07), .1)
VAULT_M = stone("vault", (.36, .335, .29), (.10, .09, .075), (.07, .09, .04, .4), False)
LEAF = [plain("leaf%d" % i, c, .45, .55, 0, .3) for i, c in enumerate([(.07, .16, .03), (.12, .22, .04), (.24, .22, .05)])]
VINE = plain("vine", (.10, .07, .04), .3)
WOOD = plain("wood", (.17, .095, .045), .45, .75, grain=(1, 1, 8))
WOODH = plain("woodh", (.19, .11, .055), .45, .75, grain=(1, 8, 8))
IRON = plain("iron", (.05, .045, .04), .3, .6)
CLOTH = plain("cloth", (.23, .03, .03), .1, .95, grain=(3, 3, 3))
GOLD = plain("gold", (.55, .36, .10), .2, .45, grain=(5, 5, 5))

# --- stained glass ---------------------------------------------------------
PAL = np.array([(.75, .04, .04), (.05, .12, .75), (.95, .60, .07), (.05, .45, .15), (.45, .08, .50), (.08, .45, .70), (.95, .85, .55)])
def voronoi(w, h, pts):
    y, x = np.mgrid[0:h, 0:w]
    d = np.sqrt((x[..., None] - pts[:, 0]) ** 2 + (y[..., None] - pts[:, 1]) ** 2)
    i = np.argsort(d, axis=2)[..., :2]
    a, b = np.take_along_axis(d, i, 2).transpose(2, 0, 1)
    return i[..., 0], b - a
def lancet_image(k):
    w, h = 128, 320
    rs = np.random.RandomState(20 + k)
    pts, col = [], []
    for j in range(13):                      # a border of gems and a field of blue
        for x, c in ((7, 0 if j % 2 else 2), (120, 0 if j % 2 else 2)): pts.append((x, 12 + j * 24)); col.append(c)
    for j in range(60):
        pts.append((rs.uniform(20, 108), rs.uniform(4, 316))); col.append(rs.choice([1, 5, 1, 4, 3]))
    idx, edge = voronoi(w, h, np.array(pts))
    im = PAL[np.array(col)[idx]] * rs.uniform(.65, 1.25, len(pts))[idx][..., None]
    lead = edge < 2.6
    y, x = np.mgrid[0:h, 0:w]
    # a figure in a robe with a halo, and medallions above and below
    def shape(mask, c, m=2):
        nonlocal im, lead
        er = mask.copy()
        for _ in range(m):
            er = er & np.roll(er, 1, 0) & np.roll(er, -1, 0) & np.roll(er, 1, 1) & np.roll(er, -1, 1)
        im = np.where(mask[..., None], np.array(c), im); lead = (lead & ~mask) | (mask & ~er)
    robe = [(.70, .05, .05), (.06, .16, .70), (.10, .42, .16), (.50, .10, .45)][k % 4]
    top, bot = 120, 262
    hw = 15 + 17 * np.clip((y - top) / (bot - top), 0, 1)
    shape((y > top) & (y < bot) & (abs(x - 64) < hw), robe)
    shape((y > top + 8) & (y < bot) & (abs(x - 64) < hw * .32), (.95, .80, .45))
    shape((x - 64) ** 2 + (y - 104) ** 2 < 24 ** 2, (1.0, .70, .10))
    shape((x - 64) ** 2 + ((y - 106) / 1.25) ** 2 < 11 ** 2, (.95, .72, .52))
    shape((x - 64) ** 2 + (y - 46) ** 2 < 23 ** 2, PAL[(k * 2) % 7]); shape((x - 64) ** 2 + (y - 46) ** 2 < 11 ** 2, (1, .9, .6))
    shape((abs(x - 64) + abs(y - 290) < 25), PAL[(k * 2 + 2) % 7]); shape((abs(x - 64) + abs(y - 290) < 11), (1, .85, .4))
    # iron bars, a few broken panes
    bar = (y % 64 < 3)
    im = np.where((lead | bar)[..., None], .012, im)
    for j in range(2 + k % 3):
        c = rs.randint(0, len(pts)); im = np.where(((idx == c) & ~lead & ~bar)[..., None], (1.0, .97, .88), im)
    return im
def rose_image():
    n = 256; y, x = np.mgrid[0:n, 0:n]; dx, dy = (x - 127.5) / 128, (y - 127.5) / 128
    r, a = np.hypot(dx, dy), np.arctan2(dy, dx) + math.pi / 12
    s = np.floor(a / (math.pi / 6)).astype(int) % 12; f = np.abs(((a / (math.pi / 6)) % 1) - .5)
    im = np.where((s % 2 == 0)[..., None], PAL[1], PAL[0]) * 1.0
    im = np.where((r < .78)[..., None], np.where((s % 2 == 0)[..., None], PAL[2], PAL[5]), im)
    pet = np.hypot((r - .56) / .20, (f - 0) * r * .52 / .11) < 1
    im = np.where(pet[..., None], PAL[0], im); im = np.where((r < .30)[..., None], PAL[1], im); im = np.where((r < .17)[..., None], (1, .85, .4), im)
    lead = (f > .5 - .022 / np.maximum(r, .1)) & (r > .17)
    for q in (.17, .30, .78, .97): lead |= abs(r - q) < .018
    im = np.where(lead[..., None], .012, im)
    return im * np.random.RandomState(3).uniform(.8, 1.2, (32, 32)).repeat(8, 0).repeat(8, 1)[..., None]
def glass(name, im, glow, through):
    h, w = im.shape[:2]
    img = bpy.data.images.new(name, w, h, float_buffer=True); img.colorspace_settings.name = "Linear Rec.709"
    img.pixels.foreach_set(np.dstack([im[::-1], np.ones((h, w))]).astype(np.float32).ravel())
    m, t, N = nodes(name); L = t.links.new
    tx = N("TexImage", image=img); e = N("Emission", i_Strength=glow); L(tx.outputs[0], e.inputs[0])
    tr = N("BsdfTransparent"); L(mix(t, 1.0, tx.outputs[0], (through,) * 3, "MULTIPLY"), tr.inputs[0])
    lp = N("LightPath"); mx = N("MixShader"); L(lp.outputs["Is Shadow Ray"], mx.inputs[0]); L(e.outputs[0], mx.inputs[1]); L(tr.outputs[0], mx.inputs[2])
    o = N("OutputMaterial"); L(mx.outputs[0], o.inputs[0]); return m

# --- detail geometry -------------------------------------------------------
class Soup:
    def __init__(s): s.v, s.f, s.uv = [], [], []
    def box(s, c, half, ax=None, bevel=0.0):
        # a box with its front (+third axis) edges beveled
        X, Y, Z = ax or (Vector((1, 0, 0)), Vector((0, 1, 0)), Vector((0, 0, 1)))
        c = Vector(c); hx, hy, hz = half; b = min(bevel, hx * .5, hy * .5); n = len(s.v)
        for sx, sy in ((-1, -1), (1, -1), (1, 1), (-1, 1)): s.v.append(c + X * sx * hx + Y * sy * hy - Z * hz)
        for sx, sy in ((-1, -1), (1, -1), (1, 1), (-1, 1)): s.v.append(c + X * sx * hx + Y * sy * hy + Z * (hz - b))
        s.f += [(n + i, n + (i + 1) % 4, n + 4 + (i + 1) % 4, n + 4 + i) for i in range(4)]
        if b:
            for sx, sy in ((-1, -1), (1, -1), (1, 1), (-1, 1)): s.v.append(c + X * sx * (hx - b) + Y * sy * (hy - b) + Z * hz)
            s.f += [(n + 4 + i, n + 4 + (i + 1) % 4, n + 8 + (i + 1) % 4, n + 8 + i) for i in range(4)] + [(n + 8, n + 9, n + 10, n + 11)]
        else: s.f.append((n + 4, n + 5, n + 6, n + 7))
        s.f.append((n + 3, n + 2, n + 1, n))
    def leaf(s, p, n, size, up):
        n = n.normalized(); a = up.cross(n); a = a.normalized() if a.length > 1e-3 else n.orthogonal().normalized(); b = n.cross(a)
        th = random.gauss(0, .9); a, b = a * math.cos(th) + b * math.sin(th), b * math.cos(th) - a * math.sin(th); k = len(s.v)
        for x, y, z in ((0, .5, 0), (-.5, .1, .1), (-.25, -.4, 0), (0, -.6, .12), (.25, -.4, 0), (.5, .1, .1)): s.v.append(p + a * x * size + b * y * size + n * z * size)
        s.f.append(tuple(range(k, k + 6)))
    def obj(s, name, mat, group): return add(name, s.v, s.f, mat, group) if s.v else None

def in_lancet(u, y, grow=0.0):
    w = WIN_W + grow
    if y < WIN_Y0 - grow or abs(u) > w: return False
    if y <= WIN_Y1: return True
    return abs(u) < w * (1 - ((y - WIN_Y1) / (WIN_TOP + grow - WIN_Y1)) ** 1.7) if y < WIN_TOP + grow else False

def ashlar(frame, u0, u1, y0, y1, hole, group, rh=0.42, mat=WALL_M):
    # courses of blocks on a wall: frame(u, y, depth) -> point
    O = frame(0, 0, 0); X = (frame(1, 0, 0) - O); Y = (frame(0, 1, 0) - O); Z = (frame(0, 0, 1) - O)
    s, y = Soup(), y0
    row = 0
    while y < y1 - 0.02:
        h = min(rh * random.uniform(.85, 1.15), y1 - y)
        u = u0 - random.uniform(0, .5)
        while u < u1:
            w = random.uniform(.5, .95); a, b = max(u, u0), min(u + w, u1); u += w
            if b - a < .06: continue
            cells = [(a, b, y, y + h)]
            if any(hole(uu, yy) for uu in np.linspace(a, b, 7) for yy in np.linspace(y, y + h, 4)):   # cut around the window
                n, m = max(1, round((b - a) / .12)), 3
                cells = [(a + (b - a) * i / n, a + (b - a) * (i + 1) / n, y + h * j / m, y + h * (j + 1) / m) for i in range(n) for j in range(m)]
                cells = [c for c in cells if not hole((c[0] + c[1]) / 2, (c[2] + c[3]) / 2)]
            if random.random() < .015 and len(cells) == 1: continue
            d = random.uniform(-.012, .018)
            t = random.gauss(0, .008)
            for a2, b2, c2, e2 in cells:
                g = .011 if len(cells) == 1 else 0
                s.box(frame((a2 + b2) / 2, (c2 + e2) / 2, -.05 + d), ((b2 - a2) / 2 - g, (e2 - c2) / 2 - g, .05), ((X + Z * t).normalized(), Y, (Z - X * t).normalized()), .014 if g else 0)
        y += h; row += 1
    s.obj("ashlar", mat, group)
    # behind the joints, with the hole
    m = Soup(); n1, n2 = int((u1 - u0) / .1), int((y1 - y0) / .1)
    for i in range(n1):
        for j in range(n2):
            a, c = u0 + (u1 - u0) * i / n1, y0 + (y1 - y0) * j / n2; b, d = a + (u1 - u0) / n1, c + (y1 - y0) / n2
            if hole((a + b) / 2, (c + d) / 2): continue
            k = len(m.v); m.v += [frame(a, c, -.035), frame(b, c, -.035), frame(b, d, -.035), frame(a, d, -.035)]; m.f.append((k, k + 1, k + 2, k + 3))
    m.obj("mortar", MORTAR, group)

def ivy(frame, u0, u1, y0, y1, starts, group, hole=lambda u, y: False, density=1.0):
    O = frame(0, 0, 0); X = (frame(1, 0, 0) - O); Y = (frame(0, 1, 0) - O); Z = (frame(0, 0, 1) - O)
    leaves, stem = [Soup() for _ in LEAF], Soup()
    def walk(u, y, a, n, depth):
        for i in range(n):
            a += random.gauss(0, .28); a += .08 * math.sin(math.pi / 2 - a) 
            nu, ny = u + math.cos(a) * .07, y + math.sin(a) * .07
            if hole(nu, ny): a += .8; continue
            if not (u0 < nu < u1 and y0 < ny < y1): break
            d = (X * (nu - u) + Y * (ny - y)); L = d.length
            stem.box(frame((u + nu) / 2, (y + ny) / 2, .02), (L / 2, .007 * (1 + depth), .008), (d / L, Z.cross(d / L), Z))
            u, y = nu, ny
            for _ in range(np.random.poisson(1.9 * density)):
                p = frame(u + random.gauss(0, .085), y + random.gauss(0, .085), random.uniform(.03, .12))
                leaves[random.choice((0, 0, 0, 1, 1, 2))].leaf(p, Z + X * random.gauss(0, .5) + Y * random.gauss(.25, .5), random.uniform(.07, .14), Y)
            if depth and random.random() < .11: walk(u, y, a + random.choice((-1, 1)) * random.uniform(.5, 1.1), int(n * .55), depth - 1)
    for (u, y, a, n) in starts: walk(u, y, a, n, 2)
    for l, m in zip(leaves, LEAF): l.obj("ivy", m, group)
    stem.obj("vine", VINE, group)

def grass(pts, group):
    s = [Soup(), Soup()]
    for x, z, h in pts:
        for _ in range(random.randint(9, 18)):
            a = random.uniform(0, 2 * math.pi); d = Vector((math.cos(a), 0, math.sin(a))); w = d.cross(Vector((0, 1, 0))) * .008
            p = Vector((x + random.gauss(0, .035), 0, z + random.gauss(0, .035))); l = h * random.uniform(.5, 1.1); t = s[random.random() < .3]; k = len(t.v)
            m = p + d * l * .35 + Vector((0, l * .7, 0)); e = p + d * l * .95 + Vector((0, l * .8, 0))
            t.v += [p - w, p + w, m + w, m - w, e]; t.f += [(k, k + 1, k + 2, k + 3), (k + 3, k + 2, k + 4)]
    s[0].obj("grass", LEAF[1], group); s[1].obj("grass", LEAF[2], group)

# floor: flagstones, rubble, grass in the joints
fl = Soup(); z = -HZ; joints = []
UP = (Vector((1, 0, 0)), Vector((0, 0, -1)), Vector((0, 1, 0)))
while z < HZ - .01:
    h = min(random.uniform(.55, .95), HZ - z); x = -HX - random.uniform(0, .6)
    while x < HX:
        w = random.uniform(.6, 1.25); a, b = max(x, -HX), min(x + w, HX); x += w
        joints += [(b, z + random.uniform(0, h)), (random.uniform(a, b), z)]
        if b - a < .05 or random.random() < .02: continue
        tx, tz = random.gauss(0, .012), random.gauss(0, .012)
        n = Vector((tx, 1, tz)).normalized(); X = n.cross(Vector((0, 0, 1))).normalized() * -1; X = X if X.x > 0 else -X; Y = n.cross(X)
        fl.box(((a + b) / 2, -.06 + random.gauss(0, .006), z + h / 2), ((b - a) / 2 - .014, h / 2 - .014, .06), (X, Y, n), .02)
    z += h
fl.obj("flags", FLOOR_M, "floor")
add("earth", [(-HX, -.03, HZ), (HX, -.03, HZ), (HX, -.03, -HZ), (-HX, -.03, -HZ)], [(0, 1, 2, 3)], MORTAR, "floor")
gp = [(x, z, random.uniform(.08, .2)) for x, z in joints if random.random() < .30 + .6 * (abs(x) > 3.8)]
gp += [(random.choice((-1, 1)) * (HX - abs(random.gauss(0, .16))), random.uniform(-HZ, HZ), random.uniform(.15, .32)) for _ in range(170)]
grass(gp, "floorplants")
deb = Soup()
for _ in range(420):
    x, z = random.uniform(-HX, HX), random.uniform(-HZ, HZ)
    if random.random() > .10 + .9 * (abs(x) / HX) ** 3: continue
    r = random.uniform(.015, .06); a = random.uniform(0, 3)
    X = Vector((math.cos(a), 0, math.sin(a))); deb.box((x, r * .4, z), (r, r * .8, r * .6), (X, X.cross(Vector((0, 1, 0))), Vector((0, 1, 0))), r * .3)
deb.obj("debris", WALL_M, "floorplants")

# side walls
def side(sx): return lambda u, y, d: Vector((sx * (HX - d), y, u))
def anybay(u, y, g=0.0): return any(in_lancet(u - b, y, g) for b in BAYS)
imgs = [lancet_image(k) for k in range(4)]
for sx in (-1, 1):
    fr = side(sx); fr_ = (lambda u, y, d, fr=fr, sx=sx: fr(-sx * u * -1, y, d))
    ashlar(fr, -HZ, HZ, 0, WALL, anybay, "wall%+d" % sx)
    tr = Soup()                           # stone frames
    for b in BAYS:
        outline = [(-WIN_W, WIN_Y0), (-WIN_W, WIN_Y1)] + [(-WIN_W * (1 - t ** 1.7), WIN_Y1 + (WIN_TOP - WIN_Y1) * t) for t in (.2, .4, .6, .8, 1)]
        outline = outline + [(-u, y) for u, y in outline[-2::-1]]; outline.append(outline[0])
        for (u0, y0), (u1, y1) in zip(outline, outline[1:]):
            d = Vector((0, y1 - y0, u1 - u0)); n = max(1, round(d.length / .45)); dn = d.normalized(); Z = Vector((-sx, 0, 0))
            for i in range(n):
                t = (i + .5) / n; tr.box(fr(b + u0 + (u1 - u0) * t, y0 + (y1 - y0) * t, -.02), (d.length / n / 2 - .006, .085, .09), (dn, Z.cross(dn), Z), .02)
        k = BAYS.index(b); im = imgs[(k + (0 if sx > 0 else 2)) % 4]
        q = [fr(b + a * WIN_W * 1.02, y, -.07) for a, y in ((-1, WIN_Y0), (1, WIN_Y0), (1, WIN_TOP), (-1, WIN_TOP))]
        add("glass", q, [(0, 1, 2, 3)], glass("g%d%d" % (sx, k), im, 1.5 if sx > 0 else .9, 3.2 if sx > 0 else .8), "wall%+d" % sx, [(0, 0), (1, 0), (1, 1), (0, 1)])
    tr.obj("frame", VAULT_M, "wall%+d" % sx)
    st = []
    for u, n in ([(-8.6, 60), (-7.9, 34), (-4.3, 66), (-.9, 34), (.5, 62), (4.6, 60), (5.1, 40), (8.5, 64)] if sx < 0 else [(-8.4, 60), (-4.9, 40), (-.3, 60), (.4, 34), (4.2, 58), (8.4, 66)]):
        st += [(u + random.uniform(-.3, .3), .02, math.pi / 2 + random.uniform(-.4, .4), n), (u, .02, math.pi / 2 + random.uniform(-.7, .7), n // 2)]
    st += [(u, WALL - .03, -math.pi / 2, 24) for u in (-5.6, -1.2, 3.1, 7.7)]
    ivy(fr, -HZ, HZ, 0, WALL, st, "ivy%+d" % sx, lambda u, y: anybay(u, y, -.12))
    # pilasters
    for i, zc in enumerate((-4.5, 0.0, 4.5)):
        gname = "pil%+d%d" % (sx, i); s = Soup(); y = 0
        while y < WALL - .02:
            h = min(.55, WALL - y); w = .34 if y < .5 or y > 5 else .30; dp = .44 if y < .5 or y > 5 else .40
            for f in (-1, 1): s.box((sx * (HX - dp / 2), y + h / 2, zc + f * w / 2 - random.uniform(-.03, .03) * 0), (w / 2 - .004, h / 2 - .007, dp / 2), (Vector((0, 0, 1)), Vector((0, 1, 0)), Vector((-sx, 0, 0))), .018)
            y += h
        s.obj(gname, WALL_M, gname)
        if (i + sx) % 2 == 0: ivy(lambda u, y, d, zc=zc: Vector((sx * (HX - .42 - d), y, zc + u)), -.3, .3, 0, WALL, [(0, .02, 1.57, 60), (.1, .02, 1.4, 40)], gname, density=1.3)

# end walls
def endw(sz): return lambda u, y, d: Vector((u, y, sz * (HZ - d)))
def gable(x): 
    x = abs(x)
    return 7.6 + (3.2 - x) / 3.2 * 1.2 if x < 3.2 else 5.5 + (5 - x) / 1.8 * 2.1
ROSE = (0.0, 5.6, 1.45)
rose = lambda u, y: (u - ROSE[0]) ** 2 + (y - ROSE[1]) ** 2 < ROSE[2] ** 2
door = lambda u, y: abs(u) < 1.15 and y < 2.3 + 1.0 * (1 - (u / 1.15) ** 2) ** .6 if abs(u) < 1.15 else False
ashlar(endw(-1), -HX, HX, 0, 8.8, rose, "end-1"); ashlar(endw(1), -HX, HX, 0, 8.8, door, "end+1")
s = Soup()
for i in range(20):
    a = (i + .5) / 20 * 2 * math.pi; d = Vector((-math.sin(a), math.cos(a), 0))
    s.box((ROSE[0] + math.cos(a) * 1.5, ROSE[1] + math.sin(a) * 1.5, -HZ + .03), (.225, .11, .1), (d, Vector((0, 0, 1)).cross(d), Vector((0, 0, 1))), .02)
s.obj("roseframe", VAULT_M, "end-1")
r = ROSE[2] * 1.03
add("rose", [(-r, ROSE[1] - r, -HZ - .08), (r, ROSE[1] - r, -HZ - .08), (r, ROSE[1] + r, -HZ - .08), (-r, ROSE[1] + r, -HZ - .08)], [(0, 1, 2, 3)], glass("rose", rose_image(), 1.3, .6), "end-1", [(0, 0), (1, 0), (1, 1), (0, 1)])
s = Soup()                                # a cross in relief over the altar, niches at its sides
ZF = (Vector((1, 0, 0)), Vector((0, 1, 0)), Vector((0, 0, 1)))
s.box((0, 2.75, -HZ + .07), (.13, 1.05, .08), ZF, .03); s.box((0, 3.15, -HZ + .075), (.62, .13, .08), ZF, .03); s.obj("cross", GOLD, "end-1")
s = Soup()
for x in (-2.6, 2.6):
    s.box((x, 2.4, -HZ + .03), (.62, 1.25, .012), ZF); s.box((x, 1.1, -HZ + .1), (.72, .07, .12), ZF, .03)
s.obj("banner", CLOTH, "end-1")
s = Soup()
for x in (-2.6, 2.6):
    s.box((x, 2.6, -HZ + .05), (.06, .6, .01), ZF); s.box((x, 2.8, -HZ + .053), (.3, .06, .01), ZF); s.box((x, 3.6, -HZ + .06), (.7, .035, .03), ZF, .01)
s.obj("bannersign", GOLD, "end-1")
s = Soup()
for i in range(8): s.box((-1.0 + i * 2.0 / 7, 1.65, HZ + .06), (.138, 1.7, .04), (Vector((-1, 0, 0)), Vector((0, 1, 0)), Vector((0, 0, -1))), .02)
s.obj("door", WOOD, "end+1")
s = Soup()
for y in (.55, 1.6, 2.55): s.box((0, y, HZ + .0), (1.12, .055, .03), (Vector((-1, 0, 0)), Vector((0, 1, 0)), Vector((0, 0, -1))), .01)
s.box((0, 1.6, HZ), (.03, 1.7, .03), (Vector((-1, 0, 0)), Vector((0, 1, 0)), Vector((0, 0, -1)))); s.obj("doorirons", IRON, "end+1")
s = Soup()
for i in range(-1, 13):
    a = math.pi * i / 11; p = Vector((math.cos(a) * 1.3, 2.3 + math.sin(a) * 1.15, HZ - .03)) if 0 <= i <= 11 else None
    if p: d = Vector((-math.sin(a), math.cos(a), 0)); s.box(p, (.17, .15, .1), (d, Vector((0, 0, -1)).cross(d), Vector((0, 0, -1))), .02)
for x in (-1.3, 1.3):
    for j in range(5): s.box((x, .23 + j * .46, HZ - .03), (.15, .222, .1), (Vector((-1, 0, 0)), Vector((0, 1, 0)), Vector((0, 0, -1))), .02)
s.obj("doorframe", VAULT_M, "end+1")
ivy(endw(-1), -HX, HX, 0, 7, [(-4.7, .02, 1.6, 70), (-4.0, .02, 1.5, 46), (4.6, .02, 1.6, 74), (3.9, .02, 1.7, 40), (-1.6, .02, 1.7, 22)], "endivy-1", rose)
ivy(endw(1), -HX, HX, 0, 7, [(-4.6, .02, 1.6, 74), (-3.0, .02, 1.6, 46), (4.5, .02, 1.6, 60), (2.2, .02, 1.4, 64), (3.3, .02, 1.7, 40)], "endivy+1", door)

# vault: long courses of stone and a rib at every pier
VQ = []
for sx in (-1, 1):
    for k in (0, 1):
        (x0, y0), (x1, y1) = VAULT[k], VAULT[k + 1]
        a, b = Vector((sx * x0, y0, 0)), Vector((sx * x1, y1, 0)); Y = (b - a).normalized(); L = (b - a).length
        X = Vector((0, 0, 1)); Z = X.cross(Y); Z = Z if Z.y < 0 else -Z
        fr = lambda u, v, d, a=a, Y=Y, Z=Z: a + Vector((0, 0, u)) + Y * v + Z * d
        name = "vault%+d%d" % (sx, k)
        ashlar(fr, -HZ, HZ, 0, L, lambda u, y: False, name, .34, VAULT_M)
        s = Soup()
        for zc in (-9, -4.5, 0, 4.5, 9):
            for j in range(6): s.box(fr(zc, L * (j + .5) / 6, .03), (.17, L / 12 - .005, .09), (X, Y, Z), .03)
        s.obj("rib", WALL_M, name)
        if k == 0: ivy(fr, -HZ, HZ, 0, L, [(u, .02, 1.57 + random.gauss(0, .5), 26) for u in (-8.4, -5.2, -1.0, .8, 4.0, 7.9)], name)
        VQ.append((name, fr, L))

# nothing leaks in where the stones meet
s = Soup()
for sx in (-1, 1):
    for k in (0, 1):
        (x0, y0), (x1, y1) = VAULT[k], VAULT[k + 1]; a, b = Vector((sx * x0, y0, 0)), Vector((sx * x1, y1, 0)); Y = (b - a).normalized(); Z = Vector((0, 0, 1)).cross(Y); Z = Z if Z.y < 0 else -Z
        s.box((a + b) / 2 - Z * .2, ((b - a).length / 2 + .15, HZ + .3, .08), (Y, Vector((0, 0, 1)), Z))
s.obj("shell", MORTAR, "shell")

# --- the quads: name, origin (top left of the picture), right, down, pixels, tiles, visible groups, clearance
quads = []
def quad(name, o, r, d, px, tiles, vis, clear=.35, clip=None): quads.append(dict(name=name, o=list(o), r=list(r), d=list(d), px=px, tiles=tiles, vis=vis, clear=clear, clip=clip))
quad("floor", (-HX, 0, -HZ), (2 * HX, 0, 0), (0, 0, 2 * HZ), (512, 1024), (4, 8), ["floor", "floorplants"])
quad("wallL", (-HX, WALL, HZ), (0, 0, -2 * HZ), (0, -WALL, 0), (1024, 256), (8, 2), ["wall-1", "ivy-1"])
quad("wallR", (HX, WALL, -HZ), (0, 0, 2 * HZ), (0, -WALL, 0), (1024, 256), (8, 2), ["wall+1", "ivy+1"])
quad("altarend", (-HX, 8.8, -HZ), (2 * HX, 0, 0), (0, -8.8, 0), (512, 512), (4, 4), ["end-1", "endivy-1"], clip="gable")
quad("doorend", (HX, 8.8, HZ), (-2 * HX, 0, 0), (0, -8.8, 0), (512, 512), (4, 4), ["end+1", "endivy+1"], clip="gable")
for name, fr, L in VQ:
    sx = -1 if "-1" in name else 1
    if sx < 0: quad(name, fr(HZ, L, 0), (0, 0, -2 * HZ), fr(0, 0, 0) - fr(0, L, 0), (512, 64), (4, 1), [name])
    else: quad(name, fr(-HZ, L, 0), (0, 0, 2 * HZ), fr(0, 0, 0) - fr(0, L, 0), (512, 64), (4, 1), [name])
for sx in (-1, 1):
    for i, zc in enumerate((-4.5, 0.0, 4.5)):
        g = "pil%+d%d" % (sx, i); xi = sx * (HX - .40)
        quad(g + "f", (xi, WALL, zc - sx * -.3 * -1 * -1 if False else zc + (.3 if sx < 0 else -.3)), (0, 0, -.6 if sx < 0 else .6), (0, -WALL, 0), (32, 256), (1, 1), [g], .3)
        quad(g + "a", (sx * HX if sx < 0 else xi, WALL, zc + .3), (.4, 0, 0), (0, -WALL, 0), (32, 256), (1, 1), [g], .3)          # faces +z
        quad(g + "b", (xi if sx < 0 else HX, WALL, zc - .3), (-.4, 0, 0), (0, -WALL, 0), (32, 256), (1, 1), [g], .3)              # faces -z

# boxes: altar, dais, pews, fallen stones. Each face its own small picture
nbox = [0]
def prop(c, half, yaw=0.0, roll=0.0, pitch=0.0, mat=WALL_M, res=48, skip=(), bevel=.02):
    R = Matrix.Rotation(yaw, 3, "Y") @ Matrix.Rotation(pitch, 3, "X") @ Matrix.Rotation(roll, 3, "Z")
    X, Y, Z = R.col[0].copy(), R.col[1].copy(), R.col[2].copy(); c = Vector(c); hx, hy, hz = half
    g = "prop%d" % nbox[0]; nbox[0] += 1
    s = Soup(); s.box(c, (hx, hz, hy), (X, -Z, Y), 0); ob = s.obj(g, mat, g)
    P = lambda v: max(16, min(128, 2 ** round(math.log2(v * 2 * res))))
    for tag, n, r, u, hn, hr, hu in (("t", Y, X, -Z, hy, hx, hz), ("f", Z, X, Y, hz, hx, hy), ("k", -Z, -X, Y, hz, hx, hy), ("r", X, -Z, Y, hx, hz, hy), ("l", -X, Z, Y, hx, hz, hy)):
        if tag in skip: continue
        quad(g + tag, c + n * hn - r * hr + u * hu, r * 2 * hr, u * -2 * hu, (P(hr), P(hu)), (1, 1), [g], .02)
prop((0, .11, -7.7), (2.3, .11, 1.3), res=40, skip="k")
prop((0, .72, -8.0), (1.25, .5, .42), res=56, skip="k")
prop((0, 1.25, -8.0), (1.4, .05, .52), res=56, skip="k", mat=CLOTH)
def pew(x, z, yaw, tilt=0.0):
    c, s = math.cos(yaw), math.sin(yaw); at = lambda a, y, b: (x + a * c + b * s, y, z - a * s + b * c)
    prop(at(0, .43, 0), (1.05, .035, .2), yaw, tilt, mat=WOODH, res=50)
    prop(at(0, .72, -.2), (1.05, .26, .03), yaw, tilt, mat=WOODH, res=50, skip="lr")
    for a in (-.95, .95): prop(at(a, .21, 0), (.04, .21, .19), yaw, mat=WOOD, res=50, skip="t")
pew(-4.1, 1.9, 1.35); pew(4.0, -2.6, -1.75); pew(3.9, 6.6, -1.3, .07); pew(-4.0, -6.0, 1.75)
for x, z, r, y in ((-4.0, 5.9, .28, .4), (-4.45, 6.5, .2, 1.1), (-3.75, 6.75, .16, 2.0), (4.2, 1.5, .26, .8), (3.8, 2.1, .15, .1)):
    prop((x, r * .55, z), (r * 1.35, r * .7, r), y, random.uniform(-.25, .25), random.uniform(-.3, .3), res=60)

# --- light -----------------------------------------------------------------
sun = bpy.data.lights.new("sun", "SUN"); sun.energy = 9.0; sun.angle = math.radians(1.2); sun.color = (1, .93, .80)
so = bpy.data.objects.new("sun", sun); so.rotation_mode = "QUATERNION"; so.rotation_quaternion = B(SUN).to_track_quat("-Z", "Y"); sc.collection.objects.link(so)
for x, e, c in ((-1.5, 90, (.72, .82, 1)), (2.2, 60, (.80, .86, 1))):   # the sky's light, soft
    a = bpy.data.lights.new("fill", "AREA"); a.shape = "RECTANGLE"; a.size = 4; a.size_y = 15; a.energy = e * 4; a.color = c
    o = bpy.data.objects.new("fill", a); o.location = B((x, 6.9, 0)); sc.collection.objects.link(o)
u = bpy.data.lights.new("up", "AREA"); u.shape = "RECTANGLE"; u.size = 8; u.size_y = 16; u.energy = 110; u.color = (1, .88, .7)
o = bpy.data.objects.new("up", u); o.location = B((0, .6, 0)); o.rotation_euler = (math.pi, 0, 0); sc.collection.objects.link(o)

sc.render.engine = "CYCLES"; cy = sc.cycles; cy.samples = SPP; cy.use_denoising = False; cy.max_bounces = 5; cy.diffuse_bounces = 3; cy.transparent_max_bounces = 8
cy.filter_width = 1.1; cy.sample_clamp_indirect = 4; cy.device = "CPU"
sc.render.image_settings.file_format = "OPEN_EXR"; sc.render.image_settings.color_depth = "32"; sc.view_settings.view_transform = "Raw"
sc.render.use_persistent_data = True
cam = bpy.data.cameras.new("c"); cam.type = "ORTHO"; co = bpy.data.objects.new("c", cam); sc.collection.objects.link(co); sc.camera = co
cam.clip_start = .0005
for q in quads:
    if ONLY and not any(q["name"].startswith(k) for k in ONLY): continue
    o, r, d = (Vector(q[k]) for k in "ord"); n = d.cross(r).normalized(); 
    if n.dot(Vector((0, 4, 0)) - (o + r / 2 + d / 2)) < 0 and not q["name"].startswith("prop"): print("BACKWARDS", q["name"])
    w, h = q["px"]; W, H = r.length, d.length
    for g, obs in groups.items():
        for ob in obs: ob.visible_camera = g in q["vis"]
    X, Y, Z = B(r.normalized()), B(-d.normalized()), B(n)
    M = Matrix((X, Y, Z)).transposed().to_4x4(); M.translation = B(o + r / 2 + d / 2 + n * q["clear"]); co.matrix_world = M
    cam.clip_end = q["clear"] + .5
    # square pixels in the render: the taller of the two scales decides, then squeezed by numpy
    s = max(w / W, h / H); rw, rh = max(4, round(W * s)), max(4, round(H * s))
    sc.render.resolution_x, sc.render.resolution_y, sc.render.resolution_percentage = rw, rh, 100
    cam.ortho_scale = max(W, H); sc.render.filepath = os.path.join(OUT, "tmp.exr")
    bpy.ops.render.render(write_still=True)
    im = bpy.data.images.load(sc.render.filepath); a = np.empty(rw * rh * 4, np.float32); im.pixels.foreach_get(a); bpy.data.images.remove(im)
    np.save(os.path.join(OUT, q["name"] + ".npy"), a.reshape(rh, rw, 4)[::-1, :, :3])
json.dump(dict(quads=quads, sun=list(SUN), window=[WIN_W, WIN_Y0, WIN_Y1, WIN_TOP], bays=BAYS), open(os.path.join(OUT, "chapel.json"), "w"))
print("quads", len(quads))
