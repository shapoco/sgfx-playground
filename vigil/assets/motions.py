#!/usr/bin/env python3
"""The motions, and the characters as glTF.   motions.py CHARS_DIR NAME [TEXTURE_SIZE]  ->  CHARS_DIR/NAME.glb

A motion is a set of channels (where the hips, the hands and the feet are, how the trunk turns) given
by keys or by a function of time; two-bone IK makes the joint angles. Angles in degrees: (pitch forward,
yaw to the left, roll). Hands are given in the frame of the chest, feet from their place at rest."""
import io, json, struct, sys
import numpy as np
from PIL import Image
from skeletons import ALL, TIPS
FPS = 30
V = lambda *a: np.array(a, float)
unit = lambda v: v / max(np.linalg.norm(v), 1e-9)
def euler(p, y=0, r=0):
    p, y, r = np.radians([p, y, r]); cx, sx, cy, sy, cz, sz = np.cos(p), np.sin(p), np.cos(y), np.sin(y), np.cos(r), np.sin(r)
    return np.array([[cy, 0, sy], [0, 1, 0], [-sy, 0, cy]]) @ np.array([[1, 0, 0], [0, cx, -sx], [0, sx, cx]]) @ np.array([[cz, -sz, 0], [sz, cz, 0], [0, 0, 1]])
def frame(a, b): a = unit(a); c = unit(np.cross(a, b)); return np.stack([a, np.cross(c, a), c], 1)     # first axis a, second towards b
def turn(a0, b0, a1, b1): return frame(a1, b1) @ frame(a0, b0).T
def quat(m):
    t = np.trace(m)
    if t > 0: s = np.sqrt(t + 1) * 2; q = [(m[2, 1] - m[1, 2]) / s, (m[0, 2] - m[2, 0]) / s, (m[1, 0] - m[0, 1]) / s, s / 4]
    else:
        i = int(np.argmax(np.diag(m))); j, k = (i + 1) % 3, (i + 2) % 3; s = np.sqrt(max(1 + m[i, i] - m[j, j] - m[k, k], 1e-9)) * 2; q = [0] * 4
        q[i] = s / 4; q[j] = (m[j, i] + m[i, j]) / s; q[k] = (m[k, i] + m[i, k]) / s; q[3] = (m[k, j] - m[j, k]) / s
    return unit(np.array(q))
def pchip(ts, vs, t):
    ts, vs = np.asarray(ts, float), np.asarray(vs, float)
    if len(ts) == 1 or t <= ts[0]: return vs[0]
    if t >= ts[-1]: return vs[-1]
    h = np.diff(ts)[:, None]; d = np.diff(vs, axis=0) / h; m = np.zeros_like(vs)
    for i in range(1, len(ts) - 1):
        a, b = d[i - 1], d[i]; w = a * b > 0; m[i][w] = 2 * a[w] * b[w] / (a[w] + b[w])
    i = np.searchsorted(ts, t, "right") - 1; x = (t - ts[i]) / h[i, 0]; H = h[i, 0]
    return vs[i] * (1 + 2 * x) * (1 - x) ** 2 + m[i] * H * x * (1 - x) ** 2 + vs[i + 1] * x * x * (3 - 2 * x) + m[i + 1] * H * x * x * (x - 1)

class Rig:
    def __init__(s, name):
        s.bones = ALL[name]; s.J = {n: V(*p) for n, (_, p) in s.bones.items()}; s.par = {n: p for n, (p, _) in s.bones.items()}
        s.tip = {}
        for n, p in TIPS.get(name, {}).items(): s.tip[n] = V(*p); s.tip[n[:-1] + "R"] = V(-p[0], p[1], p[2])
    def start(s, hip, R): s.R, s.P = {}, {}; r = s.root = "hips"; s.R[r] = R; s.P[r] = s.J[r] + hip
    def at(s, n):                       # the joint's place under its parent
        p = s.par[n]; s.P[n] = s.P[p] + s.R[p] @ (s.J[n] - s.J[p]); return s.P[n]
    def rot(s, n, *e): s.at(n); s.R[n] = s.R[s.par[n]] @ euler(*e)
    def ik(s, a, b, end, target, pole, pole0):  # a, b: bones; end: the rest place of b's end
        o = s.at(a); u0, w0 = s.J[b] - s.J[a], end - s.J[b]; l1, l2 = np.linalg.norm(u0), np.linalg.norm(w0)
        d = target - o; L = np.clip(np.linalg.norm(d), abs(l1 - l2) + .01, (l1 + l2) * .999); d = unit(d); pole = unit(pole - d * pole.dot(d))
        c = (l1 * l1 + L * L - l2 * l2) / (2 * l1 * L); k = d * c * l1 + pole * np.sqrt(max(0, 1 - c * c)) * l1; e = d * L
        n0 = np.cross(u0, w0); n0 = n0 if np.linalg.norm(n0) > 1e-3 else np.cross(pole0, -unit(end - s.J[a])) * -1
        # the plane of the bend, at rest and now; the knee points along the pole
        rest = pole0; s.R[a] = turn(u0, rest, k, pole + d * 1e-3); s.at(b); s.R[b] = turn(w0, rest, e - k, pole + d * 1e-3); return o + e
    def finish(s):
        for n in s.bones:
            if n not in s.R: s.at(n); s.R[n] = s.R[s.par[n]]
        out = {n: quat(s.R[n] if s.par[n] is None else s.R[s.par[n]].T @ s.R[n]) for n in s.bones}; return s.P["hips"].copy(), out

# --- the knight -------------------------------------------------------------
STAND = dict(hip=(0, -.06, 0), hipR=(4, -14, 0), spineR=(3, 0, 0), chestR=(4, 4, 0), headR=(-6, 10, 0), footL=(.02, 0, .17), footLr=(0, 6), footR=(-.07, 0, -.17), footRr=(0, -34),
             handR=(-.27, -.12, .27), blade=(.22, .50, .85), handL=(.25, -.06, .27), elbowR=(-.6, -.6, -.5), elbowL=(.6, -.6, -.5))
def knight(r, p):
    c = {k: V(*p.get(k, STAND[k])) for k in STAND}
    r.start(c["hip"], euler(*c["hipR"])); r.rot("spine", *c["spineR"]); r.rot("chest", *c["chestR"]); r.rot("head", *c["headR"]); C, Cp = r.R["chest"], r.P["chest"]
    for s in "LR":
        pi, ya = c["foot" + s + "r"]; F = euler(pi, ya); t = r.J["foot" + s] + c["foot" + s]
        pole = euler(0, ya) @ V(0, 0, 1) + V(0, .25, 0); r.ik("thigh" + s, "shin" + s, r.J["foot" + s], t, pole, V(0, 0, 1)); r.at("foot" + s); r.R["foot" + s] = F
        r.ik("upperarm" + s, "forearm" + s, r.J["hand" + s], Cp + C @ c["hand" + s], C @ c["elbow" + s], V(0, 0, -1)); r.at("hand" + s); r.R["hand" + s] = r.R["forearm" + s]
    f = r.P["handR"] - r.P["forearmR"]; r.R["handR"] = turn(V(0, 0, 1), V(0, -1, 0), C @ c["blade"], f)
    return r.finish()
