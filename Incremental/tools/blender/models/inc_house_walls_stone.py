"""inc_house_walls_stone: the house's whitewashed stone walls of F2 (also F3-F5; isla_v3.py inc_house_walls_stone), replacing the primitive
version one for one: the same five wall boxes (8 x 6.5 m body at x = HB, 0.5 m thick, 2.8 m high; colliders.json house_f2 copies them)
and the same doorway (x HB+0.1 .. HB+1.9 under a limestone lintel). On them, the cortijo's dressing:
 - the lime is not one flat white: patches of older and newer whitewash in three tones, rain streaks under the eaves, a few places where
   the lime has flaked off and the stones show;
 - a zocalo of limestone blocks in two courses round the foot (its lower course runs 0.3 m under the ground);
 - dressed corner stones (quoins) long and short up the four corners, and a limestone surround to the doorway (jambs, lintel, threshold);
 - two windows on the front with limestone sills: the kitchen's (x HB-1.15) behind closed blue shutters, the bedroom's (x HB-2.4)
   bare, for furn_shutters (centre x HB-2.4 = local -3.9; 0.9 x 1.0 m, sill at 1.1 m: inc_furn_shutters WW, WH, SILL);
 - the double blue door standing open inward (colliders.json: the door panel is open), each leaf folded against the wall;
 - inside, warm whitewash over an almagre (red ochre) zocalo 0.75 m high;
 - the gable triangles under the roof (the primitive roof left them open);
 - a floor of terracotta tiles inside (x HB-3.5 .. HB+3.5, z -2.75 .. 2.75; its top at 3 cm, a slab under it down to -0.3 m).
Six materials at most for the element house_f3 (walls, roof, chimney, smoke, annex): lime, limestone, shutter, terracotta, wood, pine_bark (the windows' dark recess is pine_bark)."""
import math, pathlib, sys
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[1]))
import importlib, incmodel as I, inchouse as H
importlib.reload(I); importlib.reload(H)

NAME = "inc_house_walls_stone"
HB, HZ = H.HB, H.HZ
WALL_H = 2.8
DOOR = (HB + 0.1, HB + 1.9)          # the doorway (colliders.json house_f2: x -1.4 .. 0.4 local)
DOOR_H = 2.1
BED_WIN = HB - 2.4                   # the bedroom window (furn_shutters; wt-inc-house's spot at local x -3.9)
KIT_WIN = HB - 1.15                  # the kitchen window, shuttered (west of the door leaf folded against the wall)
WIN_W, WIN_H, SILL = 0.9, 1.0, 1.1
ZOC = 0.5                            # the zocalo's top


def cores():
    """The wall boxes, exactly the primitives'."""
    for name, pos, size in (("Back", (HB, 1.4, -3.0), (8.0, 2.8, 0.5)), ("Left", (HB - 3.75, 1.4, 0.0), (0.5, 2.8, 6.5)),
                            ("Right", (HB + 3.75, 1.4, 0.0), (0.5, 2.8, 6.5)), ("Front", (HB - 1.95, 1.4, 3.0), (4.1, 2.8, 0.5)),
                            ("Front Right", (HB + 2.95, 1.4, 3.0), (2.1, 2.8, 0.5))):
        I.plank(name, "inc_lime", pos, size, (0, 0, 0), 1.0, 0.0)


def whitewash(R):
    """Patches of whitewash in other tones, rain streaks from the eaves, flaked spots showing the stones, on every outer face."""
    # the patches may run behind the windows (their recess and frame stand prouder); not across the doorway, where there is no wall
    holes = {"front": [(DOOR[0] - 0.3, DOOR[1] + 0.3, 0.0, WALL_H)]}
    for face, (axis, fixed, n, (u0, u1)) in H.FACES.items():
        span = u1 - u0
        gaps = holes.get(face, [])
        def free(cu, cy, w, h):
            return not any(a - w / 2 < cu < b + w / 2 and c - h / 2 < cy < d + h / 2 for a, b, c, d in gaps)
        # broad patches of an older, greyer lime and of a creamy old coat (limestone's warm tone; the sun clips the lime's own shades)
        for k in range(int(span * (2.6 if face == "front" else 1.3))):   # (the front loses half to its doorway)
            w, h = R.uniform(0.5, 1.6), R.uniform(0.35, 1.1)
            cu, cy = R.uniform(u0 + 0.5 + w / 2, u1 - 0.5 - w / 2), R.uniform(ZOC + h / 2 + 0.05, WALL_H - h / 2 - 0.05)
            if free(cu, cy, w, h):
                mid, shade = R.choice((("inc_lime", 0.68), ("inc_lime", 0.76), ("inc_lime", 0.76), ("inc_lime", 0.84), ("inc_limestone", 1.0)))
                H.on_face(face, cu, cy, R.uniform(0.003, 0.0045), w, h, mid, shade, name="Lime Patch")
        # rain streaks under the eaves (the front and back faces carry the eaves)
        if face in ("front", "back"):
            for k in range(int(span * 0.9)):
                w, h = R.uniform(0.08, 0.2), R.uniform(0.4, 1.0)
                cu = R.uniform(u0 + 0.6, u1 - 0.6)
                if free(cu, WALL_H - h / 2, w, h):
                    H.on_face(face, cu, WALL_H - h / 2 - 0.02, 0.009, w, h, "inc_lime", 0.68, name="Streak")
        # flaked spots: a few stones showing through the lime
        for k in range(2):
            cu, cy = R.uniform(u0 + 0.9, u1 - 0.9), R.uniform(ZOC + 0.4, WALL_H - 0.5)
            if not free(cu, cy, 0.8, 0.6): continue
            H.on_face(face, cu, cy, 0.006, R.uniform(0.45, 0.7), R.uniform(0.3, 0.45), "inc_lime", 0.76, name="Flake")
            for j in range(3):
                H.on_face(face, cu + R.uniform(-0.18, 0.18), cy + R.uniform(-0.1, 0.1), 0.014, R.uniform(0.16, 0.26), R.uniform(0.1, 0.15),
                          "inc_limestone", R.uniform(0.84, 1.0), 0.012, name="Flake Stone")


