"""The clay of the vega (clay.json): the old kiln in ruins and rebuilt, its fire, the small second chamber, the raw clay and the tiles beside it, the
clay wheel over the pit and the pipes of the garden. Metres, y up, the front toward +z."""
import math
import numpy as np
from gltfio import Mesh
from house import TILES, UP, box, lathe, pole
from mine import ball, noise, sheet, timber
from plants import tube, unit
from props import stone
from vega import card_at

LOW, HIGH, DOME = 1.18, 1.06, 2.35   # the kiln's radius at its foot and where the dome springs; the top of the dome
SPRING = 1.25


def radius(y):
    """The kiln's outside at a height."""
    if y <= SPRING: return LOW + (HIGH - LOW) * y / SPRING
    t = min((y - SPRING) / (DOME - SPRING), 1.0)
    return 0.30 + (HIGH - 0.30) * math.sqrt(max(1 - t ** 2.1, 0))


def in_mouth(a, y, wide=0.40, spring=0.62):
    """Whether the point at angle a (0 = the front) lies in the fire mouth: an arch."""
    x = LOW * math.sin(a)
    return math.cos(a) > 0 and abs(x) < wide and y < spring + math.sqrt(max(wide * wide - x * x, 0))


def at(a, r, y): return np.array([r * math.sin(a), y, r * math.cos(a)])


def frame(a, lean=0.0):
    """A brick's axes on the wall: along it, up it, out of it."""
    out = np.array([math.sin(a), 0, math.cos(a)])
    side = np.array([math.cos(a), 0, -math.sin(a)])
    up = unit(UP * math.cos(lean) - out * math.sin(lean))
    return np.array([side, up, np.cross(side, up)])


