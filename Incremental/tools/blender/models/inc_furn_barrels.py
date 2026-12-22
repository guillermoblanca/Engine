"""inc_furn_barrels: the cellar's toneles (furn_barrels, propuesta-casa-y-dormir.md 4.1): two big casks lying side by side on a cradle of
squared pine beams, each with its staves in shades, dark iron hoops and a wooden spigot in its front head. Not
inc_barrels (the standing barrels of the dock): a cellar's wine and oil, lying down. 1.5 x 1.1 m, 0.95 m high. Base at y 0, the heads and
spigots toward +Z."""
import math, pathlib, sys
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[1]))
import importlib, incmodel as I, incfurn as F
importlib.reload(I); importlib.reload(F)

NAME = "inc_furn_barrels"
R0, LEN = 0.34, 0.95
CY = 0.12 + R0 + 0.04     # the casks' axis height on the cradle


def build():
    I.start()
    R = I.rng(314)
    # the cradle: two long beams under the casks and two cross sleepers with chocks
    for z in (-0.3, 0.3):
        I.plank("Sleeper", "inc_pine_bark", (0, 0.05, z), (1.5, 0.1, 0.12), (0, 0, 0), R.uniform(0.86, 0.98), 0.0)
    for x in (-0.37, 0.37):
        for z in (-0.3, 0.3):
            for sx in (-1, 1):
                I.plank("Chock", "inc_pine_bark", (x + sx * 0.25, 0.14, z), (0.12, 0.09, 0.12), (0, 0, sx * -25), 0.8, 0.0)
    for k, x in enumerate((-0.37, 0.37)):
        # a cask built standing (F.barrel), laid on its side with its head toward +Z
        m = I.engine_matrix((x, CY, -LEN / 2), (90, 0, 0))
        F.barrel(R, m, r0=R0 - 0.05, belly=0.05, h=LEN, staves=10, lid=False)
        for end, zz in ((0, -LEN / 2 + 0.03), (1, LEN / 2 - 0.03)):
            I.add("Head", I.bm_cyl(R0 - 0.06, R0 - 0.06, 0.02, 12, axis="z"), "inc_wood", 0.8 if end else 0.7, I.engine_matrix((x, CY, zz - 0.01)))
        I.add("Spigot", I.bm_cyl(0.03, 0.022, 0.12, 6, axis="z"), "inc_wood", 0.6, I.engine_matrix((x, CY - 0.14, LEN / 2 - 0.02)))
        I.plank("Tap", "inc_wood", (x, CY - 0.11, LEN / 2 + 0.08), (0.02, 0.06, 0.02), (0, 0, 0), 0.55, 0.0)
    return I.finish(NAME)


if __name__ == "__main__":
    build()
