"""The village that comes back (village.json): the fountain running, the forge under its roof, the market's stall (and what was left of it), the house of
the first neighbour, the square's lanterns and its long table. Metres, y up, the front toward +z; each one in the place and with the measures of
its ruin (pueblo.py)."""
import math
import numpy as np
from bosque import rock
from gltfio import Mesh
from house import UP, barrel, box, lathe, pole, tiled_roof
from mine import ball, crate, lantern, sheet, timber
from plants import tube, unit
from pueblo import FLOOR, fallen_stones, forge, palette, wall
from quarry import ashlar
from station import hang

KINDS = ("block", "block_grey", "block_warm")


def joined(mesh, *others):
    for o in others:
        for name, (p, n, uv, idx, _) in o.parts.items(): mesh.add(name, np.concatenate(p), np.concatenate(n), np.concatenate(uv), np.concatenate(idx))
    return mesh


def fountain():
    """The ring of the dry one, whole and washed, with its bowl; the water in both, and the four threads that fall from one to the other."""
    mesh, water, rng = Mesh(), Mesh(), np.random.default_rng(701)
    for i in range(22):
        a = 2 * math.pi * i / 22
        ashlar(mesh, (1.86 * math.cos(a), 0.2, 1.86 * math.sin(a)), (0.275, 0.25, 0.14), -a + math.pi / 2, rng, 0.05, 3, material=KINDS[rng.integers(3)])
    for i in range(16):
        a = 2 * math.pi * (i + 0.3) / 16
        ashlar(mesh, (1.86 * math.cos(a), 0.485, 1.86 * math.sin(a)), (0.372, 0.055, 0.215), -a + math.pi / 2, rng, 0.05, 4, 0.0, KINDS[rng.integers(3)])
    for i, a in enumerate((0.5, 2.6, 4.5)):
        ashlar(mesh, (2.0 * math.cos(a), 0.42, 2.0 * math.sin(a)), (0.17, 0.42, 0.17), -a, rng, 0.08, 4, material=KINDS[i])
        ashlar(mesh, (2.0 * math.cos(a), 0.88, 2.0 * math.sin(a)), (0.21, 0.05, 0.21), -a, rng, 0.08, 3, material=KINDS[i])
    lathe(mesh, "block_wet", (0, 0.05, 0), [(1.76, 0.4), (1.74, 0.0), (0, 0.001)], 36, 0.9)
    lathe(mesh, "block", (0, 0.05, 0), [(0, 0), (0.36, 0), (0.36, 0.14), (0.3, 0.17), (0.2, 0.25), (0.15, 0.36), (0.18, 0.5), (0.24, 0.6), (0.19, 0.68), (0.2, 0.74), (0.4, 0.84), (0.55, 0.98), (0.52, 1.0), (0.38, 0.9), (0, 0.86)], 32, 0.9)
    lathe(mesh, "iron", (0, 0.9, 0), [(0.03, 0), (0.03, 0.2), (0.018, 0.24), (0, 0.24)], 10)

    def disc(r, y, wave):   # rings of water that run out from under the four threads
        q, t = np.meshgrid(np.linspace(0, r, 40), np.linspace(0, 2 * math.pi, 73), indexing="ij")
        x, z = q * np.cos(t), q * np.sin(t)
        h = sum(np.sin(np.hypot(x - 0.72 * math.cos(k), z - 0.72 * math.sin(k)) * 26) * np.exp(-3.2 * np.hypot(x - 0.72 * math.cos(k), z - 0.72 * math.sin(k))) for k in SPOUTS) if wave else 0 * q
        return np.stack([x, y + 0.012 * h, z], 2)
    sheet(water, "water", disc(1.74, 0.40, True), 1.0)
    sheet(water, "water", disc(0.50, 1.018, False), 1.0)
    for k in SPOUTS:
        out = np.array([math.cos(k), 0, math.sin(k)])
        side = np.array([-out[2], 0, out[0]])
        for j in range(3):
            for turn in (side, out):
                strand = np.array([[out * (0.53 + 0.17 * t) + UP * (1.03 - 0.62 * t * t) + side * 0.016 * (j - 1) + turn * s * 0.013 * (1.2 - 0.4 * t) + side * 0.004 * math.sin(13 * t + 2 * j) for t in np.linspace(0, 1, 14)] for s in (1, -1)])
                sheet(water, "foam", strand, 0.5); sheet(water, "foam", strand[:, :][::-1], 0.5)
        lathe(water, "foam", out * 0.71 + UP * 0.402, [(0.085, 0), (0.05, 0.012), (0, 0.016)], 12)
    # the water that jumps in the middle
    for j in range(5):
        a = 6.28 * j / 5
        d, e = np.array([math.cos(a), 0, math.sin(a)]), np.array([-math.sin(a), 0, math.cos(a)])
        strand = np.array([[d * 0.17 * t + UP * (1.13 + 0.62 * t - 0.72 * t * t) + e * s * 0.011 for t in np.linspace(0, 1, 12)] for s in (1, -1)])
        sheet(water, "foam", strand, 0.5); sheet(water, "foam", strand[::-1], 0.5)
    return mesh, water


