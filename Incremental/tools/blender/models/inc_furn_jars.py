"""inc_furn_jars: the kitchen's tinajas (furn_jars, propuesta-casa-y-dormir.md 4.1): two big bellied clay jars with a darker glazed lip
and a lid of boards with a knob, a smaller terracotta one with a cork-stoppered neck, standing on a low limestone kerb. 1.2 x 0.6 m,
0.95 m high. Base at y 0."""
import math, pathlib, sys
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[1]))
import importlib, incmodel as I, incfurn as F
importlib.reload(I); importlib.reload(F)

NAME = "inc_furn_jars"


def jar(R, at, k, mid, shade, lid=True):
    prof = [(0.14 * k, 0.0), (0.24 * k, 0.12 * k), (0.28 * k, 0.36 * k), (0.25 * k, 0.6 * k), (0.15 * k, 0.78 * k), (0.15 * k, 0.84 * k)]
    I.add("Jar", F.lathe(prof, 10), mid, shade, I.engine_matrix(at, (0, R.uniform(0, 30), 0)))
    top = at[1] + 0.84 * k
    I.add("Lip", I.bm_ring(0.16 * k, 0.03, 10, "y", 0.04), mid, shade * 0.72, I.engine_matrix((at[0], top - 0.015, at[2])))
    if lid:
        I.add("Lid", I.bm_cyl(0.2 * k, 0.2 * k, 0.03, 10), "inc_wood", R.uniform(0.84, 0.96), I.engine_matrix((at[0], top, at[2])))
        I.plank("Lid Batten", "inc_wood", (at[0], top + 0.04, at[2]), (0.34 * k, 0.025, 0.05), (0, R.uniform(-30, 30), 0), 0.74, 0.004)
    else:
        I.add("Cork", I.bm_cyl(0.1 * k, 0.11 * k, 0.07, 8), "inc_wood", 0.7, I.engine_matrix((at[0], top - 0.02, at[2])))


def build():
    I.start()
    R = I.rng(309)
    I.plank("Kerb", "inc_limestone", (0, 0.04, -0.1), (1.2, 0.08, 0.6), (0, 0, 0), 0.9, 0.02)
    jar(R, (-0.3, 0.08, -0.12), 1.0, "inc_clay", 1.0)
    jar(R, (0.27, 0.08, -0.08), 0.92, "inc_clay", 0.92)
    jar(R, (0.46, 0.0, 0.3), 0.5, "inc_terracotta", 1.0, lid=False)
    return I.finish(NAME)


if __name__ == "__main__":
    build()
