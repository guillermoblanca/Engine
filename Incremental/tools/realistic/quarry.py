"""The stone quarry's pieces: the benches cut in its east wall, dressed blocks in stacks and loose, cones of gravel, the block being worked on its skids,
the wheelbarrow, the trough the stone goes down, the crates and the brass mason. Metres, y up, the front toward +z."""
import math
import numpy as np
from gltfio import Mesh
from house import UP, box, lathe, pole
from mine import basket, cask, crate, lump, miner, noise, ruffle, sheet, timber, tool, turned
from plants import tube, unit
from props import cube_sphere

STEP, RISE, LONG = 1.45, 1.05, (13.6, 13.2, 12.0, 10.4)   # the benches: how far each lies behind the one under it, how high, and their lengths


def bench(mesh, long, back, foot, seed, shift=0.0):
    """One bench: its sawn face (blocks taken out here and there, joints between them), its worn brink and its floor, turning back into the hill at both ends."""
    rng = np.random.default_rng(seed)
    turn, half = 2.3, long / 2
    plan = [(-half, -turn + 0.1 * i) for i in range(23)] + [(x, 0.0) for x in np.linspace(-half, half, int(long / 0.085))] + [(half, -0.1 * i) for i in range(24)]
    plan = np.array(plan)
    side = np.where(np.arange(len(plan)) < 23, -1, np.where(np.arange(len(plan)) >= len(plan) - 24, 1, 0))
    out = np.stack([side, side == 0], 1).astype(float)
    k = np.ones(5) / 5
    out = np.stack([np.convolve(np.pad(out[:, i], 2, "edge"), k, "valid") for i in range(2)], 1)
    out /= np.linalg.norm(out, axis=1, keepdims=True)
    # the blocks along it: each its own depth and brink; now and then the upper half of one is gone
    run = np.concatenate([[0], np.cumsum(np.linalg.norm(np.diff(plan, axis=0), axis=1))])
    cuts = [0.0]
    while cuts[-1] < run[-1]: cuts.append(cuts[-1] + rng.uniform(1.0, 2.6))
    own = np.searchsorted(cuts, run, "right") - 1
    depth, low, notch = rng.normal(0, 0.05, len(cuts)), rng.uniform(-0.035, 0.03, len(cuts)), np.where(rng.uniform(size=len(cuts)) < 0.3, rng.uniform(0.16, 0.42, len(cuts)), 0.0)
    joint = np.min(np.abs(run[:, None] - np.array(cuts)), 1)
    rows = [("face", y) for y in (-0.35, -0.1, 0.03, 0.12, 0.24, 0.36, 0.47, 0.51, 0.55, 0.66, 0.78, 0.88, 0.96, 1.015)] + [("top", d) for d in (0.03, 0.09, 0.2, 0.4, 0.65, 0.95, 1.3, STEP + 0.12)]
    p = np.zeros((len(rows), len(plan), 3))
    for r, (part, value) in enumerate(rows):
        y = min(value, 1.0) * RISE if part == "face" else RISE
        into = depth[own] + 0.055 * (np.abs(value - 0.51) < 0.02 if part == "face" else 0) + 0.06 * np.exp(-(joint / 0.035) ** 2)
        if part == "face": into = into + notch[own] * (value > 0.53) + 0.07 * max(value - 0.9, 0) / 0.1
        else: into = into + 0.07 + np.maximum(value, 0.02)
        p[r, :, 0], p[r, :, 2] = plan[:, 0] - out[:, 0] * into, plan[:, 1] - out[:, 1] * into
        p[r, :, 1] = foot + y + (low[own] if y > 0.5 * RISE else 0) - (0.02 if part == "top" and value < 0.05 else 0)
        if part == "top": p[r, :, 1] -= (notch[own] > 0) * (RISE * 0.47) * (value < notch[own] * 0.6)
    flat = p.reshape(-1, 3)
    rough = (0.035 * noise(flat, 1.1, seed + 1) + 0.018 * noise(flat, 0.35, seed + 2)).reshape(p.shape[:2])
    brink = np.array([0.4 + 1.6 * math.exp(-((v - 0.98) / 0.08) ** 2) if part == "face" else 1.0 * math.exp(-v / 0.12) + 0.25 for part, v in rows])
    p[..., 0] += out[:, 0] * rough * brink[:, None]
    p[..., 2] += out[:, 1] * rough * brink[:, None]
    p[..., 1] += rough * np.array([0.0 if part == "face" and v < 0.9 else 0.8 for part, v in rows])[:, None]
    p[..., 0] += shift
    p[..., 2] -= back
    sheet(mesh, "sawn", p, 2.6)


