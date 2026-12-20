"""inc_chute_run: one 2 m piece of the drawn chute's trough of the reference's log flume, along z, origin at its middle bottom: a channel
of boards (four on the bottom, two courses on each side) held by a U frame of dark timber at each end, flush with its ends so the
pieces join into one flume. Replaces the primitive one for one: 1.08 x 2.04 m, 0.5 m high; no post (the trestles reach the ground)."""
import pathlib, sys
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[1]))
import importlib, incmodel as I
importlib.reload(I)

NAME = "inc_chute_run"


def build():
    I.start()
    R = I.rng(89)
    L = 2.04
    for k in range(4):
        I.plank("Bottom", "inc_wood", (-0.33 + 0.22 * k, 0.07, 0), (0.21, 0.05, L), (0, 0, R.uniform(-1, 1)), R.uniform(0.85, 1.1))
    for sx in (-1, 1):
        for k in range(2):
            I.plank("Side", "inc_wood", (sx * 0.43, 0.17 + 0.17 * k, 0), (0.05, 0.16, L), (0, 0, sx * 4), R.uniform(0.85, 1.1))
    for z in (-0.94, 0.94):
        I.plank("Rib", "inc_pine_bark", (0, 0.02, z), (1.06, 0.08, 0.1), shade=0.9)
        for sx in (-1, 1):
            I.plank("Rib", "inc_pine_bark", (sx * 0.5, 0.25, z), (0.08, 0.5, 0.1), shade=0.9)
    return I.finish(NAME, views=((0.9, -1.2, 0.8), (-1.0, 0.8, 0.5)))


if __name__ == "__main__":
    build()
