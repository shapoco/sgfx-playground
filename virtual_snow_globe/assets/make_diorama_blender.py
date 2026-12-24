# Christmas Eve virtual vignette diorama, modelled in Blender (bpy,
# headless) and exported to glTF for ShapoGFX (gltf2cpp).
#
#   blender -b --factory-startup -noaudio --python assets/make_diorama_blender.py -- assets/out
#
# Outputs (into the directory after "--", assets/out/ when none is given;
# not kept in the repository): diorama.blend, diorama.glb, textures/*.png.
# ../make_models.sh runs this and gltf2cpp.
#
# Diorama coordinates (metres, Blender native = the app's frame):
#   X right, Y towards the top of the screen (back of the scene),
#   Z out of the screen / up from the ground.
# The screen plane is z = 0 and 10 m wide (x, y in [-5, 5]); the
# ground lies at z = -1.5, i.e. sunk 1.5 m behind the screen, and
# extends to +/-11 m so it continues past the screen edges when the
# device is tilted. The house roof rises to about z = +3, in front
# of the screen plane, so the diorama pops out of the display.
# glTF export is +Y up, so the app rotates the model +90 degrees
# about X to get back to this frame.
#
# The mesh is deliberately simple (a few thousand triangles) and the
# textures are 128-256 px: the frame rate on the CoreP4X matters more
# than detail. Falling snow and the tree lights are animated in the
# app, not modelled here.

import math
import os

import bpy
import numpy as np
from mathutils import Vector

import sys

_args = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
ASSETS = os.path.abspath(_args[0]) if _args else os.path.join(
    os.path.dirname(os.path.abspath(__file__)), "out")
TEXDIR = os.path.join(ASSETS, "textures")
os.makedirs(TEXDIR, exist_ok=True)

GROUND_Z = -1.5
rng = np.random.default_rng(20261224)

# ------------------------------------------------------------------ scene
bpy.ops.wm.read_factory_settings(use_empty=True)
scene = bpy.context.scene
scene.unit_settings.system = "METRIC"


def make_image(name, size, pixels):
    """pixels: (h, w, 3) float 0..1, row 0 at the top."""
    h, w = pixels.shape[:2]
    img = bpy.data.images.new(name, w, h, alpha=False)
    rgba = np.ones((h, w, 4), dtype=np.float32)
    rgba[:, :, :3] = pixels[::-1]  # Blender rows are bottom-up
    img.pixels.foreach_set(rgba.ravel())
    img.filepath_raw = os.path.join(TEXDIR, name + ".png")
    img.file_format = "PNG"
    img.save()
    img.pack()
    return img


