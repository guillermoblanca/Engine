# The iron and glass ages (diseno-elementos.md 3.2-3.6): the iron and flint veins, the silica sand, the anvil and forge, the glassworks, the
# trip hammer, the machine works, the smithy (goal of the iron age), the lighthouse (final goal) and the tools in hand.
from common import P, M, part, E
from copper import vein

FIRE = {"type": "flicker", "period": 0.7, "amplitude": 0.18}

def tool(note, head_material, head):
    # a tool in hand: a handle 0.7 m along Y and its head of the age's material (diseno-elementos 3.6)
    return M(note, [P("Handle", "cylinder", "inc_pine_bark", (0, 0, 0), (0.045, 0.75, 0.04), sides=6)] + [dict(h, material=head_material) if "material" not in h else h for h in head])

def axe_head():
    return [P("Head", "box", "inc_iron", (0.07, 0.66, 0), (0.18, 0.1, 0.05)), P("Edge", "box", "inc_iron", (0.17, 0.66, 0), (0.04, 0.16, 0.035))]

def with_material(parts, material):
    for p in parts:
        p["material"] = material
    return parts

MODELS = {
    "inc_iron_vein": vein("iron vein (3.2): limestone with rust patches and dark iron crystals (blades of boxes).", "inc_iron", "box", (0.1, 0.45, 0.22), "inc_iron_ore"),
    "inc_flint_vein": vein("flint nodules (3.2): limestone with blue-grey patches and flint shards (cones).", "inc_flint", "cylinder", (0.22, 0.3, 0.0), "inc_flint"),
    "inc_sand_heap": M("silica sand of the lighthouse hill: a pale heap with a few shells.", [
        P("Heap", "blob", "inc_sand", (0, 0.2, 0), (1.3, 0.45, 1.1), detail=2, rough=0.15, flat=-0.4),
        P("Heap Small", "blob", "inc_sand", (0.9, 0.12, 0.5), (0.6, 0.25, 0.5), detail=1, rough=0.15),
        P("Shell", "blob", "inc_lime", (0, 0.05, 0), (0.06, 0.03, 0.05), count=4, layout="scatter", radius=1.2, detail=0),
    ]),
    "inc_iron_pile": M("iron bars crossed on a stump: one more layer for every few (fill 0..1).", [
        P("Stump", "cylinder", "inc_pine_bark", (0, 0, 0), (0.7, 0.25, 0.65), sides=10),
    ] + [P("Bars %d" % (k + 1), "box", "inc_iron", (0, 0.29 + 0.06 * k, 0), (0.08, 0.05, 0.55) if k % 2 == 0 else (0.55, 0.05, 0.08), count=4, layout="row", spacing=0.12, rot=(0, 0, 0) if k % 2 == 0 else (0, 90, 0), show=[k / 4.0, 1]) for k in range(4)], variants=1),
    "inc_glass_pile": M("glass panes leaning on a frame, turquoise: one more for every few (fill 0..1).", [
        P("Frame", "box", "inc_wood", (0, 0.05, 0), (1.2, 0.1, 0.5)),
        P("Back", "box", "inc_wood", (0, 0.5, -0.22), (1.2, 0.9, 0.05), (-8, 0, 0)),
        P("Pane", "box", "inc_turquoise", (0, 0.48, -0.12), (0.34, 0.8, 0.02), (-10, 0, 0), count=3, layout="row", spacing=0.38, show=[0, 1], progressive=True),
    ], variants=1),
    "inc_anvil": M("anvil and forge (3.3): the anvil (box and horn) on a stump, the forge of stone with its bed of embers, the quench trough.", [
        P("Stump", "cylinder", "inc_pine_bark", (0, 0, 0), (0.55, 0.6, 0.5), sides=10),
        P("Anvil", "box", "inc_iron", (0, 0.72, 0), (0.55, 0.24, 0.22)),
        P("Anvil Waist", "box", "inc_iron", (0, 0.63, 0), (0.3, 0.1, 0.18)),
        P("Horn", "cylinder", "inc_iron", (0.27, 0.72, 0), (0.18, 0.32, 0.0), (0, 0, -90), sides=8),
        P("Bar", "box", "inc_fire", (-0.08, 0.86, 0.02), (0.3, 0.03, 0.04)),
        P("Forge", "box", "inc_limestone", (-1.3, 0.45, -0.1), (1.0, 0.9, 0.9)),
        P("Embers", "box", "inc_ember", (-1.3, 0.91, -0.1), (0.7, 0.03, 0.6)),
        P("Hood", "cylinder", "inc_limestone", (-1.3, 0.9, -0.1), (0.95, 0.7, 0.35), sides=4, rot=(0, 45, 0)),
        P("Flue", "box", "inc_limestone", (-1.3, 2.1, -0.1), (0.3, 1.0, 0.3)),
        P("Trough", "box", "inc_pine_bark", (1.0, 0.25, -0.15), (0.45, 0.5, 0.8)),
        P("Water", "box", "inc_hollow", (1.0, 0.51, -0.15), (0.38, 0.02, 0.72)),
    ]),
    "inc_hammer": M("the smith's hammer, its pivot at the wrist (origin): the handle along X and the head at its end.", [
        P("Handle", "box", "inc_pine_bark", (0.2, 0, 0), (0.4, 0.04, 0.04)),
        P("Head", "box", "inc_iron", (0.38, -0.03, 0), (0.08, 0.12, 0.08)),
    ]),
    "inc_glass_furnace": M("glassworks (3.3): a round brick furnace with a glowing mouth, the blowing pipes on a rack, panes leaning against the bench.", [
        P("Dome", "blob", "inc_terracotta", (0, 0.8, 0), (1.0, 0.95, 1.0), detail=2, rough=0.05, flat=-0.6),
        P("Base", "cylinder", "inc_terracotta", (0, 0, 0), (2.2, 0.3, 2.2), sides=12),
        P("Mouth", "box", "inc_hollow", (0, 0.75, 0.9), (0.4, 0.35, 0.2)),
        P("Chimney", "cylinder", "inc_terracotta", (0, 1.6, -0.3), (0.35, 0.9, 0.3), sides=8),
        P("Bench", "box", "inc_wood", (1.5, 0.45, 0.3), (1.2, 0.08, 0.5)),
        P("Bench Leg", "box", "inc_wood", (1.5, 0.22, 0.3), (1.0, 0.44, 0.06)),
        P("Pipe", "cylinder", "inc_iron", (-1.4, 0.0, 0.5), (0.03, 1.4, 0.03), (0, 0, 12), sides=5, count=3, layout="row", spacing=0.15),
        P("Pane", "box", "inc_turquoise", (2.15, 0.45, -0.1), (0.02, 0.8, 0.5), (0, 0, 10), count=2),
        P("Gather", "blob", "inc_ember", (1.15, 0.6, 0.3), (0.08, 0.08, 0.08), detail=1),
    ]),
    "inc_hammer_frame": M("trip hammer (3.4): the stone anvil block, the frame of heavy timbers and the axle of the cam to the water wheel, sparks below.", [
        P("Block", "box", "inc_limestone", (0.9, 0.3, 0), (0.8, 0.6, 0.7)),
        P("Anvil", "box", "inc_iron", (0.9, 0.7, 0), (0.45, 0.2, 0.3)),
        P("Post", "box", "inc_pine_bark", (0, 0.8, 0.45), (0.22, 1.6, 0.22)),
        P("Post Back", "box", "inc_pine_bark", (0, 0.8, -0.45), (0.22, 1.6, 0.22)),
        P("Sill", "box", "inc_pine_bark", (0.3, 0.1, 0), (2.4, 0.2, 1.1)),
        P("Axle", "cylinder", "inc_iron", (-0.7, 0.9, -0.6), (0.14, 1.2, 0.14), (90, 0, 0), sides=8),
        P("Cam Post", "box", "inc_pine_bark", (-0.7, 0.45, 0.5), (0.2, 0.9, 0.2)),
        P("Race", "box", "inc_wood", (-1.6, 0.25, 0), (1.0, 0.5, 1.6)),
        P("Race Water", "box", "inc_turquoise", (-1.6, 0.51, 0), (0.9, 0.02, 1.5)),
    ]),
    "inc_helve": M("the trip hammer's helve: a beam pivoting on its posts (origin), the iron head at the far end over the anvil.", [
        P("Beam", "box", "inc_pine_bark", (0.45, 0, 0), (1.6, 0.18, 0.2)),
        P("Head", "box", "inc_iron", (1.0, -0.15, 0), (0.3, 0.4, 0.3)),
        P("Tail", "box", "inc_iron", (-0.4, 0, 0), (0.2, 0.22, 0.24)),
    ]),
    "inc_works_shed": M("machine works (3.4): a big whitewashed shed with a tiled roof, open at the front; a small crane inside lifts a machine being born.", [
        P("Back Wall", "box", "inc_lime", (0, 1.8, -2.9), (8.0, 3.6, 0.3)),
        P("Side Wall", "box", "inc_lime", (-3.85, 1.8, 0), (0.3, 3.6, 6.0)),
        P("Side Wall Right", "box", "inc_lime", (3.85, 1.8, 0), (0.3, 3.6, 6.0)),
        P("Pillar", "box", "inc_lime", (0, 1.8, 2.85), (0.4, 3.6, 0.4), count=2, layout="row", spacing=3.6),
        P("Lintel", "box", "inc_pine_bark", (0, 3.55, 2.85), (8.0, 0.2, 0.3)),
        P("Roof Front", "box", "inc_terracotta", (0, 4.25, 1.55), (8.6, 0.12, 3.6), (25, 0, 0)),
        P("Roof Back", "box", "inc_terracotta", (0, 4.25, -1.55), (8.6, 0.12, 3.6), (-25, 0, 0)),
        P("Gable", "box", "inc_lime", (0, 3.8, 0), (7.9, 0.5, 5.2)),
        P("Floor", "box", "inc_terracotta", (0, 0.05, 0), (7.6, 0.1, 5.8)),
        P("Crane Post", "box", "inc_pine_bark", (-2.6, 1.6, -2.0), (0.2, 3.2, 0.2)),
        P("Crane Arm", "box", "inc_pine_bark", (-1.3, 3.1, -2.0), (2.8, 0.16, 0.16)),
        P("Rope", "box", "inc_iron", (0.0, 2.3, -2.0), (0.03, 1.6, 0.03)),
        P("Machine", "box", "inc_iron", (0.0, 1.1, -1.6), (1.2, 0.9, 1.0)),
        P("Machine Wheel", "cylinder", "inc_pine_bark", (0.0, 1.1, -1.05), (0.9, 0.1, 0.9), (90, 0, 0), sides=12),
        P("Bench", "box", "inc_pine_bark", (2.4, 0.45, -1.8), (1.8, 0.9, 0.8)),
        P("Lamp Glow", "box", "inc_ember", (2.4, 2.4, -2.72), (0.25, 0.25, 0.05)),
    ]),
    "inc_smithy": M("smithy (goal of the iron age): a stone forge house, open on one side, a tall chimney smoking, the anvil before its door.", [
        P("Walls", "box", "inc_limestone", (0, 1.4, -0.5), (5.0, 2.8, 3.0)),
        P("Roof", "box", "inc_terracotta", (0, 3.05, 0), (5.6, 0.2, 4.4), (-8, 0, 0)),
        P("Post", "box", "inc_pine_bark", (-2.4, 1.4, 1.9), (0.24, 2.8, 0.24), count=1),
        P("Post Right", "box", "inc_pine_bark", (2.4, 1.4, 1.9), (0.24, 2.8, 0.24)),
        P("Opening", "box", "inc_hollow", (0, 1.2, 1.0), (3.2, 2.2, 0.05)),
        P("Hearth Glow", "box", "inc_ember", (-1.0, 0.8, 1.03), (0.9, 0.5, 0.04)),
        P("Chimney", "box", "inc_limestone", (-1.5, 3.6, -1.2), (0.8, 2.6, 0.8)),
        P("Chimney Cap", "box", "inc_hollow", (-1.5, 4.95, -1.2), (0.6, 0.1, 0.6)),
        P("Anvil Stump", "cylinder", "inc_pine_bark", (1.0, 0, 2.6), (0.5, 0.55, 0.45), sides=8),
        P("Anvil", "box", "inc_iron", (1.0, 0.66, 2.6), (0.5, 0.22, 0.2)),
        P("Bars", "box", "inc_iron", (-1.8, 0.3, 2.6), (0.6, 0.3, 0.4)),
    ]),
    "inc_lighthouse_tower": M("lighthouse (final goal, 3.5): a 14 m whitewashed tapering tower with a terracotta band, the gallery and its rail, the lantern room, a dome; the door and windows; a cypress by it in the layout.", [
        P("Plinth", "cylinder", "inc_lime", (0, 0, 0), (5.2, 0.8, 5.0), sides=16),
        P("Tower", "cylinder", "inc_lime", (0, 0.8, 0), (4.0, 9.6, 2.6), sides=16),
        P("Band", "cylinder", "inc_terracotta", (0, 5.0, 0), (3.48, 1.2, 3.3), sides=16),
        P("Band Top", "cylinder", "inc_terracotta", (0, 9.6, 0), (2.85, 0.8, 2.7), sides=16),
        P("Gallery", "cylinder", "inc_iron", (0, 10.4, 0), (3.8, 0.2, 3.8), sides=16),
        P("Rail Post", "box", "inc_iron", (0, 10.9, 0), (0.05, 0.8, 0.05), count=10, layout="ring", radius=1.8),
        P("Rail", "cylinder", "inc_iron", (0, 11.25, 0), (3.6, 0.06, 3.6), sides=16),
        P("Lantern Base", "cylinder", "inc_lime", (0, 10.6, 0), (2.2, 0.6, 2.2), sides=12),
        P("Lantern Post", "box", "inc_iron", (0, 11.2, 0), (0.08, 1.6, 0.08), count=6, layout="ring", radius=1.0),
        P("Dome", "blob", "inc_iron", (0, 12.8, 0), (1.15, 0.6, 1.15), detail=2, rough=0.0),
        P("Spire", "cylinder", "inc_iron", (0, 13.3, 0), (0.16, 0.7, 0.0), sides=6),
        P("Door", "box", "inc_iron", (0, 1.8, 1.92), (0.9, 2.0, 0.12)),
        P("Window", "box", "inc_iron", (0, 3.8, 1.78), (0.4, 0.7, 0.1), count=1),
        P("Window High", "box", "inc_iron", (0, 7.4, 1.5), (0.4, 0.7, 0.1)),
        P("Step", "box", "inc_lime", (0, 0.9, 2.3), (1.4, 0.2, 0.6)),
        P("Bougainvillea", "blob", "inc_bougainvillea", (1.3, 1.6, 1.5), (0.6, 0.9, 0.5), detail=2, rough=0.45),
    ]),
    "inc_lens": M("the lighthouse's lens, turning: a glowing core and two turquoise glass panels on opposite sides.", [
        P("Core", "cylinder", "inc_fire", (0, 0, 0), (0.6, 1.2, 0.6), sides=10),
        P("Panel", "box", "inc_turquoise", (0, 0.6, 0), (0.06, 1.1, 0.9), count=2, layout="ring", radius=0.55),
    ]),
    "inc_axe_flint": tool("flint axe (3.6): handle and a flint wedge.", "inc_flint", [P("Head", "box", "inc_flint", (0.06, 0.64, 0), (0.16, 0.12, 0.06)), P("Edge", "cylinder", "inc_flint", (0.14, 0.64, 0), (0.08, 0.1, 0.0), (0, 0, -90), sides=4)]),
    "inc_axe_copper": tool("copper axe (3.6).", "inc_copper", with_material(axe_head(), "inc_copper")),
    "inc_saw_bronze": tool("bronze saw (3.6): handle and a long blade with teeth.", "inc_bronze", [P("Blade", "box", "inc_bronze", (0.0, 0.95, 0), (0.12, 0.5, 0.01)), P("Tooth", "box", "inc_bronze", (0.065, 0.78, 0), (0.03, 0.03, 0.01), count=5, layout="row", spacing=0.0)]),
    "inc_axe_iron": tool("iron axe (3.6).", "inc_iron", axe_head()),
    "inc_pick": tool("iron pick (3.6): handle and a curved head of two cones.", "inc_iron", [P("Head", "cylinder", "inc_iron", (0, 0.68, 0), (0.06, 0.26, 0.0), (0, 0, -100), sides=6), P("Head Other", "cylinder", "inc_iron", (0, 0.68, 0), (0.06, 0.26, 0.0), (0, 0, 100), sides=6)]),
    "inc_shovel": tool("iron shovel (3.6): handle and a blade.", "inc_iron", [P("Blade", "box", "inc_iron", (0, -0.12, 0), (0.22, 0.28, 0.02))]),
    "inc_blowpipe": tool("glassblower's pipe (3.6): a long iron pipe with a glowing gather.", "inc_iron", [P("Pipe", "cylinder", "inc_iron", (0, 0.7, 0), (0.025, 0.6, 0.025), sides=5), P("Gather", "blob", "inc_fire", (0, 1.32, 0), (0.07, 0.08, 0.07), detail=1)]),
}

