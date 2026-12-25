"""The house's pieces of the realistic look: its roof of barrel tiles, its chimney, the paved porch with its table, pots and pergola, the garden's canes
and the rope posts. In the frame of the game's elements (metres, y up, the front toward +z)."""
import math
import numpy as np
from gltfio import Mesh
from plants import curve, quad, tube, unit
from props import stone

UP = np.array([0.0, 1.0, 0.0])
TILES = {"tile_0": [1.0, 0.86, 0.74], "tile_1": [1.0, 0.72, 0.56], "tile_2": [0.86, 0.62, 0.5], "tile_3": [1.0, 0.98, 0.84], "tile_4": [0.66, 0.5, 0.42]}
TILE_ODDS = [0.34, 0.27, 0.17, 0.14, 0.08]


def box(mesh, material, centre, size, axes=np.eye(3), tile=1.2, rng=None):
    """A box turned by `axes` (rows: its own x, y, z), the grain (u) along its longest side."""
    c, h, a = np.asarray(centre, float), np.asarray(size, float) / 2, np.asarray(axes, float)
    shift = rng.uniform(0, 1, 2) if rng is not None else np.zeros(2)
    for i in range(3):
        j, k = (i + 1) % 3, (i + 2) % 3
        for s in (-1, 1):
            p, uv = [], []
            for x, y in ((-1, -1), (1, -1), (1, 1), (-1, 1)):
                p.append(c + a[i] * h[i] * s + a[j] * h[j] * x + a[k] * h[k] * y)
                t = np.array([h[j] * x, h[k] * y]) / tile
                uv.append((t if h[j] >= h[k] else t[::-1]) + shift)
            mesh.add(material, p, [a[i] * s] * 4, uv, [0, 1, 2, 0, 2, 3] if s > 0 else [0, 2, 1, 0, 3, 2])


def lathe(mesh, material, at, profile, sides=16, tile=0.8):
    """A turned vessel: the profile's (radius, height) points from its foot, in and down again for the inside."""
    at, pr = np.asarray(at, float), np.asarray(profile, float)
    p, n, uv, idx, run = [], [], [], [], 0.0
    for i, (r, y) in enumerate(pr):
        a, b = pr[max(i - 1, 0)], pr[min(i + 1, len(pr) - 1)]
        d = unit(b - a)
        if i: run += np.linalg.norm(pr[i] - pr[i - 1])
        for k in range(sides + 1):
            t = 2 * math.pi * k / sides
            out = np.array([math.cos(t), 0, math.sin(t)])
            p.append(at + out * r + UP * y); n.append(out * d[1] - UP * d[0]); uv.append((k / sides * round(2 * math.pi * pr[:, 0].max() / tile + 0.5), run / tile))
    for i in range(len(pr) - 1):
        for k in range(sides):
            a, b = i * (sides + 1) + k, (i + 1) * (sides + 1) + k
            idx += [a, b, a + 1, a + 1, b, b + 1]
    mesh.add(material, p, n, uv, idx)


def pole(mesh, a, b, r, seed, wander=0.35, sides=8, material="bark"):
    """A peeled trunk of the wood, a little crooked, with its two cut ends."""
    a, b, rng = np.array(a, float), np.array(b, float), np.random.default_rng(seed)
    pts = [a + (b - a) * t + (rng.normal(0, r * wander, 3) if 0 < t < 1 else 0) for t in np.linspace(0, 1, 6)]
    radii = [r * rng.uniform(0.92, 1.08) * (1 - 0.12 * t) for t in np.linspace(0, 1, 6)]
    tube(mesh, material, pts, radii, sides, 0.7, seed)
    for end, d, rr in ((pts[0], unit(a - b), radii[0]), (pts[-1], unit(b - a), radii[-1])):
        s = unit(np.cross(d, [0.31, 0.12, 0.94]))
        t = np.cross(d, s)
        ring = [end + (s * math.cos(q) + t * math.sin(q)) * rr * 0.97 for q in np.linspace(0, 2 * math.pi, sides, endpoint=False)]
        mesh.add("cut", [end] + ring, [d] * (sides + 1), [(0.5, 0.5)] + [(0.5 + 0.1 * math.cos(q), 0.5 + 0.1 * math.sin(q)) for q in np.linspace(0, 6.28, sides)],
            [i for k in range(sides) for i in (0, 1 + k, 1 + (k + 1) % sides)])


