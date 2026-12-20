"""inc_log: one pine log of 1.4 m lying along z, centred on the origin's z, its axis 0.15 m up: faceted bark and light end grain with a
darker heart at both ends. Replaces the primitive inc_log one for one, and is the piece the log pile repeats (inc_log_pile: a stack of
12 copies that grows with its fill)."""
import pathlib, sys
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[1]))
import importlib, incmodel as I
importlib.reload(I)

NAME = "inc_log"


def build():
    I.start()
    I.log("Log", (0, 0.15, -0.7), (0, 0.15, 0.7), 0.148, 5)
    # a stub of a cut branch
    I.add("Knot", I.bm_cyl(0.035, 0.03, 0.05, 5, axis="x"), "inc_pine_bark", 0.9, I.engine_matrix((0.135, 0.19, 0.25)))
    return I.finish(NAME, views=((1.0, -1.0, 0.6), (-1.0, 0.6, 0.4)))


if __name__ == "__main__":
    build()