SPOUTS = [0.35 + math.pi / 2 * k for k in range(4)]


def slope(mesh, x0, x1, back, front, rng, gone=lambda x, z: False):
    """One slope of barrel tiles over boards, from `back` (y, z: high) to `front` (low); none where `gone`."""
    across = np.array([1.0, 0, 0])
    top = np.array([0, back[0], back[1]])
    d = np.array([0, front[0], front[1]]) - top
    length = float(np.linalg.norm(d))
    down = d / length
    up = np.cross(down, across)
    up = up if up[1] > 0 else -up
    pitch, course = 0.232, 0.37
    for k in range(int(length / 0.2)):
        s = 0.1 + 0.2 * k
        q = top + down * s
        for a, b in ((x0, x1),) if not gone(1.05, q[2]) else ((x0, 0.5), (1.6, x1)): box(mesh, "cut", np.array([(a + b) / 2, 0, 0]) + q - up * 0.03, (b - a - 0.06, 0.035, 0.19), (across, up, down), 1.3, rng)
    for x in np.linspace(x0 + 0.2, x1 - 0.2, 9):
        if not gone(x, -1.0): pole(mesh, across * x + top + down * 0.05 - up * 0.11, across * x + top + down * (length + 0.05) - up * 0.12, 0.06, int(400 + 10 * x), 0.15, 8, "old")
    for i in range(int((x1 - x0) / pitch) + 1):
        x = x0 + 0.03 + i * pitch
        for k in range(int(length / course) + 1):
            low = length + 0.06 - k * course + rng.normal(0, 0.012)
            high = max(low - 0.46, 0.0)
            if low < 0.12 or gone(x, (top + down * (low + high) / 2)[2]): continue
            lift = 0.012 * (k % 2) + rng.normal(0, 0.004)
            base = top + across * (x + pitch / 2)
            barrel(mesh, base + down * (low - 0.05) + up * 0.075, base + down * high + up * 0.085, across, -up, 0.098, 0.105, rng, 3)
            base = top + across * x
            barrel(mesh, base + down * low + up * (0.052 + lift), base + down * high + up * (0.034 + lift), across, up, 0.093, 0.076, rng, 5)


