# The copper age (diseno-elementos.md 3.2-3.4): the copper vein in the cliff, the foundry (the star station), the manual coin strike, the
# automatic bellows, the ore hopper, the automatic coin press, and the piles of ore, ingots and coins.
from common import P, M, part, E

FIRE = {"type": "flicker", "period": 0.7, "amplitude": 0.18}

def vein(note, ore, crystal_shape, crystal_size, patch_material):
    # a limestone outcrop with patches of the ore's colour and crystals on its pickable face (+Z): read by colour and by shape (accessibility)
    return M(note, [
        P("Rock", "blob", "inc_limestone", (0, 0.75, 0), (1.5, 1.0, 1.1), detail=2, rough=0.3, flat=-0.7),
        P("Rock Top", "blob", "inc_limestone", (-0.2, 1.6, -0.2), (0.95, 0.6, 0.75), detail=2, rough=0.3),
        P("Patch", "blob", patch_material, (0, 0.9, 0.2), (0.12, 0.32, 0.4), count=3, layout="ring", radius=1.25, arc=120, detail=1, rough=0.3),
        P("Crystal", crystal_shape, ore, (0, 0.35, 0.3), crystal_size, count=5, layout="ring", radius=1.15, arc=140, sides=5, jitter=0.4),
    ])

MODELS = {
    "inc_copper_vein": vein("copper vein (3.2): limestone with verdigris patches and copper crystals (cones) on its face.", "inc_copper", "cylinder", (0.24, 0.6, 0.0), "inc_verdigris"),
    "inc_ore_lump": M("one lump of copper ore: green and copper.", [P("Lump", "blob", "inc_verdigris", (0, 0.1, 0), (0.14, 0.11, 0.12), detail=1, rough=0.4)]),
    "inc_ore_pile": M("the pile of copper ore: green lumps that grow (fill 0..1).", [
        P("Lump", "blob", "inc_verdigris", (0, 0.12, 0), (0.18, 0.14, 0.16), count=9, layout="scatter", radius=0.5, detail=1, rough=0.4, jitter=0.5, show=[0, 1], progressive=True),
        P("Glint", "blob", "inc_copper", (0, 0.14, 0), (0.1, 0.08, 0.09), count=4, layout="scatter", radius=0.4, detail=1, rough=0.3, jitter=0.5, show=[0.3, 1], progressive=True),
    ], variants=1),
    "inc_ingot_pile": M("copper ingots stacked crosswise on a board: one more layer for every few (fill 0..1).", [
        P("Board", "box", "inc_wood", (0, 0.03, 0), (0.7, 0.06, 0.7)),
    ] + [P("Ingots %d" % (k + 1), "box", "inc_copper", (0, 0.1 + 0.07 * k, 0), (0.12, 0.06, 0.32) if k % 2 == 0 else (0.32, 0.06, 0.12), count=4, layout="row", spacing=0.15, rot=(0, 0, 0) if k % 2 == 0 else (0, 90, 0), show=[k / 4.0, 1]) for k in range(4)], variants=1),
    "inc_coin_pile": M("the coin pile: stacks of coins of different heights on a tray (fill 0..1).", [
        P("Tray", "cylinder", "inc_wood", (0, 0, 0), (0.7, 0.05, 0.7), sides=12),
        P("Stack", "cylinder", "inc_copper", (0, 0.05, 0), (0.09, 0.16, 0.09), count=9, layout="scatter", radius=0.27, sides=10, jitter=0.5, show=[0, 1], progressive=True),
    ], variants=1),
    "inc_coin": M("one coin, 6 cm across, flat.", [P("Coin", "cylinder", "inc_copper", (0, 0, 0), (0.07, 0.012, 0.07), sides=10)]),
    "inc_furnace": M("the foundry's furnace (3.3): a tall brick tower narrowing up, the glowing mouth at its foot, a dark rim at the top.", [
        P("Tower", "cylinder", "inc_terracotta", (0, 0, 0), (1.15, 2.2, 0.72), sides=10),
        P("Rim", "cylinder", "inc_hollow", (0, 2.2, 0), (0.72, 0.08, 0.6), sides=10),
        P("Mouth", "box", "inc_hollow", (0, 0.45, 0.5), (0.38, 0.4, 0.12)),
        P("Base", "cylinder", "inc_hollow", (0, 0, 0), (1.35, 0.18, 1.35), sides=10),
    ]),
    "inc_crucible": M("the crucible on its pivot: an iron cup of molten copper with its handle; it tilts to pour. Pivot at its rim's side.", [
        P("Cup", "cylinder", "inc_iron", (0.18, -0.32, 0), (0.3, 0.32, 0.38), sides=10),
        P("Melt", "cylinder", "inc_fire", (0.18, -0.04, 0), (0.32, 0.02, 0.32), sides=10),
        P("Handle", "box", "inc_iron", (-0.12, -0.12, 0), (0.42, 0.04, 0.04)),
    ]),
    "inc_foundry_bench": M("the foundry's bench: the stand of the crucible, the stone mould with a glowing ingot, the quench bucket.", [
        P("Stand Post", "box", "inc_iron", (0.5, 0.55, 0.3), (0.06, 1.1, 0.06)),
        P("Stand Post Back", "box", "inc_iron", (0.5, 0.55, -0.3), (0.06, 1.1, 0.06)),
        P("Stand Bar", "box", "inc_iron", (0.5, 1.1, 0), (0.06, 0.06, 0.66)),
        P("Mould", "box", "inc_iron", (1.05, 0.35, 0.15), (0.55, 0.7, 0.42)),
        P("Ingot", "box", "inc_fire", (1.05, 0.71, 0.15), (0.3, 0.03, 0.1)),
        P("Bucket", "cylinder", "inc_wood", (1.35, 0, -0.45), (0.38, 0.4, 0.42), sides=10),
        P("Water", "cylinder", "inc_hollow", (1.35, 0.36, -0.45), (0.36, 0.02, 0.36), sides=10),
    ]),
    "inc_bellows_small": M("a small hand bellows: leather body between two boards, the nozzle. It breathes about its back edge (origin).", [
        P("Body", "box", "inc_leather", (0.25, 0.08, 0), (0.5, 0.16, 0.32)),
        P("Board", "box", "inc_wood", (0.25, 0.17, 0), (0.55, 0.03, 0.36)),
        P("Nozzle", "cylinder", "inc_iron", (0.5, 0.08, 0), (0.06, 0.3, 0.02), (0, 0, -90), sides=6),
    ]),
    "inc_glow_hot": M("the white-hot glow of a furnace mouth: a flat panel of fire.", [P("Glow", "box", "inc_fire", (0, 0, 0), (0.05, 0.36, 0.34))]),
    "inc_strike_frame": M("manual coin strike (3.3): a wooden frame with a beam, the anvil block, the screw, a tray of blanks at the left, the coins tray at the right.", [
        P("Post", "box", "inc_wood", (-0.35, 0.8, 0), (0.12, 1.6, 0.14)),
        P("Post Right", "box", "inc_wood", (0.35, 0.8, 0), (0.12, 1.6, 0.14)),
        P("Beam", "box", "inc_wood", (0, 1.62, 0), (0.95, 0.16, 0.18)),
        P("Block", "box", "inc_limestone", (0, 0.4, 0), (0.45, 0.8, 0.4)),
        P("Anvil Die", "cylinder", "inc_iron", (0, 0.8, 0), (0.12, 0.06, 0.12), sides=8),
        P("Screw", "cylinder", "inc_iron", (0, 1.25, 0), (0.06, 0.45, 0.06), sides=6),
        P("Blanks", "cylinder", "inc_copper", (-0.75, 0.0, 0), (0.25, 0.85, 0.25), sides=10),
        P("Tray", "box", "inc_wood", (0.78, 0.6, 0), (0.4, 0.05, 0.4)),
        P("Tray Leg", "box", "inc_wood", (0.78, 0.3, 0), (0.06, 0.6, 0.06)),
    ]),
    "inc_strike_die": M("the coin strike's upper die and lever: it lifts and falls hard. Built about its rest point.", [
        P("Die", "cylinder", "inc_iron", (0, 0.0, 0), (0.13, 0.2, 0.13), sides=8),
        P("Lever", "box", "inc_iron", (0, 0.24, 0), (0.7, 0.05, 0.05)),
        P("Knob", "blob", "inc_wood", (0.36, 0.24, 0), (0.06, 0.06, 0.06)),
    ]),
    "inc_big_bellows": M("the automatic bellows (3.4): a big leather body between two boards, 1.6 m. It breathes about its back edge (origin).", [
        P("Body", "box", "inc_leather", (0.8, 0.22, 0), (1.6, 0.44, 0.9)),
        P("Board", "box", "inc_wood", (0.8, 0.46, 0), (1.7, 0.05, 1.0)),
        P("Rib", "box", "inc_wood", (0.8, 0.22, 0.46), (1.5, 0.04, 0.02), count=1),
    ]),
    "inc_bellows_frame": M("the automatic bellows' frame: the low bed, the nozzle into a small furnace, the posts of the cam's axle, the rod.", [
        P("Bed", "box", "inc_wood", (0, 0.15, 0), (2.0, 0.3, 1.1)),
        P("Nozzle", "cylinder", "inc_iron", (1.0, 0.45, 0), (0.12, 0.6, 0.05), (0, 0, -90), sides=6),
        P("Furnace", "cylinder", "inc_terracotta", (1.95, 0, 0), (0.9, 1.4, 0.6), sides=10),
        P("Furnace Mouth", "box", "inc_hollow", (1.95, 0.4, 0.42), (0.3, 0.3, 0.1)),
        P("Post", "box", "inc_wood", (-1.25, 0.75, 0.3), (0.12, 1.5, 0.12)),
        P("Post Back", "box", "inc_wood", (-1.25, 0.75, -0.3), (0.12, 1.5, 0.12)),
        P("Rod", "box", "inc_iron", (-0.6, 1.0, 0), (1.2, 0.04, 0.04), (0, 0, -25)),
    ]),
    "inc_cam_wheel": M("the cam that works the bellows: a disc with a lobe. Flat, its axle along Y.", [
        P("Disc", "cylinder", "inc_wood", (0, -0.05, 0), (0.7, 0.1, 0.7), sides=12),
        P("Lobe", "box", "inc_iron", (0.35, 0, 0), (0.3, 0.12, 0.18)),
        P("Hub", "cylinder", "inc_iron", (0, -0.1, 0), (0.12, 0.2, 0.12), sides=8),
    ]),
    "inc_hopper": M("ore hopper (3.4): an inverted pyramid on four legs with ore heaped in it, the trough below that takes what falls.", [
        P("Bin", "cylinder", "inc_wood", (0, 1.3, 0), (0.35, 1.0, 1.5), sides=4, rot=(0, 45, 0)),
        P("Ore", "blob", "inc_verdigris", (0, 2.25, 0), (0.55, 0.18, 0.55), detail=1, rough=0.45),
        P("Ore Glint", "blob", "inc_copper", (0.15, 2.32, 0.1), (0.2, 0.08, 0.2), detail=1, rough=0.4),
        P("Leg", "cylinder", "inc_pine_bark", (0, 0, 0.55), (0.12, 2.1, 0.1), sides=6, count=2, layout="row", spacing=1.1),
        P("Leg Back", "cylinder", "inc_pine_bark", (0, 0, -0.55), (0.12, 2.1, 0.1), sides=6, count=2, layout="row", spacing=1.1),
        P("Spout", "box", "inc_wood", (0, 1.22, 0), (0.25, 0.16, 0.25)),
        P("Trough", "box", "inc_wood", (0, 0.18, 0), (1.2, 0.3, 0.5)),
        P("Trough Ore", "blob", "inc_verdigris", (0, 0.32, 0), (0.45, 0.06, 0.18), detail=1, rough=0.4),
    ]),
    "inc_press_frame": M("automatic coin press (3.4): a heavy frame driven by a flywheel, the anvil block, the chute the coins slide down to the pile.", [
        P("Post", "box", "inc_wood", (-0.45, 1.0, 0), (0.18, 2.0, 0.2)),
        P("Post Right", "box", "inc_wood", (0.45, 1.0, 0), (0.18, 2.0, 0.2)),
        P("Beam", "box", "inc_wood", (0, 2.05, 0), (1.2, 0.22, 0.26)),
        P("Block", "box", "inc_limestone", (0, 0.45, 0), (0.55, 0.9, 0.5)),
        P("Anvil Die", "cylinder", "inc_iron", (0, 0.9, 0), (0.14, 0.06, 0.14), sides=8),
        P("Wheel Post", "box", "inc_pine_bark", (-1.15, 0.7, 0), (0.14, 1.4, 0.14)),
        P("Shaft", "cylinder", "inc_iron", (-1.15, 1.35, 0), (0.08, 1.1, 0.08), (0, 0, -90), sides=6),
        P("Chute", "box", "inc_copper", (0.75, 0.75, 0), (0.9, 0.04, 0.22), (0, 0, -25)),
        P("Chute Side", "box", "inc_wood", (0.75, 0.8, 0.12), (0.9, 0.1, 0.02), (0, 0, -25)),
        P("Chute Side Back", "box", "inc_wood", (0.75, 0.8, -0.12), (0.9, 0.1, 0.02), (0, 0, -25)),
    ]),
    "inc_flywheel": M("the press's flywheel, 1.2 m: an iron disc with spokes painted dark so it reads turning. Flat, its axle along Y.", [
        P("Disc", "cylinder", "inc_iron", (0, -0.05, 0), (1.2, 0.1, 1.2), sides=16),
        P("Spoke", "box", "inc_wood", (0, 0.055, 0), (0.55, 0.012, 0.08), count=3, layout="ring", radius=0.28),
    ]),
}

