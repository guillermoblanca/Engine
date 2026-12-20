"""inc_sell_box: the sell box by the house: a crate of boards on corner battens and short legs, its board lid ajar on the back hinges, a
post with a round copper sign of a coin (a raised rim and boss), a small pile of coins on the lid. Replaces the primitive one for one:
1.1 x 0.8 m crate, the sign at 1.45 m."""
import math, pathlib, sys
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[1]))
import importlib, incmodel as I
importlib.reload(I)

NAME = "inc_sell_box"


def build():
    I.start()
    R = I.rng(83)
    Y0, H = 0.16, 0.6
    I.plank("Core", "inc_wood", (0, Y0 + H / 2, 0), (1.04, H - 0.02, 0.74), shade=0.5)
    for k in range(3):
        y = Y0 + H / 3 * (k + 0.5)
        I.plank("Board", "inc_wood", (0, y, 0.39), (1.0, H / 3 - 0.03, 0.03), shade=R.uniform(0.86, 1.12))
        I.plank("Board", "inc_wood", (0, y, -0.39), (1.0, H / 3 - 0.03, 0.03), shade=R.uniform(0.86, 1.12))
        for x in (-0.54, 0.54):
            I.plank("Board", "inc_wood", (x, y, 0), (0.03, H / 3 - 0.03, 0.72), shade=R.uniform(0.86, 1.12))
    for x in (-0.52, 0.52):
        for z in (-0.37, 0.37):
            I.plank("Batten", "inc_pine_bark", (x, Y0 + H / 2 - 0.08, z), (0.08, H + 0.16, 0.08), shade=R.uniform(0.85, 1.0))
    # the lid, ajar: hinged at the back edge, raised 18 degrees
    hinge = (0, Y0 + H + 0.02, -0.4)
    for k in range(4):
        z = 0.1 + 0.2 * k
        a = math.radians(18)
        I.plank("Lid", "inc_wood", (R.uniform(-0.01, 0.01), hinge[1] + math.sin(a) * z, hinge[2] + math.cos(a) * z), (1.1, 0.035, 0.19), (-18, 0, 0),
                R.uniform(0.9, 1.12))
    I.plank("Lid Batten", "inc_pine_bark", (0, hinge[1] + math.sin(math.radians(18)) * 0.42 - 0.035, hinge[2] + math.cos(math.radians(18)) * 0.42), (1.12, 0.04, 0.07), (-18, 0, 0), 0.85)
    # coins on the lid's low edge, a slot dark in the front
    for k in range(3):
        I.add("Coins", I.bm_cyl(0.035, 0.035, 0.012 * (3 - k), 8), "inc_copper", 1.0 + 0.04 * k, I.engine_matrix((-0.3 + 0.14 * k, hinge[1] + 0.04 + math.sin(math.radians(18)) * 0.1, -0.4 + math.cos(math.radians(18)) * 0.1)))
    # the sign: a post at the front right with a round copper disc, a raised rim and boss
    I.add("Post", I.bm_tube([(0.65, -0.05, 0.3), (0.66, 0.8, 0.3), (0.65, 1.55, 0.3)], (0.045, 0.04, 0.038), sides=6, seed=83), "inc_pine_bark", 0.95)
    sm = I.engine_matrix((0.65, 1.42, 0.35), (90, 0, 0))
    I.add("Sign", I.bm_cyl(0.15, 0.15, 0.025, 14), "inc_copper", 1.0, sm)
    I.add("Sign Rim", I.bm_ring(0.135, 0.02, 14, width=0.04), "inc_copper", 0.85, sm @ I.Matrix.Translation((0, 0.02, 0)))
    I.add("Sign Boss", I.bm_cyl(0.06, 0.05, 0.03, 10), "inc_copper", 1.12, sm @ I.Matrix.Translation((0, 0.025, 0)))
    return I.finish(NAME, views=((0.9, -1.3, 0.6), (-1.0, 0.8, 0.5)))


if __name__ == "__main__":
    build()
