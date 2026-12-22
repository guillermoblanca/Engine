"""inc_bot_feller (+ inc_bot_feller_arm): the feller automaton (economy.json bots, green: fells the pines). The wooden puppet of
incbot.py with a pointed green hood and a felling axe on its right shoulder, the iron head behind it with its edge out."""
import pathlib, sys
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[1]))
import importlib, incmodel as I, incbot as B, inctools as T
importlib.reload(I); importlib.reload(B); importlib.reload(T)

NAME = "inc_bot_feller"
ACC = B.TRADE["feller"]


def build():
    I.start()
    B.body("feller", 74)
    B.cap_hood(ACC)
    # a green belt with a copper buckle
    I.add("Belt", I.bm_ring(0.245, 0.035, 8, width=0.06), ACC, 0.85, I.engine_matrix((0, 0.4, 0)))
    I.finish(NAME, views=((0.9, -1.2, 0.6), (0.0, -1.0, 0.25)))
    I.start()
    hand = (0.05, -0.26, 0.15)
    B.arm(hand)
    # the axe up against the shoulder: gripped low in front, the handle rising past the shoulder, the head beside the head with its edge
    # out (the tool's -X toward the automaton's outside)
    M = T.frame((hand[0] - 0.03, hand[1] - 0.12, hand[2] + 0.03), (0.2, 0.9, -0.18), (-1, 0, 0))
    T.axe(M, k=0.82, length=0.8, head=1.55, edge_mid=None)
    B.mirror_x()
    return I.finish(NAME + "_arm", views=((0.9, -1.2, 0.6),))


if __name__ == "__main__":
    build()
