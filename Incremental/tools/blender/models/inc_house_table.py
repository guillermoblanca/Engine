"""inc_house_table: the table of the house (house_table, propuesta-casa-y-dormir.md 4.1 and 4.5: the furniture is bought looking at it,
from F0 on): a sturdy pine writing table with a drawer, the house's ledger open on it (lime pages, leather covers), an inkwell and a
quill, a leather purse spilling copper coins, a candle, and a three-legged stool at its front. Table 1.2 x 0.7 m at 0.78 m; with the stool
1.2 x 1.05 m. Base at y 0, the stool toward +Z (where the player stands)."""
import math, pathlib, sys
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[1]))
import importlib, incmodel as I, incfurn as F
importlib.reload(I); importlib.reload(F)

NAME = "inc_house_table"
W, D, H = 1.2, 0.7, 0.78
TZ = -0.17


def build():
    I.start()
    R = I.rng(321)
    for k in range(2):
        I.plank("Top", "inc_wood", (0, H - 0.025, TZ - D / 4 + D / 2 * k), (W, 0.05, D / 2 - 0.006), (0, R.uniform(-0.4, 0.4), 0), R.uniform(0.94, 1.06), 0.01)
    I.plank("Apron", "inc_wood", (0, H - 0.1, TZ), (W - 0.12, 0.1, D - 0.12), (0, 0, 0), 0.8, 0.006)
    I.plank("Drawer", "inc_wood", (0.2, H - 0.1, TZ + D / 2 - 0.05), (0.4, 0.08, 0.02), (0, 0, 0), 0.92, 0.006)
    I.add("Drawer Knob", I.bm_cyl(0.015, 0.015, 0.03, 6, axis="z"), "inc_copper", 0.9, I.engine_matrix((0.2, H - 0.1, TZ + D / 2 - 0.04)))
    F.legs("Leg", "inc_pine_bark", W, D, H - 0.05, 0.07, 1.0, 0.0, R)
    # the ledger: two leather covers open, a fan of lime pages
    for sx in (-1, 1):
        I.plank("Cover", "inc_leather", (sx * 0.15, H + 0.008, TZ + 0.05), (0.3, 0.012, 0.4), (0, -6, sx * -4), 1.0, 0.003)
        I.plank("Pages", "inc_lime", (sx * 0.145, H + 0.024, TZ + 0.05), (0.28, 0.022, 0.38), (0, -6, sx * -7), 0.94, 0.004)
    I.plank("Spine", "inc_leather", (0, H + 0.012, TZ + 0.05), (0.04, 0.02, 0.4), (0, -6, 0), 0.8, 0.003)
    # the inkwell and the quill
    I.add("Inkwell", F.lathe([(0.04, 0), (0.045, 0.04), (0.02, 0.06), (0.022, 0.07)], 8), "inc_leather", 0.5, I.engine_matrix((0.42, H, TZ - 0.18)))
    I.beam("Quill", "inc_lime", (0.42, H + 0.05, TZ - 0.18), (0.36, H + 0.26, TZ - 0.28), 0.012, shade=1.0, bevel=0.0)
    I.add("Vane", I.bm_box(0.04, 0.12, 0.006), "inc_lime", 0.92, I.engine_matrix((0.37, H + 0.22, TZ - 0.26), (25, 30, 15)))
    # the purse and its coins
    I.add("Purse", I.bm_lump((0.08, 0.06, 0.07), 322, 1, 0.12, 0.4), "inc_leather", 1.0, I.engine_matrix((-0.42, H + 0.04, TZ - 0.12)))
    for k in range(4):
        I.add("Coin", I.bm_cyl(0.022, 0.022, 0.008, 6), "inc_copper", R.uniform(0.92, 1.0),
              I.engine_matrix((-0.32 + R.uniform(-0.04, 0.06), H + 0.004 + 0.008 * (k % 3), TZ - 0.06 + R.uniform(-0.05, 0.05)), (R.uniform(-6, 6), 0, R.uniform(-6, 6))))
    # the candle on a clay dish
    I.add("Candle", I.bm_cyl(0.025, 0.024, 0.12, 6), "inc_lime", 0.9, I.engine_matrix((-0.44, H + 0.01, TZ + 0.2)))
    I.add("Candle Dish", I.bm_cyl(0.06, 0.06, 0.012, 8), "inc_copper", 0.8, I.engine_matrix((-0.44, H, TZ + 0.2)))
    I.add("Flame", I.bm_lump((0.015, 0.035, 0.015), 323, 0, 0.1), "inc_fire", 1.0, I.engine_matrix((-0.44, H + 0.165, TZ + 0.2)))
    # the stool
    SZ, SH = 0.36, 0.46
    I.add("Stool", I.bm_cyl(0.17, 0.17, 0.045, 10), "inc_wood", 0.9, I.engine_matrix((0.0, SH - 0.045, SZ)))
    for a in range(3):
        ang = math.radians(90 + 120 * a)
        I.beam("Stool Leg", "inc_pine_bark", (0.0 + 0.17 * math.cos(ang), 0.0, SZ + 0.17 * math.sin(ang)), (0.1 * math.cos(ang), SH - 0.045, SZ + 0.1 * math.sin(ang)), 0.035, shade=0.92, bevel=0.0)
    return I.finish(NAME)


if __name__ == "__main__":
    build()
