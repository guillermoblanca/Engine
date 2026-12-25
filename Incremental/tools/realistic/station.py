"""The automatons' station: its roof of old tiles on trunks with the chargers under it (inc_bot_station's floor, stands, posts and chargers keep their
places: hands.json helpers, colliders.json), the workshop beside it, the water wheel, the cart of logs, and the automatons of the four trades in brass,
on their feet and sitting on their stands. Metres, y up, the front toward +z."""
import math
import numpy as np
from gltfio import Mesh
from house import UP, barrel, box, lathe, masonry, paving, pole
from mine import ball, cask, crate, limb, noise, sheet, timber, tool, turned
from plants import quad, tube, unit
from props import stone

BACK, FRONT = (-2.5, 3.5), (2.55, 2.5)   # the roof's two edges: z and height
WEST, EAST = -4.95, 7.45                 # and its ends
TRADES = {"porter": (0.2, 0.5, 1.0), "mason": (0.95, 0.92, 0.84), "sawyer": (0.85, 0.16, 0.6), "feller": (0.26, 0.7, 0.2), "lamplighter": (1.0, 0.56, 0.06), "potter": (0.62, 0.15, 0.05), "gardener": (0.02, 0.42, 0.36)}
PIVOT = np.array([-0.27, 0.68, 0.0])     # where elements.json hangs an automaton's right arm


def roof_at(z, under=0.0): return BACK[1] + (z - BACK[0]) * (FRONT[1] - BACK[1]) / (FRONT[0] - BACK[0]) - under


def joined(mesh, source, at=(0, 0, 0), yaw=0.0, k=1.0):
    """The parts of `source` into `mesh`, turned and moved."""
    c, s = math.cos(yaw), math.sin(yaw)
    r = np.array([[c, 0, -s], [0, 1, 0], [s, 0, c]])
    for name, (p, n, uv, idx, _) in source.parts.items(): mesh.add(name, np.concatenate(p) * k @ r + at, np.concatenate(n) @ r, np.concatenate(uv), np.concatenate(idx))


def renamed(mesh, prefix):
    mesh.parts = {prefix + name: part for name, part in mesh.parts.items()}
    return mesh


def braid(mesh, pts, r=0.022, material="cord"):
    """A twisted cable along the points: two strands round each other."""
    pts = np.asarray(pts, float)
    run = np.concatenate([[0], np.cumsum(np.linalg.norm(np.diff(pts, axis=0), axis=1))])
    n = max(int(run[-1] / 0.035), 6)
    s = np.linspace(0, run[-1], n)
    at = np.stack([np.interp(s, run, pts[:, k]) for k in range(3)], 1)
    d = np.gradient(at, axis=0)
    d /= np.maximum(np.linalg.norm(d, axis=1, keepdims=True), 1e-9)
    a = np.cross(d, [0.31, 0.12, 0.94])
    a /= np.linalg.norm(a, axis=1, keepdims=True)
    b = np.cross(d, a)
    for k in (0, math.pi):
        w = (s * 6.28 / 0.16 + k)[:, None]
        tube(mesh, material, at + (a * np.cos(w) + b * np.sin(w)) * r * 0.55, [r * 0.62] * n, 5, 0.2, 2)


def hang(a, b, sag, n=14):
    """A slack line from a to b."""
    a, b = np.asarray(a, float), np.asarray(b, float)
    return [a + (b - a) * t - UP * sag * 4 * t * (1 - t) for t in np.linspace(0, 1, n)]


def coil(mesh, at, r, turns, facing="z", material="cord"):
    """A cable coiled: hung (facing z) or lying (facing y)."""
    at = np.asarray(at, float)
    pts = []
    for a in np.linspace(0, 6.28 * turns, 20 * turns):
        q = r * (1 + 0.05 * math.sin(a * 0.7))
        pts.append(at + ([q * math.cos(a), 1.35 * q * math.sin(a), 0.012 * a] if facing == "z" else [q * math.cos(a), 0.02 + 0.006 * a, q * math.sin(a)]))
    tube(mesh, material, pts, [0.018] * len(pts), 6, 0.2, 2)


def ivy(leaves, at, out, size, rng, droop=0.0):
    out = unit(np.asarray(out, float) + rng.normal(0, 0.3, 3))
    right = unit(np.cross(UP + rng.normal(0, 0.35, 3), out))
    up = unit(np.cross(out, right) * (-1 if rng.uniform() < droop else 1) + out * rng.uniform(0, 0.4))
    quad(leaves, "leaves", np.asarray(at, float) - up * size * 0.5, up, right, size, size, lambda q: unit(out + UP * 0.3 + rng.normal(0, 0.2, 3)))


def lit(brass, glass, at, r=0.05, h=0.17, body="copper", light="glass"):
    """A lamp or a charge in its jar: a turned foot, the jar, a cap with its knob."""
    at = np.asarray(at, float)
    lathe(brass, body, at, [(0, 0), (r * 1.2, 0), (r * 1.25, 0.012), (r * 1.05, 0.03), (0, 0.032)], 14)
    lathe(glass, light, at + UP * 0.03, [(r * 0.9, 0), (r * 0.98, 0.015), (r * 0.98, h - 0.015), (r * 0.85, h)], 14)
    lathe(brass, body, at + UP * (0.03 + h), [(r * 0.8, -0.004), (r * 1.15, 0.0), (r * 1.15, 0.018), (r * 0.75, 0.045), (r * 0.25, 0.06), (r * 0.28, 0.08), (0, 0.09)], 14)
    for a in (0.5, 2.6, 4.7): tube(brass, body, [at + [r * 1.06 * math.cos(a), 0.025, r * 1.06 * math.sin(a)], at + [r * 1.06 * math.cos(a), 0.035 + h, r * 1.06 * math.sin(a)]], [0.0045] * 2, 4, 0.3, 1)


