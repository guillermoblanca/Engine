"""inc_cave_mouth: a closed mine mouth of the reference, set against the cliff: angular limestone boulders heaped round a dark opening, a
timber frame of two squared posts with a lintel and knee braces, and stones piled in the mouth closing it. Front toward +z. Replaces the
primitive one for one: about 3 m wide, 3 m high, 1.6 m deep; the frame posts at x +-1.1, the lintel at 2.15 m."""
import math, pathlib, sys
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[1]))
import importlib, incmodel as I
importlib.reload(I)

NAME = "inc_cave_mouth"


def build():
    I.start()
    R = I.rng(127)
    # the rock face: boulders round the opening, the big ones low and at the sides
    rocks = (((-1.75, 0.6, -0.5), (0.8, 0.75, 0.75)), ((1.75, 0.55, -0.45), (0.8, 0.7, 0.75)), ((-1.55, 1.75, -0.65), (0.7, 0.65, 0.65)),
             ((1.6, 1.7, -0.6), (0.65, 0.65, 0.65)), ((-0.6, 2.55, -0.7), (0.85, 0.5, 0.65)), ((0.75, 2.5, -0.7), (0.8, 0.52, 0.65)),
             ((0.05, 2.95, -0.95), (0.9, 0.4, 0.6)), ((0.0, 1.5, -1.25), (1.5, 1.6, 0.5)))
    for k, (p, r) in enumerate(rocks):
        I.add("Face", I.bm_rock(r, 127 + k, points=30, squash_top=0.15), "inc_stone_grey" if k % 3 else "inc_limestone", R.uniform(0.86, 1.1),
              I.engine_matrix(p, (R.uniform(-8, 8), R.uniform(0, 360), R.uniform(-8, 8))))
    # the dark opening behind the frame
    I.add("Dark", I.bm_box(2.0, 2.1, 0.3), "inc_hollow", 1.0, I.engine_matrix((0, 1.05, -0.35)))
    # the frame
    for x in (-1.1, 1.1):
        I.beam("Post", "inc_wood", (x, -0.05, 0.25), (x * 0.97, 2.1, 0.25), 0.2, shade=R.uniform(0.85, 1.0))
        I.beam("Brace", "inc_wood", (x * 0.97, 1.65, 0.25), (x * 0.6, 2.06, 0.25), 0.1, shade=0.8)
    I.beam("Lintel", "inc_wood", (-1.3, 2.17, 0.25), (1.3, 2.17, 0.25), 0.22, 0.2, shade=0.85)
    I.beam("Lintel", "inc_pine_bark", (-1.2, 2.35, 0.1), (1.2, 2.35, 0.1), 0.15, 0.14, shade=0.9)
    # the stones that close it, heaped higher in the middle
    for k in range(12):
        a = k * 2.39996
        r = 0.8 * math.sqrt((k + 0.5) / 12)
        x = math.cos(a) * r
        y = 0.2 + (0.8 - abs(x)) * 0.9 * R.uniform(0.7, 1.0)
        s = R.uniform(0.22, 0.32)
        I.add("Stones", I.bm_rock((s, s * 0.8, s * 0.9), 140 + k, points=12), "inc_stone_grey" if k % 2 else "inc_limestone", R.uniform(0.85, 1.1),
              I.engine_matrix((x, y, 0.0 + math.sin(a) * 0.15), (0, R.uniform(0, 360), 0)))
    return I.finish(NAME, views=((0.6, -1.3, 0.5), (-0.9, -1.0, 0.4)))


if __name__ == "__main__":
    build()
