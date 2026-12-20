"""inc_stone_wall: a low dry-stone wall of the reference, 4 m along x: three courses of irregular limestone stones laid without mortar,
the bigger ones low, each its own angular shape and shade, and a row of flat coping stones on top. Replaces the primitive inc_stone_wall
one for one: 4 x 0.6 m, 0.7 m high."""
import pathlib, sys
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[1]))
import importlib, incmodel as I
importlib.reload(I)

NAME = "inc_stone_wall"


def build():
    I.start()
    R = I.rng(29)
    seed = 100
    courses = ((0.12, 0.16, 0.58, (0.42, 0.62)), (0.32, 0.14, 0.54, (0.34, 0.52)), (0.5, 0.12, 0.5, (0.3, 0.46)))
    # the hearting: a dark core inside, so no gap between the stones shows daylight
    I.add("Core", I.bm_box(3.8, 0.5, 0.22), "inc_stone_grey", 0.72, I.engine_matrix((0, 0.27, 0)))
    for ci, (y, ry, depth, wr) in enumerate(courses):
        x = -2.0 + (0.12 * ci)
        while x < 1.98:
            w = min(R.uniform(*wr), 2.02 - x)
            if w < 0.14: break
            seed += 1
            mid = "inc_limestone" if R.random() < 0.45 else "inc_stone_grey"
            I.add("Stone", I.bm_rock((w / 2 + 0.06, ry + R.uniform(0, 0.03), depth / 2 + 0.05), seed, points=20, squash_top=0.3, cuts=2), mid,
                  R.uniform(0.85, 1.12), I.engine_matrix((x + w / 2, y, R.uniform(-0.03, 0.03)), (R.uniform(-4, 4), R.uniform(-6, 6), R.uniform(-5, 5))))
            x += w * R.uniform(0.88, 0.96)
    x = -2.02
    while x < 1.98:
        w = min(R.uniform(0.4, 0.6), 2.04 - x)
        if w < 0.15: break
        seed += 1
        I.add("Coping", I.bm_rock((w / 2 + 0.03, 0.065, 0.28), seed, points=16, squash_top=0.5, cuts=1), "inc_limestone", R.uniform(0.92, 1.12),
              I.engine_matrix((x + w / 2, 0.63, R.uniform(-0.02, 0.02)), (R.uniform(-5, 5), R.uniform(-8, 8), R.uniform(-4, 4))))
        x += w
    return I.finish(NAME, views=((0.6, -1.3, 0.5), (-0.8, 1.0, 0.4)))


if __name__ == "__main__":
    build()