def zocalo(R):
    for face, (axis, fixed, n, (u0, u1)) in H.FACES.items():
        gaps = [(DOOR[0], DOOR[1], -1.0, 3.0)] if face == "front" else []
        H.courses(face, u0, u1, -0.3, ZOC, 0.4, R, "inc_limestone", (0.76, 0.92), proud=(0.02, 0.035), gaps=gaps, bevel=0.018, name="Zocalo")


def doorway(R):
    # the limestone lintel over the whole doorway (the primitive's was 1.3 m over a 1.8 m gap), the jambs' reveals, the threshold
    I.plank("Lintel", "inc_limestone", ((DOOR[0] + DOOR[1]) / 2, (DOOR_H + WALL_H) / 2, 3.0), (DOOR[1] - DOOR[0] + 0.3, WALL_H - DOOR_H, 0.56), (0, 0, 0), 0.9, 0.02)
    for x in DOOR:
        I.plank("Jamb", "inc_limestone", (x, DOOR_H / 2, 3.0), (0.04, DOOR_H, 0.52), (0, 0, 0), R.uniform(0.86, 0.96), 0.0)
        for k in range(6):
            s = 1 if x == DOOR[0] else -1
            H.on_face("front", x - s * 0.13, 0.2 + 0.32 * k + 0.16, 0.03, 0.26 + 0.12 * (k % 2), 0.29, "inc_limestone", R.uniform(0.84, 1.0), 0.02, name="Jamb Stone")
    I.plank("Threshold", "inc_limestone", ((DOOR[0] + DOOR[1]) / 2, 0.02, 3.05), (DOOR[1] - DOOR[0], 0.05, 0.62), (0, 0, 0), 0.84, 0.01)
    # the double door, open inward, each leaf hinged at its jamb (on the inner side of the wall) and folded flat against the front wall's
    # inside, so that nothing stands between the door and the bed (wt-inc-house: incremental_walk walks it)
    w = (DOOR[1] - DOOR[0]) / 2 - 0.04
    H.board_leaf("Door", "inc_shutter", (DOOR[0] + 0.03, 2.71), w, DOOR_H - 0.08, 0.03, 175, R, boards=3, toward=1)
    H.board_leaf("Door", "inc_shutter", (DOOR[1] - 0.03, 2.71), w, DOOR_H - 0.08, 0.03, 175, R, boards=3, toward=-1)


def windows(R):
    H.window("front", BED_WIN, SILL, WIN_W, WIN_H, R)
    H.window("front", KIT_WIN, SILL, WIN_W, WIN_H, R)
    # the kitchen's shutters, closed: two leaves of boards on the face
    for s in (-1, 1):
        for k in range(3):
            H.on_face("front", KIT_WIN + s * (0.075 + 0.15 * k), SILL + WIN_H / 2, 0.035, 0.142, WIN_H, "inc_shutter", R.uniform(0.88, 1.0), 0.004, name="Shutter")
        for y in (SILL + 0.2, SILL + WIN_H - 0.2):
            H.on_face("front", KIT_WIN + s * 0.23, y, 0.05, 0.4, 0.08, "inc_shutter", 0.76, 0.0, name="Shutter Batten")


def floor(R):
    I.plank("Floor Slab", "inc_terracotta", (HB, -0.14, 0.0), (7.0, 0.32, 5.5), (0, 0, 0), 0.68, 0.0)
    n_x, n_z = 14, 11
    tw, td = 7.0 / n_x, 5.5 / n_z
    for i in range(n_x):
        for j in range(n_z):
            I.plank("Tile", "inc_terracotta", (HB - 3.5 + tw * (i + 0.5), 0.02, -2.75 + td * (j + 0.5)), (tw - 0.025, 0.02, td - 0.025), (0, 0, 0),
                    R.choice((0.84, 0.92, 0.92, 1.0)), 0.0)


def gables():
    """The two gable triangles under the roof (inc_house_roof_tiles: slopes of 24 degrees, the deck's underside ~4.2 m at the ridge), 0.38 m
    thick so that F5's upper walls (0.4 m, from 2.8 m) hide them."""
    for x in (HB - 3.75, HB + 3.75):
        H.gable("Gable", x, WALL_H - 0.02, 4.18, 0.38, "inc_lime", 0.92)


def build():
    I.start()
    R = I.rng(401)
    cores()
    gables()
    H.inner_room(WALL_H, gaps=[("front", DOOR[0], DOOR[1])])
    zocalo(R)
    H.quoins(R, ZOC, WALL_H)
    whitewash(R)
    doorway(R)
    windows(R)
    floor(R)
    return I.finish(NAME, views=((0.6, -1.3, 0.6), (-1.0, 0.8, 0.6)))


if __name__ == "__main__":
    build()