def gait(ph, stride, lift, stance=.6, toe=30):        # a foot: (z, y, pitch)
    ph %= 1
    if ph < stance: x = ph / stance; return stride * (.5 - x), 0, np.interp(x, [0, .12, .65, 1], [-14, 0, 0, toe * .9])
    x = (ph - stance) / (1 - stance); e = x * x * (3 - 2 * x); return stride * (e - .5), lift * np.sin(np.pi * x) ** 1.0, np.interp(x, [0, .35, 1], [toe, toe * .6, -14])
S, Cc = (lambda x: np.sin(2 * np.pi * x)), (lambda x: np.cos(2 * np.pi * x))
def k_idle(t): b = S(t / 2.4); return dict(hip=(.008 * S(t / 4.8), -.06 + .007 * b, 0), chestR=(4 - 1.6 * b, 4, 0), headR=(-6 + b, 10 + 5 * S(t / 4.8), 0), handR=(-.27, -.12 + .012 * b, .27), handL=(.25, -.06 + .012 * b, .27))
def k_walk(t, T=.96, st=.62):
    ph = t / T; zl, yl, pl = gait(ph, st, .10); zr, yr, pr = gait(ph + .5, st, .10)
    return dict(hip=(.022 * Cc(ph - .3), -.045 + .018 * Cc(2 * ph + .1), 0), hipR=(5, -7 * Cc(ph), 2.5 * Cc(ph - .3)), spineR=(2, 4 * Cc(ph), 0), chestR=(3, 7 * Cc(ph), 0), headR=(-5, -4 * Cc(ph), 0),
                footL=(-.02, yl, zl), footLr=(pl, 3), footR=(.02, yr, zr), footRr=(pr, -3), handR=(-.27, -.20, .20 + .05 * Cc(ph)), blade=(.05, .30, .9), handL=(.25, -.24, .06 - .16 * Cc(ph)))
def k_run(t, T=.60, st=1.15):
    ph = t / T; zl, yl, pl = gait(ph, st, .30, .40, 55); zr, yr, pr = gait(ph + .5, st, .30, .40, 55)
    return dict(hip=(0, -.07 + .045 * Cc(2 * ph - .45), .02), hipR=(16, -10 * Cc(ph), 0), spineR=(6, 6 * Cc(ph), 0), chestR=(6, 12 * Cc(ph), 0), headR=(-24, -6 * Cc(ph), 0),
                footL=(-.03, yl, zl + .06), footLr=(pl, 0), footR=(.03, yr, zr + .06), footRr=(pr, 0), handR=(-.33, -.16 , .02 + .16 * Cc(ph)), blade=(-.35, -.25, -.85), handL=(.24, -.06 - .06 * Cc(ph), .16 - .24 * Cc(ph)), elbowL=(.4, -.4, -.9))
def k_strafe(t, T=.80):                              # to the left
    ph = t / T; g = lambda q: gait(q, .46, .07, .55, 0); xl, yl, _ = g(ph); xr, yr, _ = g(ph + .5); q = k_idle(t * 2.4 / T / 2)
    q.update(hip=(0, -.09 + .02 * Cc(2 * ph), 0), footL=(xl + .06, yl, .14), footR=(xr - .06, yr, -.14)); return q
