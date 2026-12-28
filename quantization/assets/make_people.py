"""The people: a news caster (a mesh and cubes), one who walks with an umbrella
and one at a table (cubes only, with the red core in them).
  blender -b --factory-startup --python make_people.py -- caster ../app/caster_model.hpp
Units: 10 cm; y up, z towards the viewer."""
import os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import numpy as np
import lib
from lib import capsule, smin, grad, nets, decimate, onto, box, ellipsoid

WHO, OUT = sys.argv[-2:]
none, nof = np.zeros((0, 3)), np.zeros((0, 3), int)


def union(*d):
    return np.minimum.reduce(d)


def head(p, c, nod=0.0):
    c = np.array(c, float)
    q = p - c
    cs, sn = np.cos(nod), np.sin(nod)
    q = np.stack([q[..., 0], q[..., 1] * cs + q[..., 2] * sn, -q[..., 1] * sn + q[..., 2] * cs], -1)
    skull = ellipsoid(q, [0, 0.20, -0.08], [0.80, 0.95, 0.98])
    jaw = ellipsoid(q, [0, -0.50, 0.16], [0.56, 0.72, 0.68])
    d = smin(skull, jaw, 0.35)
    d = smin(d, capsule(q, [0, 0.10, 0.84], [0, -0.24, 1.02], 0.09, 0.15), 0.10)
    d = np.minimum(d, ellipsoid(q * [1, 1, 1], [0.80, -0.05, -0.05], [0.12, 0.26, 0.17]))
    return np.minimum(d, ellipsoid(q, [-0.80, -0.05, -0.05], [0.12, 0.26, 0.17]))


if WHO == "caster":
    S, ORG, DIM = 0.45, (-3.6, -4.05, -1.8), (16, 20, 8)
    H = [0, 2.05, 0]

    def body(p):
        d = capsule(p, [-1.55, 0.05, -0.15], [1.55, 0.05, -0.15], 0.62, 0.62)
        d = smin(d, box(p, [0, -1.6, -0.1], [1.75, 1.7, 0.75], 0.5), 0.45)
        for s in (-1, 1):
            d = smin(d, capsule(p, [s * 2.0, -0.10, -0.1], [s * 2.45, -2.5, 0.2], 0.56, 0.46), 0.25)
            d = smin(d, capsule(p, [s * 2.45, -2.6, 0.2], [s * 0.6, -3.2, 1.3], 0.44, 0.32), 0.2)
        return d

    def neck(p):
        return capsule(p, [0, 0.4, -0.05], [0, 1.4, 0], 0.50, 0.46)

    def hair(p):
        q = p - np.array(H)
        d = ellipsoid(q, [0, 0.34, -0.20], [0.92, 0.98, 1.02])
        return np.maximum(d, np.maximum(q[..., 2] - 0.72 + 0.25 * np.abs(q[..., 0]), (0.42 - q[..., 1]) - 1.3 * np.maximum(0.25 - q[..., 2], 0)))

    def f(p):
        return union(smin(smin(body(p), neck(p), 0.15), head(p, H), 0.08), hair(p))

    v, fc = nets(f, np.array([-3.4, -4.1, -1.7]), [3.4, 3.8, 2.0], 0.16)
    v, fc = decimate(v, fc, 620)
    v = onto(f, v)
    n = grad(f, v)
    kind = np.where(head(v, H) < 0.05, 0, 2)
    kind = np.where((neck(v) < 0.08) & (body(v) > 0.02), 0, kind)
    kind = np.where(hair(v) < 0.05, 1, kind)
    kind = np.where((v[:, 2] > 0.2) & (np.abs(v[:, 0]) < 0.42 * (v[:, 1] + 1.7) / 2.0) & (v[:, 1] < 0.75) & (v[:, 1] > -1.6) & (kind == 2), 3, kind)
    kind = np.where((v[:, 1] < -2.95) & (np.abs(v[:, 0]) < 0.75), 0, kind)
    ao = lib.occlusion_of(f, 0.6)
    k1, k2, rm = (np.array(x, float) / np.linalg.norm(x) for x in ([-0.5, 0.55, 0.75], [0.7, 0.2, 0.7], [0.5, 0.5, -0.7]))
    light = lambda p, n: (np.clip(n @ k1, 0, 1) * (0.4 + 0.6 * ao(p, n)), np.clip(n @ rm, 0, 1), ao(p, n) * (0.4 + 0.6 * np.clip(n @ k2, 0, 1)))
    when = lambda p: 0.05 + 0.115 * np.linalg.norm((p - [1.6, -0.6, 0.6]) * [1, 1, 0.6], axis=-1)
    cv, cf = decimate(*nets(f, np.array([-3.4, -4.1, -1.7]), [3.4, 3.8, 2.0], 0.25), 110)
    cv = onto(f, cv, -0.22, 6)
    cells = lib.cubes(f, when, light, S, ORG, DIM)
    lib.write(OUT, "CASTER", S, np.array(ORG), v, fc, np.stack(light(v, n), -1), kind, when(v), np.zeros(len(v)), cv, cf, when(cv), cells)
