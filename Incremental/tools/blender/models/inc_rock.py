"""inc_rock: a limestone outcrop of the reference: two angular blocks with flat weathered tops and edges (convex hulls, not eggs), the
upper one tilted on the lower, and two broken stones at its foot, in shades of inc_stone_grey with a paler inc_limestone top. Replaces the
primitive inc_rock one for one: about 2.6 x 2.2 m, 1.3 m high, sunk a little into the ground (rock sits low)."""
import pathlib, sys
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[1]))
import importlib, incmodel as I
importlib.reload(I)

NAME = "inc_rock"


def build():
    I.start()
    R = I.rng(31)
    I.add("Base", I.bm_rock((1.15, 0.8, 0.95), 31, points=44, squash_top=0.3), "inc_stone_grey", 0.95, I.engine_matrix((0, 0.28, 0), (0, 15, 0)))
    I.add("Top", I.bm_rock((0.72, 0.42, 0.6), 32, points=36, squash_top=0.3), "inc_limestone", 0.92, I.engine_matrix((0.22, 0.97, -0.12), (6, 40, -9)))
    I.add("Side", I.bm_rock((0.45, 0.32, 0.4), 33, points=12), "inc_stone_grey", 1.08, I.engine_matrix((-1.05, 0.12, 0.45), (0, 70, 12)))
    I.add("Side", I.bm_rock((0.35, 0.25, 0.32), 34, points=12), "inc_stone_grey", 0.86, I.engine_matrix((0.95, 0.08, 0.6), (8, 20, 0)))
    I.add("Pebble", I.bm_rock((0.16, 0.1, 0.14), 35, points=10), "inc_limestone", 1.0, I.engine_matrix((0.4, 0.04, 1.0)))
    return I.finish(NAME, views=((1.0, -1.3, 0.6), (-0.9, 1.0, 0.4)))


if __name__ == "__main__":
    build()
