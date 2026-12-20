"""inc_work_shed: the open workshop shed (5 x 4 m, 3.6 m high), the reference's sawmill roof: squared posts on stone footings, plates,
tie beams and knee braces, visible rafters, a roof of barrel tiles in courses with a ridge, a half back wall of boards with a tool rack.
Replaces the primitive inc_work_shed one for one (posts at x +-2.3, z +-1.8; plates at 2.6 m; ridge ~3.6 m)."""
import math, pathlib, sys
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[1]))
import importlib, incmodel as I
importlib.reload(I)

NAME = "inc_work_shed"
R = I.rng(51)
PX, PZ, PLATE = 2.3, 1.8, 2.6           # post lines and the plates' height
PITCH = math.radians(24)
EAVE = 2.25                             # the roof runs out to z = +-EAVE
RIDGE = PLATE + 0.18 + PZ * math.tan(PITCH)


def roof_y(z):
    """The top of the rafters at depth z."""
    return PLATE + 0.18 + (PZ - abs(z)) * math.tan(PITCH)


def build():
    I.start()
    # footings and posts
    for x in (-PX, 0.0, PX):
        for z in (-PZ, PZ):
            I.add("Footing", I.bm_box(0.42, 0.26, 0.42, 0.04), "inc_stone_grey", R.uniform(0.85, 1.1),
                  I.engine_matrix((x, 0.08, z), (0, R.uniform(0, 40), 0)))
            lean = (R.uniform(-0.03, 0.03), 0, R.uniform(-0.03, 0.03))
            I.beam("Post", "inc_pine_bark", (x, 0.2, z), (x + lean[0], PLATE, z + lean[2]), 0.19, shade=R.uniform(0.9, 1.15))
            # knee braces towards the plate and the tie beam
            for dx in ((-0.55, 0.55) if x == 0 else ((0.55,) if x < 0 else (-0.55,))):
                I.beam("Brace", "inc_pine_bark", (x, PLATE - 0.6, z), (x + dx, PLATE - 0.02, z), 0.09, shade=1.05)
            I.beam("Brace", "inc_pine_bark", (x, PLATE - 0.6, z), (x, PLATE - 0.02, z - math.copysign(0.55, z)), 0.09, shade=1.05)
    # plates along x and tie beams along z
    for z in (-PZ, PZ):
        I.beam("Plate", "inc_wood", (-2.6, PLATE + 0.09, z), (2.6, PLATE + 0.09, z), 0.2, 0.18, shade=0.88)
    for x in (-PX, 0.0, PX):
        I.beam("Tie", "inc_wood", (x, PLATE + 0.09, -PZ - 0.15), (x, PLATE + 0.09, PZ + 0.15), 0.16, 0.16, shade=0.84)
    # king posts and ridge beam
    for x in (-PX, 0.0, PX):
        I.beam("King", "inc_wood", (x, PLATE + 0.18, 0), (x, RIDGE - 0.08, 0), 0.14, shade=0.86)
    I.beam("Ridge Beam", "inc_wood", (-2.75, RIDGE - 0.06, 0), (2.75, RIDGE - 0.06, 0), 0.16, shade=0.82)
    # rafters
    x = -2.6
    while x <= 2.61:
        for s in (-1, 1):
            I.beam("Rafter", "inc_wood", (x, RIDGE - 0.02, 0), (x, roof_y(EAVE) , s * EAVE), 0.08, 0.12, shade=R.uniform(0.85, 1.0))
        x += 0.65
    # the roof deck (boards under the tiles, seen from below) and the tiles
    deck_len = EAVE / math.cos(PITCH)
    for s in (-1, 1):
        zc = s * EAVE / 2
        I.add("Deck", I.bm_box(5.5, 0.03, deck_len + 0.02), "inc_wood", 0.72,
              I.engine_matrix((0, (roof_y(0) + roof_y(EAVE)) / 2 + 0.07, zc), (s * math.degrees(PITCH), 0, 0)))
    courses, cols = 6, 25
    tile_len = deck_len / courses + 0.09
    for s in (-1, 1):
        for c in range(cols):
            x = -2.7 + 5.4 * (c + 0.5) / cols
            col_shade = R.uniform(0.86, 1.12)
            for k in range(courses):
                # tile k starts at the ridge side and runs down to the eave, the next one tucked under it
                t0 = k * (deck_len / courses)
                z0 = s * t0 * math.cos(PITCH)
                y0 = roof_y(0) + 0.1 - t0 * math.sin(PITCH) + 0.03 * (k % 2 == 0)
                bm = I.bm_half_pipe(0.095, tile_len, sides=4, taper=1.18)
                yaw = 0 if s < 0 else 180
                I.add("Tile", bm, "inc_terracotta", col_shade * R.uniform(0.94, 1.06),
                      I.engine_matrix((x + R.uniform(-0.01, 0.01), y0, z0), (-math.degrees(PITCH) * (1 if s < 0 else 1), yaw, 0)))
    # ridge tiles
    n = 14
    for i in range(n):
        x = -2.75 + 5.5 * (i + 0.5) / n
        bm = I.bm_half_pipe(0.16, 5.5 / n + 0.06, sides=5, taper=1.1)
        I.add("Ridge Tile", bm, "inc_terracotta", R.uniform(0.8, 0.95), I.engine_matrix((x - 5.5 / n / 2 - 0.03, RIDGE + 0.2, 0), (0, -90, 0)))
    # half back wall: vertical boards between two rails, with a tool rack
    I.beam("Rail", "inc_wood", (-PX, 0.35, -PZ - 0.06), (PX, 0.35, -PZ - 0.06), 0.1, 0.06, shade=0.8)
    I.beam("Rail", "inc_wood", (-PX, 1.2, -PZ - 0.06), (PX, 1.2, -PZ - 0.06), 0.1, 0.06, shade=0.8)
    x = -PX + 0.12
    while x < PX - 0.1:
        w = R.uniform(0.17, 0.24)
        h = R.uniform(1.32, 1.42)
        I.add("Board", I.bm_box(w - 0.015, h, 0.035, 0.006), "inc_wood", R.uniform(0.85, 1.15),
              I.engine_matrix((x + w / 2, 0.12 + h / 2, -PZ - 0.11), (0, 0, R.uniform(-1, 1))))
        x += w
    # the rack: a peg board with a saw and a mallet hanging, a shelf with a pot
    I.beam("Rack", "inc_wood", (-1.6, 1.0, -PZ + 0.0), (-0.4, 1.0, -PZ + 0.0), 0.06, 0.05, shade=0.7)
    I.add("Saw Blade", I.bm_box(0.75, 0.16, 0.01), "inc_iron", 1.0, I.engine_matrix((-1.25, 0.86, -PZ + 0.04), (0, 0, -4)))
    I.add("Saw Grip", I.bm_box(0.14, 0.12, 0.04, 0.01), "inc_wood", 0.75, I.engine_matrix((-0.83, 0.88, -PZ + 0.04)))
    I.add("Mallet", I.bm_cyl(0.07, 0.07, 0.22, 8, axis="x"), "inc_wood", 0.95, I.engine_matrix((-0.6, 0.62, -PZ + 0.07), (0, 0, 0)))
    I.beam("Mallet Shaft", "inc_wood", (-0.49, 0.62, -PZ + 0.07), (-0.49, 0.95, -PZ + 0.07), 0.03, shade=1.1)
    I.add("Shelf", I.bm_box(1.1, 0.04, 0.3, 0.008), "inc_wood", 0.8, I.engine_matrix((0.9, 1.15, -PZ + 0.1)))
    I.add("Pot", I.bm_cyl(0.11, 0.08, 0.2, 9), "inc_clay", 1.0, I.engine_matrix((0.6, 1.17, -PZ + 0.1)))
    I.add("Pot", I.bm_cyl(0.09, 0.1, 0.16, 9), "inc_clay", 0.85, I.engine_matrix((1.05, 1.17, -PZ + 0.1)))
    return I.export(NAME)


if __name__ == "__main__":
    build()
    a = I.args()
    if "preview" in a: I.preview(a["preview"], views=((1.0, -1.3, 0.75), (-0.6, 1.2, -0.0 + 0.5)))
