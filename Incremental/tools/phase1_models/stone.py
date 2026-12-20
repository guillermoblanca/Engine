# The stone (bronze) age and the buildings that tell the ages (diseno-elementos.md 3.2-3.6): the quarry, the tin vein, the block pile, the
# quarry crane, the short belt, the wheat harvester, the pier (goal), the house in its five materials, the wheelbarrow and the cart.
from common import P, M, K, part, E
from copper import vein

MODELS = {
    "inc_quarry": M("limestone quarry (3.2): three stepped benches cut into the rock, cut blocks stacked on the lowest, loose blocks at its foot. Footprint 6x5 m.", [
        P("Bench High", "box", "inc_limestone", (0, 1.5, -1.6), (5.6, 3.0, 1.8)),
        P("Bench Middle", "box", "inc_limestone", (0, 1.0, -0.3), (5.2, 2.0, 1.2)),
        P("Bench Low", "box", "inc_limestone", (0, 0.45, 0.8), (4.8, 0.9, 1.0)),
        P("Rock Back", "blob", "inc_limestone", (0, 2.6, -2.2), (3.2, 1.0, 1.2), detail=2, rough=0.3),
        P("Cut Block", "box", "inc_limestone", (0, 1.15, 0.75), (0.6, 0.5, 0.5), count=4, layout="row", spacing=0.9),
        P("Cut Block Top", "box", "inc_limestone", (0, 2.25, -0.35), (0.6, 0.5, 0.5), count=3, layout="row", spacing=1.2),
        P("Loose", "box", "inc_limestone", (0, 0.25, 2.0), (0.5, 0.5, 0.5), count=3, layout="scatter", radius=1.2, jitter=0.6),
        P("Chisel Marks", "box", "inc_hollow", (0, 1.6, 0.31), (4.6, 0.03, 0.02)),
    ]),
    "inc_tin_vein": vein("tin vein (3.2): limestone with light grey patches and square tin crystals (boxes).", "inc_tin", "box", (0.2, 0.32, 0.2), "inc_tin"),
    "inc_block_pile": M("the pile of cut limestone blocks on a pallet: one more layer for every few (fill 0..1).", [
        P("Pallet", "box", "inc_wood", (0, 0.05, 0), (1.5, 0.1, 1.1)),
    ] + [P("Blocks %d" % (k + 1), "box", "inc_limestone", (0, 0.36 + 0.52 * k, 0), (0.6, 0.5, 0.5), count=2 if k < 2 else 1, layout="row", spacing=0.65, show=[k / 3.0, 1]) for k in range(3)]
      + [P("Blocks Back %d" % (k + 1), "box", "inc_limestone", (0, 0.36 + 0.52 * k, -0.52), (0.6, 0.5, 0.5), count=2, layout="row", spacing=0.65, show=[(k + 0.5) / 3.0, 1]) for k in range(2)], variants=1),
    "inc_block": M("one cut limestone block, 0.5 m, on its base.", [P("Block", "box", "inc_limestone", (0, 0.25, 0), (0.6, 0.5, 0.5))]),
    "inc_crane_mast": M("quarry crane (3.4): a wooden mast on a stone foot, braced, with the winch drum at its base.", [
        P("Foot", "box", "inc_limestone", (0, 0.3, 0), (1.4, 0.6, 1.4)),
        P("Mast", "cylinder", "inc_pine_bark", (0, 0.6, 0), (0.3, 5.2, 0.24), sides=8),
        P("Brace", "cylinder", "inc_pine_bark", (0.55, 0.6, 0), (0.12, 2.4, 0.1), (0, 0, 22), sides=6),
        P("Brace Back", "cylinder", "inc_pine_bark", (-0.55, 0.6, 0), (0.12, 2.4, 0.1), (0, 0, -22), sides=6),
        P("Drum", "cylinder", "inc_wood", (0.6, 1.0, -0.4), (0.5, 0.8, 0.5), (90, 0, 0), sides=10),
    ]),
    "inc_crane_arm": M("the crane's arm, turning about the mast (its origin): the boom, the rope and the block hanging from it.", [
        P("Boom", "box", "inc_pine_bark", (1.6, 0.0, 0), (3.6, 0.2, 0.2), (0, 0, 6)),
        P("Stay", "box", "inc_dry_grass", (0.8, 0.45, 0), (1.9, 0.03, 0.03), (0, 0, -18)),
        P("Rope", "box", "inc_dry_grass", (3.2, -1.2, 0), (0.03, 2.2, 0.03)),
        P("Hung Block", "box", "inc_limestone", (3.2, -2.55, 0), (0.6, 0.5, 0.5)),
        P("Sling", "box", "inc_dry_grass", (3.2, -2.28, 0), (0.64, 0.04, 0.54)),
    ]),
    "inc_belt": M("short belt (3.4): a 3 m module, a dark band over rollers on legs; things ride on it.", [
        P("Band", "box", "inc_hollow", (0, 0.82, 0), (3.0, 0.05, 0.6)),
        P("Frame", "box", "inc_wood", (0, 0.76, 0.33), (3.1, 0.12, 0.06)),
        P("Frame Back", "box", "inc_wood", (0, 0.76, -0.33), (3.1, 0.12, 0.06)),
        P("Roller", "cylinder", "inc_iron", (0, 0.78, -0.3), (0.12, 0.6, 0.12), (90, 0, 0), sides=8, count=5, layout="row", spacing=0.7),
        P("Leg", "box", "inc_wood", (0, 0.36, 0.3), (0.07, 0.72, 0.07), count=2, layout="row", spacing=2.6),
        P("Leg Back", "box", "inc_wood", (0, 0.36, -0.3), (0.07, 0.72, 0.07), count=2, layout="row", spacing=2.6),
    ]),
    "inc_harvester_body": M("wheat harvester (3.4): a cart with the reel at the front and the hopper of grain at the back, its shafts.", [
        P("Bed", "box", "inc_wood", (0, 0.75, 0), (1.4, 0.12, 2.2)),
        P("Hopper", "box", "inc_wood", (0, 1.2, -0.6), (1.3, 0.8, 0.9)),
        P("Grain", "box", "inc_wheat", (0, 1.62, -0.6), (1.2, 0.05, 0.8)),
        P("Reel Arm", "box", "inc_pine_bark", (0.68, 1.05, 1.1), (0.06, 0.06, 0.9), (20, 0, 0)),
        P("Reel Arm Back", "box", "inc_pine_bark", (-0.68, 1.05, 1.1), (0.06, 0.06, 0.9), (20, 0, 0)),
        P("Cutter", "box", "inc_iron", (0, 0.35, 1.45), (1.6, 0.05, 0.25)),
        P("Shaft", "box", "inc_pine_bark", (0.4, 0.6, -1.9), (0.06, 0.06, 1.6), count=2, layout="row", spacing=0.8),
        P("Axle", "cylinder", "inc_iron", (0.8, 0.5, 0), (0.08, 1.6, 0.08), (0, 0, 90), sides=6),
    ]),
    "inc_reel": M("the harvester's reel: four slats round an axle. Flat, its axle along Y.", [
        P("Axle", "cylinder", "inc_iron", (0, -0.75, 0), (0.06, 1.5, 0.06), sides=6),
        P("Slat", "box", "inc_wood", (0, 0, 0), (0.06, 1.5, 0.12), count=4, layout="ring", radius=0.38),
    ]),
    "inc_disc_wheel": M("a solid cart wheel of 1 m: a plank disc with a dark cross so it reads turning, the hub. Flat, its axle along Y.", [
        P("Disc", "cylinder", "inc_pine_bark", (0, -0.05, 0), (1.0, 0.1, 1.0), sides=12),
        P("Cross", "box", "inc_hollow", (0, 0.055, 0), (0.9, 0.012, 0.08)),
        P("Cross Other", "box", "inc_hollow", (0, 0.055, 0), (0.08, 0.012, 0.9)),
        P("Hub", "cylinder", "inc_iron", (0, -0.1, 0), (0.18, 0.2, 0.18), sides=8),
    ]),
    "inc_pier": M("pier (3.5, goal of the stone age): a walk of planks on piles out over the water, a mooring post, the nets on a rail. Origin on the shore, the walk toward +Z.", [
        P("Deck", "box", "inc_wood", (0, 0.55, 4.0), (1.8, 0.08, 8.0)),
        P("Deck Seam", "box", "inc_pine_bark", (0, 0.6, 0.5), (1.8, 0.01, 0.03), count=1),
        P("Pile", "cylinder", "inc_pine_bark", (0, -2.0, 1.5), (0.22, 2.6, 0.2), sides=8, count=4, layout="row", spacing=1.0),
        P("Pile Far", "cylinder", "inc_pine_bark", (0, -2.0, 4.5), (0.22, 2.6, 0.2), sides=8, count=4, layout="row", spacing=1.0),
        P("Pile End", "cylinder", "inc_pine_bark", (0, -2.0, 7.7), (0.22, 3.0, 0.2), sides=8, count=2, layout="row", spacing=1.6),
        P("Bollard", "cylinder", "inc_pine_bark", (0.7, 0.55, 7.2), (0.18, 0.5, 0.16), sides=8),
        P("Rail", "box", "inc_pine_bark", (-0.85, 1.0, 3.0), (0.06, 0.06, 3.0)),
        P("Rail Post", "box", "inc_pine_bark", (-0.85, 0.78, 3.0), (0.06, 0.45, 0.06), count=1),
        P("Net", "box", "inc_dry_grass", (-0.85, 0.8, 3.0), (0.02, 0.4, 2.6)),
    ]),
    "inc_boat": M("the cove's rowing boat (Blender model): a curved clinker hull, blue strakes lapped one over another, a wooden gunwale and inside, two thwarts and an oar. Built on its waterline.", [
        K("Boat", "inc_boat", "inc_shutter"),
    ]),
    "inc_house_branches": M("house, phase 1 (3.5): a cone of branches and dry grass over a ring of stones, the dark doorway.", [
        P("Cone", "cylinder", "inc_dry_grass", (0, 0.15, 0), (3.4, 2.8, 0.15), sides=10),
        P("Stick", "cylinder", "inc_pine_bark", (0, 2.6, 0), (0.06, 0.8, 0.02), sides=5, count=3, layout="ring", radius=0.08),
        P("Door", "box", "inc_hollow", (0, 0.65, 1.38), (0.75, 1.3, 0.35), (-20, 0, 0)),
        P("Stones", "blob", "inc_limestone", (0, 0.08, 0), (0.22, 0.14, 0.2), count=10, layout="ring", radius=1.75, detail=1, rough=0.3),
    ]),
    "inc_house_wood": M("house, phase 2 (3.5, Blender model): board walls on a frame of squared posts over a plinth of limestone blocks, a gable roof of barrel tiles with a stone chimney, a plank door with a stone step, a window with open blue shutters.", [
        K("House", "inc_house_wood", "inc_wood"),
    ]),
    "inc_house_adobe": M("house, phase 3 (3.5): thick adobe walls, a flat roof on beams whose ends show, the door and one window.", [
        P("Walls", "box", "inc_clay", (0, 1.2, 0), (4.2, 2.4, 4.2)),
        P("Roof", "box", "inc_clay", (0, 2.5, 0), (4.5, 0.2, 4.5)),
        P("Beam End", "cylinder", "inc_pine_bark", (0, 2.3, 2.15), (0.14, 0.4, 0.14), (90, 0, 0), sides=6, count=5, layout="row", spacing=0.9),
        P("Door", "box", "inc_hollow", (0.6, 1.05, 2.11), (0.9, 2.1, 0.04)),
        P("Window", "box", "inc_hollow", (-1.1, 1.5, 2.11), (0.6, 0.6, 0.04)),
        P("Bench", "box", "inc_clay", (-1.1, 0.25, 2.4), (1.6, 0.5, 0.5)),
    ]),
    "inc_house_lime": M("house, phase 4 (3.5): whitewashed walls, a terracotta gable roof, blue door and shutters, bougainvillea at the corner, a chimney.", [
        P("Walls", "box", "inc_lime", (0, 1.2, 0), (4.2, 2.4, 4.2)),
        P("Gable", "box", "inc_lime", (0, 2.65, 0), (2.9, 0.75, 4.15)),
        P("Roof Left", "box", "inc_terracotta", (-1.15, 3.0, 0), (2.7, 0.1, 4.6), (0, 0, 28)),
        P("Roof Right", "box", "inc_terracotta", (1.15, 3.0, 0), (2.7, 0.1, 4.6), (0, 0, -28)),
        P("Ridge", "cylinder", "inc_terracotta", (0, 3.62, -2.3), (0.22, 4.6, 0.22), (90, 0, 0), sides=6),
        P("Door", "box", "inc_shutter", (0.6, 1.05, 2.11), (0.9, 2.1, 0.05)),
        P("Shutter", "box", "inc_shutter", (-1.05, 1.5, 2.11), (0.35, 0.7, 0.05), count=2, layout="row", spacing=0.75),
        P("Window", "box", "inc_hollow", (-1.05, 1.5, 2.1), (0.4, 0.6, 0.04)),
        P("Chimney", "box", "inc_lime", (1.2, 3.4, -1.0), (0.45, 1.2, 0.45)),
        P("Bougainvillea", "blob", "inc_bougainvillea", (2.15, 1.5, 1.85), (0.4, 1.0, 0.4), detail=2, rough=0.45),
        P("Bougainvillea Top", "blob", "inc_bougainvillea", (2.1, 2.45, 1.3), (0.35, 0.35, 0.75), detail=2, rough=0.45),
        P("Leaves", "blob", "inc_olive", (2.05, 0.9, 1.9), (0.45, 0.6, 0.45), detail=1, rough=0.4),
        P("Step", "box", "inc_lime", (0.6, 0.08, 2.45), (1.3, 0.16, 0.6)),
    ]),
    "inc_house_brick": M("house, phase 5 (3.5): brick walls on a limestone plinth, a terracotta roof with white eaves, blue shutters, two storeys of windows.", [
        P("Plinth", "box", "inc_limestone", (0, 0.25, 0), (4.4, 0.5, 4.4)),
        P("Walls", "box", "inc_terracotta", (0, 2.0, 0), (4.2, 3.0, 4.2)),
        P("Eave", "box", "inc_lime", (0, 3.55, 0), (4.5, 0.12, 4.5)),
        P("Roof Left", "box", "inc_terracotta", (-1.15, 4.1, 0), (2.7, 0.1, 4.7), (0, 0, 28)),
        P("Roof Right", "box", "inc_terracotta", (1.15, 4.1, 0), (2.7, 0.1, 4.7), (0, 0, -28)),
        P("Gable", "box", "inc_terracotta", (0, 3.85, 0), (2.9, 0.6, 4.15)),
        P("Door", "box", "inc_shutter", (0, 1.55, 2.11), (1.0, 2.1, 0.05)),
        P("Window", "box", "inc_hollow", (-1.2, 2.9, 2.11), (0.5, 0.7, 0.04), count=2, layout="row", spacing=2.4),
        P("Shutter", "box", "inc_shutter", (-1.2, 2.9, 2.12), (0.25, 0.7, 0.05), count=4, layout="row", spacing=0.8),
        P("Lintel", "box", "inc_lime", (0, 2.68, 2.13), (1.2, 0.12, 0.05)),
    ]),
    "inc_wheelbarrow": M("wheelbarrow (3.6, age 2, Blender model): a splayed tray of boards on two shafts, two legs, a spoked wooden wheel with an iron tyre, a heap of clay.", [
        K("Wheelbarrow", "inc_wheelbarrow", "inc_wood"),
    ]),
    "inc_cart": M("cart (3.6, age 4): a bed of planks with low sides on an axle, the shafts in front; it carries a load of blocks.", [
        P("Bed", "box", "inc_wood", (0, 0.85, 0), (1.4, 0.1, 2.4)),
        P("Side", "box", "inc_wood", (0.68, 1.05, 0), (0.06, 0.35, 2.4)),
        P("Side Other", "box", "inc_wood", (-0.68, 1.05, 0), (0.06, 0.35, 2.4)),
        P("Axle", "cylinder", "inc_iron", (0.8, 0.5, 0), (0.08, 1.6, 0.08), (0, 0, 90), sides=6),
        P("Shaft", "box", "inc_pine_bark", (0.4, 0.75, 1.9), (0.06, 0.06, 1.6), count=2, layout="row", spacing=0.8),
        P("Load", "box", "inc_limestone", (0, 1.15, -0.4), (0.5, 0.45, 0.45), count=2, layout="row", spacing=0.6),
    ]),
}

