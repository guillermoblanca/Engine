"""inc_house_walls_patched: the house's walls of F1 (isla_v3.py inc_house_walls_patched), the ruin's broken walls built up again, replacing
the primitive version one for one: the same boxes (the old limestone walls to 1.6 m on the back and sides with boards on top to 2.6 m,
the front left of the door limestone to 2.6 m, the front right boards; colliders.json house_f1 copies them) and the same doorway
(x HB-0.6 .. HB+1.2). On them:
 - the old walls are no longer flat: limestone blocks in courses in several shades, a few still carrying the old whitewash, big corner
   stones, the footing running 0.3 m under the ground;
 - the boards are planks standing side by side in their own shades on a squared top plate, with the bedroom window (x HB-2.4,
   0.9 x 1.0 m, sill at 1.1 m: furn_shutters) cut in the front's old wall;
 - a floor of clay tiles inside and the old walls whitewashed inside over an almagre zocalo;
 - board gables under the roof (the primitive roof left them open);
 - a lintel beam over the doorway with boards above it, and the new blue door standing open inward (colliders.json: the door panel is
   open), against the right jamb.
Materials: limestone, lime, wood, pine_bark, shutter (with the roof of planks and tiles: six for house_f1)."""
import math, pathlib, sys
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[1]))
import importlib, incmodel as I, inchouse as H
importlib.reload(I); importlib.reload(H)

NAME = "inc_house_walls_patched"
HB, HZ = H.HB, H.HZ
LOW, TOP = 1.6, 2.6
DOOR = (HB - 0.6, HB + 1.2)            # colliders.json house_f1: the doorway x -2.1 .. -0.3 local
DOOR_H = 2.1
BED_WIN = HB - 2.4          # (wt-inc-house's furn_shutters spot at local x -3.9)
WIN_W, WIN_H, SILL = 0.9, 1.0, 1.1


def cores():
    """The primitive's boxes: the old walls darker (the mortar between the blocks), the boards as their backing."""
    for name, mid, shade, pos, size in (
            ("Back Low", "inc_limestone", 0.68, (HB, 0.8, -3.0), (8.0, 1.6, 0.5)),
            ("Back Boards", "inc_wood", 0.76, (HB, 2.1, -3.0), (8.0, 1.0, 0.14)),
            ("Left Low", "inc_limestone", 0.68, (HB - 3.75, 0.8, 0.0), (0.5, 1.6, 6.5)),
            ("Left Boards", "inc_wood", 0.76, (HB - 3.75, 2.1, 0.0), (0.14, 1.0, 6.5)),
            ("Right Low", "inc_limestone", 0.68, (HB + 3.75, 0.8, 0.0), (0.5, 1.6, 6.5)),
            ("Right Boards", "inc_wood", 0.76, (HB + 3.75, 2.1, 0.0), (0.14, 1.0, 6.5)),
            ("Front Low", "inc_limestone", 0.68, (HB - 2.3, 1.3, 3.0), (3.4, 2.6, 0.5)),
            ("Front Right", "inc_wood", 0.76, (HB + 2.6, 1.3, 3.0), (2.8, 2.6, 0.14))):
        I.plank(name, mid, pos, size, (0, 0, 0), shade, 0.0)


def stones(R):
    lime = ("inc_lime", 0.1)
    win = [(BED_WIN - 0.55, BED_WIN + 0.55, SILL - 0.1, SILL + WIN_H + 0.2)]
    for face, (axis, fixed, n, (u0, u1)) in H.FACES.items():
        if face == "front":
            H.courses(face, u0, DOOR[0], -0.3, TOP, 0.3, R, "inc_limestone", (0.8, 1.0), gaps=win, lime=lime, width=(0.45, 0.9))
        else:
            H.courses(face, u0, u1, -0.3, LOW, 0.3, R, "inc_limestone", (0.8, 1.0), lime=lime, width=(0.45, 0.9))
    H.quoins(R, 0.0, LOW, shades=(0.9, 1.0), ch=0.4, long=0.6, short=0.36, proud=0.045, corners=[("back", "left"), ("back", "right")])
    H.quoins(R, 0.0, TOP, shades=(0.9, 1.0), ch=0.4, long=0.6, short=0.36, proud=0.045, corners=[("front", "left")])
    H.quoins(R, 0.0, LOW, shades=(0.9, 1.0), ch=0.4, long=0.6, short=0.36, proud=0.045, corners=[("front", "right")])


