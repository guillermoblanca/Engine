"""inc_rock_mound: the heap of limestone boulders that frames the mine's mouth, as in the reference: one big angular boulder with a
weathered flat top, four smaller ones leaning on it round its foot and broken stones scattered, in shades of inc_stone_grey and
inc_limestone. Replaces the primitive one for one: about 7 x 6.5 m and 4 m above the ground before its placement scale (0.45-0.7)."""
import math, pathlib, sys
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[1]))
import importlib, incmodel as I
importlib.reload(I)

NAME = "inc_rock_mound"


def build():
    I.start()
    R = I.rng(11)
    I.add("Boulder", I.bm_rock((3.0, 2.5, 2.6), 11, points=60, squash_top=0.2), "inc_stone_grey", 1.0, I.engine_matrix((0, 1.3, 0), (0, 20, 3)))
    I.add("Boulder Top", I.bm_rock((1.5, 0.9, 1.3), 12, points=36, squash_top=0.3), "inc_limestone", 0.95, I.engine_matrix((0.5, 3.15, -0.4), (5, 60, -8)))
    for k in range(4):
        a = math.radians(90 * k + 30 + R.uniform(-20, 20))
        r = 2.5 + R.uniform(-0.2, 0.3)
        s = R.uniform(1.1, 1.5)
        I.add("Side", I.bm_rock((s, s * 0.85, s * 0.9), 13 + k, points=40, squash_top=0.2), "inc_stone_grey" if k % 2 else "inc_limestone",
              R.uniform(0.86, 1.1), I.engine_matrix((math.cos(a) * r, s * 0.55, math.sin(a) * r), (R.uniform(-10, 10), R.uniform(0, 360), R.uniform(-10, 10))))
    for k in range(5):
        a = k * 2.39996 + 0.6
        r = 3.0 + R.uniform(-0.2, 0.4)
        s = R.uniform(0.3, 0.5)
        I.add("Stone", I.bm_rock((s, s * 0.7, s * 0.85), 20 + k, points=10), "inc_stone_grey", R.uniform(0.86, 1.12),
              I.engine_matrix((math.cos(a) * r, s * 0.35, math.sin(a) * r), (0, R.uniform(0, 360), R.uniform(-15, 15))))
    return I.finish(NAME, views=((1.0, -1.3, 0.6), (-0.9, 1.0, 0.4)))


if __name__ == "__main__":
    build()