def kiln(ruined, seed=811):
    """The kiln: a drum of rough stone with an arched fire mouth of bricks, a dome of bricks daubed with clay and a short chimney. Ruined, the dome has
    fallen in and lies about it, and the ivy has it."""
    mesh, leaves, rng = Mesh(), Mesh(), np.random.default_rng(seed)

    def broken(a): return 1.42 + 0.34 * math.sin(a * 1.0 + 0.7) + 0.16 * math.sin(3.1 * a + 2.0) + 0.07 * math.sin(7.3 * a) if ruined else 99.0
    # the drum
    y = -0.2
    while y < SPRING:
        h, a = rng.uniform(0.17, 0.24), rng.uniform(0, 0.3)
        end = a + 2 * math.pi
        while a < end - 0.1:
            w = min(rng.uniform(0.24, 0.44) / LOW, end - a)
            m = a + w / 2
            if not in_mouth(math.remainder(m, 2 * math.pi), y + h / 2, 0.52) and y < broken(m): stone(mesh, at(m, radius(max(y, 0)) - 0.12, y + h / 2), np.array([w * LOW / 2 * 1.04, h / 2 * 1.08, 0.16]), rng, m, 3)
            a += w
        y += h * 0.94
    # the arch of the mouth: bricks on edge, and its jambs
    for i in range(15):
        t = math.pi * (i + 0.5) / 15
        c = np.array([0.45 * math.cos(t), 0.62 + 0.45 * math.sin(t), 0])
        z = math.sqrt(max((LOW + 0.03) ** 2 - c[0] ** 2, 0)) - 0.13
        d = np.array([math.cos(t), math.sin(t), 0])
        box(mesh, f"brick_{rng.integers(5)}", c + [0, 0, z], (0.18, 0.082, 0.34), np.array([d, [-d[1], d[0], 0], [0, 0, 1.0]]), 0.6, rng)
    for s in (-1, 1):
        for k in range(7): box(mesh, f"brick_{rng.integers(5)}", (s * (0.46 + 0.012 * (k % 2)), 0.045 + 0.088 * k, LOW - 0.21), (0.19, 0.078, 0.34), tile=0.6, rng=rng)
    # the inside: dark, with the fire's shelf
    ring = np.linspace(0, 2 * math.pi, 41)
    mesh.add("soot", *tube_inside(0.82, 0.02, 1.1, np.linspace(0.5, 2 * math.pi - 0.5, 35)))   # (open where the mouth is)
    mesh.add("soot", *tube_inside(0.82, 1.03, SPRING + 0.1, ring))
    lathe(mesh, "clay_lump" if ruined else "soot", (0, 0.02, 0), [(1.0, 0.0), (0, 0.001)], 24)
    if not ruined: lathe(mesh, "soot", (0, 1.04, 0), [(0, 0.0), (1.04, 0.001)], 24)
    for k in range(5): stone(mesh, np.array([0.16 * (k - 2) + rng.normal(0, 0.02), 0.03, LOW + 0.06 + rng.uniform(0, 0.06)]), np.array([0.09, 0.05, 0.12]), rng, 0, 3)
    # the dome: courses of bricks that close, daubed: bare where the daub has gone
    y, course = SPRING - 0.02, 0
    while y < DOME - 0.02:
        r = radius(y + 0.04)
        lean = math.atan2(radius(y) - radius(y + 0.09), 0.09)
        n = max(int(2 * math.pi * r / 0.23), 8)
        for k in range(n):
            a = 2 * math.pi * (k + 0.5 * (course % 2)) / n
            if y > broken(a) - 0.1 + rng.normal(0, 0.03): continue
            box(mesh, f"brick_{rng.integers(5)}", at(a, r - 0.075, y + 0.045), (2 * math.pi * r / n * 0.95, 0.078, 0.15), frame(a, lean + rng.normal(0, 0.02)), 0.6, rng)
        y += 0.088 * max(math.cos(lean), 0.35)
        course += 1
    if ruined:
        for k in range(46):   # what fell: about its foot, and inside it
            inside = k % 3 == 0
            a, r = rng.uniform(0, 6.28), rng.uniform(0, 0.8) if inside else LOW + rng.uniform(0.05, 0.75) ** 1.3
            if not inside and math.cos(a) > 0.8: a += 1.5
            q = frame(rng.uniform(0, 6.28), rng.normal(0, 0.5))
            box(mesh, f"brick_{rng.integers(5)}", at(a, r, 0.035 + (0.05 * (k % 2) if inside else 0)), (0.23, 0.075, 0.14), q, 0.6, rng)
        for k in range(9): stone(mesh, at(rng.uniform(1.0, 5.3), LOW + rng.uniform(0.15, 0.6), 0.05), np.array([rng.uniform(0.1, 0.19), rng.uniform(0.07, 0.12), rng.uniform(0.09, 0.15)]), rng, rng.uniform(0, 3), 3)
        for k in range(150):
            t = rng.uniform() ** 1.4
            a = 2.3 + rng.normal(0, 0.5) * (1 - 0.4 * t)
            y = min(0.05 + 1.65 * t, broken(a) + 0.05)
            card_at(leaves, at(a, radius(y) + 0.02, y), at(a, 1, 0), rng.uniform(0.2, 0.34), rng, rng.uniform(-0.7, 0.4))
        for k in range(24): card_at(leaves, at(rng.uniform(0.9, 5.4), LOW + rng.uniform(0.05, 0.3), 0.0), (rng.normal(0, 0.4), 1, rng.normal(0, 0.4)), rng.uniform(0.18, 0.3), rng, 0.8)
    else:
        n, rows = 72, 22
        a, y = np.meshgrid(np.linspace(0, 2 * math.pi, n), np.linspace(SPRING + 0.02, DOME + 0.012, rows))
        r = np.vectorize(radius)(y)
        p = np.stack([r * np.sin(a), y, r * np.cos(a)], 2)
        bump = noise(np.stack([np.cos(a), y * 1.4, np.sin(a)], 2).reshape(-1, 3), 0.8, 5).reshape(a.shape)
        thick = 0.016 + 0.022 * bump
        bare = np.where(bump < -0.38, -0.03, thick)
        out = np.stack([np.sin(a), 0.5 * (y - SPRING), np.cos(a)], 2)
        p = p + out / np.linalg.norm(out, axis=2, keepdims=True) * bare[..., None]
        p[:, -1] = p[:, 0]
        sheet(mesh, "daub", p, 1.1)
        for k in range(3):   # the chimney: rings of bricks, a slab on three stones
            for i in range(9):
                b = 2 * math.pi * (i + 0.5 * (k % 2)) / 9
                box(mesh, f"brick_{rng.integers(5)}", at(b, 0.23, DOME + 0.03 + 0.084 * k), (0.15, 0.078, 0.11), frame(b), 0.6, rng)
        lathe(mesh, "soot", (0, DOME + 0.2, 0), [(0.2, 0.0), (0, 0.001)], 14)
        # the peep holes, and the iron door leant by the mouth
        for b in (2.0, 4.1): lathe_out(mesh, "soot", at(b, radius(1.5) + 0.02, 1.5), at(b, 1, 0), 0.055)
        axes = np.array([[0.96, 0, -0.28], [0.07, 0.968, 0.24], [0.27, -0.25, 0.93]])
        box(mesh, "iron", (0.98, 0.46, 1.04), (0.78, 0.92, 0.025), axes, rng=rng)
        for s in (-1, 1): box(mesh, "iron", np.array([0.98, 0.46 + 0.28 * s, 1.04]) + axes[2] * 0.02, (0.76, 0.055, 0.025), axes, rng=rng)
        ball(mesh, "iron", np.array([0.98, 0.46, 1.04]) + axes[2] * 0.05 + axes[0] * 0.28, 0.03, 1, 8)
    return mesh, leaves