def wheel(pos, rpm=20):
    return part("inc_disc_wheel", pos, (0, 0, 90), motion={"type": "spin", "axis": [0, 1, 0], "rpm": rpm})

ELEMENTS = {
    "quarry": E("node", [6, 5], 3.6, [part("inc_quarry")], obstacle=2.6),
    "tin_vein": E("node", [3, 2.4], 2.2, [part("inc_tin_vein")], obstacle=1.3, note="read by colour (light grey) and by shape (boxes)"),
    "block_pile": E("pile", [1.5, 1.1], 1.7, [part("inc_block_pile")]),
    "quarry_crane": E("machine", [3.0, 1.6], 5.8, [part("inc_crane_mast"), part("inc_crane_arm", (0, 5.4, 0), motion={"type": "swing", "axis": [0, 1, 0], "amplitude": 50, "period": 9.0})],
                      obstacle=0.9, note="layer 2: the arm swings the hanging block from the face to the belt"),
    "short_belt": E("machine", [3.1, 0.7], 1.1, [part("inc_belt")] + [part("inc_block", (-1.5, 0.85, 0), (0, 90, 0), motion={"type": "slide", "axis": [0, 0, 1], "amplitude": 3.0, "period": 6.0, "phase": ph}) for ph in (0.0, 0.5)],
                    note="layer 3: blocks ride it on their own; modules chain end to end"),
    "wheat_harvester": E("machine", [1.8, 4.6], 1.8, [part("inc_harvester_body"), part("inc_reel", (0, 1.05, 1.5), (0, 0, 90), motion={"type": "spin", "axis": [0, 1, 0], "rpm": 25}),
                                                     wheel((0.82, 0.5, 0)), wheel((-0.82, 0.5, 0))],
                         obstacle=1.0, big=True, note="layer 2: the reel turns, the grain fills the hopper"),
    "pier": E("building", [2.0, 8.0], 1.5, [part("inc_pier"), part("inc_boat", (1.9, -0.05, 5.0), motion={"type": "shuttle", "axis": [0, 1, 0], "amplitude": 0.05, "period": 3.5})],
              obstacle=0.0, big=True, note="goal of the stone age; the boat rocks on the swell"),
    "house_branches": E("building", [3.6, 3.6], 3.0, [part("inc_house_branches")], obstacle=1.6, note="the house tells the age: branches"),
    "house_wood": E("building", [4.4, 4.6], 3.8, [part("inc_house_wood")], obstacle=2.1, note="wood"),
    "house_adobe": E("building", [4.5, 4.6], 2.7, [part("inc_house_adobe")], obstacle=2.1, note="adobe"),
    "house_lime": E("building", [4.6, 4.6], 4.0, [part("inc_house_lime")], obstacle=2.1, big=True, note="whitewash, tiles, blue shutters, bougainvillea"),
    "house_brick": E("building", [4.6, 4.7], 4.8, [part("inc_house_brick")], obstacle=2.2, big=True, note="brick"),
    "wheelbarrow": E("prop", [0.8, 1.6], 0.8, [part("inc_wheelbarrow")], note="age 2: carry more"),
    "cart": E("prop", [1.8, 3.4], 1.4, [part("inc_cart"), wheel((0.82, 0.5, 0), 0.0001), wheel((-0.82, 0.5, 0), 0.0001)], note="age 4: carry more"),
}