else:
    S = 0.7
    if WHO == "walker":
        ORG, DIM = (-8.4, 0, -5.6), (24, 32, 16)
        # Walks towards +x; the umbrella over the shoulder, a bag in the hand
        UM = np.array([0.6, 19.0, 0.3])

        def umbrella(p):
            q = p - UM
            r = np.linalg.norm(q[..., [0, 2]], axis=-1)
            dome = np.abs(np.linalg.norm(q * [1, 1.55, 1] + [0, 5.6 * 0.55, 0], axis=-1) - 5.6) - 0.36
            return np.maximum(dome, np.maximum(r - 5.0, -q[..., 1] - 2.4))

        def f(p):
            leg = union(capsule(p, [0.2, 9, 0.5], [2.0, 5.0, 0.6], 0.95, 0.72), capsule(p, [2.0, 5.0, 0.6], [2.7, 0.8, 0.6], 0.70, 0.5), capsule(p, [2.7, 0.5, 0.6], [3.9, 0.55, 0.6], 0.5, 0.4),
                        capsule(p, [-0.2, 9, -0.5], [-1.2, 5.0, -0.6], 0.95, 0.72), capsule(p, [-1.2, 5.0, -0.6], [-3.4, 1.7, -0.6], 0.70, 0.5), capsule(p, [-3.5, 1.4, -0.6], [-2.7, 0.5, -0.6], 0.45, 0.4))
            coat = capsule(p, [0.1, 13.6, 0], [-0.1, 6.6, 0], 1.45, 2.05)
            coat = np.maximum(coat, 5.9 - p[..., 1])
            arms = union(capsule(p, [0.2, 13.9, 1.7], [1.7, 11.6, 1.7], 0.72, 0.6), capsule(p, [1.7, 11.6, 1.7], [1.5, 14.0, 0.9], 0.6, 0.45),
                         capsule(p, [0.0, 13.9, -1.7], [-1.3, 11.3, -2.0], 0.72, 0.6), capsule(p, [-1.3, 11.3, -2.0], [-1.0, 8.9, -2.1], 0.6, 0.42))
            shoulders = capsule(p, [0.1, 14.1, -1.3], [0.1, 14.1, 1.3], 0.95, 0.95)
            hd = smin(ellipsoid(p, [0.75, 16.6, 0], [1.10, 1.30, 0.95]), capsule(p, [0.3, 14.6, 0], [0.6, 15.8, 0], 0.6, 0.55), 0.3)
            bag = box(p, [-1.0, 7.3, -2.2], [1.7, 1.15, 0.42], 0.1)
            pole = capsule(p, [1.4, 13.6, 0.8], UM, 0.18, 0.18)
            return union(leg, coat, arms, shoulders, hd, bag, pole, umbrella(p))
        core_of = lambda p: np.maximum(f(p), -umbrella(p) + 0.3)
        lo, hi, start = [-4.6, 0, -3.2], [4.8, 18.2, 3.2], [0, 11, 0]
        key = np.array([0.3, 0.8, 0.5])
    else:
        ORG, DIM = (-11.2, 0, -5.6), (32, 24, 16)
        # Sits at the left, looking to +x at the plate; the table at the right
        def f(p):
            chair = union(box(p, [-6.3, 4.4, 0], [2.0, 0.35, 2.0]), box(p, [-8.2, 7.6, 0], [0.35, 3.4, 1.9]),
                          *[box(p, [x, 2.1, z], [0.33, 2.1, 0.33]) for x in (-8.1, -4.6) for z in (-1.6, 1.6)])
            torso = smin(capsule(p, [-6.5, 5.9, 0], [-5.4, 10.3, 0], 1.55, 1.35), capsule(p, [-5.3, 10.5, -1.4], [-5.3, 10.5, 1.4], 0.95, 0.95), 0.5)
            legs = union(*[union(capsule(p, [-6.4, 5.4, s], [-2.6, 5.5, s * 1.1], 0.95, 0.75), capsule(p, [-2.6, 5.4, s * 1.1], [-2.9, 0.9, s * 1.1], 0.72, 0.5), capsule(p, [-2.9, 0.5, s * 1.1], [-1.7, 0.5, s * 1.1], 0.5, 0.42)) for s in (-1, 1)])
            hd = smin(ellipsoid(p, [-4.1, 12.9, 0], [1.10, 1.25, 0.95]), capsule(p, [-5.0, 11.0, 0], [-4.4, 12.2, 0], 0.6, 0.55), 0.3)
            arms = union(capsule(p, [-5.2, 10.2, 1.7], [-3.4, 8.2, 2.1], 0.66, 0.55), capsule(p, [-3.4, 8.2, 2.1], [-0.6, 8.35, 1.0], 0.52, 0.42),
                         capsule(p, [-5.2, 10.2, -1.7], [-3.2, 8.4, -2.2], 0.66, 0.55), capsule(p, [-3.2, 8.4, -2.2], [-1.4, 10.2, -0.9], 0.52, 0.42))
            c = p - np.array([2.6, 7.35, 0])
            r = np.linalg.norm(c[..., [0, 2]], axis=-1)
            table = union(np.maximum(r - 4.9, np.abs(c[..., 1]) - 0.36), capsule(p, [2.6, 0.5, 0], [2.6, 7, 0], 0.5, 0.5), np.maximum(r - 2.0, np.abs(p[..., 1] - 0.3) - 0.35))
            food = union(np.maximum(np.linalg.norm(p[..., [0, 2]] - [0.9, 0.2], axis=-1) - 1.75, np.abs(p[..., 1] - 8.0) - 0.2), ellipsoid(p, [0.9, 8.3, 0.2], [1.15, 1.0, 1.0]),
                         capsule(p, [3.6, 8, -1.6], [3.6, 10.6, -1.6], 0.62, 0.55), capsule(p, [3.6, 10.4, -1.6], [3.6, 11.9, -1.6], 0.28, 0.28),
                         capsule(p, [3.2, 8, 2.0], [3.2, 9.3, 2.0], 0.5, 0.55))
            return union(chair, torso, legs, hd, arms, table, food)
        core_of = f
        lo, hi, start = [-9, 0, -5.2], [7.8, 14.4, 5.2], [-1.0, 9, 0]
        key = np.array([0.5, 0.85, 0.25])
    key /= np.linalg.norm(key)
    ao = lib.occlusion_of(f, 0.9)
    light = lambda p, n: (np.clip(n @ key, 0, 1), np.zeros(len(p)), ao(p, n))
    size = 11 if WHO == "walker" else 12
    when = lambda p: 0.02 + 0.45 * np.linalg.norm(p - np.array(start, float), axis=-1) / size
    cv, cf = decimate(*nets(core_of, np.array(lo) - 0.6, np.array(hi) + 0.6, 0.45), 150 if WHO == "walker" else 170)
    cv = onto(core_of, cv, -0.34, 5)
    cells = lib.cubes(f, when, light, S, ORG, DIM, near=0.16 if WHO == "walker" else 0.10)
    lib.write(OUT, WHO.upper(), S, np.array(ORG), none, nof, none, [], [], [], cv, cf, when(cv), cells)
print("made", WHO, "cells", [len(c) for c in cells], "core", len(cf), "verts", len(v) if WHO == "caster" else 0)