# the saw's teeth: a row with no spacing would stack; spread them along the blade's edge (Y), so lay them as separate parts
MODELS["inc_saw_bronze"]["parts"] = MODELS["inc_saw_bronze"]["parts"][:2] + [P("Tooth %d" % k, "box", "inc_bronze", (0.065, 0.74 + 0.09 * k, 0), (0.03, 0.03, 0.01)) for k in range(5)]

ELEMENTS = {
    "iron_vein": E("node", [3, 2.4], 2.2, [part("inc_iron_vein")], obstacle=1.3, note="read by colour (rust) and by shape (blades)"),
    "flint_vein": E("node", [3, 2.4], 2.2, [part("inc_flint_vein")], obstacle=1.3, note="read by colour (blue-grey) and by shape (cones)"),
    "sand_heap": E("node", [2.6, 2.2], 0.7, [part("inc_sand_heap")], note="silica sand for the glass"),
    "iron_pile": E("pile", [0.7, 0.7], 0.55, [part("inc_iron_pile")]),
    "glass_pile": E("pile", [1.2, 0.6], 1.0, [part("inc_glass_pile")]),
    "anvil": E("station", [3.2, 1.2], 3.0, [part("inc_anvil"), part("inc_hammer", (-0.35, 1.15, 0), motion={"type": "hammer", "axis": [0, 0, 1], "amplitude": 50, "period": 1.0}),
                                         part("inc_glow", (-1.3, 0.94, 0.36), (0, 90, 0), motion=FIRE)],
                   obstacle=0.9, note="heat, hammer, quench: the hammer strikes with each click in phase 2"),
    "glassworks": E("station", [3.4, 2.4], 2.5, [part("inc_glass_furnace"), part("inc_glow", (0, 0.75, 1.0), (0, 90, 0), motion=dict(FIRE, period=1.3))],
                    obstacle=1.2, note="melt, blow, flatten"),
    "trip_hammer": E("machine", [3.6, 1.8], 2.5, [part("inc_hammer_frame"), part("inc_helve", (0, 1.5, 0), motion={"type": "hammer", "axis": [0, 0, 1], "amplitude": 18, "period": 1.2})]
                     + [part("inc_water_wheel", (-0.7, 1.25, -1.0), (90, 0, 0), motion={"type": "spin", "axis": [0, 1, 0], "rpm": 12})],
                     obstacle=1.2, big=True, note="layer 2: the water wheel works the cam, the helve strikes the anvil with a rhythm"),
    "machine_works": E("machine", [8.6, 6.2], 5.2, [part("inc_works_shed"), part("inc_glow", (2.4, 2.4, -2.7), (0, 0, 0), motion=dict(FIRE, period=2.5))],
                       obstacle=3.5, big=True, note="layer 5: the machines are born inside and leave for their site; the lamp flickers"),
    "smithy": E("building", [5.6, 5.4], 5.0, [part("inc_smithy")], obstacle=2.7, note="goal of the iron age"),
    "lighthouse": E("building", [5.2, 5.0], 14.0, [part("inc_lighthouse_tower"), part("inc_lens", (0, 11.0, 0), motion={"type": "spin", "axis": [0, 1, 0], "rpm": 6})],
                    obstacle=2.6, big=True, note="final goal: 14 m, seen from the whole island; the lens turns"),
    "tool_axe_flint": E("tool", [0.3, 0.1], 0.8, [part("inc_axe_flint")]),
    "tool_axe_copper": E("tool", [0.3, 0.1], 0.8, [part("inc_axe_copper")]),
    "tool_saw_bronze": E("tool", [0.2, 0.1], 1.2, [part("inc_saw_bronze")]),
    "tool_axe_iron": E("tool", [0.3, 0.1], 0.8, [part("inc_axe_iron")]),
    "tool_pick": E("tool", [0.6, 0.1], 0.8, [part("inc_pick")]),
    "tool_shovel": E("tool", [0.25, 0.05], 0.8, [part("inc_shovel", (0, 0.26, 0))]),
    "tool_blowpipe": E("tool", [0.2, 0.2], 1.4, [part("inc_blowpipe")]),
}

