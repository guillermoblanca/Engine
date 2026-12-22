"""inc_furn_board: the island board of the big workshop (furn_board, propuesta-casa-y-dormir.md 4.1): a map of the island painted on a
board in a pine frame, standing on two darker battens against the wall: the sea blue, the island's sand and green zones, the paths in pale sand,
copper pins with white or copper heads for the automatons (six materials: no trade colours), a little shelf of chalk under it. A wall piece: its back at z -0.115. 1.3 x 0.25 m,
1.95 m high (the map from 1.0 to 1.85 m)."""
import math, pathlib, sys
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[1]))
import importlib, incmodel as I, incfurn as F
importlib.reload(I); importlib.reload(F)

NAME = "inc_furn_board"
W, H, Y0 = 1.2, 0.85, 1.0
LEAN = -4.0       # degrees: leaning back onto the wall
Z0 = 0.085


def flat(name, mid, pts, z, shade, M):
    """A flat polygon (x, y) on the board at depth z (a painted shape)."""
    bm = I.bmesh.new()
    vs = [bm.verts.new((x, y, z)) for x, y in pts]
    bm.faces.new(vs)
    I.bmesh.ops.triangulate(bm, faces=list(bm.faces))
    I.bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    for f in bm.faces:
        if f.normal.z < 0: f.normal_flip()
    I.add(name, bm, mid, shade, M)


def build():
    I.start()
    R = I.rng(310)
    M = I.engine_matrix((0, 0, Z0), (LEAN, 0, 0))
    for sx in (-1, 1):
        I.add("Batten", I.bm_box(0.07, Y0 + H + 0.1, 0.05, 0.008), "inc_wood", R.uniform(0.7, 0.8), M @ I.engine_matrix((sx * (W / 2 - 0.08), (Y0 + H + 0.1) / 2, -0.04)))
    I.add("Board", I.bm_box(W, H, 0.03, 0.004), "inc_sea", 1.0, M @ I.engine_matrix((0, Y0 + H / 2, 0)))
    for y in (Y0 - 0.02, Y0 + H + 0.02):
        I.add("Frame", I.bm_box(W + 0.08, 0.05, 0.05, 0.008), "inc_wood", 0.9, M @ I.engine_matrix((0, y, 0.01)))
    for sx in (-1, 1):
        I.add("Frame", I.bm_box(0.05, H + 0.1, 0.05, 0.008), "inc_wood", 0.86, M @ I.engine_matrix((sx * (W / 2 + 0.015), Y0 + H / 2, 0.01)))
    # the island as the plan draws it: taller than wide, a bay at the foot (the cove), a sand coast, the green of the pines up its middle,
    # the zigzag path up from the cove, copper and white pins on the path and the zones (where the automatons are)
    cx, cy = 0.02, Y0 + H / 2
    coast = []
    for k in range(18):
        a = 2 * math.pi * k / 18
        r = 1.0 + 0.1 * math.sin(2 * a + 0.6) + 0.07 * math.sin(5 * a) + R.uniform(-0.04, 0.04)
        if abs(a - 1.5 * math.pi) < 0.4: r *= 0.72                 # the cove's bay at the bottom
        coast.append((cx + 0.27 * r * math.cos(a), cy + 0.36 * r * math.sin(a)))
    flat("Island", "inc_sand", coast, 0.017, 0.92, M)
    for (gx, gy, rx, ry, seed) in ((0.02, 0.1, 0.15, 0.17, 1), (-0.08, -0.08, 0.08, 0.07, 2), (0.1, -0.04, 0.07, 0.06, 3)):
        blob = [(cx + gx + rx * (1 + R.uniform(-0.15, 0.1)) * math.cos(2 * math.pi * k / 9), cy + gy + ry * (1 + R.uniform(-0.15, 0.1)) * math.sin(2 * math.pi * k / 9)) for k in range(9)]
        flat("Pines", "inc_pine_crown", blob, 0.019, 0.9 + 0.05 * seed, M)
    pts = [(0.0, -0.3), (0.06, -0.2), (-0.05, -0.12), (0.05, -0.03), (-0.03, 0.06), (0.02, 0.2)]
    for (x0, y0), (x1, y1) in zip(pts, pts[1:]):
        L = math.hypot(x1 - x0, y1 - y0)
        I.add("Path", I.bm_box(L + 0.01, 0.014, 0.004), "inc_sand", 1.0, M @ I.engine_matrix((cx + (x0 + x1) / 2, cy + (y0 + y1) / 2, 0.022), (0, 0, math.degrees(math.atan2(y1 - y0, x1 - x0)))))
    for k, (x, y, mid) in enumerate(((0.06, -0.2, "inc_copper"), (-0.05, -0.12, "inc_lime"), (0.12, -0.05, "inc_copper"), (-0.12, -0.07, "inc_lime"),
                                     (0.0, 0.12, "inc_copper"), (0.07, 0.2, "inc_lime"), (-0.06, 0.24, "inc_copper"))):
        I.add("Pin", I.bm_cyl(0.004, 0.004, 0.03, 4, axis="z"), "inc_copper", 1.0, M @ I.engine_matrix((cx + x, cy + y, 0.015)))
        I.add("Pin Head", I.bm_box(0.026, 0.026, 0.02, 0.006), mid, 1.0, M @ I.engine_matrix((cx + x, cy + y, 0.05)))
    # the chalk shelf under the map
    I.add("Shelf", I.bm_box(W * 0.8, 0.025, 0.09, 0.005), "inc_wood", 0.8, M @ I.engine_matrix((0, Y0 - 0.07, 0.05)))
    I.add("Chalk", I.bm_box(0.08, 0.02, 0.02, 0.004), "inc_lime", 1.0, M @ I.engine_matrix((0.2, Y0 - 0.047, 0.05), (0, 12, 0)))
    return I.finish(NAME)


if __name__ == "__main__":
    build()
