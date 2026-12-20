"""inc_pine_sprout: a planted pine seed, 0.5 m: a thin stem and three small tufts of needles. Replaces the primitive one for one."""
import math, pathlib, sys
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[1]))
import importlib, incmodel as I
importlib.reload(I)

NAME = "inc_pine_sprout"


def build():
    I.start()
    R = I.rng(91)
    I.add("Stem", I.bm_tube([(0, -0.03, 0), (0.02, 0.2, 0.01), (0.01, 0.42, 0)], (0.025, 0.018, 0.012), sides=5, seed=91), "inc_pine_bark", 1.0)
    for k, (p, r) in enumerate((((0.0, 0.44, 0.0), 0.16), ((0.09, 0.32, 0.04), 0.1), ((-0.08, 0.26, -0.05), 0.09))):
        I.add("Tuft", I.bm_lump((r, r * 0.65, r), 91 + k, subdiv=1, noise=0.2, flat_under=0.6), "inc_pine_crown", R.uniform(0.92, 1.1),
              I.engine_matrix(p, (0, R.uniform(0, 360), 0)))
    # a few needles' worth of litter round the foot
    I.add("Mound", I.bm_lump((0.18, 0.04, 0.16), 97, subdiv=1, noise=0.2), "inc_earth", 0.9, I.engine_matrix((0, 0.0, 0)))
    return I.finish(NAME)


if __name__ == "__main__":
    build()