def barrel(mesh, a, b, across, up, r0, r1, rng, sides=5, material=None):
    """One barrel tile from a (its low, wide end) to b: half a tube, open below, with the lip of its low end."""
    material = material or f"tile_{rng.choice(5, p=TILE_ODDS)}"
    a, b, off = np.asarray(a, float), np.asarray(b, float), rng.uniform(0, 1, 2)
    p, n, uv = [], [], []
    for end, r, v in ((a, r0, 0.0), (b, r1, np.linalg.norm(b - a))):
        for k in range(sides + 1):
            q = math.pi * k / sides
            d = across * math.cos(q) + up * math.sin(q)
            p.append(end + d * r); n.append(d); uv.append(off + (r * q, v))
    s = sides + 1
    idx = [i for k in range(sides) for i in (k, k + 1, s + k, k + 1, s + k + 1, s + k)]
    if np.dot(np.cross(p[1] - p[0], p[s] - p[0]), n[0]) < 0: idx = [i for t in range(0, len(idx), 3) for i in (idx[t], idx[t + 2], idx[t + 1])]
    mesh.add(material, p, n, uv, idx)
    # the lip: the thickness seen at the low end
    out = unit(a - b)
    lip = [q for k in range(s) for q in (p[k], a + (p[k] - a) * 0.8)]
    idx = [i for k in range(sides) for i in (2 * k, 2 * k + 1, 2 * k + 2, 2 * k + 1, 2 * k + 3, 2 * k + 2)]
    if np.dot(np.cross(lip[1] - lip[0], lip[2] - lip[0]), out) < 0: idx = [i for t in range(0, len(idx), 3) for i in (idx[t], idx[t + 2], idx[t + 1])]
    mesh.add(material, lip, [out] * len(lip), [off + (0.02 * i, 0) for i in range(len(lip))], idx)


def tiled_roof(width=8.9, middle=-1.5, ridge=4.36, slope=24.0, length=3.98):
    """Two slopes of barrel tiles over boards on round rafters whose ends show under the eaves (inc_house_roof_tiles' place and size)."""
    mesh, rng = Mesh(), np.random.default_rng(91)
    across, pitch, course = np.array([1.0, 0, 0]), 0.232, 0.37
    for side in (-1, 1):
        down = np.array([0, -math.sin(math.radians(slope)), side * math.cos(math.radians(slope))])
        up = np.array([0, math.cos(math.radians(slope)), side * math.sin(math.radians(slope))])
        top = np.array([middle, ridge, 0.0])
        box(mesh, "wood", top + down * length * 0.49 - up * 0.03, (width - 0.12, 0.05, length * 0.97), (across, up, down), 1.6, rng)
        for i in range(12):
            x = (i / 11 - 0.5) * (width - 0.55)
            pole(mesh, top + across * x + down * 0.25 - up * 0.13, top + across * (x + rng.normal(0, 0.015)) + down * (length + rng.uniform(0.02, 0.12)) - up * 0.14, 0.07, 300 + i, 0.15)
        for i in range(int(width / pitch) + 1):
            x = i * pitch - width / 2 + 0.03
            for k in range(int(length / course) + 1):
                low = length + 0.06 - k * course + rng.normal(0, 0.012)
                high = max(low - 0.46, 0.0)
                if low < 0.12: continue
                lift = 0.012 * (k % 2) + rng.normal(0, 0.004)
                yaw = rng.normal(0, 0.008)
                # the pan (hollow up: seen between the covers) and the cover over the joint
                base = top + across * (x + pitch / 2)
                barrel(mesh, base + down * (low - 0.05) + up * 0.108, base + down * high + up * 0.113, across, -up, 0.098, 0.105, rng, 3)
                base = top + across * (x + yaw)
                barrel(mesh, base + down * low + up * (0.052 + lift), base + across * yaw + down * high + up * (0.034 + lift), across, up, 0.093, 0.076, rng, 5)
    for i in range(int(width / 0.36) + 1):
        x = middle - width / 2 - 0.02 + i * 0.36
        z, y = rng.normal(0, 0.012), ridge + 0.045 + rng.normal(0, 0.008)
        barrel(mesh, (x, y + 0.02, z), (x + 0.44, y, z), np.array([0, 0, 1.0]), UP, 0.155, 0.13, rng, 7)
    return mesh


def chimney_top():
    """A cap of rough stones, four little piers of brick and two tiles leant together over the smoke (the stack itself is a box of whitewash)."""
    mesh, rng, c = Mesh(), np.random.default_rng(92), np.array([-4.7, 0, -1.0])
    for k in range(4):
        for i in range(3):
            a = [(-0.29 + 0.29 * i, -0.4), (0.4, -0.29 + 0.29 * i), (0.29 - 0.29 * i, 0.4), (-0.4, 0.29 - 0.29 * i)][k]
            stone(mesh, c + [a[0], 4.98 + rng.normal(0, 0.012), a[1]], np.array([0.17, 0.06, 0.12] if k % 2 == 0 else [0.12, 0.06, 0.17]), rng)
    for x in (-0.24, 0.24):
        for z in (-0.24, 0.24): box(mesh, "tile_2", c + [x, 5.16, z], (0.13, 0.28, 0.13), rng=rng)
    for s in (-1, 1):
        d = unit(np.array([0, 0.52, -s]))
        for i in range(3):
            x = -0.27 + 0.27 * i
            foot = c + [x, 5.31, 0.4 * s]
            barrel(mesh, foot, foot + d * 0.44, np.array([1.0, 0, 0]), unit(np.cross(d, [1.0, 0, 0])) * -s if np.cross(d, [1.0, 0, 0])[1] * -s > 0 else unit(np.cross(d, [1.0, 0, 0])) * s, 0.14, 0.12, rng, 5)
    barrel(mesh, c + [-0.46, 5.5, 0], c + [0.46, 5.5, 0], np.array([0, 0, 1.0]), UP, 0.12, 0.12, rng, 6)
    return mesh