def tube_inside(r, low, high, ring):
    p, n, uv, idx = [], [], [], []
    for y in (low, high):
        for a in ring: p.append(at(a, r, y)); n.append(-at(a, 1, 0)); uv.append((a, y))
    c = len(ring)
    for k in range(c - 1): idx += [k, k + 1, k + c, k + 1, k + 1 + c, k + c, k, k + c, k + 1, k + 1, k + c, k + 1 + c]
    return p, n, uv, idx


def lathe_out(mesh, material, centre, d, r):
    d = unit(np.asarray(d, float))
    s = unit(np.cross(UP, d))
    ring = [centre + (s * math.cos(t) + UP * math.sin(t)) * r for t in np.linspace(0, 2 * math.pi, 15)[:-1]]
    mesh.add(material, [centre] + ring, [d] * 15, [(0, 0)] * 15, [i for k in range(14) for i in (0, k + 1, (k + 1) % 14 + 1)])


def fire():
    """What burns in it: logs and embers in the mouth, and tongues of flame."""
    mesh, rng = Mesh(), np.random.default_rng(821)
    for k in range(6): pole(mesh, (rng.uniform(-0.3, 0.3), 0.08 + 0.05 * (k % 3), 0.98), (rng.uniform(-0.25, 0.25), 0.14 + 0.05 * (k % 3), 0.2), 0.045, 40 + k, 0.2, 7, "char")
    for k in range(46): ball(mesh, "ember", (rng.normal(0, 0.18), 0.05 + abs(rng.normal(0, 0.05)), rng.uniform(0.35, 1.0)), rng.uniform(0.018, 0.04), 0.7, 6)
    for k in range(9):
        x, z, h = rng.normal(0, 0.15), rng.uniform(0.4, 0.86), rng.uniform(0.32, 0.72)
        t = np.linspace(0, 1, 9)
        w = 0.085 * np.sin(math.pi * np.clip(t * 0.8 + 0.2, 0, 1)) * (1 - t ** 3) + 0.004
        mid = x + 0.05 * np.sin(5 * t + k)
        for turn in (0.0, 1.57):
            c, s = math.cos(turn), math.sin(turn)
            g = np.array([[(mid[i] + c * w[i] * u, 0.1 + h * t[i], z + s * w[i] * u) for u in (-1, 0, 1)] for i in range(9)])
            sheet(mesh, "flame", g, 0.4)
            sheet(mesh, "flame", g[:, ::-1], 0.4)
    return mesh