def charger(mesh, brass, glass, x, z, foot, rng):
    """A charger: a post of dark wood shod and banded in brass, two dials, a valve, a crank, the lamp on its head and a jar at its side."""
    top = 1.98
    lathe(brass, "brass", (x, foot, z), [(0, 0), (0.23, 0), (0.23, 0.05), (0.19, 0.08), (0.19, 0.13), (0, 0.135)], 20)
    timber(mesh, (x, foot, z), (x, top, z), 0.22, 0.22, rng, (1, 0, 0), "post")
    for y in (foot + 0.32, 1.02, 1.72, top - 0.02): box(brass, "brass", (x, y, z), (0.245, 0.05, 0.245), rng=rng)
    lathe(brass, "brass", (x, top, z), [(0, 0), (0.15, 0), (0.155, 0.025), (0.1, 0.06), (0.075, 0.1), (0, 0.1)], 18)
    lit(brass, glass, (x, top + 0.09, z), 0.078, 0.2, "brass")
    f = z + 0.115
    for y, r in ((1.52, 0.092), (1.2, 0.062)):
        turned(brass, "brass", (x, y, f), [(0, 0), (r * 1.15, 0), (r * 1.15, 0.03), (r, 0.045), (r * 0.94, 0.03)])
        turned(mesh, "dial", (x, y, f + 0.028), [(r * 0.95, 0), (0, 0.001)])
        a = rng.uniform(0.6, 2.4)
        box(mesh, "black", np.array([x, y, f + 0.033]) + np.array([math.cos(a), math.sin(a), 0]) * r * 0.3, (r * 0.85, 0.008, 0.004), np.array([[math.cos(a), math.sin(a), 0], [-math.sin(a), math.cos(a), 0], [0, 0, 1]]))
        for k in range(9):
            b = -0.6 + k * 0.54
            box(mesh, "black", np.array([x, y, f + 0.031]) + np.array([math.cos(b), math.sin(b), 0]) * r * 0.78, (r * 0.16, 0.005, 0.002), np.array([[math.cos(b), math.sin(b), 0], [-math.sin(b), math.cos(b), 0], [0, 0, 1]]))
    # the valve's wheel and the pipe down from it, the crank on the other side
    turned(brass, "copper", (x - 0.02, 0.84, f), [(0, 0), (0.03, 0), (0.03, 0.05), (0.02, 0.055), (0.02, 0.085), (0, 0.09)])
    tube(brass, "copper", [np.array([x - 0.02 + 0.07 * math.cos(a), 0.84 + 0.07 * math.sin(a), f + 0.075]) for a in np.linspace(0, 6.28, 18)], [0.011] * 18, 6, 0.3, 1)
    for a in (0, 1.57): box(brass, "copper", (x - 0.02, 0.84, f + 0.075), (0.14, 0.012, 0.01), np.array([[math.cos(a), math.sin(a), 0], [-math.sin(a), math.cos(a), 0], [0, 0, 1]]))
    tube(brass, "copper", [(x - 0.09, 1.2, f + 0.01), (x - 0.09, 1.0, f + 0.02), (x - 0.09, 0.62, f + 0.01), (x - 0.07, foot + 0.1, f + 0.03)], [0.014] * 4, 7, 0.3, 1)
    tube(brass, "brass", [(x + 0.11, 1.36, z), (x + 0.2, 1.36, z), (x + 0.21, 1.36, z + 0.02), (x + 0.21, 1.22, z + 0.09), (x + 0.215, 1.21, z + 0.095), (x + 0.3, 1.21, z + 0.095)], [0.014, 0.014, 0.016, 0.013, 0.016, 0.02], 7, 0.3, 1)
    tube(brass, "brass", [(x + 0.1, 0.78, z + 0.04), (x + 0.2, 0.78, z + 0.05), (x + 0.2, 0.74, z + 0.05)], [0.011] * 3, 6, 0.3, 1)
    lit(brass, glass, (x + 0.2, 0.47, z + 0.05), 0.045, 0.16)
    # its cables: one down from the beam to the lamp, one looped to the stand
    braid(mesh, [(x + 0.13, roof_at(z, 0.25), z + 0.02), (x + 0.15, 2.4, z + 0.05), (x + 0.14, 1.95, z + 0.09), (x + 0.12, 1.75, z + 0.12)])
    braid(mesh, hang((x - 0.12, 1.7, z + 0.1), (x - 0.3, foot + 0.25, z + 0.42), 0.12))


def stand(mesh, x, z, top, rng, foot=0.0):
    """A stand of 0.8 m: a course of bricks, boards on it, and an iron plate at the feet."""
    n, h = 5, top - foot - 0.055
    for s in (-1, 1):
        for i in range(n):
            t = (i + 0.5) / n - 0.5
            box(mesh, "brick", (x + t * 0.84, foot + h / 2, z + s * 0.36), (0.84 / n - 0.012, h, 0.12), rng=rng)
            box(mesh, "brick", (x + s * 0.36, foot + h / 2, z + t * 0.84), (0.12, h, 0.84 / n - 0.012), rng=rng)
    box(mesh, "earth", (x, foot + h / 2 - 0.01, z), (0.66, h, 0.66), rng=rng)
    for i in range(5): box(mesh, "plank", (x + rng.normal(0, 0.006), top - 0.03, z + (i - 2) * 0.158), (0.8, 0.06, 0.15), rng=rng)