def keys(*ks): return (ks[-1][0], ks)
def K(t, **k): return (t, k)
KNIGHT = dict(
    idle=(4.8, k_idle), walk=(.96, k_walk), run=(.60, k_run), strafe=(.80, k_strafe),
    # a cut from the right shoulder down to the left
    slash1=keys(K(0), K(.17, hip=(-.02, -.10, -.05), hipR=(2, -38, 0), chestR=(-2, -34, 4), headR=(-4, 60, 0), handR=(-.40, .34, -.08), blade=(-.35, .75, -.60), handL=(.20, .05, .34)),
                K(.27, hipR=(8, -6, 0), chestR=(8, 0, 0), headR=(-8, 10, 0), handR=(-.16, .22, .46), blade=(-.35, .35, .90), handL=(.30, -.05, .18), hip=(0, -.13, .06), footL=(.04, 0, .30)),
                K(.35, hipR=(12, 20, 0), chestR=(12, 34, -4), headR=(-12, -34, 0), handR=(.20, -.02, .40), blade=(.90, -.35, .35), handL=(.36, -.10, -.02), footL=(.04, 0, .34), hip=(.03, -.17, .10)),
                K(.48, hipR=(11, 24, 0), chestR=(12, 40, -4), headR=(-12, -40, 0), handR=(.26, -.10, .30), blade=(.90, -.50, -.10), hip=(.03, -.16, .10)), K(.72)),
    # back from the left, level
    slash2=keys(K(0, hipR=(11, 24, 0), chestR=(12, 40, -4), headR=(-12, -40, 0), handR=(.26, -.10, .30), blade=(.90, -.50, -.10), hip=(.03, -.16, .10), footL=(.04, 0, .34)),
                K(.12, hipR=(8, 30, 0), chestR=(4, 48, 0), headR=(-6, -56, 0), handR=(.28, .14, .24), blade=(.75, .25, -.60), hip=(.03, -.13, .04), handL=(.34, .06, .10)),
                K(.23, hipR=(8, 0, 0), chestR=(8, 6, 0), headR=(-8, -4, 0), handR=(-.10, .12, .50), blade=(.45, .02, .90), hip=(0, -.15, .10), footR=(-.05, .06, .05), footRr=(10, -10)),
                K(.32, hipR=(8, -26, 0), chestR=(6, -36, 0), headR=(-8, 46, 0), handR=(-.44, .08, .24), blade=(-.90, -.05, .25), hip=(-.02, -.15, .12), footR=(-.08, 0, .20), footRr=(0, -20), handL=(.18, 0, .32)),
                K(.46, hipR=(8, -32, 0), chestR=(5, -42, 0), headR=(-8, 54, 0), handR=(-.46, .04, .10), blade=(-.80, -.05, -.45), hip=(-.02, -.14, .12), footR=(-.08, 0, .20)), K(.74)),
    # overhead, with the whole body
    slash3=keys(K(0, hipR=(8, -32, 0), chestR=(5, -42, 0), headR=(-8, 54, 0), handR=(-.46, .04, .10), blade=(-.80, -.05, -.45), hip=(-.02, -.14, .12), footR=(-.08, 0, .20)),
                K(.22, hipR=(-10, -8, 0), spineR=(-8, 0, 0), chestR=(-14, -8, 0), headR=(6, 8, 0), handR=(-.10, .56, .02), blade=(.05, .15, -.95), handL=(.02, .55, .06), hip=(0, 0, -.04), footL=(.03, .12, .14), footLr=(-10, 0), footR=(-.08, 0, .0)),
                K(.31, hipR=(12, 0, 0), spineR=(10, 0, 0), chestR=(14, 0, 0), headR=(-16, 0, 0), handR=(-.06, .34, .48), blade=(0, .55, .85), handL=(.05, .30, .46), hip=(0, -.12, .16), footL=(.04, 0, .48), footLr=(0, 0)),
                K(.38, hipR=(24, 4, 0), spineR=(18, 0, 0), chestR=(20, 4, 0), headR=(-38, 0, 0), handR=(-.05, -.08, .48), blade=(0, -.45, .90), handL=(.06, -.10, .46), hip=(0, -.30, .22), footL=(.04, 0, .52), footR=(-.08, .05, -.26), footRr=(35, -10)),
                K(.62, hipR=(24, 4, 0), spineR=(17, 0, 0), chestR=(20, 4, 0), headR=(-38, 0, 0), handR=(-.05, -.10, .46), blade=(0, -.42, .90), hip=(0, -.30, .22), footL=(.04, 0, .52), footR=(-.08, .05, -.26), footRr=(35, -10)), K(1.0)),
    thrust=keys(K(0), K(.20, hipR=(2, -48, 0), chestR=(0, -26, 0), headR=(-4, 66, 0), handR=(-.36, .10, -.10), blade=(.55, .05, .85), hip=(-.02, -.12, -.10), handL=(.22, .10, .38)),
                K(.31, hipR=(16, 10, 0), chestR=(8, 16, 0), headR=(-20, -20, 0), handR=(-.12, .16, .54), blade=(-.10, -.02, 1), hip=(.02, -.22, .24), footL=(.05, 0, .62), handL=(.34, -.06, -.12), footR=(-.08, .05, -.30), footRr=(35, -20)),
                K(.46, hipR=(16, 12, 0), chestR=(8, 18, 0), headR=(-20, -22, 0), handR=(-.12, .15, .53), blade=(-.10, -.02, 1), hip=(.02, -.22, .24), footL=(.05, 0, .62), footR=(-.08, .05, -.30), footRr=(35, -20)), K(.80)),
    # once around, the blade held out
    spin=keys(K(0), K(.22, hip=(0, -.22, 0), hipR=(8, -60, 0), chestR=(4, -36, 0), headR=(-4, 60, 0), handR=(-.46, .04, -.04), blade=(-.75, .05, -.65), handL=(.10, .02, .34)),
              K(.36, hip=(0, -.16, 0), hipR=(8, 60, 0), chestR=(4, 6, 0), headR=(-4, 10, 0), handR=(-.42, .10, .32), blade=(-.75, 0, .65), handL=(.45, .06, .05), footL=(.05, .10, .10), footR=(-.05, .02, 0)),
              K(.50, hip=(0, -.16, 0), hipR=(8, 200, 0), chestR=(4, 12, 0), headR=(-4, 14, 0), handR=(-.42, .10, .32), blade=(-.75, 0, .65), handL=(.45, .06, .05), footL=(0, .06, 0), footR=(0, .10, 0)),
              K(.64, hip=(0, -.20, 0), hipR=(8, 330, 0), chestR=(6, 30, 0), headR=(-4, -10, 0), handR=(-.30, .06, .42), blade=(-.2, 0, 1), handL=(.45, .02, -.05), footL=(.05, 0, .20), footR=(-.12, 0, -.22)),
              K(.78, hip=(.02, -.20, .02), hipR=(10, 372, 0), chestR=(8, 34, 0), headR=(-8, -36, 0), handR=(.20, .02, .38), blade=(.9, -.1, .3)), K(1.10, hipR=(4, 346, 0))),
    back=keys(K(0), K(.10, hip=(0, -.20, .02), hipR=(14, -14, 0)), K(.24, hip=(0, .06, -.06), hipR=(-6, -14, 0), footL=(.03, .20, .20), footLr=(-20, 6), footR=(-.05, .12, -.10), footRr=(15, -20), handR=(-.36, .02, .22), blade=(.1, .7, .7), handL=(.40, .10, .20)),
              K(.38, hip=(0, -.24, -.02), hipR=(16, -14, 0), chestR=(12, 4, 0), headR=(-24, 10, 0), footL=(.03, 0, .22), footR=(-.08, 0, -.22)), K(.60)),
    guard=keys(K(0), K(.10, hip=(0, -.12, -.03), hipR=(8, -20, 0), chestR=(8, 6, 0), headR=(-14, 12, 0), handR=(-.16, .16, .40), blade=(.90, .42, .10), handL=(.24, .20, .40)),
               K(.42, hip=(0, -.12, -.03), hipR=(8, -20, 0), chestR=(8, 6, 0), headR=(-14, 12, 0), handR=(-.16, .16, .40), blade=(.90, .42, .10), handL=(.24, .20, .40)), K(.62)),
    hurt=keys(K(0), K(.08, hip=(0, -.10, -.10), hipR=(-14, -4, 0), spineR=(-10, 0, 0), chestR=(-16, 14, 6), headR=(-22, 0, 8), handR=(-.44, .06, .10), blade=(-.5, .3, .8), handL=(.44, .14, .10), footR=(-.08, 0, -.32)),
              K(.24, hip=(0, -.16, -.10), hipR=(14, -8, 0), chestR=(20, 8, 0), headR=(6, 4, 0), footR=(-.08, 0, -.32)), K(.55)),
    # a draught from a flask, one knee bent
    heal=keys(K(0), K(.22, hip=(0, -.16, 0), chestR=(14, 0, 0), headR=(8, 0, 0), handL=(.24, -.28, .06), handR=(-.28, -.20, .20), blade=(.1, -.45, .9)),
              K(.46, hip=(0, -.10, 0), chestR=(-6, 0, 0), headR=(-26, 0, 0), handL=(.06, .34, .22), elbowL=(.9, .1, .2), handR=(-.28, -.22, .18), blade=(.1, -.5, .85)),
              K(.95, hip=(0, -.10, 0), chestR=(-9, 0, 0), headR=(-32, 0, 0), handL=(.06, .36, .22), elbowL=(.9, .15, .2), handR=(-.28, -.22, .18), blade=(.1, -.5, .85)),
              K(1.15, hip=(0, -.05, 0), chestR=(0, 0, 0), handL=(.40, -.10, .10), headR=(-4, 0, 0)), K(1.35)),
    # the sword to the sky, then into the ground
    cast=keys(K(0), K(.30, hip=(0, .01, 0), hipR=(-4, 0, 0), spineR=(-5, 0, 0), chestR=(-8, 0, 0), headR=(-22, 0, 0), handR=(-.10, .60, .12), blade=(.05, 1, .10), handL=(.10, .52, .16), footL=(0, 0, .08), footR=(0, 0, -.08)),
              K(.80, hip=(0, .02, 0), hipR=(-5, 0, 0), spineR=(-6, 0, 0), chestR=(-9, 0, 0), headR=(-24, 0, 0), handR=(-.10, .61, .12), blade=(.05, 1, .08), handL=(.10, .53, .16), footL=(0, 0, .08), footR=(0, 0, -.08)),
              K(.94, hip=(0, -.36, .04), hipR=(18, 0, 0), spineR=(14, 0, 0), chestR=(16, 0, 0), headR=(-14, 0, 0), handR=(-.04, .10, .42), blade=(0, -1, .25), handL=(.06, .10, .40), footL=(.05, 0, .26), footR=(-.06, .06, -.34), footRr=(45, 0)),
              K(1.35, hip=(0, -.37, .04), hipR=(18, 0, 0), spineR=(14, 0, 0), chestR=(17, 0, 0), headR=(-4, 0, 0), handR=(-.04, .09, .42), blade=(0, -1, .25), handL=(.06, .09, .40), footL=(.05, 0, .26), footR=(-.06, .06, -.34), footRr=(45, 0)), K(1.75)),
    # the left palm thrown forward
    bolt=keys(K(0), K(.20, hipR=(2, 24, 0), chestR=(0, 26, 0), headR=(-4, -40, 0), handL=(.38, .14, -.14), handR=(-.30, -.10, .26), hip=(0, -.09, -.04)),
              K(.32, hipR=(10, -26, 0), chestR=(8, -18, 0), headR=(-12, 38, 0), handL=(.10, .18, .54), handR=(-.40, -.06, -.06), blade=(-.3, -.2, -.8), hip=(0, -.14, .10), footL=(.04, 0, .34)),
              K(.52, hipR=(10, -28, 0), chestR=(8, -18, 0), headR=(-12, 40, 0), handL=(.10, .20, .53), handR=(-.40, -.06, -.06), blade=(-.3, -.2, -.8), hip=(0, -.14, .10), footL=(.04, 0, .34)), K(.80)))
