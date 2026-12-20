"""inc_plank_stack: a stack of sawn planks drying on two sleepers, 2.6 m along x: layers of loose planks, each its own shade and a little
off line, the top layers shorter and stepped back, thin stickers between the layers. Replaces the primitive one for one: 2.6 x 1.0 m,
0.6 m high."""
import pathlib, sys
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[1]))
import importlib, incmodel as I
importlib.reload(I)

NAME = "inc_plank_stack"


def build():
    I.start()
    R = I.rng(19)
    for x in (-0.9, 0.9):
        I.plank("Sleeper", "inc_pine_bark", (x, 0.06, 0), (0.12, 0.12, 1.0), (0, R.uniform(-3, 3), 0), shade=0.85, bevel=0.015)
    y = 0.14
    for layer in range(8):
        n = 4 if layer < 5 else 3
        L = 2.6 if layer < 5 else 2.2
        x0 = 0.0 if layer < 5 else 0.12
        for i in range(n):
            z = (i - (n - 1) / 2) * 0.225
            I.plank("Plank", "inc_wood", (x0 + R.uniform(-0.04, 0.04), y, z + R.uniform(-0.01, 0.01)), (L - R.uniform(0, 0.1), 0.045, 0.21), (0, R.uniform(-1.2, 1.2), 0),
                    shade=R.uniform(0.84, 1.14))
        y += 0.05
        if layer in (1, 4):
            for x in (-0.9, 0.0, 0.9):
                I.plank("Sticker", "inc_pine_bark", (x, y - 0.005, 0), (0.05, 0.03, 0.95), shade=0.8, bevel=0.004)
            y += 0.03
    return I.finish(NAME, views=((1.0, -1.0, 0.6), (-1.0, 0.6, 0.4)))


if __name__ == "__main__":
    build()
