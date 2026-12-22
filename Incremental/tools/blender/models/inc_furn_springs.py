"""inc_furn_springs: the clock springs of the big workshop (furn_springs, propuesta-casa-y-dormir.md 4.1): a low trestle stool of pine with
a big copper spring standing on its edge in a cradle, two smaller ones standing in a box, the automatons' winding key (as on their backs, inc_bot_*)
leaning on it. 0.6 x 0.45 m, 0.72 m high. Base at y 0."""
import math, pathlib, sys
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[1]))
import importlib, incmodel as I, incfurn as F
importlib.reload(I); importlib.reload(F)

NAME = "inc_furn_springs"
H = 0.5


def spiral(name, mid, r0, r1, turns, thick, width, M, steps=40):
    """A flat clock spring: a strip coiled from r0 out to r1 lying in the local xz plane, `width` high."""
    bm = I.bmesh.new()
    rows = []
    for i in range(steps + 1):
        t = i / steps
        a = 2 * math.pi * turns * t
        r = r0 + (r1 - r0) * t
        c, s = math.cos(a), math.sin(a)
        rows.append([bm.verts.new(((r + dr) * c, dy, (r + dr) * s)) for dr, dy in ((-thick / 2, 0), (thick / 2, 0), (thick / 2, width), (-thick / 2, width))])
    for a, b in zip(rows, rows[1:]):
        for k in range(4):
            bm.faces.new((a[k], a[(k + 1) % 4], b[(k + 1) % 4], b[k]))
    I.bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    I.add(name, bm, mid, 1.0, M)


def build():
    I.start()
    R = I.rng(311)
    I.plank("Top", "inc_wood", (0, H - 0.025, 0), (0.6, 0.05, 0.42), (0, 0, 0), 1.0, 0.01)
    F.legs("Leg", "inc_pine_bark", 0.6, 0.42, H - 0.05, 0.06, 0.94, 0.03, R)
    I.plank("Low Shelf", "inc_wood", (0, 0.14, 0), (0.5, 0.025, 0.34), (0, 0, 0), 0.8, 0.006)
    # the big spring stands on its edge in a cradle, its coil facing the front (+Z), so it reads as a spring
    spiral("Spring", "inc_copper", 0.025, 0.16, 3.0, 0.014, 0.04, I.engine_matrix((-0.1, H + 0.19, -0.02), (90, 0, 0)), 28)
    I.plank("Cradle", "inc_wood", (-0.1, H + 0.025, -0.02), (0.24, 0.05, 0.08), (0, 0, 0), 0.74, 0.006)
    I.plank("Box", "inc_wood", (0.18, H + 0.05, -0.04), (0.18, 0.1, 0.22), (0, 8, 0), 0.82, 0.008)
    for k in range(2):
        spiral("Small Spring", "inc_copper", 0.015, 0.07, 2.5, 0.008, 0.025, I.engine_matrix((0.18, H + 0.12, -0.09 + 0.1 * k), (90, 8, 0)), 16)
    # the winding key: a shank and a bow of two lobes
    I.beam("Key Shank", "inc_steel", (0.29, 0.02, 0.24), (0.27, H + 0.12, 0.2), 0.022, shade=0.54, bevel=0.0)
    for sx in (-1, 1):
        I.add("Key Bow", I.bm_cyl(0.05, 0.05, 0.02, 8, axis="z"), "inc_copper", 0.9, I.engine_matrix((0.27 + sx * 0.05, H + 0.14, 0.2)))
    return I.finish(NAME)


if __name__ == "__main__":
    build()
