"""inc_sale_stall: the sale stall at the root of the dock, as in the reference's market stalls: four squared posts, a sloping striped
awning (strips of weathered terracotta and lime) with a scalloped valance at the front, a counter of boards with a top plank, a balance
scale on it and crates behind. Replaces the primitive one for one: 2.4 x 2.0 m, the awning ~2.45 m up at the back. The valance's points are diamonds half hidden behind its strip."""
import math, pathlib, sys
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[1]))
import importlib, incmodel as I
importlib.reload(I)

NAME = "inc_sale_stall"


def build():
    I.start()
    R = I.rng(79)
    FRONT_H, BACK_H = 2.2, 2.4
    for x in (-1.1, 1.1):
        I.beam("Post", "inc_pine_bark", (x, 0.0, 0.8), (x, FRONT_H, 0.8), 0.11, shade=R.uniform(0.9, 1.05))
        I.beam("Post", "inc_pine_bark", (x, 0.0, -0.8), (x, BACK_H, -0.8), 0.11, shade=R.uniform(0.9, 1.05))
        I.beam("Side Rail", "inc_pine_bark", (x, FRONT_H - 0.04, 0.9), (x, BACK_H - 0.04, -0.9), 0.08, 0.1, shade=0.85)
    I.beam("Front Rail", "inc_pine_bark", (-1.25, FRONT_H - 0.05, 0.8), (1.25, FRONT_H - 0.05, 0.8), 0.1, shade=0.85)
    I.beam("Back Rail", "inc_pine_bark", (-1.25, BACK_H - 0.05, -0.8), (1.25, BACK_H - 0.05, -0.8), 0.1, shade=0.85)
    # the awning: strips along the slope, alternating terracotta and lime, sagging a little between the rails
    slope = math.degrees(math.atan2(BACK_H - FRONT_H, 1.6))
    n = 8
    for k in range(n):
        x = -1.3 + 2.6 * (k + 0.5) / n
        mid = "inc_terracotta" if k % 2 == 0 else "inc_lime"
        I.plank("Canvas", mid, (x, (FRONT_H + BACK_H) / 2 + 0.04, 0.0), (2.6 / n + 0.005, 0.025, 2.05), (-slope, 0, 0), R.uniform(0.95, 1.05), 0.0)
        # the valance: a scallop hanging at the front of each strip
        I.plank("Valance", mid, (x, FRONT_H - 0.05, 1.035), (0.2, 0.2, 0.02), (0, 0, 45), 1.0, 0.0)
        I.plank("Valance", mid, (x, FRONT_H + 0.01, 1.04), (2.6 / n + 0.005, 0.12, 0.02), shade=1.0, bevel=0.0)
    # the counter
    for k in range(4):
        I.plank("Counter", "inc_wood", (0, 0.13 + 0.25 * k, 0.94), (2.2, 0.23, 0.035), (R.uniform(-0.6, 0.6), 0, R.uniform(-0.4, 0.4)), R.uniform(0.84, 1.12))
    for x in (-1.05, 1.05):
        I.plank("Counter", "inc_wood", (x, 0.5, 0.75), (0.035, 1.0, 0.4), shade=0.9)
        I.beam("Counter Post", "inc_pine_bark", (x, 0.0, 0.92), (x, 1.0, 0.92), 0.07, shade=0.85)
    I.plank("Board", "inc_wood", (0, 1.03, 0.75), (2.3, 0.05, 0.5), shade=1.1, bevel=0.01)
    # a balance scale: a post, a beam and two pans
    I.beam("Scale", "inc_iron", (0.5, 1.06, 0.72), (0.5, 1.4, 0.72), 0.025)
    I.beam("Scale", "inc_iron", (0.3, 1.4, 0.72), (0.7, 1.4, 0.72), 0.02)
    for dx in (-0.2, 0.2):
        I.add("Scale Pan", I.bm_cyl(0.09, 0.07, 0.03, 10), "inc_iron", 1.0, I.engine_matrix((0.5 + dx, 1.2, 0.72)))
        I.beam("Scale", "inc_iron", (0.5 + dx, 1.23, 0.72), (0.5 + dx, 1.4, 0.72), 0.008)
    # crates behind the counter
    for (x, y, s, yaw) in ((0.6, 0.0, 0.55, 8), (-0.4, 0.0, 0.5, -12), (0.55, 0.55, 0.42, 20)):
        I.plank("Crate", "inc_wood", (x, y + s / 2, -0.4), (s, s, s), (0, yaw, 0), R.uniform(0.85, 1.05), 0.02)
        I.plank("Crate Band", "inc_pine_bark", (x, y + s / 2, -0.4), (s + 0.02, 0.06, s + 0.02), (0, yaw, 0), 0.85, 0.0)
    return I.finish(NAME, views=((0.9, -1.3, 0.6), (-1.0, 0.8, 0.5)))


if __name__ == "__main__":
    build()
