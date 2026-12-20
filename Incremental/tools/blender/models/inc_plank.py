"""inc_plank: one sawn plank, 0.2 x 0.04 x 1.8 m along z, centred on the origin: weathered wood with bevelled edges and a lighter sawn
end. The piece the plank pile repeats (inc_plank_pile: five layers of four, shown by its fill)."""
import pathlib, sys
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[1]))
import importlib, incmodel as I
importlib.reload(I)

NAME = "inc_plank"


def build():
    I.start()
    I.plank("Plank", "inc_wood", (0, 0, 0), (0.2, 0.04, 1.76), shade=1.0, bevel=0.007)
    for z in (-0.885, 0.885):
        I.plank("Plank End", "inc_wood", (0, 0, z), (0.194, 0.036, 0.012), shade=1.16, bevel=0.0)
    return I.finish(NAME, views=((1.0, -1.0, 0.6), (-1.0, 0.6, 0.4)))


if __name__ == "__main__":
    build()
