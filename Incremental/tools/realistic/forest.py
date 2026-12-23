"""The forest's and the sawmill's pieces made here: logs with sawn ends, stumps (one that sprouts), saplings between stakes, the bench with its tools,
planks leant to season, a chopping block, and the litter of cones and chips on the ground."""
import math
import numpy as np
from gltfio import Mesh
from house import box, lathe, pole, UP
from plants import quad, tube, unit


def disc(mesh, material, at, facing, radius, turn=0.0, sides=18, rim=None):
    """The sawn end of a log: a disc with the whole picture of the rings on it."""
    d = unit(np.asarray(facing, float))
    s = unit(np.cross(d, [0.31, 0.12, 0.94]))
    t = np.cross(d, s)
    ring = [(math.cos(q), math.sin(q)) for q in np.linspace(0, 2 * math.pi, sides, endpoint=False)]
    r = [1.0] * sides if rim is None else rim
    c, q = math.cos(turn), math.sin(turn)
    mesh.add(material, [at] + [np.asarray(at) + (s * x + t * y) * radius * k for (x, y), k in zip(ring, r)], [d] * (sides + 1),
        [(0.5, 0.5)] + [(0.5 + 0.485 * (x * c - y * q), 0.5 + 0.485 * (x * q + y * c)) for x, y in ring], [i for k in range(sides) for i in (0, 1 + k, 1 + (k + 1) % sides)])


def log(mesh, a, b, r0, r1, seed, sides=16):
    a, b, rng = np.asarray(a, float), np.asarray(b, float), np.random.default_rng(seed)
    pts = [a + (b - a) * t + (rng.normal(0, 0.012, 3) if 0 < t < 1 else 0) for t in np.linspace(0, 1, 6)]
    tube(mesh, "bark", pts, [r0 + (r1 - r0) * t for t in np.linspace(0, 1, 6)], sides, 1.0, seed)
    disc(mesh, "end", pts[0], a - b, r0 * 0.985, rng.uniform(0, 6))
    disc(mesh, "end", pts[-1], b - a, r1 * 0.985, rng.uniform(0, 6))


def log_stack(length=3.0, seed=3):
    """Seven logs, four on the ground and three in their hollows (the size of inc_log_stack), lying along z."""
    mesh, rng = Mesh(), np.random.default_rng(seed)
    r = 0.235
    for i, (x, y) in enumerate([((k - 1.5) * 0.49, 0.2) for k in range(4)] + [((k - 1) * 0.49, 0.2 + 0.42) for k in range(3)]):
        q, slip = r * rng.uniform(0.88, 1.02), rng.uniform(-0.14, 0.14)
        log(mesh, (x, y, -length / 2 + slip), (x + rng.normal(0, 0.015), y, length / 2 + slip), q, q * rng.uniform(0.9, 1.0), seed + 7 * i)
    return mesh


def stump(radius=0.25, height=0.42, seed=5, roots=5):
    """A sawn stump on its flared foot."""
    mesh, rng, sides = Mesh(), np.random.default_rng(seed), 22
    lobes = [rng.uniform(0, 6.28) for _ in range(2)]
    rows = [(-0.15, 1.5), (0.0, 1.34), (0.12, 1.12), (0.3, 1.02), (height, 0.98)]
    p, n, uv = [], [], []

    def edge(a, k): return radius * k * (1 + (k - 0.95) * 0.55 * math.cos(roots * a + lobes[0]) + 0.04 * math.sin(3 * a + lobes[1]))
    for y, k in rows:
        for i in range(sides + 1):
            a = 2 * math.pi * i / sides
            p.append((math.cos(a) * edge(a, k), y, math.sin(a) * edge(a, k)))
            n.append((math.cos(a), 0.25 * (k - 0.95) * 3, math.sin(a)))
            uv.append((round(2 * math.pi * radius / 0.9 + 0.5) * i / sides, -y / 0.9))
    idx = []
    for j in range(len(rows) - 1):
        for i in range(sides):
            a, b = j * (sides + 1) + i, (j + 1) * (sides + 1) + i
            idx += [a, b, a + 1, a + 1, b, b + 1]
    mesh.add("bark", p, n, uv, idx)
    top = Mesh()
    ring = [edge(2 * math.pi * i / sides, 0.98) for i in range(sides)]
    mesh.add("end", [(0, height, 0)] + [(math.cos(2 * math.pi * i / sides) * ring[i], height, math.sin(2 * math.pi * i / sides) * ring[i]) for i in range(sides)], [UP] * (sides + 1),
        [(0.5, 0.5)] + [(0.5 + 0.485 * math.cos(2 * math.pi * i / sides), 0.5 + 0.485 * math.sin(2 * math.pi * i / sides)) for i in range(sides)], [i for k in range(sides) for i in (0, 1 + (k + 1) % sides, 1 + k)])
    return mesh


