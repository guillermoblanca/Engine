"""inc_wheelbarrow: a wooden wheelbarrow of the reference: a splayed tray of boards on two long shafts that run from the wheel's axle at
the front (+z) back to the handles, two legs, a spoked wooden wheel with an iron tyre, a heap of clay in the tray. Replaces the primitive
one for one: 0.8 x 1.6 m (the handles out to ~2 m), 0.8 m high."""
import math, pathlib, sys
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[1]))
import importlib, incmodel as I
importlib.reload(I)

NAME = "inc_wheelbarrow"


def build():
    I.start()
    R = I.rng(47)
    WZ, WY, WR = 0.6, 0.22, 0.22
    # shafts: from the axle to the handles, falling a little toward the back
    for sx in (-1, 1):
        I.beam("Shaft", "inc_pine_bark", (sx * 0.16, WY, WZ), (sx * 0.27, 0.6, -1.25), 0.05, 0.06, shade=R.uniform(0.9, 1.05))
        I.beam("Leg", "inc_pine_bark", (sx * 0.24, 0.5, -0.6), (sx * 0.26, 0.0, -0.62), 0.05, shade=0.9)
        I.beam("Grip", "inc_pine_bark", (sx * 0.27, 0.6, -1.08), (sx * 0.28, 0.62, -1.3), 0.04, shade=0.75)
    # the tray: a floor and four splayed sides of boards
    I.plank("Tray Floor", "inc_wood", (0, 0.44, -0.05), (0.46, 0.03, 0.8), (0, 0, 0), 0.85)
    for sx in (-1, 1):
        for k in range(2):
            I.plank("Tray Side", "inc_wood", (sx * (0.28 + 0.035 * k), 0.5 + 0.12 * k, -0.08), (0.025, 0.12, 0.9 + 0.08 * k), (0, 0, -sx * 22), R.uniform(0.88, 1.1))
    for k in range(2):
        I.plank("Tray Front", "inc_wood", (0, 0.5 + 0.12 * k, 0.37 + 0.06 * k), (0.62 + 0.08 * k, 0.12, 0.025), (35, 0, 0), R.uniform(0.88, 1.1))
        I.plank("Tray Back", "inc_wood", (0, 0.5 + 0.12 * k, -0.5 - 0.03 * k), (0.6 + 0.08 * k, 0.12, 0.025), (-15, 0, 0), R.uniform(0.88, 1.1))
    I.add("Load", I.bm_lump((0.27, 0.12, 0.36), 47, subdiv=2, noise=0.2, flat_under=0.3), "inc_clay", 1.0, I.engine_matrix((0, 0.6, -0.05)))
    # the wheel: a rim of wood with an iron tyre, six spokes, the hub on an axle across the shafts
    wm = I.engine_matrix((0, WY, WZ), (0, 0, 90))
    I.add("Tyre", I.bm_ring(WR, 0.03, 16, width=0.07), "inc_iron", 1.0, wm)
    I.add("Rim", I.bm_ring(WR - 0.035, 0.045, 16, width=0.06), "inc_wood", 0.85, wm)
    for k in range(6):
        a = math.pi * k / 3
        I.beam("Spoke", "inc_wood", (0, WY, WZ), (0, WY + math.sin(a) * (WR - 0.05), WZ + math.cos(a) * (WR - 0.05)), 0.03, shade=0.9)
    I.add("Hub", I.bm_cyl(0.05, 0.05, 0.12, 8, axis="x"), "inc_pine_bark", 0.8, I.engine_matrix((-0.06, WY, WZ)))
    I.add("Axle", I.bm_cyl(0.015, 0.015, 0.36, 6, axis="x"), "inc_iron", 1.0, I.engine_matrix((-0.18, WY, WZ)))
    return I.finish(NAME, views=((1.0, -1.0, 0.6), (-1.0, 0.8, 0.5)))


if __name__ == "__main__":
    build()
