"""The carousel: a detailed model lit by its own bulbs, baked by Cycles onto a light
one. The model has 8 equal sectors, so one sector is baked and its texture repeats
8 times around.   blender -b --factory-startup --python carousel.py -- OUT_DIR
Writes carousel.glb, carousel_far.glb (for the reflection), carousel.png, preview
"""
import bpy, sys, math, os, bmesh
import numpy as np
from mathutils import Matrix, Vector
OUT = sys.argv[sys.argv.index('--') + 1]; PREVIEW = '--preview' in sys.argv
MODELS = '--models' in sys.argv   # only the light models, no baking
os.makedirs(OUT, exist_ok=True)
bpy.ops.wm.read_factory_settings(use_empty=True)
scene = bpy.context.scene
N = 8
def material(name, color, metallic=0., rough=.45, emit=0.):
    m = bpy.data.materials.new(name); m.use_nodes = True
    b = next(n for n in m.node_tree.nodes if n.type == 'BSDF_PRINCIPLED')
    b.inputs['Base Color'].default_value = (*color, 1); b.inputs['Metallic'].default_value = metallic
    b.inputs['Roughness'].default_value = rough
    if emit: b.inputs['Emission Color'].default_value = (*color, 1); b.inputs['Emission Strength'].default_value = emit
    return m
gold = material('gold', (.95, .58, .16), .55, .38); ivory = material('ivory', (.90, .84, .70))
crimson = material('crimson', (.42, .012, .025), 0, .5); navy = material('navy', (.02, .05, .20), 0, .5)
wood = material('wood', (.30, .12, .045), 0, .35); cream = material('cream', (.88, .76, .52))
bulb = material('bulb', (1.0, .62, .26), 0, .5, 42.); mirror = material('mirror', (.75, .66, .52), .8, .22)
glow = material('glow', (1.0, .60, .28), 0, .5, 3.0)
high = []
def add(me, mats, name='h', smooth=True):
    ob = bpy.data.objects.new(name, me); scene.collection.objects.link(ob)
    for m in mats: me.materials.append(m)
    if smooth:
        for p in me.polygons: p.use_smooth = True
    high.append(ob); return ob
def lathe(profile, mats, pick, seg=192, wave=None):
    """profile [(r, z)], pick(i, k) -> material index of band i at segment k"""
    V = []; F = []; M = []
    for i, (r, z) in enumerate(profile):
        for k in range(seg):
            a = 2 * math.pi * k / seg; rr, zz = wave(i, a, r, z) if wave else (r, z)
            V.append((rr * math.cos(a), rr * math.sin(a), zz))
    for i in range(len(profile) - 1):
        for k in range(seg):
            k2 = (k + 1) % seg
            F.append((i * seg + k, i * seg + k2, (i + 1) * seg + k2, (i + 1) * seg + k)); M.append(pick(i, k))
    me = bpy.data.meshes.new('l'); me.from_pydata(V, [], F); me.update()
    ob = add(me, mats, smooth=False)
    for p, m in zip(me.polygons, M): p.material_index = m
    return ob
def tube(pts, r, mat, closed=False, res=3):
    cu = bpy.data.curves.new('t', 'CURVE'); cu.dimensions = '3D'; cu.bevel_depth = r; cu.bevel_resolution = res
    sp = cu.splines.new('POLY'); sp.points.add(len(pts) - 1); sp.use_cyclic_u = closed
    for p, q in zip(sp.points, pts): p.co = (*q, 1)
    ob = bpy.data.objects.new('t', cu); scene.collection.objects.link(ob); cu.materials.append(mat); high.append(ob); return ob
def ball(p, r, mat, sub=2):
    bm = bmesh.new(); bmesh.ops.create_icosphere(bm, subdivisions=sub, radius=r, matrix=Matrix.Translation(p))
    me = bpy.data.meshes.new('b'); bm.to_mesh(me); bm.free(); return add(me, [mat], 'ball')
def ring(r, z, t, mat, n=96):
    return tube([(r * math.cos(2 * math.pi * i / n), r * math.sin(2 * math.pi * i / n), z) for i in range(n)], t, mat, True)
def polar(r, a, z): return (r * math.cos(a), r * math.sin(a), z)

