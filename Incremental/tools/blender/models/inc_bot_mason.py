"""inc_bot_mason (+ inc_bot_mason_arm): the mason automaton (economy.json bots, white: strikes the quarry's rock). The wooden puppet of
incbot.py with a round limestone-white cap and an iron stonemason's sledge on its right shoulder, the head behind it."""
import pathlib, sys
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[1]))
import importlib, incmodel as I, incbot as B, inctools as T
importlib.reload(I); importlib.reload(B); importlib.reload(T)

NAME = "inc_bot_mason"
ACC = B.TRADE["mason"]


def build():
    I.start()
    B.body("mason", 72)
    B.cap_round(ACC)
    # a white apron's bib over the chest plate's edges (the mason's dust)
    I.add("Apron", I.bm_box(0.36, 0.26, 0.03, 0.01), ACC, 0.92, I.engine_matrix((0, 0.39, 0.235), (-6, 0, 0)))
    I.finish(NAME, views=((0.9, -1.2, 0.6), (0.0, -1.0, 0.25)))
    I.start()
    hand = (0.05, -0.26, 0.15)
    B.arm(hand)
    # the sledge up against the shoulder: gripped low in front, the handle rising past the shoulder, the iron head beside the head
    M = T.frame((hand[0] - 0.03, hand[1] - 0.12, hand[2] + 0.03), (0.2, 0.9, -0.2), (0, 0, 1))
    T.sledge(M, k=1.0, length=0.8)
    B.mirror_x()
    return I.finish(NAME + "_arm", views=((0.9, -1.2, 0.6),))


if __name__ == "__main__":
    build()