def k_roll(t):                                        # a ball that turns once; root motion by the demo
    T = .62; x = np.clip(t / T, 0, 1); a = 360 * np.clip((x - .10) / .72, 0, 1); e = np.sin(np.pi * np.clip(x, 0, 1)) ** .6; A = np.radians(a)
    c = V(0, .43 - .98 + (1 - e) * .49 + .0, 0)       # the hips' height: low in the middle
    R = euler(a); tuck = e; f = lambda x0, z0: R @ V(x0, -.30, .22) * tuck + V(0, .36, 0) * tuck + (1 - tuck) * V(0, 0, z0)
    p = dict(hip=tuple(c * [1, 1, 1] + V(0, .06, 0) * np.sin(A) * e), hipR=(a + 30 * e, 0, 0), spineR=(38 * e, 0, 0), chestR=(34 * e, 0, 0), headR=(30 * e, 0, 0), handL=(.18, -.22 * e, .34), handR=(-.22, -.22 * e, .30), blade=(.8, .1, .5))
    for s, sg, z0 in (("L", 1, .17), ("R", -1, -.17)):
        rest = V(sg * .115, .09, -.01); hipc = V(0, .98, 0) + c
        tgt = hipc + R @ V(sg * .12, -.26, .30); q = (tgt - rest) * e + V(0, 0, z0) * (1 - e); p["foot" + s] = tuple(q); p["foot" + s + "r"] = (a * (1 if e > 0 else 0) + 20 * e, 0)
    return p
KNIGHT["roll"] = (.62, k_roll)

# --- the crawler ------------------------------------------------------------
CR = dict(hip=(0, 0, 0), hipR=(0, 0, 0), spineR=(0, 0, 0), chestR=(0, 0, 0), neckR=(0, 0, 0), headR=(0, 0, 0), jawR=(8, 0, 0), tail1R=(0, 0, 0), tail2R=(0, 0, 0),
          armL=(0, 0, 0), armR=(0, 0, 0), legL=(0, 0, 0), legR=(0, 0, 0))
def crawler(r, p):
    c = {k: V(*p.get(k, CR[k])) for k in CR}; r.start(c["hip"], euler(*c["hipR"]))
    for n in ("spine", "chest", "neck", "head", "jaw", "tail1", "tail2"): r.rot(n, *c[n + "R"])
    for a, b in (("arm", "forearm"), ("leg", "shin")):
        for s, g in (("L", 1), ("R", -1)): r.ik(a + s, b + s, r.tip[b + s], r.tip[b + s] + c[a + s], V(g * .55, 1, .15 if a == "arm" else -.25), V(g * .55, 1, .15 if a == "arm" else -.25))
    return r.finish()
def c_idle(t): b = S(t / 1.6); return dict(hip=(.015 * S(t / 3.2), -.04 + .012 * b, 0), chestR=(4 + 2 * b, 0, 0), neckR=(-6, 10 * S(t / 3.2), 0), headR=(8 + 4 * S(t / .8), 6 * S(t / 3.2 + .2), 8 * S(t / 3.2)), jawR=(12 + 6 * S(t / .4), 0, 0), tail1R=(8, 14 * S(t / 1.6), 0), tail2R=(10, 22 * S(t / 1.6 - .15), 0))
def c_run(t, T=.42, st=.74):
    ph = t / T; q = {}
    for k, o in (("armL", 0), ("legR", .08), ("armR", .5), ("legL", .58)): z, y, _ = gait(ph + o, st, .20, .5); q[k] = (0, y, z)
    q.update(hip=(.02 * Cc(ph), -.03 + .03 * Cc(2 * ph), 0), hipR=(0, 9 * Cc(ph), 5 * Cc(ph)), spineR=(0, -8 * Cc(ph), 0), chestR=(3 * Cc(2 * ph), -9 * Cc(ph), 0), neckR=(-8, 6 * Cc(ph), 0), headR=(6, 4 * Cc(ph), 0), jawR=(18, 0, 0), tail1R=(12, -16 * Cc(ph - .1), 0), tail2R=(8, -26 * Cc(ph - .25), 0)); return q