def brick_texture():
    s = 256
    y, x = np.mgrid[0:s, 0:s].astype(np.float32)
    row_h, brick_w, mortar = 16, 42, 3
    row = (y // row_h).astype(int)
    offset = (row % 2) * (brick_w // 2)
    col = ((x + offset) // brick_w).astype(int)
    in_mortar = ((y % row_h) < mortar) | (((x + offset) % brick_w) < mortar)
    shade = rng.random((s // row_h + 1, s // brick_w + 2)).astype(np.float32)
    v = shade[row, col]
    base = np.stack(
        [
            0.52 + 0.20 * v,
            0.20 + 0.09 * v,
            0.15 + 0.06 * v,
        ],
        axis=-1,
    )
    # a few darker, bluer bricks for variety
    dark = v < 0.18
    base[dark] *= np.array([0.72, 0.78, 0.95], dtype=np.float32)
    base[in_mortar] = np.array([0.62, 0.58, 0.52], dtype=np.float32)
    base *= 0.94 + 0.10 * rng.random((s, s, 1)).astype(np.float32)
    return make_image("brick", s, np.clip(base, 0, 1))


def shingle_texture():
    s = 128
    y, x = np.mgrid[0:s, 0:s].astype(np.float32)
    row = (y // 16).astype(int)
    col = ((x + (row % 2) * 12) // 24).astype(int)
    shade = rng.random((s // 16 + 1, s // 24 + 2)).astype(np.float32)
    v = shade[row, col]
    edge = ((y % 16) < 2) | (((x + (row % 2) * 12) % 24) < 2)
    base = np.stack([0.16 + 0.10 * v, 0.13 + 0.07 * v, 0.16 + 0.09 * v], -1)
    base[edge] *= 0.55
    return make_image("shingle", s, np.clip(base, 0, 1))


def snow_texture():
    s = 128
    base = np.ones((s, s, 3), dtype=np.float32) * np.array(
        [0.90, 0.93, 1.0], dtype=np.float32
    )
    base *= 0.90 + 0.14 * rng.random((s, s, 1)).astype(np.float32)
    sparkle = rng.random((s, s)) > 0.997
    base[sparkle] = 1.0
    return make_image("snow", s, np.clip(base, 0, 1))


def wood_texture():
    s = 128
    y, x = np.mgrid[0:s, 0:s].astype(np.float32)
    plank = (x // 26).astype(int)
    shade = rng.random(s // 26 + 2).astype(np.float32)[plank]
    grain = 0.92 + 0.08 * np.sin(x * 1.7 + 6.0 * np.sin(y * 0.05))
    base = np.stack(
        [0.34 + 0.14 * shade, 0.19 + 0.08 * shade, 0.10 + 0.05 * shade], -1
    )
    base *= grain[:, :, None]
    base[(x % 26) < 2] *= 0.5
    return make_image("wood", s, np.clip(base, 0, 1))


def foliage_texture():
    s = 128
    v = rng.random((s // 4, s // 4)).astype(np.float32)
    v = np.kron(v, np.ones((4, 4), dtype=np.float32))
    base = np.stack(
        [0.05 + 0.07 * v, 0.16 + 0.16 * v, 0.09 + 0.09 * v], axis=-1
    )
    return make_image("foliage", s, np.clip(base, 0, 1))


def window_texture():
    # Warm lamplight: bright centre, amber edges, a hint of curtains.
    s = 128
    y, x = np.mgrid[0:s, 0:s].astype(np.float32)
    u, v = x / s, y / s
    glow = np.exp(-(((u - 0.5) / 0.42) ** 2 + ((v - 0.55) / 0.45) ** 2))
    base = np.stack(
        [
            0.78 + 0.42 * glow,
            0.34 + 0.55 * glow,
            0.05 + 0.34 * glow,
        ],
        axis=-1,
    )
    curtain = (u < 0.14) | (u > 0.86)
    base[curtain] *= np.array([0.55, 0.38, 0.30], dtype=np.float32)
    return make_image("window", s, np.clip(base, 0, 1))


TEX = {
    "brick": brick_texture(),
    "shingle": shingle_texture(),
    "snow": snow_texture(),
    "wood": wood_texture(),
    "foliage": foliage_texture(),
    "window": window_texture(),
}


def material(name, color, tex=None, emission=None, vertex_color=False):
    mat = bpy.data.materials.new(name)
    mat.use_nodes = True
    mat.use_backface_culling = True
    bsdf = mat.node_tree.nodes["Principled BSDF"]
    bsdf.inputs["Base Color"].default_value = (*color, 1.0)
    bsdf.inputs["Roughness"].default_value = 0.95
    if tex is not None:
        node = mat.node_tree.nodes.new("ShaderNodeTexImage")
        node.image = TEX[tex]
        mat.node_tree.links.new(node.outputs["Color"], bsdf.inputs["Base Color"])
    if vertex_color:
        node = mat.node_tree.nodes.new("ShaderNodeVertexColor")
        node.layer_name = "Color"
        mat.node_tree.links.new(node.outputs["Color"], bsdf.inputs["Base Color"])
    if emission is not None:
        for key in ("Emission Color", "Emission"):
            if key in bsdf.inputs:
                bsdf.inputs[key].default_value = (*emission, 1.0)
                break
        if "Emission Strength" in bsdf.inputs:
            bsdf.inputs["Emission Strength"].default_value = 1.6
    return mat


MAT = {
    "brick": material("Brick", (0.62, 0.28, 0.20), "brick"),
    "shingle": material("Shingle", (0.20, 0.16, 0.20), "shingle"),
    "snow": material("Snow", (0.80, 0.87, 1.0), "snow"),
    "ground": material("GroundSnow", (0.85, 0.89, 1.0), "snow", vertex_color=True),
    "wood": material("Wood", (0.42, 0.25, 0.13), "wood"),
    "wood_dark": material("WoodDark", (0.30, 0.18, 0.10), "wood"),
    "foliage": material("Foliage", (0.10, 0.28, 0.15), "foliage"),
    "foliage_dark": material("FoliageDark", (0.06, 0.18, 0.11), "foliage"),
    "window": material(
        "WindowGlow", (1.0, 0.72, 0.34), "window", emission=(1.0, 0.62, 0.25)
    ),
    "cream": material("CreamTrim", (0.94, 0.88, 0.76)),
    "red": material("Red", (0.78, 0.10, 0.09)),
    "carrot": material("Carrot", (0.92, 0.42, 0.08)),
    "coal": material("Coal", (0.05, 0.05, 0.07)),
    "stone": material("Stone", (0.42, 0.45, 0.52)),
    "gold": material("GoldStar", (1.0, 0.76, 0.22), emission=(1.0, 0.66, 0.16)),
    "scarf": material("Scarf", (0.72, 0.12, 0.16)),
}


def finish(obj, mat=None, uv_scale=None, smooth=False):
    if mat is not None:
        obj.data.materials.append(MAT[mat])
    if uv_scale is not None and obj.data.uv_layers:
        uv = obj.data.uv_layers.active.data
        for loop in uv:
            loop.uv.x *= uv_scale[0]
            loop.uv.y *= uv_scale[1]
    if smooth:
        for poly in obj.data.polygons:
            poly.use_smooth = True
    return obj


def box(name, loc, dims, mat, rot=(0, 0, 0), uv_scale=None):
    bpy.ops.mesh.primitive_cube_add(location=loc, rotation=rot)
    obj = bpy.context.object
    obj.name = name
    obj.dimensions = dims
    bpy.ops.object.transform_apply(location=False, rotation=False, scale=True)
    return finish(obj, mat, uv_scale)


def cylinder(name, loc, radius, depth, mat, rot=(0, 0, 0), vertices=12):
    bpy.ops.mesh.primitive_cylinder_add(
        vertices=vertices, radius=radius, depth=depth, location=loc, rotation=rot
    )
    obj = bpy.context.object
    obj.name = name
    return finish(obj, mat, smooth=True)


def cone(name, loc, r1, r2, depth, mat, rot=(0, 0, 0), vertices=14):
    bpy.ops.mesh.primitive_cone_add(
        vertices=vertices,
        radius1=r1,
        radius2=r2,
        depth=depth,
        location=loc,
        rotation=rot,
    )
    obj = bpy.context.object
    obj.name = name
    return finish(obj, mat, (3, 1), smooth=True)


def sphere(name, loc, scale, mat, segments=11, rings=8):
    bpy.ops.mesh.primitive_uv_sphere_add(
        segments=segments, ring_count=rings, radius=1.0, location=loc
    )
    obj = bpy.context.object
    obj.name = name
    obj.scale = scale
    bpy.ops.object.transform_apply(location=False, rotation=False, scale=True)
    return finish(obj, mat, smooth=True)


def ico(name, loc, scale, mat, subdivisions=1):
    bpy.ops.mesh.primitive_ico_sphere_add(
        subdivisions=subdivisions, radius=1.0, location=loc
    )
    obj = bpy.context.object
    obj.name = name
    obj.scale = scale
    bpy.ops.object.transform_apply(location=False, rotation=False, scale=True)
    return finish(obj, mat, smooth=True)


def torus(name, loc, major, minor, mat, rot=(0, 0, 0)):
    bpy.ops.mesh.primitive_torus_add(
        major_segments=13,
        minor_segments=6,
        major_radius=major,
        minor_radius=minor,
        location=loc,
        rotation=rot,
    )
    obj = bpy.context.object
    obj.name = name
    return finish(obj, mat, smooth=True)


def limb(name, a, b, radius, mat):
    """Cylinder between two points (arms, shovel handle, garland wire)."""
    a, b = Vector(a), Vector(b)
    mid = (a + b) / 2
    direction = b - a
    bpy.ops.mesh.primitive_cylinder_add(
        vertices=8, radius=radius, depth=direction.length, location=mid
    )
    obj = bpy.context.object
    obj.name = name
    obj.rotation_mode = "QUATERNION"
    obj.rotation_quaternion = Vector((0, 0, 1)).rotation_difference(
        direction.normalized()
    )
    return finish(obj, mat, smooth=True)


def custom_mesh(name, verts, faces, mat, uvs=None, colors=None):
    mesh = bpy.data.meshes.new(name)
    mesh.from_pydata(verts, [], faces)
    mesh.update()
    obj = bpy.data.objects.new(name, mesh)
    bpy.context.collection.objects.link(obj)
    if uvs is not None:
        layer = mesh.uv_layers.new(name="UVMap")
        for poly in mesh.polygons:
            for i, vi in enumerate(poly.vertices):
                layer.data[poly.loop_start + i].uv = uvs[vi]
    if colors is not None:
        layer = mesh.color_attributes.new(
            name="Color", type="FLOAT_COLOR", domain="POINT"
        )
        for i, c in enumerate(colors):
            layer.data[i].color = (*c, 1.0)
    return finish(obj, mat)


# ------------------------------------------------------------------ ground
def ground():
    n = 17  # 17x17 cells, 22 m across
    extent = 11.0
    verts, uvs, colors = [], [], []
    for j in range(n + 1):
        for i in range(n + 1):
            x = -extent + 2 * extent * i / n
            y = -extent + 2 * extent * j / n
            # Gentle drifts away from the house and the path.
            d_house = max(abs(x + 0.7) - 2.8, abs(y - 1.1) - 2.2, 0.0)
            drift = 0.10 * math.sin(x * 0.9 + 1.7) * math.sin(y * 0.7 - 0.4)
            drift *= min(1.0, d_house / 2.5)
            edge = max(abs(x), abs(y))
            rise = 0.35 * max(0.0, (edge - 8.5) / 2.5) ** 2
            z = GROUND_Z + drift + rise
            verts.append((x, y, z))
            uvs.append(((x + extent) / 3.0, (y + extent) / 3.0))
            # Night snow, warmed by the window light in front of the
            # house, darkening past the screen rectangle (|x|,|y| > 5).
            r, g, b = 0.40, 0.50, 0.78
            pool = math.exp(
                -(((x + 0.85) / 2.6) ** 2 + ((y + 2.9) / 1.9) ** 2)
            )
            pool += 0.55 * math.exp(
                -(((x + 2.2) / 1.1) ** 2 + ((y + 1.7) / 1.2) ** 2)
            )
            pool += 0.55 * math.exp(
                -(((x - 0.9) / 1.1) ** 2 + ((y + 1.7) / 1.2) ** 2)
            )
            r += 0.55 * pool
            g += 0.32 * pool
            b += 0.02 * pool
            # Soft contact shadows under house / tree / snowman.
            for cx, cy, s in ((-0.85, 0.70, 3.0), (2.80, -1.45, 1.5), (-3.25, -2.05, 1.1)):
                sh = math.exp(-(((x - cx) / s) ** 2 + ((y - cy) / (s * 0.8)) ** 2))
                r, g, b = r * (1 - 0.22 * sh), g * (1 - 0.22 * sh), b * (1 - 0.16 * sh)
            outside = max(abs(x) - 5.0, abs(y) - 5.0, 0.0)
            fade = max(0.16, math.exp(-outside / 3.0))
            colors.append((r * fade, g * fade, b * fade))
    faces = []
    for j in range(n):
        for i in range(n):
            a = j * (n + 1) + i
            faces.append((a, a + 1, a + n + 2, a + n + 1))
    custom_mesh("Ground", verts, faces, "ground", uvs, colors)


# ------------------------------------------------------------------- house
HX, HY = -0.85, 0.70  # house centre
HW, HD = 4.2, 3.6  # width (x), depth (y)
WALL_TOP = GROUND_Z + 2.4  # z = 0.9
RIDGE_Z = GROUND_Z + 4.1  # z = 2.6, pops 2.6 m in front of the screen


def window(name, cx, cy, cz, w, h, facing="south"):
    """Warm window with cream frame and cross mullions on a wall."""
    t = 0.09
    if facing == "south":
        box(name + "Frame", (cx, cy, cz), (w + 0.18, t, h + 0.18), "cream")
        box(name + "Pane", (cx, cy - 0.03, cz), (w, t, h), "window")
        box(name + "MullV", (cx, cy - 0.07, cz), (0.06, 0.05, h), "cream")
        box(name + "MullH", (cx, cy - 0.07, cz), (w, 0.05, 0.06), "cream")
        box(name + "SillSnow", (cx, cy - 0.08, cz - h / 2 - 0.10),
            (w + 0.30, 0.24, 0.12), "snow")
    elif facing in ("east", "west"):
        s = 1 if facing == "east" else -1
        box(name + "Frame", (cx, cy, cz), (t, w + 0.18, h + 0.18), "cream")
        box(name + "Pane", (cx + s * 0.03, cy, cz), (t, w, h), "window")
        box(name + "MullV", (cx + s * 0.07, cy, cz), (0.05, 0.06, h), "cream")
        box(name + "MullH", (cx + s * 0.07, cy, cz), (0.05, w, 0.06), "cream")
        box(name + "SillSnow", (cx + s * 0.08, cy, cz - h / 2 - 0.10),
            (0.24, w + 0.30, 0.12), "snow")


def house():
    front_y = HY - HD / 2
    # Walls and a snow skirt against the base.
    box("HouseWalls", (HX, HY, (GROUND_Z + WALL_TOP) / 2),
        (HW, HD, WALL_TOP - GROUND_Z), "brick", uv_scale=(4.6, 2.7))
    box("HouseSnowSkirt", (HX, HY, GROUND_Z + 0.16),
        (HW + 0.35, HD + 0.35, 0.34), "snow")
    # Gable triangles (south / north ends): the ridge runs front to
    # back, so the cute triangular gable faces the viewer and the
    # roof slopes fall to the east and west.
    for s, nm in ((-1, "GableSouth"), (1, "GableNorth")):
        y = HY + s * HD / 2
        verts = [
            (HX - HW / 2, y, WALL_TOP),
            (HX + HW / 2, y, WALL_TOP),
            (HX, y, RIDGE_Z - 0.10),
        ]
        face = (1, 0, 2) if s > 0 else (0, 1, 2)
        custom_mesh(nm, verts, [face], "brick",
                    uvs=[(0, 0), (4.2, 0), (2.1, 1.7)])
    # Roof slabs (east / west slopes) with snow on top.
    rise = RIDGE_Z - WALL_TOP
    half = HW / 2 + 0.42
    slope = math.hypot(half, rise + 0.10)
    ang = math.atan2(rise + 0.10, half)
    for s, nm in ((-1, "West"), (1, "East")):
        cx = HX + s * half / 2
        cz = (WALL_TOP - 0.10 + RIDGE_Z) / 2
        box("Roof" + nm, (cx, HY, cz), (slope, HD + 0.7, 0.16),
            "shingle", rot=(0, s * ang, 0), uv_scale=(1.4, 3))
        nx, nz = s * math.sin(ang), math.cos(ang)
        box("RoofSnow" + nm,
            (cx + nx * 0.15 - s * 0.08, HY, cz + nz * 0.15 + 0.04),
            (slope * 0.90, HD + 0.76, 0.14), "snow", rot=(0, s * ang, 0),
            uv_scale=(2.5, 3.5))
    cylinder("RidgeSnow", (HX, HY, RIDGE_Z + 0.05), 0.14, HD + 0.55,
             "snow", rot=(math.pi / 2, 0, 0), vertices=10)
    # Icicles along the front gable eave.
    for i in range(7):
        x = HX - HW / 2 + 0.25 + i * (HW - 0.5) / 6
        z = WALL_TOP + rise * (1 - abs(x - HX) / (HW / 2)) - 0.22
        cone("Icicle%d" % i, (x, front_y - 0.30, z),
             0.04, 0.0, 0.30, "snow", rot=(math.pi, 0, 0), vertices=6)
    # Chimney with a snow cap.
    box("Chimney", (HX + 1.05, HY - 0.20, RIDGE_Z + 0.05),
        (0.72, 0.72, 1.9), "brick", uv_scale=(2.4, 1.7))
    box("ChimneyCap", (HX + 1.05, HY - 0.20, RIDGE_Z + 1.04),
        (0.92, 0.92, 0.16), "stone")
    box("ChimneySnow", (HX + 1.05, HY - 0.20, RIDGE_Z + 1.20),
        (0.98, 0.98, 0.18), "snow")
    # Door with wreath, step and a lantern beside it.
    box("DoorFrame", (HX - 0.15, front_y - 0.03, GROUND_Z + 1.02),
        (1.02, 0.12, 2.14), "cream")
    box("Door", (HX - 0.15, front_y - 0.08, GROUND_Z + 0.98),
        (0.86, 0.10, 1.98), "wood")
    torus("Wreath", (HX - 0.15, front_y - 0.18, GROUND_Z + 1.72),
          0.27, 0.085, "foliage", rot=(math.pi / 2, 0, 0))
    for i in range(6):
        a = i * math.pi / 3
        ico("WreathBerry%d" % i,
            (HX - 0.15 + 0.27 * math.cos(a), front_y - 0.26,
             GROUND_Z + 1.55 + 0.27 * math.sin(a)),
            (0.05, 0.05, 0.05), "red")
    ico("DoorKnob", (HX + 0.18, front_y - 0.16, GROUND_Z + 0.98),
        (0.055, 0.055, 0.055), "gold")
    box("DoorStep", (HX - 0.15, front_y - 0.42, GROUND_Z + 0.10),
        (1.25, 0.75, 0.20), "stone")
    box("DoorStepSnow", (HX - 0.15, front_y - 0.42, GROUND_Z + 0.24),
        (1.30, 0.80, 0.10), "snow")
    # Front windows and side windows.
    window("WindowFrontL", HX - 1.55, front_y - 0.02, GROUND_Z + 1.55, 0.95, 1.05)
    window("WindowFrontR", HX + 1.45, front_y - 0.02, GROUND_Z + 1.55, 0.95, 1.05)
    window("WindowEast", HX + HW / 2 + 0.02, HY + 0.2, GROUND_Z + 1.55,
           0.9, 1.0, "east")
    window("WindowWest", HX - HW / 2 - 0.02, HY + 0.2, GROUND_Z + 1.55,
           0.9, 1.0, "west")
    # Round attic window in the south gable.
    torus("AtticFrame", (HX, front_y - 0.06, WALL_TOP + 0.78),
          0.34, 0.07, "cream", rot=(math.pi / 2, 0, 0))
    cylinder("AtticPane", (HX, front_y - 0.04, WALL_TOP + 0.78),
             0.32, 0.08, "window", rot=(math.pi / 2, 0, 0), vertices=16)
    box("AtticMullV", (HX, front_y - 0.10, WALL_TOP + 0.78),
        (0.05, 0.05, 0.62), "cream")
    box("AtticMullH", (HX, front_y - 0.10, WALL_TOP + 0.78),
        (0.62, 0.05, 0.05), "cream")


# ------------------------------------------------------- snowman and tree
def snowman():
    cx, cy = -3.25, -2.05
    sphere("SnowmanBase", (cx, cy, GROUND_Z + 0.58), (0.70, 0.65, 0.62), "snow")
    sphere("SnowmanHead", (cx, cy, GROUND_Z + 1.58), (0.47, 0.45, 0.47), "snow")
    # Face looks south (towards the viewer at the bottom of the screen).
    for s in (-1, 1):
        ico("SnowmanEye%d" % (s > 0), (cx + s * 0.15, cy - 0.37, GROUND_Z + 1.72),
            (0.045, 0.045, 0.045), "coal")
        ico("SnowmanCheek%d" % (s > 0), (cx + s * 0.27, cy - 0.32, GROUND_Z + 1.52),
            (0.07, 0.04, 0.055), "red")
    cone("SnowmanNose", (cx, cy - 0.58, GROUND_Z + 1.60), 0.075, 0.0, 0.42,
         "carrot", rot=(-math.pi / 2, 0, 0), vertices=8)
    for i, dz in enumerate((0.78, 0.52, 0.27)):
        ico("SnowmanButton%d" % i, (cx, cy - 0.55 + 0.05 * i, GROUND_Z + dz),
            (0.055, 0.055, 0.055), "coal")
    torus("SnowmanScarf", (cx, cy, GROUND_Z + 1.22), 0.44, 0.12, "scarf")
    box("SnowmanScarfTail", (cx + 0.34, cy - 0.30, GROUND_Z + 0.78),
        (0.20, 0.07, 0.62), "scarf", rot=(0.18, 0, -0.15))
    # Twig arms.
    limb("SnowmanArmL", (cx - 0.45, cy, GROUND_Z + 0.95),
         (cx - 1.05, cy - 0.10, GROUND_Z + 1.45), 0.035, "wood_dark")
    limb("SnowmanArmR", (cx + 0.45, cy, GROUND_Z + 0.95),
         (cx + 1.02, cy - 0.06, GROUND_Z + 1.30), 0.035, "wood_dark")
    limb("SnowmanFingerL", (cx - 1.05, cy - 0.10, GROUND_Z + 1.45),
         (cx - 1.22, cy - 0.16, GROUND_Z + 1.68), 0.022, "wood_dark")
    limb("SnowmanFingerR", (cx + 1.02, cy - 0.06, GROUND_Z + 1.30),
         (cx + 1.20, cy - 0.12, GROUND_Z + 1.52), 0.022, "wood_dark")
    # Red shovel stuck in the snow beside the snowman.
    sx, sy = cx + 1.18, cy - 0.62
    sphere("ShovelMound", (sx, sy, GROUND_Z + 0.05), (0.42, 0.38, 0.20), "snow")
    limb("ShovelHandle", (sx, sy, GROUND_Z + 0.18),
         (sx + 0.34, sy - 0.10, GROUND_Z + 1.18), 0.045, "wood")
    torus("ShovelGrip", (sx + 0.40, sy - 0.12, GROUND_Z + 1.30),
          0.13, 0.04, "red", rot=(0.3, -0.35, 0))
    box("ShovelBlade", (sx - 0.06, sy + 0.02, GROUND_Z + 0.16),
        (0.56, 0.10, 0.68), "red", rot=(0.32, 0, 0.30))


def tree():
    cx, cy = 2.80, -1.45
    cylinder("TreeTrunk", (cx, cy, GROUND_Z + 0.35), 0.17, 0.75, "wood_dark")
    tiers = [(1.38, 1.55, 0.95), (1.10, 1.45, 1.95), (0.82, 1.35, 2.85),
             (0.52, 1.15, 3.65)]
    for i, (r, h, base) in enumerate(tiers):
        cone("TreeTier%d" % i, (cx, cy, GROUND_Z + base + h / 2), r, 0.06, h,
             "foliage", vertices=14)
        # Snow resting on each tier: a flatter, paler cone near its top.
        cone("TreeSnow%d" % i, (cx, cy, GROUND_Z + base + h * 0.78),
             r * 0.52, 0.05, h * 0.42, "snow", vertices=14)
    ico("TreeStar", (cx, cy, GROUND_Z + 4.92), (0.23, 0.23, 0.34), "gold")
    sphere("TreeSkirt", (cx, cy, GROUND_Z + 0.06), (1.15, 1.05, 0.22), "snow")
    # Presents under the tree.
    box("PresentA", (cx - 0.95, cy - 0.75, GROUND_Z + 0.24),
        (0.52, 0.52, 0.48), "red", rot=(0, 0, 0.4))
    box("PresentARibbon", (cx - 0.95, cy - 0.75, GROUND_Z + 0.50),
        (0.56, 0.14, 0.06), "gold", rot=(0, 0, 0.4))
    box("PresentB", (cx + 0.85, cy - 0.85, GROUND_Z + 0.19),
        (0.42, 0.42, 0.38), "foliage", rot=(0, 0, -0.3))
    box("PresentBRibbon", (cx + 0.85, cy - 0.85, GROUND_Z + 0.40),
        (0.46, 0.12, 0.06), "cream", rot=(0, 0, -0.3))


def props():
    # Stepping-stone path from the door towards the viewer.
    for i in range(6):
        y = -1.65 - i * 0.78
        x = HX - 0.15 + 0.22 * math.sin(i * 1.3)
        cylinder("PathStone%d" % i, (x, y, GROUND_Z + 0.045),
                 0.34 - 0.012 * i, 0.09, "stone", vertices=7)
        cylinder("PathSnow%d" % i, (x + 0.06, y + 0.05, GROUND_Z + 0.10),
                 0.24 - 0.010 * i, 0.05, "snow", vertices=7)
    # Snow mounds and bushes with snowy tops.
    for i, (x, y, s) in enumerate(
        [(-4.6, 0.4, 0.8), (2.2, 2.9, 0.9), (-2.6, 3.6, 1.1),
         (4.8, 1.8, 0.75), (-4.9, -3.4, 0.9), (1.4, -4.3, 0.8),
         (5.2, -3.2, 1.0), (-1.8, -5.2, 1.1)]
    ):
        sphere("Mound%d" % i, (x, y, GROUND_Z - 0.06), (s, s * 0.85, s * 0.24),
               "snow", segments=10, rings=6)
    for i, (x, y) in enumerate([(-3.6, -0.2), (2.35, -0.1), (-4.3, 2.2)]):
        sphere("Bush%d" % i, (x, y, GROUND_Z + 0.34), (0.55, 0.5, 0.42),
               "foliage_dark", segments=10, rings=7)
        sphere("BushSnow%d" % i, (x, y, GROUND_Z + 0.62), (0.48, 0.44, 0.26),
               "snow", segments=10, rings=6)
    # Distant pines so the ground continues into a dark treeline
    # when the device is tilted and the edges come into view.
    spots = [
        (-7.5, 4.5, 3.4), (-5.5, 6.5, 4.2), (-2.5, 7.5, 3.6), (0.5, 8.0, 4.6),
        (3.5, 7.2, 3.8), (6.5, 5.5, 4.4), (8.0, 2.5, 3.4), (-8.2, 1.0, 3.8),
        (8.4, -1.5, 3.2), (-8.0, -3.0, 3.0), (7.2, -4.5, 2.8), (-6.8, -5.5, 2.6),
        (4.5, -7.0, 2.4), (-3.5, -7.5, 2.5),
    ]
    for i, (x, y, h) in enumerate(spots):
        cone("Pine%d" % i, (x, y, GROUND_Z + h / 2 + 0.3), h * 0.30, 0.05, h,
             "foliage_dark", vertices=8)
        cone("PineSnow%d" % i, (x, y, GROUND_Z + h * 0.82 + 0.3),
             h * 0.15, 0.04, h * 0.36, "snow", vertices=8)
        cylinder("PineTrunk%d" % i, (x, y, GROUND_Z + 0.25), 0.11, 0.6,
                 "wood_dark", vertices=7)
    # A low fence along the front-left, half buried in snow.
    for i in range(5):
        x = -5.2 + i * 0.95
        box("FencePost%d" % i, (x, -4.6 + 0.10 * i, GROUND_Z + 0.42),
            (0.13, 0.13, 0.95), "wood_dark", rot=(0, 0.03 * (i % 2), 0))
        box("FencePostSnow%d" % i, (x, -4.6 + 0.10 * i, GROUND_Z + 0.94),
            (0.20, 0.20, 0.10), "snow")
    box("FenceRail", (-3.3, -4.4, GROUND_Z + 0.66), (4.1, 0.07, 0.16),
        "wood_dark", rot=(0, 0, 0.05))


ground()
house()
snowman()
tree()
props()

def join_by_material():
    """Merge the static diorama into one mesh per material: fewer
    nodes/primitives for gltf2cpp and a better vertex-cache hit rate
    on the board. Nothing in the model is animated by node."""
    groups = {}
    for obj in list(bpy.data.objects):
        if obj.type != "MESH":
            continue
        key = obj.data.materials[0].name if obj.data.materials else "None"
        groups.setdefault(key, []).append(obj)
    for key, objs in groups.items():
        if len(objs) < 2:
            objs[0].name = "Mat_" + key
            continue
        bpy.ops.object.select_all(action="DESELECT")
        for obj in objs:
            obj.select_set(True)
        bpy.context.view_layer.objects.active = objs[0]
        bpy.ops.object.join()
        bpy.context.object.name = "Mat_" + key


join_by_material()

# A camera and light so the .blend is pleasant to open by hand; the
# glTF exporter ignores them for the app (export_cameras/lights off).
bpy.ops.object.camera_add(location=(0, -13, 9), rotation=(math.radians(58), 0, 0))
bpy.ops.object.light_add(type="SUN", location=(6, -6, 12))

tris = 0
for obj in bpy.data.objects:
    if obj.type == "MESH":
        obj.data.calc_loop_triangles()
        tris += len(obj.data.loop_triangles)
print("diorama: %d objects, %d triangles" % (len(bpy.data.objects), tris))

bpy.ops.wm.save_as_mainfile(filepath=os.path.join(ASSETS, "diorama.blend"))
bpy.ops.export_scene.gltf(
    filepath=os.path.join(ASSETS, "diorama.glb"),
    export_format="GLB",
    export_apply=True,
    export_yup=True,
    export_cameras=False,
    export_lights=False,
)
print("diorama: wrote diorama.blend and diorama.glb")