def benches():
    """The four benches of the wall, with what has fallen from them lying at their feet."""
    mesh, rng = Mesh(), np.random.default_rng(41)
    for i, long in enumerate(LONG): bench(mesh, long, STEP * i, RISE * i, 50 + i, -0.35 * i)
    for _ in range(150):
        i = rng.integers(4)
        x, z = rng.uniform(-LONG[i] / 2, LONG[i] / 2) - 0.35 * i, abs(rng.normal(0, 0.28))
        k = rng.uniform(0.03, 0.07) if rng.uniform() < 0.8 else rng.uniform(0.09, 0.2)
        lump(mesh, ("sawn", "pale")[rng.integers(2)], (x, RISE * i + k * 0.4, -STEP * i + 0.12 + min(z, 1.2)), k, rng, 2 if k < 0.08 else 3)
    for x, i in ((-3.4, 0), (1.2, 1), (3.9, 2), (-1.6, 3)): ashlar(mesh, (x, RISE * (i + 1) + 0.24, -STEP * i - 0.75), (0.42, 0.24, 0.3), rng.uniform(-0.5, 0.5), rng)
    return mesh


def ashlar(mesh, at, half, yaw, rng, worn=0.09, k=4, tilt=0.0, material="sawn"):
    """A dressed block: flat faces a little hollow, broken arrises and corners."""
    q, idx = cube_sphere(k)
    round_ = q / np.linalg.norm(q, axis=1, keepdims=True)
    e = worn * rng.uniform(0.7, 1.4)
    p = q * (1 - e) + round_ * e * 1.2
    for _ in range(3):   # (a corner or an edge knocked off)
        d, h = unit(rng.choice([-1, 0, 1, -1, 1], 3) + rng.normal(0, 0.2, 3)), rng.uniform(1.27, 1.55)
        p = p - np.clip(p @ d - h, 0, None)[:, None] * d
    half = np.asarray(half, float)
    p = p * half
    p = p + round_ * (0.02 * noise(p + rng.uniform(0, 9, 3), 0.4, int(rng.integers(10 ** 6))))[:, None]
    c, s, ct, st = math.cos(yaw), math.sin(yaw), math.cos(tilt), math.sin(tilt)
    turn = np.array([[c, 0, s], [0, 1, 0], [-s, 0, c]]) @ np.array([[ct, -st, 0], [st, ct, 0], [0, 0, 1]])
    n = np.zeros_like(p)
    tri = idx.reshape(-1, 3)
    f = np.cross(p[tri[:, 1]] - p[tri[:, 0]], p[tri[:, 2]] - p[tri[:, 0]])
    for m in range(3): np.add.at(n, tri[:, m], f)
    axis = np.repeat(np.arange(3), 2 * (k + 1) ** 2)
    every = np.arange(len(p))
    uv = np.stack([p[every, np.where(axis == 0, 2, 0)], p[every, np.where(axis == 1, 2, 1)]], 1) / 1.5 + rng.uniform(0, 1, 2)
    mesh.add(material, p @ turn.T + np.asarray(at, float), n @ turn.T + 1e-9, uv, idx)


