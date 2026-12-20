"""inc_cypress: the Mediterranean cypress that marks the important places: a short trunk and a tall narrow spindle of faceted lumps of
inc_cypress, widest a third of the way up, tapering to a pointed tip, darker low and lighter on the sunny top. Replaces the primitive
one for one: 1.3 m across, 6.1 m high."""
import math, pathlib, sys
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[1]))
import importlib, incmodel as I
importlib.reload(I)

NAME = "inc_cypress"


def build():
    I.start()
    R = I.rng(41)
    I.add("Trunk", I.bm_tube([(0, -0.1, 0), (0.02, 0.5, 0.0), (0.0, 1.2, 0.01)], (0.13, 0.1, 0.08), sides=6, seed=41), "inc_pine_bark", 1.0)
    # the spindle: rings of lumps up the axis; radius by height (a long ogive)
    H0, H1 = 0.55, 5.6
    rings = 11
    for i in range(rings):
        t = i / (rings - 1)
        y = H0 + (H1 - H0) * t
        rad = 0.62 * (math.sin(math.pi * min(1.0, 0.18 + t * 0.95)) ** 0.7) * (1.0 - 0.55 * t) + 0.08
        per = 3 if t < 0.8 else 2
        for k in range(per):
            a = 2 * math.pi * (k + 0.5 * (i % 2) + R.uniform(-0.15, 0.15)) / per
            off = rad * 0.42
            p = (math.cos(a) * off, y, math.sin(a) * off)
            I.add("Body", I.bm_lump((rad * 0.75, 0.55 + 0.1 * (1 - t), rad * 0.72), 50 + i * 3 + k, subdiv=1 if t > 0.6 else 2, noise=0.18),
                  "inc_cypress", 0.86 + 0.26 * t + R.uniform(-0.04, 0.04), I.engine_matrix(p, (0, R.uniform(0, 360), 0)))
    I.add("Tip", I.bm_lump((0.12, 0.5, 0.12), 99, subdiv=1, noise=0.1), "inc_cypress", 1.12, I.engine_matrix((0.02, 5.6, 0.0)))
    return I.finish(NAME, views=((1.0, -1.3, 0.35), (-0.9, 1.0, 0.1)))


if __name__ == "__main__":
    build()
