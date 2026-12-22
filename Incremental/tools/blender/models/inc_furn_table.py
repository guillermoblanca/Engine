"""inc_furn_table: the kitchen's pine table (furn_table, propuesta-casa-y-dormir.md 4.1): a top of three thick planks on four squared,
slightly splayed legs with stretchers, a bench of two planks along its front, a clay jug, two bowls and a loaf on it. 1.4 x 0.8 m top at
0.76 m; with the bench 1.4 x 1.2 m. Base at y 0, the bench toward +Z."""
import math, pathlib, sys
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[1]))
import importlib, incmodel as I, incfurn as F
importlib.reload(I); importlib.reload(F)

NAME = "inc_furn_table"
W, D, H = 1.4, 0.8, 0.76
TZ = -0.15     # the table's centre in z (the bench in front)


def build():
    I.start()
    R = I.rng(308)
    for k in range(3):
        I.plank("Top", "inc_wood", (R.uniform(-0.015, 0.015), H - 0.025, TZ - D / 3 + D / 3 * k), (W, 0.05, D / 3 - 0.006), (0, R.uniform(-0.5, 0.5), 0), R.uniform(0.92, 1.06), 0.01)
    for sx in (-1, 1):
        for sz in (-1, 1):
            I.beam("Leg", "inc_pine_bark", (sx * 0.62, 0.0, TZ + sz * 0.34), (sx * 0.6, H - 0.05, TZ + sz * 0.31), 0.07, shade=R.uniform(0.92, 1.05), bevel=0.008)
        I.beam("Stretcher", "inc_pine_bark", (sx * 0.61, 0.16, TZ - 0.32), (sx * 0.61, 0.16, TZ + 0.32), 0.045, shade=0.86, bevel=0.0)
    I.beam("Stretcher", "inc_pine_bark", (-0.6, 0.16, TZ), (0.6, 0.16, TZ), 0.045, shade=0.86, bevel=0.0)
    # the bench
    BZ = 0.31
    for k in range(2):
        I.plank("Bench", "inc_wood", (0, 0.44, BZ - 0.06 + 0.12 * k), (1.2, 0.04, 0.115), (0, 0, 0), R.uniform(0.86, 0.98), 0.008)
    for sx in (-1, 1):
        I.plank("Bench Leg", "inc_pine_bark", (sx * 0.48, 0.21, BZ), (0.05, 0.42, 0.22), (0, 0, 0), 0.9, 0.006)
    # on the table: a jug, two bowls, a loaf
    I.add("Jug", F.lathe([(0.06, 0), (0.085, 0.08), (0.08, 0.16), (0.045, 0.22), (0.055, 0.25)], 8), "inc_terracotta", 1.0, I.engine_matrix((-0.42, H, TZ - 0.1)))
    I.add("Jug Handle", I.bm_ring(0.05, 0.015, 6, "z", 0.015), "inc_terracotta", 0.92, I.engine_matrix((-0.5, H + 0.15, TZ - 0.1)))
    for x, z in ((0.05, TZ + 0.18), (0.35, TZ + 0.12)):
        I.add("Bowl", F.lathe([(0.035, 0), (0.08, 0.045), (0.085, 0.055)], 8), "inc_clay", R.uniform(0.9, 1.0), I.engine_matrix((x, H, z)))
    I.add("Loaf", I.bm_lump((0.12, 0.06, 0.08), 309, 1, 0.08, 0.3), "inc_wheat", 0.82, I.engine_matrix((0.32, H + 0.03, TZ - 0.15)))
    return I.finish(NAME)


if __name__ == "__main__":
    build()