def stack(seed, wide, deep, tall, half=(0.24, 0.14, 0.17)):
    """Dressed blocks piled in courses, the upper ones partly used, and a few let fall beside it."""
    mesh, rng = Mesh(), np.random.default_rng(seed)
    h = np.array(half)
    top = rng.integers(max(tall - 2, 1), tall + 1, (wide, deep))
    top[rng.integers(wide), rng.integers(deep)] = tall
    for j in range(tall):
        for a in range(wide):
            for b in range(deep):
                if top[a, b] <= j: continue
                own = h * rng.uniform(0.88, 1.04, 3) * [1, 1, 1]
                own[1] = h[1] * rng.uniform(0.96, 1.02)
                ashlar(mesh, ((a - (wide - 1) / 2) * 2.06 * h[0] + rng.normal(0, 0.018) + 0.08 * (j % 2), h[1] + 2 * h[1] * j, (b - (deep - 1) / 2) * 2.06 * h[2] + rng.normal(0, 0.018)), own, rng.normal(0, 0.05), rng, 0.12, 3)
    for _ in range(4):
        a, r = rng.uniform(0, 6.28), 1.0
        x, z = math.cos(a) * (wide * h[0] + 0.32), math.sin(a) * (deep * h[2] + 0.32)
        ashlar(mesh, (x, h[1] * 0.85, z), h * rng.uniform(0.8, 1.0), rng.uniform(0, 3.1), rng, 0.13, 3, rng.normal(0, 0.12))
    for _ in range(26): lump(mesh, "pale", (rng.normal(0, wide * h[0]), 0.012, rng.normal(0, deep * h[2] + 0.2)), rng.uniform(0.02, 0.06), rng, 2)
    return mesh


def waste(seed, reach, tall, count):
    """A pile of broken stone, blocks spoilt among it."""
    mesh, rng = Mesh(), np.random.default_rng(seed)
    for i in range(count):
        a, r = rng.uniform(0, 6.28), math.sqrt(rng.uniform())
        k = rng.uniform(0.1, 0.19) if i < count // 5 else rng.uniform(0.04, 0.1)
        y = tall * max(1 - r, 0) ** 0.9
        lump(mesh, "sawn" if rng.uniform() < 0.6 else "pale", (reach * r * math.cos(a), y * rng.uniform(0.7, 1) + k * 0.4, reach * 0.8 * r * math.sin(a)), k, rng, 3 if k > 0.12 else 2)
    for _ in range(5):
        a, r = rng.uniform(0, 6.28), rng.uniform(0.3, 0.9)
        ashlar(mesh, (reach * r * math.cos(a), tall * (1 - r) * 0.9 + 0.1, reach * 0.8 * r * math.sin(a)), np.array([0.2, 0.12, 0.15]) * rng.uniform(0.8, 1.1), rng.uniform(0, 3), rng, 0.14, 3, rng.normal(0, 0.35))
    return mesh


def cone(seed=70, reach=1.25, tall=0.95):
    """A cone of gravel: a skin of stones on a smooth heap, the bigger ones rolled to its foot."""
    mesh, rng = Mesh(), np.random.default_rng(seed)
    a, r = np.meshgrid(np.linspace(0, 2 * math.pi, 40), np.linspace(0, 1.12, 14))
    p = np.stack([reach * r * np.cos(a), tall * (1 - np.sqrt(r * r + 0.006)), reach * r * np.sin(a)], 2)
    p[..., 1] += 0.03 * noise(p.reshape(-1, 3), 0.7, seed).reshape(r.shape) * (r > 0.02)
    p[:, -1] = p[:, 0]
    sheet(mesh, "gravel", p, 0.8)
    for i in range(620):
        b, q = rng.uniform(0, 6.28), math.sqrt(rng.uniform()) * 1.05
        k = rng.uniform(0.016, 0.034) + 0.028 * (q > 0.85) * rng.uniform()
        lump(mesh, ("pale", "gravel", "sawn")[rng.integers(3)], (reach * q * math.cos(b), tall * max(1 - math.sqrt(q * q + 0.006), -0.05) + k * 0.35 + 0.01, reach * q * math.sin(b)), k, rng, 2)
    return mesh