def upper_floor():
    """The first floor of the house (inc_house_upper's place: 8.0 x 6.5 over the walls of 2.8 m, under the roof 2.3 m higher): thick whitewashed walls with
    their gables up to the boards of the roof, windows with their shutters open, and the balcony on its brackets with a rail of turned bars."""
    mesh, rng = Mesh(), np.random.default_rng(97)
    x0, x1, zz, low, thick = -5.5, 2.5, 3.25, 2.79, 0.4
    slope = math.tan(math.radians(24.0))
    eave, crest = 6.6 - slope * zz, 6.6

    def panel(axis, a, b, y0, y1, z0, z1):   # a block of wall: a..b along the wall, z0..z1 through it
        c, s = [(a + b) / 2, (y0 + y1) / 2, (z0 + z1) / 2], [b - a, y1 - y0, z1 - z0]
        if axis == 2: c, s = [c[2], c[1], c[0]], [s[2], s[1], s[0]]
        for i in range(3):
            j, k = (i + 1) % 3, (i + 2) % 3
            for sign in (-1, 1):
                n = np.zeros(3); n[i] = sign
                p = []
                for u, v in ((-1, -1), (1, -1), (1, 1), (-1, 1)):
                    q = np.array(c, float); q[i] += sign * s[i] / 2; q[j] += u * s[j] / 2; q[k] += v * s[k] / 2
                    p.append(q)
                flat = [m for m in (0, 2) if m != i] if i != 1 else [0, 2]
                uv = [(q[flat[0]] * 0.45, (q[1] if i != 1 else q[flat[1]]) * 0.45) for q in p]
                mesh.add("lime_wall", p, [n] * 4, uv, [0, 1, 2, 0, 2, 3] if sign > 0 else [0, 2, 1, 0, 3, 2])

    def wall(axis, a, b, z0, z1, holes):   # from a to b, round its openings (from, to, foot, head)
        at = a
        for h0, h1, y0, y1 in sorted(holes):
            panel(axis, at, h0, low, eave, z0, z1)
            if y0 > low + 0.01: panel(axis, h0, h1, low, y0, z0, z1)
            panel(axis, h0, h1, y1, eave, z0, z1)
            at = h1
        panel(axis, at, b, low, eave, z0, z1)
    door, windows = (-1.15, -0.15, 2.92, 4.86), [(-4.3, -3.5, 3.55, 4.65), (0.9, 1.7, 3.55, 4.65)]
    wall(0, x0, x1, zz - thick, zz, [door] + windows)
    wall(0, x0, x1, -zz, -zz + thick, [(-1.9, -1.1, 3.55, 4.65)])
    wall(2, -zz + thick, zz - thick, x0, x0 + thick, [])
    wall(2, -zz + thick, zz - thick, x1 - thick, x1, [(-0.4, 0.4, 4.25, 5.15)])
    for a, b in ((x0, x0 + thick), (x1 - thick, x1)):   # the gables
        for x, s in ((a, -1), (b, 1)):
            p = [(x, eave, -zz), (x, eave, zz), (x, crest, 0)]
            mesh.add("lime_wall", p, [(s, 0, 0)] * 3, [(q[2] * 0.45, q[1] * 0.45) for q in p], [0, 2, 1] if s > 0 else [0, 1, 2])

    def opening(face, out, a, b, y0, y1, leaves):
        """What fills an opening of the wall whose face passes by `face`, looking `out`: its frame and glass, its sill, and its shutters open on the wall."""
        out, side = np.asarray(out, float), np.array([abs(out[2]), 0, abs(out[0])], float)
        axes = (side, UP, np.cross(side, UP))
        def put(material, u, y, d, w, h, t, turn=axes): box(mesh, material, np.asarray(face, float) + side * u + UP * y + out * d, (w, h, t), turn, 1.0, rng)
        w, h, m = b - a, y1 - y0, (a + b) / 2
        put("glass", m, (y0 + y1) / 2, -0.17, w, h, 0.02)
        for u in (a + 0.035, m, b - 0.035): put("shutter", u, (y0 + y1) / 2, -0.15, 0.07, h, 0.06)
        for y in (y0 + 0.035, (y0 + y1) / 2, y1 - 0.035): put("shutter", m, y, -0.15, w, 0.06, 0.055)
        put("stone_warm", m, y1 + 0.078, -0.02, w + 0.42, 0.18, 0.1)
        if leaves:
            put("stone_warm", m, y0 - 0.045, 0.02, w + 0.24, 0.09, 0.2)
            for s in (-1, 1):
                u = m + s * (w / 2 + w / 4 + 0.03)
                for k in range(4): put("shutter", u + (k - 1.5) * w / 8, (y0 + y1) / 2, 0.035, w / 8 - 0.006, h - 0.02 + rng.normal(0, 0.004), 0.028)
                for y in (y0 + 0.17, y1 - 0.17): put("shutter", u, y, 0.06, w / 2 - 0.03, 0.075, 0.025)
        else:
            for s in (-1, 1):
                for k in range(3): put("stone_warm", m + s * (w / 2 + 0.098 + 0.03 * (k % 2)), y0 + (k + 0.5) * h / 3, -0.02, 0.22 + 0.06 * (k % 2), h / 3 - 0.012, 0.09)
                for y0b, y1b in ((y0 + 0.07, y0 + 0.72),):
                    for k in range(3): put("shutter", m + s * (0.09 + 0.14 * k), (y0b + y1b) / 2, -0.135, 0.134, y1b - y0b, 0.045)
    opening((0, 0, zz), (0, 0, 1), *door, False)
    for q in windows: opening((0, 0, zz), (0, 0, 1), *q, True)
    opening((0, 0, -zz), (0, 0, -1), -1.9, -1.1, 3.55, 4.65, True)
    opening((x1, 0, 0), (1, 0, 0), -0.4, 0.4, 4.25, 5.15, True)   # (over the point of the old gable)
    # its floor, the ceiling of the rooms under it: boards on beams
    for k in range(29): box(mesh, "wood", (-5.0 + 0.25 * k, 2.86, 0), (0.244, 0.04, 5.7), rng=rng)
    for k in range(8): box(mesh, "beam", (-4.55 + 0.87 * k, 2.765, 0), (0.13, 0.15, 5.7), rng=rng)
    # the balcony
    a, b, front, deck = -2.15, 0.85, zz + 1.05, 2.86
    for k in range(8): box(mesh, "wood", ((a + b) / 2, deck, zz + 0.07 + 0.133 * k), (b - a + rng.normal(0, 0.01), 0.045, 0.127), rng=rng)
    for x in (a + 0.12, (a + b) / 2, b - 0.12):
        box(mesh, "beam", (x, deck - 0.085, zz + 0.5), (0.11, 0.12, 1.1), rng=rng)
        d = unit(np.array([0, 0.5, 0.7]))
        box(mesh, "beam", (x, deck - 0.4, zz + 0.33), (0.08, 0.08, 0.86), (np.array([1.0, 0, 0]), np.cross(d, [1.0, 0, 0]), d), rng=rng)
    def rail(p, q):
        p, q = np.asarray(p, float), np.asarray(q, float)
        d, n = unit(q - p), max(int(np.linalg.norm(q - p) / 0.15), 2)
        axes = (d, UP, np.cross(d, UP))
        box(mesh, "beam", (p + q) / 2 + UP * 0.93, (np.linalg.norm(q - p) + 0.08, 0.06, 0.09), axes, rng=rng)
        box(mesh, "beam", (p + q) / 2 + UP * 0.12, (np.linalg.norm(q - p), 0.05, 0.06), axes, rng=rng)
        for k in range(1, n): lathe(mesh, "wood", p + (q - p) * k / n + UP * 0.14, [(0.018, 0), (0.018, 0.1), (0.028, 0.2), (0.016, 0.34), (0.026, 0.52), (0.018, 0.66), (0.018, 0.77)], 8, 0.4)
    rail((a + 0.05, deck, front - 0.06), (b - 0.05, deck, front - 0.06))
    for x in (a + 0.05, b - 0.05):
        rail((x, deck, zz), (x, deck, front - 0.06))
        box(mesh, "beam", (x, deck + 0.48, front - 0.06), (0.09, 1.02, 0.09), rng=rng)
    return mesh