LAYOUT = [
    # the lighthouse hill: the tower on the crest, iron and sand below it, the anvil and the smithy, the glassworks, the trip hammer and the works
    ("lighthouse", "lighthouse", 0.0, -84.0, 0, 1.0), ("cypress", "lighthouse", 4.5, -82.0, 0, 1.0), ("cypress", "lighthouse", -4.5, -82.5, 0, 1.0),
    ("iron_vein", "lighthouse", 22.0, -80.0, -20, 1.0), ("iron_vein", "lighthouse", 28.0, -77.0, -30, 0.9), ("flint_vein", "lighthouse", -26.0, -79.0, 20, 1.0),
    ("sand_heap", "lighthouse", -14.0, -83.0, 10, 1.0), ("sand_heap", "lighthouse", -18.0, -80.5, 30, 0.8),
    ("anvil", "lighthouse", 16.0, -79.0, -10, 1.0), ("iron_pile", "lighthouse", 18.5, -77.0, 0, 1.0, 0.6), ("smithy", "lighthouse", 11.0, -81.0, -8, 1.0),
    ("glassworks", "lighthouse", -11.0, -79.0, 8, 1.0), ("glass_pile", "lighthouse", -8.0, -78.0, 8, 1.0, 0.6),
    ("trip_hammer", "lighthouse", 33.0, -73.0, -25, 1.0), ("machine_works", "lighthouse", -34.0, -72.0, 25, 1.0),
]
