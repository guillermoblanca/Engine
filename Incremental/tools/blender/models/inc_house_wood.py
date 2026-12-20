"""inc_house_wood: the house of the reference: board walls on a frame of squared posts over a plinth of limestone blocks, a gable roof of
barrel tiles (teja arabe, as inc_work_shed) with its ridge along x and a stone chimney, a plank door with battens and a stone step on the
front (+z), a window with open blue shutters (inc_shutter) beside it and a smaller one on the west gable. Replaces the primitive
inc_house_wood one for one: body 4 x 4 m, eaves at 2.5 m, ridge ~3.7 m, footprint 4.4 x 4.6 m with the eaves. Six base materials:
limestone, wood, pine_bark, terracotta, shutter, hollow."""
import math, pathlib, sys
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[1]))
import importlib, incmodel as I
importlib.reload(I)

NAME = "inc_house_wood"
R = I.rng(17)
HX, HZ = 2.0, 2.0          # half the body
PLINTH = 0.45
PLATE = 2.5
PITCH = 27.0
EAVE = 2.3
RIDGE = PLATE + 0.12 + HZ * math.tan(math.radians(PITCH))
DOOR_X, DOOR_W, DOOR_H = 0.55, 0.95, 2.0
WIN_X, WIN_W, WIN_H, WIN_Y = -1.15, 0.7, 0.75, 1.15


def wall_top(z):
    """The top of a gable wall (x = +-HX) at depth z."""
    return PLATE + max(0.0, (HZ - abs(z))) * math.tan(math.radians(PITCH))


def plinth():
    I.add("Plinth Core", I.bm_box(2 * HX - 0.1, PLINTH, 2 * HZ - 0.1), "inc_limestone", 0.8, I.engine_matrix((0, PLINTH / 2 - 0.05, 0)))
    for course in range(2):
        h = PLINTH / 2
        y = -0.05 + h * course + h / 2
        for side in range(4):
            length = 2 * (HX if side % 2 == 0 else HZ) + 0.16
            t = -length / 2 + (0.18 if course else 0.0)
            while t < length / 2 - 0.05:
                w = min(R.uniform(0.45, 0.75), length / 2 - t)
                c = t + w / 2
                d = 0.32
                if side == 0: pos, yaw = (c, y, HZ + 0.02), 0
                elif side == 1: pos, yaw = (HX + 0.02, y, -c), 90
                elif side == 2: pos, yaw = (-c, y, -HZ - 0.02), 180
                else: pos, yaw = (-HX - 0.02, y, c), 270
                I.add("Stone", I.bm_box(w - 0.03, h - 0.025, d, 0.035), "inc_limestone", R.uniform(0.86, 1.12),
                      I.engine_matrix(pos, (R.uniform(-1.5, 1.5), yaw + R.uniform(-1.5, 1.5), 0)))
                t += w


def boards_x(z, x0, x1, y0, top, holes=(), shade_k=1.0, out=0.0):
    """Vertical boards on a wall facing +-z (at depth z), from x0 to x1, from y0 up to top(x); holes: (xa, xb, ya, yb) openings."""
    x = x0
    while x < x1 - 0.02:
        w = min(R.uniform(0.19, 0.26), x1 - x)
        xc = x + w / 2
        y1 = top(xc)
        spans = [(y0, y1)]
        for (xa, xb, ya, yb) in holes:
            if xa - 0.01 < xc < xb + 0.01:
                spans = [(a, min(b, ya)) for a, b in spans if a < ya] + [(max(a, yb), b) for a, b in spans if b > yb]
        for a, b in spans:
            if b - a > 0.05:
                I.add("Board", I.bm_box(w - 0.012, b - a, 0.04, 0.006), "inc_wood", R.uniform(0.84, 1.14) * shade_k,
                      I.engine_matrix((xc, (a + b) / 2, z + out), (0, 0, R.uniform(-0.6, 0.6))))
        x += w


def boards_z(x, z0, z1, y0, top, holes=(), out=0.0):
    z = z0
    while z < z1 - 0.02:
        w = min(R.uniform(0.19, 0.26), z1 - z)
        zc = z + w / 2
        y1 = top(zc)
        spans = [(y0, y1)]
        for (za, zb, ya, yb) in holes:
            if za - 0.01 < zc < zb + 0.01:
                spans = [(a, min(b, ya)) for a, b in spans if a < ya] + [(max(a, yb), b) for a, b in spans if b > yb]
        for a, b in spans:
            if b - a > 0.05:
                bm = I.bm_box(0.04, b - a, w - 0.012, 0.006)
                if abs(b - y1) < 1e-6:
                    # the gable's top boards: cut to the roof line, not stepped
                    for v in bm.verts:
                        if v.co.y > 0: v.co.y = top(zc + v.co.z) - (a + b) / 2
                I.add("Board", bm, "inc_wood", R.uniform(0.84, 1.14), I.engine_matrix((x + out, (a + b) / 2, zc)))
        z += w


