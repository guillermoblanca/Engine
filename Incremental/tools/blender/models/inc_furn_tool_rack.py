"""inc_furn_tool_rack: the cellar's tool rack (furn_tool_rack, propuesta-casa-y-dormir.md 4.1): a back of three pine boards between two
posts on splayed feet, a rail of pegs, and the player's tools hanging on it, head up (inctools: the felling axe, the pick and
the hand saw), a shelf on top with a whetstone. A wall piece: its back at z -0.15 (ZB - 0.09). 1.4 x 0.3 m, 1.85 m high. Base at y 0."""
import math, pathlib, sys
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[1]))
import importlib, incmodel as I, incfurn as F, inctools as T
importlib.reload(I); importlib.reload(F); importlib.reload(T)

NAME = "inc_furn_tool_rack"
W, H = 1.4, 1.85
ZB = -0.06


def build():
    I.start()
    R = I.rng(315)
    for sx in (-1, 1):
        I.plank("Post", "inc_pine_bark", (sx * (W / 2 - 0.04), H / 2, ZB), (0.08, H, 0.06), (0, 0, 0), R.uniform(0.9, 1.02), 0.0)
        I.plank("Foot", "inc_pine_bark", (sx * (W / 2 - 0.04), 0.04, ZB + 0.06), (0.08, 0.08, 0.3), (0, 0, 0), 0.85, 0.0)
    for k in range(3):
        I.plank("Back", "inc_wood", (0, 0.55 + 0.36 * k, ZB - 0.005), (W - 0.12, 0.34, 0.025), (0, 0, R.uniform(-0.4, 0.4)), R.uniform(0.8, 0.96), 0.0)
    I.plank("Rail", "inc_wood", (0, 1.52, ZB + 0.035), (W - 0.1, 0.08, 0.04), (0, 0, 0), 0.74, 0.0)
    I.plank("Shelf", "inc_wood", (0, H - 0.05, ZB + 0.06), (W, 0.03, 0.18), (0, 0, 0), 0.9, 0.0)
    I.plank("Whetstone", "inc_stone_grey", (0.4, H - 0.015, ZB + 0.07), (0.2, 0.04, 0.06), (0, 10, 0), 1.0, 0.0)
    for x in (-0.48, -0.08, 0.4):
        I.add("Peg", I.bm_cyl(0.012, 0.012, 0.08, 5, axis="z"), "inc_pine_bark", 0.8, I.engine_matrix((x, 1.48, ZB + 0.05)))
    # the tools, each hanging from its peg head up, its flat faces toward the front
    up, side = (0, 1, 0), (1, 0, 0)
    T.axe(T.frame((-0.48, 0.72, ZB + 0.08), up, side), 1.0, length=0.8)
    T.pick(T.frame((-0.08, 0.66, ZB + 0.1), up, side), 0.9)
    T.hand_saw(T.frame((0.4, 1.55, ZB + 0.06), (0, -1, 0), (1, 0, 0)), 0.9)
    return I.finish(NAME)


if __name__ == "__main__":
    build()