def shoot(leaves, at, height, seed, cards=3, lean=0.05):
    """A young pine: its picture on crossed cards."""
    rng = np.random.default_rng(seed)
    turn = rng.uniform(0, math.pi)
    up = unit(UP + rng.normal(0, lean, 3))
    at = np.asarray(at, float)
    for k in range(cards):
        a = turn + math.pi * k / cards
        quad(leaves, "leaves", at, up, np.array([math.cos(a), 0, math.sin(a)]), height * 0.86, height, lambda q: unit((q - at) * np.array([1.3, 0.0, 1.3]) + np.array([0, 0.55 * height, 0])))


def mound(mesh, radius, height, seed):
    """Turned earth heaped round a plant."""
    rng, sides = np.random.default_rng(seed), 14
    p, n, uv = [(0, height, 0)], [UP], [(0, 0)]
    for j, (k, y) in enumerate(((0.4, 0.8), (0.75, 0.35), (1.0, -0.12))):
        for i in range(sides):
            a = 2 * math.pi * i / sides
            r = radius * k * rng.uniform(0.88, 1.12)
            p.append((math.cos(a) * r, height * y, math.sin(a) * r)); n.append(unit(np.array([math.cos(a) * height * 2, radius, math.sin(a) * height * 2]))); uv.append((p[-1][0], p[-1][2]))
    idx = [i for k in range(sides) for i in (0, 1 + (k + 1) % sides, 1 + k)]
    for j in range(2):
        for i in range(sides):
            a, b, a2, b2 = 1 + j * sides + i, 1 + (j + 1) * sides + i, 1 + j * sides + (i + 1) % sides, 1 + (j + 1) * sides + (i + 1) % sides
            idx += [a, a2, b, a2, b2, b]
    mesh.add("earth", p, n, uv, idx)


def staked(height, seed):
    """A planted pine in its ring of earth, between three stakes with a string round them."""
    wood, leaves, rng = Mesh(), Mesh(), np.random.default_rng(seed)
    mound(wood, 0.42, 0.09, seed)
    heads = []
    for k in range(3):
        a = 2.094 * k + rng.uniform(-0.25, 0.25)
        x, z, top = 0.36 * math.cos(a), 0.36 * math.sin(a), rng.uniform(0.62, 0.8)
        pole(wood, (x, -0.35, z), (x * 1.04, top, z * 1.04), 0.026, seed + k, 0.2, 7, "stake")
        heads.append(np.array([x * 1.03, top - 0.12, z * 1.03]))
    for a, b in zip(heads, heads[1:] + heads[:1]): tube(wood, "rope", [a, (a + b) / 2 - UP * 0.03, b], [0.007] * 3, 4, 0.2, 1)
    shoot(leaves, (0, 0.04, 0), height, seed, 4)
    return wood, leaves


