"""inc_furn_chest: the arcon of the bedroom (furn_chest, propuesta-casa-y-dormir.md 4.1): a pine chest of horizontal boards on a plinth
of two runners, a lid of three planks a hair domed, two dark iron bands over it and down the front, an iron hasp and a ring handle on
each end. 1.0 x 0.55 m, 0.62 m high. Base at y 0, its front (the hasp) toward +Z."""
import math, pathlib, sys
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[1]))
import importlib, incmodel as I, incfurn as F
importlib.reload(I); importlib.reload(F)

NAME = "inc_furn_chest"
W, D, H = 1.0, 0.55, 0.5


def build():
    I.start()
    R = I.rng(303)
    for sx in (-1, 1):
        I.plank("Runner", "inc_pine_bark", (sx * 0.38, 0.03, 0), (0.1, 0.06, D), (0, 0, 0), 0.9, 0.008)
    # the body: three courses of boards on the front and back, the ends solid
    for k in range(3):
        y = 0.06 + H / 3 * (k + 0.5)
        for sz in (-1, 1):
            I.plank("Board", "inc_wood", (0, y, sz * (D / 2 - 0.015)), (W, H / 3 - 0.008, 0.03), (0, 0, R.uniform(-0.4, 0.4)), R.uniform(0.86, 1.04), 0.006)
    for sx in (-1, 1):
        I.plank("End", "inc_wood", (sx * (W / 2 - 0.015), 0.06 + H / 2, 0), (0.03, H, D - 0.05), (0, 0, 0), 0.8, 0.006)
    I.plank("Floor", "inc_wood", (0, 0.07, 0), (W - 0.04, 0.02, D - 0.04), (0, 0, 0), 0.7, 0.0)
    # the lid: three planks along x, the middle one higher
    for k, (z, dy) in enumerate(((-0.17, 0.0), (0.0, 0.025), (0.17, 0.0))):
        I.plank("Lid", "inc_wood", (0, 0.06 + H + 0.03 + dy, z), (W + 0.04, 0.05, 0.19), (z * 30, 0, 0), R.uniform(0.95, 1.08), 0.01)
    # the iron: two bands over the lid and down the front and back, the hasp, the end rings
    for x in (-0.3, 0.3):
        for z, rot in ((-0.12, -5), (0.0, 0), (0.12, 5)):
            I.plank("Band", "inc_steel", (x, 0.06 + H + 0.065 + (0.02 if z == 0 else 0.0), z), (0.05, 0.012, 0.13), (rot * 2, 0, 0), 0.54, 0.0)
        for sz in (-1, 1):
            I.plank("Band", "inc_steel", (x, 0.06 + H / 2 + 0.02, sz * (D / 2 + 0.003)), (0.05, H + 0.02, 0.012), (0, 0, 0), 0.54, 0.0)
    I.plank("Hasp", "inc_steel", (0, 0.06 + H - 0.05, D / 2 + 0.012), (0.07, 0.14, 0.015), (0, 0, 0), 0.48, 0.003)
    for sx in (-1, 1):
        I.add("Handle", I.bm_ring(0.045, 0.012, 8, "x", 0.012), "inc_steel", 0.48, I.engine_matrix((sx * (W / 2 + 0.012), 0.42, 0)))
    return I.finish(NAME)


if __name__ == "__main__":
    build()