def paving(width=9.4, depth=4.6, seed=93):
    """A floor of flat stones of uneven size, their tops level enough to walk; the edge toward the yard is ragged."""
    mesh, rng = Mesh(), np.random.default_rng(seed)
    z = -depth / 2
    while z < depth / 2:
        d = rng.uniform(0.34, 0.62)
        x = -width / 2 + rng.uniform(-0.2, 0.1)
        while x < width / 2:
            w = rng.uniform(0.36, 0.85)
            edge = z + d > depth / 2 - 0.2
            if not (edge and rng.uniform() < 0.25):
                stone(mesh, np.array([x + w / 2, 0.0 + rng.normal(0, 0.006), z + d / 2 + rng.normal(0, 0.03)]), np.array([w / 2 * 1.03, 0.055, d / 2 * 1.04]), rng, rng.normal(0, 0.05), 2, 2.2)
            x += w
        z += d * 0.98
    return mesh


BOWL = [(0.0, 0.0), (0.05, 0.0), (0.10, 0.045), (0.125, 0.085), (0.115, 0.085), (0.08, 0.04), (0.0, 0.025)]
JUG = [(0.0, 0.0), (0.065, 0.0), (0.105, 0.07), (0.11, 0.13), (0.07, 0.21), (0.05, 0.25), (0.065, 0.29), (0.052, 0.29), (0.04, 0.24), (0.0, 0.2)]
AMPHORA = [(0.0, 0.0), (0.13, 0.0), (0.22, 0.14), (0.27, 0.32), (0.25, 0.48), (0.15, 0.6), (0.105, 0.67), (0.15, 0.73), (0.125, 0.735), (0.08, 0.67), (0.0, 0.6)]
PLANTER = [(0.0, 0.0), (0.17, 0.0), (0.2, 0.12), (0.255, 0.36), (0.26, 0.4), (0.3, 0.41), (0.3, 0.47), (0.255, 0.47), (0.24, 0.41), (0.0, 0.4)]
ROUND = [(0.0, 0.0), (0.1, 0.0), (0.19, 0.08), (0.22, 0.17), (0.18, 0.27), (0.1, 0.31), (0.12, 0.345), (0.1, 0.345), (0.07, 0.3), (0.0, 0.26)]