def saw(mesh, at, yaw, length=0.72):
    """A hand saw lying flat: a toothed blade and its wooden grip."""
    c, s = math.cos(yaw), math.sin(yaw)

    def put(x, z, y=0.0): return np.array([at[0] + c * x + s * z, at[1] + y, at[2] - s * x + c * z])
    n, p, idx = 26, [], []
    for i in range(n + 1):
        t = i / n
        p += [put(t * length, 0.075 - 0.045 * t), put(t * length, -0.055 - (0.008 if i % 2 else 0.0))]
        if i: idx += [2 * i - 2, 2 * i - 1, 2 * i, 2 * i, 2 * i - 1, 2 * i + 1]
    mesh.add("steel", p, [UP] * len(p), [(q[0], q[2]) for q in p], idx + idx[::-1])
    axes = np.array([[c, 0, -s], [0, 1, 0], [s, 0, c]])
    for x, z, w, d in ((-0.07, 0.055, 0.15, 0.035), (-0.07, -0.05, 0.13, 0.035), (-0.135, 0.0, 0.035, 0.13), (-0.01, 0.0, 0.03, 0.12)): box(mesh, "handle", put(x, z, 0.008), (w, 0.028, d), axes)


def workbench(seed=61):
    """The carpenter's bench (1.8 x 0.8 m, its top at 0.95 m) with a shelf, a saw, a mallet, a plane, offcuts and a coil of rope."""
    mesh, rng = Mesh(), np.random.default_rng(seed)
    for i in range(4): box(mesh, "board", (rng.normal(0, 0.012), 0.905 + rng.normal(0, 0.002), (i - 1.5) * 0.203), (1.84, 0.085, 0.197), rng=rng)
    for x in (-0.76, 0.76):
        for z in (-0.31, 0.31): box(mesh, "wood", (x, 0.43, z), (0.115, 0.87, 0.115), rng=rng)
        box(mesh, "wood", (x, 0.79, 0), (0.08, 0.14, 0.66), rng=rng)
        box(mesh, "wood", (x, 0.24, 0), (0.07, 0.09, 0.66), rng=rng)
    for z in (-0.31, 0.31): box(mesh, "wood", (0, 0.77, z), (1.5, 0.12, 0.045), rng=rng)
    for i in range(4): box(mesh, "wood", (rng.normal(0, 0.02), 0.3, (i - 1.5) * 0.155), (1.62, 0.03, 0.146), rng=rng)
    top = 0.95
    saw(mesh, (-0.3, top + 0.006, 0.12), 0.32)
    lathe(mesh, "handle", (0.42, top, 0.2), [(0.0, 0.0), (0.055, 0.0), (0.06, 0.07), (0.055, 0.14), (0.0, 0.14)], 12)   # (the mallet's head)
    box(mesh, "handle", (0.42, top + 0.07, 0.03), (0.03, 0.03, 0.26), rng=rng)
    box(mesh, "handle", (0.02, top + 0.035, -0.22), (0.27, 0.07, 0.07), rng=rng)
    box(mesh, "steel", (0.02, top + 0.09, -0.22), (0.012, 0.09, 0.05), np.array([[0.88, 0.47, 0], [-0.47, 0.88, 0], [0, 0, 1]]))
    for k in range(5):
        a = rng.uniform(-0.5, 0.5)
        box(mesh, "pale", (rng.uniform(0.3, 0.8), top + 0.014, rng.uniform(-0.3, 0.3)), (rng.uniform(0.1, 0.34), 0.026, rng.uniform(0.04, 0.09)), np.array([[math.cos(a), 0, -math.sin(a)], [0, 1, 0], [math.sin(a), 0, math.cos(a)]]), rng=rng)
    box(mesh, "pale", (-0.1, 0.345, -0.1), (1.1, 0.03, 0.12), rng=rng)
    box(mesh, "pale", (0.05, 0.375, 0.02), (0.9, 0.03, 0.12), rng=rng)
    coil = [(0.55 + 0.12 * math.cos(a), 0.335 + 0.012 * a / 6.28, 0.15 + 0.12 * math.sin(a)) for a in np.linspace(0, 6.28 * 4, 49)]
    tube(mesh, "rope", coil, [0.013] * 49, 5, 0.2, 2)
    log(mesh, (-1.28, 1.09, -0.06), (-0.5, 1.09, -0.04), 0.135, 0.13, seed)   # (the log that comes in on the left)
    return mesh