def boards(R):
    """Planks standing on the old walls (back and sides, LOW..TOP) and on the front right (0..TOP), each its own shade, on a top plate."""
    def planks(axis, fixed, normal, u0, u1, y0, y1, gaps=()):
        u = u0
        while u < u1 - 0.02:
            w = min(R.uniform(0.18, 0.28), u1 - u)
            cu = u + w / 2
            if not any(a < cu < b for a, b in gaps):
                h = y1 - y0 - R.uniform(0.0, 0.04)
                if axis == "x":
                    I.plank("Plank", "inc_wood", (cu, y0 + h / 2, fixed + normal * 0.08), (w - 0.012, h, 0.03), (0, 0, R.uniform(-0.6, 0.6)), R.uniform(0.84, 1.08), 0.0)
                else:
                    I.plank("Plank", "inc_wood", (fixed + normal * 0.08, y0 + h / 2, cu), (0.03, h, w - 0.012), (R.uniform(-0.6, 0.6), 0, 0), R.uniform(0.84, 1.08), 0.0)
            u += w
    planks("x", -3.0, -1, HB - 4.0, HB + 4.0, LOW, TOP)
    planks("z", HB - 3.75, -1, -3.25, 3.25, LOW, TOP)
    planks("z", HB + 3.75, 1, -3.25, 3.25, LOW, TOP)
    planks("x", 3.0, 1, DOOR[1], HB + 4.0, 0.0, TOP)
    # the plates on top of the boards and a sill beam where they meet the old wall
    for pos, size in (((HB, TOP + 0.05, -3.0), (8.2, 0.12, 0.2)), ((HB - 3.75, TOP + 0.05, 0), (0.2, 0.12, 6.7)), ((HB + 3.75, TOP + 0.05, 0), (0.2, 0.12, 6.7)),
                      ((HB, TOP + 0.05, 3.0), (8.2, 0.12, 0.2))):
        I.plank("Plate", "inc_pine_bark", pos, size, (0, 0, 0), R.uniform(0.86, 0.98), 0.012)
    for pos, size in (((HB, LOW + 0.05, -3.11), (8.0, 0.1, 0.06)), ((HB - 3.86, LOW + 0.05, 0), (0.06, 0.1, 6.5)), ((HB + 3.86, LOW + 0.05, 0), (0.06, 0.1, 6.5))):
        I.plank("Sill Beam", "inc_pine_bark", pos, size, (0, 0, 0), 0.82, 0.0)
    # a post at the boards' corner by the door
    I.plank("Door Post", "inc_pine_bark", (DOOR[1] + 0.06, TOP / 2, 3.0), (0.12, TOP, 0.18), (0, 0, 0), 0.9, 0.01)


def doorway(R):
    I.plank("Lintel", "inc_pine_bark", ((DOOR[0] + DOOR[1]) / 2, DOOR_H + 0.08, 3.0), (DOOR[1] - DOOR[0] + 0.4, 0.16, 0.22), (0, 0, 0), 0.92, 0.012)
    u = DOOR[0]
    while u < DOOR[1] - 0.02:
        w = min(R.uniform(0.18, 0.26), DOOR[1] - u)
        I.plank("Plank", "inc_wood", (u + w / 2, (DOOR_H + 0.16 + TOP) / 2, 3.08), (w - 0.012, TOP - DOOR_H - 0.16, 0.03), (0, 0, 0), R.uniform(0.84, 1.04), 0.0)
        u += w
    I.plank("Threshold", "inc_limestone", ((DOOR[0] + DOOR[1]) / 2, 0.02, 3.0), (DOOR[1] - DOOR[0], 0.05, 0.5), (0, 0, 0), 0.84, 0.01)
    # the new door: one leaf of blue boards, hinged at the right jamb inside, folded flat against the boards (nothing between the door and
    # the bed)
    H.board_leaf("Door", "inc_shutter", (DOOR[1] - 0.04, 2.85), 1.1, DOOR_H - 0.06, 0.03, 175, R, boards=4, toward=-1)