def scaled(profile, k): return [(r * k, y * k) for r, y in profile]


def table():
    """A long table of old boards with two benches, a jug, bowls and a loaf on it."""
    mesh, rng = Mesh(), np.random.default_rng(94)
    for i in range(5): box(mesh, "wood", (rng.normal(0, 0.02), 0.755 + rng.normal(0, 0.003), (i - 2) * 0.172), (2.45, 0.05, 0.165), rng=rng)
    for x in (-0.98, 0.98):
        for z in (-0.32, 0.32): box(mesh, "wood", (x, 0.365, z), (0.1, 0.73, 0.1), rng=rng)
        box(mesh, "wood", (x, 0.68, 0), (0.07, 0.1, 0.74), rng=rng)
    box(mesh, "wood", (0, 0.24, 0), (1.96, 0.09, 0.06), rng=rng)
    for z in (-0.78, 0.78):
        box(mesh, "wood", (0, 0.43, z), (2.2, 0.055, 0.28), rng=rng)
        for x in (-0.8, 0.8): box(mesh, "wood", (x, 0.2, z), (0.07, 0.41, 0.22), rng=rng)
    top = 0.78
    lathe(mesh, "clay", (-0.45, top, 0.05), JUG)
    for x, z, k in ((0.15, 0.12, 1.3), (0.62, -0.12, 1.0), (-0.85, -0.14, 0.9), (0.9, 0.18, 0.85)): lathe(mesh, "clay_dark" if k < 1 else "clay", (x, top, z), scaled(BOWL, k), 14)
    for _ in range(7): lathe(mesh, "fruit", (0.15 + rng.normal(0, 0.045), top + 0.05 + rng.uniform(0, 0.03), 0.12 + rng.normal(0, 0.045)), [(0, -0.035), (0.026, -0.022), (0.036, 0), (0.026, 0.022), (0, 0.035)], 8)
    lathe(mesh, "bread", (-0.12, top, -0.2), [(0.0, 0.0), (0.13, 0.0), (0.15, 0.035), (0.11, 0.08), (0.0, 0.1)], 12)
    return mesh


def pots():
    """The three groups of pots, each with the leaves of what grows in it (a mesh for the cutout material): a big planter with a round one, an
    amphora with two small ones, and a planter alone."""
    out = []
    for g, group in enumerate(([(PLANTER, 1.15, 0, 0, True), (PLANTER, 0.95, 0.72, 0.1, True), (ROUND, 1.0, 0.3, 0.58, False), (ROUND, 0.75, 0.68, 0.62, False)],
            [(AMPHORA, 1.0, 0, 0, False), (ROUND, 0.9, 0.5, 0.18, False), (PLANTER, 0.6, 0.15, 0.5, True)], [(PLANTER, 0.8, 0, 0, True), (JUG, 1.5, 0.42, 0.1, False)])):
        mesh, leaves, rng = Mesh(), Mesh(), np.random.default_rng(95 + g)
        for i, (profile, k, x, z, planted) in enumerate(group):
            lathe(mesh, ("clay", "clay_dark", "clay_pale")[(i + g) % 3], (x, 0, z), scaled(profile, k), 20)
            if not planted: continue
            c = np.array([x, 0.42 * k, z])
            for j in range(16):
                a = 2.39996 * j + rng.normal(0, 0.2)
                d = np.array([math.cos(a), 0, math.sin(a)])
                up = unit(UP + d * rng.uniform(0.1, 0.95))
                s = 0.62 * k * rng.uniform(0.75, 1.15)
                quad(leaves, "leaves", c + d * 0.08 * k, up, unit(np.cross(up, d) + d * rng.normal(0, 0.4)), s, s, lambda q: unit(q - c + UP * 0.25))
        out.append((mesh, leaves))
    return out


