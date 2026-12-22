"""inc_furn_shutters: the bedroom's shutters (furn_shutters, propuesta-casa-y-dormir.md 4.1): a pair of blue board shutters (inc_shutter)
standing open either side of the bedroom window, each three vertical boards on a Z of battens, on dark iron hinges, round a frame of
pine with a limestone sill. A wall piece: it stands on the floor against the house's front wall, its back (the wall face) at z -0.08, outside
(yaw 0) or inside (yaw 180, the leaves open into the room: wt-inc-house's spot, local (-3.9, 2.6); with the back at -0.08 the spot's z
is best 2.67 against the inner face 2.75); the window it frames is the house walls' bedroom window, 0.9 x 1.0 m with its sill at 1.1 m. 1.9 x 0.16 m, 2.25 m high."""
import math, pathlib, sys
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[1]))
import importlib, incmodel as I, incfurn as F
importlib.reload(I); importlib.reload(F)

NAME = "inc_furn_shutters"
WW, WH, SILL = 0.9, 1.0, 1.1     # the window (inc_house_walls_*: BEDROOM_WINDOW)
BACK = -0.08


def leaf(R, side):
    """One shutter leaf, hinged at the window's edge on `side`, swung out to 155 degrees (almost against the wall)."""
    hinge_x = side * (WW / 2 + 0.06)
    open_deg = 155
    M = I.engine_matrix((hinge_x, 0, BACK + 0.05), (0, side * open_deg, 0))
    lw = WW / 2
    for k in range(3):
        x = -side * (lw / 3 * (k + 0.5))
        I.add("Leaf", I.bm_box(lw / 3 - 0.008, WH, 0.03, 0.006), "inc_shutter", R.uniform(0.88, 1.0), M @ I.engine_matrix((x, SILL + WH / 2, 0)))
    for y in (SILL + 0.18, SILL + WH - 0.18):
        I.add("Batten", I.bm_box(lw - 0.04, 0.08, 0.025, 0.0), "inc_shutter", 0.76, M @ I.engine_matrix((-side * lw / 2, y, -0.025)))
    dx, dy = lw - 0.1, WH - 0.44
    ang = math.degrees(math.atan2(dy, dx))
    I.add("Brace", I.bm_box(math.hypot(dx, dy), 0.07, 0.022, 0.005), "inc_shutter", 0.72, M @ I.engine_matrix((-side * lw / 2, SILL + WH / 2, -0.025), (0, 0, side * ang)))
    for y in (SILL + 0.18, SILL + WH - 0.18):
        I.plank("Hinge", "inc_steel", (hinge_x, y, BACK + 0.04), (0.05, 0.04, 0.04), (0, 0, 0), 0.54, 0.0)


def build():
    I.start()
    R = I.rng(304)
    # the frame round the window: two jambs, a lintel and the sill
    for sx in (-1, 1):
        I.plank("Jamb", "inc_wood", (sx * (WW / 2 + 0.035), SILL + WH / 2, BACK + 0.03), (0.07, WH + 0.1, 0.06), (0, 0, 0), R.uniform(0.82, 0.92), 0.008)
    I.plank("Lintel", "inc_wood", (0, SILL + WH + 0.06, BACK + 0.035), (WW + 0.26, 0.1, 0.07), (0, 0, 0), 0.8, 0.01)
    I.plank("Sill", "inc_limestone", (0, SILL - 0.04, BACK + 0.06), (WW + 0.3, 0.08, 0.12), (0, 0, 0), 0.95, 0.012)
    for side in (-1, 1): leaf(R, side)
    # a pot of geranium-red bougainvillea on the sill (the house's one accent)
    I.add("Pot", F.lathe([(0.07, 0), (0.09, 0.12), (0.1, 0.14)], 8), "inc_terracotta", 1.0, I.engine_matrix((0.22, SILL, BACK + 0.08)))
    for k in range(3):
        I.add("Flowers", I.bm_lump((0.08, 0.06, 0.07), 304 + k, 1, 0.2), "inc_bougainvillea", R.uniform(0.9, 1.0),
              I.engine_matrix((0.22 + R.uniform(-0.05, 0.05), SILL + 0.19 + 0.03 * k, BACK + 0.08 + R.uniform(-0.03, 0.03))))
    return I.finish(NAME)


if __name__ == "__main__":
    build()
