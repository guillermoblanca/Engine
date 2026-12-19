# Level design v2 (documentation/01_diseno/incremental_isla/v2/diseno-nivel-isla.md): the island is a climb by zones and caves. This batch
# holds the pieces of the new geography (closed cave mouths, the rubble of the hitos' passes and their pillars, the ruined village, the
# lighthouse ruin on its rocks, the bench of the top, the boat of the cove) and THE LAYOUT: every placement by zone, in the plan's
# coordinates [x, y] (isla-v2-cenital.png). The LAYOUT of the other batches is the discarded ring layout and is no longer written.
import math
from common import P, M, part, E

MODELS = {
    "inc_chute_run": M("one 2 m piece of the drawn chute's trough, along Z, origin at its middle bottom (plan-isla-referencia 1c): a deep plank "
                       "channel with a rib at each end, no post of its own (the trestles under the joints reach the ground), so the pieces "
                       "read as one continuous flume from afar.", [
        P("Bottom", "box", "inc_wood", (0, 0.05, 0), (0.9, 0.1, 2.04)),
        P("Side", "box", "inc_wood", (0, 0.27, 0), (0.09, 0.44, 2.04), count=2, layout="row", spacing=0.86),
        P("Rib", "box", "inc_pine_bark", (0, 0.2, 0.96), (1.08, 0.5, 0.1)),
        P("Rib End", "box", "inc_pine_bark", (0, 0.2, -0.96), (1.08, 0.5, 0.1)),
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
    "inc_fence": M("a rustic fence section, 2.4 m along X: two pine posts and two split rails.", [
        P("Post", "cylinder", "inc_pine_bark", (0, 0, 0), (0.12, 0.95, 0.12), sides=6, count=2, layout="row", spacing=2.3),
        P("Rail", "box", "inc_wood", (0, 0.42, 0), (2.4, 0.07, 0.05)),
        P("Rail Top", "box", "inc_wood", (0, 0.78, 0), (2.4, 0.07, 0.05)),
    ]),
    "inc_crates": M("a stack of wooden crates, 1.6 m: two side by side, one on top, iron-banded, a rope.", [
        P("Crate", "box", "inc_wood", (0, 0.35, 0), (0.7, 0.7, 0.7), count=2, layout="row", spacing=0.78),
        P("Band", "box", "inc_pine_bark", (0, 0.35, 0.36), (0.72, 0.08, 0.02), count=2, layout="row", spacing=0.78),
        P("Top", "box", "inc_wood", (0.15, 1.02, 0), (0.62, 0.62, 0.62), (0, 15, 0)),
        P("Top Band", "box", "inc_pine_bark", (0.15, 1.02, 0), (0.64, 0.08, 0.64), (0, 15, 0)),
    ]),
    "inc_barrels": M("three barrels: oak staves with iron hoops, one lying.", [
        P("Barrel", "cylinder", "inc_wood", (0, 0, 0), (0.6, 0.85, 0.6), sides=10, count=2, layout="row", spacing=0.68),
        P("Hoop", "cylinder", "inc_iron", (0, 0.15, 0), (0.63, 0.06, 0.63), sides=10, count=2, layout="row", spacing=0.68),
        P("Hoop High", "cylinder", "inc_iron", (0, 0.66, 0), (0.63, 0.06, 0.63), sides=10, count=2, layout="row", spacing=0.68),
        P("Lying", "cylinder", "inc_wood", (0.2, 0.3, 0.75), (0.56, 0.8, 0.56), (0, 0, 90), sides=10),
    ]),
    "inc_log_stack": M("a stack of pine logs, 3 m long along Z: four at the bottom, three on them, two stakes holding them.", [
        P("Log", "cylinder", "inc_pine_bark", (0, 0.21, -1.5), (0.42, 3.0, 0.42), (90, 0, 0), sides=8, count=4, layout="row", spacing=0.44),
        P("Log Top", "cylinder", "inc_pine_bark", (0, 0.58, -1.5), (0.42, 3.0, 0.42), (90, 0, 0), sides=8, count=3, layout="row", spacing=0.44),
        P("End", "cylinder", "inc_wood", (0, 0.21, 1.5), (0.36, 0.02, 0.36), (90, 0, 0), sides=8, count=4, layout="row", spacing=0.44),
        P("Stake", "box", "inc_pine_bark", (0, 0.5, 0), (0.08, 1.0, 0.08), count=2, layout="row", spacing=2.0),
    ]),
    "inc_plank_stack": M("a stack of sawn planks on two sleepers, 2.6 m along X.", [
        P("Sleeper", "box", "inc_pine_bark", (0, 0.06, 0), (0.12, 0.12, 1.0), count=2, layout="row", spacing=1.8),
        P("Planks", "box", "inc_wood", (0, 0.26, 0), (2.6, 0.28, 0.9)),
        P("Planks Top", "box", "inc_wood", (0.1, 0.5, 0), (2.4, 0.2, 0.8), (0, 4, 0)),
        P("Seam", "box", "inc_pine_bark", (0, 0.41, 0.46), (2.6, 0.02, 0.01), count=1),
    ]),
    "inc_work_shed": M("an open workshop shed, 5 x 4 m: four pine posts, beams, a pitched roof of terracotta tiles, a half back wall of planks.", [
        P("Post", "cylinder", "inc_pine_bark", (0, 0, 1.8), (0.2, 2.6, 0.2), sides=6, count=2, layout="row", spacing=4.6),
        P("Post Back", "cylinder", "inc_pine_bark", (0, 0, -1.8), (0.2, 2.6, 0.2), sides=6, count=2, layout="row", spacing=4.6),
        P("Beam", "box", "inc_wood", (0, 2.6, 1.8), (5.0, 0.18, 0.18)),
        P("Beam Back", "box", "inc_wood", (0, 2.6, -1.8), (5.0, 0.18, 0.18)),
        P("Roof", "box", "inc_terracotta", (0, 3.05, 1.05), (5.4, 0.12, 2.5), (-24, 0, 0)),
        P("Roof Back", "box", "inc_terracotta", (0, 3.05, -1.05), (5.4, 0.12, 2.5), (24, 0, 0)),
        P("Ridge", "box", "inc_terracotta", (0, 3.55, 0), (5.5, 0.16, 0.3)),
        P("Wall", "box", "inc_wood", (0, 0.6, -1.85), (4.6, 1.2, 0.08)),
    ]),
    "inc_sale_stall": M("the sale stall of the dock, 2.4 m: four posts, a striped canvas roof, a counter with a scale and a crate.", [
        P("Post", "cylinder", "inc_pine_bark", (0, 0, 0.8), (0.12, 2.2, 0.12), sides=6, count=2, layout="row", spacing=2.2),
        P("Post Back", "cylinder", "inc_pine_bark", (0, 0, -0.8), (0.12, 2.4, 0.12), sides=6, count=2, layout="row", spacing=2.2),
        P("Canvas", "box", "inc_terracotta", (0, 2.35, 0), (2.6, 0.06, 2.0), (-8, 0, 0)),
        P("Counter", "box", "inc_wood", (0, 0.5, 0.75), (2.2, 1.0, 0.4)),
        P("Board", "box", "inc_lime", (0, 1.02, 0.75), (2.3, 0.05, 0.5)),
        P("Crate", "box", "inc_wood", (0.6, 0.3, -0.4), (0.6, 0.6, 0.6)),
    ]),
    "inc_dock_long": M("the cove's dock, rooted on the sand and running 9 m out to sea along +X: a plank deck on pine posts, a bollard and rope at the sea end.", [
        P("Deck", "box", "inc_wood", (4.2, 0.75, 0), (9.0, 0.12, 2.0)),
        P("Seam", "box", "inc_pine_bark", (4.2, 0.815, 0), (0.05, 0.02, 2.0), count=8, layout="row", spacing=1.1),
        P("Post", "cylinder", "inc_pine_bark", (4.2, -2.2, 0.9), (0.2, 3.0, 0.2), sides=6, count=5, layout="row", spacing=2.1),
        P("Post Back", "cylinder", "inc_pine_bark", (4.2, -2.2, -0.9), (0.2, 3.0, 0.2), sides=6, count=5, layout="row", spacing=2.1),
        P("Bollard", "cylinder", "inc_pine_bark", (8.3, 0.8, 0.7), (0.22, 0.45, 0.22), sides=6),
        P("Rope", "blob", "inc_sand", (7.8, 0.9, 0.65), (0.4, 0.12, 0.4), detail=1, rough=0.2),
        # the L head at the sea end, as in the reference (plan-isla-referencia 1c): a cross deck 4 m toward -Z on its own posts
        P("Head", "box", "inc_wood", (7.7, 0.75, -2.9), (2.0, 0.12, 4.0)),
        P("Head Post", "cylinder", "inc_pine_bark", (6.8, -2.2, -3.6), (0.2, 3.0, 0.2), sides=6),
        P("Head Post Out", "cylinder", "inc_pine_bark", (8.6, -2.2, -3.6), (0.2, 3.0, 0.2), sides=6),
        P("Head Bollard", "cylinder", "inc_pine_bark", (8.4, 0.8, -4.6), (0.22, 0.45, 0.22), sides=6),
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
    "inc_stone_wall": M("a low dry-stone wall, 4 m along X: limestone stones laid in a row, a flat coping.", [
        P("Stone", "blob", "inc_stone_grey", (0, 0.3, 0), (0.62, 0.6, 0.55), detail=1, rough=0.35, count=7, layout="row", spacing=0.58),
        P("Coping", "box", "inc_stone_grey", (0, 0.62, 0), (4.0, 0.12, 0.5)),
    ]),
    "inc_rock_mound": M("a mound of limestone boulders, ~5 m: a big rounded rock with others leaning on it.", [
        P("Boulder", "blob", "inc_stone_grey", (0, 1.4, 0), (3.6, 2.8, 3.0), detail=2, rough=0.35),
        P("Side", "blob", "inc_stone_grey", (0, 0.7, 0), (1.6, 1.4, 1.4), count=4, layout="ring", radius=2.2, detail=2, rough=0.35, jitter=0.4),
        P("Stone", "blob", "inc_limestone", (0, 0.2, 0), (0.5, 0.4, 0.45), count=4, layout="scatter", radius=2.8, detail=1, rough=0.4),
    ]),
    "inc_stone_rock": M("a limestone boulder, 1.4 m: a pale, rounded, cracked rock half sunk in the ground with two smaller stones at its foot.", [
        P("Boulder", "blob", "inc_stone_grey", (0, 0.45, 0), (1.3, 0.95, 1.1), detail=2, rough=0.35),
        P("Stone", "blob", "inc_stone_grey", (0.75, 0.12, 0.35), (0.38, 0.26, 0.32), detail=1, rough=0.4, count=2, layout="scatter", radius=0.5),
    ]),
    "inc_dock": M("a small wooden dock, 7 m along X, 2 m wide: a plank deck 0.85 m up on two rows of log posts sunk in the sand and the water, a bollard with a rope coil at the sea end.", [
        P("Deck", "box", "inc_wood", (0, 0.85, 0), (7.0, 0.12, 2.0)),
        P("Seam", "box", "inc_pine_bark", (0, 0.915, 0), (0.05, 0.02, 2.0), count=10, layout="row", spacing=0.7),
        P("Post", "cylinder", "inc_pine_bark", (0, -1.6, 0.85), (0.2, 2.5, 0.2), sides=6, count=5, layout="row", spacing=1.7),
        P("Post Back", "cylinder", "inc_pine_bark", (0, -1.6, -0.85), (0.2, 2.5, 0.2), sides=6, count=5, layout="row", spacing=1.7),
        P("Bollard", "cylinder", "inc_pine_bark", (3.1, 0.9, 0.7), (0.22, 0.45, 0.22), sides=6),
        P("Rope", "blob", "inc_sand", (2.6, 1.0, 0.65), (0.4, 0.12, 0.4), detail=1, rough=0.2),
    ]),
    "inc_cave_mouth": M("a cave mouth set against the cliff, closed (3.5 v2): a dark arch in a limestone face, stones heaped in it, a plank arch. It reads at 20 m. Front toward +Z.", [
        P("Face", "blob", "inc_stone_grey", (0, 1.6, -0.9), (2.6, 1.9, 1.2), detail=2, rough=0.3, flat=-0.5),
        P("Dark", "blob", "inc_hollow", (0, 1.0, 0.05), (1.1, 1.15, 0.35), detail=2, rough=0.05),
        P("Post", "box", "inc_wood", (-1.1, 1.05, 0.25), (0.18, 2.1, 0.18), count=1),
        P("Post Right", "box", "inc_wood", (1.1, 1.05, 0.25), (0.18, 2.1, 0.18)),
        P("Lintel", "box", "inc_wood", (0, 2.15, 0.25), (2.5, 0.2, 0.22)),
        P("Stones", "blob", "inc_stone_grey", (0, 0.35, 0.3), (0.32, 0.3, 0.28), count=7, layout="scatter", radius=0.8, detail=1, rough=0.35, jitter=0.4),
        P("Stones Top", "blob", "inc_stone_grey", (0, 1.0, 0.25), (0.28, 0.26, 0.24), count=3, layout="row", spacing=0.55, detail=1, rough=0.35),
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
    "inc_ruin_house": M("a fallen house of the old village: walls of limestone at uneven heights, no roof, a doorway, fallen tiles. 4x4 m.", [
        P("Wall Back", "box", "inc_limestone", (0, 1.1, -1.9), (4.0, 2.2, 0.3)),
        P("Wall Left", "box", "inc_limestone", (-1.85, 0.8, 0), (0.3, 1.6, 3.8)),
        P("Wall Right", "box", "inc_lime", (1.85, 0.55, 0.2), (0.3, 1.1, 3.4)),
        P("Wall Front", "box", "inc_lime", (-1.15, 0.9, 1.9), (1.7, 1.8, 0.3)),
        P("Wall Front Right", "box", "inc_limestone", (1.35, 0.4, 1.9), (1.3, 0.8, 0.3)),
        P("Fallen", "box", "inc_terracotta", (0, 0.06, 0), (0.4, 0.06, 0.25), count=6, layout="scatter", radius=1.4, jitter=0.6),
        P("Rubble", "blob", "inc_limestone", (0.6, 0.25, 0.4), (0.7, 0.3, 0.6), detail=1, rough=0.35),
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
    "inc_well": M("the village well: a round limestone kerb, a dark mouth, two posts and a beam with a pulley.", [
        P("Kerb", "cylinder", "inc_limestone", (0, 0, 0), (1.5, 0.8, 1.5), sides=14),
        P("Mouth", "cylinder", "inc_hollow", (0, 0.79, 0), (1.15, 0.02, 1.15), sides=14),
        P("Post", "box", "inc_pine_bark", (0, 1.2, 0), (0.12, 1.6, 0.12), count=2, layout="row", spacing=1.5),
        P("Beam", "box", "inc_pine_bark", (0, 2.0, 0), (1.7, 0.12, 0.12)),
        P("Pulley", "cylinder", "inc_iron", (0, 1.85, -0.05), (0.25, 0.1, 0.25), (90, 0, 0), sides=10),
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

def pines(zone, center, radii, count, scale, seed, avoid=(), clear=3.0, element="pine"):
    # a deterministic scatter inside the ellipse, away from the given path points (a corridor for the climb) and from each other
    out, rng = [], seed
    tries = 0
    while len(out) < count and tries < count * 60:
        tries += 1
        rng = (rng * 1103515245 + 12345) % (2 ** 31)
        a = (rng % 10000) / 10000.0 * 2 * math.pi
        rng = (rng * 1103515245 + 12345) % (2 ** 31)
        r = math.sqrt((rng % 10000) / 10000.0) * 0.92
        x, y = center[0] + radii[0] * r * math.cos(a), center[1] + radii[1] * r * math.sin(a)
        if any(math.hypot(x - ax, y - ay) < clear for ax, ay in avoid):
            continue
        if any(math.hypot(x - o[2], y - o[3]) < 2.6 for o in out):
            continue
        rng = (rng * 1103515245 + 12345) % (2 ** 31)
        s = scale[0] + (scale[1] - scale[0]) * ((rng % 1000) / 1000.0)
        out.append((element, zone, round(x, 1), round(y, 1), (rng % 360) - 180, round(s, 2)))
    return out

def along(points, step=1.0):
    # points every `step` metres along a polyline (for keeping the scatter off the paths)
    out = []
    for (ax, ay), (bx, by) in zip(points, points[1:]):
        n = max(1, int(math.hypot(bx - ax, by - ay) / step))
        out += [(ax + (bx - ax) * k / n, ay + (by - ay) * k / n) for k in range(n + 1)]
    return out

def N(x, y):
    # the north compressed toward the base (plan-isla-referencia 1b): the phase-1 coordinates of the upper island, 0.75 across and 0.6 up
    return (round(0.75 * x, 2), round(0.6 * y + 0.4, 2))

def NR(rx, ry):
    return (round(0.75 * rx, 2), round(0.6 * ry, 2))

# the climb (island.json subida): the base's zigzag, then the phase-1 north compressed; and the stream down to the east beach
CLIMB = along([(3.5, -12.8), (7.5, -11.5), (8.3, -7.5), (8.5, -3.5), (8.8, 0), (2, 2.5), (9, 5.5), (3, 8.5), (-1, 12)]
              + [N(*p) for p in [(-4, 33), (-2, 40), (2, 46), (10, 55), (8, 66), (10, 72)]])
STREAM = along([N(*p) for p in [(18, 64), (16, 52), (12, 40), (8, 30)]] + [(13.5, 16.4), (21, 15.0), (31, 14.5)])
VEGA_PATH = along([N(*p) for p in [(2, 46), (-8, 52), (-16, 60), (-24, 64)]])

PINAR_PATH = along([(-5.2, -1.5), (-5.6, 5.0), (-10.8, 6.6), (-12.8, 3.2)])
# the chutes (plan-isla-referencia 1, shortened in 1d: about 3.5 m high trough, 4 m low one): ONE straight line from the high chute on the ledge through the low one at the ledge's east wall to the
# log pile on the workshop terrace, facing down it (plan degrees, front = local +Z: the chute's mouth)
CHUTE_DIR = -15.0
_cd = (math.cos(math.radians(CHUTE_DIR)), math.sin(math.radians(CHUTE_DIR)))
CHUTE_LOW = (-9.2, -6.6)
CHUTE_HIGH = (round(CHUTE_LOW[0] - 3.5 * _cd[0], 2), round(CHUTE_LOW[1] - 3.5 * _cd[1], 2))
LOG_PILE = (round(CHUTE_LOW[0] + 6.6 * _cd[0], 2), round(CHUTE_LOW[1] + 6.6 * _cd[1], 2))
# the chutes' line and the ramp's end: no pine on them
PINAR_KEEP = along([CHUTE_HIGH, LOG_PILE], 0.5) + PINAR_PATH + [(-13.5, 2.5)]

# the quarry terrace (island.json cantera: rect centre (17.5, -2.5), half (5.5, 4.5), rot -45): a point by its own axes, lx along the face
# (to the SE), ly toward the rock face (to the NE); the cave sits on its sill at (2.0, 3.6)
def quarry(lx, ly):
    c, s_ = math.cos(math.radians(-45.0)), math.sin(math.radians(-45.0))
    return (round(17.5 + lx * c - ly * s_, 2), round(-2.5 + lx * s_ + ly * c, 2))

def fences(points, upto, step=2.6, offset=1.75):
    # rustic fence sections along the climb, on the outer side of each switchback, off its corners
    out = []
    for (ax, ay), (bx, by) in zip(points, points[1:]):
        if max(ay, by) > upto: break
        dx, dy = bx - ax, by - ay
        length = math.hypot(dx, dy)
        ux, uy = dx / length, dy / length
        # the outer side: away from the yard at the foot, away from the zigzag's middle higher up
        side = 1.0
        mx, my = (ax + bx) / 2, (ay + by) / 2
        px, py = -uy, ux
        ref = (0.0, -6.0) if my < 0 else (5.5, my)
        if math.hypot(mx + px * offset - ref[0], my + py * offset - ref[1]) < math.hypot(mx - px * offset - ref[0], my - py * offset - ref[1]):
            side = -1.0
        n = int((length - 2.0) / step)
        for k in range(n):
            t = (1.0 + step * (k + 0.5)) / length
            x, y = ax + dx * t + px * side * offset, ay + dy * t + py * side * offset
            if any(math.hypot(x - cx, y - cy) < offset - 0.2 for cx, cy in CLIMB):
                continue
            if any(math.hypot(x - sx, y - sy) < 0.6 for sx, sy in FENCE_SKIP):
                continue
            zone = "cala" if y < -12 and x < 3 else ("casa" if y < 0 else "cuesta")
            facing = math.degrees(math.atan2(dy, dx)) + 90.0
            out.append(("fence", zone, round(x, 1), round(y, 1), round(facing), 1.0))
    return out

# fence sections that would stand across a terrace's edge (Incremental/tools/float_check.py, plan-isla-referencia 1c): left out
FENCE_SKIP = [(6.0, -0.8), (3.6, 0.0)]
FENCES = fences([(3.5, -12.8), (7.5, -11.5), (8.3, -7.5), (8.5, -3.5), (8.8, 0), (2, 2.5), (9, 5.5), (3, 8.5)], 9)

# (element, zone, x, y, facing, scale[, fill]): plan metres; facing = plan degrees of the element's front (+x = 0, +y = 90, toward the cove = -90).
# Scale only on props and buildings that are not stations, machines or piles (the game draws those at 1.0), never over 1.3
LAYOUT_V2 = [
    # Z0 the cove (plan-isla-referencia 1b, compacted): the dock in the middle of the small round bay, the sale stall at its root, the
    # loading yard on the west beach under the pine ledge
    ("dock", "cala", 1.0, -15.3, 180, 1.0),
    ("sale_stall", "cala", -3.6, -13.2, -90, 1.15),
    ("sell_box", "cala", -3.0, -15.0, -90, 1.0),
    ("crates", "cala", -11.4, -15.6, -80, 1.15), ("barrels", "cala", -13.4, -17.7, 0, 1.15), ("log_stack", "cala", -8.6, -16.4, 0, 1.0),
    ("plank_stack", "cala", -14.0, -16.0, 100, 1.1), ("crates", "cala", -6.4, -15.6, 30, 1.0),
    # grey limestone at the tips of the bay's two arms, as in the reference
    ("rock", "cala", -11.0, -17.6, 20, 1.1), ("rock", "cala", -12.6, -18.9, 80, 0.8), ("rock", "playa_este", 10.6, -27.0, 0, 0.6),
    ("rock", "playa_este", 8.6, -28.4, 50, 0.65), ("rock", "playa_este", 5.4, -30.2, 10, 0.5),
    # limestone on the spur's falling end (plan-isla-referencia 1d): the cape comes down in a slope with rocks, not a pillar
    ("rock", "cabo_este", 26.0, -4.0, 40, 0.35), ("rock", "cabo_este", 24.9, -8.8, 110, 0.4), ("rock", "cabo_este", 25.4, -6.4, 0, 0.45),
    ("fence", "cala", -15.6, -16.4, 0, 1.0), ("fence", "cala", -14.8, -18.2, -10, 1.0), ("fence", "cala", -11.2, -15.0, 90, 1.0),
    # the quarry terrace (cantera): the closed cave (island.json caves) on its sill in the rock face, a boulder on its west and the rockfall of hito 2 on its east, the rails off to
    # the side so nothing stands between the sand and the mouth, the paving, a low wall along the front with its gap on the mouth's line
    ("rock_mound", "cantera") + quarry(-1.6, 3.4) + (0, 0.6),
    ("cobbles", "cantera") + quarry(-0.4, -1.4) + (-45, 0.85),
    # the rock mass over the mouth (plan-isla-referencia 1c): boulders heaped on the face's step (frente_mina) round the cave
    ("rock_mound", "cantera") + quarry(0.3, 7.2) + (30, 0.7),
    ("rock_mound", "cantera") + quarry(-1.8, 6.9) + (-40, 0.7),
    ("rails", "cantera") + quarry(3.9, -0.9) + (-110, 0.7), ("mine_cart", "cantera") + quarry(4.4, -1.5) + (-110, 1.0),
    ("stone_wall", "cantera") + quarry(-3.3, -3.5) + (-135, 1.0), ("stone_wall", "cantera") + quarry(3.4, -3.5) + (-135, 1.0),
    ("work_shed", "cantera") + quarry(-2.4, -0.9) + (-135, 0.75), ("barrels", "cantera") + quarry(4.0, 1.0) + (0, 1.1),
    ("stone_rock", "cantera") + quarry(-4.2, 2.8) + (20, 1.0), ("stone_rock", "cantera") + quarry(-1.0, 2.0) + (70, 1.1),
    ("stone_rock", "cantera") + quarry(-4.6, 1.2) + (0, 0.9),
    # the workshop terrace (casa, 2.0 m, its own platform): the chute comes down from the pine ledge onto the log pile at the west end;
    # the cabin at the back west; the big shed holds the workbench (bought at its spot) and the saw bench; the small one the planer at the
    # east end; the plank pile and the nut stone at the front; the front wall over the sand fenced with a gap in the middle
    ("log_chute", "pinar") + CHUTE_LOW + (CHUTE_DIR, 1.0),
    ("log_pile", "casa") + LOG_PILE + (-90, 1.0, 0.0),
    ("house_wood", "casa", -4.0, -3.4, -90, 1.0),
    ("work_shed", "casa", 1.5, -3.2, -90, 1.2),
    ("workbench", "casa", 0.2, -3.2, -90, 1.0),
    ("better_saw_bench", "casa", 2.8, -3.2, -90, 1.0),
    ("work_shed", "casa", 4.3, -7.0, 180, 0.85),
    ("planer", "casa", 4.1, -7.0, 180, 1.0),
    ("plank_pile", "casa", 1.6, -8.6, -90, 1.0, 0.0),
    ("nut_stone", "casa", -0.4, -10.0, -80, 1.0),
    ("plank_stack", "casa", 4.2, -9.1, 90, 1.0),
    # the yard's dressing (plan-isla-referencia 1d), clear of the walk from the pile to the benches
    ("log_stack", "casa", -5.2, -9.6, 0, 0.8), ("barrels", "casa", 5.6, -2.0, 0, 1.0), ("wheelbarrow", "casa", -1.0, -7.0, 30, 1.0),
    ("fence", "casa", -5.0, -10.4, 90, 1.0), ("fence", "casa", -2.5, -10.4, 90, 1.0),
    ("fence", "casa", 2.6, -10.4, 90, 1.0),
    # the water saw on the stream, under the small pines' east rim
    ("water_saw", "arbolitos", 12.4, 16.7, -69, 1.0),
    # Z1 the slope behind the workshop terrace: a few pines by the ramp, logs, limestone and scrub; the rock face's west end
    ("rock", "cuesta", -3.5, -0.8, 0, 0.8), ("rock", "cuesta", 13.9, 2.6, 40, 1.1), ("cliff", "cuesta", 15.5, 3.8, -120, 1.0),
    ("shrub", "cuesta", -2.5, 0.2, 0, 1.0), ("shrub", "cuesta", 8.0, 11.0, 0, 0.9), ("shrub", "ladera", 13.5, -11.5, 0, 1.1), ("shrub", "cuesta", -1.0, 7.0, 0, 0.9),
    ("rock", "cuesta", 10.1, 12.8, 0, 1.2),
    ("stone_rock", "ladera", 12.0, -12.4, 30, 1.0),
    # the slope's dressing (plan-isla-referencia 1d): it is a ramp, so no crates or stacks on it (they would float); scrub and limestone
    ("shrub", "cuesta", -2.0, 4.0, 0, 1.0), ("shrub", "cuesta", -3.2, 6.6, 0, 0.8), ("rock", "cuesta", -1.0, 2.4, 30, 0.55),
    ("shrub", "cuesta", 11.0, 3.4, 0, 0.9), ("shrub", "cuesta", 5.8, 9.8, 0, 0.8),
    # the crop terrace (cultivos), kept for later (plan-isla-referencia 1c): clean, framed by a low dry-stone wall, its gap where the
    # cultivos path comes in; nothing is sown yet
    ("stone_wall", "cultivos", 12.8, 12.4, 90, 1.0), ("stone_wall", "cultivos", 16.8, 12.4, 90, 1.0),
    ("stone_wall", "cultivos", 16.6, 7.4, 90, 1.0), ("stone_wall", "cultivos", 18.4, 10.0, 0, 1.0),
    ("stone_wall", "cultivos", 10.4, 10.4, 0, 1.0),
    # the rocky bank under the quarry (ladera): cypresses, scrub and limestone down to its low cliff over the east sand, no bare meadow
    ("cypress", "ladera", 14.5, -14.5, 0, 1.0), ("cypress", "ladera", 20.5, -13.0, 0, 1.1), ("cypress", "ladera", 18.5, -11.0, 0, 0.9),
    ("shrub", "ladera", 17.0, -16.0, 0, 1.0), ("shrub", "ladera", 11.5, -17.5, 0, 1.0), ("shrub", "ladera", 15.9, -20.5, 0, 1.1),
    ("shrub", "ladera", 24.1, -10.5, 0, 0.9), ("rock", "ladera", 17.5, -17.8, 30, 1.2), ("rock", "ladera", 13.0, -20.5, 0, 1.0),
    ("rock", "ladera", 20.1, -14.5, 70, 1.3), ("rock_mound", "ladera", 13.5, -22.5, 20, 0.45),
    ("pine", "cuesta", -6.0, 8.2, 0, 0.7), ("pine", "cuesta", -3.8, 11.0, 0, 0.75), ("pine", "cuesta", -7.2, 10.8, 0, 0.65),
] + FENCES + pines("pinar", (-14.5, -3.0), (6.9, 7.3), 16, (0.6, 0.85), 8, avoid=PINAR_KEEP, clear=1.6) + [
    # the upper end of the ledge: the second chute rolls into the first, on the same line (plan-isla-referencia 1)
    ("log_chute_high", "pinar") + CHUTE_HIGH + (CHUTE_DIR, 1.0),
] + pines("arbolitos", N(-6, 26), NR(17, 10), 16, (0.55, 0.8), 7, avoid=CLIMB + STREAM + [N(6, 20), N(6, 22), N(7, 18)], clear=2.4) + [
] + pines("repisa", N(-18, 37.5), (5.0, 2.4), 6, (0.6, 0.85), 19, avoid=CLIMB + [N(-12.5, 37.5), N(-11, 36)], clear=2.0) + [
    # the shelf's high rim: four big pines, the prize of the first perks (2 logs, 25 of damage)
    ("pine_big", "arbolitos") + N(-18.0, 30.0) + (40, 1.3), ("pine_big", "arbolitos") + N(-12.0, 34.0) + (-70, 1.35),
    ("pine_big", "arbolitos") + N(4.0, 33.5) + (110, 1.3), ("pine_big", "arbolitos") + N(9.5, 29.0) + (-20, 1.4),
    ("shrub", "arbolitos") + N(-16.0, 25.0) + (0, 1.0), ("shrub", "arbolitos", 4.4, 19.2, 0, 1.0), ("rock", "arbolitos") + N(-19.0, 31.0) + (0, 1.0),
] + pines("bosque", N(8, 54), NR(23, 13), 26, (1.25, 1.5), 11, avoid=CLIMB + STREAM + VEGA_PATH + [N(17, 47), N(11, 36)], clear=2.4, element="pine_big") + [
    # the log flume's mouth on the stream's east bank (goal log_flume after hito 1): its spout faces down the stream (hands.json flume line)
    ("flume_mouth", "bosque", 13.4, 29.3, -110, 1.0),
    # Z4 the vega (opens with hito 2): olives
    ("clay_pit", "vega") + N(-30.0, 60.0) + (-20, 0.75),
    ("olive", "vega") + N(-32.0, 70.0) + (0, 1.0), ("olive", "vega") + N(-24.0, 72.0) + (0, 1.1), ("olive", "vega") + N(-34.0, 61.0) + (0, 0.9),
    ("olive", "vega") + N(-21.0, 66.5) + (0, 1.0),
    # Z5 the upland: a few pines on its rim
    ("pine", "alta") + N(30.0, 82.0) + (0, 1.2), ("pine", "alta") + N(6.0, 92.0) + (0, 1.1), ("pine", "alta") + N(24.0, 96.0) + (0, 1.3),
    # Z6 the descent: the ruined village (plan-isla-referencia phase 2: nothing floats). The descent is a 30 % slope packed with the
    # zigzag, so the old seven houses hung over it; now two fallen houses on their terraces (island.json rellano_ruina_*) and one more
    # down by the harbour of the other coast (rellano_costa_oeste; the rest of that coast is too near the water to level), the well and the old olive where the slope lets them stand
    ("ruin_house", "bajada", 24.6, 64.6, -90, 1.0), ("ruin_house", "bajada", 8.2, 68.3, -60, 0.8),
    ("ruin_house", "otra_costa", -7.5, 80.5, -90, 1.0),
    ("well", "bajada", 21.5, 65.0, 0, 1.0), ("olive", "bajada", 21.2, 67.6, 0, 1.3),
    # the other coast: the natural pier
    ("pier", "otra_costa") + N(9.0, 132.5) + (90, 1.0),
    # the lighthouse ruin on its rocks
    ("ruin_lighthouse", "faro", 34.5, 76.0, -70, 1.0),   # along the ledge's long axis (phase 2: it hung over the ledge's rim)
    # Z7 the summit: a cypress by the bench of the top
    ("bench_top", "cuspide") + N(-24.0, 125.5) + (120, 1.0), ("cypress", "cuspide") + N(-27.0, 123.0) + (0, 1.0),
]

# phase 2 of plan-isla-referencia (nothing floats): placements the scatters or the hand layout left over a slope, moved to the nearest spot
# where they stand on the game's own ground (tests/incremental_data "grounded"). (element, x, y) as laid above -> (x, y, facing); the
# facing None keeps the old one. Every key must match one placement.
SETTLE = {
    ("sale_stall", -3.6, -13.2): (-3.85, -13.2, -75),
    ("log_stack", -8.6, -16.4): (-8.6, -16.4, 30),
    ("shrub", 15.9, -20.5): (15.53, -19.85, None),
    ("shrub", 24.1, -10.5): (23.73, -9.85, None),
    ("rock", 17.5, -17.8): (17.5, -17.3, -45),
    ("rock", 20.1, -14.5): (19.85, -14.5, 40),
    ("rock", 26.0, -4.0): (25.5, -4.0, -50),
    ("rock", 24.9, -8.8): (24.4, -8.8, -310),
    ("rock", 25.4, -6.4): (24.9, -6.4, -30),
    ("pine", -15.1, 24.0): (-15.1, 23.5, None),
    ("pine_big", 3.6, 26.4): (5.1, 26.4, None),
    ("pine_big", -3.3, 27.6): (-5.3, 27.6, None),
    ("bench_top", -18.0, 75.7): (-17.25, 77.0, -300),
}

def _settle(rows):
    out, used = [], set()
    for r in rows:
        key = next((k for k in SETTLE if k[0] == r[0] and abs(k[1] - r[2]) < 0.06 and abs(k[2] - r[3]) < 0.06), None)
        if key:
            used.add(key)
            x, y, facing = SETTLE[key]
            r = (r[0], r[1], x, y, r[4] if facing is None else facing) + tuple(r[5:])
        out.append(r)
    assert used == set(SETTLE), "SETTLE keys that match no placement: %s" % (set(SETTLE) - used)
    return out

LAYOUT_V2 = _settle(LAYOUT_V2)