def forge_back():
    """The forge with its walls to their height again, a slope of tiles from the back wall to the piers, the bellows by the hearth and the irons on the
    wall. The hearth, the anvil and the bench are the ruin's own."""
    old, _, _, metal = forge()
    mesh, embers, rng = Mesh(), Mesh(), np.random.default_rng(651)
    # (of the ruin: all but its broken walls and the poles its vine hung from)
    keep = Mesh()
    hearth_and_bench(keep, np.random.default_rng(652))
    joined(mesh, keep)
    wall(mesh, None, (-3.6, -1.35), (3.6, -1.35), lambda t: 2.86, 652, holes=((4.6, 5.4, 1.0, 1.9),), plaster=0.9)
    wall(mesh, None, (-3.35, -1.1), (-3.35, 1.3), lambda t: 2.86 - 0.4 * t, 653, holes=((0.8, 1.6, -0.3, 1.95),), plaster=0.8)
    wall(mesh, None, (3.35, -1.1), (3.35, 0.2), lambda t: 2.86 - 0.22 * t, 654, plaster=0.8)
    for i, x in enumerate((-3.35, -0.9, 1.3, 3.35)):
        for k in range(6): ashlar(mesh, (x, 0.18 + 0.36 * k, 1.35), (0.23, 0.18, 0.23), rng.normal(0, 0.03), rng, 0.1, 3, material=KINDS[rng.integers(3)])
        ashlar(mesh, (x, 2.2, 1.35), (0.29, 0.05, 0.29), 0, rng, 0.08, 3, material="block")
    timber(mesh, (-3.7, 2.35, 1.35), (3.7, 2.35, 1.35), 0.2, 0.2, rng, None, "old")
    slope(mesh, -3.85, 3.85, (3.12, -1.72), (2.5, 1.95), rng, lambda x, z: abs(x - 1.05) < 0.58 and z < -0.42)
    for k in range(150):
        r = rng.uniform(0.02, 0.045)
        glow = rng.uniform() < 0.5
        rock(embers if glow else mesh, (1.05 + rng.normal(0, 0.26), 0.84 + rng.uniform(0, 0.06), -0.68 + rng.normal(0, 0.13)), (r * 1.2, r * 0.8, r), rng, "ember" if glow else "char", 2, rng.uniform(0, 3))
    # the bellows: two boards and the leather in folds between them, on a stand of its own, its nose in the hearth
    a, b = np.array([2.72, 0.95, -0.7]), np.array([1.75, 0.86, -0.7])
    for s, lean in ((-1, 0.0), (1, 0.16)):
        box(mesh, "old", (a + b) / 2 + UP * (0.03 + s * 0.09 + lean / 2), (1.0, 0.035, 0.46), (unit(b - a + UP * -lean * (s > 0)), UP, (0, 0, 1)), rng=rng)
    for k in range(5): box(mesh, "leather", (2.3, 0.84 + 0.055 * k, -0.7), (0.78, 0.03, 0.42 - 0.05 * (k % 2)), rng=rng)
    tube(mesh, "iron", [(1.8, 0.88, -0.7), (1.45, 0.86, -0.7)], [0.05, 0.03], 10, 0.3, 1)
    for x in (2.0, 2.65):
        for z in (-0.88, -0.52): box(mesh, "old", (x, 0.4, z), (0.07, 0.82, 0.07), rng=rng)
    pole(mesh, (2.75, 1.2, -0.7), (2.75, 1.75, 0.35), 0.022, 71, 0.1, 7, "old")
    # tongs and hammers on the back wall; a tub of water
    box(mesh, "old", (-2.0, 1.75, -1.03), (1.5, 0.09, 0.04), rng=rng)
    for i in range(6):
        x = -2.6 + 0.24 * i
        tube(metal, "iron", [(x, 1.72, -0.98), (x + 0.01, 1.28, -0.98)], [0.01] * 2, 6, 0.3, 1)
        if i % 2: box(metal, "iron", (x, 1.72, -0.97), (0.13, 0.055, 0.055), rng=rng)
        else: tube(metal, "iron", [(x + 0.05, 1.72, -0.98), (x, 1.5, -0.98), (x + 0.04, 1.28, -0.98)], [0.009] * 3, 6, 0.3, 1)
    lathe(mesh, "wet", (2.45, 0, 0.35), [(0, 0.03), (0.2, 0.03), (0.2, 0), (0.24, 0.0), (0.27, 0.22), (0.25, 0.44), (0.22, 0.44), (0.24, 0.36)], 16, 0.5)
    lathe(mesh, "water", (2.45, 0.36, 0.35), [(0.24, 0), (0, 0.001)], 16)
    return mesh, metal, embers


def hearth_and_bench(mesh, rng):
    """The ruin's hearth with its stack, its anvil's block and its bench (pueblo.forge, the same places)."""
    for j in range(2):
        for i in range(4):
            for z in (-0.95, -0.45): ashlar(mesh, (0.35 + 0.44 * i + 0.1 * j, 0.2 + 0.4 * j, z), (0.22, 0.2, 0.25), rng.normal(0, 0.03), rng, 0.1, 3, material=KINDS[rng.integers(3)])
    for j in range(18):
        k = 1 - 0.028 * j if j < 9 else 0.76
        for s, (dx, dz, w, d) in enumerate(((0, -0.36, 0.5, 0.13), (0, 0.36, 0.5, 0.13), (-0.42, 0, 0.13, 0.26), (0.42, 0, 0.13, 0.26))):
            if j < 4 and s == 1: continue
            ashlar(mesh, (1.05 + dx * k, 1.02 + 0.2 * j, -0.98 + dz * k), (w * k, 0.105, d), rng.normal(0, 0.03), rng, 0.14, 2, material=KINDS[rng.integers(3)])
    for x in (-0.3, 0.3):
        for z in (-0.24, 0.24): box(mesh, "tile_2", (1.05 + x, 4.72, -0.98 + z), (0.12, 0.26, 0.12), rng=rng)
    ashlar(mesh, (1.05, 4.9, -0.98), (0.46, 0.05, 0.4), 0.03, rng, 0.1, 3, material="block_grey")
    lathe(mesh, "old", (-0.75, -0.05, 0.1), [(0, 0), (0.26, 0), (0.24, 0.5), (0.23, 0.55), (0, 0.55)], 14, 0.7)
    for x in (-2.6, -1.5): box(mesh, "old", (x, 0.38, -0.72), (0.09, 0.78, 0.5), rng=rng)
    for k in range(3): box(mesh, "old", (-2.05, 0.8, -0.92 + 0.19 * k), (1.5, 0.05, 0.18), rng=rng)


