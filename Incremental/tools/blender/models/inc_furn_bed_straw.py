"""inc_furn_bed_straw: the straw bed of F1 (furn_bed_straw, propuesta-casa-y-dormir.md 4.1; it replaces the jergon): a frame of pine
boards on four squared legs, a headboard of three planks at the head (-Z), a straw mattress in a linen tick under a lime sheet folded
back, a terracotta blanket over the foot and a pillow. 1.0 x 2.1 m, the headboard 0.85 m. Base at y 0, the head toward -Z."""
import math, pathlib, sys
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[1]))
import importlib, incmodel as I, incfurn as F
importlib.reload(I); importlib.reload(F)

NAME = "inc_furn_bed_straw"
W, L = 1.0, 2.1


def build():
    I.start()
    R = I.rng(302)
    # the frame: two side rails and two end rails, on legs
    for sx in (-1, 1):
        I.plank("Rail", "inc_wood", (sx * (W / 2 - 0.04), 0.27, 0), (0.08, 0.16, L - 0.04), (0, 0, 0), R.uniform(0.86, 0.96), 0.01)
    I.plank("Foot Rail", "inc_wood", (0, 0.3, L / 2 - 0.04), (W, 0.22, 0.08), (0, 0, 0), 0.9, 0.01)
    for sx in (-1, 1):
        for sz in (-1, 1):
            I.plank("Leg", "inc_pine_bark", (sx * (W / 2 - 0.05), (0.85 if sz < 0 else 0.4) / 2, sz * (L / 2 - 0.05)), (0.1, 0.85 if sz < 0 else 0.4, 0.1), (0, 0, 0), R.uniform(0.9, 1.05), 0.012)
    # the headboard: three planks between the head legs
    for k in range(3):
        I.plank("Headboard", "inc_wood", (0, 0.42 + 0.14 * k, -L / 2 + 0.05), (W - 0.12, 0.13, 0.04), (0, 0, R.uniform(-0.6, 0.6)), R.uniform(0.9, 1.06), 0.008)
    # the slats under the mattress are hidden; the mattress, sheet, blanket and pillow
    bm = I.bm_box(W - 0.1, 0.14, L - 0.14, 0.05)
    for v in bm.verts:
        if v.co.y > 0.03: v.co.y += R.uniform(-0.02, 0.008)
    I.add("Mattress", bm, "inc_dry_grass", 0.92, I.engine_matrix((0, 0.41, 0.0)))
    I.plank("Sheet", "inc_lime", (0, 0.485, -0.1), (W - 0.04, 0.025, 1.35), (0, 0, 0), 0.96, 0.012)
    I.plank("Sheet Fold", "inc_lime", (0, 0.505, -0.72), (W - 0.06, 0.03, 0.18), (0, 0, 0), 1.0, 0.012)
    I.plank("Blanket", "inc_terracotta", (0, 0.5, 0.62), (W + 0.02, 0.035, 0.75), (0, 0, 0), 1.0, 0.012)
    for sx in (-1, 1):
        I.plank("Blanket Side", "inc_terracotta", (sx * (W / 2 + 0.005), 0.4, 0.62), (0.025, 0.2, 0.75), (0, 0, 0), 0.92, 0.0)
    F.pillow("Pillow", "inc_lime", (0, 0.57, -0.83), (0.66, 0.12, 0.32), 1.0, (4, 0, 0))
    F.straw_tufts("Straw", R, (0, 0.0), (W / 2 - 0.05, L / 2 - 0.08), 0.38, 8)
    return I.finish(NAME)


if __name__ == "__main__":
    build()
