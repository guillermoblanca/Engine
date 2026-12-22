# Level design v2 (documentation/01_diseno/incremental_isla/v2/diseno-nivel-isla.md): the island is a climb by zones and caves. This batch
# holds the pieces of the new geography (closed cave mouths, the rubble of the hitos' passes and their pillars, the ruined village, the
# lighthouse ruin on its rocks, the bench of the top, the boat of the cove). Its layout (LAYOUT_V2) was replaced by the map v3's
# (isla_v3.py, 2026-12-22): only the pieces stay here.
import math
from common import P, M, K, part, E

MODELS = {
    "inc_chute_run": M("one 2 m piece of the drawn chute's trough, along Z, origin at its middle bottom (Blender model): a channel of boards held by a U frame at each end, flush so the pieces read as one flume; no post (the trestles reach the ground).", [
        K("Run", "inc_chute_run", "inc_wood"),
    ]),
    "inc_flume_run": M("one 2 m piece of the log flume's trough (hito 1 forest, hands.json flume), along Z, origin at its middle bottom: a plank "
                       "channel a little wider than the chute's with the stream's water running in it, a rib at each end; the trestles under it "
                       "reach the ground (IncrementalData BuildFlumeRun).", [
        P("Bottom", "box", "inc_wood", (0, 0.05, 0), (0.8, 0.1, 2.04)),
        P("Side", "box", "inc_wood", (0, 0.24, 0), (0.08, 0.38, 2.04), count=2, layout="row", spacing=0.76),
        P("Water", "box", "inc_turquoise", (0, 0.2, 0), (0.66, 0.04, 2.04)),
        P("Rib", "box", "inc_pine_bark", (0, 0.2, 0.96), (0.96, 0.44, 0.1)),
        P("Rib End", "box", "inc_pine_bark", (0, 0.2, -0.96), (0.96, 0.44, 0.1)),
    ]),
    "inc_flume_mouth": M("the log flume's mouth by the stream in the forest: a basin of planks on a limestone footing, fed by the stream's water, "
                         "its spout (front, +Z) pouring into the trough; logs dropped in float off down it. 1.6 x 1.4 m.", [
        P("Footing", "box", "inc_limestone", (0, 0.15, -0.1), (1.4, 0.3, 1.1)),
        P("Floor", "box", "inc_wood", (0, 0.34, -0.1), (1.3, 0.08, 1.0)),
        P("Side", "box", "inc_wood", (0, 0.66, -0.1), (0.08, 0.6, 1.0), count=2, layout="row", spacing=1.22),
        P("Back", "box", "inc_wood", (0, 0.66, -0.56), (1.3, 0.6, 0.08)),
        P("Front", "box", "inc_wood", (0, 0.5, 0.36), (1.3, 0.28, 0.08)),
        P("Water", "box", "inc_turquoise", (0, 0.72, -0.1), (1.14, 0.04, 0.86)),
        P("Spout", "box", "inc_wood", (0, 0.72, 0.62), (0.7, 0.08, 0.6)),
        P("Spout Side", "box", "inc_wood", (0, 0.86, 0.62), (0.06, 0.22, 0.6), count=2, layout="row", spacing=0.64),
        P("Spout Water", "box", "inc_turquoise", (0, 0.78, 0.62), (0.56, 0.03, 0.6)),
        P("Corner Post", "cylinder", "inc_pine_bark", (0, 0, -0.56), (0.12, 1.15, 0.12), sides=6, count=2, layout="row", spacing=1.3),
        P("Log", "cylinder", "inc_pine_bark", (-0.1, 0.8, -0.15), (0.3, 1.0, 0.3), (90, 0, 0), sides=8),
    ]),
    "inc_pass_step": M("hito 1's work in the pass (instrucciones 2026-12-18 1): a log step across the path, pegged by two stakes, a plank tread "
                       "behind it and a handrail post with its rail on the left; laid one after another up the pass, they make the log stair and "
                       "walkway over where the rockfall was.", [
        P("Log", "cylinder", "inc_pine_bark", (-0.7, 0.14, 0.1), (0.28, 1.4, 0.28), (0, 0, -90), sides=8),
        P("Tread", "box", "inc_wood", (0, 0.2, -0.12), (1.36, 0.06, 0.3)),
        P("Stake", "box", "inc_pine_bark", (0, 0.15, 0.3), (0.07, 0.4, 0.07), count=2, layout="row", spacing=1.2),
        P("Post", "cylinder", "inc_pine_bark", (-0.66, 0, 0.0), (0.1, 0.95, 0.1), sides=6),
        P("Rail", "box", "inc_wood", (-0.66, 0.88, 0.0), (0.06, 0.06, 0.9)),
    ]),
    "inc_trestle": M("a chute's trestle, 1 m tall (scaled to the height under the chute): two pine legs splayed a little and a cross brace.", [
        P("Leg", "cylinder", "inc_pine_bark", (0, 0, 0), (0.12, 1.0, 0.12), sides=6, count=2, layout="row", spacing=0.75),
        P("Brace", "box", "inc_wood", (0, 0.72, 0), (0.9, 0.07, 0.07)),
    ]),
    "inc_dirt_patch": M("a patch of beaten earth, 10 x 7 m, a few centimetres thick: the floor of a yard, its edge broken by smaller patches.", [
        P("Floor", "cylinder", "inc_earth", (0, 0, 0), (10.0, 0.05, 7.0), sides=20),
        P("Edge", "cylinder", "inc_earth", (0, 0, 0), (2.2, 0.04, 1.6), sides=10, count=7, layout="ring", radius=4.3),
    ]),
    "inc_cobbles": M("a floor of grey cobbles, 7 x 5 m: the mine yard's ground.", [
        P("Floor", "cylinder", "inc_stone_grey", (0, 0, 0), (7.0, 0.06, 5.0), sides=14),
        P("Stone", "blob", "inc_stone_grey", (0, 0.04, 0), (0.4, 0.08, 0.35), count=8, layout="scatter", radius=3.0, detail=1, rough=0.3),
    ]),
    "inc_fence": M("a rustic fence section, 2.4 m along X (Blender model): two irregular pine posts with chamfered tops and two crooked split rails.", [
        K("Fence", "inc_fence", "inc_wood"),
    ]),
    "inc_crates": M("a stack of wooden crates, 1.4 m (Blender model): two side by side, one on top turned, boards with gaps on dark corner battens, board lids.", [
        K("Crates", "inc_crates", "inc_wood"),
    ]),
    "inc_barrels": M("three barrels (Blender model): bellied staves each its own shade, iron hoops near each end, board lids; one lying.", [
        K("Barrels", "inc_barrels", "inc_wood"),
    ]),
    "inc_log_stack": M("a stack of pine logs, 3 m long along Z (Blender model): four on the ground, three in their hollows, light end grain, two stakes.", [
        K("Logs", "inc_log_stack", "inc_pine_bark"),
    ]),
    "inc_plank_stack": M("a stack of sawn planks drying on two sleepers, 2.6 m along X (Blender model): loose planks in layers with stickers, the top ones shorter.", [
        K("Planks", "inc_plank_stack", "inc_wood"),
    ]),
    "inc_work_shed": M("an open workshop shed, 5 x 4 m: squared posts on stone footings, braces, rafters, a roof of barrel tiles in courses, a half back wall of boards with a tool rack (Blender model).", [
        K("Shed", "inc_work_shed", "inc_wood"),
    ]),
    "inc_sale_stall": M("the sale stall of the dock, 2.4 m (Blender model): four squared posts, a striped awning of terracotta and lime with a pointed valance, a counter of boards with a balance scale, crates behind.", [
        K("Stall", "inc_sale_stall", "inc_wood"),
    ]),
    "inc_dock_long": M("the cove's dock, rooted on the sand and running 9 m out to sea along +X (Blender model): deck boards across on stringers, round piles in pairs with cap beams, an L head at the sea end with its boards the other way, bollards with rope coils.", [
        K("Dock", "inc_dock_long", "inc_wood"),
    ]),
    "inc_rails": M("mine rails, 6 m along Z: two iron rails on pine sleepers.", [
        P("Rail", "box", "inc_iron", (0, 0.12, 0), (0.06, 0.08, 6.0), count=2, layout="row", spacing=0.8),
        P("Sleeper", "box", "inc_pine_bark", (0, 0.04, -2.6), (1.2, 0.08, 0.2), count=1),
        P("Sleeper 2", "box", "inc_pine_bark", (0, 0.04, -1.3), (1.2, 0.08, 0.2)),
        P("Sleeper 3", "box", "inc_pine_bark", (0, 0.04, 0.0), (1.2, 0.08, 0.2)),
        P("Sleeper 4", "box", "inc_pine_bark", (0, 0.04, 1.3), (1.2, 0.08, 0.2)),
        P("Sleeper 5", "box", "inc_pine_bark", (0, 0.04, 2.6), (1.2, 0.08, 0.2)),
    ]),
    "inc_mine_cart": M("a mine cart on the rails: a wooden box with iron corners on four small iron wheels, a heap of stone in it.", [
        P("Box", "box", "inc_wood", (0, 0.6, 0), (0.9, 0.6, 1.3)),
        P("Corner", "box", "inc_iron", (0, 0.6, 0.66), (0.94, 0.62, 0.04), count=1),
        P("Corner Back", "box", "inc_iron", (0, 0.6, -0.66), (0.94, 0.62, 0.04)),
        P("Wheel", "cylinder", "inc_iron", (-0.45, 0.2, 0.42), (0.36, 0.08, 0.36), (0, 0, 90), sides=8, count=1),
        P("Wheel 2", "cylinder", "inc_iron", (-0.45, 0.2, -0.42), (0.36, 0.08, 0.36), (0, 0, 90), sides=8),
        P("Wheel 3", "cylinder", "inc_iron", (0.53, 0.2, 0.42), (0.36, 0.08, 0.36), (0, 0, 90), sides=8),
        P("Wheel 4", "cylinder", "inc_iron", (0.53, 0.2, -0.42), (0.36, 0.08, 0.36), (0, 0, 90), sides=8),
        P("Stone", "blob", "inc_limestone", (0, 0.95, 0), (0.7, 0.3, 1.0), detail=1, rough=0.4),
    ]),
    "inc_stone_wall": M("a low dry-stone wall, 4 m along X (Blender model): three courses of irregular limestone stones laid dry and a row of flat coping stones.", [
        K("Wall", "inc_stone_wall", "inc_stone_grey"),
    ]),
    "inc_rock_mound": M("a mound of limestone boulders, ~5 m (Blender model): a big angular boulder with a weathered top, four others leaning on it, broken stones round its foot.", [
        K("Mound", "inc_rock_mound", "inc_stone_grey"),
    ]),
    "inc_stone_rock": M("a limestone boulder, 1.4 m (Blender model): a pale block split by a crack, half sunk, two broken stones at its foot.", [
        K("Boulder", "inc_stone_rock", "inc_stone_grey"),
    ]),
    "inc_dock": M("a small wooden dock, 7 m along X, 2 m wide: a plank deck 0.85 m up on two rows of log posts sunk in the sand and the water, a bollard with a rope coil at the sea end.", [
        P("Deck", "box", "inc_wood", (0, 0.85, 0), (7.0, 0.12, 2.0)),
        P("Seam", "box", "inc_pine_bark", (0, 0.915, 0), (0.05, 0.02, 2.0), count=10, layout="row", spacing=0.7),
        P("Post", "cylinder", "inc_pine_bark", (0, -1.6, 0.85), (0.2, 2.5, 0.2), sides=6, count=5, layout="row", spacing=1.7),
        P("Post Back", "cylinder", "inc_pine_bark", (0, -1.6, -0.85), (0.2, 2.5, 0.2), sides=6, count=5, layout="row", spacing=1.7),
        P("Bollard", "cylinder", "inc_pine_bark", (3.1, 0.9, 0.7), (0.22, 0.45, 0.22), sides=6),
        P("Rope", "blob", "inc_sand", (2.6, 1.0, 0.65), (0.4, 0.12, 0.4), detail=1, rough=0.2),
    ]),
    "inc_cave_mouth": M("a closed mine mouth set against the cliff (3.5 v2, Blender model): angular limestone boulders heaped round a dark opening, a timber frame with a lintel and braces, stones piled in it. It reads at 20 m. Front toward +Z.", [
        K("Cave", "inc_cave_mouth", "inc_stone_grey"),
    ]),
    "inc_rubble": M("the rockfall that closes a hito's pass: a heap of limestone blocks and boulders across the path, 4 m wide.", [
        P("Boulder", "blob", "inc_stone_grey", (0, 0.8, 0), (1.5, 1.0, 1.0), detail=2, rough=0.35),
        P("Boulder Side", "blob", "inc_stone_grey", (0, 0.5, 0), (0.8, 0.65, 0.7), count=4, layout="ring", radius=1.7, detail=2, rough=0.35, jitter=0.3),
        P("Block", "box", "inc_stone_grey", (0, 0.25, 0.9), (0.6, 0.5, 0.5), count=3, layout="scatter", radius=1.6, jitter=0.6),
        P("Beam", "cylinder", "inc_pine_bark", (-0.4, 1.2, 0.6), (0.16, 2.6, 0.14), (0, 0, 70), sides=6),
    ]),
    "inc_hito_pillar": M("the hito's pillar: a limestone post 1.6 m with a bronze plate; it stays in the pass, dated, once the hito is bought.", [
        P("Base", "box", "inc_limestone", (0, 0.15, 0), (0.7, 0.3, 0.7)),
        P("Post", "box", "inc_limestone", (0, 0.95, 0), (0.42, 1.3, 0.42)),
        P("Plate", "box", "inc_bronze", (0, 1.15, 0.22), (0.3, 0.36, 0.03)),
        P("Cap", "box", "inc_terracotta", (0, 1.65, 0), (0.52, 0.12, 0.52)),
    ]),
    "inc_ruin_house": M("a fallen house of the old village (Blender model): walls of limestone blocks in courses broken off at uneven heights, patches of old whitewash, a doorway, a fallen beam, broken tiles and rubble. 4x4 m.", [
        K("Ruin", "inc_ruin_house", "inc_limestone"),
    ]),
    "inc_ruin_lighthouse": M("the lighthouse in ruins on its rocks (v2 4.2): a limestone stump of ~6 m, broken at the top, its door, the keeper's fallen house beside it.", [
        P("Plinth", "cylinder", "inc_limestone", (0, 0, 0), (4.6, 0.6, 4.4), sides=14),
        P("Tower", "cylinder", "inc_limestone", (0, 0.6, 0), (3.6, 5.4, 2.9), sides=14),
        P("Broken", "blob", "inc_limestone", (0.5, 6.0, 0.2), (1.1, 0.5, 0.9), detail=1, rough=0.4),
        P("Door", "box", "inc_hollow", (0, 1.5, 1.7), (0.8, 1.8, 0.1)),
        P("Window", "box", "inc_hollow", (0, 4.0, 1.5), (0.35, 0.6, 0.1)),
        P("Keeper Wall", "box", "inc_limestone", (3.4, 0.7, -0.6), (2.6, 1.4, 0.25)),
        P("Keeper Wall Side", "box", "inc_limestone", (4.6, 0.5, 0.4), (0.25, 1.0, 2.2)),
        P("Lens Shard", "box", "inc_turquoise", (-1.6, 0.1, 1.4), (0.3, 0.05, 0.25), count=3, layout="scatter", radius=0.6),
    ]),
    "inc_well": M("the village well (Blender model): a round kerb of limestone blocks, a dark mouth, two log posts and a beam with a wooden pulley, the rope and a bucket.", [
        K("Well", "inc_well", "inc_limestone"),
    ]),
    "inc_bench_top": M("the bench of the top (v2 4.3): a slab of limestone on two stones, a plank back, looking at the sea.", [
        P("Stone", "box", "inc_limestone", (0, 0.2, 0), (0.35, 0.4, 0.45), count=2, layout="row", spacing=1.3),
        P("Seat", "box", "inc_limestone", (0, 0.46, 0), (1.8, 0.12, 0.5)),
        P("Back", "box", "inc_wood", (0, 0.85, -0.22), (1.7, 0.35, 0.06), (-10, 0, 0)),
        P("Back Post", "box", "inc_pine_bark", (0, 0.65, -0.25), (0.08, 0.6, 0.08), count=2, layout="row", spacing=1.4),
    ]),
}

