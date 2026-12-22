"""inc_furn_guest_bed: the guest bed of F5 (furn_guest_bed, propuesta-casa-y-dormir.md 4.1): a proper bed for the first neighbour, a step
up from the straw one: four turned posts, a headboard and a footboard of panelled pine, a plump lime mattress and sheet, a blue
(inc_shutter) wool blanket with a pale stripe, two pillows. 1.1 x 2.1 m, the head posts 1.05 m. Base at y 0, the head toward -Z."""
import math, pathlib, sys
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[1]))
import importlib, incmodel as I, incfurn as F
importlib.reload(I); importlib.reload(F)

NAME = "inc_furn_guest_bed"
W, L = 1.1, 2.1


def build():
    I.start()
    R = I.rng(318)
    for sx in (-1, 1):
        for sz in (-1, 1):
            h = 1.05 if sz < 0 else 0.72
            x, z = sx * (W / 2 - 0.05), sz * (L / 2 - 0.05)
            I.add("Post", F.lathe([(0.045, 0), (0.045, h * 0.35), (0.06, h * 0.4), (0.04, h * 0.5), (0.04, h * 0.9), (0.055, h * 0.95), (0.03, h)], 6, cap_top=True),
                  "inc_wood", 0.86, I.engine_matrix((x, 0, z)))
    for sx in (-1, 1):
        I.plank("Rail", "inc_wood", (sx * (W / 2 - 0.05), 0.3, 0), (0.06, 0.16, L - 0.1), (0, 0, 0), 0.82, 0.01)
    for sz, top in ((-1, 0.95), (1, 0.62)):
        z = sz * (L / 2 - 0.05)
        I.plank("Board Rail", "inc_wood", (0, top, z), (W - 0.1, 0.07, 0.05), (0, 0, 0), 0.82, 0.0)
        I.plank("Board Rail", "inc_wood", (0, 0.4, z), (W - 0.1, 0.07, 0.05), (0, 0, 0), 0.82, 0.0)
        I.plank("Panel", "inc_wood", (0, (top + 0.4) / 2, z), (W - 0.14, top - 0.46, 0.03), (0, 0, 0), 1.05, 0.006)
    bm = I.bm_box(W - 0.12, 0.2, L - 0.16, 0.07)
    I.add("Mattress", bm, "inc_lime", 0.9, I.engine_matrix((0, 0.47, 0)))
    I.plank("Blanket", "inc_shutter", (0, 0.58, 0.32), (W - 0.06, 0.04, 1.2), (0, 0, 0), 1.0, 0.015)
    for sx in (-1, 1):
        I.plank("Blanket Side", "inc_shutter", (sx * (W / 2 - 0.035), 0.47, 0.32), (0.025, 0.22, 1.2), (0, 0, 0), 0.9, 0.0)
    I.plank("Stripe", "inc_lime", (0, 0.602, -0.05), (W - 0.05, 0.008, 0.08), (0, 0, 0), 1.0, 0.0)
    I.plank("Sheet Fold", "inc_lime", (0, 0.6, -0.33), (W - 0.08, 0.04, 0.16), (0, 0, 0), 1.0, 0.015)
    for x in (-0.24, 0.24):
        F.pillow("Pillow", "inc_lime", (x, 0.64, -0.78), (0.46, 0.13, 0.3), 1.0, (6, R.uniform(-4, 4), 0))
    return I.finish(NAME)


if __name__ == "__main__":
    build()
