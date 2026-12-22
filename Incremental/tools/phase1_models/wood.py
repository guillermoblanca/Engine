# Islet and the wood age (diseno-elementos.md 3.1-3.5, in order of appearance): nodes, piles, the two benches, the wood machines, the shed.
from common import P, M, K, part, E, wheel_parts

# the automatons' right shoulder (Incremental/tools/blender/incbot.py SHOULDER): the pivot of their arm models
SHOULDER = (-0.27, 0.68, 0.0)

MODELS = {
    "inc_pine": M("stone pine (pino pinonero, Blender model): a leaning bowed trunk with faceted bark, three branches opening under a flat umbrella crown of faceted lumps in shades of the crown green. Footprint 1x1 m, origin at the base.", [
        K("Pine", "inc_pine", "inc_pine_crown"),
    ]),
    "inc_pine_sprout": M("a planted pine seed (Blender model): a thin stem with three tufts of needles, 0.5 m.", [
        K("Sprout", "inc_pine_sprout", "inc_pine_crown"),
    ]),
    "inc_pine_young": M("a young pine, 2 m (Blender model): a thin bowed trunk, a small umbrella starting.", [
        K("Young Pine", "inc_pine_young", "inc_pine_crown"),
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
    "inc_log": M("one log of 1.4 m lying along Z (Blender model): faceted bark, light end grain with a darker heart at both ends (a felled pine gives one).", [
        K("Log", "inc_log", "inc_pine_bark"),
    ]),
    "inc_helper_bot": M("a small wooden automaton, 1.2 m: a barrel body on two cart wheels, a box head with one round copper eye, two plank arms reaching forward, a brass winding key on its back.", [
        P("Body", "cylinder", "inc_wood", (0, 0.35, 0), (0.5, 0.6, 0.5), sides=8),
        P("Band", "cylinder", "inc_pine_bark", (0, 0.6, 0), (0.54, 0.06, 0.54), sides=8),
        P("Wheel", "cylinder", "inc_pine_bark", (0, 0.22, 0), (0.44, 0.1, 0.44), (0, 0, 90), sides=10, count=2, layout="row", spacing=0.62),
        P("Head", "box", "inc_pine_bark", (0, 1.08, 0), (0.38, 0.3, 0.34)),
        P("Eye", "cylinder", "inc_copper", (0, 1.1, 0.16), (0.13, 0.05, 0.13), (90, 0, 0), sides=8),
        P("Arm", "box", "inc_wood", (0, 0.72, 0.2), (0.08, 0.08, 0.42), count=2, layout="row", spacing=0.64),
        P("Key", "box", "inc_copper", (0, 0.85, -0.32), (0.04, 0.18, 0.14)),
    ]),
    "inc_bot_porter": M("the porter automaton (Blender model, incbot.py): a wooden puppet with a big head, two copper lens eyes, a barrel body with copper hoops and a winding key, stubby legs; blue: a flat cap and a wicker back-basket on leather straps, the load drawn in its mouth. Its right arm is inc_bot_porter_arm.", [
        K("Bot", "inc_bot_porter", "inc_wood"),
    ]),
    "inc_bot_porter_arm": M("the porter automaton's right arm with what it holds (Blender model, incbot.py), its origin at the shoulder pivot: the element draws it still; a motion on its part would swing it.", [
        K("Arm", "inc_bot_porter_arm", "inc_wood"),
    ]),
    "inc_bot_mason": M("the mason automaton (Blender model, incbot.py): a wooden puppet with a big head, two copper lens eyes, a barrel body with copper hoops and a winding key, stubby legs; white: a round limestone cap, an apron and an iron sledge on its shoulder. Its right arm is inc_bot_mason_arm.", [
        K("Bot", "inc_bot_mason", "inc_wood"),
    ]),
    "inc_bot_mason_arm": M("the mason automaton's right arm with what it holds (Blender model, incbot.py), its origin at the shoulder pivot: the element draws it still; a motion on its part would swing it.", [
        K("Arm", "inc_bot_mason_arm", "inc_wood"),
    ]),
    "inc_bot_sawyer": M("the sawyer automaton (Blender model, incbot.py): a wooden puppet with a big head, two copper lens eyes, a barrel body with copper hoops and a winding key, stubby legs; magenta: a cocked beret and a frame saw in its hand. Its right arm is inc_bot_sawyer_arm.", [
        K("Bot", "inc_bot_sawyer", "inc_wood"),
    ]),
    "inc_bot_sawyer_arm": M("the sawyer automaton's right arm with what it holds (Blender model, incbot.py), its origin at the shoulder pivot: the element draws it still; a motion on its part would swing it.", [
        K("Arm", "inc_bot_sawyer_arm", "inc_wood"),
    ]),
    "inc_bot_feller": M("the feller automaton (Blender model, incbot.py): a wooden puppet with a big head, two copper lens eyes, a barrel body with copper hoops and a winding key, stubby legs; green: a pointed hood, a belt and a felling axe on its shoulder. Its right arm is inc_bot_feller_arm.", [
        K("Bot", "inc_bot_feller", "inc_wood"),
    ]),
    "inc_bot_feller_arm": M("the feller automaton's right arm with what it holds (Blender model, incbot.py), its origin at the shoulder pivot: the element draws it still; a motion on its part would swing it.", [
        K("Arm", "inc_bot_feller_arm", "inc_wood"),
    ]),
    "inc_planer": M("a planing bench, 2.4 m (Blender model): a long thick top on four squared legs with stretchers, a stop block, a plank half planed, a wooden plane and curls of shavings.", [
        K("Planer", "inc_planer", "inc_wood"),
    ]),
    "inc_hand_saw": M("a panel hand saw (Blender model, inctools.py): a closed wooden grip round the fist, a tapering bright blade, its teeth toward -X; the handle along +Y from the origin, y 0.22 in the fist.", [
        K("Hand Saw", "inc_hand_saw", "inc_wood"),
    ]),
    "inc_chute_hopper": M("the log chute's mouth (Blender model): a slanted trough of boards closed at its high end on a log trestle at the shelf, open toward the cove (local -Z), a log waiting in it, a sign.", [
        K("Chute", "inc_chute_hopper", "inc_wood"),
    ]),
    "inc_chute_segment": M("one 2 m piece of the log chute's trough, along Z, origin at its middle bottom.", [
        P("Bottom", "box", "inc_wood", (0, 0.04, 0), (0.8, 0.08, 2.05)),
        P("Side", "box", "inc_wood", (0, 0.2, 0), (0.06, 0.3, 2.05), count=2, layout="row", spacing=0.78),
        P("Post", "cylinder", "inc_pine_bark", (0, -0.6, 0), (0.06, 0.6, 0.06), sides=5),
    ]),
    "inc_sell_box": M("the sell box (venta, Blender model): a crate of boards on corner battens, its lid ajar, a post with a round copper sign of a coin, coins on the lid.", [
        K("Sell Box", "inc_sell_box", "inc_wood"),
    ]),
    "inc_olive": M("olive (Blender model): a short gnarled bole splitting into three twisted limbs, a round clumpy silvery crown of faceted lumps. Not felled. Footprint 3x3 m.", [
        K("Olive", "inc_olive", "inc_olive"),
    ]),
    "inc_cypress": M("cypress (Blender model): a tall narrow spindle of faceted dark green lumps, 6 m; it marks the important places (house, lighthouse).", [
        K("Cypress", "inc_cypress", "inc_cypress"),
    ]),
    "inc_shrub": M("lentisk and esparto: a low olive-green blob and tufts of dry grass blades. Gives fibre.", [
        P("Bush", "blob", "inc_olive", (0, 0.22, 0), (0.6, 0.35, 0.5), detail=2, rough=0.35, flat=-0.4),
        P("Bush Side", "blob", "inc_olive", (0, 0.15, 0), (0.32, 0.25, 0.3), count=2, radius=0.5, detail=1, rough=0.3, flat=-0.4),
        P("Esparto", "blade", "inc_dry_grass", size=(0.09, 0.75, 0.3), count=12, layout="scatter", radius=0.75, jitter=0.6),
    ]),
    "inc_rock": M("limestone outcrop (Blender model): two angular blocks with weathered flat tops, the upper one tilted on the lower, broken stones at the foot. Footprint 2x2 m.", [
        K("Rock", "inc_rock", "inc_stone_grey"),
    ]),
    "inc_cliff": M("a limestone cliff face: six flattened blobs stacked in steps, 3 m high. Footprint 4x3 m.", [
        P("Base", "blob", "inc_stone_grey", (0, 0.7, 0), (2.0, 0.9, 1.4), detail=2, rough=0.3, flat=-0.6),
        P("Middle", "blob", "inc_stone_grey", (-0.3, 1.8, -0.2), (1.6, 0.75, 1.15), detail=2, rough=0.3),
        P("Top", "blob", "inc_stone_grey", (0.2, 2.6, -0.35), (1.1, 0.55, 0.85), detail=2, rough=0.3),
        P("Fallen", "blob", "inc_stone_grey", (0, 0.3, 0), (0.7, 0.45, 0.6), count=3, radius=1.7, arc=180, detail=1, rough=0.35, jitter=0.3),
    ]),
    "inc_pile_marker": M("the marked clearing where the first logs are dropped (GDD 8, 0:00-1:00): a ring of small stones on the ground. Footprint 2.4x2.4 m.", [
        P("Stones", "blob", "inc_limestone", (0, 0.06, 0), (0.14, 0.09, 0.12), count=12, radius=1.2, detail=1, rough=0.3),
    ]),
    "inc_log_pile": M("the log pile: the pile is the counter in the world (3.5), one more log for every few (fill 0..1); each log is the Blender inc_log.", [
        K("Log", "inc_log", "inc_pine_bark", count=12, layout="stack", columns=4, spacing=0.31, show=[0, 1], progressive=True),
    ], variants=1),
    "inc_plank_pile": M("the plank pile on two bearers: it grows by layers of four planks (fill 0..1: five steps); each plank is the Blender inc_plank.", [
        P("Bearer", "box", "inc_pine_bark", (0, 0.05, -0.6), (1.1, 0.1, 0.1)),
        P("Bearer Back", "box", "inc_pine_bark", (0, 0.05, 0.6), (1.1, 0.1, 0.1)),
    ] + [K("Planks %d" % (k + 1), "inc_plank", "inc_wood", (0, 0.12 + 0.045 * k, 0), count=4, layout="row", spacing=0.23, show=[k / 5.0, 1]) for k in range(5)], variants=1),
    "inc_workbench": M("workbench (3.3, Blender model): a top of three thick planks 1.8x0.8 m at 0.95 m on splayed trestle frames, a shelf of boards below, the frame saw and mallet resting on it; the log comes in on the left, the planks go out on the right.", [
        K("Workbench", "inc_workbench", "inc_wood"),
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
    "planer": E("station", [2.4, 0.9], 1.1, [part("inc_planer")], obstacle=0.7, note="the planer of the mill: a long bench where planks are planed (hands.json recipes)"),
    "tool_hand_saw": E("tool", [0.2, 0.7], 0.15, [part("inc_hand_saw")], note="the hand saw, held: a wooden grip and a toothed blade"),
    "bot_porter": E("prop", [0.7, 0.7], 1.2, [part("inc_bot_porter"), part("inc_bot_porter_arm", SHOULDER)], note="the porter automaton (economy.json bots): drawn where the game moves it, blue: takes the logs"),
    "bot_mason": E("prop", [0.7, 0.7], 1.2, [part("inc_bot_mason"), part("inc_bot_mason_arm", SHOULDER)], note="the mason automaton (economy.json bots): drawn where the game moves it, white: strikes the quarry's rock"),
    "bot_sawyer": E("prop", [0.7, 0.7], 1.2, [part("inc_bot_sawyer"), part("inc_bot_sawyer_arm", SHOULDER)], note="the sawyer automaton (economy.json bots): drawn where the game moves it, magenta: saws at the bench"),
    "bot_feller": E("prop", [0.7, 0.7], 1.2, [part("inc_bot_feller"), part("inc_bot_feller_arm", SHOULDER)], note="the feller automaton (economy.json bots): drawn where the game moves it, green: fells the pines"),
    "helper_bot": E("prop", [0.7, 0.7], 1.2, [part("inc_helper_bot")], note="a wooden automaton (plan-serreria 6): fells, carries or plants; drawn where the game moves it"),
    "log_chute": E("station", [2.0, 1.6], 1.4, [part("inc_chute_hopper")], obstacle=0.6, note="the log chute's mouth on the shelf: logs dropped in roll down to the log pile (hands.json chute); its trough is drawn down to the pile once built"),
    "sell_box": E("station", [1.2, 0.9], 1.6, [part("inc_sell_box")], obstacle=0.6, note="the sell box by the house: wood in, coins out (economy.json sale)"),
    "pine_felled": E("node", [3, 2], 0.5, [part("inc_stump", (1.2, 0, 0)), part("inc_log", (-0.3, 0, -0.5), (0, 80, 0))], note="a pine just felled: its stump and its log"),
    "pine_stump": E("node", [1, 1], 0.4, [part("inc_stump")], note="what a felled pine leaves: plant a seed on it"),
    "pine_sprout": E("node", [1, 1], 0.5, [part("inc_pine_sprout")], note="a planted seed (hands.json plant)"),
    "pine_young": E("node", [1, 1], 2.2, [part("inc_pine_young")], obstacle=0.2, note="growing, not yet to be felled"),
    "log_lying": E("node", [1.4, 0.4], 0.3, [part("inc_log")], note="the log of a felled pine, waiting to be carried down"),
    "olive": E("node", [3, 3], 3.2, [part("inc_olive")], obstacle=0.3),
    "cypress": E("node", [1, 1], 6.1, [part("inc_cypress")], obstacle=0.3),
    "shrub": E("node", [1.5, 1.5], 0.8, [part("inc_shrub")]),
    "rock": E("node", [2, 2], 1.3, [part("inc_rock")], obstacle=1.0, sits_low=True),
    "cliff": E("node", [4, 3], 3.2, [part("inc_cliff")], obstacle=1.8, sits_low=True),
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