CRAWL = dict(
    idle=(3.2, c_idle), run=(.42, c_run),
    leap=keys(K(0), K(.34, hip=(0, -.20, -.16), hipR=(-10, 0, 0), chestR=(-6, 0, 0), headR=(-14, 0, 0), jawR=(30, 0, 0), tail1R=(-30, 0, 0)),
              K(.46, hip=(0, .20, .16), hipR=(-26, 0, 0), chestR=(-8, 0, 0), headR=(10, 0, 0), jawR=(44, 0, 0), armL=(.10, .55, .42), armR=(-.10, .55, .42), legL=(0, .10, -.10), legR=(0, .10, -.10), tail1R=(20, 0, 0)),
              K(.70, hip=(0, .24, .20), hipR=(4, 0, 0), headR=(14, 0, 0), jawR=(46, 0, 0), armL=(-.10, .40, .50), armR=(.10, .40, .50), legL=(0, .34, -.30), legR=(0, .34, -.30), tail1R=(-16, 0, 0)),
              K(.84, hip=(0, -.16, .10), hipR=(12, 0, 0), headR=(10, 0, 0), jawR=(6, 0, 0), armL=(0, 0, .14), armR=(0, 0, .14), legL=(0, 0, .10), legR=(0, 0, .10)), K(1.15)),
    bite=keys(K(0), K(.24, hip=(0, .02, -.18), neckR=(-26, 0, 0), headR=(-18, 0, 0), jawR=(40, 0, 0), tail1R=(24, 0, 0)), K(.34, hip=(0, -.04, .24), neckR=(16, 0, 0), headR=(12, 0, 0), jawR=(42, 0, 0), armL=(0, 0, .12)),
              K(.40, hip=(0, -.05, .24), neckR=(12, 0, 0), headR=(0, 0, 14), jawR=(-6, 0, 0), armL=(0, 0, .12)), K(.52, hip=(0, -.04, .16), headR=(0, 0, -16), jawR=(-6, 0, 0)), K(.78)),
    hurt=keys(K(0), K(.07, hip=(0, .06, -.14), hipR=(-12, 14, 14), chestR=(-10, 20, 0), headR=(-24, 24, 20), jawR=(44, 0, 0)), K(.22, hip=(0, -.14, -.10), headR=(10, 10, 0), jawR=(20, 0, 0)), K(.45)),
    die=keys(K(0), K(.12, hip=(0, .14, -.10), hipR=(-20, 0, 40), headR=(-30, 0, 20), jawR=(50, 0, 0), armL=(.0, .3, .1), armR=(0, .2, .1)),
             K(.42, hip=(0, -.30, -.10), hipR=(0, 0, 165), chestR=(-10, 10, 0), headR=(-26, 20, 0), jawR=(46, 0, 0), armL=(-.60, .66, -.1), armR=(.60, .70, .05), legL=(-.62, .60, .1), legR=(.60, .64, -.1), tail1R=(-20, 30, 0)),
             K(.60, hip=(0, -.27, -.10), hipR=(0, 0, 176), headR=(-18, 26, 0), jawR=(40, 0, 0), armL=(-.52, .50, 0), armR=(.52, .56, .1), legL=(-.52, .44, .1), legR=(.50, .50, 0), tail1R=(-20, 30, 0)),
             K(1.1, hip=(0, -.28, -.10), hipR=(0, 0, 178), headR=(-10, 30, 0), jawR=(34, 0, 0), armL=(-.58, .36, .06), armR=(.58, .40, .1), legL=(-.56, .32, .1), legR=(.56, .36, 0), tail1R=(-20, 34, 0))))

# --- the stalker ------------------------------------------------------------
ST = dict(hip=(0, -.05, 0), hipR=(8, 0, 0), spineR=(4, 0, 0), chestR=(8, 0, 0), neckR=(-6, 0, 0), headR=(-8, 0, 0), jawR=(6, 0, 0), tail1R=(-4, 0, 0), tail2R=(-6, 0, 0), tail3R=(-10, 0, 0),
          footL=(.02, 0, .12), footLp=(0,), footR=(-.02, 0, -.12), footRp=(0,), handL=(.40, -.44, .34), handR=(-.40, -.44, .34), clawL=(0, -.8, .6), clawR=(0, -.8, .6))
def stalker(r, p):
    c = {k: V(*np.atleast_1d(p.get(k, ST[k]))) for k in ST}; r.start(c["hip"], euler(*c["hipR"]))
    for n in ("spine", "chest", "neck", "head", "jaw", "tail1", "tail2", "tail3"): r.rot(n, *c[n + "R"])
    C, Cp = r.R["chest"], r.P["chest"]
    for s, g in (("L", 1), ("R", -1)):
        F = euler(c["foot" + s + "p"][0]); toe = r.tip["foot" + s] + c["foot" + s]; ankle = toe + F @ (r.J["foot" + s] - r.tip["foot" + s])
        r.ik("thigh" + s, "shin" + s, r.J["foot" + s], ankle, V(g * .15, .2, 1), V(0, .1, 1)); r.at("foot" + s); r.R["foot" + s] = F
        r.ik("upperarm" + s, "forearm" + s, r.tip["forearm" + s], Cp + C @ c["hand" + s], C @ V(g * .7, .1, -.8), V(g * .3, 0, -1))
    return r.finish()
def s_idle(t): b = S(t / 2.0); return dict(hip=(.02 * S(t / 4), -.05 + .015 * b, 0), chestR=(8 - 3 * b, 4 * S(t / 4), 0), neckR=(-6 + 3 * b, 8 * S(t / 4), 0), headR=(-8, 10 * S(t / 4 + .1), 6 * S(t / 2)), jawR=(8 + 6 * S(t / 1.0), 0, 0), tail1R=(-4, 12 * S(t / 2), 0), tail2R=(-6, 16 * S(t / 2 - .12), 0), tail3R=(-10, 22 * S(t / 2 - .24), 0),
                       handL=(.40, -.42 + .03 * b, .36), handR=(-.40, -.42 - .03 * b, .36))
def s_walk(t, T=1.0, st=.80, lift=.16, lean=0, stance=.6):
    ph = t / T; zl, yl, pl = gait(ph, st, lift, stance, 38); zr, yr, pr = gait(ph + .5, st, lift, stance, 38); w = Cc(ph)
    return dict(hip=(.03 * Cc(ph - .3), -.07 - lean * .003 + .03 * Cc(2 * ph + .1), 0), hipR=(8 + lean, -8 * w, 3 * Cc(ph - .3)), spineR=(4 + lean * .3, 5 * w, 0), chestR=(8, 9 * w, 0), neckR=(-6 - lean * .5, -4 * w, 0), headR=(-8 - lean * .7, -3 * w, 0), jawR=(8 + lean * .5, 0, 0),
                footL=(-.03, yl, zl), footLp=max(pl, -6), footR=(.03, yr, zr), footRp=max(pr, -6), handL=(.38, -.44, .30 - .20 * w), handR=(-.38, -.44, .30 + .20 * w), tail1R=(-4 - lean * .6, 10 * w, 0), tail2R=(-6, 14 * Cc(ph - .12), 0), tail3R=(-10, 18 * Cc(ph - .24), 0))