def worked():
    """The big block on its skids, its top half dressed, chips all round; behind it a second one with the tools leant on it."""
    mesh, rng = Mesh(), np.random.default_rng(71)
    for x in (-0.45, 0.42): timber(mesh, (x, 0.09, -0.62), (x + 0.04, 0.09, 0.66), 0.17, 0.17, rng, (1, 0, 0))
    timber(mesh, (-0.9, 0.23, 0.32), (0.92, 0.23, 0.36), 0.13, 0.11, rng, (0, 1, 0))
    timber(mesh, (-0.95, 0.23, -0.34), (0.88, 0.23, -0.3), 0.13, 0.11, rng, (0, 1, 0))
    ashlar(mesh, (0, 0.72, 0), (0.78, 0.44, 0.5), 0.05, rng, 0.05, 9)
    for i in range(5): timber(mesh, (0.95 + 0.05 * i, 0.05 + 0.02 * (i % 2), -0.5 + 0.2 * i), (1.7 + 0.1 * (i % 3), 0.05, -0.35 + 0.18 * i), 0.09, 0.07, rng, (0, 1, 0), "plank")
    ashlar(mesh, (-2.35, 0.49, -0.35), (0.58, 0.51, 0.44), -0.12, rng, 0.05, 8)
    tool(mesh, "pick", (-2.5, 0, 0.55), (-2.35, 1.2, 0.13), rng)
    tool(mesh, "pick", (-2.15, 0, 0.6), (-2.0, 1.25, 0.14), rng)
    sledge(mesh, (-1.82, 0.0, 0.42), (-1.75, 0.92, 0.0), rng)
    pole(mesh, (-2.75, 0, 0.4), (-2.72, 0.8, 0.12), 0.012, 3, 0, 6, "iron")
    for i in range(230):
        x, z = rng.normal(-0.2, 1.05), rng.normal(0.35, 0.6)
        k = rng.uniform(0.012, 0.035) if i > 40 else rng.uniform(0.04, 0.085)
        lump(mesh, ("sawn", "pale")[i % 2], (x, k * 0.3, z), k, rng, 2)
    return mesh


def sledge(mesh, foot, head, rng):
    foot, head = np.asarray(foot, float), np.asarray(head, float)
    d = unit(head - foot)
    x = unit(np.cross(d, [0.3, 0, 1.0]))
    pole(mesh, foot, head, 0.018, 5, 0.06, 8, "handle")
    box(mesh, "iron", head - d * 0.05, (0.2, 0.085, 0.085), np.array([x, d, np.cross(x, d)]), rng=rng)


def slab():
    """A flat waste stone with a pick and a sledge left on it among the chips."""
    mesh, rng = Mesh(), np.random.default_rng(72)
    ashlar(mesh, (0, 0.13, 0), (0.95, 0.17, 0.62), 0.1, rng, 0.08, 8)
    pole(mesh, (-0.75, 0.33, 0.35), (0.3, 0.36, -0.18), 0.02, 3, 0.1, 8, "handle")
    pts = [np.array([0.3, 0.36, -0.18]) + np.array([0.18, 0, 0.35]) * t * 0.9 - np.array([0.09, 0.03, -0.045]) * t * t for t in np.linspace(-1, 1, 11)]
    tube(mesh, "iron", pts, [0.008 + 0.022 * (1 - abs(t)) ** 0.7 for t in np.linspace(-1, 1, 11)], 6, 0.3, 1)
    box(mesh, "iron", (0.62, 0.37, 0.12), (0.22, 0.12, 0.12), np.array([[0.9, 0, 0.43], [0, 1, 0], [-0.43, 0, 0.9]]), rng=rng)
    for _ in range(60): lump(mesh, ("sawn", "pale")[rng.integers(2)], (rng.normal(-0.1, 0.35), 0.31, rng.normal(0.05, 0.22)), rng.uniform(0.012, 0.045), rng, 2)
    return mesh