def billet():
    """Three bars out of the fire."""
    mesh, rng = Mesh(), np.random.default_rng(12)
    for k in range(3): box(mesh, "hot", (0.02 * k, 0.012 + 0.002 * k, -0.045 + 0.045 * k), (0.2, 0.026, 0.026), rng=rng)
    return mesh


def neighbour_house():
    """The house of the street with its roof on (pueblo.house(610), 5.0 x 4.0): limewash, a blue door, the window's shutters open, the chimney."""
    mesh, rng = Mesh(), np.random.default_rng(1610)
    x, z = 2.5, 2.0
    wall(mesh, None, (-x, z - 0.26), (x, z - 0.26), lambda t: 2.5, 611, holes=((1.0, 2.0, -0.3, 2.0), (3.2, 4.0, 1.0, 1.9)), plaster=1.3)
    wall(mesh, None, (-x, -z + 0.26), (x, -z + 0.26), lambda t: 2.5, 612, plaster=1.0)
    for s in (-1, 1): wall(mesh, None, (s * (x - 0.26), -z + 0.3), (s * (x - 0.26), z - 0.3), lambda t: 2.5 + 0.86 * (1 - abs(2 * t - 1)), 614 + s, plaster=1.2)
    joined(mesh, tiled_roof(5.75, 0.0, 3.66, 25.0, 2.62))
    for k in range(6):   # the door, of six boards, a hand open
        box(mesh, "blue", (-1.415 + 0.166 * k, 1.0, z - 0.2 + rng.normal(0, 0.003)), (0.16, 1.98, 0.035), rng=rng)
    for y in (0.35, 1.65): box(mesh, "blue", (-1.0, y, z - 0.165), (0.96, 0.1, 0.03), rng=rng)
    ball(mesh, "iron", (-0.62, 1.02, z - 0.14), 0.03, 1.0, 10)
    box(mesh, "dark", (1.1, 1.45, z - 0.3), (0.84, 0.94, 0.02))
    for s in (-1, 1):   # the shutters, back against the wall
        c = 1.1 + s * 0.68
        for k in range(3): box(mesh, "blue", (c - 0.13 + 0.13 * k, 1.45, z + 0.075), (0.122, 0.94, 0.028), rng=rng)
        for y in (1.14, 1.76): box(mesh, "blue", (c, y, z + 0.1), (0.38, 0.07, 0.022), rng=rng)
    ashlar(mesh, (-1.0, 0.03, z + 0.22), (0.62, 0.075, 0.26), 0, rng, 0.08, 4, material="block")
    for j in range(8):
        for dx, dz, w, d in ((0, -0.2, 0.31, 0.1), (0, 0.2, 0.31, 0.1), (-0.21, 0, 0.1, 0.12), (0.21, 0, 0.1, 0.12)): ashlar(mesh, (1.5 + dx, 2.75 + 0.2 * j, -0.9 + dz), (w, 0.105, d), rng.normal(0, 0.03), rng, 0.1, 2, material="lime_block")
    ashlar(mesh, (1.5, 4.32, -0.9), (0.4, 0.045, 0.38), 0, rng, 0.1, 3, material="block")
    # by the door: a bench of one board, a broom, a line of peppers drying under the eaves
    for u in (0.45, 1.75): box(mesh, "old", (u, 0.12, z + 0.33), (0.08, 0.6, 0.28), rng=rng)
    box(mesh, "cut", (1.1, 0.43, z + 0.33), (1.6, 0.05, 0.32), rng=rng)
    pole(mesh, (-0.28, 0.02, z + 0.3), (-0.34, 1.45, z + 0.08), 0.014, 5, 0.1, 6, "cut")
    tube(mesh, "straw", [(-0.27, 0.3, z + 0.26), (-0.26, 0.0, z + 0.32)], [0.03, 0.1], 10, 0.3, 1)
    line = hang((-2.3, 2.12, z + 0.16), (-1.65, 2.12, z + 0.16), 0.05, 8)
    tube(mesh, "cord", line, [0.006] * 8, 4, 0.2, 1)
    for p in line[1:-1]:
        for k in range(3): tube(mesh, "pepper", [p - UP * 0.07 * k, p - UP * (0.07 * k + 0.06) + [0.03 * (k - 1), 0, 0.01], p - UP * (0.07 * k + 0.12) + [0.035 * (k - 1), 0, 0.015]], [0.014, 0.018, 0.003], 6, 0.2, 1)
    return mesh