STALK = dict(
    idle=(4.0, s_idle), walk=(1.0, s_walk), run=(.56, lambda t: s_walk(t, .56, 1.30, .30, 22, .42)),
    # left, right
    claw=keys(K(0), K(.30, hip=(0, -.10, -.08), hipR=(2, 24, 0), chestR=(-4, 40, 0), headR=(-6, -50, 0), jawR=(26, 0, 0), handL=(.62, .30, -.06), handR=(-.36, -.30, .40)),
              K(.42, hip=(0, -.14, .14), hipR=(18, -14, 0), chestR=(16, -26, 0), headR=(-22, 30, 0), jawR=(30, 0, 0), handL=(.02, -.10, .66), handR=(-.40, .0, .10), footL=(.02, 0, .34)),
              K(.56, hip=(0, -.12, .16), hipR=(14, -24, 0), chestR=(8, -40, 0), headR=(-18, 50, 0), jawR=(22, 0, 0), handL=(-.20, -.40, .46), handR=(-.62, .34, -.02), footL=(.02, 0, .34)),
              K(.68, hip=(0, -.18, .22), hipR=(20, 16, 0), chestR=(18, 30, 0), headR=(-26, -34, 0), jawR=(34, 0, 0), handR=(-.02, -.12, .66), handL=(.36, -.36, .24), footL=(.02, 0, .36)),
              K(.82, hip=(0, -.16, .18), hipR=(16, 20, 0), chestR=(14, 36, 0), headR=(-22, -40, 0), handR=(.22, -.42, .44), footL=(.02, 0, .34)), K(1.15)),
    # the tail over the shoulder
    stab=keys(K(0), K(.42, hip=(0, -.22, -.10), hipR=(34, 0, 0), spineR=(10, 0, 0), chestR=(4, 0, 0), neckR=(-20, 0, 0), headR=(-24, 0, 0), jawR=(24, 0, 0), tail1R=(62, 0, 0), tail2R=(48, 0, 0), tail3R=(34, 0, 0), handL=(.50, -.50, .30), handR=(-.50, -.50, .30)),
              K(.54, hip=(0, -.28, .16), hipR=(58, 0, 0), spineR=(16, 0, 0), chestR=(4, 0, 0), neckR=(-36, 0, 0), headR=(-34, 0, 0), jawR=(30, 0, 0), tail1R=(72, 0, 0), tail2R=(38, 0, 0), tail3R=(-22, 0, 0), handL=(.50, -.50, .40), handR=(-.50, -.50, .40), footL=(.02, 0, .26)),
              K(.70, hip=(0, -.27, .14), hipR=(56, 0, 0), spineR=(16, 0, 0), chestR=(4, 0, 0), neckR=(-36, 0, 0), headR=(-34, 0, 0), jawR=(16, 0, 0), tail1R=(70, 0, 0), tail2R=(38, 0, 0), tail3R=(-18, 0, 0), footL=(.02, 0, .26)), K(1.15)),
    dodge=keys(K(0), K(.12, hip=(0, -.24, 0), hipR=(18, 0, 0)), K(.28, hip=(0, .14, 0), hipR=(-8, 0, 0), footL=(.04, .32, .10), footR=(-.04, .30, .0), footLp=30, footRp=30, handL=(.55, -.10, .20), handR=(-.55, -.10, .20), tail1R=(20, 0, 0), tail2R=(14, 0, 0)), K(.44, hip=(0, -.26, 0), hipR=(22, 0, 0), headR=(-26, 0, 0)), K(.64)),
    hurt=keys(K(0), K(.08, hip=(0, -.06, -.12), hipR=(-10, -10, 0), spineR=(-12, 0, 0), chestR=(-18, -20, 0), neckR=(-22, 0, 0), headR=(-26, -14, 12), jawR=(40, 0, 0), handL=(.58, -.10, .20), handR=(-.58, -.10, .10)), K(.24, hip=(0, -.16, -.10), hipR=(18, 0, 0), chestR=(20, 0, 0), headR=(8, 0, 0)), K(.50)),
    die=keys(K(0), K(.14, hip=(0, -.02, -.12), hipR=(-18, 0, 0), chestR=(-24, 14, 0), neckR=(-30, 0, 0), headR=(-34, 0, 0), jawR=(50, 0, 0), handL=(.60, .10, .10), handR=(-.60, .10, .10)),
             K(.50, hip=(0, -.52, .0), hipR=(14, 0, 8), chestR=(10, 0, 0), headR=(-10, 20, 10), jawR=(40, 0, 0), handL=(.40, -.30, .30), handR=(-.40, -.30, .30), footL=(.08, 0, .10), footR=(-.08, .06, -.40), footRp=40),
             K(.80, hip=(0, -.88, .20), hipR=(78, 6, 0), spineR=(6, 0, 0), chestR=(4, 0, 0), neckR=(-14, 10, 0), headR=(-14, 26, 0), jawR=(34, 0, 0), handL=(.50, .10, .20), handR=(-.46, .24, .12), footL=(.08, .10, -.70), footR=(-.08, .10, -.80), footLp=70, footRp=70, tail1R=(-40, 0, 0), tail2R=(10, 10, 0), tail3R=(10, 10, 0)),
             K(1.2, hip=(0, -.93, .20), hipR=(84, 6, 0), spineR=(4, 0, 0), chestR=(2, 0, 0), neckR=(-10, 14, 0), headR=(-6, 34, 0), jawR=(24, 0, 0), handL=(.50, .10, .16), handR=(-.46, .24, .10), footL=(.08, .10, -.76), footR=(-.08, .10, -.84), footLp=80, footRp=80, tail1R=(-46, 0, 0), tail2R=(6, 14, 0), tail3R=(12, 14, 0))))

# --- the brute --------------------------------------------------------------
BR = dict(hip=(0, -.03, 0), hipR=(4, 0, 0), chestR=(4, 0, 0), headR=(0, 0, 0), jawR=(4, 0, 0), footL=(0, 0, .04), footR=(0, 0, -.04), handL=(.90, -.70, .30), handR=(-.92, -.72, .30))
def brute(r, p):
    c = {k: V(*p.get(k, BR[k])) for k in BR}; r.start(c["hip"], euler(*c["hipR"]))
    for n in ("chest", "head", "jaw"): r.rot(n, *c[n + "R"])
    C, Cp = r.R["chest"], r.P["chest"]
    for s, g in (("L", 1), ("R", -1)):
        r.ik("thigh" + s, "shin" + s, r.tip["shin" + s], r.tip["shin" + s] + c["foot" + s], V(g * .4, 0, 1), V(g * .3, 0, 1))
        r.ik("upperarm" + s, "forearm" + s, r.tip["forearm" + s], Cp + C @ c["hand" + s], C @ V(g * .8, 0, -.7), V(g * .5, 0, -1))
    return r.finish()
def b_idle(t): b = S(t / 2.4); return dict(hip=(.03 * S(t / 4.8), -.03 + .015 * b, 0), chestR=(4 - 2.5 * b, 0, 2 * S(t / 4.8)), headR=(2 * b, 12 * S(t / 4.8), 0), jawR=(6 + 6 * b, 0, 0), handL=(.90, -.70 + .03 * b, .30), handR=(-.92, -.72 + .03 * b, .30))
def b_walk(t, T=1.3, st=.50):
    ph = t / T; zl, yl, _ = gait(ph, st, .13); zr, yr, _ = gait(ph + .5, st, .13); w = Cc(ph)
    return dict(hip=(.07 * Cc(ph - .3), -.03 + .03 * Cc(2 * ph + .1), 0), hipR=(6, -10 * w, 6 * Cc(ph - .3)), chestR=(6, 14 * w, -5 * Cc(ph - .3)), headR=(0, -6 * w, 0), jawR=(8 + 4 * Cc(2 * ph), 0, 0), footL=(0, yl, zl), footR=(0, yr, zr), handL=(.88, -.70, .28 - .20 * w), handR=(-.90, -.72, .28 + .22 * w))