def leaning(count=4, height=2.6, seed=62):
    """Planks stood to season against something toward -z: their feet at z = 0.75, their heads at z = 0."""
    mesh, rng = Mesh(), np.random.default_rng(seed)
    for i in range(count):
        h = height * rng.uniform(0.72, 1.0)
        up = unit(np.array([rng.normal(0, 0.05), h, -0.75]))
        out = unit(np.cross([1.0, 0, 0], up))
        x = unit(np.cross(up, out))
        box(mesh, "pale", np.array([(i - (count - 1) / 2) * 0.24, -0.05, 0.75 + 0.05 * (i % 2)]) + up * h / 2, (0.21, h, 0.05), np.array([x, up, out]), rng=rng)
    return mesh


def block(seed=63):
    """A chopping block with an axe in it and the split wood round it."""
    mesh, rng = stump(0.24, 0.46, seed, 3), np.random.default_rng(seed)
    d = unit(np.array([0.75, 0.62, 0.2]))
    side = unit(np.cross(d, UP))
    pole(mesh, np.array([0.06, 0.6, 0.0]), np.array([0.06, 0.6, 0.0]) + d * 0.62, 0.019, seed, 0.1, 7, "handle")
    box(mesh, "steel", (0.045, 0.53, -0.005), (0.055, 0.2, 0.09), np.array([side, unit(np.cross(d, side)), d]))
    for i in range(11):
        a, r = rng.uniform(0, 6.28), rng.uniform(0.42, 1.0)
        yaw, tip = rng.uniform(0, 6.28), rng.normal(0, 0.12)
        x = np.array([math.cos(yaw) * math.cos(tip), math.sin(tip), -math.sin(yaw) * math.cos(tip)])
        z = unit(np.cross(x, UP))
        box(mesh, "pale", (r * math.cos(a), 0.035, r * math.sin(a)), (rng.uniform(0.2, 0.42), 0.07, rng.uniform(0.07, 0.13)), np.array([x, np.cross(z, x), z]), rng=rng)
    return mesh


def chips(seed, reach=0.9, count=60):
    """Chips and shavings on the ground round the work."""
    mesh, rng = Mesh(), np.random.default_rng(seed)
    for _ in range(count):
        a, r, yaw = rng.uniform(0, 6.28), reach * math.sqrt(rng.uniform()), rng.uniform(0, 6.28)
        x = unit(np.array([math.cos(yaw), rng.normal(0, 0.2), -math.sin(yaw)]))
        z = unit(np.cross(x, UP))
        box(mesh, "pale", (r * math.cos(a), 0.012, r * math.sin(a)), (rng.uniform(0.04, 0.13), 0.008, rng.uniform(0.02, 0.05)), np.array([x, np.cross(z, x), z]), rng=rng)
    return mesh


def cones(seed, reach=0.8, count=7):
    """Fallen cones, open, and a few twigs."""
    mesh, rng = Mesh(), np.random.default_rng(seed)
    for _ in range(count):
        a, r, yaw, k = rng.uniform(0, 6.28), reach * math.sqrt(rng.uniform()), rng.uniform(0, 6.28), rng.uniform(0.8, 1.2)
        at, d = np.array([r * math.cos(a), 0.03 * k, r * math.sin(a)]), np.array([math.cos(yaw), 0.1, math.sin(yaw)])
        # (rings of scales: saw-toothed radii along its axis)
        radii = [0.008, 0.03, 0.021, 0.041, 0.028, 0.043, 0.027, 0.035, 0.019, 0.022, 0.004]
        tube(mesh, "cone", [at + d * 0.011 * k * i for i in range(len(radii))], [q * k for q in radii], 7, 0.2, int(rng.integers(1000)))
    for _ in range(3):
        a, r, yaw = rng.uniform(0, 6.28), reach * rng.uniform(), rng.uniform(0, 6.28)
        at = np.array([r * math.cos(a), 0.012, r * math.sin(a)])
        d = np.array([math.cos(yaw), 0, math.sin(yaw)]) * rng.uniform(0.15, 0.3)
        tube(mesh, "bark", [at - d, at + [0, 0.02, 0.01], at + d], [0.009, 0.008, 0.005], 5, 0.5, 1)
    return mesh


