"""inc_ruin_house: a fallen house of the old village, as the reference's stone ruins: walls of limestone blocks laid in courses, broken
off at uneven heights (each wall's top falls away in steps), patches of old whitewashed blocks, a doorway in the front (+z), a fallen roof beam,
broken barrel tiles and rubble inside. Replaces the primitive one for one: 4 x 4 m, the back wall 2.2 m, the left 1.6, the right 1.1, the
front 1.8 / 0.8 either side of the door."""
import math, pathlib, sys
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[1]))
import importlib, incmodel as I
importlib.reload(I)

NAME = "inc_ruin_house"
R = I.rng(107)
CH = 0.26        # a course


def wall(p0, p1, heights, gaps=(), render=0.0):
    """A wall of blocks from p0 to p1 (x, z) whose broken top runs through `heights` (one per quarter of its length)."""
    (x0, z0), (x1, z1) = p0, p1
    L = math.hypot(x1 - x0, z1 - z0)
    ux, uz = (x1 - x0) / L, (z1 - z0) / L
    yaw = math.degrees(math.atan2(ux, uz)) - 90
    def top(t):
        f = t / L * (len(heights) - 1)
        i = min(int(f), len(heights) - 2)
        return heights[i] + (heights[i + 1] - heights[i]) * (f - i)
    course = 0
    while course * CH < max(heights):
        y = course * CH + CH / 2 - 0.04
        t = -0.15 if course % 2 else 0.0
        while t < L + 0.1:
            w = R.uniform(0.28, 0.7)
            c = t + w / 2
            if 0 <= c <= L and y + CH / 2 <= top(c) + R.uniform(-0.05, 0.12) and not any(a < c < b for a, b in gaps):
                # the lower courses keep patches of old whitewash (render > 0: how much)
                lime = course < 5 and R.random() < 0.12 * render
                I.add("Block", I.bm_box(w - 0.03, CH - R.uniform(0.02, 0.06), R.uniform(0.3, 0.38), 0.045), "inc_lime" if lime else "inc_limestone", R.uniform(0.84, 1.12) if not lime else R.uniform(0.9, 1.0),
                      I.engine_matrix((x0 + ux * c + uz * R.uniform(-0.03, 0.03), y, z0 + uz * c - ux * R.uniform(-0.03, 0.03)), (R.uniform(-4, 4), yaw + R.uniform(-5, 5), R.uniform(-4, 4))))
            t += w
        course += 1


def build():
    I.start()
    wall((2.0, -1.9), (-2.0, -1.9), (2.0, 2.2, 2.25, 1.9, 1.5), render=3)           # back (outer face toward -z)
    wall((-1.85, -1.9), (-1.85, 1.9), (1.7, 1.6, 1.2, 1.4, 1.0), render=2)            # left
    wall((1.85, 1.9), (1.85, -1.9), (0.5, 0.9, 1.1, 1.0, 1.6), render=1)              # right
    wall((-2.0, 1.9), (2.0, 1.9), (1.8, 1.7, 1.2, 0.8, 0.6), gaps=((1.75, 2.7),), render=2)   # front, the doorway between x -0.25 and 0.7
    # the door's lintel stone fallen in front, a beam fallen across
    I.add("Lintel", I.bm_box(1.1, 0.22, 0.3, 0.03), "inc_limestone", 0.9, I.engine_matrix((0.4, 0.11, 2.4), (0, 14, 6)))
    I.add("Beam", I.bm_tube([(-1.6, 1.55, -1.75), (0.0, 0.85, -0.2), (1.2, 0.1, 1.2)], (0.1, 0.09, 0.085), sides=6, seed=107), "inc_pine_bark", 0.75)
    # broken tiles and rubble on the floor
    for k in range(14):
        a = k * 2.39996
        r = 1.5 * math.sqrt((k + 0.5) / 14)
        I.add("Tile", I.bm_half_pipe(0.09, R.uniform(0.2, 0.36), sides=4), "inc_terracotta", R.uniform(0.85, 1.1),
              I.engine_matrix((math.cos(a) * r, 0.02, math.sin(a) * r), (R.uniform(-20, 20), R.uniform(0, 360), R.uniform(160, 200) if k % 3 == 0 else R.uniform(-15, 15))))
    for k in range(5):
        I.add("Rubble", I.bm_rock((R.uniform(0.25, 0.45), R.uniform(0.15, 0.25), R.uniform(0.2, 0.4)), 120 + k, points=14), "inc_stone_grey" if k % 2 else "inc_limestone",
              R.uniform(0.85, 1.1), I.engine_matrix((R.uniform(-1.3, 1.3), 0.08, R.uniform(-1.3, 1.0)), (0, R.uniform(0, 360), 0)))
    return I.finish(NAME, views=((0.8, -1.3, 0.8), (-1.0, 0.8, 0.6)))


if __name__ == "__main__":
    build()
