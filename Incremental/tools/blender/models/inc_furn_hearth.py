"""inc_furn_hearth: the kitchen's fogon (furn_hearth, propuesta-casa-y-dormir.md 4.1): a raised hearth of limestone blocks against the
wall, its firebox an arch of dark stone under a whitewashed hood that narrows up into the chimney, three hearthstones round the embers with a
clay cooking pot on them. The flame is its own model (inc_furn_hearth_fire, it flickers). A wall piece: its
back at z -0.45 against the wall (under the chimney). 1.3 x 0.9 m, the hood up to 1.9 m."""
import math, pathlib, sys
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[1]))
import importlib, incmodel as I, incfurn as F
importlib.reload(I); importlib.reload(F)

NAME = "inc_furn_hearth"
W, D, BASE = 1.2, 0.8, 0.42
FIRE_AT = (0.0, BASE, 0.05)      # where the element puts inc_furn_hearth_fire


def build():
    I.start()
    R = I.rng(306)
    z0 = -0.45 + D / 2            # the hearth's centre in z (back against -0.45)
    # the plinth: two courses of blocks, each its own shade
    for c in range(2):
        y = BASE / 4 + c * BASE / 2
        n = 3 if c == 0 else 4
        for k in range(n):
            bw = W / n
            I.plank("Block", "inc_limestone", (-W / 2 + bw * (k + 0.5) + R.uniform(-0.01, 0.01), y, z0), (bw - 0.015, BASE / 2 - 0.012, D), (0, 0, 0), R.uniform(0.84, 1.0), 0.02)
    I.plank("Slab", "inc_limestone", (0, BASE + 0.025, z0 + 0.02), (W + 0.06, 0.05, D + 0.04), (0, 0, 0), 0.92, 0.012)
    # the firebox: a dark back and two cheeks, an arch stone on top
    I.plank("Firebox", "inc_limestone", (0, BASE + 0.3, -0.38), (0.7, 0.56, 0.1), (0, 0, 0), 0.48, 0.0)
    for sx in (-1, 1):
        I.plank("Cheek", "inc_limestone", (sx * 0.45, BASE + 0.3, z0 - 0.05), (0.26, 0.6, D - 0.1), (0, 0, 0), R.uniform(0.86, 0.96), 0.02)
    I.plank("Arch", "inc_limestone", (0, BASE + 0.66, z0 - 0.02), (W, 0.14, D - 0.04), (0, 0, 0), 0.9, 0.025)
    # the hood: a lime trapezoid narrowing toward the chimney
    bm = I.bmesh.new()
    lo = [(-W / 2, 0, D / 2 - 0.02), (W / 2, 0, D / 2 - 0.02), (W / 2, 0, -D / 2), (-W / 2, 0, -D / 2)]
    hi = [(-0.3, 0.6, 0.12), (0.3, 0.6, 0.12), (0.3, 0.6, -D / 2), (-0.3, 0.6, -D / 2)]
    vl = [bm.verts.new(p) for p in lo]; vh = [bm.verts.new(p) for p in hi]
    for i in range(4):
        j = (i + 1) % 4
        bm.faces.new((vl[i], vl[j], vh[j], vh[i]))
    bm.faces.new(vh)
    I.bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    I.add("Hood", bm, "inc_lime", 0.92, I.engine_matrix((0, BASE + 0.73, z0)))
    I.plank("Hood Shelf", "inc_wood", (0, BASE + 0.76, z0 + D / 2 + 0.01), (W + 0.1, 0.05, 0.12), (0, 0, 0), 0.8, 0.008)
    # two clay bowls on the shelf
    for x in (-0.38, 0.4):
        I.add("Bowl", F.lathe([(0.04, 0), (0.08, 0.05), (0.085, 0.06)], 8), "inc_clay", R.uniform(0.9, 1.0), I.engine_matrix((x, BASE + 0.785, z0 + D / 2 + 0.01)))
    # the embers' bed, the trivet and the pot
    I.plank("Ash", "inc_limestone", (0, BASE + 0.055, 0.0), (0.6, 0.02, 0.4), (0, 0, 0), 0.6, 0.008)
    # three hearthstones round the embers, the pot standing on them
    for a in range(3):
        ang = math.radians(90 + 120 * a)
        I.add("Hearthstone", I.bm_rock((0.07, 0.07, 0.06), 320 + a, 14), "inc_limestone", R.uniform(0.6, 0.75), I.engine_matrix((0.16 * math.cos(ang), BASE + 0.11, 0.13 * math.sin(ang))))
    I.add("Pot", F.lathe([(0.07, 0), (0.14, 0.06), (0.16, 0.14), (0.12, 0.22), (0.13, 0.25)], 10), "inc_clay", 1.0, I.engine_matrix((0, BASE + 0.17, 0)))
    return I.finish(NAME)


if __name__ == "__main__":
    build()
