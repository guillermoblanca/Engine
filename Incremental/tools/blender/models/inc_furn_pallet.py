"""inc_furn_pallet: the jergon of F0 (furn_pallet, propuesta-casa-y-dormir.md 4.1): a sack of linen stuffed with straw lying on the floor,
lumpy and sagging, straw poking out of its seams, a rolled blanket of terracotta wool at its foot and a flat pillow at its head (-Z).
0.8 x 1.9 m, 0.2 m high. Base at y 0, its long side along z, the head toward -Z."""
import math, pathlib, sys
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[1]))
import importlib, incmodel as I, incfurn as F
importlib.reload(I); importlib.reload(F)

NAME = "inc_furn_pallet"


def build():
    I.start()
    R = I.rng(301)
    # the sack: a squashed box, its top pushed in lumps (a 4 x 6 grid of the top face, jittered down)
    bm = I.bm_box(0.78, 0.18, 1.86, 0.05)
    bm.verts.ensure_lookup_table()
    for v in bm.verts:
        if v.co.y > 0.05:
            v.co.y += R.uniform(-0.035, 0.01)
            v.co.x *= R.uniform(0.97, 1.02)
    I.add("Sack", bm, "inc_lime", 0.84, I.engine_matrix((0, 0.09, 0.02)))
    # the seams: two darker bands of ticking across it
    for z in (-0.35, 0.4):
        I.plank("Seam", "inc_lime", (0, 0.165, z), (0.8, 0.02, 0.04), (0, R.uniform(-3, 3), 0), 0.68, 0.0)
    F.straw_tufts("Straw", R, (0, 0.02), (0.39, 0.92), 0.12, 14)
    # the pillow at the head and the rolled blanket at the foot
    F.pillow("Pillow", "inc_lime", (0.0, 0.2, -0.72), (0.56, 0.09, 0.3), 0.96, (0, 4, 0))
    I.add("Blanket", I.bm_cyl(0.085, 0.085, 0.74, 8, axis="x"), "inc_terracotta", 1.0, I.engine_matrix((-0.37, 0.25, 0.7), (0, 3, 0)))
    I.plank("Blanket Fold", "inc_terracotta", (0, 0.185, 0.55), (0.72, 0.025, 0.3), (0, 3, 0), 0.92, 0.01)
    return I.finish(NAME)


if __name__ == "__main__":
    build()
