"""inc_workbench: the workbench of the reference: a top of three thick planks on two splayed trestle frames with stretchers, a shelf of
boards below with sawn planks on it, a frame saw's blade and a mallet resting on the top and the log coming in on its left end.
Replaces the primitive inc_workbench one for one: top 1.8 x 0.8 m at 0.95 m, the log on the left (-x), the planks out on the right."""
import math, pathlib, sys
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[1]))
import importlib, incmodel as I
importlib.reload(I)

NAME = "inc_workbench"


def build():
    I.start()
    R = I.rng(67)
    TOP = 0.95
    for k in range(3):
        z = -0.27 + 0.27 * k
        I.plank("Top", "inc_wood", (R.uniform(-0.02, 0.02), TOP - 0.04, z), (1.8 + R.uniform(-0.04, 0.04), 0.08, 0.255), (0, R.uniform(-0.8, 0.8), 0), R.uniform(0.9, 1.1), 0.01)
    for x in (-0.72, 0.72):
        for z in (-0.3, 0.3):
            I.beam("Leg", "inc_pine_bark", (x * 1.06, 0.0, z * 1.15), (x, TOP - 0.08, z), 0.09, shade=R.uniform(0.88, 1.05))
        I.beam("Rail", "inc_pine_bark", (x, TOP - 0.13, -0.36), (x, TOP - 0.13, 0.36), 0.08, 0.1, shade=0.9)
        I.beam("Rail", "inc_pine_bark", (x * 1.04, 0.22, -0.38), (x * 1.04, 0.22, 0.38), 0.07, 0.08, shade=0.85)
    I.beam("Stretcher", "inc_pine_bark", (-0.76, 0.22, 0), (0.76, 0.22, 0), 0.07, 0.08, shade=0.85)
    for k in range(4):
        I.plank("Shelf", "inc_wood", (0, 0.28, -0.27 + 0.18 * k), (1.5, 0.03, 0.16), (0, R.uniform(-1, 1), 0), R.uniform(0.75, 0.9))
    # the planks out, on the right of the shelf
    for k in range(3):
        I.plank("Plank Out", "inc_wood", (0.45 + R.uniform(-0.03, 0.03), 0.31 + 0.035 * k, R.uniform(-0.03, 0.03)), (0.6, 0.03, 0.2), (0, R.uniform(-5, 5), 0), R.uniform(1.0, 1.15))
    # the log in, on the left end of the top
    I.log("Log In", (-1.3, TOP + 0.12, 0.05), (-0.45, TOP + 0.12, 0.05), 0.12, 68)
    # the saw: a frame saw lying flat, its blade toward the front
    I.plank("Saw Blade", "inc_iron", (0.15, TOP + 0.006, 0.2), (0.6, 0.006, 0.07), (0, 12, 0), 1.0, 0.0)
    for dx in (-0.3, 0.3):
        I.plank("Saw Frame", "inc_wood", (0.15 + dx * math.cos(math.radians(12)), TOP + 0.02, 0.2 - dx * math.sin(math.radians(12)) - 0.12), (0.035, 0.03, 0.3), (0, 12, 0), 0.8)
    I.plank("Saw Frame", "inc_wood", (0.15 - 0.06, TOP + 0.02, 0.2 - 0.27), (0.62, 0.03, 0.035), (0, 12, 0), 0.8)
    # the mallet
    I.add("Mallet", I.bm_cyl(0.055, 0.055, 0.2, 8, axis="x"), "inc_wood", 0.75, I.engine_matrix((0.2, TOP + 0.055, -0.22), (0, 25, 0)))
    I.beam("Mallet Shaft", "inc_pine_bark", (0.3, TOP + 0.03, -0.2), (0.45, TOP + 0.03, 0.05), 0.03, shade=1.1)
    return I.finish(NAME, views=((0.9, -1.2, 0.7), (-1.0, 0.8, 0.5)))


if __name__ == "__main__":
    build()
