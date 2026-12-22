"""inc_bot_porter (+ inc_bot_porter_arm): the porter automaton (economy.json bots, blue: takes the logs). The wooden puppet of incbot.py
with a flat blue cap and a tall wicker back-basket (cuevano) on leather straps: the log, the stone or the planks it carries are drawn in
the basket's mouth (IncrementalApp AddBots: at 0, 1.3, -0.15). Its right arm holds the strap in front of its chest."""
import pathlib, sys
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[1]))
import importlib, incmodel as I, incbot as B
importlib.reload(I); importlib.reload(B)

NAME = "inc_bot_porter"
ACC = B.TRADE["porter"]


def build():
    I.start()
    B.body("porter", 71)
    B.cap_flat(ACC)
    # the basket: a cone of wicker courses widening upward, leaning back, its mouth under the load; a blue band, a dark inside
    z, tilt = -0.44, 0
    m = I.engine_matrix((0, 0.42, z), (tilt, 0, 0))
    courses = [(0.0, 0.15), (0.18, 0.18), (0.36, 0.21), (0.54, 0.24), (0.7, 0.27)]
    for i in range(len(courses) - 1):
        (y0, r0), (y1, r1) = courses[i], courses[i + 1]
        mid = ACC if i == 2 else "inc_wood"
        I.add("Basket", I.bm_cyl(r0, r1, y1 - y0, 8, cap=(i == 0)), mid, 0.95 if i % 2 else 1.08, m @ I.engine_matrix((0, y0, 0)))
    I.add("Basket Rim", I.bm_ring(0.27, 0.04, 8, width=0.05), "inc_pine_bark", 1.0, m @ I.engine_matrix((0, 0.71, 0)))
    I.add("Basket Inside", I.bm_cyl(0.24, 0.24, 0.01, 8), "inc_hollow", 1.0, m @ I.engine_matrix((0, 0.6, 0)))
    for s in (-1, 1):
        # the leather straps from the basket's rim over the shoulders down the chest
        I.add("Strap", I.bm_tube([(s * 0.17, 1.02, -0.3), (s * 0.19, 0.84, -0.12), (s * 0.2, 0.78, 0.05), (s * 0.17, 0.5, 0.24)],
                                 [0.025, 0.025, 0.025, 0.025], sides=4, wobble=0.0), "inc_pine_bark", 0.8)
    I.finish(NAME, views=((0.9, -1.2, 0.6), (0.0, -1.0, 0.25)))
    # the right arm, round its shoulder pivot: the hand on the strap in front of the chest
    I.start()
    B.arm((-0.08, -0.14, 0.2))
    B.mirror_x()
    return I.finish(NAME + "_arm", views=((0.9, -1.2, 0.6),))


if __name__ == "__main__":
    build()
