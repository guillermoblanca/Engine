"""inc_chute_hopper: the log chute's mouth of the reference: a slanted trough of boards with flared sides, its high end (+z) on a log
trestle at the shelf and its low end on two short legs, open toward the cove (-z), a sign board on a post. Replaces the primitive one for
one: the trough centred at (0, 0.75, -0.2), 2 m long, tilted 12 degrees (high at +z), 2.0 x 1.6 m, 1.4 m high."""
import math, pathlib, sys
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[1]))
import importlib, incmodel as I
importlib.reload(I)

NAME = "inc_chute_hopper"


def build():
    I.start()
    R = I.rng(97)
    tm = I.engine_matrix((0, 0.75, -0.2), (-12, 0, 0))

    def tp(name, mid, pos, size, rot=(0, 0, 0), shade=1.0):
        bm = I.bm_box(*size, 0.007)
        I.add(name, bm, mid, shade, tm @ I.engine_matrix(pos, rot))
    for k in range(4):
        tp("Trough", "inc_wood", (-0.32 + 0.213 * k, 0.0, 0), (0.205, 0.06, 2.0), shade=R.uniform(0.85, 1.1))
    for sx in (-1, 1):
        for k in range(3):
            tp("Side", "inc_wood", (sx * 0.44, 0.1 + 0.15 * k, 0), (0.045, 0.145, 2.0), shade=R.uniform(0.85, 1.1))
    # the closed high end: where the logs are tipped in
    for k in range(3):
        tp("End", "inc_wood", (0, 0.1 + 0.15 * k, 0.99), (0.86, 0.145, 0.045), shade=R.uniform(0.8, 0.95))
    for z in (-0.9, 0.0, 0.9):
        tp("Rib", "inc_pine_bark", (0, -0.06, z), (1.04, 0.07, 0.09), shade=0.9)
        for sx in (-1, 1):
            tp("Rib", "inc_pine_bark", (sx * 0.5, 0.2, z), (0.07, 0.5, 0.09), shade=0.9)
    # the high trestle: two log legs splayed and a cap beam under the trough's high end
    hy = 0.75 + math.sin(math.radians(12)) * 0.8 - 0.07
    for sx in (-1, 1):
        I.add("Trestle", I.bm_tube([(sx * 0.62, -0.08, 0.6), (sx * 0.56, hy * 0.5, 0.6), (sx * 0.5, hy, 0.6)], (0.08, 0.07, 0.065), sides=6, seed=97 + sx), "inc_pine_bark", 0.95)
    I.beam("Trestle Cap", "inc_pine_bark", (-0.65, hy, 0.6), (0.65, hy, 0.6), 0.12, 0.1, shade=0.85)
    I.beam("Trestle Brace", "inc_pine_bark", (-0.58, 0.25, 0.6), (0.56, hy - 0.1, 0.6), 0.06, shade=0.9)
    # the low legs
    ly = 0.75 - math.sin(math.radians(12)) * 0.7 - 0.07
    for sx in (-1, 1):
        I.add("Leg", I.bm_tube([(sx * 0.45, -0.08, -0.9), (sx * 0.45, ly, -0.9)], (0.06, 0.055), sides=6, seed=100 + sx), "inc_pine_bark", 0.9)
    I.beam("Leg Cap", "inc_pine_bark", (-0.55, ly, -0.9), (0.55, ly, -0.9), 0.09, 0.08, shade=0.85)
    # the sign
    I.add("Sign Post", I.bm_tube([(0.85, -0.05, 0.75), (0.85, 1.4, 0.75)], (0.04, 0.035), sides=6, seed=99), "inc_pine_bark", 1.0)
    I.plank("Sign", "inc_wood", (0.85, 1.28, 0.79), (0.38, 0.22, 0.03), (0, 0, R.uniform(-4, 4)), 1.1, 0.01)
    # a log waiting in the trough's high end
    I.log("Log", tuple(tm @ I.Vector((0.05, 0.16, -0.3))), tuple(tm @ I.Vector((0.05, 0.16, 0.9))), 0.13, 98)
    return I.finish(NAME, views=((0.9, -1.2, 0.7), (-1.0, 0.8, 0.5)))


if __name__ == "__main__":
    build()
