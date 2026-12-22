# The furniture of the player's house (propuesta-casa-y-dormir.md 4.1, option B; decisiones 2026-12-22 22-25): marker models of primitives at
# each piece's size, until the art pass (modelador-props, worktree wt-inc-furn) replaces them with the same furn_* ids. The game draws a piece
# at its spot once bought (hands.json house); an empty spot of an open room shows furn_spot, a chalk outline at the piece's footprint.
# The spots are placements of the house's frame (house_f0..f5 at plan (-11, 35), world yaw 0: its body is 8 x 6.5 m on x -5.5..2.5, z -3..3,
# the door in the front wall z = 3 at x -2.1..-0.3 (F1) or -1.4..0.4 (F2); the F3 shed east of it on x 3..6.2; the F4 bench at (4.6, -1.4)).
# Nothing stands between the door and the bed (incremental_walk walks it). The pallet and the straw bed stand at the bed's placement (at "bed").
from common import M, P, part, E

HOUSE = (-11.0, 35.0)   # the house's plot in the plan


def spot(element, lx, lz, world_yaw=0.0):
    """A placement in the house's frame (local x, z in metres; world yaw in degrees) as LAYOUT_V3 writes it (plan x, y; plan yaw = world - 90)."""
    return (element, "casa", round(HOUSE[0] + lx, 2), round(HOUSE[1] - lz, 2), world_yaw - 90.0, 1.0)


MODELS = {
    "inc_furn_spot": M("an empty furniture spot: a chalk outline on the floor, 1 x 1 m (the game scales it to the piece's footprint).", [
        P("Side", "box", "inc_lime", (0, 0.012, -0.48), (1.0, 0.024, 0.04)),
        P("Side Front", "box", "inc_lime", (0, 0.012, 0.48), (1.0, 0.024, 0.04)),
        P("Side Left", "box", "inc_lime", (-0.48, 0.012, 0), (0.04, 0.024, 0.92)),
        P("Side Right", "box", "inc_lime", (0.48, 0.012, 0), (0.04, 0.024, 0.92)),
    ]),
    "inc_furn_pallet": M("F0: the straw pallet of the ruin, a rolled blanket at its head. 0.9 x 1.9 m.", [
        P("Straw", "box", "inc_dry_grass", (0, 0.08, 0), (0.9, 0.16, 1.9)),
        P("Blanket", "cylinder", "inc_leather", (0, 0.22, -0.75), (0.14, 0.8, 0.14), (0, 0, 90), sides=6),
    ]),
    "inc_furn_chest": M("F1: a chest of boards with two iron bands, its lid of darker pine. 0.9 x 0.5 x 0.55 m.", [
        P("Body", "box", "inc_wood", (0, 0.24, 0), (0.9, 0.48, 0.5)),
        P("Lid", "box", "inc_pine_bark", (0, 0.51, 0), (0.94, 0.08, 0.54)),
        P("Band", "box", "inc_iron", (-0.28, 0.28, 0), (0.05, 0.5, 0.52), count=2, layout="row", spacing=0.56),
    ]),
    "inc_furn_shutters": M("F1: a window frame in the front wall with two blue shutters open into the room. 1 x 2.1 m, the window at 1.1-2.1 m.", [
        P("Frame", "box", "inc_wood", (0, 1.6, 0), (1.0, 1.0, 0.06)),
        P("Glass", "box", "inc_hollow", (0, 1.6, 0.02), (0.8, 0.8, 0.04)),
        P("Leaf", "box", "inc_shutter", (-0.7, 1.6, 0.12), (0.45, 0.95, 0.04), (0, -35, 0)),
        P("Leaf Right", "box", "inc_shutter", (0.7, 1.6, 0.12), (0.45, 0.95, 0.04), (0, 35, 0)),
        P("Sill", "box", "inc_limestone", (0, 1.08, 0.04), (1.1, 0.06, 0.14)),
    ]),
    "inc_furn_rug": M("F1: an esparto rug on the floor, a terracotta border. 2 x 1.3 m.", [
        P("Rug", "box", "inc_dry_grass", (0, 0.015, 0), (2.0, 0.03, 1.3)),
        P("Border", "box", "inc_terracotta", (0, 0.02, 0), (1.7, 0.03, 1.0)),
        P("Centre", "box", "inc_dry_grass", (0, 0.025, 0), (1.5, 0.03, 0.8)),
    ]),
    "inc_furn_hearth": M("F2 kitchen: a stone hearth with a copper pot over its embers. 0.8 x 1.2 x 0.9 m.", [
        P("Hearth", "box", "inc_limestone", (0, 0.3, 0), (0.8, 0.6, 1.2)),
        P("Embers", "box", "inc_ember", (0, 0.62, 0), (0.5, 0.06, 0.8)),
        P("Pot", "cylinder", "inc_copper", (0, 0.78, 0), (0.24, 0.26, 0.24), sides=8),
    ]),
    "inc_furn_table": M("F2 kitchen: a pine table, four legs. 1.4 x 0.8 x 0.8 m.", [
        P("Top", "box", "inc_wood", (0, 0.76, 0), (1.4, 0.06, 0.8)),
        P("Leg", "box", "inc_pine_bark", (-0.62, 0.37, -0.32), (0.07, 0.74, 0.07), count=2, layout="row", spacing=1.24),
        P("Leg Front", "box", "inc_pine_bark", (-0.62, 0.37, 0.32), (0.07, 0.74, 0.07), count=2, layout="row", spacing=1.24),
    ]),
    "inc_furn_jars": M("F2 kitchen: three clay jars against the wall. 0.9 x 0.5 x 0.7 m.", [
        P("Jar", "blob", "inc_clay", (-0.3, 0.3, 0), (0.3, 0.6, 0.3), count=3, layout="row", spacing=0.3, detail=1, rough=0.1),
        P("Lid", "box", "inc_wood", (-0.3, 0.62, 0), (0.18, 0.04, 0.18), count=3, layout="row", spacing=0.3),
    ]),
    "inc_furn_board": M("F3 workshop: the island's board on the shed's back wall, pins of copper for the automatons. 1.4 x 0.1 x 2 m, the board at 1-2 m.", [
        P("Board", "box", "inc_wood", (0, 1.5, 0), (1.4, 1.0, 0.05)),
        P("Map", "box", "inc_sand", (0, 1.5, 0.03), (1.2, 0.8, 0.02)),
        P("Pin", "box", "inc_copper", (-0.4, 1.6, 0.05), (0.06, 0.06, 0.04), count=4, layout="row", spacing=0.26),
    ]),
    "inc_furn_springs": M("F3 workshop: clock springs on a little stand, a winding key on top. 0.6 x 0.6 x 1 m.", [
        P("Stand", "box", "inc_pine_bark", (0, 0.4, 0), (0.6, 0.8, 0.6)),
        P("Spring", "cylinder", "inc_copper", (-0.12, 0.88, 0), (0.18, 0.12, 0.18), sides=8, count=2, layout="row", spacing=0.24),
        P("Key", "box", "inc_iron", (0, 0.98, 0), (0.3, 0.05, 0.05)),
    ]),
    "inc_furn_oilcan": M("F3 workshop: a copper oil can on a stool. 0.5 x 0.5 x 0.9 m.", [
        P("Stool", "box", "inc_wood", (0, 0.5, 0), (0.5, 0.06, 0.5)),
        P("Stool Leg", "box", "inc_pine_bark", (0, 0.24, 0), (0.08, 0.48, 0.08)),
        P("Can", "cylinder", "inc_copper", (0, 0.68, 0), (0.18, 0.3, 0.18), sides=8),
        P("Spout", "cylinder", "inc_copper", (0.14, 0.82, 0), (0.03, 0.24, 0.03), (0, 0, -55), sides=6),
    ]),
}