def cloth(mesh, a, b, c, d, sag, stripes, rng, colours=("cloth_red", "cloth"), torn=0.0):
    """A sheet of cloth between four corners (a -> b its back edge, c -> d its front one), in stripes, with a scalloped hem."""
    a, b, c, d = (np.asarray(v, float) for v in (a, b, c, d))
    for i in range(stripes):
        u = np.linspace(i / stripes, (i + 1) / stripes, 5)
        end = 1.0 - torn * rng.uniform(0, 1)
        v = np.linspace(0, end, 14)
        p = np.array([[(a + (b - a) * s) * (1 - t) + (c + (d - c) * s) * t - UP * sag * 4 * t * (1 - t) * (0.7 + 0.3 * math.sin(math.pi * s * 3)) + UP * 0.012 * math.sin(28 * s + 5 * t) for s in u] for t in v])
        hem = np.array([[p[-1, k] - UP * 0.17 * h * (1 - 0.45 * abs(k - 2) / 2) + (d - c) * 0 for k in range(5)] for h in (0, 0.5, 1)])
        for q in (p,) if torn else (p, hem):
            sheet(mesh, colours[i % 2], q, 0.7); sheet(mesh, colours[i % 2], q[:, ::-1] - UP * 0.004, 0.7)


def market():
    """The stall: four posts, the awning in stripes with seven hooks under its front, the counter with its baskets, a crate below."""
    mesh, metal, rng = Mesh(), Mesh(), np.random.default_rng(1701)
    for x in (-1.5, 1.5):
        pole(mesh, (x, -0.1, -0.72), (x, 2.55, -0.72), 0.055, int(20 + x), 0.12, 9, "cut")
        pole(mesh, (x, -0.1, 0.72), (x, 2.2, 0.72), 0.055, int(30 + x), 0.12, 9, "cut")
        pole(mesh, (x, 2.52, -0.78), (x, 2.12, 0.98), 0.04, int(40 + x), 0.12, 8, "cut")
    for y, z in ((2.5, -0.72), (2.17, 0.72)): pole(mesh, (-1.62, y, z), (1.62, y, z), 0.042, int(50 + z), 0.12, 8, "cut")
    cloth(mesh, (-1.62, 2.58, -0.85), (1.62, 2.58, -0.85), (-1.62, 2.15, 1.08), (1.62, 2.15, 1.08), 0.05, 13, rng)
    for i in range(7):
        x = -1.2 + 0.4 * i
        tube(metal, "iron", [(x, 2.14, 0.72), (x, 2.02, 0.72), (x + 0.03, 1.98, 0.72), (x + 0.05, 2.02, 0.72)], [0.006] * 4, 5, 0.3, 1)
    for i, x in enumerate((-1.2, -0.4, 0.4)):   # a string of garlic, a bunch of esparto, a ladle of copper
        if i == 0:
            for k in range(6): ball(mesh, "cloth", (x + 0.04 + 0.025 * (-1) ** k, 1.93 - 0.055 * k, 0.72), 0.034, 0.9, 10)
        elif i == 1:
            for k in range(26): tube(mesh, "straw", [(x + 0.05, 1.98, 0.72), (x + 0.05 + rng.normal(0, 0.05), 1.55 + rng.uniform(0, 0.08), 0.72 + rng.normal(0, 0.05))], [0.005, 0.003], 4, 0.2, k)
        else:
            tube(metal, "copper", [(x + 0.05, 1.98, 0.72), (x + 0.05, 1.7, 0.72)], [0.007] * 2, 6, 0.3, 1)
            lathe(metal, "copper", (x + 0.05, 1.6, 0.72), [(0, 0), (0.05, 0.02), (0.075, 0.07), (0.07, 0.07), (0.045, 0.025), (0, 0.008)], 14)
    # the counter
    for x in (-1.2, 1.2):
        for s in (-1, 1): timber(mesh, (x, -0.1, 0.3 + 0.27 * s), (x, 0.84, 0.3 - 0.05 * s), 0.06, 0.06, rng, (1, 0, 0), "old")
    for k in range(4): box(mesh, "cut", (0, 0.87, 0.06 + 0.16 * k), (2.8, 0.04, 0.152), rng=rng)
    for k in range(3): box(mesh, "old", (0, 0.32 + 0.19 * k, 0.6), (2.7, 0.17, 0.025), rng=rng)

    def basket(at, r, fill, size, count):
        lathe(mesh, "wicker", at, [(0, 0), (r * 0.75, 0), (r * 0.95, 0.05), (r, 0.13), (r * 1.04, 0.15), (r * 0.96, 0.15), (r * 0.9, 0.1), (0, 0.09)], 20, 0.12)
        for _ in range(count):
            a, q = rng.uniform(0, 6.28), r * 0.8 * math.sqrt(rng.uniform())
            ball(mesh, fill, np.asarray(at) + [q * math.cos(a), 0.13 + 0.05 * (1 - q / r) + rng.uniform(0, 0.02), q * math.sin(a)], size * rng.uniform(0.85, 1.1), 0.9, 10)
    basket((-1.05, 0.89, 0.3), 0.2, "tomato", 0.045, 26)
    basket((-0.55, 0.89, 0.28), 0.2, "orange", 0.05, 22)
    basket((-0.05, 0.89, 0.32), 0.19, "potato", 0.045, 24)
    for k in range(5): box(mesh, f"tile_{k}", (0.55, 0.905 + 0.028 * k, 0.3), (0.34, 0.025, 0.2), rng=rng)
    for k, u in enumerate((0.95, 1.18)): lathe(mesh, "clay", (u, 0.89, 0.25 + 0.12 * k), [(0, 0), (0.06, 0), (0.09, 0.08), (0.08, 0.16), (0.045, 0.2), (0.055, 0.23), (0.04, 0.23), (0.03, 0.2)], 16, 0.4)
    crate(mesh, (0.9, 0.0, -0.35), (0.7, 0.4, 0.5), 0.1, rng)
    box(mesh, "slate", (1.5, 1.35, 0.8), (0.4, 0.55, 0.02), rng=rng)   # what is asked for today
    for s in (-1, 1): box(mesh, "old", (1.5 + 0.21 * s, 1.35, 0.8), (0.03, 0.6, 0.035), rng=rng)
    for s in (-1, 1): box(mesh, "old", (1.5, 1.35 + 0.29 * s, 0.8), (0.45, 0.03, 0.035), rng=rng)
    return mesh, metal


