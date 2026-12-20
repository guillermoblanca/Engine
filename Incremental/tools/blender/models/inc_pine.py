"""inc_pine: the stone pine (pino pinonero), the reference's umbrella tree: a leaning trunk with a slight curve and faceted bark, a flared
foot, three branches opening under the crown, and a flat umbrella crown of faceted lumps in several shades of inc_pine_crown (darker
underneath, lighter on top). Replaces the primitive inc_pine one for one: the trunk at the origin leaning toward -x, the crown centred at
x -0.75, y ~5.4, about 6.3 m across and 6.3 m high (used by pine, height 6, and pine_big at scale 1.25-1.5). ~2000 triangles: 70 are placed.

pine(...) is shared with inc_pine_young."""
import math, pathlib, sys
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[1]))
import importlib, incmodel as I
importlib.reload(I)

NAME = "inc_pine"


def pine(seed, top=(-0.7, 4.7, 0.1), trunk_r=(0.38, 0.3, 0.25, 0.2, 0.17, 0.14), crown_c=(-0.75, 5.35, 0.0), crown_r=3.3,
         crown_h=0.78, ring=10, upper=6, branches=3, lump_sub=2, branch_r=0.13):
    R = I.rng(seed)
    # trunk: a bowed polyline from just under the ground to the crown's underside, the foot flared
    n = len(trunk_r) - 1
    pts = I.bend_points((0.05, -0.12, 0.0), top, n, bow=(0.22 * top[1] / 4.7, 0, 0.12 * top[1] / 4.7), jitter=0.04 * top[1] / 4.7, seed=seed)
    I.add("Trunk", I.bm_tube(pts, trunk_r, sides=7, seed=seed, wobble=0.1), "inc_pine_bark", 1.0)
    # a flare of three roots at the foot
    for k in range(3):
        a = math.radians(120 * k + R.uniform(0, 40))
        d = (math.cos(a), math.sin(a))
        I.add("Root", I.bm_tube([(0, 0.35 * top[1] / 4.7, 0), (d[0] * trunk_r[0] * 1.2, 0.04, d[1] * trunk_r[0] * 1.2), (d[0] * trunk_r[0] * 1.8, -0.08, d[1] * trunk_r[0] * 1.8)],
                                (trunk_r[0] * 0.45, trunk_r[0] * 0.25, 0.03), sides=5, seed=seed + k, cap_top=False), "inc_pine_bark", 0.92)
    # branches: from the upper trunk out and up to the crown's underside
    cx, cy, cz = crown_c
    for k in range(branches):
        t = 0.68 + 0.08 * k
        i = min(n - 1, int(t * n))
        base = I.Vector(pts[i]).lerp(I.Vector(pts[i + 1]), t * n - i)
        a = math.radians(360 / branches * k + R.uniform(-25, 25) + 30)
        reach = crown_r * R.uniform(0.38, 0.5)
        end = (cx + math.cos(a) * reach, cy - crown_h * 0.6, cz + math.sin(a) * reach)
        mid = base.lerp(I.Vector(end), 0.5) + I.Vector((0, 0.25 * top[1] / 4.7, 0))
        I.add("Branch", I.bm_tube([tuple(base), tuple(mid), end], (branch_r, branch_r * 0.7, branch_r * 0.4), sides=5, seed=seed + 10 + k, cap_bottom=False),
              "inc_pine_bark", 0.95)
    # the umbrella: a wide flat core, a ring of lumps round its rim a little lower, smaller lumps on top
    lr = crown_r / 3.0
    I.add("Crown", I.bm_lump((1.7 * lr, crown_h, 1.6 * lr), seed + 20, subdiv=lump_sub, noise=0.12, flat_under=0.45), "inc_pine_crown", 0.92,
          I.engine_matrix((cx, cy + 0.05, cz), (0, R.uniform(0, 360), 0)))
    for k in range(ring):
        a = 2 * math.pi * (k + R.uniform(-0.2, 0.2)) / ring
        rad = crown_r * R.uniform(0.5, 0.62)
        size = R.uniform(0.85, 1.15) * lr
        p = (cx + math.cos(a) * rad, cy - R.uniform(0.0, 0.25) * crown_h, cz + math.sin(a) * rad)
        I.add("Crown Side", I.bm_lump((1.05 * size, crown_h * R.uniform(0.8, 1.0), 0.95 * size), seed + 30 + k, subdiv=lump_sub, noise=0.18, flat_under=0.5),
              "inc_pine_crown", R.uniform(0.82, 0.96), I.engine_matrix(p, (0, math.degrees(-a) + R.uniform(-20, 20), 0)))
    for k in range(upper):
        a = 2 * math.pi * (k + R.uniform(-0.3, 0.3)) / upper + 0.4
        rad = crown_r * R.uniform(0.15, 0.36)
        size = R.uniform(0.7, 0.95) * lr
        p = (cx + math.cos(a) * rad, cy + crown_h * R.uniform(0.45, 0.7), cz + math.sin(a) * rad)
        I.add("Crown Top", I.bm_lump((size, crown_h * 0.75, size * 0.9), seed + 50 + k, subdiv=lump_sub, noise=0.18, flat_under=0.6),
              "inc_pine_crown", R.uniform(1.04, 1.15), I.engine_matrix(p, (0, R.uniform(0, 360), 0)))


def build():
    I.start()
    pine(71)
    return I.finish(NAME, views=((1.0, -1.3, 0.55), (-0.9, 1.0, 0.25)))


if __name__ == "__main__":
    build()