def coin_fall(phase):
    # a coin sliding down the chute (its frame tilted like the chute) and dropping into the pile
    return part("inc_coin", (0.38, 0.95, 0), (0, 0, -25), motion={"type": "slide", "axis": [1, 0, 0], "amplitude": 0.85, "period": 1.6, "phase": phase})

ELEMENTS = {
    "copper_vein": E("node", [3, 2.4], 2.2, [part("inc_copper_vein")], obstacle=1.3, note="read by colour (verdigris, copper) and by shape (cones)"),
    "ore_pile": E("pile", [1.2, 1.2], 0.35, [part("inc_ore_pile")]),
    "ingot_pile": E("pile", [0.8, 0.8], 0.4, [part("inc_ingot_pile")]),
    "coin_pile": E("pile", [0.8, 0.8], 0.25, [part("inc_coin_pile")]),
    "foundry": E("station", [2.8, 1.8], 2.4, [part("inc_furnace", (-0.6, 0, 0)), part("inc_foundry_bench", (-0.1, 0, 0)),
                                               part("inc_glow_hot", (-0.6, 0.45, 0.48), (0, 90, 0), motion=dict(FIRE, period=1.1)),
                                               part("inc_crucible", (0.4, 1.12, 0), motion={"type": "swing", "axis": [0, 0, 1], "amplitude": -30, "period": 4.0}),
                                               part("inc_bellows_small", (-1.55, 0.25, 0.25), (0, 30, 0), motion={"type": "breathe", "axis": [0, 1, 0], "amplitude": 0.35, "period": 1.6})],
                    obstacle=1.0, note="the star station: the furnace glows, the crucible tilts to pour, the bellows breathe"),
    "coin_strike": E("station", [2.0, 0.8], 1.8, [part("inc_strike_frame"), part("inc_strike_die", (0, 0.86, 0), motion={"type": "press", "axis": [0, 1, 0], "amplitude": 0.22, "period": 1.4})],
                     obstacle=0.6, note="blank, place, strike, collect: the die falls with each click in phase 2"),
    "auto_bellows": E("machine", [3.0, 1.2], 1.6, [part("inc_bellows_frame"), part("inc_big_bellows", (-0.75, 0.3, 0), motion={"type": "breathe", "axis": [0, 1, 0], "amplitude": 0.3, "period": 2.0}),
                                                  part("inc_cam_wheel", (-1.25, 1.35, 0.42), (90, 0, 0), motion={"type": "spin", "axis": [0, 1, 0], "rpm": 30}),
                                                  part("inc_glow", (1.95, 0.4, 0.4), (0, 90, 0), motion=FIRE)],
                      obstacle=1.1, note="layer 2: the cam works the bellows, the furnace keeps its heat"),
    "ore_hopper": E("machine", [1.4, 1.4], 2.5, [part("inc_hopper")] + [part("inc_ore_lump", (0, 1.05, 0), motion={"type": "slide", "axis": [0, -1, 0], "amplitude": 0.75, "period": 1.2, "phase": ph}) for ph in (0.0, 0.5)],
                    obstacle=0.8, note="layer 3: the ore drops into the trough with a rhythm"),
    "coin_press": E("machine", [3.2, 1.2], 2.3, [part("inc_press_frame"), part("inc_strike_die", (0, 0.96, 0), motion={"type": "press", "axis": [0, 1, 0], "amplitude": 0.3, "period": 0.8}),
                                                part("inc_flywheel", (-1.7, 1.35, 0), (0, 0, 90), motion={"type": "spin", "axis": [0, 1, 0], "rpm": 75}),
                                                part("inc_coin_pile", (1.35, 0, 0), fill=0.8)] + [coin_fall(ph) for ph in (0.0, 0.33, 0.66)],
                    obstacle=1.0, big=True, note="layer 2: the flywheel drives the die, the coins cascade down the chute to the pile"),
}

LAYOUT = [
    ("copper_vein", "copper", 46.0, -23.0, -60, 1.0), ("copper_vein", "copper", 41.0, -31.5, -40, 1.1), ("copper_vein", "copper", 51.0, -11.0, -80, 0.9),
    ("cliff", "copper", 44.5, -27.5, -50, 1.0), ("ore_pile", "copper", 42.5, -19.0, 0, 1.0, 0.7), ("ore_hopper", "copper", 47.0, -15.5, 0, 1.0),
    ("foundry", "copper", 40.0, -27.0, -55, 1.0), ("auto_bellows", "copper", 34.5, -36.0, -50, 1.0), ("ingot_pile", "copper", 37.5, -31.0, 0, 1.0, 0.6),
    ("coin_strike", "copper", 32.0, -38.0, -40, 1.0), ("coin_press", "copper", 26.0, -43.5, -30, 1.0), ("coin_pile", "copper", 30.5, -41.0, 0, 1.0, 0.5),
    ("olive", "copper", -50.0, 20.0, 0, 1.0), ("shrub", "copper", -45.0, -30.0, 0, 1.0), ("cypress", "copper", 22.0, -48.0, 0, 1.0),
]