def pergola(width=8.6, depth=2.9, height=2.36):
    """Rough posts in front, a beam along the wall and one along the posts, crooked poles across and a vine thick over its west end; herbs, strings of
    onions and baskets hang from the beam by the wall. Its middle at the origin, the wall toward -z. Returns the wood, the vine and what hangs."""
    wood, vine, hung, rng = Mesh(), Mesh(), Mesh(), np.random.default_rng(71)
    front, back = depth / 2, -depth / 2
    for i, x in enumerate((-0.46, -0.13, 0.24, 0.47)):
        x *= width
        pole(wood, (x, -0.3, front - 0.1), (x + rng.normal(0, 0.04), height, front - 0.1), 0.105, 400 + i, 0.25, 10)
        for s in ((1,) if i == 0 else (-1,) if i == 3 else (-1, 1)): pole(wood, (x, height - 0.55, front - 0.1), (x + 0.5 * s, height - 0.02, front - 0.1), 0.045, 410 + 2 * i + s)
    pole(wood, (-width / 2 - 0.25, height + 0.04, front - 0.1), (width / 2 + 0.3, height + 0.06, front - 0.1), 0.095, 430, 0.3, 10)
    pole(wood, (-width / 2, height + 0.12, back + 0.12), (width / 2, height + 0.12, back + 0.12), 0.075, 431, 0.25, 10)
    for i in range(17):
        x = width * (i / 16 - 0.5) + rng.normal(0, 0.05)
        pole(wood, (x, height + 0.2, back + 0.02), (x + rng.normal(0, 0.08), height + 0.17, front + rng.uniform(0.1, 0.45)), rng.uniform(0.032, 0.055), 440 + i, 0.6, 7)
    # the vine: its trunk up the west post, its leaves thinning toward the door
    tube(wood, "bark", curve((-0.46 * width - 0.17, -0.1, front + 0.02), (-0.47 * width, height + 0.2, front - 0.3), (0.2, 1, 0.1), rng, 8, 0.12), [0.05 - 0.004 * i for i in range(9)], 7, 0.5, 7)
    for _ in range(150):
        t = rng.uniform() ** 1.9
        at = np.array([(-0.54 + 1.0 * t) * width, height + rng.uniform(0.12, 0.36), rng.uniform(back + 0.5, front + 0.45)])
        hang = rng.uniform() < 0.4
        if hang: at[2] = front + rng.uniform(-0.2, 0.4)
        up = unit(np.array([rng.normal(0, 0.5), -1.2 if hang else 0.35, rng.normal(0, 0.6)]))
        s = rng.uniform(0.4, 0.68)
        quad(vine, "leaves", at, up, unit(np.cross(up, rng.normal(0, 1, 3))), s, s, lambda q: unit(np.array([rng.normal(0, 0.25), 1.0, rng.normal(0, 0.25)])))
    # what hangs (clear of the doorway, x 0.1 .. 1.9 from the middle)
    for i, x in enumerate((-3.9, -3.35, -2.75, -2.2, -1.65, -1.1, -0.55, 2.3, 2.85, 3.4)):
        at, drop = np.array([x, height + 0.05, back + 0.14]), rng.uniform(0.18, 0.34)
        pole(wood, at, at - UP * drop, 0.006, 470 + i, 0.2, 4)
        foot = at - UP * drop
        if i % 4 == 2:   # a basket
            lathe(wood, "wicker", foot - UP * 0.24, [(0, 0), (0.11, 0.0), (0.15, 0.09), (0.155, 0.17), (0.14, 0.17), (0.12, 0.05), (0, 0.03)], 14, 0.25)
            for s in (-1, 1): pole(wood, foot, foot + [0.145 * s, -0.08, 0], 0.007, 490 + i + s, 0.3, 4, "wicker")
        elif i % 4 == 0:   # a string of onions
            for k in range(9):
                a = 2.4 * k
                r = 0.034
                lathe(wood, "onion", foot + [0.045 * math.cos(a), -0.05 - 0.05 * k, 0.045 * math.sin(a)], [(0, -r), (r * 0.8, -r * 0.6), (r * 1.1, 0), (r * 0.7, r * 0.7), (0, r * 1.4)], 7)
        else:   # a bunch of herbs, head down
            for k in range(7):
                a = 2.4 * k
                d = np.array([math.cos(a), 0, math.sin(a)])
                up = unit(-UP + d * rng.uniform(0.02, 0.22))
                quad(hung, "leaves", foot, up, unit(np.cross(up, d)), 0.3, 0.44, lambda q, d=d: unit(d + UP * 0.3))
    return wood, vine, hung


def canes():
    """Two rows of canes tied at the top with climbing plants on them (tomatoes, beans): 2.4 m along x."""
    wood, leaves, rng = Mesh(), Mesh(), np.random.default_rng(97)
    for i in range(6):
        x = -1.2 + 0.48 * i
        for s in (-1, 1): pole(wood, (x, -0.15, 0.32 * s), (x + rng.normal(0, 0.03), 1.55 + rng.uniform(0, 0.25), -0.05 * s), 0.014, 500 + 2 * i + s, 0.8, 5, "cane")
        for s in (-1, 1):
            for k in range(7):
                y = 0.05 + 0.17 * k + rng.uniform(0, 0.08)
                at = np.array([x + rng.normal(0, 0.05), y, 0.32 * s * (1 - y / 1.7)])
                d = unit(np.array([rng.normal(0, 1), 0, s + rng.normal(0, 0.6)]))
                up = unit(d + UP * rng.uniform(0.2, 0.9))
                w = rng.uniform(0.34, 0.5) * (1.1 - 0.3 * y)
                quad(leaves, "leaves", at, up, unit(np.cross(up, d) + rng.normal(0, 0.3, 3)), w, w, lambda q, d=d: unit(d + UP * 0.6))
    pole(wood, (-1.35, 1.5, 0), (1.35, 1.53, 0), 0.014, 520, 0.8, 5, "cane")
    return wood, leaves


