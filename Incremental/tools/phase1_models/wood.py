# Islet and the wood age (diseno-elementos.md 3.1-3.5, in order of appearance): nodes, piles, the two benches, the wood machines, the shed.
from common import P, M, part, E, wheel_parts

MODELS = {
    "inc_pine": M("stone pine (pino pinonero): a leaning trunk of 5 m with presence, two branches, a thick umbrella crown (a wide top and a ring of lobes under it). Footprint 1x1 m, origin at the base.", [
        P("Trunk", "cylinder", "inc_pine_bark", rot=(0, 0, 8), size=(0.55, 5.0, 0.32), sides=10, bend=0.12),
        P("Branch", "cylinder", "inc_pine_bark", (-0.55, 3.8, 0), (0.2, 1.6, 0.1), (0, 0, 40), sides=7),
        P("Branch Back", "cylinder", "inc_pine_bark", (-0.6, 4.0, 0), (0.16, 1.3, 0.08), (35, 0, -25), sides=7),
        P("Crown", "blob", "inc_pine_crown", (-0.75, 5.35, 0), (2.7, 0.95, 2.6), detail=2, rough=0.25),
        P("Crown Side", "blob", "inc_pine_crown", (-0.75, 5.0, 0), (1.5, 0.75, 1.5), count=5, radius=1.9, detail=2, rough=0.3, jitter=0.4),
    ]),
    "inc_pine_sprout": M("a planted pine seed: a thin stem with a tuft of needles, 0.5 m.", [
        P("Stem", "cylinder", "inc_pine_bark", size=(0.05, 0.4, 0.03), sides=6),
        P("Tuft", "blob", "inc_pine_crown", (0, 0.42, 0), (0.22, 0.16, 0.22), detail=1, rough=0.3),
    ]),
    "inc_pine_young": M("a young pine, 2 m: not yet to be felled, a small umbrella starting.", [
        P("Trunk", "cylinder", "inc_pine_bark", size=(0.16, 1.7, 0.1), sides=7, bend=0.08),
        P("Crown", "blob", "inc_pine_crown", (0, 1.8, 0), (0.95, 0.5, 0.95), detail=2, rough=0.3),
        P("Crown Side", "blob", "inc_pine_crown", (0, 1.6, 0), (0.5, 0.35, 0.5), count=3, radius=0.6, detail=1, rough=0.3, jitter=0.3),
    ]),
    "inc_hand": M("the player's hand in first person (instrucciones 6: a rigid piece, animated by curves): a forearm and a fist, origin at the wrist, the fist toward -Z.", [
        P("Forearm", "cylinder", "inc_skin", (0, 0, 0.32), (0.085, 0.36, 0.07), (90, 0, 0), sides=8),
        P("Fist", "box", "inc_skin", (0, 0.0, -0.06), (0.1, 0.09, 0.12)),
        P("Thumb", "box", "inc_skin", (-0.055, 0.025, -0.07), (0.03, 0.03, 0.08)),
    ]),
    "inc_chip_wood": M("a wood chip flying off a strike.", [
        P("Chip", "box", "inc_wood", size=(0.07, 0.025, 0.04)),
    ]),
    "inc_chip_stone": M("a stone chip flying off a strike.", [
        P("Chip", "box", "inc_flint", size=(0.05, 0.04, 0.05)),
    ]),
    "inc_stump": M("a felled pine's stump with its cut face up.", [
        P("Stump", "cylinder", "inc_pine_bark", size=(0.42, 0.38, 0.38), sides=9),
        P("Cut", "cylinder", "inc_wood", (0, 0.38, 0), (0.36, 0.02, 0.36), sides=9),
    ]),
    "inc_log": M("one log of 1.4 m lying along Z, light end grain at both ends (a felled pine gives one).", [
        P("Bark", "cylinder", "inc_pine_bark", (0, 0.15, -0.7), (0.3, 1.4, 0.28), (90, 0, 0), sides=8),
        P("Ends", "cylinder", "inc_wood", (0, 0.15, -0.71), (0.25, 1.42, 0.23), (90, 0, 0), sides=8),
    ]),
    "inc_sell_box": M("the sell box (venta): a plank crate on short legs, its lid ajar, a post with a round copper sign of a coin, a small pile of coins on the lid.", [
        P("Crate", "box", "inc_wood", (0, 0.45, 0), (1.1, 0.6, 0.8)),
        P("Band", "box", "inc_pine_bark", (0, 0.45, 0), (1.12, 0.08, 0.82)),
        P("Leg", "box", "inc_pine_bark", (0, 0.08, 0.32), (0.1, 0.16, 0.1), count=2, layout="row", spacing=0.9),
        P("Leg Back", "box", "inc_pine_bark", (0, 0.08, -0.32), (0.1, 0.16, 0.1), count=2, layout="row", spacing=0.9),
        P("Lid", "box", "inc_wood", (0, 0.8, -0.18), (1.1, 0.06, 0.5), (-18, 0, 0)),
        P("Post", "cylinder", "inc_pine_bark", (0.65, 0, 0.3), (0.06, 1.55, 0.06), sides=6),
        P("Sign", "cylinder", "inc_copper", (0.65, 1.45, 0.36), (0.26, 0.04, 0.26), (90, 0, 0), sides=12),
        P("Coins", "cylinder", "inc_copper", (-0.25, 0.79, 0.15), (0.07, 0.02, 0.07), sides=8, count=3, layout="row", spacing=0.16),
    ]),
    "inc_olive": M("olive: short twisted trunk of two leaning cylinders, a silvery olive-green crown. Not felled. Footprint 3x3 m.", [
        P("Trunk", "cylinder", "inc_pine_bark", size=(0.34, 1.4, 0.22), rot=(0, 0, -14), sides=8, bend=0.15),
        P("Trunk Twist", "cylinder", "inc_pine_bark", (0.08, 0, 0.05), (0.24, 1.6, 0.14), (12, 40, 18), sides=7, bend=0.1),
        P("Crown", "blob", "inc_olive", (0, 2.25, 0), (1.45, 0.85, 1.3), detail=2, rough=0.35),
        P("Crown Side", "blob", "inc_olive", (0, 2.0, 0), (0.8, 0.6, 0.8), count=3, radius=0.95, detail=2, rough=0.35, jitter=0.4),
    ]),
    "inc_cypress": M("cypress: a tall narrow spindle of dark green, 6 m; it marks the important places (house, lighthouse).", [
        P("Trunk", "cylinder", "inc_pine_bark", size=(0.2, 0.7, 0.16), sides=7),
        P("Body", "blob", "inc_cypress", (0, 2.9, 0), (0.62, 2.5, 0.62), detail=2, rough=0.15),
        P("Tip", "cylinder", "inc_cypress", (0, 4.6, 0), (0.62, 1.5, 0.0), sides=9),
    ]),
    "inc_shrub": M("lentisk and esparto: a low olive-green blob and tufts of dry grass blades. Gives fibre.", [
        P("Bush", "blob", "inc_olive", (0, 0.22, 0), (0.6, 0.35, 0.5), detail=2, rough=0.35, flat=-0.4),
        P("Bush Side", "blob", "inc_olive", (0, 0.15, 0), (0.32, 0.25, 0.3), count=2, radius=0.5, detail=1, rough=0.3, flat=-0.4),
        P("Esparto", "blade", "inc_dry_grass", size=(0.09, 0.75, 0.3), count=12, layout="scatter", radius=0.75, jitter=0.6),
    ]),
    "inc_rock": M("limestone outcrop: four flattened blobs stacked. Footprint 2x2 m.", [
        P("Base", "blob", "inc_limestone", (0, 0.35, 0), (1.1, 0.6, 0.9), detail=2, rough=0.35),
        P("Top", "blob", "inc_limestone", (0.2, 0.85, -0.1), (0.7, 0.45, 0.6), detail=2, rough=0.35),
        P("Side", "blob", "inc_limestone", (0, 0.2, 0), (0.45, 0.3, 0.4), count=2, radius=1.0, detail=1, rough=0.3),
    ]),
    "inc_cliff": M("a limestone cliff face: six flattened blobs stacked in steps, 3 m high. Footprint 4x3 m.", [
        P("Base", "blob", "inc_limestone", (0, 0.7, 0), (2.0, 0.9, 1.4), detail=2, rough=0.3, flat=-0.6),
        P("Middle", "blob", "inc_limestone", (-0.3, 1.8, -0.2), (1.6, 0.75, 1.15), detail=2, rough=0.3),
        P("Top", "blob", "inc_limestone", (0.2, 2.6, -0.35), (1.1, 0.55, 0.85), detail=2, rough=0.3),
        P("Fallen", "blob", "inc_limestone", (0, 0.3, 0), (0.7, 0.45, 0.6), count=3, radius=1.7, arc=180, detail=1, rough=0.35, jitter=0.3),
    ]),
    "inc_pile_marker": M("the marked clearing where the first logs are dropped (GDD 8, 0:00-1:00): a ring of small stones on the ground. Footprint 2.4x2.4 m.", [
        P("Stones", "blob", "inc_limestone", (0, 0.06, 0), (0.14, 0.09, 0.12), count=12, radius=1.2, detail=1, rough=0.3),
    ]),
    "inc_log_pile": M("the log pile: the pile is the counter in the world (3.5), one more log for every few (fill 0..1).", [
        P("Log", "cylinder", "inc_pine_bark", (0, 0.15, -0.7), (0.3, 1.4, 0.28), (90, 0, 0), sides=8, count=12, layout="stack", columns=4, spacing=0.31, show=[0, 1], progressive=True),
        P("Log Ends", "cylinder", "inc_wood", (0, 0.15, -0.71), (0.25, 1.42, 0.23), (90, 0, 0), sides=8, count=12, layout="stack", columns=4, spacing=0.31, show=[0, 1], progressive=True),
    ], variants=1),
    "inc_plank_pile": M("the plank pile on two bearers: it grows by layers of four planks (fill 0..1: five steps).", [
        P("Bearer", "box", "inc_pine_bark", (0, 0.05, -0.6), (1.1, 0.1, 0.1)),
        P("Bearer Back", "box", "inc_pine_bark", (0, 0.05, 0.6), (1.1, 0.1, 0.1)),
    ] + [P("Planks %d" % (k + 1), "box", "inc_wood", (0, 0.12 + 0.045 * k, 0), (0.2, 0.04, 1.8), count=4, layout="row", spacing=0.23, show=[k / 5.0, 1]) for k in range(5)] + [
    ], variants=1),
    "inc_workbench": M("workbench (3.3): a plank top 1.8x0.8 m at 0.95 m on log legs, a shelf below, the saw and mallet resting on it; the log comes in on the left, the planks go out on the right.", [
        P("Top", "box", "inc_wood", (0, 0.91, 0), (1.8, 0.08, 0.8)),
        P("Leg Front", "cylinder", "inc_pine_bark", (0, 0, 0.3), (0.12, 0.87, 0.11), sides=7, count=2, layout="row", spacing=1.5),
        P("Leg Back", "cylinder", "inc_pine_bark", (0, 0, -0.3), (0.12, 0.87, 0.11), sides=7, count=2, layout="row", spacing=1.5),
        P("Shelf", "box", "inc_wood", (0, 0.25, 0), (1.55, 0.04, 0.6)),
        P("Saw Blade", "box", "inc_iron", (0.15, 0.96, 0.18), (0.55, 0.01, 0.13), (0, 12, 0)),
        P("Saw Handle", "box", "inc_pine_bark", (-0.17, 0.98, 0.25), (0.12, 0.04, 0.1), (0, 12, 0)),
        P("Mallet Head", "box", "inc_wood", (0.3, 1.0, -0.2), (0.2, 0.09, 0.09)),
        P("Mallet Handle", "cylinder", "inc_pine_bark", (0.3, 0.98, -0.2), (0.03, 0.32, 0.03), (90, 30, 0), sides=6),
        P("Log In", "cylinder", "inc_pine_bark", (-0.5, 1.07, 0.0), (0.24, 0.9, 0.22), (0, 0, 90), sides=8),
        P("Planks Out", "box", "inc_wood", (0.6, 0.29, 0), (0.5, 0.03, 0.2), count=3, layout="stack", columns=1, spacing=0.035),
    ]),
    "inc_sawhorse": M("saw bench (3.3): a sawhorse of two crossed pairs of legs, a beam and the log resting on it.", [
        P("Beam", "box", "inc_wood", (0, 0.8, 0), (2.0, 0.1, 0.12)),
        P("Leg", "cylinder", "inc_pine_bark", (0, 0, 0.32), (0.09, 1.0, 0.08), (-20, 0, 0), sides=6, count=2, layout="row", spacing=1.6),
        P("Leg Back", "cylinder", "inc_pine_bark", (0, 0, -0.32), (0.09, 1.0, 0.08), (20, 0, 0), sides=6, count=2, layout="row", spacing=1.6),
        P("Log", "cylinder", "inc_pine_bark", (1.0, 1.0, 0), (0.3, 2.0, 0.28), (0, 0, 90), sides=8),
        P("Log End", "cylinder", "inc_wood", (1.01, 1.0, 0), (0.25, 2.02, 0.23), (0, 0, 90), sides=8),
    ]),
    "inc_frame_saw": M("the frame saw that moves with each stroke: the blade under, two uprights, the top bar and the tension cord. Built around its centre.", [
        P("Blade", "box", "inc_iron", (0, 0, 0), (0.95, 0.07, 0.01)),
        P("Upright", "box", "inc_wood", (0, 0.25, 0), (0.04, 0.6, 0.04), count=2, layout="row", spacing=0.9),
        P("Bar", "box", "inc_wood", (0, 0.3, 0), (0.86, 0.04, 0.04)),
    ]),
    "inc_treadle_wheel": M("the improved bench's flywheel, 1 m across, turned by a treadle: a solid disc with three dark spokes that show it turning. Flat, its axle along Y.", [
        P("Disc", "cylinder", "inc_wood", (0, -0.04, 0), (1.0, 0.08, 1.0), sides=14),
        P("Spoke", "box", "inc_pine_bark", (0, 0.045, 0), (0.45, 0.012, 0.06), count=3, layout="ring", radius=0.24),
        P("Hub", "cylinder", "inc_iron", (0, -0.08, 0), (0.14, 0.16, 0.14), sides=8),
    ]),
    "inc_wheel_frame": M("the frame that holds a wheel's axle: two posts and a cross piece.", [
        P("Post", "box", "inc_pine_bark", (0, 0.55, -0.12), (0.1, 1.1, 0.08)),
        P("Post Back", "box", "inc_pine_bark", (0, 0.55, 0.12), (0.1, 1.1, 0.08)),
    ]),
    "inc_water_wheel": M("water saw (3.4): the vertical water wheel of 2.4 m: rim, spokes and paddles. Flat, its axle along Y.", wheel_parts("Wheel", 1.2, 0.35, "inc_wood", rim=10, spokes=5, paddles=8, paddle_material="inc_pine_bark")),
    "inc_circular_blade": M("the water saw's circular blade, 0.8 m: a thin iron disc and its hub. Flat, its axle along Y.", [
        P("Disc", "cylinder", "inc_iron", (0, -0.005, 0), (0.8, 0.01, 0.8), sides=18),
        P("Hub", "cylinder", "inc_wood", (0, -0.04, 0), (0.12, 0.08, 0.12), sides=8),
    ]),
    "inc_water_saw_frame": M("water saw (3.4): the mill's frame by the water: two posts carrying the wheel's axle, the chute of water over the wheel, the saw table with its log, the belt house.", [
        P("Post", "box", "inc_pine_bark", (-1.6, 0.9, 0.1), (0.18, 1.8, 0.18)),
        P("Axle", "cylinder", "inc_iron", (-1.6, 1.3, -1.5), (0.12, 1.7, 0.12), (90, 0, 0), sides=8),
        P("Chute", "box", "inc_wood", (-2.2, 2.75, -0.65), (1.6, 0.08, 0.5), (0, 0, -8)),
        P("Chute Water", "box", "inc_turquoise", (-2.2, 2.8, -0.65), (1.5, 0.03, 0.38), (0, 0, -8)),
        P("Chute Leg", "cylinder", "inc_pine_bark", (-2.9, 0, -0.65), (0.12, 2.7, 0.11), sides=6),
        P("Table", "box", "inc_wood", (0.9, 0.88, 0), (2.4, 0.08, 0.9)),
        P("Table Leg", "cylinder", "inc_pine_bark", (0.9, 0, 0.35), (0.12, 0.84, 0.11), sides=6, count=2, layout="row", spacing=2.2),
        P("Table Leg Back", "cylinder", "inc_pine_bark", (0.9, 0, -0.35), (0.12, 0.84, 0.11), sides=6, count=2, layout="row", spacing=2.2),
        P("Belt House", "box", "inc_wood", (-0.9, 1.0, 0.75), (1.4, 0.5, 0.25)),
        P("Log", "cylinder", "inc_pine_bark", (2.0, 1.07, 0.2), (0.3, 1.8, 0.28), (0, 0, 90), sides=8),
    ]),
    "inc_flume_trough": M("log flume (3.4): a trough of planks 6 m long on legs, water running in it.", [
        P("Bottom", "box", "inc_wood", (0, 0.62, 0), (6.0, 0.05, 0.55)),
        P("Side", "box", "inc_wood", (0, 0.8, 0.27), (6.0, 0.32, 0.04)),
        P("Side Back", "box", "inc_wood", (0, 0.8, -0.27), (6.0, 0.32, 0.04)),
        P("Water", "box", "inc_turquoise", (0, 0.7, 0), (6.0, 0.03, 0.48)),
        P("Leg", "cylinder", "inc_pine_bark", (0, 0, 0.25), (0.1, 0.62, 0.09), sides=6, count=4, layout="row", spacing=1.8),
        P("Leg Back", "cylinder", "inc_pine_bark", (0, 0, -0.25), (0.1, 0.62, 0.09), sides=6, count=4, layout="row", spacing=1.8),
    ]),
    "inc_shed": M("shed (3.5, goal of the wood age): a frame of logs under a roof of planks, open at the front, a low back wall of planks. Footprint 4x3 m.", [
        P("Post Front", "cylinder", "inc_pine_bark", (0, 0, 1.3), (0.18, 2.6, 0.16), sides=8, count=2, layout="row", spacing=3.6),
        P("Post Back", "cylinder", "inc_pine_bark", (0, 0, -1.3), (0.18, 2.1, 0.16), sides=8, count=2, layout="row", spacing=3.6),
        P("Beam Front", "box", "inc_pine_bark", (0, 2.6, 1.3), (3.9, 0.16, 0.16)),
        P("Beam Back", "box", "inc_pine_bark", (0, 2.1, -1.3), (3.9, 0.16, 0.16)),
        P("Rafter", "box", "inc_pine_bark", (0, 2.42, 0), (0.12, 0.1, 3.1), (-9.5, 0, 0), count=3, layout="row", spacing=1.8),
        P("Roof Plank", "box", "inc_wood", (0, 2.52, 0), (0.39, 0.04, 3.4), (-9.5, 0, 0), count=10, layout="row", spacing=0.42),
        P("Back Wall", "box", "inc_wood", (0, 0.6, -1.32), (3.6, 1.2, 0.05)),
        P("Back Wall Seam", "box", "inc_pine_bark", (0, 0.6, -1.29), (0.04, 1.2, 0.02), count=3, layout="row", spacing=1.2),
    ]),
}