BRU = dict(
    idle=(4.8, b_idle), walk=(1.3, b_walk),
    slam=keys(K(0), K(.55, hip=(0, .0, -.12), hipR=(-10, -8, 0), chestR=(-20, -10, 0), headR=(6, 0, 0), jawR=(24, 0, 0), handL=(.52, .78, .12), handR=(-.50, .86, .16)),
              K(.68, hip=(0, .02, -.10), hipR=(-10, -8, 0), chestR=(-22, -10, 0), headR=(6, 0, 0), jawR=(30, 0, 0), handL=(.50, .82, .06), handR=(-.48, .90, .10)),
              K(.80, hip=(0, -.20, .16), hipR=(26, 0, 0), chestR=(38, 0, 0), headR=(-26, 0, 0), jawR=(34, 0, 0), handL=(.34, -.40, .78), handR=(-.34, -.42, .80), footR=(0, 0, .16)),
              K(1.05, hip=(0, -.20, .16), hipR=(26, 0, 0), chestR=(36, 0, 0), headR=(-24, 0, 0), jawR=(10, 0, 0), handL=(.36, -.42, .76), handR=(-.36, -.44, .78), footR=(0, 0, .16)), K(1.6)),
    # a sweep of the club
    sweep=keys(K(0), K(.45, hipR=(4, -26, 0), chestR=(-4, -44, 0), headR=(0, 50, 0), jawR=(20, 0, 0), handR=(-1.02, -.02, -.20), handL=(.70, -.40, .50)),
               K(.60, hip=(0, -.10, .12), hipR=(10, 10, 0), chestR=(14, 20, 0), headR=(-10, -20, 0), jawR=(30, 0, 0), handR=(-.40, -.20, .95), handL=(.96, -.40, .0), footR=(0, 0, .14)),
               K(.76, hip=(0, -.10, .14), hipR=(10, 24, 0), chestR=(10, 46, 0), headR=(-10, -50, 0), handR=(.30, -.34, .84), footR=(0, 0, .14)), K(1.25)),
    # what it spits comes out of the belly's mouth
    spit=keys(K(0), K(.50, hip=(0, -.08, -.10), hipR=(-8, 0, 0), chestR=(-14, 0, 0), headR=(-10, 0, 0), jawR=(-4, 0, 0), handL=(.96, -.30, -.10), handR=(-.98, -.30, -.10)),
              K(.64, hip=(0, -.06, .14), hipR=(12, 0, 0), chestR=(12, 0, 0), headR=(-16, 0, 0), jawR=(48, 0, 0), handL=(.90, -.60, -.20), handR=(-.92, -.60, -.20)),
              K(.90, hip=(0, -.06, .12), hipR=(10, 0, 0), chestR=(10, 0, 0), headR=(-14, 0, 0), jawR=(40, 0, 0), handL=(.90, -.60, -.10), handR=(-.92, -.60, -.10)), K(1.35)),
    hurt=keys(K(0), K(.09, hip=(0, .0, -.10), hipR=(-8, 8, 0), chestR=(-14, 16, 6), headR=(-14, 0, 0), jawR=(34, 0, 0)), K(.26, hip=(0, -.08, -.06), chestR=(12, 0, 0), jawR=(14, 0, 0)), K(.52)),
    die=keys(K(0), K(.20, hip=(0, .02, -.12), hipR=(-10, 0, 0), chestR=(-22, 0, 0), headR=(-24, 0, 0), jawR=(50, 0, 0), handL=(.96, .20, .10), handR=(-.98, .20, .10)),
             K(.70, hip=(0, -.34, -.10), hipR=(4, 0, 6), chestR=(16, 0, 6), headR=(10, 20, 0), jawR=(30, 0, 0), handL=(.80, -.70, .30), handR=(-.82, -.70, .30), footL=(.06, 0, .22), footR=(-.06, 0, .20)),
             K(1.05, hip=(0, -.44, .22), hipR=(60, 0, 8), chestR=(14, 0, 4), headR=(-10, 24, 0), jawR=(24, 0, 0), handL=(.80, .0, .50), handR=(-.80, .06, .46), footL=(.06, .10, -.30), footR=(-.06, .10, -.34)),
             K(1.5, hip=(0, -.48, .24), hipR=(68, 0, 8), chestR=(12, 0, 4), headR=(-6, 28, 0), jawR=(18, 0, 0), handL=(.80, .0, .44), handR=(-.80, .06, .42), footL=(.06, .10, -.32), footR=(-.06, .10, -.36))))
SETS = dict(knight=(knight, KNIGHT, STAND), crawler=(crawler, CRAWL, CR), stalker=(stalker, STALK, ST), brute=(brute, BRU, BR))

def sample(name, motion):
    solve, motions, base = SETS[name]; T, src = motions[motion]; r = Rig(name); n = max(2, round(T * FPS) + 1); ts = np.linspace(0, T, n); frames = []
    if not callable(src):
        # a key without a channel: at the ends the stance, in between whatever its neighbors make of it
        ch = {c: ([k[0] for k in src if c in k[1]], [np.atleast_1d(k[1][c]) for k in src if c in k[1]]) for c in {c for k in src for c in k[1]}}
        for c, (t, v) in ch.items():
            if t[0] > 0: t.insert(0, 0.0); v.insert(0, np.atleast_1d(base[c]).astype(float))
            if t[-1] < T: t.append(T); v.append(np.atleast_1d(base[c]).astype(float))
        f = lambda t: {c: tuple(pchip(*ch[c], t)) for c in ch}
    else: f = src
    for t in ts: frames.append(solve(r, f(t)))
    names = list(ALL[name]); hip = np.array([p for p, _ in frames]); q = np.array([[f[1][n] for n in names] for f in frames])
    for i in range(1, len(q)): s = np.sum(q[i] * q[i - 1], axis=1) < 0; q[i][s] *= -1
    return ts, hip, q

# Colour, contrast and tint of the textures
GRADE = dict(knight=(1.15, 1.05, (1, 1, 1)), crawler=(.8, 1.12, (1, 1, 1)), stalker=(.8, 1.12, (1, 1, 1)), brute=(.8, 1.12, (1, 1, 1)))
def grade(a, name):
    sat, con, tint = GRADE[name]; a = np.clip(a, 0, 1).astype(np.float64); y = a @ (.3, .59, .11); used = a.max(-1) > .02; m = np.median(y[used])
    if name != "knight":     # black, and what shines on top of it
        k = np.clip((y - np.percentile(y[used], 70)) / max(np.percentile(y[used], 99) - np.percentile(y[used], 70), .05), 0, 1)[..., None]; low = np.clip(a, 0, 1) * (.42 / max(m, .1) * .42)
        eyes = np.clip((a.max(-1) - a.min(-1) - .38) * 5, 0, 1)[..., None]; bone = np.clip(((a[..., 0] - a[..., 2]) - .10) * 8, 0, 1)[..., None] * (y[..., None] > .4)
        g = low * (1 - k) + (low + np.array([.44, .47, .52])) * k ** 1.5 * 1.0 + low * (k - k ** 1.5); keep = np.maximum(eyes, bone * .8); return np.clip(g * (1 - keep) + a * keep, 0, 1)
    a = y[..., None] + (a - y[..., None]) * sat; glow = np.clip((a.max(-1) - .75) * 5, 0, 1)[..., None]     # eyes, teeth and slime keep theirs
    g = np.clip(m * (np.maximum(a, 0) / m) ** con * tint, 0, 1); return g * (1 - glow) + np.clip(a, 0, 1) * glow

