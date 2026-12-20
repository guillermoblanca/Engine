"""inc_olive: the old olive tree of the reference: a short gnarled trunk that splits into three twisted limbs leaning out, and a round,
clumpy crown of faceted lumps of inc_olive in several shades (silvery on top, darker underneath, a few gaps). Replaces the primitive
inc_olive one for one: footprint 3 x 3 m, the crown about 3.4 m across, 3.3 m high."""
import math, pathlib, sys
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[1]))
import importlib, incmodel as I
importlib.reload(I)

NAME = "inc_olive"


def build():
    I.start()
    R = I.rng(61)
    # the bole: thick and short, leaning, with a twist (the rings turn as they rise)
    I.add("Trunk", I.bm_tube([(0.0, -0.12, 0.0), (0.05, 0.35, 0.03), (0.12, 0.75, -0.02), (0.08, 1.0, 0.04)], (0.3, 0.26, 0.24, 0.22),
                             sides=8, seed=61, wobble=0.18), "inc_pine_bark", 0.95)
    for k in range(3):
        a = math.radians(120 * k + 25)
        d = (math.cos(a), math.sin(a))
        I.add("Root", I.bm_tube([(0, 0.3, 0), (d[0] * 0.35, 0.05, d[1] * 0.35), (d[0] * 0.55, -0.08, d[1] * 0.55)], (0.14, 0.1, 0.04), sides=5,
                                seed=62 + k, cap_top=False), "inc_pine_bark", 0.9)
    # three limbs out of the bole, each twisting up and out to the crown
    ends = []
    for k in range(3):
        a = math.radians(120 * k + R.uniform(-20, 20) + 70)
        d = (math.cos(a), math.sin(a))
        out = R.uniform(0.55, 0.8)
        top_y = R.uniform(1.75, 2.0)
        pts = [(0.08, 0.9, 0.03), (0.08 + d[0] * out * 0.35 - d[1] * 0.12, 1.3, 0.03 + d[1] * out * 0.35 + d[0] * 0.12),
               (0.08 + d[0] * out * 0.75 + d[1] * 0.1, 1.65, 0.03 + d[1] * out * 0.75 - d[0] * 0.1), (0.08 + d[0] * out, top_y, 0.03 + d[1] * out)]
        I.add("Limb", I.bm_tube(pts, (0.15, 0.12, 0.09, 0.06), sides=6, seed=70 + k, wobble=0.15, cap_bottom=False), "inc_pine_bark", R.uniform(0.92, 1.05))
        ends.append(pts[-1])
    # the crown: lumps on a squashed sphere round (0, 2.35, 0), lighter on top
    cx, cy, cz = 0.05, 2.3, 0.0
    n = 15
    for k in range(n):
        y = 1 - 2 * (k + 0.5) / n
        r = math.sqrt(max(0.0, 1 - y * y))
        a = k * 2.39996 + R.uniform(-0.3, 0.3)
        p = (cx + math.cos(a) * r * 1.2, cy + y * 0.55, cz + math.sin(a) * r * 1.1)
        size = R.uniform(0.55, 0.72)
        shade = 0.84 + 0.28 * (y + 1) / 2 + R.uniform(-0.04, 0.04)
        I.add("Crown", I.bm_lump((size, size * 0.72, size * 0.92), 80 + k, subdiv=2, noise=0.2, flat_under=0.7), "inc_olive", shade,
              I.engine_matrix(p, (0, R.uniform(0, 360), 0)))
    # a lump at each limb's end, so the crown hangs on them
    for k, e in enumerate(ends):
        I.add("Crown Low", I.bm_lump((0.5, 0.34, 0.46), 99 + k, subdiv=2, noise=0.2, flat_under=0.6), "inc_olive", 0.84,
              I.engine_matrix((e[0] * 1.3, e[1] + 0.12, e[2] * 1.3), (0, R.uniform(0, 360), 0)))
    return I.finish(NAME, views=((1.0, -1.3, 0.45), (-0.9, 1.0, 0.2)))


if __name__ == "__main__":
    build()