def barrow():
    """A wooden wheelbarrow heaped with rubble, its wheel toward +z."""
    mesh, rng = Mesh(), np.random.default_rng(73)
    for s in (-1, 1): timber(mesh, (s * 0.33, 0.62, -1.02), (s * 0.16, 0.3, 0.72), 0.06, 0.07, rng, (1, 0, 0), "plank")
    for s in (-1, 1):
        timber(mesh, (s * 0.3, 0.52, -0.38), (s * 0.36, 0.0, -0.46), 0.06, 0.06, rng, (1, 0, 0), "plank")
        a = np.array([s, 0.0, 0.0])
        lean = unit(np.array([s * 0.5, 0.86, 0.0]))
        for k in range(3): box(mesh, "plank", (s * (0.3 + 0.065 * k), 0.56 + 0.115 * k, -0.02), (1.02 + 0.08 * k, 0.125, 0.03), np.array([[0, -0.12, 0.99], lean, np.cross([0, -0.12, 0.99], lean)]), rng=rng)
    for k in range(3):
        for z, t in ((-0.5, -0.35), (0.46, 0.45)):
            up = unit(np.array([0, 0.86, t]))
            box(mesh, "plank", (0, 0.55 + 0.115 * k - 0.05 * (z > 0), z + t * 0.13 * k), (0.62 + 0.13 * k, 0.125, 0.03), np.array([[1, 0, 0], up, np.cross([1.0, 0, 0], up)]), rng=rng)
    box(mesh, "plank", (0, 0.5, -0.02), (0.6, 0.03, 0.98), np.array([[1, 0, 0], [0, 0.99, 0.12], [0, -0.12, 0.99]]), rng=rng)
    c = np.array([0, 0.24, 0.72])   # the wheel, across x
    ring = [c + 0.215 * np.array([0, math.cos(a), math.sin(a)]) for a in np.linspace(0, 2 * math.pi, 25)]
    for x in (-0.022, 0.022): tube(mesh, "plank", [q + [x, 0, 0] for q in ring], [0.032] * 25, 6, 0.4, 2)
    tube(mesh, "iron", [c + (q - c) * 1.12 for q in ring], [0.014] * 25, 5, 0.4, 3)
    for k in range(6):
        a = math.pi * k / 3
        pole(mesh, c, c + 0.21 * np.array([0, math.cos(a), math.sin(a)]), 0.018, k, 0, 6, "plank")
    pole(mesh, c - [0.17, 0, 0], c + [0.17, 0, 0], 0.025, 9, 0, 8, "iron")
    for i in range(110):
        a, r = rng.uniform(0, 6.28), math.sqrt(rng.uniform())
        k = rng.uniform(0.04, 0.085) if i > 12 else rng.uniform(0.1, 0.16)
        lump(mesh, ("sawn", "pale")[i % 2], (0.36 * r * math.cos(a), 0.68 + 0.26 * (1 - r) + 0.03 * rng.uniform(), 0.5 * r * math.sin(a)), k, rng, 2)
    return mesh


TROUGH, DROP = 12.4, 2.1