def bucket():
    mesh = Mesh()
    lathe(mesh, "stake", (0, 0, 0), [(0.0, 0.0), (0.11, 0.0), (0.15, 0.27), (0.158, 0.275), (0.145, 0.27), (0.105, 0.03), (0.0, 0.03)], 18)
    tube(mesh, "steel", [np.array([0.15 * math.cos(a), 0.26 + 0.12 * math.sin(a), 0.05 * math.sin(a)]) for a in np.linspace(0, math.pi, 9)], [0.005] * 9, 5, 0.3, 1)
    return mesh


def build(out, tex):
    def maps(name, color=(1, 1, 1)): return {**{k: f"{tex}/{name}_{k}.jpg" for k in ("albedo", "normal", "arm")}, "color": list(color)}
    mats = {"wood": maps("wood", (0.86, 0.8, 0.74)), "board": maps("wood", (1.0, 0.96, 0.9)), "pale": maps("wood", (1.12, 1.0, 0.82)), "handle": maps("wood", (1.05, 0.78, 0.5)), "stake": maps("wood", (0.95, 0.74, 0.52)),
        "cut": maps("wood", (1.3, 1.15, 0.95)), "bark": maps("plates"), "end": {"albedo": f"{tex}/log_end_albedo.jpg"}, "rope": maps("wood", (1.1, 0.92, 0.66)), "earth": maps("earth", (0.85, 0.72, 0.6)),
        "steel": {"color": [0.2, 0.185, 0.165]}, "cone": maps("bark", (0.9, 0.62, 0.42))}
    leaf = {"leaves": {"albedo": f"{tex}/card_sapling.png", "cutout": True}}
    count = {}

    def save(name, mesh, materials=mats):
        mesh.save(out / f"{name}.gltf", materials)
        count[name] = mesh.triangles()
    for i in range(3):
        one = Mesh()
        log(one, (0, 0.15, -0.7), (0, 0.15, 0.7), 0.155, 0.145, 11 + i)
        save(f"log_{i}", one)
        save(f"cones_{i}", cones(51 + i))
        save(f"chips_{i}", chips(71 + i))
        wood, leaves = staked((1.15, 1.5, 1.85)[i], 21 + i)
        save(f"sapling_{i}", wood)
        save(f"sapling_{i}_leaves", leaves, leaf)
    save("log_stack", log_stack())
    save("stump", stump())
    old = stump(0.52, 0.8, 9, 6)
    save("stump_old", old)
    young = Mesh()
    for i, (x, z, y, h) in enumerate(((0.12, 0.05, 0.78, 0.55), (-0.2, 0.14, 0.78, 0.42), (0.3, -0.2, 0.78, 0.36), (0.72, 0.25, 0.0, 0.85), (-0.7, 0.35, 0.0, 0.8), (0.35, 0.68, 0.0, 0.5))): shoot(young, (x, y, z), h, 31 + i, 3, 0.12)
    save("stump_old_leaves", young, leaf)
    for name, h in (("sprout", 0.6), ("young", 2.5)):
        leaves = Mesh()
        shoot(leaves, (0, -0.02, 0), h, 41, 5)
        save(name, leaves, leaf)
    save("workbench", workbench())
    save("planks_leaning", leaning())
    save("block", block())
    save("bucket", bucket())
    return count
