# The automatons by trade (economy.json bots; economia-progresion-v3.md 5): their models and elements, one colour a trade. They were
# written into the JSON by hand (commit 139f910) and moved here so that build.py keeps them (2026-12-22); the Blender models of the art pass
# (2026-12-22, Incremental/tools/blender/incbot.py and models/inc_bot_<trade>.py): edit them here, not in the JSON.
# Each trade is two Blender models: the body, and its right arm with what it holds built round the shoulder pivot (SHOULDER), so that a
# motion on that part could swing it; today the element draws it still (the game moves the automaton as one piece, IncrementalApp AddBots).
from common import M, K, part, E

# the automatons' right shoulder (incbot.py SHOULDER; facing +Z, their right is -X): the pivot of their arm models
SHOULDER = (-0.27, 0.68, 0.0)

MODELS = {}
ELEMENTS = {}
for trade, look, does in [
        ("porter", "blue: a flat cap and a wicker back-basket on leather straps", "blue: takes the logs"),
        ("mason", "white: a round limestone cap, an apron and an iron sledge against its shoulder", "white: strikes the quarry's rock"),
        ("sawyer", "magenta: a cocked beret and a frame saw in its hand", "magenta: saws at the bench"),
        ("feller", "green: a pointed hood, a belt and a felling axe against its shoulder", "green: fells the pines"),
    ]:
    MODELS[f"inc_bot_{trade}"] = M(f"the {trade} automaton (Blender model, incbot.py): a wooden puppet with a big head, two copper lens eyes, a barrel body with copper hoops and a winding key, stubby legs; {look}. Its right arm is inc_bot_{trade}_arm.", [
        K("Bot", f"inc_bot_{trade}", "inc_wood"),
    ])
    MODELS[f"inc_bot_{trade}_arm"] = M(f"the {trade} automaton's right arm with what it holds (Blender model, incbot.py), its origin at the shoulder pivot: the element draws it still; a motion on its part would swing it.", [
        K("Arm", f"inc_bot_{trade}_arm", "inc_wood"),
    ])
    ELEMENTS[f"bot_{trade}"] = E("prop", [0.7, 0.7], 1.2, [part(f"inc_bot_{trade}"), part(f"inc_bot_{trade}_arm", SHOULDER)],
                                 note=f"the {trade} automaton (economy.json bots): drawn where the game moves it, {does}")