def trough():
    """The plank channel the stone slides down: from the origin along +x, DROP lower at its far end, stones lying in it, short props under it."""
    mesh, rng = Mesh(), np.random.default_rng(74)
    d = unit(np.array([TROUGH, -DROP, 0]))
    up, z, run = np.cross([0, 0, 1.0], d), np.array([0, 0, 1.0]), math.hypot(TROUGH, DROP)
    axes = np.array([d, up, z])
    for i in range(6):
        m = run / 6
        c = d * m * (i + 0.5) + up * 0.015 * (i % 2)
        for t in (-0.16, 0.16): box(mesh, "beam", c + z * t, (m + 0.2, 0.06, 0.31), axes, rng=rng)
        for s in (-1, 1): box(mesh, "beam", c + up * 0.17 + z * s * 0.33, (m + 0.2, 0.3, 0.06), axes, rng=rng)
        for e in (0.15, 0.65):
            q = d * m * (i + e)
            box(mesh, "beam", q - up * 0.07, (0.12, 0.1, 0.86), axes, rng=rng)
            for s in (-1, 1): box(mesh, "beam", q + up * 0.1 + z * s * 0.39, (0.1, 0.42, 0.07), axes, rng=rng)
    for i in range(70):
        k = rng.uniform(0.04, 0.09) if i > 22 else rng.uniform(0.1, 0.17)
        lump(mesh, ("sawn", "pale")[i % 2], d * run * rng.beta(1.4, 1.0) + up * (0.03 + k * 0.7) + z * rng.uniform(-0.2, 0.2), k, rng, 2)
    for _ in range(50): lump(mesh, ("sawn", "pale")[rng.integers(2)], d * run + [abs(rng.normal(0.25, 0.3)), rng.uniform(-0.1, 0.1), rng.normal(0, 0.35)], rng.uniform(0.05, 0.15), rng, 2)
    return mesh


def stores():
    """The tools' corner: three crates of tools, a cask with its rope, a sack on a beam."""
    mesh, rng = Mesh(), np.random.default_rng(75)
    for at, size, yaw in (((0, 0, 0), (1.35, 0.72, 0.85), 0.12), ((-1.75, 0, -0.75), (1.2, 0.66, 0.8), -0.2), ((-0.35, 0, -1.75), (1.0, 0.5, 0.75), 0.25)):
        put = crate(mesh, at, size, yaw, rng, 4)
        for k in range(12): lump(mesh, "pale", put(rng.uniform(-0.45, 0.45) * size[0] * 0.8, size[1] * 0.45, rng.uniform(-0.4, 0.4) * size[2] * 0.8), rng.uniform(0.05, 0.11), rng, 2)
        for k in range(4):
            a, b = put(rng.uniform(-0.3, 0.1) * size[0], size[1] * 0.5, rng.uniform(-0.3, 0.3) * size[2]), put(rng.uniform(0.2, 0.42) * size[0], size[1] * rng.uniform(0.85, 1.25), rng.uniform(-0.3, 0.3) * size[2])
            if k == 0: sledge(mesh, a, b, rng)
            else: pole(mesh, a, b, 0.017, k, 0.05, 7, ("handle", "iron")[k % 2])
    cask(mesh, (-1.35, 0, 0.35), 0.3, 0.86)
    lathe(mesh, "plank", (-1.35, 0.8, 0.35), [(0.27, 0), (0, 0.002)], 16)
    c = np.array([-1.35, 0.0, 0.35])
    for h, r in ((0.86, 0.2), (0.03, 0.47)):
        n = 54
        tube(mesh, "rope", [c + [(r + 0.02 * math.sin(3 * a)) * math.cos(a), h + 0.012 * a / 6.28 + 0.01, (r + 0.02 * math.sin(3 * a)) * math.sin(a)] for a in np.linspace(0, 6.28 * 3, n)], [0.018] * n, 5, 0.2, 2)
    m = Mesh()
    lathe(m, "sack", (0, 0, 0), [(0, 0), (0.36, 0.0), (0.47, 0.1), (0.47, 0.32), (0.36, 0.56), (0.13, 0.68), (0.09, 0.72), (0.17, 0.84), (0.09, 0.82), (0, 0.76)], 26, 0.6)
    ruffle(m, "sack", 0.07)
    p, n, uv, idx, _ = m.parts["sack"]
    mesh.add("sack", np.concatenate(p) + [1.25, 0, -0.7], np.concatenate(n), np.concatenate(uv), np.concatenate(idx))
    tube(mesh, "rope", [np.array([1.25, 0.7, -0.7]) + [0.115 * math.cos(a), 0.01 * a / 6.28, 0.115 * math.sin(a)] for a in np.linspace(0, 12.56, 28)], [0.014] * 28, 5, 0.2, 2)
    timber(mesh, (0.75, 0.08, -1.35), (2.0, 0.08, -1.0), 0.2, 0.17, rng, (0, 1, 0))
    return mesh