def frame():
    """The station itself, 6 x 4 m: the raised floor of flat stones (0.2 m), three stands (0.4 m) with their chargers, and the long roof."""
    mesh, brass, glass, leaves, rng = Mesh(), Mesh(), Mesh(), Mesh(), np.random.default_rng(101)
    box(mesh, "earth", (0, -0.1, 0), (5.7, 0.5, 3.7), rng=rng)
    joined(mesh, renamed(paving(6.0, 4.0, 102), "flag_"), (0, 0.145, 0))
    x = -3.0
    while x < 3.0:   # (the kerb that carries it)
        w = rng.uniform(0.35, 0.7)
        for z in (-1.93, 1.96): stone(mesh, np.array([min(x + w / 2, 2.95), 0.0, z]), np.array([w / 2, 0.17, 0.13]), rng, 0.0, 3)
        x += w
    z = -1.8
    while z < 1.8:
        w = rng.uniform(0.35, 0.6)
        for s in (-1, 1): stone(mesh, np.array([s * 2.93, 0.0, z + w / 2]), np.array([0.13, 0.17, w / 2]), rng, 0.0, 3)
        z += w
    for px in (-1.8, 0.0, 1.8):
        stand(mesh, px, -0.5, 0.4, rng, 0.14)
        charger(mesh, brass, glass, px, -1.2, 0.18, rng)
    # trunks: the four of the element, and those of its two wings
    k = 0
    for px in (-4.6, -2.8, 2.8, 7.0):
        for pz in (-1.8, 1.8):
            k += 1
            pole(mesh, (px, -0.4, pz), (px + rng.normal(0, 0.03), roof_at(pz, 0.3), pz), 0.15 if pz > 0 else 0.13, 600 + k, 0.2, 12, "trunk")
            for s in ((1,) if px < -4 else (-1,) if px > 6 else (-1, 1)): pole(mesh, (px, roof_at(pz, 0.95), pz), (px + 0.62 * s, roof_at(pz, 0.32), pz), 0.06, 620 + 2 * k + s, 0.3, 8, "trunk")
            pole(mesh, (px, roof_at(pz, 0.95), pz), (px, roof_at(pz * 0.66, 0.24), pz * 0.66), 0.055, 650 + k, 0.3, 8, "trunk")
        pole(mesh, (px, roof_at(-2.2, 0.27), -2.2), (px, roof_at(2.4, 0.27), 2.4), 0.09, 670 + k, 0.3, 9, "trunk")
    for pz in (-1.8, 0.0, 1.8): pole(mesh, (WEST - 0.05, roof_at(pz, 0.24), pz), (EAST + 0.1, roof_at(pz, 0.24) + 0.02, pz), 0.115, 680 + int(pz * 2), 0.35, 10, "trunk")
    for i in range(27):
        x = WEST + 0.15 + (EAST - WEST - 0.3) * i / 26 + rng.normal(0, 0.05)
        pole(mesh, (x, roof_at(BACK[0], 0.11), BACK[0] - 0.05), (x + rng.normal(0, 0.1), roof_at(FRONT[0], 0.11), FRONT[0] + rng.uniform(0.0, 0.2)), rng.uniform(0.04, 0.062), 700 + i, 0.6, 7, "trunk")
    # the tiles: old, none quite in line, the eaves uneven
    down = unit(np.array([0, FRONT[1] - BACK[1], FRONT[0] - BACK[0]]))
    up, across, top = np.cross(down, [1.0, 0, 0]), np.array([1.0, 0, 0]), np.array([0, BACK[1], BACK[0]])
    length = math.hypot(FRONT[1] - BACK[1], FRONT[0] - BACK[0])
    box(mesh, "beam", top + across * (WEST + EAST) / 2 + down * length * 0.49 - up * 0.045, (EAST - WEST - 0.1, 0.03, length * 0.96), (across, up, down), 1.6, rng)
    pitch, course = 0.236, 0.37
    for i in range(int((EAST - WEST) / pitch) + 1):
        x, sway = WEST + i * pitch, rng.normal(0, 0.012)
        for j in range(int(length / course) + 1):
            low = length + 0.07 - j * course + rng.normal(0, 0.03)
            high = max(low - 0.47, 0.0)
            if low < 0.12: continue
            lift, turn = 0.014 * (j % 2) + abs(rng.normal(0, 0.011)), rng.normal(0, 0.02)
            base = top + across * (x + pitch / 2)
            barrel(mesh, base + down * (low - 0.05) + up * 0.075, base + down * high + up * 0.085, across, -up, 0.1, 0.107, rng, 3)
            base = top + across * (x + sway)
            if not (j and rng.uniform() < 0.02): barrel(mesh, base + across * turn + down * low + up * (0.055 + lift), base - across * turn + down * high + up * (0.034 + lift), across, up, 0.096, 0.077, rng, 5)
    for i in range(int((EAST - WEST) / 0.36)): barrel(mesh, top + across * (WEST + i * 0.36) + up * (0.09 + rng.normal(0, 0.01)), top + across * (WEST + 0.44 + i * 0.36) + up * 0.075, np.array([0, 0, 1.0]), UP, 0.15, 0.13, rng, 7)
    # ivy up the trunks, along the eaves and hanging from them
    for px, pz, thick in ((-4.6, 1.8, 1.0), (7.0, 1.8, 1.0), (2.8, 1.8, 0.5), (-2.8, 1.8, 0.3), (7.0, -1.8, 0.8), (-4.6, -1.8, 0.8)):
        reach = roof_at(pz, 0.2)
        for _ in range(int(105 * thick)):
            y, a = reach * rng.uniform(0.0 if thick > 0.6 else 0.45, 1.0) ** 0.7, rng.uniform(0, 6.28)
            d = np.array([math.cos(a), 0, math.sin(a)])
            ivy(leaves, (px + d[0] * 0.17, y, pz + d[2] * 0.17), d, rng.uniform(0.24, 0.4), rng)
        for _ in range(int(60 * thick)): ivy(leaves, (px + rng.normal(0, 0.55), roof_at(pz, rng.uniform(-0.05, 0.45)), pz + rng.normal(0.15 * np.sign(pz), 0.25)), (rng.normal(0, 0.5), 0.5, np.sign(pz)), rng.uniform(0.28, 0.46), rng, 0.5)
    for _ in range(26):
        x, long = rng.choice([rng.uniform(WEST, -3.4), rng.uniform(5.2, EAST), rng.uniform(1.8, 3.8)]), rng.uniform(0.2, 0.75)
        for t in np.linspace(0, 1, int(long / 0.12) + 1): ivy(leaves, (x + rng.normal(0, 0.05), FRONT[1] + 0.08 - long * t, FRONT[0] + 0.1 + rng.normal(0, 0.04)), (0, 0, 1), 0.3 * (1 - 0.45 * t), rng, 0.8)
    for _ in range(90):
        z = rng.uniform(-2.4, 2.4)
        ivy(leaves, (rng.choice([WEST + abs(rng.normal(0, 0.5)), EAST - abs(rng.normal(0, 0.9))]), roof_at(z, -0.12), z), (0, 1, 0.3), rng.uniform(0.28, 0.42), rng)
    # cables along the beam, coils on the trunks
    xs = (-3.7, -1.8, 0.0, 1.8, 3.7)
    for a, b in zip(xs[:-1], xs[1:]): braid(mesh, hang((a + 0.13, roof_at(-1.2, 0.27), -1.18), (b + 0.13, roof_at(-1.2, 0.27), -1.18), 0.22), 0.018)
    for px in (-0.9, 0.95): braid(mesh, [(px, roof_at(0, 0.3), 0.0), (px + 0.03, 2.1, 0.02), (px, 1.75, 0.0)] + [(px + 0.13 * math.sin(a), 1.62 - 0.13 * math.cos(a) - 0.0, 0.0) for a in np.linspace(math.pi, 3 * math.pi, 12)], 0.018)
    coil(mesh, (2.8, 1.28, 2.0), 0.15, 4)
    coil(mesh, (7.0, 1.2, 1.98), 0.16, 4)
    return mesh, brass, glass, leaves


def gear(mesh, material, at, r, axes, teeth=12, thick=0.035):
    """A cog wheel lying in the plane of axes' first two rows."""
    at, (u, v, w) = np.asarray(at, float), np.asarray(axes, float)
    ring = 4 * teeth
    rows = []
    for s, inner in ((-1, True), (-1, False), (1, False), (1, True)):
        line = []
        for k in range(ring + 1):
            a = 6.2832 * k / ring
            q = r * 0.62 if inner else r * (1.0 if k % 4 in (0, 1) else 0.83)
            line.append(at + (u * math.cos(a) + v * math.sin(a)) * q + w * s * thick / 2)
        rows.append(line)
    rows.append(rows[0])
    p = np.array(rows)
    for j in range(4):   # (each side flat)
        a, b = p[j], p[j + 1]
        q = np.stack([a[:-1], a[1:], b[1:], b[:-1]], 1).reshape(-1, 3)
        n = np.repeat(np.cross(a[1:] - a[:-1], b[:-1] - a[:-1]), 4, 0)
        i = np.arange(ring) * 4
        idx = np.stack([i, i + 1, i + 2, i, i + 2, i + 3], 1).reshape(-1)
        mesh.add(material, q, n + 1e-9, q[:, :2] * 1.5, idx)
        mesh.add(material, q, -n + 1e-9, q[:, :2] * 1.5, idx[::-1])
    for k in range(4):
        a = 1.5708 * k + 0.3
        d = u * math.cos(a) + v * math.sin(a)
        box(mesh, material, at + d * r * 0.34, (r * 0.62, r * 0.13, thick * 0.7), (d, np.cross(w, d), w))
    box(mesh, material, at, (r * 0.3, r * 0.3, thick * 1.7), (u, v, w))


FLAT = np.array([[1.0, 0, 0], [0, 0, 1.0], [0, 1.0, 0]])