def window(centre, w, h, facing, shutters=True):
    """A window on a wall: the dark opening, a frame, a sill and two open shutters. facing: 'z' (front, +z) or '-x' (west gable)."""
    cx, cy, cz = centre
    if facing == "z":
        I.add("Window", I.bm_box(w, h, 0.05), "inc_hollow", 1.0, I.engine_matrix((cx, cy, cz - 0.01)))
        for dx in (-1, 1):
            I.beam("Window Frame", "inc_pine_bark", (cx + dx * (w / 2 + 0.04), cy - h / 2 - 0.06, cz + 0.03), (cx + dx * (w / 2 + 0.04), cy + h / 2 + 0.06, cz + 0.03), 0.08, 0.06)
        I.beam("Window Frame", "inc_pine_bark", (cx - w / 2 - 0.1, cy + h / 2 + 0.06, cz + 0.03), (cx + w / 2 + 0.1, cy + h / 2 + 0.06, cz + 0.03), 0.1, 0.07)
        I.add("Sill", I.bm_box(w + 0.3, 0.06, 0.16, 0.01), "inc_limestone", 1.05, I.engine_matrix((cx, cy - h / 2 - 0.06, cz + 0.07)))
        if shutters:
            for dx in (-1, 1):
                # each shutter of three boards, hinged at the frame, swung out ~110 degrees
                hinge = (cx + dx * (w / 2 + 0.08), cy, cz + 0.05)
                sw = w / 2 + 0.02
                for b in range(3):
                    off = (b + 0.5) * sw / 3
                    a = math.radians(70)
                    px = hinge[0] + dx * off * math.cos(a)
                    pz = hinge[2] + off * math.sin(a)
                    I.add("Shutter", I.bm_box(sw / 3 - 0.01, h + 0.04, 0.035, 0.005), "inc_shutter", R.uniform(0.9, 1.1),
                          I.engine_matrix((px, cy, pz), (0, -dx * 70, 0)))
    else:
        I.add("Window", I.bm_box(0.05, h, w), "inc_hollow", 1.0, I.engine_matrix((cx + 0.01, cy, cz)))
        for dz in (-1, 1):
            I.beam("Window Frame", "inc_pine_bark", (cx - 0.03, cy - h / 2 - 0.06, cz + dz * (w / 2 + 0.04)), (cx - 0.03, cy + h / 2 + 0.06, cz + dz * (w / 2 + 0.04)), 0.06, 0.08)
        I.beam("Window Frame", "inc_pine_bark", (cx - 0.03, cy + h / 2 + 0.06, cz - w / 2 - 0.1), (cx - 0.03, cy + h / 2 + 0.06, cz + w / 2 + 0.1), 0.07, 0.1)
        I.add("Sill", I.bm_box(0.16, 0.06, w + 0.3, 0.01), "inc_limestone", 1.05, I.engine_matrix((cx - 0.07, cy - h / 2 - 0.06, cz)))
        if shutters:
            for dz in (-1, 1):
                hinge_z = cz + dz * (w / 2 + 0.08)
                sw = w / 2 + 0.02
                for b in range(3):
                    off = (b + 0.5) * sw / 3
                    a = math.radians(70)
                    I.add("Shutter", I.bm_box(0.035, h + 0.04, sw / 3 - 0.01, 0.005), "inc_shutter", R.uniform(0.9, 1.1),
                          I.engine_matrix((cx - 0.05 - off * math.sin(a), cy, hinge_z + dz * off * math.cos(a)), (0, dz * 70, 0)))


