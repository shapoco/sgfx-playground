"""The skeletons: name -> (parent, joint position). Meters, y up, facing +z, the character's left is +x.
Every joint's rest orientation is the identity. Shared by blender/characters.py and motions.py."""
def mirror(d):
    out = {}
    for n, (p, (x, y, z)) in d.items():
        if n.endswith("L"):
            out[n] = (p, (x, y, z)); out[n[:-1] + "R"] = (p[:-1] + "R" if p.endswith("L") else p, (-x, y, z))
        else: out[n] = (p, (x, y, z))
    return out
KNIGHT = mirror({
    "hips": (None, (0, .98, 0)), "spine": ("hips", (0, 1.09, 0)), "chest": ("spine", (0, 1.27, 0)), "head": ("chest", (0, 1.57, .01)),
    "upperarmL": ("chest", (.215, 1.475, 0)), "forearmL": ("upperarmL", (.235, 1.185, 0)), "handL": ("forearmL", (.245, .925, 0)),
    "thighL": ("hips", (.105, .95, 0)), "shinL": ("thighL", (.115, .52, .015)), "footL": ("shinL", (.115, .09, -.01)),
    "cape1": ("chest", (0, 1.47, -.135)), "cape2": ("cape1", (0, 1.13, -.185)), "cape3": ("cape2", (0, .79, -.20))})
CRAWLER = mirror({
    "hips": (None, (0, .50, -.34)), "spine": ("hips", (0, .56, -.10)), "chest": ("spine", (0, .56, .18)), "neck": ("chest", (0, .58, .38)),
    "head": ("neck", (0, .60, .54)), "jaw": ("head", (0, .54, .58)), "tail1": ("hips", (0, .52, -.50)), "tail2": ("tail1", (0, .56, -.80)),
    "armL": ("chest", (.13, .56, .22)), "forearmL": ("armL", (.42, .66, .34)), "legL": ("hips", (.12, .50, -.34)), "shinL": ("legL", (.42, .64, -.46))})
STALKER = mirror({
    "hips": (None, (0, 1.12, -.06)), "spine": ("hips", (0, 1.28, -.04)), "chest": ("spine", (0, 1.50, .06)), "neck": ("chest", (0, 1.70, .20)),
    "head": ("neck", (0, 1.76, .36)), "jaw": ("head", (0, 1.70, .40)), "upperarmL": ("chest", (.21, 1.62, .12)), "forearmL": ("upperarmL", (.36, 1.22, .06)),
    "thighL": ("hips", (.13, 1.08, -.04)), "shinL": ("thighL", (.18, .70, .20)), "footL": ("shinL", (.18, .34, -.12)),
    "tail1": ("hips", (0, 1.10, -.20)), "tail2": ("tail1", (0, .92, -.58)), "tail3": ("tail2", (0, .86, -.98))})
BRUTE = mirror({
    "hips": (None, (0, .78, -.05)), "chest": ("hips", (0, 1.18, .02)), "head": ("chest", (0, 1.72, .36)), "jaw": ("chest", (0, 1.02, .50)),
    "thighL": ("hips", (.30, .70, 0)), "shinL": ("thighL", (.37, .36, .08)),
    "upperarmL": ("chest", (.56, 1.50, .06)), "forearmL": ("upperarmL", (.80, 1.02, .10))})
ALL = dict(knight=KNIGHT, crawler=CRAWLER, stalker=STALKER, brute=BRUTE)
# where the ends of the limbs are at rest
TIPS = dict(crawler=dict(forearmL=(.50, 0, .52), shinL=(.52, 0, -.62)), stalker=dict(forearmL=(.42, .70, .22), footL=(.18, 0, .06)),
            brute=dict(shinL=(.38, 0, .04), forearmL=(.88, .38, .20)))
