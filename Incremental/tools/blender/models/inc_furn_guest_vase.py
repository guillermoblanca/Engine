"""inc_furn_guest_vase: the jar of flowers from the garden for the guest room (furn_guest_vase, propuesta-casa-y-dormir.md 4.1): a
terracotta jar with two small handles on a little round pine stool, full of magenta bougainvillea, olive sprigs and a few ears of
wheat. 0.45 x 0.45 m, 1.1 m high. Base at y 0."""
import math, pathlib, sys
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[1]))
import importlib, incmodel as I, incfurn as F
importlib.reload(I); importlib.reload(F)

NAME = "inc_furn_guest_vase"
SH = 0.46


def build():
    I.start()
    R = I.rng(320)
    I.add("Stool Top", I.bm_cyl(0.21, 0.21, 0.04, 10), "inc_wood", 1.0, I.engine_matrix((0, SH - 0.04, 0)))
    for a in range(3):
        ang = math.radians(30 + 120 * a)
        I.beam("Stool Leg", "inc_wood", (0.19 * math.cos(ang), 0.0, 0.19 * math.sin(ang)), (0.12 * math.cos(ang), SH - 0.04, 0.12 * math.sin(ang)), 0.04, shade=0.8, bevel=0.0)
    I.add("Jar", F.lathe([(0.07, 0), (0.12, 0.08), (0.13, 0.16), (0.08, 0.27), (0.065, 0.3), (0.08, 0.33)], 10), "inc_terracotta", 1.0, I.engine_matrix((0, SH, 0)))
    for sx in (-1, 1):
        I.add("Ear", I.bm_ring(0.035, 0.012, 6, "z", 0.012), "inc_terracotta", 0.9, I.engine_matrix((sx * 0.11, SH + 0.24, 0)))
    top = SH + 0.33
    for k in range(6):
        a = 2 * math.pi * k / 6 + R.uniform(-0.3, 0.3)
        r = R.uniform(0.07, 0.16)
        I.add("Bloom", I.bm_lump((0.09, 0.07, 0.09), 330 + k, 1, 0.22), "inc_bougainvillea", R.uniform(0.84, 1.0),
              I.engine_matrix((r * math.cos(a), top + R.uniform(0.1, 0.26), r * math.sin(a))))
    for k in range(4):
        a = 2 * math.pi * k / 4 + 0.4
        I.add("Sprig", I.bm_lump((0.05, 0.12, 0.04), 340 + k, 1, 0.15), "inc_olive", R.uniform(0.9, 1.0),
              I.engine_matrix((0.12 * math.cos(a), top + 0.08, 0.12 * math.sin(a)), (math.degrees(math.sin(a)) * 0.5, 0, -math.degrees(math.cos(a)) * 0.5)))
    for k in range(3):
        x, z = R.uniform(-0.05, 0.05), R.uniform(-0.05, 0.05)
        I.beam("Stalk", "inc_wheat", (x * 0.3, top - 0.05, z * 0.3), (x * 2, top + 0.38, z * 2), 0.008, shade=0.9, bevel=0.0)
        I.add("Wheat Ear", I.bm_lump((0.018, 0.05, 0.018), 350 + k, 0, 0.1), "inc_wheat", 1.0, I.engine_matrix((x * 2, top + 0.42, z * 2)))
    return I.finish(NAME)


if __name__ == "__main__":
    build()