def market_ruin():
    """What was left of it: two posts, the counter fallen on a side, its cloth in rags over it."""
    mesh, rng = Mesh(), np.random.default_rng(1702)
    pole(mesh, (-1.5, -0.1, -0.72), (-1.58, 2.5, -0.8), 0.055, 21, 0.2, 9, "old")
    pole(mesh, (1.5, -0.1, -0.72), (1.34, 1.7, -0.62), 0.055, 22, 0.3, 9, "old")
    pole(mesh, (-1.62, 2.4, -0.78), (0.9, 0.08, 0.1), 0.042, 23, 0.2, 8, "old")
    pole(mesh, (-1.2, 0.06, 0.95), (1.4, 0.05, 0.62), 0.045, 24, 0.2, 8, "old")
    d = unit(np.array([0, 0.62, -0.5]))
    for k in range(4):
        if k != 2: box(mesh, "old", np.array([0.15 + 0.06 * k, 0.12, 0.5]) + d * (0.16 * k), (2.5 - 0.2 * k, 0.04, 0.15), ((1, 0.01 * k, 0), np.cross(d, (1, 0, 0)), d), rng=rng)
    cloth(mesh, (-1.3, 1.5, -0.42), (0.2, 0.62, 0.12), (-1.1, 0.05, 0.75), (0.5, 0.06, 0.95), 0.06, 7, rng, ("rag_red", "rag"), 0.55)
    crate(mesh, (1.1, 0.0, -0.1), (0.7, 0.4, 0.5), 0.5, rng, 2)
    fallen_stones(mesh, (-0.4, -0.4), 0.8, 14, rng, 0.15)
    return mesh


POLES = [(-6.2, -2.1), (-6.6, 3.5), (-0.9, 3.8), (4.9, 3.5), (5.4, -2.7), (1.0, -3.9)]
HIGH = 3.45


