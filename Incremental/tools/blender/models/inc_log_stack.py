"""inc_log_stack: a stack of pine logs of the reference's yards, 3 m long along z: four on the ground, three in their hollows, each its own
thickness and a little off its neighbours, the end grain light, held by two stakes driven at the sides. Replaces the primitive one for
one: 1.8 x 3.0 m, ~0.8 m high."""
import pathlib, sys
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[1]))
import importlib, incmodel as I
importlib.reload(I)

NAME = "inc_log_stack"


def build():
    I.start()
    R = I.rng(13)
    for row, (n, y) in enumerate(((4, 0.21), (3, 0.56))):
        for i in range(n):
            x = (i - (n - 1) / 2) * 0.44
            r = R.uniform(0.18, 0.22)
            dz = R.uniform(-0.12, 0.12)
            L = R.uniform(2.8, 3.05)
            I.log("Log", (x + R.uniform(-0.02, 0.02), y - 0.21 + r + (0.02 if row else 0), -L / 2 + dz), (x + R.uniform(-0.02, 0.02), y - 0.21 + r, L / 2 + dz), r, 13 + row * 10 + i,
                  shade=R.uniform(0.9, 1.08))
    for x in (-1.0, 1.0):
        I.add("Stake", I.bm_tube([(x, -0.1, 0.4), (x * 1.01, 0.5, 0.4), (x * 1.03, 0.95, 0.4)], (0.05, 0.045, 0.04), sides=5, seed=int(x * 7) + 50), "inc_pine_bark", 0.85)
        I.add("Stake", I.bm_tube([(x, -0.1, -0.6), (x * 1.01, 0.5, -0.6), (x * 1.03, 0.9, -0.6)], (0.05, 0.045, 0.04), sides=5, seed=int(x * 7) + 60), "inc_pine_bark", 0.9)
    return I.finish(NAME, views=((1.0, -1.0, 0.6), (-1.0, 0.6, 0.4)))


if __name__ == "__main__":
    build()
