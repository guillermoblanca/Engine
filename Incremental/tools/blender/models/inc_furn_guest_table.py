"""inc_furn_guest_table: the guest room's table and chair (furn_guest_table, propuesta-casa-y-dormir.md 4.1): a small square pine table
with a lime runner, a clay cup and a jug on it, and a ladder-back chair with a rush seat pushed under its front. Table 0.8 x 0.7 m at
0.74 m; with the chair 0.8 x 1.1 m. Base at y 0, the chair toward +Z."""
import math, pathlib, sys
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[1]))
import importlib, incmodel as I, incfurn as F
importlib.reload(I); importlib.reload(F)

NAME = "inc_furn_guest_table"
TW, TD, TH = 0.8, 0.7, 0.74
TZ = -0.2


def build():
    I.start()
    R = I.rng(319)
    I.plank("Top", "inc_wood", (0, TH - 0.02, TZ), (TW, 0.04, TD), (0, 0, 0), 1.0, 0.01)
    I.plank("Apron", "inc_wood", (0, TH - 0.08, TZ), (TW - 0.1, 0.08, TD - 0.1), (0, 0, 0), 0.8, 0.006)
    for sx in (-1, 1):
        for sz in (-1, 1):
            I.plank("Leg", "inc_pine_bark", (sx * (TW / 2 - 0.06), (TH - 0.04) / 2, TZ + sz * (TD / 2 - 0.06)), (0.05, TH - 0.04, 0.05), (0, 0, 0), R.uniform(0.92, 1.04), 0.006)
    I.plank("Runner", "inc_lime", (0, TH + 0.004, TZ), (0.26, 0.008, TD + 0.06), (0, 0, 0), 0.96, 0.0)
    I.add("Cup", F.lathe([(0.03, 0), (0.04, 0.07), (0.042, 0.08)], 8), "inc_clay", 1.0, I.engine_matrix((0.2, TH, TZ + 0.1)))
    I.add("Jug", F.lathe([(0.05, 0), (0.075, 0.07), (0.07, 0.14), (0.04, 0.2), (0.05, 0.22)], 8), "inc_clay", 0.86, I.engine_matrix((-0.22, TH, TZ - 0.12)))
    # the chair: seat of rush, four legs, a ladder back of two slats
    CZ, SH = 0.28, 0.45
    I.plank("Seat Frame", "inc_wood", (0, SH - 0.02, CZ), (0.44, 0.04, 0.4), (0, 0, 0), 0.82, 0.006)
    I.plank("Seat", "inc_dry_grass", (0, SH + 0.005, CZ), (0.4, 0.03, 0.36), (0, 0, 0), 0.92, 0.012)
    for sx in (-1, 1):
        I.plank("Chair Leg", "inc_pine_bark", (sx * 0.19, SH / 2, CZ - 0.17), (0.04, SH, 0.04), (0, 0, 0), 0.95, 0.004)
        I.plank("Chair Back", "inc_pine_bark", (sx * 0.19, 0.5, CZ + 0.18), (0.045, 1.0, 0.045), (-4, 0, 0), 0.95, 0.004)
    for y in (0.72, 0.9):
        I.plank("Slat", "inc_wood", (0, y, CZ + 0.19 + (y - 0.5) * 0.07), (0.38, 0.07, 0.025), (-4, 0, 0), 0.9, 0.005)
    I.plank("Chair Rail", "inc_pine_bark", (0, 0.15, CZ), (0.38, 0.03, 0.03), (0, 0, 0), 0.85, 0.0)
    return I.finish(NAME)


if __name__ == "__main__":
    build()
