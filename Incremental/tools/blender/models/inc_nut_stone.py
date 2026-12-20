"""inc_nut_stone: the cracking stone: a flat limestone slab at knee height with a weathered table top and broken edges, a round flint
hammer stone on it, pine cones and cracked shells around. Replaces the primitive one for one: the slab ~2 x 1.4 m, 0.75 m high with the hammer stone (the
primitive's egg-shaped blob was 2.6 m long)."""
import math, pathlib, sys
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[1]))
import importlib, incmodel as I
importlib.reload(I)

NAME = "inc_nut_stone"


def build():
    I.start()
    R = I.rng(101)
    I.add("Slab", I.bm_rock((1.0, 0.45, 0.72), 101, points=40, squash_top=0.45, cuts=3), "inc_limestone", 0.95, I.engine_matrix((0, 0.3, 0), (0, 10, 2)))
    I.add("Slab Foot", I.bm_rock((0.7, 0.25, 0.55), 102, points=24), "inc_stone_grey", 0.9, I.engine_matrix((-0.15, 0.08, 0.1), (0, 50, 0)))
    I.add("Hammer", I.bm_lump((0.16, 0.12, 0.14), 103, subdiv=2, noise=0.1), "inc_flint", 1.0, I.engine_matrix((0.3, 0.64, 0.1), (0, 30, 10)))
    for k in range(3):
        I.add("Cone", I.bm_lump((0.06, 0.09, 0.06), 104 + k, subdiv=1, noise=0.25), "inc_pine_bark", R.uniform(0.9, 1.1),
              I.engine_matrix((-0.35 + 0.17 * k, 0.6, -0.1 + R.uniform(-0.05, 0.05)), (80, R.uniform(0, 360), 0)))
    for k in range(6):
        a = k * 2.39996
        r = 0.8 + 0.3 * R.random()
        I.add("Shell", I.bm_rock((0.04, 0.02, 0.03), 110 + k, points=8, cuts=0), "inc_pine_bark", R.uniform(0.7, 0.9),
              I.engine_matrix((math.cos(a) * r, 0.01, math.sin(a) * r * 0.7)))
    return I.finish(NAME, views=((0.9, -1.2, 0.8), (-1.0, 0.8, 0.5)))


if __name__ == "__main__":
    build()