ELEMENTS = {
    "cave_mouth": E("node", [3.0, 1.6], 3.0, [part("inc_cave_mouth")], obstacle=1.4, note="closed until its hito (island.json caves); label: Cueva - cerrada"),
    "rubble_pass": E("node", [4.2, 2.4], 1.8, [part("inc_rubble")], obstacle=2.1, note="closes a hito's pass until it is bought (island.json passes)", sits_low=True),
    "pass_step": E("prop", [1.4, 0.5], 0.95, [part("inc_pass_step")], note="hito 1's work: the log steps and walkway up the pass (island.json passes steps), laid as the work goes on; no obstacle"),
    "flume_mouth": E("station", [1.6, 1.4], 1.15, [part("inc_flume_mouth")], obstacle=0.7, note="the log flume's mouth in the forest (goal log_flume after hito 1): logs dropped in float down to the water saw (hands.json flume)"),
    "hito_pillar": E("prop", [0.7, 0.7], 1.7, [part("inc_hito_pillar")], obstacle=0.35, note="where the hito's work is bought and stays dated"),
    "ruin_house": E("building", [4.2, 4.2], 2.2, [part("inc_ruin_house")], obstacle=2.0, note="the old village: rebuilt house by house (v2 4.1), no neighbours"),
    "ruin_lighthouse": E("building", [6.0, 4.6], 6.4, [part("inc_ruin_lighthouse")], obstacle=2.2, note="rebuilt in phases as the final work (v2 4.2)"),
    "well": E("prop", [1.7, 1.5], 2.1, [part("inc_well")], obstacle=0.8),
    "bench_top": E("prop", [1.8, 0.6], 1.0, [part("inc_bench_top")], note="the easter egg of the top: sit with E (phase 2)"),
    "stone_rock": E("node", [1.4, 1.2], 1.0, [part("inc_stone_rock")], obstacle=0.6, note="a limestone boulder to strike for stone (plan-bucle-base A2)"),
    "dock": E("building", [2.0, 9.0], 1.2, [part("inc_dock_long"), part("inc_boat", (6.2, -0.55, 2.0), (0, 98, 0), motion={"type": "shuttle", "axis": [0, 1, 0], "amplitude": 0.05, "period": 3.5}),
              part("inc_boat", (4.0, -0.55, -2.2), (0, 84, 0), motion={"type": "shuttle", "axis": [0, 1, 0], "amplitude": 0.05, "period": 4.1})], big=True,
              note="the cove's dock (plan-bucle-base B): rooted on the sand, out to sea, two boats moored at its sides; the wood leaves from here"),
    "dirt_patch": E("prop", [10.0, 7.0], 0.1, [part("inc_dirt_patch")], note="beaten earth under a yard"),
    "cobbles": E("prop", [7.0, 5.0], 0.1, [part("inc_cobbles")], note="the mine yard's cobbles"),
    "fence": E("prop", [2.4, 0.2], 1.0, [part("inc_fence")], note="rustic fence along the zigzag and round the yards (no obstacle: it marks, it does not block)"),
    "crates": E("prop", [1.6, 0.8], 1.4, [part("inc_crates")], obstacle=0.6),
    "barrels": E("prop", [1.4, 1.4], 0.9, [part("inc_barrels")], obstacle=0.6),
    "log_stack": E("prop", [1.8, 3.0], 0.8, [part("inc_log_stack")], obstacle=1.0, note="stacked logs: the yard's and the beach's dressing"),
    "plank_stack": E("prop", [2.6, 1.0], 0.6, [part("inc_plank_stack")], obstacle=0.8),
    "work_shed": E("prop", [5.0, 4.0], 3.6, [part("inc_work_shed")], note="the open shed of the workshop yard: the benches work under it"),
    "sale_stall": E("prop", [2.4, 2.0], 2.4, [part("inc_sale_stall")], obstacle=0.9, note="the sale stall at the root of the dock, behind the sell box"),
    "rails": E("prop", [1.2, 6.0], 0.2, [part("inc_rails")], note="the mine's rails out of the closed cave"),
    "mine_cart": E("prop", [1.0, 1.4], 1.1, [part("inc_mine_cart")], obstacle=0.6),
    "stone_wall": E("prop", [4.0, 0.6], 0.7, [part("inc_stone_wall")], obstacle=0.0),
    "rock_mound": E("prop", [5.0, 5.0], 2.8, [part("inc_rock_mound")], obstacle=2.2, note="limestone boulders framing the mine's mouth", sits_low=True),
    "boat": E("prop", [1.1, 3.5], 0.7, [part("inc_boat")], obstacle=1.0, note="the boat the player came in, beached in the cove"),
}
