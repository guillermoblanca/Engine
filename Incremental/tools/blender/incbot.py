"""The automatons of La isla que se hace sola (economia-progresion-v3.md 5): one wooden puppet, four trades. Runs inside Blender with incmodel.

A chunky friendly figure, 1.25 m to the top of its cap: a big head (a bevelled block with two copper lens eyes) on a short copper neck, a barrel
body with two copper hoops and a winding key on its back, two stubby legs on round feet. The trade reads from far by its colour (the cap,
the chest plate and the scarf) and by its silhouette (what it carries: the porter's basket, the mason's sledge, the sawyer's saw, the
feller's axe).

The game moves an automaton as one rigid piece (IncrementalApp AddBots: a bob while it walks, a sway while it works), so each trade is two
models: the body (inc_bot_<trade>) and the right arm with its tool (inc_bot_<trade>_arm, on -X: facing +Z its right is -X; the arm
scripts build it on +X and mirror it, mirror_x), the arm built round its shoulder pivot so that the
element can swing it (an element part's motion) if the game ever wants to; today the element draws it still.

Engine axes: x right, y up, front toward +Z. Origin on the ground under the body's centre. The battery bar is drawn over it at 1.75 m
(IncrementalApp DrawBotMarks) and the carried load at (0, 1.3, -0.15) (AddBots): the porter's basket stands under that load.
Materials (at most 6 an element, incremental_data test): inc_wood, inc_pine_bark, inc_copper, inc_hollow, the trade's colour and the tool's
metal (inc_iron).
"""
import math
import incmodel as I
from mathutils import Matrix, Vector

# the trade colours (economy.json bots: the placeholders' accents)
TRADE = {"porter": "inc_shutter", "mason": "inc_lime", "sawyer": "inc_bougainvillea", "feller": "inc_verdigris"}

SHOULDER = (-0.27, 0.68, 0.0)  # the right shoulder's pivot (facing +Z, its right is -X), the arm model's origin
HEAD_Y = 0.80                  # the head's bottom


def body(trade, seed):
    """The figure without its right arm: legs, barrel, head, the cap and the left arm; the trade's own back piece is added by its script."""
    acc = TRADE[trade]
    R = I.rng(seed)
    # feet and legs
    for s in (-1, 1):
        I.add("Foot", I.bm_box(0.15, 0.08, 0.22, 0.0), "inc_pine_bark", 0.9, I.engine_matrix((s * 0.12, 0.04, 0.03)))
        I.add("Leg", I.bm_cyl(0.055, 0.05, 0.24, 6), "inc_wood", 0.92, I.engine_matrix((s * 0.12, 0.06, 0)))
    # the barrel body, wider in the middle, with its hoops
    I.add("Body", I.bm_tube([(0, 0.26, 0), (0, 0.4, 0), (0, 0.58, 0), (0, 0.74, 0)], [0.2, 0.25, 0.25, 0.21], sides=10, seed=seed, wobble=0.0),
          "inc_wood", 1.0)
    for y, r in ((0.33, 0.235), (0.68, 0.237)):
        I.add("Hoop", I.bm_ring(r, 0.03, 8, width=0.045), "inc_copper", 1.0, I.engine_matrix((0, y, 0)))
    # the chest plate in the trade's colour, a copper rivet at each corner
    I.add("Chest", I.bm_box(0.26, 0.2, 0.06, 0.02), acc, 1.0, I.engine_matrix((0, 0.5, 0.225)))
    # the winding key on the back
    I.add("Key Shaft", I.bm_cyl(0.025, 0.025, 0.12, 6, axis="z"), "inc_copper", 1.0, I.engine_matrix((0, 0.52, -0.34)))
    I.add("Key", I.bm_box(0.2, 0.09, 0.03, 0.0), "inc_copper", 1.0, I.engine_matrix((0, 0.52, -0.33)))
    # the scarf round the neck in the trade's colour, the copper neck
    I.add("Neck", I.bm_cyl(0.07, 0.07, 0.08, 8), "inc_copper", 0.9, I.engine_matrix((0, 0.73, 0)))
    I.add("Scarf", I.bm_ring(0.17, 0.12, 8, width=0.07), acc, 0.92, I.engine_matrix((0, 0.765, 0)))
    I.add("Scarf Tail", I.bm_box(0.08, 0.16, 0.03, 0.0), acc, 0.92, I.engine_matrix((0.1, 0.68, 0.17), (8, 0, 18)))
    # the head: a big bevelled block, two copper lens eyes with a dark pupil, a nose peg, the ears
    I.add("Head", I.bm_box(0.42, 0.33, 0.36, 0.06), "inc_wood", 1.06, I.engine_matrix((0, HEAD_Y + 0.165, 0)))
    for s in (-1, 1):
        I.add("Eye", I.bm_cyl(0.065, 0.065, 0.04, 8, axis="z"), "inc_copper", 1.0, I.engine_matrix((s * 0.095, HEAD_Y + 0.18, 0.165)))
        I.add("Pupil", I.bm_cyl(0.035, 0.035, 0.03, 6, axis="z"), "inc_hollow", 1.0, I.engine_matrix((s * 0.095, HEAD_Y + 0.18, 0.19)))
        I.add("Ear", I.bm_cyl(0.05, 0.05, 0.04, 6, axis="x"), "inc_copper", 0.9, I.engine_matrix((0.205 if s > 0 else -0.245, HEAD_Y + 0.16, 0)))
    I.add("Nose", I.bm_box(0.05, 0.05, 0.05, 0.0), "inc_pine_bark", 1.0, I.engine_matrix((0, HEAD_Y + 0.12, 0.195)))
    I.add("Mouth", I.bm_box(0.12, 0.018, 0.02, 0.0), "inc_hollow", 1.0, I.engine_matrix((0, HEAD_Y + 0.07, 0.181)))
    # the left arm, hanging, a little forward
    left_arm()


