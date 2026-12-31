"""The sanpo: blender --background --factory-startup --python make_sanpo_blender.py
A tray of thin boards with its corners cut, on a hollow body with a hole in three sides. Writes the
triangles with their places in the texture (out/sanpo_mesh.npz); sanpo_light.py and make_sanpo.py go on
from there. Centimeters."""
import math, os
import bpy, bmesh
import numpy as np

OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "out")
os.makedirs(OUT, exist_ok=True)
bpy.ops.wm.read_factory_settings(use_empty=True)
scene = bpy.context.scene

# (Blender's z is up: x, y, z here are x, -z, y of the program)
TRAY, CUT, FLOOR, RIM_TOP, RIM = 3.9, 1.15, 1.9, 2.62, 0.17
BODY, BCUT, THICK, LOW = 2.62, 0.72, 0.17, -2.6


def octagon(half, cut):
    h, k = half, half - cut
    return [(h, -k), (h, k), (k, h), (-k, h), (-h, k), (-h, -k), (-k, -h), (k, -h)]


def inset(half, cut, d):
    return octagon(half - d, cut - d * (2 - math.sqrt(2)))


def obj(name, bm, board):
    me = bpy.data.meshes.new(name)
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    bm.to_mesh(me)
    bm.free()
    o = bpy.data.objects.new(name, me)
    scene.collection.objects.link(o)
    return o


def prism(name, ring, z0, z1):
    bm = bmesh.new()
    a = [bm.verts.new((x, y, z0)) for x, y in ring]
    b = [bm.verts.new((x, y, z1)) for x, y in ring]
    bm.faces.new(a[::-1]), bm.faces.new(b)
    n = len(ring)
    for i in range(n):
        bm.faces.new((a[i], a[(i + 1) % n], b[(i + 1) % n], b[i]))
    return obj(name, bm, 0)


def tube(name, outer, inner, z0, z1):
    bm = bmesh.new()
    n = len(outer)
    v = [[bm.verts.new((x, y, z)) for x, y in r] for r, z in ((outer, z0), (outer, z1), (inner, z1), (inner, z0))]
    for i in range(n):
        j = (i + 1) % n
        for k in range(4):
            bm.faces.new((v[k][i], v[k][j], v[(k + 1) % 4][j], v[(k + 1) % 4][i]))
    return obj(name, bm, 0)


HOLE = 18                                               # corners of a hole


def hole(axis):
    """a round hole that rises to a point, with shoulders"""
    pts = []
    for i in range(HOLE):
        a = 2 * math.pi * i / HOLE + math.pi / 2
        s, c = math.sin(a), math.cos(a)
        r = 0.86
        x, z = r * c, r * s * 0.92
        if s > 0:                                        # the point
            k = max(0, 1 - abs(c) / 0.62)
            z += 0.52 * k ** 1.7
        pts.append((x, z - 0.60))
    bm = bmesh.new()
    rows = []
    for d in (1.5, 4.0):
        rows.append([bm.verts.new((x, -d, z) if axis == 0 else ((d, x, z) if axis == 1 else (-d, x, z))) for x, z in pts])
    bm.faces.new(rows[0]), bm.faces.new(rows[1][::-1])
    for i in range(HOLE):
        j = (i + 1) % HOLE
        bm.faces.new((rows[0][i], rows[1][i], rows[1][j], rows[0][j]))
    return obj("hole%d" % axis, bm, 0)


parts = [prism("floor", inset(TRAY, CUT, RIM * .5), FLOOR - 0.24, FLOOR),
         tube("rim", octagon(TRAY, CUT), inset(TRAY, CUT, RIM), FLOOR - 0.12, RIM_TOP),
         tube("body", octagon(BODY, BCUT), inset(BODY, BCUT, THICK), LOW, FLOOR - 0.2)]
# The edges of the boards are broken, those of the holes (cut afterwards) stay sharp
for n, o in enumerate(parts):
    b = o.modifiers.new("bevel", "BEVEL")
    b.width, b.segments, b.limit_method, b.angle_limit = (0.045 if n else 0.02), 1, "ANGLE", math.radians(40)
    b.harden_normals = False
    bpy.context.view_layer.objects.active = o
    for q in scene.objects:
        q.select_set(q is o)
    bpy.ops.object.modifier_apply(modifier="bevel")
for a in range(3):
    h = hole(a)
    m = parts[2].modifiers.new("cut", "BOOLEAN")
    m.operation, m.object, m.solver = "DIFFERENCE", h, "EXACT"
    h.hide_render = True
bpy.context.view_layer.update()
dg = bpy.context.evaluated_depsgraph_get()
me = bpy.data.meshes.new_from_object(parts[2].evaluated_get(dg))
parts[2].modifiers.clear()
parts[2].data = me
for o in list(scene.objects):
    if o.name.startswith("hole"):
        bpy.data.objects.remove(o)

for n, o in enumerate(parts):
    a = o.data.attributes.new("board", "INT", "FACE")
    for i in range(len(o.data.polygons)):
        a.data[i].value = n
    bpy.context.view_layer.objects.active = o
    for q in scene.objects:
        q.select_set(q is o)
for o in parts:
    o.select_set(True)
bpy.context.view_layer.objects.active = parts[1]
bpy.ops.object.join()
o = bpy.context.view_layer.objects.active
bpy.ops.object.shade_smooth()
w = o.modifiers.new("weighted", "WEIGHTED_NORMAL")
w.keep_sharp, w.weight = True, 100
o.data.use_auto_smooth, o.data.auto_smooth_angle = True, math.radians(60)
t = o.modifiers.new("tri", "TRIANGULATE")
t.keep_custom_normals = True
bpy.ops.object.modifier_apply(modifier="weighted")
bpy.ops.object.modifier_apply(modifier="tri")

bpy.ops.object.mode_set(mode="EDIT")
bpy.ops.mesh.select_all(action="SELECT")
bpy.ops.uv.smart_project(angle_limit=math.radians(50), island_margin=0.004, area_weight=0.0, correct_aspect=True, scale_to_bounds=False)
bpy.ops.uv.select_all(action="SELECT")
bpy.ops.uv.pack_islands(rotate=True, margin=0.004)
bpy.ops.object.mode_set(mode="OBJECT")

me = o.data
me.calc_normals_split()
n = len(me.polygons)
pos = np.array([[me.vertices[me.loops[l].vertex_index].co[:] for l in p.loop_indices] for p in me.polygons])
nor = np.array([[me.loops[l].normal[:] for l in p.loop_indices] for p in me.polygons])
uv = np.array([[me.uv_layers.active.data[l].uv[:] for l in p.loop_indices] for p in me.polygons])
board = np.array([me.attributes["board"].data[i].value for i in range(n)])
ids = np.array([[me.loops[l].vertex_index for l in p.loop_indices] for p in me.polygons])
np.savez(os.path.join(OUT, "sanpo_mesh.npz"), pos=pos, nor=nor, uv=uv, board=board, ids=ids)
print("sanpo:", len(me.vertices), "vertices", n, "triangles")