def gables(R):
    """The gables under the plank roof (inc_house_roof_planks: 24 degrees, its underside ~4.0 m at the ridge): boards, as the walls' top,
    with three battens."""
    for x, n in ((HB - 3.75, -1), (HB + 3.75, 1)):
        H.gable("Gable", x, TOP, 3.98, 0.12, "inc_wood", 0.84)
        for z in (-1.2, 0.0, 1.2):
            top = 3.98 - abs(z) * (3.98 - TOP) / 3.25 - 0.05
            I.plank("Gable Batten", "inc_wood", (x + n * 0.07, (TOP + top) / 2, z), (0.03, top - TOP, 0.12), (0, 0, 0), 0.7, 0.0)


def interior(R):
    """The lead (2026-12-22): a floor of its own and a warm inside. A floor of clay tiles in staggered rows (its top at 3 cm, a slab under it to
    -0.3 m, walked over: the walls' collision does not change), the old stone walls whitewashed inside over an almagre zocalo; the boards
    above them stay wood."""
    I.plank("Floor Slab", "inc_terracotta", (HB, -0.14, 0.0), (7.0, 0.32, 5.5), (0, 0, 0), 0.7, 0.0)
    # clay tiles laid in rows (pine boards read as grey slate under the sky's light alone, 2026-12-22)
    z = -2.75
    while z < 2.74:
        w = min(0.46, 2.75 - z)
        x = HB - 3.5 + (0.23 if round((z + 2.75) / 0.46) % 2 else 0.0)
        if x > HB - 3.5:
            I.plank("Floor Tile", "inc_terracotta", (HB - 3.5 + (x - HB + 3.5) / 2, 0.02, z + w / 2), (x - HB + 3.5 - 0.02, 0.02, w - 0.02), (0, 0, 0), R.uniform(1.0, 1.3), 0.0)
        while x < HB + 3.49:
            L = min(0.46, HB + 3.5 - x)
            I.plank("Floor Tile", "inc_terracotta", (x + L / 2, 0.02, z + w / 2), (L - 0.02, 0.02, w - 0.02), (0, 0, 0), R.uniform(1.0, 1.3), 0.0)
            x += L
        z += w
    # whitewash inside the old walls (to LOW on the back and sides, to TOP on the front left), the boards' inner faces left bare
    H.inner_room(LOW, faces=("back", "left", "right"))
    a, b = H.INNER_U["front"][0], DOOR[0]
    H.inner("front", a, b, H.ZOC_IN, TOP, "inc_lime", 1.0, 0.004, "Lining")
    H.inner("front", a, b, 0.0, H.ZOC_IN, "inc_terracotta", 0.92, 0.006, "Zocalo In")
    H.inner("front", a, b, H.ZOC_IN - 0.02, H.ZOC_IN + 0.02, "inc_terracotta", 0.57, 0.008, "Zocalo Line")


def build():
    I.start()
    R = I.rng(402)
    cores()
    gables(R)
    interior(R)
    stones(R)
    boards(R)
    H.window("front", BED_WIN, SILL, WIN_W, WIN_H, R)
    doorway(R)
    return I.finish(NAME, views=((0.6, -1.3, 0.6), (-1.0, 0.8, 0.6)))


if __name__ == "__main__":
    build()