def left_arm():
    sx, sy = -SHOULDER[0], SHOULDER[1]   # +X: the left side
    I.add("Shoulder", I.bm_blob((0.06, 0.06, 0.06), subdiv=1, noise=0.0), "inc_copper", 1.0, I.engine_matrix((sx, sy, 0)))
    I.add("Arm", I.bm_tube([(sx, sy, 0), (sx + 0.05, sy - 0.16, 0.04), (sx + 0.04, sy - 0.32, 0.1)], [0.045, 0.042, 0.04], sides=6, wobble=0.0),
          "inc_wood", 0.92)
    I.add("Hand", I.bm_blob((0.06, 0.06, 0.06), subdiv=1, noise=0.0), "inc_pine_bark", 1.0, I.engine_matrix((sx + 0.04, sy - 0.36, 0.11)))


def mirror_x():
    """Mirror everything built so far across x = 0 (the arm scripts are written for the +X side; the right arm hangs on -X)."""
    import bpy
    for ob in I._objects:
        ob.data.transform(Matrix.Diagonal((-1.0, 1.0, 1.0, 1.0)))
        ob.data.flip_normals()


def arm(hand):
    """The right arm in the arm model's own frame (origin at the shoulder pivot): from the shoulder to `hand` (local), with its copper ball."""
    I.add("Shoulder", I.bm_blob((0.06, 0.06, 0.06), subdiv=1, noise=0.0), "inc_copper", 1.0)
    h = Vector(hand)
    mid = h * 0.5 + Vector((0.03, 0, -0.02))
    I.add("Arm", I.bm_tube([(0, 0, 0), tuple(mid), tuple(h)], [0.045, 0.042, 0.04], sides=6, wobble=0.0), "inc_wood", 0.92)
    I.add("Hand", I.bm_blob((0.06, 0.06, 0.06), subdiv=1, noise=0.0), "inc_pine_bark", 1.0, I.engine_matrix(tuple(h)))


def cap_flat(acc):
    """The porter's flat cap with a peak."""
    y = HEAD_Y + 0.33
    I.add("Cap", I.bm_cyl(0.23, 0.21, 0.08, 10), acc, 1.0, I.engine_matrix((0, y - 0.01, 0)))
    I.add("Cap Peak", I.bm_box(0.3, 0.025, 0.14, 0.01), acc, 0.85, I.engine_matrix((0, y, 0.2)))


def cap_round(acc):
    """The mason's round felt cap: a dome."""
    bm = I.bm_lump((0.24, 0.13, 0.22), 3, subdiv=1, noise=0.0, flat_under=0.0)
    I.add("Cap", bm, acc, 1.0, I.engine_matrix((0, HEAD_Y + 0.31, 0)))
    I.add("Cap Band", I.bm_cyl(0.235, 0.235, 0.05, 10), "inc_pine_bark", 0.9, I.engine_matrix((0, HEAD_Y + 0.3, 0)))


def cap_beret(acc):
    """The sawyer's beret, cocked to one side, with a stalk."""
    bm = I.bm_lump((0.26, 0.07, 0.24), 5, subdiv=1, noise=0.0)
    I.add("Cap", bm, acc, 1.0, I.engine_matrix((0.03, HEAD_Y + 0.355, 0), (0, 0, -10)))
    I.add("Cap Stalk", I.bm_cyl(0.02, 0.015, 0.05, 5), acc, 0.8, I.engine_matrix((0.04, HEAD_Y + 0.41, 0)))


def cap_hood(acc):
    """The feller's pointed hood, its tip bent back."""
    I.add("Cap", I.bm_cyl(0.235, 0.09, 0.2, 10), acc, 1.0, I.engine_matrix((0, HEAD_Y + 0.31, 0)))
    I.add("Cap Tip", I.bm_cyl(0.09, 0.0, 0.16, 8), acc, 0.9, I.engine_matrix((0, HEAD_Y + 0.5, -0.02), (-35, 0, 0)))
