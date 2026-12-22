# The furniture of the house (propuesta-casa-y-dormir.md 4.1, option B «la casa que se llena»): one element furn_<id> a piece, each a
# Blender model (Incremental/tools/blender/models/inc_furn_<id>.py, with incfurn.py), and the house's table (house_table, where the
# furniture is bought). Not the three charging posts (furn_post_quarry, furn_post_pine, furn_post_mill): they are bot_post.
# The contract of every piece (incfurn.py): real size; the origin on the floor under its centre; its front (the side the player uses)
# toward +Z. A wall piece (shutters, board, tool rack, hearth) stands on the floor too, its back at its footprint's -Z edge, against the
# wall. footprint is the model's measured bounds (x by z, the export's JSON), for the house's slots and the collision (obstacle > 0:
# the player bumps into a box of the footprint; 0: walked over or through, as the rug, the jergon and the shutters on the wall).
# No placements here: the slots are the house's (the rules of the house place them); this batch goes after isla_v3 in build.py so its
# elements win over marker pieces of the same ids.
from common import M, K, part, E

FIRE = {"type": "flicker", "period": 0.7, "amplitude": 0.18}

# id: (room, footprint, height, obstacle, what it is)
PIECES = {
    "pallet":      ("F0 corner", [0.9, 2.0], 0.34, 0.0, "the jergon: a linen sack of straw on the floor, a rolled terracotta blanket, a pillow; the head toward -Z"),
    "bed_straw":   ("F1 bedroom", [1.05, 2.1], 0.85, 0.5, "the straw bed: a pine frame on legs, a plank headboard (-Z), a straw mattress, lime sheet and terracotta blanket"),
    "chest":       ("F1 bedroom", [1.05, 0.6], 0.65, 0.3, "the arcon: a pine chest on runners, iron bands and hasp on its front (+Z)"),
    "shutters":    ("F1 bedroom", [1.85, 0.4], 2.21, 0.0, "the bedroom's shutters: two blue board leaves standing open round a pine frame and limestone sill, a pot of bougainvillea; a wall piece for the house walls' bedroom window (0.9 x 1 m, sill at 1.1 m, centre local x -3.9), its back (z -0.08) against the wall's face, outside (yaw 0) or inside (yaw 180)"),
    "rug":         ("F1 bedroom", [1.45, 2.05], 0.03, 0.0, "the esparto rug: an oval of braided rings, pale and dark straw, a terracotta ring; flat, walked over"),
    "hearth":      ("F2 kitchen", [1.3, 0.9], 1.74, 0.45, "the fogon: a limestone hearth against the wall under a lime hood, a clay pot on three hearthstones, a fire that flickers"),
    "table":       ("F2 kitchen", [1.45, 1.1], 1.01, 0.5, "the pine table: a plank top on splayed legs, a bench at its front (+Z), a jug, bowls and a loaf"),
    "jars":        ("F2 kitchen", [1.2, 0.9], 0.97, 0.45, "the tinajas: two big clay jars with board lids on a limestone kerb, a small terracotta one in front"),
    "board":       ("F3 workshop", [1.3, 0.25], 1.95, 0.12, "the island board: a map of the island painted on a framed board standing on two battens against the wall, copper pins for the automatons"),
    "springs":     ("F3 workshop", [0.75, 0.5], 0.85, 0.25, "the clock springs: a pine stool with a big copper spring standing in a cradle, two small ones in a box, a winding key"),
    "oilcan":      ("F3 workshop", [0.5, 0.35], 0.9, 0.17, "the oil can: a copper oil can with a long spout, a jar of oil and a rag on a little pine stand, spare tins below"),
    "carpenter":   ("F4 cellar", [1.8, 1.1], 1.09, 0.5, "the carpenter's bench: a heavy top on squared legs, a screw vice holding a board, a plane, mallet and chisel, shavings; the worker's side +Z"),
    "barrels":     ("F4 cellar", [1.5, 1.15], 0.82, 0.5, "the toneles: two casks lying on a pine cradle, iron hoops, wooden spigots in their front heads (+Z)"),
    "tool_rack":   ("F4 cellar", [1.4, 0.3], 1.86, 0.15, "the tool rack: three pine boards between two posts, pegs with the axe, the pick and the hand saw hanging head up, a whetstone on the shelf; a wall piece"),
    "lantern":     ("F4 cellar", [0.4, 0.6], 1.85, 0.15, "the cellar's lantern: an iron lantern with its flame hanging from the arm of a pine post on a limestone block, the lantern toward +Z"),
    "guest_bed":   ("F5 guest room", [1.15, 2.1], 1.05, 0.55, "the guest bed: turned posts, panelled head and foot boards, a lime mattress, a blue blanket, two pillows; the head toward -Z"),
    "guest_table": ("F5 guest room", [0.8, 1.15], 1.0, 0.4, "the guest's table and chair: a small square pine table with a lime runner, a cup and a jug, a ladder-back chair with a rush seat at its front (+Z)"),
    "guest_vase":  ("F5 guest room", [0.45, 0.45], 1.27, 0.2, "the jar of flowers: a terracotta jar of bougainvillea, olive sprigs and wheat on a little round stool"),
}

MODELS = {}
ELEMENTS = {}
for pid, (room, foot, height, obstacle, what) in PIECES.items():
    MODELS[f"inc_furn_{pid}"] = M(f"furn_{pid} (Blender model, inc_furn_{pid}.py): {what}.", [K("Piece", f"inc_furn_{pid}", "inc_wood")])
    parts = [part(f"inc_furn_{pid}")]
    if pid == "hearth":
        parts.append(part("inc_furn_hearth_fire", (0, 0.47, 0.0), motion=FIRE))
    ELEMENTS[f"furn_{pid}"] = E("prop", foot, height, parts, obstacle=obstacle, note=f"the house's furniture, {room} (propuesta-casa-y-dormir 4.1): bought at house_table, appears in its slot")

MODELS["inc_furn_hearth_fire"] = M("the fogon's fire (Blender model, inc_furn_hearth_fire.py): three tongues of flame round embers and two charred sticks, built on its base (it flickers).",
                                   [K("Fire", "inc_furn_hearth_fire", "inc_fire")])
MODELS["inc_house_table"] = M("house_table (Blender model, inc_house_table.py): a pine writing table with a drawer, the house's ledger open on it, an inkwell and quill, a purse of copper coins, a candle, a three-legged stool at its front (+Z).",
                              [K("Table", "inc_house_table", "inc_wood")])
ELEMENTS["house_table"] = E("prop", [1.2, 1.1], 1.07, [part("inc_house_table")], obstacle=0.5,
                            note="the table of the house (propuesta-casa-y-dormir 4.1, 4.5): the furniture is bought looking at it, from F0 on; the player stands at its stool (+Z)")
