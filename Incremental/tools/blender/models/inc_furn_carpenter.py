"""inc_furn_carpenter: the carpenter's bench of the cellar (furn_carpenter, propuesta-casa-y-dormir.md 4.1): a heavy top of two thick
planks on squared legs with stretchers and a shelf of boards, a wooden screw vice on its left end, a plane, a mallet and a chisel on
top, a planed board in the vice, shavings curling on the floor. 1.8 x 0.7 m, top at 0.88 m. Base at y 0, the worker's side toward +Z."""
import math, pathlib, sys
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[1]))
import importlib, incmodel as I, incfurn as F
importlib.reload(I); importlib.reload(F)

NAME = "inc_furn_carpenter"
W, D, H = 1.8, 0.65, 0.88


def build():
    I.start()
    R = I.rng(313)
    for k in range(2):
        I.plank("Top", "inc_wood", (0, H - 0.04, -D / 4 + D / 2 * k), (W, 0.08, D / 2 - 0.008), (0, R.uniform(-0.4, 0.4), 0), R.uniform(0.95, 1.08), 0.012)
    for sx in (-1, 1):
        for sz in (-1, 1):
            I.plank("Leg", "inc_pine_bark", (sx * (W / 2 - 0.16), (H - 0.08) / 2, sz * (D / 2 - 0.07)), (0.1, H - 0.08, 0.1), (0, 0, 0), R.uniform(0.9, 1.04), 0.01)
        I.plank("Rail", "inc_pine_bark", (sx * (W / 2 - 0.16), 0.16, 0), (0.07, 0.08, D - 0.1), (0, 0, 0), 0.86, 0.008)
    I.plank("Stretcher", "inc_pine_bark", (0, 0.16, 0), (W - 0.36, 0.08, 0.07), (0, 0, 0), 0.86, 0.008)
    for k in range(3):
        I.plank("Shelf", "inc_wood", (0, 0.21, -0.18 + 0.18 * k), (W - 0.4, 0.025, 0.17), (0, R.uniform(-1, 1), 0), R.uniform(0.75, 0.88), 0.0)
    # the vice on the left end: a jaw, the screw and its bar, the board in it
    VX = -W / 2 + 0.2
    I.plank("Vice Jaw", "inc_wood", (VX, H - 0.15, D / 2 + 0.05), (0.32, 0.26, 0.07), (0, 0, 0), 0.82, 0.01)
    I.add("Vice Screw", I.bm_cyl(0.025, 0.025, 0.24, 8, axis="z"), "inc_wood", 0.7, I.engine_matrix((VX, H - 0.15, D / 2 - 0.05)))
    I.add("Vice Bar", I.bm_cyl(0.014, 0.014, 0.34, 6, axis="x"), "inc_pine_bark", 1.0, I.engine_matrix((VX - 0.17, H - 0.15, D / 2 + 0.2)))
    I.plank("Board In Vice", "inc_wood", (VX + 0.2, H + 0.08, D / 2 + 0.03), (0.7, 0.24, 0.025), (0, 0, 0), 1.12, 0.004)
    # the plane, the mallet and a chisel on the top
    I.plank("Plane", "inc_wood", (0.2, H + 0.04, 0.05), (0.3, 0.07, 0.08), (0, 15, 0), 0.72, 0.012)
    I.plank("Plane Blade", "inc_steel", (0.17, H + 0.085, 0.06), (0.03, 0.05, 0.06), (0, 15, -20), 0.54, 0.0)
    I.add("Plane Knob", I.bm_cyl(0.022, 0.018, 0.05, 6), "inc_wood", 0.6, I.engine_matrix((0.3, H + 0.075, 0.03)))
    I.add("Mallet", I.bm_cyl(0.05, 0.05, 0.16, 8, axis="x"), "inc_wood", 0.66, I.engine_matrix((0.55, H + 0.05, -0.15), (0, 30, 0)))
    I.beam("Mallet Shaft", "inc_pine_bark", (0.62, H + 0.03, -0.12), (0.75, H + 0.03, 0.08), 0.03, shade=1.05, bevel=0.0)
    I.plank("Chisel", "inc_steel", (0.62, H + 0.012, 0.18), (0.14, 0.012, 0.02), (0, -20, 0), 0.6, 0.0)
    I.beam("Chisel Grip", "inc_wood", (0.69, H + 0.016, 0.155), (0.8, H + 0.016, 0.12), 0.025, shade=0.8, bevel=0.0)
    # shavings: a few curls on the floor in front
    for k in range(3):
        I.add("Shaving", I.bm_ring(0.035, 0.008, 5, "z", 0.03), "inc_wood", R.uniform(1.15, 1.25),
              I.engine_matrix((VX + 0.15 + R.uniform(-0.25, 0.4), 0.03, D / 2 + R.uniform(0.0, 0.2)), (0, R.uniform(0, 180), 0)))
    return I.finish(NAME)


if __name__ == "__main__":
    build()