def garland():
    """The square's lanterns: six poles round the fountain and the cords between them and across it, a small lantern each metre and a bit."""
    mesh, glass, rng = Mesh(), Mesh(), np.random.default_rng(1801)
    tops = []
    for k, (x, z) in enumerate(POLES):
        pole(mesh, (x, -0.5, z), (x, HIGH + 0.12, z), 0.05, 60 + k, 0.1, 9, "cut")
        for a in np.linspace(0, 6.28, 5)[:-1]: rock(mesh, (x + 0.14 * math.cos(a), 0.05, z + 0.14 * math.sin(a)), (0.1, 0.09, 0.09), rng, "stone", 3, a)
        tops.append(np.array([x, HIGH, z]))
    links = [(k, (k + 1) % 6, 0.35) for k in range(6)] + [(k, k + 3, 0.62) for k in range(3)]
    for i, (a, b, sag) in enumerate(links):
        pts = np.array(hang(tops[a], tops[b], sag, 26))
        tube(mesh, "cord", pts, [0.008] * len(pts), 5, 0.3, 1)
        run = np.concatenate([[0], np.cumsum(np.linalg.norm(np.diff(pts, axis=0), axis=1))])
        n = max(int(run[-1] / 1.25), 2)
        for k in range(1, n):
            at = np.array([np.interp(run[-1] * k / n, run, pts[:, c]) for c in range(3)])
            tube(mesh, "cord", [at, at - UP * 0.1], [0.004] * 2, 4, 0.3, 1)
            lathe(mesh, "iron", at - UP * 0.13, [(0, 0.035), (0.02, 0.03), (0.055, 0), (0, 0)], 10)
            name = ("glass", "glass", "rose", "glass", "amber")[(k + 2 * i) % 5]
            lathe(glass, name, at - UP * 0.31, [(0, 0), (0.045, 0.01), (0.08, 0.06), (0.085, 0.1), (0.07, 0.15), (0.045, 0.18), (0, 0.18)], 12)
    return mesh, glass


def lanterns_left():
    """A crate with the lanterns of the last feast, folded in a cloth."""
    mesh, rng = Mesh(), np.random.default_rng(1802)
    glass = Mesh()
    put = crate(mesh, (0, 0, 0), (0.9, 0.42, 0.62), 0.2, rng)
    for x, z in ((-0.26, -0.12), (0.02, 0.1), (0.27, -0.1)): lantern(mesh, glass, put(x, 0.05, z), 1.15)
    lantern(mesh, glass, (0.72, 0, 0.3), 1.15)
    joined(mesh, glass)
    cloth(mesh, put(-0.45, 0.47, -0.33), put(0.1, 0.47, -0.34), put(-0.52, 0.06, 0.42), put(0.0, 0.1, 0.46), -0.05, 4, rng, ("rag", "rag"), 0.2)
    return mesh


def table():
    """The long table of the feast: 2.8 m, its cloth, the bread, the jugs, the cups and a lamp; a bench at each side."""
    mesh, metal, glass, rng = Mesh(), Mesh(), Mesh(), np.random.default_rng(1803)
    for x in (-1.1, 1.1):
        for s in (-1, 1): timber(mesh, (x, -0.25, 0.37 * s), (x, 0.72, 0.18 * s), 0.07, 0.07, rng, (1, 0, 0), "old")
        box(mesh, "old", (x, 0.68, 0), (0.08, 0.07, 0.66), rng=rng)
    for k in range(4): box(mesh, "cut", (0, 0.735, -0.29 + 0.193 * k), (2.8, 0.04, 0.188), rng=rng)
    p = np.array([[(x, 0.76 + 0.003 * math.sin(20 * x) - (max(abs(z) - 0.4, 0) * 1.0), max(min(z, 0.41), -0.41) + 0.012 * math.sin(14 * x) * (abs(z) > 0.4)) for x in np.linspace(-1.05, 1.05, 50)] for z in np.linspace(-0.6, 0.6, 19)])
    sheet(mesh, "cloth", p[::-1], 0.6); sheet(mesh, "cloth", p - UP * 0.003, 0.6)
    for z in (-0.78, 0.78):
        for x in (-1.0, 1.0): box(mesh, "old", (x, 0.09, z), (0.07, 0.62, 0.26), rng=rng)
        box(mesh, "cut", (0, FLOOR, z), (2.6, 0.045, 0.28), rng=rng)
    for x in (-0.75, 0.5): lathe(mesh, "clay", (x, 0.762, 0.05), [(0, 0), (0.07, 0), (0.1, 0.09), (0.085, 0.18), (0.05, 0.22), (0.06, 0.26), (0.05, 0.26), (0.035, 0.2)], 18, 0.4)
    for x, z in ((-0.95, -0.24), (-0.4, 0.27), (0.05, -0.26), (0.3, 0.28), (0.85, -0.22), (0.95, 0.24)):
        lathe(mesh, "clay_dark", (x, 0.762, z), [(0, 0), (0.03, 0), (0.038, 0.07), (0.033, 0.07), (0.026, 0.01), (0, 0.01)], 12, 0.3)
        lathe(mesh, "clay", (x + 0.17, 0.762, z * 0.9), [(0, 0.004), (0.06, 0.004), (0.1, 0.022), (0.096, 0.026), (0.058, 0.012), (0, 0.01)], 18, 0.4)
    for x, z, r in ((-0.1, 0.05, 0.11), (0.95, 0.03, 0.095)): ball(mesh, "bread", (x, 0.80, z), r, 0.55, 18)
    lathe(mesh, "wicker", (-0.42, 0.762, -0.06), [(0, 0), (0.12, 0), (0.17, 0.07), (0.16, 0.075), (0.11, 0.02), (0, 0.02)], 18, 0.12)
    for _ in range(14):
        a, q = rng.uniform(0, 6.28), 0.1 * math.sqrt(rng.uniform())
        ball(mesh, ("tomato", "orange")[rng.integers(2)], (-0.42 + q * math.cos(a), 0.83 + rng.uniform(0, 0.03), -0.06 + q * math.sin(a)), 0.04, 0.92, 10)
    lantern(mesh, glass, (0.22, 0.762, 0.0), 1.0)
    return mesh, metal, glass