SHUTTLE = {"type": "shuttle", "axis": [1, 0, 0], "amplitude": 0.22, "period": 0.9}

ELEMENTS = {
    "pine": E("node", [1, 1], 6.0, [part("inc_pine")], obstacle=0.35, note="the protagonist tree: health 30, felled it gives 1 log and 1 seed and leaves its stump (hands.json)"),
    "pine_big": E("node", [1.4, 1.4], 8.0, [part("inc_pine")], obstacle=0.5, note="a big pine: health 75, 2 logs (hands.json); placed at scale 1.3-1.5. A few on the shelf's high rim, most in the forest"),
    "sell_box": E("station", [1.2, 0.9], 1.6, [part("inc_sell_box")], obstacle=0.6, note="the sell box by the house: wood in, coins out (economy.json sale)"),
    "pine_felled": E("node", [3, 2], 0.5, [part("inc_stump", (1.2, 0, 0)), part("inc_log", (-0.3, 0, -0.5), (0, 80, 0))], note="a pine just felled: its stump and its log"),
    "pine_stump": E("node", [1, 1], 0.4, [part("inc_stump")], note="what a felled pine leaves: plant a seed on it"),
    "pine_sprout": E("node", [1, 1], 0.5, [part("inc_pine_sprout")], note="a planted seed (hands.json plant)"),
    "pine_young": E("node", [1, 1], 2.2, [part("inc_pine_young")], obstacle=0.2, note="growing, not yet to be felled"),
    "log_lying": E("node", [1.4, 0.4], 0.3, [part("inc_log")], note="the log of a felled pine, waiting to be carried down"),
    "olive": E("node", [3, 3], 3.2, [part("inc_olive")], obstacle=0.3),
    "cypress": E("node", [1, 1], 6.1, [part("inc_cypress")], obstacle=0.3),
    "shrub": E("node", [1.5, 1.5], 0.8, [part("inc_shrub")]),
    "rock": E("node", [2, 2], 1.3, [part("inc_rock")], obstacle=1.0),
    "cliff": E("node", [4, 3], 3.2, [part("inc_cliff")], obstacle=1.8),
    "pile_marker": E("prop", [2.4, 2.4], 0.2, [part("inc_pile_marker")]),
    "log_pile": E("pile", [1.4, 1.4], 1.2, [part("inc_log_pile")]),
    "plank_pile": E("pile", [1.2, 1.8], 0.5, [part("inc_plank_pile")]),
    "workbench": E("station", [1.8, 0.8], 1.1, [part("inc_workbench")], obstacle=0.6),
    "saw_bench": E("station", [2.2, 1.0], 1.6, [part("inc_sawhorse"), part("inc_frame_saw", (0.0, 1.05, 0.22), motion=SHUTTLE)], obstacle=0.7, note="the frame saw rocks to and fro (each click a stroke in phase 2)"),
    "better_saw_bench": E("machine", [2.8, 1.4], 1.6, [part("inc_sawhorse"), part("inc_frame_saw", (0.0, 1.05, 0.22), motion=dict(SHUTTLE, period=0.6)),
                                                     part("inc_wheel_frame", (-1.25, 0, 0.0)), part("inc_treadle_wheel", (-1.25, 0.95, 0.0), (90, 0, 0), motion={"type": "spin", "axis": [0, 1, 0], "rpm": 40})],
                          obstacle=0.8, note="layer 1: the saw keeps going between strokes (a flywheel turned by a treadle)"),
    "water_saw": E("machine", [5.5, 2.4], 3.2, [part("inc_water_saw_frame"), part("inc_water_wheel", (-1.6, 1.3, -0.65), (90, 0, 0), motion={"type": "spin", "axis": [0, 1, 0], "rpm": -7}),
                                              part("inc_circular_blade", (1.0, 0.92, 0.0), (90, 0, 0), motion={"type": "spin", "axis": [0, 1, 0], "rpm": 150})],
                   obstacle=1.8, big=True, note="layer 2: the wheel turns in the chute's water, the blade saws on its own"),
    "log_flume": E("machine", [6.2, 0.8], 1.1, [part("inc_flume_trough")] + [part("inc_log", (-3.0, 0.64, 0), (0, 90, 0), motion={"type": "slide", "axis": [0, 0, 1], "amplitude": 6.0, "period": 7.5, "phase": ph}) for ph in (0.0, 0.33, 0.66)],
                   obstacle=0.0, note="layer 3: the logs float down to the saw on their own"),
    "shed": E("building", [4.2, 3.0], 2.8, [part("inc_shed")], obstacle=1.4, big=True, note="goal of the wood age"),
}
