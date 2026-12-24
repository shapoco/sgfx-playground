"""The world around the lake: mountains, bare trees and a village under the moon,
rendered by Cycles as a strip of 360 degrees.
  blender -b --factory-startup --python panorama.py -- OUT_DIR [--preview]
Writes panorama.npy (linear RGBA, rows by equal steps of elevation)
"""
import bpy, sys, math, os
import numpy as np
from mathutils import Vector
OUT = sys.argv[sys.argv.index('--') + 1]; PREVIEW = '--preview' in sys.argv
bpy.ops.wm.read_factory_settings(use_empty=True)
scene = bpy.context.scene; rng = np.random.default_rng(11)
MOON_AZ, MOON_EL = math.radians(118), math.radians(24)

def noise(x, y, seed):
    r = np.random.default_rng(seed); T = r.random((256, 256))
    xi, yi = np.floor(x).astype(int), np.floor(y).astype(int); fx, fy = x - xi, y - yi
    fx, fy = fx * fx * (3 - 2 * fx), fy * fy * (3 - 2 * fy)
    g = lambda i, j: T[(xi + i) & 255, (yi + j) & 255]
    return (g(0, 0) * (1 - fx) + g(1, 0) * fx) * (1 - fy) + (g(0, 1) * (1 - fx) + g(1, 1) * fx) * fy
def fbm(x, y, o, seed, ridged=False):
    s = 0; a = 1; t = 0; w = 1
    for i in range(o):
        n = noise(x * 2 ** i + 17 * i, y * 2 ** i + 5 * i, seed + i)
        if ridged: n = (1 - np.abs(2 * n - 1)) ** 2 * w; w = np.clip(n * 1.8, 0, 1)
        s += a * n; t += a; a *= .5
    return s / t
VILLAGE = math.radians(-38)
def height(x, y):
    r = np.hypot(x, y); a = np.arctan2(y, x)
    shore = np.clip((r - 125 - 22 * fbm(x / 60 + 9, y / 60, 3, 3)) / 40, 0, 1)
    dv = np.abs((a - VILLAGE + math.pi) % (2 * math.pi) - math.pi)
    hills = shore * (2.2 + 40 * fbm(x / 420, y / 420, 5, 20) * np.clip((r - 140) / 700, 0, 1) * np.clip(dv / .5, .25, 1))
    m = np.clip((r - 900) / 2600, 0, 1) ** 1.2 * np.clip((9000 - r) / 3000, 0, 1)
    side = .55 + .75 * noise(a * 1.1 + 40, a * 0 + 3.3, 77)
    return hills + 1250 * m * side * fbm(x / 2300 + 4, y / 2300 + 7, 8, 50, True)

nA, nR = (900, 180) if PREVIEW else (2400, 420)
A = np.linspace(0, 2 * math.pi, nA, endpoint=False); R = np.geomspace(95, 8000, nR)
rr, aa = np.meshgrid(R, A, indexing='ij'); x, y = rr * np.cos(aa), rr * np.sin(aa); z = height(x, y)
V = np.stack([x, y, z], -1).reshape(-1, 3)
i = np.arange(nR - 1)[:, None] * nA + np.arange(nA)[None]; j = np.arange(nR - 1)[:, None] * nA + (np.arange(nA)[None] + 1) % nA
F = np.stack([i, i + nA, j + nA, j], -1).reshape(-1, 4)

HAZE = (.012, .024, .052)
def material(name, build, haze=2600.):
    m = bpy.data.materials.new(name); m.use_nodes = True; nt = m.node_tree; N = nt.nodes
    b = next(n for n in N if n.type == 'BSDF_PRINCIPLED'); b.inputs['Roughness'].default_value = .8
    build(nt, b); out = next(n for n in N if n.type == 'OUTPUT_MATERIAL')
    cam = N.new('ShaderNodeCameraData'); k = N.new('ShaderNodeMath'); k.operation = 'DIVIDE'; k.inputs[1].default_value = -haze
    e = N.new('ShaderNodeMath'); e.operation = 'EXPONENT'; em = N.new('ShaderNodeEmission'); em.inputs[0].default_value = (*HAZE, 1)
    mix = N.new('ShaderNodeMixShader'); L = nt.links.new
    L(cam.outputs['View Distance'], k.inputs[0]); L(k.outputs[0], e.inputs[0]); L(e.outputs[0], mix.inputs[0])
    L(em.outputs[0], mix.inputs[1]); L(b.outputs[0], mix.inputs[2]); L(mix.outputs[0], out.inputs[0]); return m
def snowy(lo, hi, under, scale=0):
    def f(nt, b):
        N = nt.nodes; L = nt.links.new; g = N.new('ShaderNodeNewGeometry'); s = N.new('ShaderNodeSeparateXYZ'); r = N.new('ShaderNodeMapRange')
        r.inputs[1].default_value = lo; r.inputs[2].default_value = hi; c = N.new('ShaderNodeMix'); c.data_type = 'RGBA'
        c.inputs[6].default_value = (*under, 1); c.inputs[7].default_value = (.80, .84, .92, 1)
        L(g.outputs['Normal'], s.inputs[0]); L(s.outputs[2], r.inputs[0]); L(r.outputs[0], c.inputs[0]); L(c.outputs[2], b.inputs['Base Color'])
    return f