def tray():
    """A low box of wedges and cord."""
    mesh, rng = Mesh(), np.random.default_rng(76)
    put = crate(mesh, (0, 0, 0), (1.0, 0.26, 0.62), 0.0, rng, 2)
    for k in range(9): box(mesh, "iron", put(rng.uniform(-0.38, 0.38), 0.07, rng.uniform(-0.2, 0.2)), (0.2, 0.035, 0.05), rng=rng)
    pole(mesh, put(-0.4, 0.12, -0.1), put(0.35, 0.2, 0.15), 0.017, 4, 0.1, 7, "handle")
    return mesh


def chips(seed=77, reach=4.0, count=420):
    """The floor of a quarry: gravel and broken stone trodden in, thicker in drifts."""
    mesh, rng = Mesh(), np.random.default_rng(seed)
    done = 0
    while done < count:
        q = rng.uniform(-reach, reach, 2)
        if np.linalg.norm(q) > reach or noise(np.array([[q[0], 0, q[1]]]), 2.6, seed)[0] < rng.uniform(-0.5, 0.7): continue
        k = rng.uniform(0.015, 0.045) if rng.uniform() < 0.9 else rng.uniform(0.06, 0.13)
        lump(mesh, ("sawn", "pale", "gravel")[rng.integers(3)], (q[0], k * 0.15, q[1]), k, rng, 2)
        done += 1
    return mesh


def build(out, tex):
    def maps(name, color=(1, 1, 1)): return {**{k: f"{tex}/{name}_{k}.jpg" for k in ("albedo", "normal", "arm")}, "color": list(color)}
    mats = {"sawn": maps("sawn", (1.22, 1.14, 1.0)), "pale": maps("sawn", (1.18, 1.1, 0.98)), "gravel": maps("stone", (1.15, 1.0, 0.78)), "beam": maps("wood", (0.92, 0.84, 0.74)), "plank": maps("wood", (0.8, 0.7, 0.6)),
        "handle": maps("wood", (1.05, 0.82, 0.58)), "iron": maps("earth", (0.34, 0.33, 0.34)), "rope": maps("wood", (1.1, 0.96, 0.74)), "sack": maps("earth", (1.15, 1.0, 0.8)), "wicker": maps("wood", (0.86, 0.66, 0.42)),
        "black": {"color": [0.02, 0.016, 0.012]}, "leather": maps("clay", (0.5, 0.3, 0.17))}
    plain = {"glass": {"color": [1.0, 0.62, 0.25], "roughness": 0.4, "emissive": [1.3, 0.7, 0.28]}, "brass": {**maps("brass", (0.95, 0.55, 0.17)), "metallic": 1}, "copper": {**maps("brass", (0.8, 0.36, 0.17)), "metallic": 1}}
    made = {"benches": benches(), "stack_0": stack(60, 3, 2, 4), "stack_1": stack(61, 2, 3, 3, (0.26, 0.15, 0.19)), "stack_2": stack(62, 4, 2, 3, (0.21, 0.13, 0.16)), "waste_0": waste(63, 0.95, 0.5, 330), "waste_1": waste(64, 1.3, 0.6, 420),
        "cone": cone(), "worked": worked(), "slab": slab(), "barrow": barrow(), "trough": trough(), "stores": stores(), "tray": tray(), "chips": chips(), "basket": basket("pale"), "basket_low": basket("pale", 0.62)}
    count = {}
    for name, mesh in made.items():
        mesh.save(out / f"quarry_{name}.gltf", mats)
        count[name] = mesh.triangles()
    mesh, brass, glass = miner(True)
    mesh.save(out / "mason.gltf", mats)
    for part in ("brass", "copper"):
        one = Mesh()
        one.parts = {part: brass.parts[part]}
        one.save(out / f"mason_{part}.gltf", plain)
    glass.save(out / "mason_glass.gltf", plain)
    return count
