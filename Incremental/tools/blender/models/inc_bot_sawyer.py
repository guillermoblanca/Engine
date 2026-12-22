"""inc_bot_sawyer (+ inc_bot_sawyer_arm): the sawyer automaton (economy.json bots, magenta: saws at the bench). The wooden puppet of
incbot.py with a cocked magenta beret and a big frame saw in its right hand at its side, turned so that it reads from the front and
from the side."""
import pathlib, sys
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[1]))
import importlib, incmodel as I, incbot as B, inctools as T
importlib.reload(I); importlib.reload(B); importlib.reload(T)

NAME = "inc_bot_sawyer"
ACC = B.TRADE["sawyer"]


def build():
    I.start()
    B.body("sawyer", 73)
    B.cap_beret(ACC)
    # a pencil behind the ear... a carpenter's rule in a magenta pocket on its belly
    I.add("Pocket", I.bm_box(0.12, 0.1, 0.03, 0.01), ACC, 0.85, I.engine_matrix((-0.1, 0.33, 0.225)))
    I.add("Rule", I.bm_box(0.025, 0.12, 0.012, 0.0), "inc_wood", 1.15, I.engine_matrix((-0.12, 0.38, 0.245), (0, 0, 8)))
    I.finish(NAME, views=((0.9, -1.2, 0.6), (0.0, -1.0, 0.25)))
    I.start()
    hand = (0.07, -0.34, 0.1)
    B.arm(hand)
    # the frame saw hanging from the fist by its near stile, spreading forward and out
    M = T.frame((hand[0], hand[1] - 0.27, hand[2]), (0, 1, 0), (-0.55, 0, -0.84))
    T.frame_saw(M, k=0.95, cord_mid=ACC)
    B.mirror_x()
    return I.finish(NAME + "_arm", views=((0.9, -1.2, 0.6),))


if __name__ == "__main__":
    build()