def build(out, tex):
    def maps(name, color=(1, 1, 1)): return {**{k: f"{tex}/{name}_{k}.jpg" for k in ("albedo", "normal", "arm")}, "color": list(color)}
    mats, _ = palette(tex)
    mats |= {"wood": maps("wood"), "plank": maps("wood", (0.8, 0.68, 0.56)), "beam": maps("wood", (0.72, 0.6, 0.5)), "cut": maps("wood", (0.86, 0.72, 0.55)), "blue": maps("paint", (0.16, 0.36, 0.62)), "wicker": maps("wood", (0.86, 0.66, 0.42)),
        "straw": maps("wood", (1.35, 1.12, 0.62)), "cord": maps("wood", (0.7, 0.58, 0.42)), "leather": maps("earth", (0.42, 0.26, 0.17)), "wet": maps("wood", (0.46, 0.38, 0.31)), "block_wet": maps("sawn", (0.26, 0.27, 0.24)),
        "lime": {**maps("plaster", (1.0, 0.97, 0.9))}, "lime_block": maps("plaster", (1.0, 0.96, 0.88)), "slate": maps("sawn", (0.10, 0.115, 0.12)),
        "cloth": maps("plaster", (1.05, 1.0, 0.9)), "cloth_red": maps("plaster", (0.62, 0.13, 0.08)), "rag": maps("earth", (0.95, 0.88, 0.76)), "rag_red": maps("earth", (0.5, 0.2, 0.14)),
        "water": {"color": [0.022, 0.042, 0.034], "roughness": 0.16}, "foam": {"color": [0.2, 0.25, 0.25], "roughness": 0.3}, "tomato": {"color": [0.55, 0.035, 0.015], "roughness": 0.32}, "orange": {"color": [0.78, 0.25, 0.015], "roughness": 0.5},
        "potato": maps("clay", (0.86, 0.72, 0.48)), "pepper": {"color": [0.36, 0.025, 0.012], "roughness": 0.4}, "bread": maps("clay", (0.95, 0.62, 0.32)), "glass": {"color": [0.12, 0.13, 0.12], "roughness": 0.15}}
    metal = {"iron": maps("brass", (0.28, 0.25, 0.22)), "copper": {**maps("brass", (1.0, 0.55, 0.34)), "metallic": 0.9}}
    count = {}

    def save(name, mesh, materials=mats):
        if not mesh.parts: return
        mesh.save(out / f"{name}.gltf", materials)
        count[name] = mesh.triangles()
    mesh, water = fountain()
    save("village_fountain", mesh); save("village_fountain_water", water)
    mesh, iron, embers = forge_back()
    save("village_forge", mesh); save("village_forge_iron", iron, metal); save("village_forge_embers", embers, {"ember": {"color": [0.25, 0.05, 0.015], "roughness": 0.9, "emissive": [1.6, 0.34, 0.05]}})
    save("village_billet", billet(), {"hot": {"color": [0.4, 0.1, 0.03], "roughness": 0.6, "emissive": [5.0, 1.35, 0.22]}})
    save("village_house", neighbour_house())
    mesh, iron = market()
    save("village_market", mesh); save("village_market_iron", iron, metal)
    save("ruins_market", market_ruin())
    mesh, glass = garland()
    save("village_garland", mesh)
    save("village_garland_glass", glass, {n: {"color": c, "roughness": 0.4, "emissive": e} for n, c, e in (("glass", [0.7, 0.5, 0.25], [2.4, 1.2, 0.36]), ("rose", [0.6, 0.16, 0.08], [2.2, 0.5, 0.16]), ("amber", [0.7, 0.4, 0.1], [2.4, 0.9, 0.16]))})
    save("ruins_lanterns", lanterns_left())
    mesh, _, glass = table()
    save("village_table", mesh); save("village_table_glass", glass, {"glass": {"color": [0.8, 0.42, 0.12], "roughness": 0.4, "emissive": [2.2, 0.95, 0.25]}})
    return count
