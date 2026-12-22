"""inc_furn_hearth_fire: the fire in the fogon's firebox (furn_hearth's moving part: it flickers): three tongues of flame round a heap of
embers and two charred sticks, built on its base (the element puts it on the hearth's slab, inc_furn_hearth FIRE_AT)."""
import math, pathlib, sys
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[1]))
import importlib, incmodel as I, incfurn as F
importlib.reload(I); importlib.reload(F)

NAME = "inc_furn_hearth_fire"


def build():
    I.start()
    R = I.rng(307)
    for k in range(5):
        a = 2 * math.pi * k / 5
        I.add("Ember", I.bm_rock((0.06, 0.035, 0.05), 307 + k, 14), "inc_ember", R.uniform(0.9, 1.0), I.engine_matrix((0.12 * math.cos(a), 0.02, 0.09 * math.sin(a))))
    for x in (-0.06, 0.06):
        I.beam("Stick", "inc_ember", (x - 0.15, 0.04, -0.06), (x + 0.15, 0.06, 0.06), 0.04, shade=0.4, bevel=0.0)
    for (x, z, h, r) in ((0.0, 0.0, 0.3, 0.09), (-0.08, 0.04, 0.2, 0.06), (0.09, -0.02, 0.22, 0.065)):
        I.add("Flame", I.bm_cyl(r, 0.0, h, 6), "inc_fire", 1.0, I.engine_matrix((x, 0.03, z), (R.uniform(-6, 6), R.uniform(0, 60), R.uniform(-6, 6))))
    return I.finish(NAME)


if __name__ == "__main__":
    build()
