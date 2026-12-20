"""inc_pine_young: a young stone pine, 2.2 m: a thin bowed trunk and a small umbrella starting (the inc_pine builder, small and with
fewer lumps). Replaces the primitive one for one: trunk to 1.7 m, crown at ~1.8 m about 2.2 m across."""
import pathlib, sys
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[1]))
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
import importlib, incmodel as I
importlib.reload(I)
import inc_pine
importlib.reload(inc_pine)

NAME = "inc_pine_young"


def build():
    I.start()
    inc_pine.I = I
    inc_pine.pine(83, top=(-0.12, 1.7, 0.04), trunk_r=(0.1, 0.08, 0.065, 0.05), crown_c=(-0.1, 1.85, 0.0), crown_r=1.4, crown_h=0.36,
                  ring=6, upper=3, branches=2, lump_sub=2, branch_r=0.04)
    return I.finish(NAME, views=((1.0, -1.3, 0.55), (-0.9, 1.0, 0.25)))


if __name__ == "__main__":
    build()