def shop():
    """The workshop at the station's east end: a wall of rough stone with shelves of charges, the stone bench with cogs and tools, crates under it. And
    the two wings' own chargers, each with an automaton that waits for its part."""
    mesh, brass, glass, rng = Mesh(), Mesh(), Mesh(), np.random.default_rng(111)
    masonry(mesh, (4.3, -2.1), (7.3, -2.1), lambda t: 3.0 + 0.12 * math.sin(9 * t), rng, 0.42)
    masonry(mesh, (7.3, -2.1), (7.3, -0.3), lambda t: 2.7 - 1.5 * t ** 2, rng, 0.36)
    for px in (-3.7, 3.7):
        stand(mesh, px, -0.5, 0.4, rng, -0.1)
        charger(mesh, brass, glass, px, -1.2, 0.02, rng)
    # the shelves
    wall = -1.82
    for y, w in ((1.42, 2.3), (1.84, 2.45), (2.26, 2.3)):
        box(mesh, "beam", (5.8, y, wall + 0.02), (w, 0.045, 0.3), rng=rng)
        for s in (-1, 1): timber(mesh, (5.8 + s * w * 0.42, y - 0.24, wall - 0.1), (5.8 + s * w * 0.42, y - 0.03, wall + 0.12), 0.05, 0.05, rng, (1, 0, 0))
        x = 5.8 - w / 2 + 0.12
        while x < 5.8 + w / 2 - 0.1:
            r = rng.uniform(0.05, 0.075)
            kind = rng.uniform()
            lit(brass, glass, (x, y + 0.022, wall + 0.03 + rng.normal(0, 0.02)), r, rng.uniform(0.15, 0.22), "copper" if kind < 0.75 else "brass", "glass" if kind < 0.52 else "teal" if kind < 0.8 else "amber")
            x += r * 2 + rng.uniform(0.03, 0.09)
    # the bench: a slab on two piers
    stone(mesh, np.array([5.75, 0.86, -1.05]), np.array([1.42, 0.075, 0.5]), np.random.default_rng(5), 0.0, 6, 1.4)
    for x in (4.75, 6.75):
        for j in range(3): stone(mesh, np.array([x + rng.normal(0, 0.015), 0.1 + 0.26 * j, -1.05]), np.array([0.19, 0.15, 0.38]), rng, 0.0, 4)
    top = 0.925
    for x, z, r, lean in ((5.35, -1.32, 0.2, 1.25), (5.72, -1.36, 0.15, 1.3), (5.02, -1.35, 0.13, 1.2), (5.55, -1.2, 0.11, 1.1)):
        axes = np.array([[1, 0, 0], [0, math.sin(lean), -math.cos(lean)], [0, math.cos(lean), math.sin(lean)]])
        gear(brass, rng.choice(["brass", "copper"]), (x, top + r * math.sin(lean), z), r, axes, 14)
    for _ in range(11):
        r = rng.uniform(0.035, 0.09)
        gear(brass, rng.choice(["brass", "copper"]), (rng.uniform(4.6, 6.2), top + rng.uniform(0.012, 0.05), rng.uniform(-1.15, -0.72)), r, FLAT, int(8 + r * 60), 0.022)
    for x, z in ((6.25, -1.2), (4.55, -1.15), (6.42, -0.98)): lit(brass, glass, (x, top, z), 0.055, 0.15)
    for x, z in ((6.0, -0.9), (4.8, -0.85)): lathe(brass, "copper", (x, top, z), [(0, 0), (0.05, 0), (0.055, 0.02), (0.05, 0.09), (0.03, 0.11), (0.012, 0.13), (0.01, 0.2), (0, 0.2)], 12)   # (oil cans)
    for k in range(13):
        a, x, z = rng.uniform(-0.6, 0.6), rng.uniform(4.6, 6.8), rng.uniform(-0.95, -0.62)
        axes = np.array([[math.cos(a), 0, -math.sin(a)], [0, 1, 0], [math.sin(a), 0, math.cos(a)]])
        long = rng.uniform(0.13, 0.27)
        box(mesh, "iron", (x, top + 0.012, z), (long, 0.016, 0.02), axes, rng=rng)
        if k % 2: box(mesh, "handle", np.array([x, top + 0.016, z]) + axes[0] * long * 0.6, (long * 0.5, 0.028, 0.03), axes, rng=rng)
        else: box(mesh, "iron", np.array([x, top + 0.013, z]) - axes[0] * long * 0.5, (0.035, 0.02, 0.05), axes, rng=rng)
    put = crate(mesh, (6.55, top, -1.3), (0.42, 0.18, 0.28), 0.1, rng, 2)
    for _ in range(5): gear(brass, "brass", put(rng.uniform(-0.13, 0.13), rng.uniform(0.1, 0.17), rng.uniform(-0.07, 0.07)), 0.05, np.linalg.qr(rng.normal(0, 1, (3, 3)))[0], 9, 0.018)
    # under it: a crate of cogs, jars, a coil
    put = crate(mesh, (5.35, 0.02, -0.95), (0.85, 0.42, 0.55), 0.06, rng)
    for _ in range(16): gear(brass, rng.choice(["brass", "copper"]), put(rng.uniform(-0.32, 0.32), rng.uniform(0.24, 0.42), rng.uniform(-0.18, 0.18)), rng.uniform(0.05, 0.11), np.linalg.qr(rng.normal(0, 1, (3, 3)))[0], 11, 0.024)
    for k in range(5): lit(brass, glass, (6.08 + 0.15 * (k % 3), 0.02, -0.75 - 0.2 * (k // 3)), 0.055, 0.2, "copper", ("teal", "glass", "amber")[k % 3])
    # tools on the wall under the shelves, and the hung lantern
    for k, x in enumerate(np.linspace(4.7, 6.9, 9)): box(mesh, "iron", (x, 1.14 + 0.03 * (k % 2), wall - 0.02), (0.022, rng.uniform(0.16, 0.26), 0.016), rng=rng)
    from mine import lantern
    lantern(brass_iron := Mesh(), glass, (5.0, 1.85, 0.75), 1.5, roof_at(0.75, 0.2) - 1.85 - 0.63)
    joined(mesh, brass_iron)
    return mesh, brass, glass


def stores():
    """What waits before the workshop: two crates (copper wire, tools), a cask, a rack of charges, a coil of cable."""
    mesh, brass, glass, rng = Mesh(), Mesh(), Mesh(), np.random.default_rng(121)
    put = crate(mesh, (0, 0, 0), (1.15, 0.5, 0.75), 0.15, rng)
    for k in range(15):
        c, r = put(rng.uniform(-0.38, 0.38), rng.uniform(0.34, 0.5), rng.uniform(-0.22, 0.22)), rng.uniform(0.07, 0.15)
        axes = np.linalg.qr(rng.normal(0, 1, (3, 3)) * [1, 0.4, 1])[0]
        tube(brass, "copper", [c + (axes[0] * math.cos(a) + axes[1] * math.sin(a)) * r + axes[2] * 0.004 * a for a in np.linspace(0, 15, 34)], [0.0085] * 34, 5, 0.3, 1)
    put = crate(mesh, (0.35, 0, 1.25), (1.25, 0.6, 0.8), -0.2, rng, 4)
    for k in range(7): pole(mesh, put(rng.uniform(-0.4, 0.1), 0.25, rng.uniform(-0.25, 0.25)), put(rng.uniform(0.1, 0.5), rng.uniform(0.6, 0.85), rng.uniform(-0.25, 0.25)), 0.018, k, 0.05, 7, ("handle", "iron")[k % 2])
    for _ in range(9): gear(brass, "brass", put(rng.uniform(-0.45, 0.45), rng.uniform(0.42, 0.55), rng.uniform(-0.28, 0.28)), rng.uniform(0.07, 0.13), np.linalg.qr(rng.normal(0, 1, (3, 3)))[0], 12, 0.026)
    cask(mesh, (-1.05, 0, 0.95), 0.27, 0.74)
    lathe(mesh, "plank", (-1.05, 0.68, 0.95), [(0.24, 0), (0, 0.002)], 16)
    cask(mesh, (1.05, 0, -0.25), 0.34, 0.92)
    lathe(mesh, "plank", (1.05, 0.86, -0.25), [(0.3, 0), (0, 0.002)], 16)
    coil(mesh, (1.05, 0.87, -0.25), 0.2, 4, "y")
    coil(mesh, (-0.95, 0.0, 0.05), 0.24, 4, "y")
    # the rack
    for y in (0.12, 0.5): box(mesh, "plank", (0.1, y, -0.85), (0.8, 0.035, 0.26), rng=rng)
    for s in (-1, 1): box(mesh, "beam", (0.1 + 0.4 * s, 0.36, -0.85), (0.05, 0.75, 0.26), rng=rng)
    for y in (0.14, 0.52):
        for k in range(5): lit(brass, glass, (-0.19 + 0.145 * k, y, -0.85), 0.055, 0.19, "copper", ("glass", "teal", "glass", "amber", "teal")[(k + int(y * 4)) % 5])
    return mesh, brass, glass


def slab():
    """A flat stone with a pick, a hammer's head and a cog left on it."""
    mesh, brass, rng = Mesh(), Mesh(), np.random.default_rng(131)
    stone(mesh, np.array([0, 0.03, 0]), np.array([0.85, 0.17, 0.52]), rng, 0.1, 6, 1.5)
    tool(mesh, "pick", (-0.55, 0.23, 0.3), (0.1, 0.24, -0.2), rng)
    box(mesh, "iron", (0.45, 0.25, -0.1), (0.2, 0.11, 0.11), np.array([[0.9, 0, 0.43], [0, 1, 0], [-0.43, 0, 0.9]]), rng=rng)
    gear(brass, "copper", (0.32, 0.215, 0.24), 0.12, FLAT, 12, 0.035)
    return mesh, brass


def flags():
    """Flat stones sunk in the yard before the station, 10 x 3.4 m, thinning outward."""
    mesh, rng = Mesh(), np.random.default_rng(141)
    kept = []
    for _ in range(420):
        x, z = rng.uniform(-5, 5), rng.uniform(-1.7, 1.7)
        r = rng.uniform(0.2, 0.46)
        if rng.uniform() < max(0.0, (z + 0.6) / 2.6) or any(math.hypot(x - a, z - b) < (r + c) * 0.93 for a, b, c in kept): continue
        kept.append((x, z, r))
        stone(mesh, np.array([x, -0.02, z]), np.array([r * rng.uniform(0.9, 1.15), 0.05, r * rng.uniform(0.75, 1.0)]), rng, rng.uniform(0, 3), 3, 2.2)
    return renamed(mesh, "flag_")


def stool():
    mesh, rng = Mesh(), np.random.default_rng(151)
    lathe(mesh, "plank", (0, 0.36, 0), [(0, 0), (0.19, 0), (0.195, 0.02), (0.19, 0.045), (0, 0.045)], 16)
    for k in range(4):
        a = 1.57 * k + 0.4
        pole(mesh, (0.2 * math.cos(a), -0.05, 0.2 * math.sin(a)), (0.12 * math.cos(a), 0.37, 0.12 * math.sin(a)), 0.02, k, 0.1, 7, "handle")
    return mesh


def cart():
    """A hand cart of split logs, its shafts toward +x, and three logs on the ground."""
    from forest import log
    mesh, rng = Mesh(), np.random.default_rng(161)
    for i in range(4): box(mesh, "plank", (0, 0.36, (i - 1.5) * 0.14), (0.95, 0.04, 0.132), rng=rng)
    for s in (-1, 1):
        pole(mesh, (-0.5, 0.33, 0.24 * s), (0.62, 0.36, 0.24 * s), 0.026, 3 + s, 0.1, 8, "handle")
        pole(mesh, (0.62, 0.36, 0.24 * s), (0.98, 0.62, 0.2 * s), 0.024, 5 + s, 0.1, 8, "handle")
        c = np.array([-0.12, 0.22, 0.33 * s])
        tube(mesh, "plank", [c + [0.2 * math.cos(a), 0.2 * math.sin(a), 0] for a in np.linspace(0, 6.2832, 25)], [0.022] * 25, 6, 0.4, 1)
        for a in np.linspace(0, 6.28, 8, endpoint=False): pole(mesh, c, c + [0.2 * math.cos(a), 0.2 * math.sin(a), 0], 0.011, 2, 0, 5, "handle")
        pole(mesh, c - [0, 0, 0.03], c + [0, 0, 0.03], 0.04, 1, 0, 9, "iron")
        pole(mesh, (0.4, -0.02, 0.2 * s), (0.42, 0.35, 0.22 * s), 0.02, 9, 0.1, 7, "handle")
    pole(mesh, (-0.12, 0.22, -0.3), (-0.12, 0.22, 0.3), 0.018, 8, 0, 7, "iron")
    pole(mesh, (0.98, 0.62, -0.24), (0.98, 0.62, 0.24), 0.02, 12, 0.05, 8, "handle")
    n = 0
    for row, count in enumerate((4, 3, 2)):
        for i in range(count):
            n += 1
            z, y = (i - (count - 1) / 2) * 0.142, 0.45 + row * 0.122
            log(mesh, (-0.46 + rng.normal(0, 0.02), y, z), (0.44 + rng.normal(0, 0.02), y + 0.005, z), 0.07, 0.066, 200 + n, 10)
    for i, (z, y, turn) in enumerate(((0.95, 0.075, 0.1), (1.12, 0.075, 0.0), (1.04, 0.2, 0.05))): log(mesh, (-0.5, y, z), (0.42, y, z + turn), 0.08, 0.076, 220 + i, 10)
    return mesh


def water_wheel():
    """The wheel alone, its axle along z through the origin: two rims, eight spokes a side, sixteen buckets."""
    mesh, rng, r = Mesh(), np.random.default_rng(171), 0.98
    n = 16
    for s in (-1, 1):
        for k in range(n):
            a = 6.2832 * (k + 0.5) / n
            d, t = np.array([math.cos(a), math.sin(a), 0]), np.array([-math.sin(a), math.cos(a), 0])
            box(mesh, "wet", d * (r - 0.12) + [0, 0, 0.24 * s], (2 * math.pi * r / n * 0.93, 0.2, 0.045), np.array([t, d, [0, 0, 1]]), rng=rng)
        for k in range(8):
            a = 6.2832 * k / 8
            d = np.array([math.cos(a), math.sin(a), 0])
            timber(mesh, d * 0.06 + [0, 0, 0.21 * s], d * (r - 0.18) + [0, 0, 0.21 * s], 0.075, 0.05, rng, (0, 0, 1), "wet")
    for k in range(n):
        a = 6.2832 * k / n
        d, t = np.array([math.cos(a), math.sin(a), 0]), np.array([-math.sin(a), math.cos(a), 0])
        lean = unit(d + t * 0.35)
        box(mesh, "wet", d * (r - 0.13), (0.27, 0.03, 0.44), np.array([lean, np.cross([0, 0, 1], lean), [0, 0, 1]]), rng=rng)
    pole(mesh, (0, 0, -0.62), (0, 0, 0.62), 0.075, 3, 0.02, 12, "wet")
    for s in (-1, 1): lathe_z(mesh, "iron", (0, 0, 0.24 * s), [(0.076, -0.05), (0.12, -0.045), (0.12, 0.045), (0.076, 0.05)])
    return mesh


def lathe_z(mesh, material, at, profile): turned(mesh, material, at, profile)


AXLE, TROUGH = 1.05, (-3.4, 2.75, 2.2)   # the wheel's axle over the ground; where its trough starts (x), and its two heights


def wheel_frame():
    """The wheel's bearings, the trough that feeds it from the rock behind (toward -x), and the pool of stones under it; and the water."""
    mesh, water, rng = Mesh(), Mesh(), np.random.default_rng(181)
    for s in (-1, 1):
        z = 0.47 * s
        for t in (-1, 1): timber(mesh, (0.42 * t, -0.3, z), (0.05 * t, AXLE + 0.02, z), 0.11, 0.11, rng, (0, 0, 1))
        timber(mesh, (-0.32, 0.35, z), (0.32, 0.35, z), 0.08, 0.08, rng, (0, 1, 0))
        box(mesh, "beam", (0, AXLE - 0.1, z), (0.3, 0.1, 0.14), rng=rng)
    a, b = np.array([TROUGH[0], TROUGH[1], 0.0]), np.array([-0.05, TROUGH[2], 0.0])
    d = unit(b - a)
    u = np.cross([0, 0, 1.0], d)
    long = np.linalg.norm(b - a)
    axes = np.array([d, u, [0, 0, 1.0]])
    box(mesh, "beam", (a + b) / 2, (long, 0.05, 0.4), axes, rng=rng)
    for s in (-1, 1): box(mesh, "beam", (a + b) / 2 + u * 0.12 + [0, 0, 0.2 * s], (long, 0.25, 0.045), axes, rng=rng)
    for t in (0.36, 0.74):
        q = a + (b - a) * t
        for s in (-1, 1): timber(mesh, (q[0], -0.6, 0.34 * s), (q[0], q[1] + 0.05, 0.25 * s), 0.09, 0.09, rng, (1, 0, 0))
        timber(mesh, (q[0], q[1] - 0.07, -0.36), (q[0], q[1] - 0.07, 0.36), 0.09, 0.08, rng, (0, 1, 0))
    n = 40
    p = np.array([[a + d * long * t + u * (0.09 + 0.012 * math.sin(26 * t + j)) + [0, 0, 0.18 * s] for t in np.linspace(0, 1, n)] for j, s in enumerate((1, -1))])
    sheet(water, "water", p, 1.0)
    for k, z0 in enumerate((-0.12, -0.065, -0.01, 0.05, 0.105)):   # (the fall: strands, each its own arc)
        reach, w = rng.uniform(0.5, 0.66), rng.uniform(0.03, 0.045)
        strand = [[b + u * 0.09 + [reach * t + (1.25 - reach) * t * t, -0.05 * t - 2.0 * t * t, z0 * (1 + 0.35 * t) + s * w * (1 - 0.45 * t) + 0.012 * math.sin(9 * t + k)] for t in np.linspace(0, 1, 16)] for s in (1, -1)]
        sheet(water, "foam", np.array(strand), 0.5)
    # the pool
    for k in range(26):
        q = 6.2832 * k / 26
        half = np.array([rng.uniform(0.17, 0.3), rng.uniform(0.14, 0.24), rng.uniform(0.14, 0.22)])
        stone(mesh, np.array([0.25 + 1.55 * math.cos(q), 0.05, 0.85 * math.sin(q)]), half, rng, -q + 1.57, 4)
    g = np.array([[(0.25 + 1.5 * r * math.cos(q), 0.17 + 0.012 * math.sin(20 * r + 3 * q), 0.8 * r * math.sin(q)) for q in np.linspace(0, 6.2832, 33)] for r in np.linspace(1, 0.02, 9)])
    sheet(water, "water", g[::-1], 1.0)
    return mesh, water


# ------------------------------------------------------------------------------------------- the automatons
def automaton(trade="", seated=False):
    """An automaton of 1.15 m in brass, a kettle of a body with a domed helmet; its trade is told by the enamel of the helmet, the scarf and what it
    carries. Its right arm comes apart (elements.json hangs it at PIVOT). Seated: on a block, hands on its knees. Returns (body, arm), each (cloth
    and tools, brass, glass)."""
    mesh, brass, glass, rng = Mesh(), Mesh(), Mesh(), np.random.default_rng(191)
    arm, arm_brass = Mesh(), Mesh()
    low = -0.22 if seated else 0.0
    for s in (-1, 1):
        x = 0.12 * s
        if seated:
            hip, knee, foot = np.array([0.1 * s, 0.2, 0.04]), np.array([0.155 * s, 0.25, 0.25]), np.array([0.165 * s, 0.0, 0.33])
        else: hip, knee, foot = np.array([0.108 * s, 0.42, 0]), np.array([x, 0.265, 0.012]), np.array([0.138 * s, 0.0, 0.03])
        lathe(brass, "brass", foot, [(0, 0), (0.085, 0), (0.09, 0.025), (0.075, 0.07), (0.05, 0.1), (0, 0.105)], 16)
        limb(brass, foot + UP * 0.09, knee, 0.05, 0.042)
        ball(brass, "brass", knee, 0.054)
        limb(brass, knee, hip, 0.044, 0.052)
        ball(brass, "brass", (0.225 * s, 0.735 + low, 0), 0.068)
    if seated: box(mesh, "plank", (0, 0.08, -0.02), (0.36, 0.17, 0.26), rng=rng)

    def at(y): return (0, y + low, 0)
    lathe(brass, "brass", at(0.4), [(0, 0), (0.12, 0.0), (0.15, 0.03), (0.155, 0.055), (0.145, 0.065), (0.17, 0.14), (0.19, 0.25), (0.18, 0.34), (0.13, 0.4), (0.135, 0.415), (0.07, 0.425), (0.06, 0.47), (0, 0.47)], 28)
    for y, r in ((0.475, 0.158), (0.66, 0.194), (0.785, 0.146)): lathe(brass, "copper", at(y), [(r - 0.01, -0.01), (r + 0.006, -0.008), (r + 0.006, 0.008), (r - 0.01, 0.01)], 28)
    for a in np.linspace(0, 6.28, 14, endpoint=False): ball(brass, "copper", (0.196 * math.cos(a), 0.685 + low, 0.196 * math.sin(a)), 0.009, 1, 6)
    turned(brass, "copper", (0, 0.57 + low, 0.165), [(0, 0), (0.06, 0), (0.06, 0.02), (0.05, 0.026), (0.046, 0.012), (0, 0.012)])   # (its own dial)
    turned(mesh, "dial", (0, 0.57 + low, 0.178), [(0.046, 0), (0, 0.001)])
    lathe(brass, "brass", at(0.86), [(0, 0), (0.09, 0.0), (0.118, 0.035), (0.125, 0.1), (0.12, 0.15), (0, 0.16)], 24)
    for s in (-1, 1):
        turned(brass, "copper", (0.05 * s, 0.945 + low, 0.108), [(0, 0), (0.036, 0), (0.036, 0.022), (0.026, 0.024), (0.026, 0.01), (0, 0.01)])
        turned(glass, "glass", (0.05 * s, 0.945 + low, 0.119), [(0.025, 0), (0.018, 0.008), (0, 0.011)])
    dome, crown = (mesh, "enamel") if trade else (brass, "brass"), [(0.146, 0.016), (0.142, 0.07), (0.115, 0.125), (0.06, 0.158), (0, 0.166)]
    lathe(brass, "brass", at(0.985), [(0.1, 0), (0.178, -0.012), (0.182, -0.002), (0.146, 0.016)], 28)
    lathe(dome[0], dome[1], at(0.985), crown, 28)
    lathe(brass, "copper", at(1.0), [(0.145, 0), (0.152, 0.004), (0.152, 0.02), (0.143, 0.024)], 28)
    turned(brass, "copper", (0.0, 1.09 + low, 0.105), [(0, 0), (0.05, 0), (0.062, 0.05), (0.066, 0.075), (0.056, 0.078), (0.05, 0.05), (0, 0.045)])
    turned(glass, "glass", (0.0, 1.09 + low, 0.155), [(0.05, 0), (0.035, 0.012), (0, 0.017)])
    # the winding key behind (the porter's basket hides it)
    if trade != "porter":
        tube(brass, "copper", [(0, 0.62 + low, -0.17), (0, 0.62 + low, -0.27)], [0.013] * 2, 7, 0.3, 1)
        for s in (-1, 1): tube(brass, "copper", [np.array([0.045 * s + 0.04 * math.cos(a), 0.62 + low + 0.035 * math.sin(a), -0.27]) for a in np.linspace(0, 6.28, 14)], [0.009] * 14, 5, 0.3, 1)
    if trade:   # the scarf
        lathe(mesh, "scarf", at(0.815), [(0.08, -0.02), (0.125, -0.02), (0.135, 0.0), (0.12, 0.022), (0.08, 0.03)], 20)
        g = np.array([[(0.075 * (1 - v) * u, 0.81 + low - 0.13 * v, 0.125 + 0.045 * math.sin(2.2 * v) - 0.02 * u * u) for u in np.linspace(-1, 1, 7)] for v in np.linspace(0, 0.97, 6)])
        sheet(mesh, "scarf", g, 0.4)
        sheet(mesh, "scarf", g[:, ::-1], 0.4)
    if seated: arms = ((-1, (-0.3, 0.38, 0.1), (-0.18, 0.31, 0.25)), (1, (0.3, 0.38, 0.1), (0.18, 0.31, 0.25)))
    elif trade == "mason": arms = ((-1, (-0.31, 0.58, 0.1), (-0.24, 0.62, 0.27)), (1, (0.3, 0.58, 0.06), (0.12, 0.6, 0.3)))
    elif trade == "sawyer": arms = ((-1, (-0.3, 0.57, 0.05), (-0.29, 0.5, 0.22)), (1, (0.31, 0.58, 0.02), (0.31, 0.43, 0.13)))
    else: arms = ((-1, (-0.3, 0.6, 0.06), (-0.26, 0.58, 0.24)), (1, (0.31, 0.58, 0.02), (0.31, 0.43, 0.13)))
    for s, elbow, hand in arms:
        m = brass if seated or s > 0 else arm_brass
        limb(m, (0.24 * s, 0.72 + low, 0), elbow, 0.036, 0.034)
        ball(m, "brass", elbow, 0.043)
        limb(m, elbow, hand, 0.034, 0.03)
        ball(m, "brass", hand, 0.045)
        for k in range(3): limb(m, np.array(hand) + [0.018 * (k - 1), -0.02, 0.02], np.array(hand) + [0.022 * (k - 1), -0.055, 0.055], 0.011, 0.009)
    held = mesh if seated else arm
    if trade == "porter":
        c = np.array([0, 0.62 + low, -0.4])
        for j in range(11):
            t = j / 10
            r = 0.17 + 0.045 * t
            tube(mesh, "wicker", [c + [(r + 0.008 * (-1) ** (i // 2 + j)) * math.cos(6.2832 * i / 28), 0.46 * t, (r + 0.008 * (-1) ** (i // 2 + j)) * math.sin(6.2832 * i / 28) * 0.85] for i in range(29)], [0.021 if j < 10 else 0.026] * 29, 5, 0.3, j)
        lathe(mesh, "black", c + UP * 0.05, [(0.17, 0), (0, 0.001)], 14)
        for s in (-1, 1): tube(mesh, "leather", [(0.12 * s, 1.0 + low, -0.24), (0.13 * s, 0.86 + low, 0.02), (0.15 * s, 0.72 + low, 0.15), (0.16 * s, 0.56 + low, 0.05), (0.12 * s, 0.62 + low, -0.22)], [0.016] * 5, 5, 0.3, 1)
    elif trade == "mason":
        g = np.array([[(0.205 * math.sin(u), (0.7 - 0.3 * v) + low, 0.0 + (0.2 + 0.015 * v) * math.cos(u)) for u in np.linspace(-0.95, 0.95, 11)] for v in np.linspace(0, 1, 7)])
        if not seated:
            sheet(mesh, "scarf", g, 0.4)
            sheet(mesh, "scarf", g[:, ::-1], 0.4)
        if seated: a, b = (0.33, 0.0, 0.12), (0.3, 0.7, -0.05)
        else: a, b = (-0.24, 0.5, 0.34), (-0.3, 1.02, -0.14)
        pole(held, a, b, 0.016, 4, 0.05, 7, "handle")
        d = unit(np.subtract(b, a))
        x = unit(np.cross(d, [0, 0.3, 1.0]))
        box(held, "iron", np.array(b) - d * 0.02, (0.2, 0.085, 0.085), np.array([x, d, np.cross(x, d)]), rng=rng)
    elif trade == "sawyer":
        o = np.array([0.36, 0.3, 0.02]) if seated else np.array([-0.31, 0.36, 0.2])
        for z in (-0.3, 0.3): box(held, "handle", o + [0, 0.02, z], (0.022, 0.34, 0.03), rng=rng)
        box(held, "handle", o + [0, 0.03, 0], (0.02, 0.026, 0.6), rng=rng)
        box(held, "iron", o + [0, -0.13, 0], (0.004, 0.045, 0.6), rng=rng)
        tube(held, "rope", [o + [0, 0.17, -0.3], o + [0, 0.165, 0], o + [0, 0.17, 0.3]], [0.007] * 3, 5, 0.2, 1)
    elif trade == "feller":
        a, b = ((0.34, 0.0, 0.14), (0.3, 0.74, -0.06)) if seated else ((-0.23, 0.46, 0.36), (-0.3, 1.04, -0.16))
        pole(held, a, b, 0.015, 5, 0.08, 7, "handle")
        d = unit(np.subtract(b, a))
        f = unit(np.cross(d, [1.0, 0, 0]))
        x, c = np.cross(d, f), np.array(b) - d * 0.05
        p = np.array([[c + f * u * 0.17 + d * v * (0.03 + 0.05 * u) + x * w * 0.014 * (1 - u) for u in (0, 0.5, 1)] for v, w in ((-1, 1), (1, 1), (1, -1), (-1, -1), (-1, 1))])
        sheet(held, "iron", p, 0.4)
        sheet(held, "iron", p[:, ::-1], 0.4)
        box(held, "iron", c - f * 0.02, (0.05, 0.07, 0.035), np.array([f, d, x]), rng=rng)
    elif trade == "lamplighter":   # a long pole with a wick in a brass cup, and a can of oil at its hip
        a, b = np.array((0.34, 0.0, 0.14) if seated else (-0.22, 0.12, 0.33)), np.array((0.3, 1.25, -0.04) if seated else (-0.3, 1.72, 0.1))
        pole(held, a, b, 0.013, 6, 0.05, 7, "handle")
        lathe(held, "iron", b - UP * 0.01, [(0, 0), (0.022, 0), (0.034, 0.05), (0.03, 0.055), (0, 0.05)], 12)
        ball(glass if seated else held, "glass" if seated else "wick", b + UP * 0.065, 0.024, 1.5, 10)
        lathe(mesh, "iron", (0.215, 0.44 + low, -0.03), [(0, 0), (0.05, 0), (0.05, 0.09), (0.02, 0.12), (0.016, 0.15), (0, 0.15)], 14)
    elif trade == "potter":   # a spade, its blade up, and an apron grey with clay
        if not seated:
            g = np.array([[(0.205 * math.sin(u), (0.7 - 0.3 * v) + low, (0.2 + 0.015 * v) * math.cos(u)) for u in np.linspace(-0.95, 0.95, 11)] for v in np.linspace(0, 1, 7)])
            sheet(mesh, "clay_cloth", g, 0.4)
            sheet(mesh, "clay_cloth", g[:, ::-1], 0.4)
        a, b = np.array((0.34, 0.0, 0.14) if seated else (-0.22, 0.10, 0.33)), np.array((0.3, 0.86, -0.05) if seated else (-0.31, 1.08, 0.0))
        pole(held, a, b, 0.015, 7, 0.05, 7, "handle")
        d = unit(b - a)
        x = unit(np.cross(d, [0, 0, 1.0]))
        f = np.cross(x, d)
        p = np.array([[b + d * (0.29 * v - 0.03) + x * u * (0.095 - 0.05 * v ** 5) + f * (0.028 * u * u - 0.02 * v * (1 - v)) for u in np.linspace(-1, 1, 7)] for v in np.linspace(0, 1, 9)])
        sheet(held, "iron", p, 0.4)
        sheet(held, "iron", p[:, ::-1], 0.4)
        box(held, "handle", a + d * 0.01, (0.12, 0.028, 0.03), np.array([x, d, f]), rng=rng)
    elif trade == "gardener":   # a straw hat over the enamel, a watering can, and a trowel at its hip
        g = np.array([[(r * math.cos(q), 0.985 + low + y + 0.014 * math.sin(3 * q + 1) * (r - 0.15) / 0.17, r * math.sin(q)) for q in np.linspace(0, 2 * math.pi, 37)] for r, y in ((0.148, 0.045), (0.2, 0.03), (0.26, 0.012), (0.318, -0.012), (0.325, -0.018))])
        sheet(mesh, "wicker", g, 0.3)
        sheet(mesh, "wicker", g[:, ::-1], 0.3)
        lathe(mesh, "wicker", at(1.02), [(0.151, 0), (0.156, 0.01), (0.151, 0.045), (0.14, 0.05)], 28)
        can = brass if seated else arm_brass
        o = np.array((0.34, 0.0, 0.1) if seated else (-0.27, 0.27, 0.3))
        lathe(can, "copper", o, [(0, 0), (0.085, 0), (0.09, 0.015), (0.08, 0.15), (0.086, 0.158), (0.06, 0.165), (0.05, 0.15), (0, 0.14)], 20)
        tube(can, "copper", [o + (0, 0.03, 0.07), o + (0, 0.09, 0.16), o + (0, 0.2, 0.26)], [0.018, 0.013, 0.011], 8, 0.3, 1)
        ball(can, "copper", o + (0, 0.21, 0.27), 0.03, 0.7, 12)
        tube(can, "copper", [o + (0, 0.15 + 0.12 * math.sin(q), -0.075 * math.cos(q)) for q in np.linspace(0, math.pi, 11)], [0.009] * 11, 6, 0.3, 1)
        box(mesh, "handle", (0.215, 0.5 + low, -0.02), (0.024, 0.09, 0.024), rng=rng)
        box(mesh, "iron", (0.215, 0.4 + low, -0.02), (0.012, 0.12, 0.06), rng=rng)
    for m in (arm, arm_brass):
        for part in m.parts.values(): part[0] = [(p - PIVOT).astype(np.float32) for p in part[0]]
    return (mesh, brass, glass), (arm, arm_brass, None)


def build(out, tex):
    def maps(name, color=(1, 1, 1)): return {**{k: f"{tex}/{name}_{k}.jpg" for k in ("albedo", "normal", "arm")}, "color": list(color)}
    from house import TILES
    mats = {"beam": maps("wood", (0.92, 0.84, 0.74)), "plank": maps("wood", (0.8, 0.68, 0.56)), "post": maps("wood", (0.72, 0.42, 0.26)), "handle": maps("wood", (1.05, 0.82, 0.58)), "wet": maps("wood", (0.46, 0.38, 0.31)), "trunk": maps("bark", (1.25, 1.1, 0.92)),
        "cut": maps("wood", (1.2, 1.0, 0.8)), "bark": maps("plates", (1.5, 1.4, 1.3)), "end": {"albedo": f"{tex}/log_end_albedo.jpg"}, "wicker": maps("wood", (0.86, 0.66, 0.42)), "rope": maps("wood", (1.1, 0.96, 0.74)),
        "cord": maps("earth", (0.42, 0.2, 0.17)), "brick": maps("clay", (0.78, 0.86, 0.84)), "earth": maps("earth", (0.95, 0.8, 0.64)), "iron": maps("earth", (0.34, 0.33, 0.34)), "leather": maps("clay", (0.5, 0.3, 0.17)),
        "stone": maps("sawn", (1.05, 0.96, 0.84)), "stone_grey": maps("sawn", (0.88, 0.83, 0.76)), "stone_warm": maps("sawn", (1.02, 0.86, 0.68)), "dial": {"color": [0.5, 0.43, 0.31], "roughness": 0.6},
        "flag_stone": maps("sawn", (1.75, 1.36, 0.92)), "flag_stone_grey": maps("sawn", (1.45, 1.16, 0.84)), "flag_stone_warm": maps("sawn", (1.7, 1.24, 0.78)), "black": {"color": [0.02, 0.016, 0.012]},
        **{k: maps("clay", (v[0] * 0.95, v[1] * 1.3, v[2] * 1.5)) for k, v in TILES.items()}}
    mats["clay_cloth"] = maps("earth", (1.25, 0.86, 0.66))
    mats["wick"] = {"color": [0.8, 0.42, 0.12], "roughness": 0.4, "emissive": [2.0, 0.85, 0.2]}
    plain = {"glass": {"color": [0.8, 0.3, 0.06], "roughness": 0.4, "emissive": [1.0, 0.27, 0.035]}, "amber": {"color": [0.6, 0.2, 0.05], "roughness": 0.18, "emissive": [0.22, 0.06, 0.01]}, "teal": {"color": [0.03, 0.17, 0.15], "roughness": 0.2, "emissive": [0.0, 0.03, 0.025]},
        "brass": {**maps("brass", (1.0, 0.48, 0.16)), "metallic": 1}, "copper": {**maps("brass", (0.84, 0.32, 0.14)), "metallic": 1}, "water": {"color": [0.1, 0.24, 0.23], "roughness": 0.3}, "foam": {"color": [0.13, 0.19, 0.2], "roughness": 0.55}}
    count = {}

    def save(name, mesh, materials=mats, split=()):
        """A model file; the parts of `split` in files of their own (a metal's picture is one with its shine)."""
        for part in split:
            one = Mesh()
            one.parts = {part: mesh.parts[part]}
            one.save(out / f"{name}_{part}.gltf", materials)
        if not split: mesh.save(out / f"{name}.gltf", materials)
        count[name] = count.get(name, 0) + mesh.triangles()
    mesh, brass, glass, leaves = frame()
    save("station", mesh); save("station", brass, plain, ("brass", "copper")); save("station_glass", glass, plain)
    save("station_ivy", leaves, {"leaves": {"albedo": f"{tex}/card_ivy.png", "cutout": True}})
    for name, (mesh, brass, glass) in (("station_shop", shop()), ("station_stores", stores())):
        save(name, mesh); save(name, brass, plain, tuple(brass.parts)); save(f"{name}_glass", glass, plain)
    mesh, brass = slab()
    save("station_slab", mesh); save("station_slab", brass, plain, ("copper",))
    save("station_flags", flags()); save("station_stool", stool()); save("station_cart", cart()); save("station_wheel", water_wheel())
    mesh, water = wheel_frame()
    save("station_race", mesh); save("station_race_water", water, plain)
    dim = {**plain, "glass": {**plain["glass"], "emissive": [1.3, 0.7, 0.28]}}
    for trade, color in (("", (1, 1, 1)), *TRADES.items()):
        own = {**mats, "enamel": {"color": [c * 0.5 for c in color], "roughness": 0.45}, "scarf": maps("earth", tuple(c * 1.5 for c in color))}
        for seated in (False, True):
            if not trade and not seated: continue
            name = "bot" + (f"_{trade}" if trade else "") + ("_seated" if seated else "")
            (mesh, brass, glass), (arm, arm_brass, _) = automaton(trade, seated)
            save(name, mesh, own); save(name, brass, plain, ("brass", "copper")); save(f"{name}_glass", glass, dim)
            if seated: continue
            save(f"{name}_arm_brass", arm_brass, plain)
            if arm.parts: save(f"{name}_arm", arm, own)
    return count