def clay_heap():
    """Lumps of clay on a board, ready for the kiln."""
    mesh, rng = Mesh(), np.random.default_rng(831)
    for i in range(4): box(mesh, "plank", (0, 0.035, -0.3 + 0.2 * i), (1.0, 0.035, 0.185), rng=rng)
    for x in (-0.35, 0.35): box(mesh, "plank", (x, 0.01, 0), (0.09, 0.03, 0.78), rng=rng)
    for layer, (nx, nz) in enumerate(((5, 4), (4, 3), (3, 2))):
        for i in range(nx):
            for k in range(nz): stone(mesh, np.array([(i - (nx - 1) / 2) * 0.175 + rng.normal(0, 0.01), 0.115 + 0.115 * layer, (k - (nz - 1) / 2) * 0.17 + rng.normal(0, 0.01)]), np.array([0.088, 0.066, 0.082]) * rng.uniform(0.92, 1.08), rng, rng.uniform(0, 3), 3)
    mesh.parts = merged(mesh.parts, "clay_lump")
    return mesh


def merged(parts, name):
    """The stones' three colours as one part `name`."""
    from vega import joined
    keep = {k: v for k, v in parts.items() if not k.startswith("stone")}
    return {**keep, name: joined([parts[k] for k in parts if k.startswith("stone")])}


def loose_tile(mesh, a, b, across, out, r0, r1, rng, thick=0.013, sides=6):
    """A roof tile off the roof: seen from every side, so with its inside and its rim (house.barrel has only its back)."""
    material, off = f"tile_{rng.integers(5)}", rng.uniform(0, 1, 2)
    q = np.linspace(0, math.pi, sides + 1)
    d = np.outer(np.cos(q), across) + np.outer(np.sin(q), out)
    o0, o1, i0, i1 = a + d * r0, b + d * r1, a + d * (r0 - thick), b + d * (r1 - thick)
    along = unit(b - a)

    def strip(p, u, normals):
        k = len(p)
        idx = [i for j in range(k - 1) for i in (j, j + 1, k + j, j + 1, k + j + 1, k + j)]
        if np.dot(np.cross(p[1] - p[0], u[0] - p[0]), normals[0]) < 0: idx = [i for t in range(0, len(idx), 3) for i in (idx[t], idx[t + 2], idx[t + 1])]
        mesh.add(material, np.concatenate([p, u]), np.concatenate([normals, normals]), [off + (0.08 * j, v) for v in (0.0, float(np.linalg.norm(u[0] - p[0]))) for j in range(k)], idx)
    strip(o0, o1, d)
    strip(i0, i1, -d)
    strip(o0, i0, np.tile(-along, (sides + 1, 1)))
    strip(o1, i1, np.tile(along, (sides + 1, 1)))
    for e in (0, -1): strip(np.array([o0[e], o1[e]]), np.array([i0[e], i1[e]]), np.tile(-out, (2, 1)))


def tile_stack(rows=4):
    """Arab tiles stacked on edge, as they are kept: `rows` deep, two high."""
    mesh, rng = Mesh(), np.random.default_rng(841 + rows)
    for level in range(2):
        for r in range(rows):
            for i in range(11 - level):
                x = -0.45 + 0.085 * (i + 0.5 * level) + rng.normal(0, 0.004)
                z = (r - (rows - 1) / 2) * 0.2 + rng.normal(0, 0.006)
                foot = 0.012 + 0.40 * level
                tip = rng.normal(0.07, 0.02)
                a, b = np.array([x, foot, z]), np.array([x + tip, foot + 0.405, z])
                loose_tile(mesh, a, b, np.array([0, 0, 1.0]), np.array([1.0, 0, 0]), 0.088, 0.072, rng)
    return mesh


