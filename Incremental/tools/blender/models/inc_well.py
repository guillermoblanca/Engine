"""inc_well: the village well of the reference: a round kerb of limestone blocks in three courses, a dark mouth, two log posts with a beam
across, a wooden pulley wheel, the rope down and a bucket of staves standing on the kerb. Replaces the primitive one for one: the kerb 1.5
m across and 0.8 m high, posts at x +-0.75, the beam at 2.0 m."""
import math, pathlib, sys
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[1]))
import importlib, incmodel as I
importlib.reload(I)

NAME = "inc_well"


def build():
    I.start()
    R = I.rng(113)
    RK = 0.68
    for course in range(3):
        n = 11
        for k in range(n):
            a = 2 * math.pi * (k + 0.5 * (course % 2)) / n
            I.add("Kerb", I.bm_box(2 * math.pi * RK / n - 0.03, 0.25, 0.26, 0.03), "inc_limestone", R.uniform(0.85, 1.12),
                  I.engine_matrix((math.cos(a) * RK, 0.12 + 0.26 * course, math.sin(a) * RK), (0, -math.degrees(a) + 90 + R.uniform(-3, 3), 0)))
    for k in range(11):
        a = 2 * math.pi * (k + 0.25) / 11
        I.add("Cope", I.bm_box(2 * math.pi * RK / 11 - 0.02, 0.07, 0.34, 0.02), "inc_limestone", R.uniform(0.95, 1.12),
              I.engine_matrix((math.cos(a) * RK, 0.8, math.sin(a) * RK), (0, -math.degrees(a) + 90, 0)))
    I.add("Mouth", I.bm_cyl(RK - 0.12, RK - 0.12, 0.7, 14), "inc_hollow", 1.0, I.engine_matrix((0, 0.05, 0)))
    for x in (-0.75, 0.75):
        I.add("Post", I.bm_tube([(x, 0.0, 0.0), (x * 1.01, 1.0, 0.0), (x, 2.0, 0.0)], (0.075, 0.07, 0.065), sides=6, seed=int(x * 10) + 113), "inc_pine_bark", R.uniform(0.9, 1.05))
    I.beam("Beam", "inc_pine_bark", (-0.95, 2.0, 0), (0.95, 2.0, 0), 0.12, shade=0.85)
    # the pulley: a wooden wheel on the beam's middle, the rope down into the mouth
    I.add("Pulley", I.bm_cyl(0.16, 0.16, 0.06, 12, axis="z"), "inc_wood", 0.85, I.engine_matrix((0, 1.82, -0.03)))
    I.add("Pulley Axle", I.bm_cyl(0.025, 0.025, 0.14, 6, axis="z"), "inc_iron", 1.0, I.engine_matrix((0, 1.82, -0.07)))
    I.beam("Rope", "inc_sand", (0.16, 1.82, 0), (0.16, 0.6, 0), 0.02, shade=0.8)
    I.beam("Rope", "inc_sand", (-0.16, 1.82, 0), (-0.45, 0.88, 0.45), 0.02, shade=0.8)
    # the bucket on the kerb
    bm = I.bm_cyl(0.13, 0.15, 0.24, 10)
    I.add("Bucket", bm, "inc_wood", 0.95, I.engine_matrix((-0.45, 0.84, 0.45)))
    I.add("Bucket Hoop", I.bm_ring(0.15, 0.012, 10, width=0.03), "inc_iron", 1.0, I.engine_matrix((-0.45, 1.02, 0.45)))
    return I.finish(NAME, views=((0.8, -1.3, 0.6), (-1.0, 0.8, 0.5)))


if __name__ == "__main__":
    build()
