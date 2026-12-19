# Level design v2 (documentation/01_diseno/incremental_isla/v2/diseno-nivel-isla.md): the island is a climb by zones and caves. This batch
# holds the pieces of the new geography (closed cave mouths, the rubble of the hitos' passes and their pillars, the ruined village, the
# lighthouse ruin on its rocks, the bench of the top, the boat of the cove) and THE LAYOUT: every placement by zone, in the plan's
# coordinates [x, y] (isla-v2-cenital.png). The LAYOUT of the other batches is the discarded ring layout and is no longer written.
import math
from common import P, M, part, E

MODELS = {
    "inc_stone_rock": M("a limestone boulder, 1.4 m: a pale, rounded, cracked rock half sunk in the ground with two smaller stones at its foot.", [
        P("Boulder", "blob", "inc_limestone", (0, 0.45, 0), (1.3, 0.95, 1.1), detail=2, rough=0.35),
        P("Stone", "blob", "inc_limestone", (0.75, 0.12, 0.35), (0.38, 0.26, 0.32), detail=1, rough=0.4, count=2, layout="scatter", radius=0.5),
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
        P("Face", "blob", "inc_limestone", (0, 1.6, -0.9), (2.6, 1.9, 1.2), detail=2, rough=0.3, flat=-0.5),
        P("Dark", "blob", "inc_hollow", (0, 1.0, 0.05), (1.1, 1.15, 0.35), detail=2, rough=0.05),
        P("Post", "box", "inc_wood", (-1.1, 1.05, 0.25), (0.18, 2.1, 0.18), count=1),
        P("Post Right", "box", "inc_wood", (1.1, 1.05, 0.25), (0.18, 2.1, 0.18)),
        P("Lintel", "box", "inc_wood", (0, 2.15, 0.25), (2.5, 0.2, 0.22)),
        P("Stones", "blob", "inc_limestone", (0, 0.35, 0.3), (0.32, 0.3, 0.28), count=7, layout="scatter", radius=0.8, detail=1, rough=0.35, jitter=0.4),
        P("Stones Top", "blob", "inc_limestone", (0, 1.0, 0.25), (0.28, 0.26, 0.24), count=3, layout="row", spacing=0.55, detail=1, rough=0.35),
    ]),
    "inc_rubble": M("the rockfall that closes a hito's pass: a heap of limestone blocks and boulders across the path, 4 m wide.", [
        P("Boulder", "blob", "inc_limestone", (0, 0.8, 0), (1.5, 1.0, 1.0), detail=2, rough=0.35),
        P("Boulder Side", "blob", "inc_limestone", (0, 0.5, 0), (0.8, 0.65, 0.7), count=4, layout="ring", radius=1.7, detail=2, rough=0.35, jitter=0.3),
        P("Block", "box", "inc_limestone", (0, 0.25, 0.9), (0.6, 0.5, 0.5), count=3, layout="scatter", radius=1.6, jitter=0.6),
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
    "rubble_pass": E("node", [4.2, 2.4], 1.8, [part("inc_rubble")], obstacle=2.1, note="closes a hito's pass until it is bought (island.json passes)"),
    "hito_pillar": E("prop", [0.7, 0.7], 1.7, [part("inc_hito_pillar")], obstacle=0.35, note="where the hito's work is bought and stays dated"),
    "ruin_house": E("building", [4.2, 4.2], 2.2, [part("inc_ruin_house")], obstacle=2.0, note="the old village: rebuilt house by house (v2 4.1), no neighbours"),
    "ruin_lighthouse": E("building", [6.0, 4.6], 6.4, [part("inc_ruin_lighthouse")], obstacle=2.2, note="rebuilt in phases as the final work (v2 4.2)"),
    "well": E("prop", [1.7, 1.5], 2.1, [part("inc_well")], obstacle=0.8),
    "bench_top": E("prop", [1.8, 0.6], 1.0, [part("inc_bench_top")], note="the easter egg of the top: sit with E (phase 2)"),
    "stone_rock": E("node", [1.4, 1.2], 1.0, [part("inc_stone_rock")], obstacle=0.6, note="a limestone boulder to strike for stone (plan-bucle-base A2)"),
    "dock": E("prop", [2.0, 7.0], 1.2, [part("inc_dock")], note="the wooden dock in the cove (plan-serreria 8): the wood leaves from here; the boat moored at its side"),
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

CLIMB = along([(2, -18), (4, -14), (6.5, -8), (7, -4), (11, 1), (2, 5), (10, 10), (4, 15), (-2, 21), (-4, 33), (-2, 40), (2, 46), (10, 55), (8, 66), (10, 72)])
STREAM = along([(18, 64), (16, 52), (12, 40), (8, 30), (20, 20), (22, 6), (12, -8), (6, -20)])
VEGA_PATH = along([(2, 46), (-8, 52), (-16, 60), (-24, 64)])

# (element, zone, x, y, facing, scale[, fill]): plan metres; facing = plan degrees of the element's front (+x = 0, +y = 90, toward the cove = -90)
LAYOUT_V2 = [
    # Z0 the cove: the boat on the sand by the spawn
    # the dock where the wood leaves (plan-serreria 8): the boat moored at its side, the sell box at its root
    ("dock", "cala", -6.0, -18.6, 0, 1.0),
    # stones to strike (plan-bucle-base A2): at the foot of the headlands and along the slope
    ("stone_rock", "cala", -13.0, -15.5, 20, 1.0), ("stone_rock", "cala", 12.5, -15.0, 70, 1.1),
    ("stone_rock", "cuesta", 15.0, 3.0, 0, 1.0), ("stone_rock", "cuesta", -3.0, 8.0, 40, 0.9),
    ("boat", "cala", -3.4, -18.4, 170, 1.0),
    # the house terrace (2 m, 22 x 13 m; propuesta-bucle-monedas.md 5): the path climbs along its east edge; the house at the west end (its
    # repair, house_wood, stands on the same spot), the shed behind, the workbench by the path, the improved bench, the piles and the sell box
    # along the front over the sand, at least 3 m apart
    # the house: only the home now (plan-serreria 2026-12-19), at the back of the terrace facing the cove
    ("house_wood", "casa", -11.5, -2.5, -80, 1.0),
    # the small sawmill in the order the wood goes, from the path's arrival (east) toward the sea (west): the water saw by the stream,
    # the log pile where the chute ends, the workbench, the saw bench, the planer, the plank pile, the sell box at the edge over the sand
    ("water_saw", "casa", 10.0, -10.5, 180, 1.0),
    ("log_pile", "casa", 3.5, -9.0, -90, 1.0, 0.0),
    ("workbench", "casa", 1.0, -5.5, -90, 1.0),
    ("better_saw_bench", "casa", -2.5, -6.0, -90, 1.0),
    ("planer", "casa", -6.0, -6.5, -90, 1.0),
    ("plank_pile", "casa", -8.5, -9.0, -90, 1.0, 0.0),
    ("sell_box", "cala", -7.5, -15.5, -90, 1.0),
    ("nut_stone", "casa", -4.0, -10.5, -80, 1.0),
    # Z1 the slope: only limestone and scrub along the zigzag (nothing to strike but wood before its age; propuesta-bucle-monedas.md 4)
    ("rock", "cuesta", -5.0, 3.5, 0, 0.8), ("rock", "cuesta", 15.0, 5.0, 40, 1.1), ("cliff", "cuesta", 19.5, 8.5, -120, 1.0),
    ("shrub", "cuesta", -3.0, 1.0, 0, 1.0), ("shrub", "cuesta", 13.0, 16.0, 0, 0.9),
] + pines("arbolitos", (-6, 26), (17, 10), 16, (0.55, 0.8), 7, avoid=CLIMB + STREAM + [(6, 20), (6, 22), (7, 18)]) + [
    # the log chute's mouth at the shelf's edge (its site: 20 planks; propuesta-mejoras-mano.md 2), facing down to the cove
    ("log_chute", "arbolitos", 6.0, 20.0, -95, 1.0),
    # the high ledge (plan-serreria 5): its pines and the second chute, its mouth toward the first one's
    ("log_chute_high", "repisa", -12.5, 37.5, -58, 1.0),
] + pines("repisa", (-18, 37.5), (5.0, 2.6), 6, (0.6, 0.85), 19, avoid=CLIMB + [(-12.5, 37.5), (-11, 36)]) + [
    # the shelf's high rim: four big pines, the prize of the first perks (2 logs, 25 strikes by hand)
    ("pine_big", "arbolitos", -18.0, 30.0, 40, 1.3), ("pine_big", "arbolitos", -12.0, 34.0, -70, 1.35), ("pine_big", "arbolitos", 4.0, 33.5, 110, 1.3),
    ("pine_big", "arbolitos", 9.5, 29.0, -20, 1.4),
    ("shrub", "arbolitos", -16.0, 25.0, 0, 1.0), ("shrub", "arbolitos", 6.0, 31.0, 0, 1.0), ("rock", "arbolitos", -19.0, 31.0, 0, 1.0),
] + pines("bosque", (8, 54), (23, 13), 26, (1.25, 1.5), 11, avoid=CLIMB + STREAM + VEGA_PATH + [(17, 47), (11, 36)], clear=3.5, element="pine_big") + [
    # Z3 the forest: the water saw on the stream, the log flume down it toward the cove
    # Z4 the vega (opens with hito 2): olives
    ("clay_pit", "vega", -30.0, 60.0, -20, 0.75),
    ("olive", "vega", -32.0, 70.0, 0, 1.0), ("olive", "vega", -24.0, 72.0, 0, 1.1), ("olive", "vega", -34.0, 61.0, 0, 0.9), ("olive", "vega", -21.0, 66.5, 0, 1.0),
    # Z5 the upland: a few pines on its rim
    ("pine", "alta", 30.0, 82.0, 0, 1.2), ("pine", "alta", 6.0, 92.0, 0, 1.1), ("pine", "alta", 24.0, 96.0, 0, 1.3),
    # Z6 the descent: the ruined village on its lower terraces (a square with its well and old olive, seven fallen houses)
    ("well", "bajada", 22.0, 116.5, 0, 1.0), ("olive", "bajada", 25.0, 114.0, 0, 1.3),
    ("ruin_house", "bajada", 15.0, 113.5, 20, 1.0), ("ruin_house", "bajada", 17.0, 120.5, -30, 1.0), ("ruin_house", "bajada", 29.5, 121.5, -100, 1.0),
    ("ruin_house", "bajada", 34.5, 115.5, 180, 1.0), ("ruin_house", "bajada", 38.0, 108.5, 160, 0.9), ("ruin_house", "bajada", 31.0, 108.0, -110, 1.0),
    ("ruin_house", "bajada", 24.5, 106.5, -80, 0.9),
    # the other coast: the natural pier
    ("pier", "otra_costa", 9.0, 132.5, 90, 1.0),
    # the lighthouse ruin on its rocks
    ("ruin_lighthouse", "faro", 46.0, 126.0, -140, 1.0),
    # Z7 the summit: a cypress by the bench of the top
    ("bench_top", "cuspide", -24.0, 125.5, 120, 1.0), ("cypress", "cuspide", -27.0, 123.0, 0, 1.0),
]