ELEMENTS = {
    "furn_spot": E("prop", [1.0, 1.0], 0.05, [part("inc_furn_spot")], note="an empty furniture spot of an open room (hands.json house): the game scales it to the piece's footprint"),
    "furn_pallet": E("prop", [0.9, 1.9], 0.3, [part("inc_furn_pallet")], note="F0 corner: the straw pallet (sleeping and the night from minute 0)"),
    "furn_bed_straw": E("prop", [1.0, 2.1], 0.6, [part("inc_bed")], note="F1 bedroom: the straw bed, free with the phase, over the pallet (the night's cap 10 -> 15 min)"),
    "furn_chest": E("prop", [0.9, 0.5], 0.55, [part("inc_furn_chest")], note="F1 bedroom: the chest (+2 load)"),
    "furn_shutters": E("prop", [1.0, 0.3], 2.1, [part("inc_furn_shutters")], note="F1 bedroom: the shutters (+3 pp of the night's share)"),
    "furn_rug": E("prop", [2.0, 1.3], 0.03, [part("inc_furn_rug")], note="F1 bedroom: the esparto rug (+5 % walking and running)"),
    "furn_hearth": E("prop", [0.8, 1.2], 0.9, [part("inc_furn_hearth")], note="F2 kitchen (comes with the garden): the hearth"),
    "furn_table": E("prop", [1.4, 0.8], 0.8, [part("inc_furn_table")], note="F2 kitchen (comes with the garden): the pine table"),
    "furn_jars": E("prop", [0.9, 0.5], 0.7, [part("inc_furn_jars")], note="F2 kitchen (comes with the garden): the jars"),
    "furn_board": E("prop", [1.4, 0.1], 2.0, [part("inc_furn_board")], note="F3 workshop: the island's board, free with the phase"),
    "furn_springs": E("prop", [0.6, 0.6], 1.0, [part("inc_furn_springs")], note="F3 workshop: the clock springs (the automatons' charge 15 -> 8 s)"),
    "furn_oilcan": E("prop", [0.5, 0.5], 0.9, [part("inc_furn_oilcan")], note="F3 workshop: the oil can (+10 % the automatons' speed)"),
}

# the spots (the pallet and the straw bed stand at the bed's placement, isla_v3.py), fitted to the Blender models' footprints (furniture.py,
# x by z, the front toward +Z, a wall piece's back at its -Z edge): the house's inner faces are x -5..2, z -2.75..2.75; the chimney's stack
# stands inside the west wall at x -5.1..-4.3, z -1; the shed's back boards' inner face is z -2.9
LAYOUT_V3 = [
    spot("furn_chest", -1.9, -2.4),
    spot("furn_shutters", -3.9, 2.67, 180.0),   # inside, its back (z -0.08) on the front wall's inner face at the bedroom window
    spot("furn_rug", -2.4, 0.3),                # 1.45 x 2.05, long in z: walked over on the way to the bed
    spot("furn_hearth", -3.85, -1.0, 90.0),     # 1.3 x 0.9 turned: its back on the chimney's stack
    spot("furn_table", 1.0, -1.7),
    spot("furn_jars", 1.35, 1.9, 180.0),        # 1.2 wide: clear of the east wall
    spot("furn_board", 4.6, -2.77),             # 0.25 deep: its back on the shed's boards (it went 4.5 cm into them)
    spot("furn_springs", 3.8, 1.3),
    spot("furn_oilcan", 5.3, 1.5),
]
