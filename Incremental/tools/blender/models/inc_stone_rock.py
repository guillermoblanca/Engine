"""inc_stone_rock: the limestone boulder that is struck for stone: a pale rounded block split by a crack (two hulls with a gap), half
sunk, its top weathered flat, two smaller broken stones at its foot. Replaces the primitive one for one: about 2.5 x 2.1 m, 1.4 m high."""
import pathlib, sys
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[1]))
import importlib, incmodel as I
importlib.reload(I)

NAME = "inc_stone_rock"


def build():
    I.start()
    # the boulder, cracked in two along a slanted plane: two hulls side by side with a 6 cm gap
    I.add("Boulder", I.bm_rock((0.72, 0.95, 1.05), 21, points=48, squash_top=0.25), "inc_limestone", 0.95, I.engine_matrix((-0.5, 0.42, 0), (0, 0, 4)))
    I.add("Boulder", I.bm_rock((0.62, 0.86, 0.98), 22, points=44, squash_top=0.3), "inc_stone_grey", 1.08, I.engine_matrix((0.52, 0.36, 0.05), (0, 8, -6)))
    I.add("Stone", I.bm_rock((0.36, 0.24, 0.3), 23, points=12), "inc_stone_grey", 0.92, I.engine_matrix((1.05, 0.08, 0.75), (0, 30, 10)))
    I.add("Stone", I.bm_rock((0.26, 0.18, 0.24), 24, points=10), "inc_limestone", 1.05, I.engine_matrix((-0.9, 0.06, 0.95), (0, 70, 0)))
    return I.finish(NAME, views=((1.0, -1.3, 0.6), (-0.9, 1.0, 0.4)))


if __name__ == "__main__":
    build()
