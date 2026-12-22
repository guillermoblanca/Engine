"""inc_furn_rug: the esparto rug of the bedroom (furn_rug, propuesta-casa-y-dormir.md 4.1): an oval mat of braided esparto, its braid
coiled in rings that alternate pale and dark straw, a terracotta ring near the edge. Flat on the floor: 1.4 x 2.0 m, 3 cm high, so the
player walks over it. Base at y 0."""
import math, pathlib, sys
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[1]))
import importlib, incmodel as I, incfurn as F
importlib.reload(I); importlib.reload(F)

NAME = "inc_furn_rug"
RX, RZ = 0.7, 1.0
RINGS = 6
SIDES = 20


def ring(r0, r1, y, mid, shade, R):
    """A flat oval band between the fractions r0 and r1 of the rug's radii, its top at y, bevelled a hair at the outer edge."""
    bm = I.bmesh.new()
    inner, outer, low = [], [], []
    for s in range(SIDES):
        a = 2 * math.pi * s / SIDES
        c, sn = math.cos(a), math.sin(a)
        k = 1.0 + R.uniform(-0.01, 0.01)
        inner.append(bm.verts.new((RX * r0 * c, y, RZ * r0 * sn)))
        outer.append(bm.verts.new((RX * r1 * c * k, y, RZ * r1 * sn * k)))
        low.append(bm.verts.new((RX * r1 * c * k * 1.01, 0.0, RZ * r1 * sn * k * 1.01)))
    for s in range(SIDES):
        t = (s + 1) % SIDES
        if r0 > 0: bm.faces.new((inner[s], inner[t], outer[t], outer[s]))
        bm.faces.new((outer[s], outer[t], low[t], low[s]))
    if r0 == 0: bm.faces.new(outer)
    I.bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    for f in bm.faces:
        if f.normal.y < -0.5: f.normal_flip()
    I.add("Braid", bm, mid, shade, None)


def build():
    I.start()
    R = I.rng(305)
    for k in range(RINGS):
        r0, r1 = k / RINGS, (k + 1) / RINGS
        y = 0.03 - 0.004 * k
        if k == RINGS - 2: ring(r0, r1, y, "inc_terracotta", 0.92, R)
        else: ring(r0, r1, y, "inc_dry_grass", 1.0 if k % 2 == 0 else 0.76, R)
    return I.finish(NAME)


if __name__ == "__main__":
    build()
