"""inc_crates: a stack of wooden crates of the reference's docks: two side by side and one on top turned a little, each of horizontal
boards with gaps between them on a frame of dark corner battens, a lid of boards. Replaces the primitive one for one: 1.5 x 0.8 m,
1.35 m high."""
import pathlib, sys
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[1]))
import importlib, incmodel as I
importlib.reload(I)

NAME = "inc_crates"
R = I.rng(37)


def crate(c, s, yaw):
    cx, cy, cz = c
    m = I.engine_matrix((cx, cy, cz), (0, yaw, 0))
    h = s / 2

    def put(name, mid, size, pos, shade):
        bm = I.bm_box(*size, 0.006)
        I.bmesh.ops.translate(bm, vec=pos, verts=bm.verts)
        I.add(name, bm, mid, shade, m)
    put("Core", "inc_wood", (s - 0.05, s - 0.05, s - 0.05), (0, h, 0), 0.55)
    n = 3
    bh = s / n
    for face in range(4):
        for k in range(n):
            y = bh * (k + 0.5)
            sh = R.uniform(0.86, 1.12)
            if face == 0: put("Board", "inc_wood", (s - 0.1, bh - 0.035, 0.025), (0, y, h - 0.012), sh)
            elif face == 1: put("Board", "inc_wood", (s - 0.1, bh - 0.035, 0.025), (0, y, -h + 0.012), sh)
            elif face == 2: put("Board", "inc_wood", (0.025, bh - 0.035, s - 0.1), (h - 0.012, y, 0), sh)
            else: put("Board", "inc_wood", (0.025, bh - 0.035, s - 0.1), (-h + 0.012, y, 0), sh)
    for sx in (-1, 1):
        for sz in (-1, 1):
            put("Batten", "inc_pine_bark", (0.07, s, 0.07), (sx * (h - 0.03), h, sz * (h - 0.03)), R.uniform(0.85, 1.05))
    for k in range(4):
        put("Lid", "inc_wood", (s - 0.02, 0.03, s / 4 - 0.02), (0, s + 0.012, -h + s / 8 + k * s / 4), R.uniform(0.9, 1.12))
    for sz in (-1, 1):
        put("Lid Batten", "inc_pine_bark", (s, 0.04, 0.07), (0, s + 0.035, sz * (h - 0.1)), 0.9)


def build():
    I.start()
    crate((-0.39, 0.0, 0.0), 0.7, R.uniform(-3, 3))
    crate((0.39, 0.0, 0.02), 0.7, R.uniform(-4, 4))
    crate((0.15, 0.745, 0.0), 0.58, 15)
    return I.finish(NAME, views=((1.0, -1.3, 0.6), (-1.0, 0.8, 0.4)))


if __name__ == "__main__":
    build()
