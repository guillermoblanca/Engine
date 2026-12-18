# The clay age (diseno-elementos.md 3.2-3.5): the vega's clay pits, the hearth and the clay kiln, the tile table, the clay noria, the tunnel
# kiln, the irrigation channel, the wheat field it waters, the tile works (goal) and the piles of clay and tiles.
from common import P, M, part, E, wheel_parts

FIRE = {"type": "flicker", "period": 0.7, "amplitude": 0.18}

MODELS = {
    "inc_clay_pit": M("a clay pit in the vega: low mounds of raw clay around a puddle where it was dug. Footprint 3x3 m.", [
        P("Mound", "blob", "inc_clay", (0.4, 0.12, 0.2), (1.1, 0.35, 0.8), detail=2, rough=0.3, flat=-0.3),
        P("Mound Side", "blob", "inc_clay", (0, 0.08, 0), (0.55, 0.25, 0.5), count=3, layout="ring", radius=1.1, arc=220, detail=1, rough=0.35, flat=-0.3),
        P("Puddle", "blob", "inc_turquoise", (-0.9, 0.06, -0.7), (0.6, 0.05, 0.45), detail=1, rough=0.1),
    ]),
    "inc_clay_pile": M("the pile of raw clay: a mound that grows (fill 0..1: three lumps).", [
        P("Lump", "blob", "inc_clay", (0, 0.2, 0), (0.6, 0.35, 0.55), detail=2, rough=0.35, flat=-0.4, show=[0.0, 1]),
        P("Lump Two", "blob", "inc_clay", (0.35, 0.15, 0.25), (0.4, 0.28, 0.38), detail=1, rough=0.35, flat=-0.4, show=[0.34, 1]),
        P("Lump Three", "blob", "inc_clay", (-0.3, 0.14, 0.3), (0.38, 0.26, 0.35), detail=1, rough=0.35, flat=-0.4, show=[0.67, 1]),
    ], variants=1),
    "inc_tile_raw": M("one raw tile of unfired clay, 0.45 m, lying flat.", [P("Tile", "box", "inc_clay", (0, 0.015, 0), (0.22, 0.03, 0.45))]),
    "inc_tile": M("one fired terracotta tile, 0.45 m, lying flat.", [P("Tile", "box", "inc_terracotta", (0, 0.015, 0), (0.22, 0.03, 0.45))]),
    "inc_tile_pile": M("the tile pile on a board: it grows by layers of four tiles (fill 0..1: four steps).", [
        P("Board", "box", "inc_wood", (0, 0.03, 0), (1.1, 0.06, 0.6)),
    ] + [P("Tiles %d" % (k + 1), "box", "inc_terracotta", (0, 0.08 + 0.035 * k, 0), (0.22, 0.03, 0.45), count=4, layout="row", spacing=0.25, show=[k / 4.0, 1]) for k in range(4)], variants=1),
    "inc_hearth": M("hearth (3.3): a ring of limestone stones round two crossed logs.", [
        P("Stones", "blob", "inc_limestone", (0, 0.1, 0), (0.2, 0.14, 0.18), count=9, layout="ring", radius=0.6, detail=1, rough=0.3),
        P("Log", "cylinder", "inc_pine_bark", (0.35, 0.1, 0), (0.12, 0.8, 0.1), (0, 0, 90), sides=6),
        P("Log Cross", "cylinder", "inc_pine_bark", (0, 0.13, 0.35), (0.12, 0.8, 0.1), (90, 0, 0), sides=6),
        P("Embers", "blob", "inc_ember", (0, 0.06, 0), (0.3, 0.06, 0.3), detail=1, rough=0.4),
    ]),
    "inc_flame": M("a flame: two cones of fire, built on its base (it flickers).", [
        P("Flame", "cylinder", "inc_fire", (0, 0, 0), (0.34, 0.6, 0.0), sides=7),
        P("Flame Side", "cylinder", "inc_ember", (0.08, 0, 0.05), (0.22, 0.38, 0.0), sides=6, count=2, layout="ring", radius=0.12),
    ]),
    "inc_clay_kiln": M("clay kiln (3.3): a terracotta dome with a dark mouth at the front and a short chimney.", [
        P("Base", "cylinder", "inc_limestone", (0, 0, 0), (1.9, 0.3, 1.9), sides=12),
        P("Dome", "blob", "inc_terracotta", (0, 0.3, 0), (0.9, 1.0, 0.9), detail=2, rough=0.1, flat=-0.05),
        P("Mouth", "box", "inc_hollow", (0, 0.62, 0.78), (0.5, 0.45, 0.2)),
        P("Lintel", "box", "inc_limestone", (0, 0.9, 0.82), (0.66, 0.1, 0.18)),
        P("Chimney", "cylinder", "inc_terracotta", (0.1, 1.1, -0.3), (0.28, 0.6, 0.22), sides=8),
    ]),
    "inc_tile_table": M("tile table (3.3): a table at 0.95 m with the wooden mould on it, the lump of clay at the left, the raw tiles drying in a row on a board at the right, a water bucket below.", [
        P("Top", "box", "inc_wood", (0, 0.91, 0), (1.6, 0.08, 0.8)),
        P("Leg", "cylinder", "inc_pine_bark", (0, 0, 0.3), (0.1, 0.87, 0.09), sides=6, count=2, layout="row", spacing=1.4),
        P("Leg Back", "cylinder", "inc_pine_bark", (0, 0, -0.3), (0.1, 0.87, 0.09), sides=6, count=2, layout="row", spacing=1.4),
        P("Mould Rail", "box", "inc_wood", (0.1, 0.98, 0), (0.05, 0.06, 0.52), count=2, layout="row", spacing=0.28),
        P("Mould End", "box", "inc_wood", (0.1, 0.98, 0.24), (0.28, 0.06, 0.05)),
        P("Clay Lump", "blob", "inc_clay", (-0.55, 1.03, 0.0), (0.2, 0.12, 0.18), detail=1, rough=0.3),
        P("Board", "box", "inc_wood", (1.35, 0.04, 0), (0.9, 0.06, 0.6)),
        P("Raw Tile", "box", "inc_clay", (1.35, 0.09, 0), (0.18, 0.03, 0.45), count=4, layout="row", spacing=0.22),
        P("Bucket", "cylinder", "inc_wood", (-0.5, 0, 0.0), (0.32, 0.34, 0.36), sides=10),
        P("Bucket Water", "cylinder", "inc_turquoise", (-0.5, 0.3, 0.0), (0.3, 0.02, 0.3), sides=10),
    ]),
    "inc_bucket_wheel": M("clay noria (3.4): a wheel of 3 m with buckets of clay on its rim. Flat, its axle along Y.",
        wheel_parts("Noria", 1.5, 0.3, "inc_wood", rim=10, spokes=5) + [
        P("Bucket", "box", "inc_pine_bark", (0, 0, 0), (0.3, 0.32, 0.28), count=8, layout="ring", radius=1.62),
    ]),
    "inc_noria_frame": M("the noria's frame: two posts with the axle, the hopper on legs that takes the clay, the chute down to it.", [
        P("Post", "box", "inc_pine_bark", (0, 1.0, 0.35), (0.18, 2.0, 0.18)),
        P("Post Back", "box", "inc_pine_bark", (0, 1.0, -0.35), (0.18, 2.0, 0.18)),
        P("Axle", "cylinder", "inc_iron", (0, 1.75, -0.45), (0.12, 0.9, 0.12), (90, 0, 0), sides=8),
        P("Chute", "box", "inc_wood", (1.0, 2.6, 0), (1.4, 0.06, 0.4), (0, 0, -18)),
        P("Hopper", "cylinder", "inc_wood", (2.0, 1.1, 0), (0.25, 0.8, 1.0), sides=4),
        P("Hopper Clay", "blob", "inc_clay", (2.0, 1.85, 0), (0.42, 0.12, 0.42), detail=1, rough=0.3),
        P("Hopper Leg", "cylinder", "inc_pine_bark", (2.0, 0, 0.3), (0.1, 1.2, 0.09), sides=6, count=2, layout="row", spacing=0.6),
        P("Hopper Leg Back", "cylinder", "inc_pine_bark", (2.0, 0, -0.3), (0.1, 1.2, 0.09), sides=6, count=2, layout="row", spacing=0.6),
    ]),
    "inc_tunnel_kiln": M("tunnel kiln (3.4): a brick vault 4 m long with a mouth at each end, the fire glowing inside, a tall chimney; the belt runs through it.", [
        P("Base", "box", "inc_terracotta", (0, 0.35, 0), (4.0, 0.7, 1.8)),
        P("Vault", "cylinder", "inc_terracotta", (2.0, 0.7, 0), (1.8, 4.0, 1.8), (0, 0, 90), sides=12),
        P("Mouth In", "box", "inc_hollow", (-2.02, 0.85, 0), (0.06, 0.6, 0.8)),
        P("Mouth Out", "box", "inc_hollow", (2.02, 0.85, 0), (0.06, 0.6, 0.8)),
        P("Chimney", "cylinder", "inc_terracotta", (1.1, 1.4, -0.3), (0.55, 2.8, 0.42), sides=10),
        P("Chimney Cap", "cylinder", "inc_hollow", (1.1, 4.2, -0.3), (0.42, 0.05, 0.42), sides=10),
        P("Belt In", "box", "inc_hollow", (-2.7, 0.62, 0), (1.4, 0.06, 0.6)),
        P("Belt Out", "box", "inc_hollow", (2.7, 0.62, 0), (1.4, 0.06, 0.6)),
        P("Belt Leg", "cylinder", "inc_pine_bark", (0, 0, 0.25), (0.08, 0.6, 0.07), sides=6, count=2, layout="row", spacing=6.6),
        P("Belt Leg Back", "cylinder", "inc_pine_bark", (0, 0, -0.25), (0.08, 0.6, 0.07), sides=6, count=2, layout="row", spacing=6.6),
    ]),
    "inc_glow": M("the glow of a fire seen through a mouth: a flat panel of embers.", [P("Glow", "box", "inc_ember", (0, 0, 0), (0.05, 0.45, 0.6))]),
    "inc_irrigation": M("irrigation channel (3.4): a raised wooden channel 5 m on legs carrying water to the field, a spout pouring at its end, the gate frame.", [
        P("Bottom", "box", "inc_wood", (0, 1.2, 0), (5.0, 0.05, 0.45)),
        P("Side", "box", "inc_wood", (0, 1.35, 0.22), (5.0, 0.3, 0.04)),
        P("Side Back", "box", "inc_wood", (0, 1.35, -0.22), (5.0, 0.3, 0.04)),
        P("Water", "box", "inc_turquoise", (0, 1.28, 0), (5.0, 0.03, 0.38)),
        P("Leg", "cylinder", "inc_pine_bark", (0, 0, 0.2), (0.1, 1.2, 0.09), sides=6, count=3, layout="row", spacing=2.3),
        P("Leg Back", "cylinder", "inc_pine_bark", (0, 0, -0.2), (0.1, 1.2, 0.09), sides=6, count=3, layout="row", spacing=2.3),
        P("Spout", "box", "inc_wood", (2.75, 1.18, 0), (0.5, 0.05, 0.25), (0, 0, -15)),
        P("Pour", "box", "inc_turquoise", (3.0, 0.55, 0), (0.06, 1.1, 0.16)),
        P("Gate Post", "box", "inc_pine_bark", (-1.5, 1.6, 0.27), (0.08, 0.9, 0.08)),
        P("Gate Bar", "box", "inc_pine_bark", (-1.5, 2.05, 0), (0.1, 0.08, 0.6)),
    ]),
    "inc_gate": M("the channel's sluice gate: a board that rises and falls.", [P("Board", "box", "inc_wood", (0, 0, 0), (0.06, 0.35, 0.42))]),
    "inc_wheat_field": M("wheat field (3.2): a plot of tilled earth 6x4 m with rows of wheat: green shoots (fill up to 0.5), golden ears (fill over 0.5).", [
        P("Earth", "box", "inc_tilled", (0, 0.03, 0), (6.0, 0.06, 4.0)),
        P("Shoots", "box", "inc_olive", (0, 0.2, 0), (0.12, 0.3, 3.6), count=11, layout="row", spacing=0.52, show=[0.15, 0.5]),
        P("Wheat", "box", "inc_wheat", (0, 0.45, 0), (0.22, 0.8, 3.6), count=11, layout="row", spacing=0.52, show=[0.5, 1]),
    ], variants=1),
    "inc_tile_works": M("tile works (3.5, goal of the clay age): an open shed with a gabled terracotta roof and two racks of tiles drying in the sun. Footprint 5x3.5 m.", [
        P("Post", "cylinder", "inc_pine_bark", (0, 0, 1.5), (0.18, 2.3, 0.16), sides=8, count=3, layout="row", spacing=2.3),
        P("Post Back", "cylinder", "inc_pine_bark", (0, 0, -1.5), (0.18, 2.3, 0.16), sides=8, count=3, layout="row", spacing=2.3),
        P("Ridge", "box", "inc_pine_bark", (0, 3.05, 0), (5.0, 0.14, 0.14)),
        P("Roof Front", "box", "inc_terracotta", (0, 2.68, 0.85), (5.3, 0.08, 1.9), (27, 0, 0)),
        P("Roof Back", "box", "inc_terracotta", (0, 2.68, -0.85), (5.3, 0.08, 1.9), (-27, 0, 0)),
        P("Rack", "box", "inc_wood", (0, 0.6, 0.6), (4.2, 0.05, 0.6)),
        P("Rack High", "box", "inc_wood", (0, 1.1, -0.6), (4.2, 0.05, 0.6)),
        P("Tiles Low", "box", "inc_clay", (0, 0.64, 0.6), (0.2, 0.03, 0.45), count=8, layout="row", spacing=0.5),
        P("Tiles High", "box", "inc_terracotta", (0, 1.14, -0.6), (0.2, 0.03, 0.45), count=8, layout="row", spacing=0.5),
        P("Rack Leg", "box", "inc_pine_bark", (0, 0.3, 0.6), (0.06, 0.6, 0.06), count=3, layout="row", spacing=2.0),
        P("Rack Leg High", "box", "inc_pine_bark", (0, 0.55, -0.6), (0.06, 1.1, 0.06), count=3, layout="row", spacing=2.0),
    ]),
}