def obj(name, V, F, mats, idx=None, smooth=False):
    me = bpy.data.meshes.new(name); me.from_pydata(V.tolist(), [], F.tolist()); me.update()
    for m in mats: me.materials.append(m)
    if idx is not None: me.polygons.foreach_set('material_index', idx)
    me.polygons.foreach_set('use_smooth', np.full(len(me.polygons), smooth))
    ob = bpy.data.objects.new(name, me); scene.collection.objects.link(ob); return ob
obj('land', V, F, [material('snow', snowy(.62, .80, (.055, .055, .07)))], smooth=True)

# bare trees: branches forking until they are twigs
def tree(seed, h):
    r = np.random.default_rng(seed); VV = []; FF = []
    def seg(a, b, ra, rb):
        d = (b - a) / np.linalg.norm(b - a); u = np.cross(d, (.3, .9, .1)); u /= np.linalg.norm(u); v = np.cross(d, u); n = len(VV); k = 3
        for p, q in ((a, ra), (b, rb)):
            for i in range(k):
                t = 2 * math.pi * i / k; VV.append(p + (u * math.cos(t) + v * math.sin(t)) * q)
        for i in range(k): FF.append((n + i, n + (i + 1) % k, n + k + (i + 1) % k, n + k + i))
    def grow(p, d, l, rad, depth):
        for _ in range(2):
            d = d + r.normal(0, .13, 3) + np.array((0, 0, .05)); d /= np.linalg.norm(d); q = p + d * l / 2; seg(p, q, rad, rad * .85); p = q; rad *= .85
        if depth == 0: return
        for _ in range(3 if r.random() < .55 else 2):
            e = d + r.normal(0, .46, 3); e /= np.linalg.norm(e); grow(p, e, l * r.uniform(.66, .86), rad * .66, depth - 1)
    grow(np.zeros(3), np.array((0, 0, 1.)), h * .27, h * .020, 6); return np.array(VV), np.array(FF)
bark = material('bark', snowy(.35, .75, (.020, .017, .018)))
trees = [obj(f't{i}', *tree(100 + i, 13), [bark]) for i in range(7)]
for t in trees: t.location = (0, 0, -9000)
def ground(x, y): return float(height(np.array([x]), np.array([y]))[0])
cnt = 0
for _ in range(9000):
    a = rng.uniform(0, 2 * math.pi); r = 150 * (1 + 3.2 * rng.random() ** 1.7); X, Y = r * math.cos(a), r * math.sin(a)
    dv = abs((a - VILLAGE + math.pi) % (2 * math.pi) - math.pi)
    if noise(np.array([X / 45 + 60]), np.array([Y / 45 + 60]), 5)[0] < .52 or (dv < .24 and rng.random() < .93): continue
    o = bpy.data.objects.new('t', trees[rng.integers(len(trees))].data); scene.collection.objects.link(o)
    o.location = (X, Y, ground(X, Y) - .3); o.rotation_euler = (0, 0, rng.uniform(0, 6.3)); s = rng.uniform(.7, 1.75); o.scale = (s, s, s * rng.uniform(.9, 1.15)); cnt += 1
    if cnt >= 1300: break