def rope_posts(length=2.5, count=2, seed=98):
    """Thick posts with a slack rope from head to head, along x."""
    mesh, rng = Mesh(), np.random.default_rng(seed)
    heads = []
    for i in range(count):
        x = (i / (count - 1) - 0.5) * length * (count - 1)
        top = 0.95 + rng.uniform(-0.05, 0.08)
        pole(mesh, (x, -0.5, 0), (x + rng.normal(0, 0.04), top, rng.normal(0, 0.04)), 0.105, 530 + i + seed, 0.12, 12)
        heads.append(np.array([x, top - 0.2, 0]))
        ring = [heads[-1] + [0.122 * math.cos(a), 0.012 * k, 0.122 * math.sin(a)] for k in range(3) for a in np.linspace(0, 2 * math.pi, 13)[:-1]]
        tube(mesh, "rope", ring, [0.016] * len(ring), 5, 0.2, 3)
    for a, b in zip(heads, heads[1:]):
        pts = [a + (b - a) * t - UP * 0.26 * 4 * t * (1 - t) for t in np.linspace(0.04, 0.96, 13)]
        tube(mesh, "rope", pts, [0.017] * 13, 6, 0.2, 5)
    return mesh


def masonry(mesh, a, b, height, rng, thick=0.5):
    """A wall of rough blocks from a to b (x, z), two faces of courses bonded by chance; `height`(0..1 along it) breaks its top off."""
    a, b = np.asarray(a, float), np.asarray(b, float)
    length, yaw = np.linalg.norm(b - a), math.atan2(-(b - a)[1], (b - a)[0])
    along, across, y = (b - a) / length, np.array([-(b - a)[1], (b - a)[0]]) / length, -0.15
    top = max(height(t) for t in np.linspace(0, 1, 40))
    while y < top:
        h = rng.uniform(0.17, 0.27)
        for face in (-1, 1):
            x = rng.uniform(-0.12, 0.0)
            while x < length:
                w = min(rng.uniform(0.24, 0.56), max(length - x + 0.03, 0.12))
                t = min(max((x + w / 2) / length, 0), 1)
                if y + h * 0.6 < height(t):
                    q = a + along * (x + w / 2) + across * face * thick * 0.25
                    stone(mesh, np.array([q[0], y + h / 2, q[1]]), np.array([w / 2 * 1.03, h / 2 * 1.07, thick * 0.27]), rng, yaw, 2)
                x += w
        y += h * 0.95


def ruin():
    """The house as the player finds it: the broken walls of inc_house_ruin in rough blocks with scraps of old whitewash, a heap of its fallen stones
    and tiles, and the ridge beam on the floor. The walls keep the places and the heights of the element's colliders."""
    mesh, rng = Mesh(), np.random.default_rng(90)

    def broken(base, *peaks):
        def height(t): return base + sum(h * max(0.0, 1 - abs(t - at) / reach) for at, reach, h in peaks) + 0.10 * math.sin(23 * t + base) + 0.06 * math.sin(51 * t)
        return height

    def gable(t): return 2.75 - 0.5 * abs(t - 0.24) / 0.2 if 0.02 < t < 0.47 else 1.6 + 0.12 * math.sin(19 * t)
    masonry(mesh, (-5.5, -3.0), (2.5, -3.0), gable, rng)
    masonry(mesh, (-5.25, -2.75), (-5.25, 3.25), broken(1.75, (0.0, 0.4, 0.55), (1.0, 0.25, 0.2)), rng)
    masonry(mesh, (2.25, -2.75), (2.25, 1.05), broken(0.5, (0.0, 0.5, 0.75)), rng)
    masonry(mesh, (-5.0, 3.0), (-1.9, 3.0), broken(1.15, (0.0, 0.45, 0.6)), rng)
    masonry(mesh, (0.6, 3.0), (2.2, 3.0), broken(0.55, (1.0, 0.6, 0.15)), rng)
    # the plaster that still holds, inside and out
    for x, y, z, w, h, face in ((-3.6, 1.25, -2.735, 1.5, 0.8, 1), (-1.9, 0.75, -2.735, 0.9, 0.6, 1), (-4.2, 0.72, 3.268, 0.9, 0.6, 1)):
        ring = [np.array([x + w * 0.5 * math.cos(q) * k, y + h * 0.5 * math.sin(q) * k, z]) for q in np.linspace(0, 2 * math.pi, 22)[:-1] for k in (rng.uniform(0.72, 1.12),)]
        mesh.add("lime", [np.array([x, y, z])] + ring, [[0, 0, face]] * 22, [(0, 0)] + [((p[0] - x) / 2, (y - p[1]) / 2) for p in ring], [i for k in range(21) for i in (0, 1 + k, 1 + (k + 1) % 21)])
    # the heap: the stones of the corner that fell, its tiles over them
    for i in range(95):
        a, r = rng.uniform(0, 6.28), 1.55 * math.sqrt(rng.uniform())
        k = rng.uniform(0.09, 0.2)
        lie = max(0.0, 0.5 * (1 - r / 1.5)) * rng.uniform(0.2, 1)
        stone(mesh, np.array([2.4 + r * math.cos(a), lie + k * 0.3, 1.7 + r * math.sin(a)]), np.array([k * 1.3, k * 0.75, k]), rng, a, 2)
    for i in range(26):
        a, r = rng.uniform(0, 6.28), 2.1 * math.sqrt(rng.uniform())
        at = np.array([1.9 + r * math.cos(a), 0.05 + max(0.0, 0.62 * (1 - r / 1.6)), 1.6 + r * math.sin(a)])
        d = unit(np.array([math.cos(a * 3), rng.uniform(-0.25, 0.25), math.sin(a * 3)]))
        side = unit(np.cross(UP, d))
        barrel(mesh, at, at + d * rng.uniform(0.2, 0.42), side, unit(np.cross(d, side)), 0.093, 0.078, rng, 5)
    pole(mesh, (-2.5, 0.14, 1.7), (1.4, 0.32, -0.5), 0.12, 600, 0.12, 12)
    pole(mesh, (-3.2, 0.09, -0.6), (-1.0, 0.1, -1.7), 0.07, 601, 0.2, 9)
    for i in range(4): box(mesh, "wood", (-0.4 + 0.5 * i, 0.03 + 0.02 * i, 2.1 - 0.35 * i), (1.3, 0.03, 0.16), np.array([[math.cos(i * 1.3), 0, -math.sin(i * 1.3)], [0, 1, 0], [math.sin(i * 1.3), 0, math.cos(i * 1.3)]]), rng=rng)
    return mesh


