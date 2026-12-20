"""inc_dock_long: the cove's dock of the reference: deck boards laid across on two stringers, round piles in pairs with cap beams, each
board its own shade and a few a little out of line; an L head at the sea end with its boards the other way; bollards with coils of rope.
Replaces the primitive inc_dock_long one for one: rooted at x -0.3, 9 m out along +x, 2 m wide, the deck's top at 0.81 m, the piles down
to -2.2 m; the head x 6.7..8.7, z -4.9..-0.9."""
import math, pathlib, sys
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[1]))
import importlib, incmodel as I
importlib.reload(I)

NAME = "inc_dock_long"
R = I.rng(53)
TOP = 0.81
BOARD_T = 0.06
STR_Y = TOP - BOARD_T - 0.07          # the stringers' centre


def pile(x, z, top=STR_Y + 0.07):
    lean = (R.uniform(-0.03, 0.03), R.uniform(-0.03, 0.03))
    I.add("Pile", I.bm_tube([(x + lean[0], -2.2, z + lean[1]), (x + lean[0] * 0.5, -0.6, z + lean[1] * 0.5), (x, top, z)], (0.12, 0.11, 0.105),
                            sides=7, seed=int(x * 10 + z * 3) + 500, wobble=0.1), "inc_pine_bark", R.uniform(0.85, 1.05))


def bollard(x, z):
    I.add("Bollard", I.bm_tube([(x, TOP - 0.05, z), (x, TOP + 0.2, z), (x, TOP + 0.42, z)], (0.12, 0.1, 0.115), sides=8, seed=int(x * 7 + z), wobble=0.06),
          "inc_pine_bark", 0.8)
    I.add("Bollard Cap", I.bm_cyl(0.125, 0.09, 0.06, 8), "inc_pine_bark", 0.7, I.engine_matrix((x, TOP + 0.42, z)))
    for k in range(3):
        I.add("Rope", I.bm_ring(0.135 + 0.0 * k, 0.035, 12), "inc_sand", 0.85 - 0.04 * k, I.engine_matrix((x, TOP + 0.12 + 0.04 * k, z), (R.uniform(-6, 6), 0, R.uniform(-6, 6))))


def build():
    I.start()
    # the walk: piles in pairs every 2.1 m, cap beams across, two stringers along, boards across
    for x in (0.0, 2.1, 4.2, 6.3, 8.4):
        for z in (-0.9, 0.9):
            pile(x + R.uniform(-0.05, 0.05), z)
        I.beam("Cap", "inc_pine_bark", (x, STR_Y - 0.1, -1.05), (x, STR_Y - 0.1, 1.05), 0.16, 0.14, shade=0.85)
    for z in (-0.8, 0.8):
        I.beam("Stringer", "inc_pine_bark", (-0.3, STR_Y, z), (8.7, STR_Y, z), 0.12, 0.14, shade=0.9)
    x = -0.3
    while x < 8.68:
        w = R.uniform(0.2, 0.25)
        if x + w > 8.7: w = 8.7 - x
        L = 2.0 + R.uniform(-0.06, 0.06)
        I.plank("Board", "inc_wood", (x + w / 2, TOP - BOARD_T / 2 + R.uniform(-0.006, 0.006), R.uniform(-0.04, 0.04)), (w - 0.018, BOARD_T, L),
                (R.uniform(-0.6, 0.6), R.uniform(-1.6, 1.6), 0), R.uniform(0.82, 1.14))
        x += w
    # the head: piles under its far side, stringers along z, boards along x
    for z in (-2.3, -3.6, -4.8):
        for x in (6.8, 8.6):
            pile(x + R.uniform(-0.04, 0.04), z)
    for x in (6.85, 8.55):
        I.beam("Stringer", "inc_pine_bark", (x, STR_Y, -0.95), (x, STR_Y, -4.9), 0.14, 0.12, shade=0.9)
    z = -0.92
    while z > -4.88:
        w = R.uniform(0.2, 0.25)
        I.plank("Board", "inc_wood", (7.7 + R.uniform(-0.04, 0.04), TOP - BOARD_T / 2 + R.uniform(-0.006, 0.006), z - w / 2), (2.0 + R.uniform(-0.05, 0.05), BOARD_T, w - 0.018),
                (0, R.uniform(-1.6, 1.6), R.uniform(-0.6, 0.6)), R.uniform(0.82, 1.14))
        z -= w
    bollard(8.4, 0.75)
    bollard(8.45, -4.65)
    # a coil of rope lying on the boards and a bucket by the head
    for k in range(3):
        I.add("Rope", I.bm_ring(0.28 - 0.06 * k, 0.04, 14), "inc_sand", 0.9, I.engine_matrix((7.75, TOP + 0.02 + 0.03 * k, 0.55)))
    return I.finish(NAME, views=((0.6, -1.3, 0.55), (1.2, 0.5, 0.5)))


if __name__ == "__main__":
    build()