ELEMENTS = {
    "clay_pit": E("node", [3, 3], 0.5, [part("inc_clay_pit")], note="raw clay dug from the vega"),
    "clay_pile": E("pile", [1.4, 1.4], 0.6, [part("inc_clay_pile")]),
    "tile_pile": E("pile", [1.1, 0.6], 0.3, [part("inc_tile_pile")]),
    "hearth": E("station", [1.6, 1.6], 0.8, [part("inc_hearth"), part("inc_flame", (0, 0.08, 0), motion=FIRE)], obstacle=0.6, note="the first fire: it flickers"),
    "clay_kiln": E("station", [2.0, 2.0], 1.9, [part("inc_clay_kiln"), part("inc_glow", (0, 0.62, 0.7), (0, 90, 0), motion=dict(FIRE, amplitude=0.12, period=1.3))], obstacle=1.0, note="the tile table's firing step"),
    "tile_table": E("station", [2.4, 0.8], 1.1, [part("inc_tile_table")], obstacle=0.6),
    "clay_noria": E("machine", [4.0, 1.4], 3.3, [part("inc_noria_frame"), part("inc_bucket_wheel", (0, 1.75, -0.95), (90, 0, 0), motion={"type": "spin", "axis": [0, 1, 0], "rpm": -3})],
                    obstacle=1.6, big=True, note="layer 3: the wheel lifts the vega's clay into the hopper, slowly"),
    "tunnel_kiln": E("machine", [6.6, 1.8], 4.3, [part("inc_tunnel_kiln"), part("inc_glow", (-1.96, 0.85, 0), motion=FIRE), part("inc_glow", (1.96, 0.85, 0), motion=dict(FIRE, phase=0.4))]
                     + [part("inc_tile_raw", (-3.35, 0.65, 0), (0, 90, 0), motion={"type": "slide", "axis": [0, 0, 1], "amplitude": 1.35, "period": 4.0, "phase": ph}) for ph in (0.0, 0.5)]
                     + [part("inc_tile", (2.0, 0.65, 0), (0, 90, 0), motion={"type": "slide", "axis": [0, 0, 1], "amplitude": 1.35, "period": 4.0, "phase": ph}) for ph in (0.25, 0.75)],
                     obstacle=2.0, big=True, note="layer 2: raw tiles go in on the belt, fired ones come out; the fire glows in the mouths"),
    "irrigation": E("machine", [5.6, 0.8], 2.2, [part("inc_irrigation"), part("inc_gate", (-1.5, 1.45, 0), motion={"type": "press", "axis": [0, 1, 0], "amplitude": 0.25, "period": 5.0})],
                    obstacle=0.0, note="layer 3: the water reaches the field on its own; the gate opens and shuts"),
    "wheat_field": E("prop", [6, 4], 0.9, [part("inc_wheat_field")], note="sown, shoots, ripe: the fill"),
    "tile_works": E("building", [5.2, 3.6], 3.2, [part("inc_tile_works")], obstacle=1.6, big=True, note="goal of the clay age"),
}