SEC = 2 * math.pi / N
# --- the platform: two steps, boards, a gilded rim -------------------------------
lathe([(5.75, .0), (5.75, .20), (5.25, .20), (5.25, .46)], [crimson, wood, cream], lambda i, k: (0, 1, 0)[i])
lathe([(5.25, .46), (1.0, .46)], [wood, cream], lambda i, k: (k // 4) % 2 and 0 or 0)
for r, t in ((5.75, .035), (5.25, .035)):
    ring(r, .20 if r > 5.5 else .46, t, gold)
for k in range(96):     # planks: thin gold inlays
    a = 2 * math.pi * k / 96; tube([polar(1.1, a, .462), polar(5.2, a, .462)], .006 if k % 12 else .02, gold, res=1)
ring(3.1, .462, .022, gold); ring(5.0, .462, .016, gold)
for k in range(N * 6):
    a = SEC * (k + .5) / 6; ball(polar(5.77, a, .10), .034, bulb, 1)
for k in range(N * 3):  # scrolls on the riser
    a = SEC * (k + .5) / 3
    tube([polar(5.27, a + .11 * math.cos(t) * (1 - t / 14), .33 + .09 * math.sin(t) * (1 - t / 14)) for t in np.linspace(0, 11, 40)], .010, gold)
# --- the column: mirrors in gilded frames --------------------------------------------
lathe([(1.15, .46), (1.15, .85), (1.0, .95), (1.0, 3.30), (1.25, 3.55), (1.6, 3.80)], [crimson, gold, cream, navy], lambda i, k: (0, 1, 2, 3, 1)[i])
for k in range(N):
    a = SEC * k
    for s in (-1, 1): tube([polar(1.03, a + s * .30, 1.05), polar(1.03, a + s * .30, 3.15)], .030, gold)
    P = [polar(1.03, a + .30 * math.cos(t), 2.75 + .32 * math.sin(t)) for t in np.linspace(0, math.pi, 24)]; tube(P, .035, gold)
    me = bpy.data.meshes.new('m'); g = 8
    V = [polar(1.012, a + .27 * (2 * i / g - 1), z) for z in (1.1, 2.9) for i in range(g + 1)]
    me.from_pydata(V, [], [(i, i + 1, g + 2 + i, g + 1 + i) for i in range(g)]); me.update(); add(me, [mirror])
    for z in (1.0, 1.35, 1.7, 2.05, 2.4, 2.75, 3.1): ball(polar(1.06, a + SEC / 2, z), .036, bulb, 1)
    ball(polar(1.08, a, 3.18), .09, gold)
# --- the ceiling, ribs with bulbs ---------------------------------------------------
lathe([(1.6, 3.80), (5.05, 3.92)], [cream, crimson], lambda i, k: 0)
for k in range(N * 2):
    a = SEC * k / 2; tube([polar(1.5, a, 3.77), polar(5.0, a, 3.88)], .035, gold)
    if k % 2 == 0:
        for r in np.linspace(1.9, 4.8, 6): ball(polar(r, a, 3.80 + (r - 1.6) * .03), .036, bulb, 1)
for r in (2.3, 3.4, 4.5): ring(r, 3.80 + (r - 1.6) * .035, .022, gold)
# --- the rounding boards: panels with scrolls, scallops ------------------------------
def scal(i, a, r, z):
    if i == 0: return r, z - .15 * abs(math.sin(a * N * 1.5)) ** .7
    return r, z
lathe([(5.22, 3.78), (5.22, 3.86), (5.30, 4.52), (5.42, 4.62), (5.30, 4.70)], [crimson, navy, gold, cream], lambda i, k: (0, (3 if (k // 8) % 3 == 1 else 1), 2, 2)[i], wave=scal)
ring(5.24, 3.88, .035, gold); ring(5.32, 4.50, .035, gold); ring(5.42, 4.62, .045, gold)
for k in range(N * 3):
    a = SEC * k / 3
    tube([polar(5.25, a, 3.88), polar(5.33, a, 4.52)], .035, gold)
    c = a + SEC / 6
    for s in (-1, 1):
        tube([polar(5.275 + .01, c + s * (.016 + .070 * (t / 12) * math.cos(t) * .9 + .022), 4.19 + .20 * (t / 12) * math.sin(t)) for t in np.linspace(1, 12, 44)], .013, gold)
    ball(polar(5.29, c, 4.19), .05, gold)
for k in range(N * 6):
    a = SEC * (k + .5) / 6; ball(polar(5.46, a, 4.62), .042, bulb, 1)
# --- the tent: stripes, gilded ribs, a crown ------------------------------------------
tent = [(5.30, 4.70), (4.4, 5.05), (3.2, 5.45), (2.0, 5.92), (.95, 6.50)]
def sag(i, a, r, z):
    c = abs(math.sin(a * N / 2 * 1.0)); return r * (1 - .02 * c), z - .07 * c * (i > 0)
lathe(tent, [crimson, ivory], lambda i, k: (k // 12) % 2, wave=sag)
for k in range(N):
    a = SEC * k; tube([polar(r + .01, a, z + .02) for r, z in tent], .040, gold)
    for t in np.linspace(.08, .95, 6):
        j = min(int(t * 4), 3); u = t * 4 - j
        r = tent[j][0] * (1 - u) + tent[j + 1][0] * u; z = tent[j][1] * (1 - u) + tent[j + 1][1] * u
        ball(polar(r + .03, a, z + .07), .040, bulb, 1)
lathe([(.95, 6.50), (1.12, 6.62), (.98, 6.78), (.62, 7.0), (.30, 7.35)], [gold, crimson], lambda i, k: 0 if i != 2 else 1)

# --- light ----------------------------------------------------------------------------
w = bpy.data.worlds.new('w'); scene.world = w; w.use_nodes = True
w.node_tree.nodes['Background'].inputs[0].default_value = (.10, .16, .34, 1); w.node_tree.nodes['Background'].inputs[1].default_value = .22
for z, r, e in ((3.35, 2.9, 420), (2.2, 6.9, 0)):
    if not e: continue
    for k in range(N):
        l = bpy.data.objects.new('p', bpy.data.lights.new('p', 'POINT')); l.data.energy = e / N * 1.0; l.data.color = (1, .66, .34)
        l.data.shadow_soft_size = .25; l.location = polar(r, SEC * (k + .5), z); scene.collection.objects.link(l)
for k in range(N):       # light from below on the boards and the tent
    l = bpy.data.objects.new('q', bpy.data.lights.new('q', 'POINT')); l.data.energy = 150; l.data.color = (1, .62, .32)
    l.data.shadow_soft_size = .4; l.location = polar(6.7, SEC * (k + .5), 5.2); scene.collection.objects.link(l)

# --- the light model ---------------------------------------------------------------------
# (profile, segments per sector, v range in the texture)
BANDS = [  # name, profile, seg, seg_far, v0, v1, rough share of the texture's height
    ('step', [(5.78, .0), (5.78, .21), (5.27, .21), (5.27, .47)], 4, 2, .00, .11),
    ('deck', [(5.27, .47), (3.1, .47), (1.12, .47)], 4, 2, .11, .29),
    ('column', [(1.12, .47), (1.04, .95), (1.03, 3.30), (1.6, 3.79)], 2, 1, .29, .50),
    ('ceiling', [(1.6, 3.79), (3.4, 3.83), (5.20, 3.88)], 3, 2, .50, .64),
    ('boards', [(5.24, 3.70), (5.33, 4.52), (5.46, 4.62), (5.32, 4.71)], 6, 2, .64, .80),
    ('tent', [(5.32, 4.71), (3.2, 5.46), (.98, 6.52)], 4, 2, .80, .96),
    ('crown', [(.98, 6.52), (1.14, 6.62), (.62, 7.0), (.28, 7.37)], 2, 1, .96, 1.0),
]
MID = dict(step=3, deck=3, column=1, ceiling=2, boards=4, tent=4, crown=1)   # segments per sector, middle distance
def light_model(name, far, sectors, flip_first=False):
    V = []; F = []; UV = []
    for n, prof, seg, segf, v0, v1 in BANDS:
        seg = MID[n] if far == 'mid' else segf if far else seg
        if far == 'mid' and n in ('tent', 'column'): pass
        elif far: prof = [prof[0], prof[-1]] if n in ('deck', 'ceiling') else prof if n == 'column' else ([prof[0], prof[1], prof[-1]] if n != 'crown' else [prof[0], prof[1], prof[-1]])
        L = [0]
        for (r, z), (q, y) in zip(prof, prof[1:]): L.append(L[-1] + math.hypot(q - r, y - z))
        for s in range(sectors):
            base = len(V)
            for (r, z), l in zip(prof, L):
                for k in range(seg + 1):
                    a = SEC * (s + k / seg - .5)
                    # between the corners of the polygon the round one bulges: keep the area
                    V.append(polar(r, a, z)); UV.append((k / seg, v0 + (v1 - v0) * (.02 + .96 * l / L[-1])))
            for i in range(len(prof) - 1):
                for k in range(seg):
                    a = base + i * (seg + 1) + k; F.append((a, a + 1, a + seg + 2, a + seg + 1))
    me = bpy.data.meshes.new(name); me.from_pydata(V, [], F); me.update()
    uv = me.uv_layers.new(name='uv')
    for l in me.loops: uv.data[l.index].uv = UV[l.vertex_index]
    ob = bpy.data.objects.new(name, me); scene.collection.objects.link(ob); return ob
if not MODELS:
    # one mesh: baking from hundreds of objects takes minutes
    bpy.context.view_layer.update()
    bpy.ops.object.select_all(action='DESELECT')
    for o in high: o.select_set(True)
    bpy.context.view_layer.objects.active = high[0]
    bpy.ops.object.convert(target='MESH'); bpy.ops.object.join()
    high = [bpy.context.view_layer.objects.active]
    print('detailed model', len(high[0].data.polygons), 'faces', flush=True)
    sector = light_model('sector', False, 1)
    for p in sector.data.polygons: p.use_smooth = False
    tex = bpy.data.materials.new('baked'); tex.use_nodes = True
    tn = tex.node_tree.nodes.new('ShaderNodeTexImage'); tex.node_tree.nodes.active = tn
    SIZE = 256 if PREVIEW else 1024
    im = bpy.data.images.new('bake', SIZE, SIZE, float_buffer=True); tn.image = im
    sector.data.materials.append(tex)
    scene.render.engine = 'CYCLES'; scene.cycles.use_denoising = False; scene.cycles.samples = 14 if PREVIEW else 120
    scene.cycles.max_bounces = 5; scene.cycles.sample_clamp_indirect = 2; scene.cycles.sample_clamp_direct = 6
    b = scene.render.bake; b.use_selected_to_active = True; b.cage_extrusion = .10; b.max_ray_distance = .32; b.margin = 0
    bpy.ops.object.select_all(action='DESELECT')
    for o in high: o.select_set(True)
    sector.select_set(True); bpy.context.view_layer.objects.active = sector
    bpy.ops.object.bake(type='COMBINED')
    A = np.array(im.pixels[:], np.float32).reshape(SIZE, SIZE, 4)[::-1, :, :3]
    np.save(f'{OUT}/carousel_bake.npy', A)

    if PREVIEW:
        sector.hide_render = True
        cam = bpy.data.objects.new('cam', bpy.data.cameras.new('cam')); scene.collection.objects.link(cam); scene.camera = cam
        d = Vector((-.2, -1, .02)).normalized(); cam.location = Vector((0, 0, 3.2)) + d * 19
        cam.rotation_euler = (-d).to_track_quat('-Z', 'Y').to_euler(); cam.data.lens = 50
        scene.render.resolution_x = scene.render.resolution_y = 640; scene.cycles.samples = 20
        scene.view_settings.view_transform = 'Standard'
        scene.render.filepath = f'{OUT}/carousel_preview.png'; bpy.ops.render.render(write_still=True)
for name, far in (('carousel', False), ('carousel_mid', 'mid'), ('carousel_far', True)):
    ob = light_model(name, far, N)
    m = bpy.data.materials.new('m_' + name); m.use_nodes = True; ob.data.materials.append(m)
    print(name, sum(len(p.vertices) - 2 for p in ob.data.polygons), 'tris')
    bpy.ops.object.select_all(action='DESELECT'); ob.select_set(True); bpy.context.view_layer.objects.active = ob
    bpy.ops.export_scene.gltf(filepath=f'{OUT}/{name}.glb', export_format='GLB', use_selection=True, export_animations=False)
