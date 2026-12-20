"""inc_planer: the planing bench of the reference's mill: a long thick top of two planks on four squared legs with stretchers, a stop
block at its left end, a plank half planed on it (pale where the plane has passed), a wooden plane with its iron, and curls of shavings
on the top and the ground. Replaces the primitive inc_planer one for one: 2.4 x 0.75 m top at 0.88 m."""
import math, pathlib, sys
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[1]))
import importlib, incmodel as I
importlib.reload(I)

NAME = "inc_planer"


def curl(p, r, seed, shade=1.0):
    """A shaving: a short curled ribbon (a ring section)."""
    I.add("Shaving", I.bm_ring(r, 0.012, 7, width=0.04, axis="x"), "inc_sand", shade, I.engine_matrix(p, (I.rng(seed).uniform(0, 60), I.rng(seed + 1).uniform(0, 360), 0)))


def build():
    I.start()
    R = I.rng(73)
    TOP = 0.88
    for z in (-0.19, 0.19):
        I.plank("Top", "inc_wood", (0, TOP - 0.06, z), (2.4, 0.12, 0.37), (0, R.uniform(-0.5, 0.5), 0), R.uniform(0.85, 1.0), 0.012)
    for x in (-1.0, 1.0):
        for z in (-0.28, 0.28):
            I.beam("Leg", "inc_pine_bark", (x, 0.0, z), (x, TOP - 0.12, z), 0.12, shade=R.uniform(0.88, 1.05))
        I.beam("Stretcher", "inc_pine_bark", (x, 0.2, -0.32), (x, 0.2, 0.32), 0.07, 0.09, shade=0.85)
    I.beam("Stretcher", "inc_pine_bark", (-1.05, 0.2, 0), (1.05, 0.2, 0), 0.08, 0.09, shade=0.85)
    I.plank("Stop", "inc_pine_bark", (-1.1, TOP + 0.05, 0), (0.1, 0.12, 0.55), shade=0.8)
    # the plank: the planed part pale (sand), the rest still rough (wood)
    I.plank("Plank", "inc_sand", (-0.35, TOP + 0.025, 0.05), (1.0, 0.05, 0.28), (0, 1, 0), 0.95)
    I.plank("Plank Rough", "inc_wood", (0.5, TOP + 0.025, 0.04), (0.72, 0.05, 0.28), (0, 1, 0), 1.0)
    # the plane: a block with a raised tote, the iron through it
    I.plank("Plane", "inc_pine_bark", (0.15, TOP + 0.1, 0.05), (0.3, 0.08, 0.09), (0, 1, 0), 1.0, 0.012)
    I.plank("Plane Tote", "inc_pine_bark", (0.06, TOP + 0.17, 0.05), (0.06, 0.07, 0.04), (0, 1, 15), 0.9)
    I.plank("Blade", "inc_iron", (0.2, TOP + 0.16, 0.05), (0.025, 0.09, 0.07), (0, 1, -25), 1.0, 0.0)
    for k in range(4):
        curl((-0.05 + 0.12 * k, TOP + 0.08, 0.1 + R.uniform(-0.05, 0.05)), 0.035, 80 + k, R.uniform(0.95, 1.1))
    for k in range(9):
        a = k * 2.39996
        r = 0.25 + 0.5 * math.sqrt((k + 0.5) / 9)
        curl((0.3 + math.cos(a) * r, 0.03, 0.45 + math.sin(a) * r * 0.5), 0.04, 90 + k, R.uniform(0.9, 1.1))
    return I.finish(NAME, views=((0.9, -1.2, 0.7), (-1.0, 0.8, 0.5)))


if __name__ == "__main__":
    build()
