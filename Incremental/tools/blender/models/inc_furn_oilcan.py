"""inc_furn_oilcan: the oil can of the big workshop (furn_oilcan, propuesta-casa-y-dormir.md 4.1): a copper oil can with a long thin
spout and a thumb pump, beside a stoneware jar of olive oil and an oily rag, on a little shelf-stand of pine with a lower shelf.
0.5 x 0.35 m, 0.9 m high. Base at y 0."""
import math, pathlib, sys
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[1]))
import importlib, incmodel as I, incfurn as F
importlib.reload(I); importlib.reload(F)

NAME = "inc_furn_oilcan"
H = 0.62


def build():
    I.start()
    R = I.rng(312)
    I.plank("Top", "inc_wood", (0, H - 0.02, 0), (0.5, 0.04, 0.34), (0, 0, 0), 1.0, 0.008)
    I.plank("Low Shelf", "inc_wood", (0, 0.18, 0), (0.44, 0.03, 0.3), (0, 0, 0), 0.84, 0.006)
    for sx in (-1, 1):
        I.plank("Side", "inc_pine_bark", (sx * 0.23, H / 2, 0), (0.04, H, 0.32), (0, 0, 0), R.uniform(0.9, 1.0), 0.006)
    # the oil can: a squat cone body, a dome, the spout, the pump knob
    can = (-0.08, H, 0.02)
    I.add("Can", F.lathe([(0.1, 0), (0.105, 0.05), (0.085, 0.09), (0.03, 0.13), (0.025, 0.15)], 10, cap_top=True), "inc_copper", 1.0, I.engine_matrix(can))
    I.beam("Spout", "inc_tin", (can[0] + 0.06, can[1] + 0.08, can[2]), (can[0] + 0.24, can[1] + 0.27, can[2] + 0.02), 0.014, shade=0.9, bevel=0.0)
    I.add("Pump", I.bm_cyl(0.022, 0.022, 0.04, 6), "inc_tin", 1.0, I.engine_matrix((can[0], can[1] + 0.15, can[2])))
    I.beam("Handle", "inc_copper", (can[0] - 0.1, can[1] + 0.03, can[2]), (can[0] - 0.05, can[1] + 0.13, can[2]), 0.015, shade=0.85, bevel=0.0)
    # the oil jar and the rag
    I.add("Oil Jar", F.lathe([(0.06, 0), (0.08, 0.06), (0.075, 0.14), (0.035, 0.18), (0.04, 0.2)], 8), "inc_clay", 0.92, I.engine_matrix((0.14, H, -0.05)))
    I.add("Cork", I.bm_cyl(0.03, 0.032, 0.03, 6), "inc_wood", 0.7, I.engine_matrix((0.14, H + 0.2, -0.05)))
    bm = I.bm_box(0.16, 0.025, 0.12, 0.01)
    for v in bm.verts: v.co.y += 0.012 * math.sin(v.co.x * 30)
    I.add("Rag", bm, "inc_lime", 0.76, I.engine_matrix((0.12, H + 0.012, 0.1), (0, 25, 0)))
    # spare cans on the low shelf
    for x in (-0.1, 0.08):
        I.add("Tin", I.bm_cyl(0.06, 0.06, 0.12, 8), "inc_tin", R.uniform(0.84, 0.96), I.engine_matrix((x, 0.195, 0.0)))
    return I.finish(NAME)


if __name__ == "__main__":
    build()