# Every vertex costs about 12 us on the CoreS3: corners at one place whose texture coordinates almost agree become one, with one normal
def weld(P, T, N, near):
    T, N = T.copy(), N.copy(); _, inv = np.unique(np.round(P, 4), axis=0, return_inverse=True); inv = inv.ravel()
    for i in range(inv.max() + 1):
        rest = list(np.nonzero(inv == i)[0])
        while rest:
            c = [k for k in rest if np.abs(T[k] - T[rest[0]]).max() < near]; rest = [k for k in rest if k not in c]
            T[c] = T[c].mean(0); n = N[c].sum(0); l = np.linalg.norm(n); N[c] = n / l if l > .2 else N[c[0]]
    return T, N

def write_glb(out, name, tex):
    d = np.load(f"{out}/{name}.npz"); names = list(d["names"]); bones = ALL[name]; J = {n: V(*p) for n, (_, p) in bones.items()}
    blob, views, acc = bytearray(), [], []
    def put(a, typ, target=None, mm=False):
        a = np.asarray(a); ct = {"f": 5126, "B": 5121, "H": 5123}[a.dtype.char]
        while len(blob) % 4: blob.append(0)
        v = dict(buffer=0, byteOffset=len(blob), byteLength=a.nbytes); views.append(v); blob.extend(a.tobytes()); x = dict(bufferView=len(views) - 1, componentType=ct, count=len(a), type=typ)
        if mm: x["min"], x["max"] = (np.atleast_1d(a.min(0)).tolist(), np.atleast_1d(a.max(0)).tolist())
        acc.append(x); return len(acc) - 1
    nodes = [dict(name=n, translation=(J[n] - (J[bones[n][0]] if bones[n][0] else 0)).tolist()) for n in names]
    for i, n in enumerate(names):
        p = bones[n][0]
        if p: nodes[names.index(p)].setdefault("children", []).append(i)
    ib = np.zeros((len(names), 16), "f")
    for i, n in enumerate(names): m = np.eye(4); m[3, :3] = -J[n]; ib[i] = m.ravel()
    skin = dict(joints=list(range(len(names))), inverseBindMatrices=put(ib, "MAT4")); meshes = []; roots = [0]
    for lod in ("near", "far"):
        g = d[lod + "_g"]
        for k in sorted(set(g)):
            sel = np.repeat(g == k, 3); P, N, T, W, Jt = (d[f"{lod}_{c}"][sel] for c in "pntwj")
            if lod == "far" or name != "knight": T, N = weld(P, T, N, .035 if lod == "far" else .012)
            key = np.round(np.hstack([P, N * .2, T, W, Jt]), 4); _, first, inv = np.unique(key, axis=0, return_index=True, return_inverse=True)
            P, N, T, W, Jt = P[first], N[first], T[first], W[first], Jt[first]; N = N / np.maximum(np.linalg.norm(N, axis=1, keepdims=True), 1e-6)
            Z = np.zeros((len(P), 2)); at = dict(POSITION=put(P.astype("f"), "VEC3", mm=True), NORMAL=put(N.astype("f"), "VEC3"), TEXCOORD_0=put(T.astype("f"), "VEC2"), JOINTS_0=put(np.hstack([Jt, Z]).astype("B"), "VEC4"), WEIGHTS_0=put(np.hstack([W, Z]).astype("f"), "VEC4"))
            meshes.append(dict(name=f"{lod}{k}", primitives=[dict(attributes=at, indices=put(inv.ravel().astype("H"), "SCALAR"), material=1 if k == 1 else 0)])); nodes.append(dict(name=f"{lod}{k}", mesh=len(meshes) - 1, skin=0)); roots.append(len(nodes) - 1)
            print(f"  {name} {lod}{k}: {int((g == k).sum())} triangles, {len(P)} vertices")
    anims = []
    for m in SETS[name][1]:
        ts, hip, q = sample(name, m); t = put(ts.astype("f"), "SCALAR", mm=True); sm = [dict(input=t, output=put(hip.astype("f"), "VEC3"), interpolation="LINEAR")]; ch = [dict(sampler=0, target=dict(node=0, path="translation"))]
        for i, n in enumerate(names):
            if n.startswith("cape") or np.abs(q[:, i] - q[0, i]).max() < 1e-4 and abs(q[0, i, 3]) > .99999: continue
            sm.append(dict(input=t, output=put(q[:, i].astype("f"), "VEC4"), interpolation="LINEAR")); ch.append(dict(sampler=len(sm) - 1, target=dict(node=i, path="rotation")))
        anims.append(dict(name=m, samplers=sm, channels=ch))
    a = grade(np.load(f"{out}/{name}_tex.npy")[..., :3], name); im = Image.fromarray((np.clip(a, 0, 1) * 255).astype(np.uint8)); im = im.resize((tex, tex), Image.BOX) if tex != im.width else im; b = io.BytesIO(); im.save(b, "PNG")
    while len(blob) % 4: blob.append(0)
    views.append(dict(buffer=0, byteOffset=len(blob), byteLength=len(b.getvalue()))); blob.extend(b.getvalue())
    while len(blob) % 4: blob.append(0)
    mat = lambda ds: dict(name="cloth" if ds else "skin", doubleSided=ds, pbrMetallicRoughness=dict(baseColorTexture=dict(index=0)))
    js = dict(asset=dict(version="2.0"), scene=0, scenes=[dict(nodes=roots)], nodes=nodes, meshes=meshes, skins=[skin], animations=anims, accessors=acc, bufferViews=views, buffers=[dict(byteLength=len(blob))],
              images=[dict(bufferView=len(views) - 1, mimeType="image/png")], textures=[dict(source=0)], materials=[mat(False), mat(True)])
    j = json.dumps(js).encode(); j += b" " * (-len(j) % 4)
    open(f"{out}/{name}{tex}.glb", "wb").write(struct.pack("<4sII", b"glTF", 2, 28 + len(j) + len(blob)) + struct.pack("<I4s", len(j), b"JSON") + j + struct.pack("<I4s", len(blob), b"BIN\0") + bytes(blob))
if __name__ == "__main__": write_glb(sys.argv[1], sys.argv[2], int(sys.argv[3]) if len(sys.argv) > 3 else 128)