def wheel_frame():
    """What the clay wheel turns in: two trestles over the edge of the pit, a hopper board and a pile of what it lifts."""
    mesh, rng = Mesh(), np.random.default_rng(851)
    for s in (-1, 1):
        z = 0.36 * s
        for t in (-1, 1): timber(mesh, (0.62 * t, -0.25, z), (0.05 * t, 1.09, z), 0.1, 0.1, rng, (0, 0, 1))
        timber(mesh, (-0.42, 0.42, z), (0.42, 0.42, z), 0.08, 0.08, rng, (0, 1, 0))
        box(mesh, "beam", (0, 0.96, z), (0.26, 0.1, 0.13), rng=rng)
    d = unit(np.array([-0.95, -0.42, 0]))
    for s in (-1, 0, 1): box(mesh, "plank", (-1.2, 0.62, 0.15 * s), (1.15, 0.03, 0.145), np.array([d, np.cross([0, 0, 1.0], d), [0, 0, 1.0]]), rng=rng)
    for s in (-1, 1): box(mesh, "plank", np.array([-1.2, 0.67, 0.235 * s]), (1.15, 0.13, 0.028), np.array([d, np.cross([0, 0, 1.0], d), [0, 0, 1.0]]), rng=rng)
    timber(mesh, (-1.52, -0.2, 0), (-1.5, 0.46, 0), 0.08, 0.3, rng, (0, 0, 1))
    for k in range(34):
        a, r = rng.uniform(0, 6.28), 0.42 * rng.uniform() ** 0.6
        stone(mesh, np.array([-1.98 + r * math.cos(a), 0.05 + 0.3 * (0.42 - r) / 0.42, r * math.sin(a)]), np.array([0.085, 0.06, 0.08]) * rng.uniform(0.8, 1.3), rng, a, 3)
    mesh.parts = merged(mesh.parts, "clay_lump")
    return mesh


def wheel():
    """The wheel itself, its axle along z through the origin: rims, spokes and clay pots tied to them."""
    mesh, rng, r, n = Mesh(), np.random.default_rng(861), 0.80, 12
    for s in (-1, 1):
        for k in range(n):
            a = 2 * math.pi * (k + 0.5) / n
            d, t = np.array([math.cos(a), math.sin(a), 0]), np.array([-math.sin(a), math.cos(a), 0])
            box(mesh, "wet", d * (r - 0.06) + [0, 0, 0.17 * s], (2 * math.pi * r / n * 0.95, 0.12, 0.04), np.array([t, d, [0, 0, 1.0]]), rng=rng)
        for k in range(6):
            a = 2 * math.pi * k / 6
            d = np.array([math.cos(a), math.sin(a), 0])
            timber(mesh, d * 0.05 + [0, 0, 0.15 * s], d * (r - 0.08) + [0, 0, 0.15 * s], 0.06, 0.045, rng, (0, 0, 1), "wet")
    for k in range(n):
        a = 2 * math.pi * k / n
        d, t = np.array([math.cos(a), math.sin(a), 0]), np.array([-math.sin(a), math.cos(a), 0])
        box(mesh, "wet", d * (r - 0.02), (0.05, 0.05, 0.36), np.array([t, d, [0, 0, 1.0]]), rng=rng)
        # a pot along the rim, its mouth forward
        ring = [(0.03, -0.12), (0.075, -0.1), (0.1, -0.02), (0.092, 0.06), (0.062, 0.1), (0.076, 0.13), (0.06, 0.128), (0.05, 0.09), (0, 0.03)]
        o = d * (r + 0.075)
        side = np.array([0, 0, 1.0])
        g = np.array([[o + t * y + (d * math.cos(q) + side * math.sin(q)) * q_r for q in np.linspace(0, 2 * math.pi, 15)] for q_r, y in ring])
        sheet(mesh, f"tile_{k % 5}", g[::-1], 0.5)
        sheet(mesh, f"tile_{k % 5}", g, 0.5)
        tube(mesh, "rope", [o + t * 0.08 + (d * math.cos(q) + side * math.sin(q)) * 0.078 for q in np.linspace(0, 2 * math.pi, 11)], [0.009] * 11, 5, 0.3, k)
    pole(mesh, (0, 0, -0.5), (0, 0, 0.5), 0.055, 3, 0.02, 10, "wet")
    return mesh