def boat_floor():
    """The boat's floor of boards, over the water that the sea's plane lets into its hull."""
    mesh, rng = Mesh(), np.random.default_rng(99)
    for i in range(6):
        x = (i - 2.5) * 0.145
        bow = 1.72 - 2.6 * abs(x) ** 1.4   # (the hull narrows to its bow)
        box(mesh, "wood", (x, 0.26 + rng.normal(0, 0.003), (bow - 1.5) / 2), (0.14, 0.03, bow + 1.5), rng=rng)
    return mesh


def build(out, tex):
    def maps(name, color=(1, 1, 1)): return {**{k: f"{tex}/{name}_{k}.jpg" for k in ("albedo", "normal", "arm")}, "color": list(color)}

    def card(name): return {"leaves": {"albedo": f"{tex}/card_{name}.png", "cutout": True}}
    mats = {"wood": maps("wood"), "beam": maps("wood", (0.62, 0.5, 0.4)), "shutter": maps("paint"), "glass": {"color": [0.05, 0.07, 0.08], "roughness": 0.12}, "lime_wall": maps("plaster", (1.0, 0.93, 0.82)), "lime": maps("plaster", (0.95, 0.88, 0.78)), "bark": maps("bark", (1.0, 0.92, 0.8)), "cut": maps("clay", (1.0, 1.15, 1.2)), "stone": maps("stone"), "stone_grey": maps("stone", (0.74, 0.74, 0.74)),
        "stone_warm": maps("stone", (0.92, 0.8, 0.64)), "clay": maps("clay", (1.0, 0.8, 0.66)), "clay_dark": maps("clay", (0.74, 0.52, 0.42)), "clay_pale": maps("clay", (1.0, 1.0, 0.9)),
        "wicker": maps("wood", (0.95, 0.72, 0.42)), "rope": maps("wood", (1.0, 0.86, 0.62)), "cane": maps("wood", (1.0, 0.82, 0.5)), "onion": maps("clay", (0.9, 0.62, 0.36)),
        "fruit": maps("clay", (1.0, 0.7, 0.16)), "bread": maps("clay", (0.9, 0.72, 0.42)), **{k: maps("clay", v) for k, v in TILES.items()}}
    count = {}

    def save(name, mesh, materials=mats):
        mesh.save(out / f"{name}.gltf", materials)
        count[name] = mesh.triangles()
    save("roof_tiles", tiled_roof())
    save("house_upper", upper_floor())
    save("ruin", ruin())
    save("chimney_top", chimney_top())
    save("paving", paving())
    save("table", table())
    for i, (mesh, leaves) in enumerate(pots()):
        save(f"pots_{i}", mesh)
        save(f"pots_{i}_leaves", leaves, card(("mastic", "olive", "crop")[i]))
    wood, vine, hung = pergola()
    save("pergola_wood", wood)
    save("pergola_leaves", vine, card("crop"))
    save("pergola_herbs", hung, card("lavender"))
    wood, leaves = canes()
    save("canes_wood", wood)
    save("canes_leaves", leaves, card("crop"))
    save("rope_posts", rope_posts())
    save("boat_floor", boat_floor())
    return count