LAYOUT = [
    ("hearth", "islet", -1.0, 10.5, 0, 1.0),
    # the vega: clay pits and olives to the east, the kilns and the tile table, the field and its channel to the west, the noria by the water
    ("clay_pit", "vega", 36.0, 12.0, 0, 1.0), ("clay_pit", "vega", 40.0, 4.0, 70, 1.2), ("clay_pit", "vega", 38.0, -6.0, 140, 0.9),
    ("clay_pile", "vega", 33.5, 16.0, 0, 1.0, 0.7), ("tile_table", "vega", 31.0, 20.0, -55, 1.0), ("clay_kiln", "vega", 27.0, 25.5, -40, 1.0),
    ("tile_pile", "vega", 33.5, 22.5, -55, 1.0, 0.6), ("tunnel_kiln", "vega", 20.0, 34.0, -30, 1.0), ("clay_noria", "vega", 37.0, -14.0, -110, 1.0),
    ("olive", "vega", 30.0, -24.0, 10, 1.1), ("olive", "vega", 24.0, -31.0, 80, 0.9), ("olive", "vega", 31.0, 21.0, 150, 1.0), ("olive", "vega", 12.0, 38.0, 220, 1.05),
    ("wheat_field", "vega", -30.0, -24.0, 50, 1.0, 1.0), ("wheat_field", "vega", -37.0, -14.0, 70, 1.0, 0.3), ("irrigation", "vega", -25.0, -31.5, 50, 1.0),
    ("tile_works", "vega", -38.0, 12.0, 110, 1.0), ("shrub", "vega", -10.0, 38.0, 0, 1.0), ("cypress", "vega", -34.0, 20.0, 0, 1.0),
]