def pipes(long=14.4):
    """The pipes of the garden, along z: fired clay, each let into the next, half in the earth, with a spout to each bed (four, 4 m apart)."""
    mesh, rng = Mesh(), np.random.default_rng(871)
    n, step = int(long / 0.45), 0.45
    for k in range(n):
        z = -long / 2 + step * k
        x = 0.012 * math.sin(1.7 * k) + rng.normal(0, 0.004)
        prof = [(0.062, 0.0), (0.066, 0.36), (0.07, 0.37), (0.088, 0.385), (0.09, 0.455), (0.078, 0.462), (0.05, 0.45)]
        g = np.array([[(x + r * math.cos(q), 0.045 + r * math.sin(q), z + y) for q in np.linspace(0, 2 * math.pi, 13)] for r, y in prof])
        sheet(mesh, f"tile_{rng.integers(5)}", g, 0.6)
    for b in (-6, -2, 2, 6):
        g = np.array([[(0.03 + y, 0.07 + r * math.sin(q) - 0.05 * y, b + r * math.cos(q)) for q in np.linspace(0, 2 * math.pi, 11)] for r, y in ((0.05, 0.0), (0.044, 0.34), (0.052, 0.36), (0.052, 0.4), (0.038, 0.4), (0.03, 0.3))])
        sheet(mesh, f"tile_{rng.integers(5)}", g[::-1], 0.6)
        sheet(mesh, f"tile_{rng.integers(5)}", g, 0.6)
        stone(mesh, np.array([0.4, 0.0, b + 0.02]), np.array([0.09, 0.05, 0.1]), rng, 0, 3)
    return mesh


def scaled(mesh, k):
    for part in mesh.parts.values():
        part[0] = [(np.asarray(p) * k).astype(np.float32) for p in part[0]]
        part[2] = [np.asarray(uv) * k for uv in part[2]]
    return mesh


def build(out, tex):
    def maps(name, color=(1, 1, 1), **more): return {**{k: f"{tex}/{name}_{k}.jpg" for k in ("albedo", "normal", "arm")}, "color": list(color), **more}
    mats = {"beam": maps("wood", (0.92, 0.84, 0.74)), "plank": maps("wood", (0.8, 0.68, 0.56)), "wet": maps("wood", (0.46, 0.38, 0.31)), "bark": maps("bark", (1.0, 0.92, 0.8)), "char": maps("bark", (0.16, 0.13, 0.11)),
        "rope": maps("wood", (1.0, 0.86, 0.62)), "iron": maps("earth", (0.34, 0.33, 0.34)), "clay_lump": maps("earth", (1.0, 0.62, 0.42)), "daub": maps("plaster", (0.50, 0.33, 0.215)), **{f"brick_{i}": maps("clay", c) for i, c in enumerate(((0.80, 0.90, 0.92), (0.66, 0.70, 0.70), (0.86, 1.02, 1.02), (0.56, 0.52, 0.50), (0.74, 0.80, 0.74)))},
        "soot": {"color": [0.022, 0.018, 0.015], "roughness": 0.95}, "stone": maps("stone"), "stone_grey": maps("stone", (0.74, 0.74, 0.74)), "stone_warm": maps("stone", (0.92, 0.8, 0.64)),
        "ember": {"color": [0.5, 0.12, 0.02], "roughness": 0.8, "emissive": [3.0, 0.6, 0.07]}, "flame": {"color": [0.7, 0.3, 0.05], "roughness": 0.9, "emissive": [3.4, 1.0, 0.16]},
        "leaves": {"albedo": f"{tex}/card_ivy.png", "cutout": True}, **{k: maps("clay", v) for k, v in TILES.items()}}
    count = {}

    def save(name, mesh):
        mesh.save(out / f"{name}.gltf", mats)
        count[name] = mesh.triangles()
    mesh, leaves = kiln(True)
    save("kiln_ruin", mesh); save("kiln_ruin_leaves", leaves)
    save("kiln", kiln(False)[0])
    save("kiln_small", scaled(kiln(False, 813)[0], 0.72))
    save("kiln_fire", fire())
    save("clay_heap", clay_heap())
    for i, rows in enumerate((1, 2, 4)): save(f"tile_stack_{i}", tile_stack(rows))
    save("clay_wheel_frame", wheel_frame()); save("clay_wheel", wheel())
    save("clay_pipes", pipes())
    return count
