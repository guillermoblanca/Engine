"""inc_bot_post: a small charger by a trade's work (economy.json bots posts), 3.2 x 2 m, replacing the primitive one one for one: a dry-stone
plinth of limestone whose skirt runs 0.7 m down under the ground (on a slope the downhill side shows stone, not a floating slab), a thin
floor of slabs on top, four log posts under a gable roof of barrel tiles along x, and at the back three chargers (an iron post with a copper
coil and a cap) behind three low wooden stands where the automatons stand (economy.json posts spots: x -1, 0, 1 at z -0.3). The floor's
top is only 0.07 m over the origin, so the automatons, drawn on the ground, do not sink into it."""
import pathlib, sys
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[1]))
import importlib, incmodel as I
importlib.reload(I)

NAME = "inc_bot_post"
W, D = 3.2, 2.0


def build():
    I.start()
    R = I.rng(83)
    # the plinth: a skirt of stone blocks round the edge, down into the ground, and the slab floor
    I.add("Plinth", I.bm_box(W, 0.72, D, 0.03), "inc_limestone", 0.82, I.engine_matrix((0, -0.31, 0)))
    for k in range(5):
        for side in (-1, 1):
            x = -W / 2 + W * (k + 0.5) / 5
            I.plank("Plinth Stone", "inc_limestone", (x + R.uniform(-0.03, 0.03), -0.2, side * (D / 2 + 0.005)), (W / 5 - 0.04, 0.5, 0.06),
                    (0, R.uniform(-1, 1), 0), R.uniform(0.78, 0.95), 0.015)
    for k in range(3):
        for side in (-1, 1):
            z = -D / 2 + D * (k + 0.5) / 3
            I.plank("Plinth Stone", "inc_limestone", (side * (W / 2 + 0.005), -0.2, z), (0.06, 0.5, D / 3 - 0.04), (0, 0, 0), R.uniform(0.78, 0.95), 0.015)
    for i in range(4):
        for j in range(3):
            I.plank("Slab", "inc_limestone", (-W / 2 + W * (i + 0.5) / 4, 0.055, -D / 2 + D * (j + 0.5) / 3), (W / 4 - 0.03, 0.04, D / 3 - 0.03),
                    (0, R.uniform(-1.5, 1.5), 0), R.uniform(0.95, 1.12), 0.01)
    # the posts and the roof: four squared logs, two tie beams, the barrel-tile roof (ridge along x at 2.35 m)
    for x in (-1.45, 1.45):
        for z in (-0.82, 0.82):
            I.beam("Post", "inc_pine_bark", (x, 0.07, z), (x, 2.0, z), 0.15, shade=R.uniform(0.88, 1.05))
        I.beam("Tie Beam", "inc_pine_bark", (x, 1.98, -0.95), (x, 1.98, 0.95), 0.12, 0.14, shade=0.9)
    for z in (-0.82, 0.82):
        I.beam("Plate", "inc_pine_bark", (-1.65, 2.04, z), (1.65, 2.04, z), 0.12, 0.12, shade=0.85)
    I.tile_roof(-1.75, 1.75, 2.38, 22, 1.25, R, tile_r=0.09, col_w=0.22, course_len=0.42)
    for x in (-1.75, 1.75):
        # the gable's triangle of boards, so the roof reads as a roof from the side and not as a thin beam
        for k in range(3):
            w = 2.1 * (1 - (k + 0.5) / 3.4)
            I.plank("Gable Board", "inc_wood", (x * 0.99, 2.1 + 0.09 * k, 0), (0.04, 0.09, w), (0, 0, 0), 0.8 - 0.04 * k)
    # the three chargers at the back and their stands
    for x in (-1.0, 0.0, 1.0):
        I.add("Charger", I.bm_cyl(0.07, 0.06, 1.3, 6), "inc_iron", 1.6, I.engine_matrix((x, 0.07, -0.75)))
        I.add("Coil", I.bm_cyl(0.15, 0.15, 0.26, 8), "inc_copper", 1.0, I.engine_matrix((x, 1.02, -0.75)))
        for dy in (0.05, 0.13, 0.21):
            I.add("Coil Ring", I.bm_ring(0.155, 0.025, 8, width=0.03), "inc_copper", 0.85, I.engine_matrix((x, 1.02 + dy, -0.75)))
        I.add("Cap", I.bm_cyl(0.11, 0.04, 0.08, 8), "inc_iron", 1.6, I.engine_matrix((x, 1.37, -0.75)))
        I.plank("Stand", "inc_wood", (x, 0.09, -0.3), (0.62, 0.04, 0.5), (0, 0, 0), R.uniform(0.95, 1.1), 0.008)
    return I.finish(NAME, views=((0.9, -1.2, 0.6), (-0.9, 0.8, 0.4)))


if __name__ == "__main__":
    build()
