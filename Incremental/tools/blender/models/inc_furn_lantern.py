"""inc_furn_lantern: the cellar's lantern (furn_lantern, propuesta-casa-y-dormir.md 4.1): an iron lantern of four corner bars under a
pyramid cap with a ring, its flame burning inside, hanging from the arm of a pine post on a limestone block, so that it stands anywhere.
0.7 x 0.4 m, 1.9 m high. Base at y 0, the lantern on the arm toward +Z."""
import math, pathlib, sys
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[1]))
import importlib, incmodel as I, incfurn as F
importlib.reload(I); importlib.reload(F)

NAME = "inc_furn_lantern"
LZ = 0.2           # the lantern hangs over z = LZ
LY = 1.18          # the lantern's base


def build():
    I.start()
    R = I.rng(316)
    I.add("Block", I.bm_rock((0.2, 0.12, 0.18), 316, 24, 0.35, flat=-0.06), "inc_limestone", 0.92, I.engine_matrix((0, 0.06, -0.08)))
    I.beam("Post", "inc_pine_bark", (0, 0.05, -0.08), (0, 1.85, -0.08), 0.08, shade=1.0, bevel=0.01)
    I.beam("Arm", "inc_pine_bark", (0, 1.75, -0.12), (0, 1.75, LZ + 0.06), 0.06, shade=0.9, bevel=0.008)
    I.beam("Brace", "inc_pine_bark", (0, 1.45, -0.08), (0, 1.73, LZ - 0.12), 0.04, shade=0.85, bevel=0.0)
    I.beam("Hook", "inc_steel", (0, 1.72, LZ), (0, 1.6, LZ), 0.015, shade=0.54, bevel=0.0)
    # the lantern
    s = 0.09
    I.plank("Base", "inc_steel", (0, LY + 0.015, LZ), (2.3 * s, 0.03, 2.3 * s), (0, 0, 0), 0.51, 0.005)
    for sx in (-1, 1):
        for sz in (-1, 1):
            I.beam("Bar", "inc_steel", (sx * s, LY + 0.03, LZ + sz * s), (sx * s, LY + 0.3, LZ + sz * s), 0.018, shade=0.54, bevel=0.0)
    I.plank("Band", "inc_steel", (0, LY + 0.3, LZ), (2.3 * s, 0.03, 2.3 * s), (0, 0, 0), 0.51, 0.005)
    I.add("Cap", I.bm_cyl(1.55 * s, 0.03, 0.14, 4), "inc_steel", 0.48, I.engine_matrix((0, LY + 0.315, LZ), (0, 45, 0)))
    I.add("Ring", I.bm_ring(0.035, 0.012, 8, "z", 0.012), "inc_steel", 0.54, I.engine_matrix((0, LY + 0.49, LZ)))
    I.add("Candle", I.bm_cyl(0.03, 0.03, 0.09, 6), "inc_lime", 0.96, I.engine_matrix((0, LY + 0.03, LZ)))
    I.add("Flame", I.bm_lump((0.04, 0.08, 0.04), 317, 1, 0.1), "inc_fire", 1.0, I.engine_matrix((0, LY + 0.18, LZ)))
    return I.finish(NAME)


if __name__ == "__main__":
    build()