# the village
wall = material('wall', lambda nt, b: b.inputs['Base Color'].default_value.__setitem__(slice(0, 4), (.16, .11, .08, 1)))
def lit(nt, b): b.inputs['Emission Color'].default_value = (1, .50, .17, 1); b.inputs['Emission Strength'].default_value = 3.4
win = material('window', lit, 6000.); roof = material('roof', snowy(-2, -1, (1, 1, 1)))
def house(X, Y, w, d, h, rot, tower=0):
    g = ground(X, Y) - .5; VV = []; FF = []; M = []
    def quad(p, m): n = len(VV); VV.extend(p); FF.append(tuple(range(n, n + 4))); M.append(m)
    W, D = w / 2, d / 2; rh = w * .55; o = .5
    for (a, b) in (((-W, -D), (W, -D)), ((W, -D), (W, D)), ((W, D), (-W, D)), ((-W, D), (-W, -D))): quad([(*a, 0), (*b, 0), (*b, h), (*a, h)], 0)
    for s in (-1, 1):
        quad([(-W, s * D, h), (W, s * D, h), (0, s * D, h + rh), (0, s * D, h + rh)], 0)
        quad([(s * (W + o), -D - o, h - .4), (s * (W + o), D + o, h - .4), (0, D + o, h + rh + .3), (0, -D - o, h + rh + .3)], 2)
        for fl in range(int(h // 2.8)):
            for u in np.arange(-W + 1.3, W - .8, 2.1):
                if rng.random() < .62: quad([(u, s * (D + .05), fl * 2.8 + 1.1), (u + .95, s * (D + .05), fl * 2.8 + 1.1), (u + .95, s * (D + .05), fl * 2.8 + 2.3), (u, s * (D + .05), fl * 2.8 + 2.3)], 1)
            for u in np.arange(-D + 1.3, D - .8, 2.1):
                if rng.random() < .62: quad([(s * (W + .05), u, fl * 2.8 + 1.1), (s * (W + .05), u + .95, fl * 2.8 + 1.1), (s * (W + .05), u + .95, fl * 2.8 + 2.3), (s * (W + .05), u, fl * 2.8 + 2.3)], 1)
    if tower:
        for (a, b) in (((-2, -2), (2, -2)), ((2, -2), (2, 2)), ((2, 2), (-2, 2)), ((-2, 2), (-2, -2))):
            quad([(a[0], a[1] - D, 0), (b[0], b[1] - D, 0), (b[0], b[1] - D, tower), (a[0], a[1] - D, tower)], 0)
            quad([(a[0] * 1.2, a[1] * 1.2 - D, tower), (b[0] * 1.2, b[1] * 1.2 - D, tower), (0, -D, tower + 12), (0, -D, tower + 12)], 2)
            c = [(a[k] + b[k]) / 2 * 1.03 for k in (0, 1)]; t = [(b[k] - a[k]) * .14 for k in (0, 1)]
            quad([(c[0] - t[0], c[1] - t[1] - D, tower - 4), (c[0] + t[0], c[1] + t[1] - D, tower - 4), (c[0] + t[0], c[1] + t[1] - D, tower - 1.5), (c[0] - t[0], c[1] - t[1] - D, tower - 1.5)], 1)
    ob = obj('house', np.array(VV, float), np.array(FF), [wall, win, roof], np.array(M)); ob.location = (X, Y, g); ob.rotation_euler = (0, 0, rot)
for k in range(46):
    a = VILLAGE + rng.normal(0, .15); r = rng.uniform(168, 330); house(r * math.cos(a), r * math.sin(a), rng.uniform(6, 9), rng.uniform(8, 13), rng.choice([3, 5.8, 5.8]), rng.uniform(0, 3.1))
house(238 * math.cos(VILLAGE + .02), 238 * math.sin(VILLAGE + .02), 11, 22, 8.6, VILLAGE + 1.2, 25)
for k in range(9):   # lamps by the shore
    a = VILLAGE + (k - 4) * .055; X, Y = 158 * math.cos(a), 158 * math.sin(a)
    l = bpy.data.objects.new('l', bpy.data.lights.new('l', 'POINT')); l.data.energy = 2600; l.data.color = (1, .55, .22); l.data.shadow_soft_size = .5
    l.location = (X, Y, ground(X, Y) + 4.5); scene.collection.objects.link(l)

l = bpy.data.objects.new('moon', bpy.data.lights.new('moon', 'SUN')); l.data.energy = 1.5; l.data.color = (.72, .82, 1); l.data.angle = .01
d = Vector((math.cos(MOON_EL) * math.cos(MOON_AZ + .9), math.cos(MOON_EL) * math.sin(MOON_AZ + .9), math.sin(MOON_EL) + .12)); l.rotation_euler = d.to_track_quat('Z', 'Y').to_euler(); scene.collection.objects.link(l)
w = bpy.data.worlds.new('w'); scene.world = w; w.use_nodes = True
w.node_tree.nodes['Background'].inputs[0].default_value = (.030, .055, .12, 1); w.node_tree.nodes['Background'].inputs[1].default_value = .30
cam = bpy.data.objects.new('cam', bpy.data.cameras.new('cam')); scene.collection.objects.link(cam); scene.camera = cam
cam.location = (0, 0, .6); cam.rotation_euler = (math.pi / 2, 0, -math.pi / 2)    # the middle column looks along +X
cam.data.type = 'PANO'; cam.data.clip_end = 20000
cy = getattr(cam.data, 'cycles', cam.data); cy.panorama_type = 'EQUIRECTANGULAR'; cy.latitude_min = 0; cy.latitude_max = math.radians(39)
scene.render.engine = 'CYCLES'; scene.cycles.use_denoising = False; scene.cycles.samples = 10 if PREVIEW else 48; scene.cycles.max_bounces = 3
scene.cycles.sample_clamp_indirect = 1; scene.render.film_transparent = True
scene.render.resolution_x, scene.render.resolution_y = (1536, 200) if PREVIEW else (4096, 560)
scene.render.image_settings.file_format = 'OPEN_EXR'; scene.render.image_settings.color_mode = 'RGBA'; scene.render.image_settings.color_depth = '16'
print('trees', cnt, flush=True)
scene.render.filepath = f'{OUT}/panorama.exr'; bpy.ops.render.render(write_still=True)
im = bpy.data.images.load(f'{OUT}/panorama.exr'); W_, H_ = im.size
np.save(f'{OUT}/panorama.npy', np.array(im.pixels[:], np.float32).reshape(H_, W_, 4))   # row 0: the horizon