def build():
    I.start()
    plinth()
    # frame: corner posts, sill and top plates, door posts
    for x in (-HX, HX):
        for z in (-HZ, HZ):
            I.beam("Post", "inc_pine_bark", (x, PLINTH - 0.05, z), (x, PLATE + 0.06, z), 0.2, shade=R.uniform(0.9, 1.1))
    for z in (-HZ, HZ):
        I.beam("Plate", "inc_pine_bark", (-HX - 0.15, PLATE + 0.06, z), (HX + 0.15, PLATE + 0.06, z), 0.16, 0.16, shade=0.9)
        I.beam("Sill Beam", "inc_pine_bark", (-HX, PLINTH + 0.04, z + 0.03 * (1 if z > 0 else -1)), (HX, PLINTH + 0.04, z + 0.03 * (1 if z > 0 else -1)), 0.14, 0.1, shade=0.85)
    for x in (-HX, HX):
        I.beam("Sill Beam", "inc_pine_bark", (x + 0.03 * (1 if x > 0 else -1), PLINTH + 0.04, -HZ), (x + 0.03 * (1 if x > 0 else -1), PLINTH + 0.04, HZ), 0.1, 0.14, shade=0.85)
        # the gable's rafters along the roof line
        for s in (-1, 1):
            I.beam("Verge", "inc_pine_bark", (x * 1.06, RIDGE + 0.02, 0), (x * 1.06, RIDGE - EAVE * math.tan(math.radians(PITCH)) + 0.02, s * EAVE), 0.1, 0.16, shade=0.8)
    # walls
    door = (DOOR_X - DOOR_W / 2 - 0.08, DOOR_X + DOOR_W / 2 + 0.08, 0.0, PLINTH + DOOR_H)
    win = (WIN_X - WIN_W / 2 - 0.06, WIN_X + WIN_W / 2 + 0.06, WIN_Y + PLINTH - WIN_H / 2 - 0.05, WIN_Y + PLINTH + WIN_H / 2 + 0.05)
    boards_x(HZ + 0.02, -HX + 0.1, HX - 0.1, PLINTH, lambda x: PLATE, holes=(door, win))
    boards_x(-HZ - 0.02, -HX + 0.1, HX - 0.1, PLINTH, lambda x: PLATE)
    gwin = (-0.4, 0.4, 1.55 - 0.3 - 0.05, 1.55 + 0.3 + 0.05)
    boards_z(-HX - 0.02, -HZ + 0.1, HZ - 0.1, PLINTH, wall_top, holes=(gwin,))
    boards_z(HX + 0.02, -HZ + 0.1, HZ - 0.1, PLINTH, wall_top)
    # the door: a frame, planks with two battens and a diagonal brace, an iron-dark latch (hollow), a stone step
    dz = HZ + 0.02
    for sx in (-1, 1):
        I.beam("Door Frame", "inc_pine_bark", (DOOR_X + sx * (DOOR_W / 2 + 0.05), PLINTH - 0.02, dz + 0.03), (DOOR_X + sx * (DOOR_W / 2 + 0.05), PLINTH + DOOR_H + 0.08, dz + 0.03), 0.1, 0.08)
    I.beam("Lintel", "inc_pine_bark", (DOOR_X - DOOR_W / 2 - 0.16, PLINTH + DOOR_H + 0.08, dz + 0.03), (DOOR_X + DOOR_W / 2 + 0.16, PLINTH + DOOR_H + 0.08, dz + 0.03), 0.14, 0.1)
    n = 5
    for b in range(n):
        x = DOOR_X - DOOR_W / 2 + DOOR_W * (b + 0.5) / n
        I.add("Door", I.bm_box(DOOR_W / n - 0.012, DOOR_H, 0.05, 0.006), "inc_wood", R.uniform(0.62, 0.74), I.engine_matrix((x, PLINTH + DOOR_H / 2, dz - 0.04)))
    for y in (0.35, DOOR_H - 0.35):
        I.add("Batten", I.bm_box(DOOR_W - 0.08, 0.1, 0.03, 0.006), "inc_wood", 0.6, I.engine_matrix((DOOR_X, PLINTH + y, dz)))
    I.beam("Brace", "inc_wood", (DOOR_X - DOOR_W / 2 + 0.08, PLINTH + 0.4, dz), (DOOR_X + DOOR_W / 2 - 0.08, PLINTH + DOOR_H - 0.4, dz), 0.09, 0.03, shade=0.6)
    I.add("Latch", I.bm_box(0.05, 0.14, 0.04, 0.005), "inc_hollow", 1.0, I.engine_matrix((DOOR_X - DOOR_W / 2 + 0.14, PLINTH + 1.0, dz + 0.03)))
    I.add("Step", I.bm_box(DOOR_W + 0.5, 0.2, 0.5, 0.04), "inc_limestone", 0.95, I.engine_matrix((DOOR_X, 0.06, HZ + 0.3), (0, 2, 0)))
    I.add("Step", I.bm_box(DOOR_W + 0.3, 0.2, 0.35, 0.04), "inc_limestone", 1.08, I.engine_matrix((DOOR_X, 0.26, HZ + 0.2), (0, -1, 0)))
    window((WIN_X, WIN_Y + PLINTH, HZ + 0.04), WIN_W, WIN_H, "z")
    window((-HX - 0.06, 1.55, 0.0), 0.6, 0.6, "-x")
    # the roof
    I.tile_roof(-HX - 0.32, HX + 0.32, RIDGE, PITCH, EAVE, R)
    # the chimney: limestone blocks in courses through the back slope, a slab cap
    cx, cz = 1.15, -0.75
    y = PLATE - 0.3
    k = 0
    while y < RIDGE + 0.55:
        for side in range(4):
            a = side * 90 + (k % 2) * 0
            w = 0.6 if side % 2 == 0 else 0.44
            off = 0.22
            pos = (cx + (off if side == 1 else -off if side == 3 else 0), y + 0.11, cz + (off if side == 0 else -off if side == 2 else 0))
            I.add("Chimney", I.bm_box(w, 0.2, 0.16, 0.02) if side % 2 == 0 else I.bm_box(0.16, 0.2, w), "inc_limestone", R.uniform(0.88, 1.1),
                  I.engine_matrix(pos, (0, R.uniform(-2, 2), 0)))
        y += 0.22
        k += 1
    I.add("Chimney Cap", I.bm_box(0.72, 0.07, 0.72, 0.02), "inc_limestone", 0.85, I.engine_matrix((cx, y + 0.05, cz)))
    I.add("Chimney Flue", I.bm_box(0.3, 0.05, 0.3), "inc_hollow", 1.0, I.engine_matrix((cx, y + 0.0, cz)))
    return I.finish(NAME, views=((0.8, -1.3, 0.6), (-1.2, 0.7, 0.5)))


if __name__ == "__main__":
    build()
