"""The carpenter's bench of the house (carpentry.json): the bench with its tools and the furniture made on it, each piece in three states (_0 its feet,
_1 half joined, and whole). Metres, y up, the front toward +z."""
import math
import numpy as np
from gltfio import Mesh
from house import TILES, UP, box, lathe
from mine import ball, sheet, turned
from plants import tube, unit


def stick(mesh, a, b, w, d, rng, material="oak", side=(0, 0, 1)):
    """A planed bar from a to b, w across and d along `side`."""
    a, b = np.asarray(a, float), np.asarray(b, float)
    l = unit(b - a)
    s = unit(np.asarray(side, float) - l * np.dot(side, l))
    box(mesh, material, (a + b) / 2, (np.linalg.norm(b - a), w, d), np.array([l, np.cross(s, l), s]), 0.7, rng)


def chair(stage):
    """A low chair with a seat of rush and a back of three slats."""
    mesh, rng = Mesh(), np.random.default_rng(901)
    for x in (-0.2, 0.2):
        stick(mesh, (x, 0, 0.19), (x * 0.97, 0.47, 0.17), 0.04, 0.04, rng)
        stick(mesh, (x, 0, -0.2), (x * 0.95, 0.46, -0.18), 0.04, 0.04, rng)
        for y in (0.14, 0.27): stick(mesh, (x, y, 0.18), (x, y, -0.19), 0.028, 0.022, rng, side=(1, 0, 0))
    for y in (0.2, 0.31): stick(mesh, (-0.19, y, 0.183), (0.19, y, 0.183), 0.028, 0.022, rng)
    if stage < 1: return mesh
    for z in (0.175, -0.185): stick(mesh, (-0.21, 0.44, z), (0.21, 0.44, z), 0.045, 0.03, rng)
    for x in (-0.2, 0.2): stick(mesh, (x, 0.44, 0.18), (x, 0.44, -0.19), 0.045, 0.03, rng, side=(1, 0, 0))
    # the rush: four fans of cord that meet along the middle
    for k in range(15):
        t = 0.19 * (1 - k / 15)
        for s in (-1, 1):
            tube(mesh, "rush", [(-t - 0.012, 0.465, 0.187 * s), (-t * 0.98, 0.474, 0.187 * s - 0.187 * s * (1 - t / 0.2)), (t * 0.98, 0.474, 0.187 * s - 0.187 * s * (1 - t / 0.2)), (t + 0.012, 0.465, 0.187 * s)], [0.0085] * 4, 5, 0.3, k)
            tube(mesh, "rush", [(0.2 * s, 0.467, -t), (0.2 * s - 0.2 * s * (1 - t / 0.2), 0.472, -t * 0.98), (0.2 * s - 0.2 * s * (1 - t / 0.2), 0.472, t * 0.98), (0.2 * s, 0.467, t)], [0.0085] * 4, 5, 0.3, k)
    box(mesh, "rush", (0, 0.458, 0), (0.38, 0.012, 0.35), rng=rng)
    if stage < 2: return mesh
    for x in (-0.19, 0.19):
        stick(mesh, (x, 0.45, -0.18), (x * 1.03, 0.92, -0.25), 0.04, 0.036, rng)
        ball(mesh, "oak", (x * 1.03, 0.935, -0.252), 0.024, 1.2, 10)
    for y, h in ((0.6, 0.05), (0.72, 0.055), (0.85, 0.075)):
        z = -0.18 - 0.07 * (y - 0.45) / 0.47
        g = np.array([[(u * 0.185, y + v * h / 2 + 0.012 * (1 - u * u) * (v > 0), z - 0.018 * (1 - u * u) + o) for u in np.linspace(-1, 1, 9)] for v, o in ((-1, 0.008), (1, 0.008), (1, -0.008), (-1, -0.008), (-1, 0.008))])
        sheet(mesh, "oak", g, 0.6)
        sheet(mesh, "oak", g[:, ::-1], 0.6)
    return mesh


def tile_table(stage):
    """A small table whose top is of glazed tiles in a frame of oak."""
    mesh, rng = Mesh(), np.random.default_rng(911)
    for x in (-0.4, 0.4):
        for z in (-0.24, 0.24):
            stick(mesh, (x * 1.04, 0, z * 1.05), (x * 0.98, 0.6, z * 0.97), 0.05, 0.05, rng)
        stick(mesh, (x, 0.13, -0.24), (x, 0.13, 0.24), 0.04, 0.03, rng, side=(1, 0, 0))
    stick(mesh, (-0.4, 0.13, 0), (0.4, 0.13, 0), 0.045, 0.03, rng)
    if stage < 1: return mesh
    for z in (-0.25, 0.25): stick(mesh, (-0.42, 0.57, z), (0.42, 0.57, z), 0.08, 0.025, rng)
    for x in (-0.41, 0.41): stick(mesh, (x, 0.57, -0.25), (x, 0.57, 0.25), 0.08, 0.025, rng, side=(1, 0, 0))
    box(mesh, "oak", (0, 0.615, 0), (0.96, 0.018, 0.62), tile=0.7, rng=rng)
    if stage < 2: return mesh
    for z in (-0.305, 0.305): stick(mesh, (-0.505, 0.632, z), (0.505, 0.632, z), 0.04, 0.05, rng)
    for x in (-0.48, 0.48): stick(mesh, (x, 0.632, -0.28), (x, 0.632, 0.28), 0.04, 0.05, rng, side=(1, 0, 0))
    for i in range(6):
        for k in range(4):
            c = np.array([(i - 2.5) * 0.152, 0.634, (k - 1.5) * 0.139])
            box(mesh, "tile_glazed" if (i + k) % 2 else "tile_white", c, (0.147, 0.03, 0.134), tile=0.5, rng=rng)
    return mesh


def chest(stage):
    """A chest with a rounded lid, bound with copper."""
    mesh, metal, rng = Mesh(), Mesh(), np.random.default_rng(921)
    L, W, H = 0.42, 0.24, 0.36
    for x in (-1, 1):
        for z in (-1, 1): box(mesh, "oak", (x * (L - 0.02), 0.03, z * (W - 0.02)), (0.07, 0.06, 0.07), tile=0.7, rng=rng)
    box(mesh, "oak", (0, 0.07, 0), (2 * L, 0.025, 2 * W), tile=0.7, rng=rng)
    rows = 1 if stage < 1 else 3
    for k in range(rows):
        y = 0.08 + H / 3 * (k + 0.5)
        for s in (-1, 1):
            box(mesh, "oak", (0, y, s * W), (2 * L, H / 3 - 0.004, 0.024), tile=0.7, rng=rng)
            box(mesh, "oak", (s * L, y, 0), (0.024, H / 3 - 0.004, 2 * W), tile=0.7, rng=rng)
    if stage < 2: return mesh, metal
    a = np.linspace(0, math.pi, 9)
    for k in range(8):   # the lid's staves
        m = (a[k] + a[k + 1]) / 2
        d = np.array([0, 0.62 * math.sin(m), math.cos(m)])
        t = unit(np.array([0, 0.62 * math.cos(m), -math.sin(m)]))
        c = np.array([0, 0.09 + H, 0]) + d * W
        box(mesh, "oak", c, (2 * L + 0.02, 0.022, 0.1), np.array([[1.0, 0, 0], np.cross(t, [1.0, 0, 0]), t]), 0.7, rng)
    for s in (-1, 1):
        p = [(s * L, 0.09 + H, W)] + [(s * L, 0.09 + H + 0.62 * W * math.sin(q), W * math.cos(q)) for q in a] + [(s * L, 0.09 + H, -W)]
        c = np.array([s * L, 0.09 + H, 0])
        mesh.add("oak", [c] + p, [(s, 0, 0)] * (len(p) + 1), [(q[2], q[1]) for q in [c] + p], [i for k in range(1, len(p)) for i in ((0, k, k + 1) if s < 0 else (0, k + 1, k))])
    for x in (-0.28, 0.28):
        ring = [(0.08 + H * t, W + 0.014) for t in np.linspace(0, 1, 4)] + [(0.09 + H + (0.62 * W + 0.014) * math.sin(q), (W + 0.014) * math.cos(q)) for q in a] + [(0.08 + H * t, -W - 0.014) for t in np.linspace(1, 0, 4)]
        g = np.array([[(x + u, y, z) for u in (-0.022, 0.022)] for y, z in ring])
        sheet(metal, "copper", g, 0.4)
        sheet(metal, "copper", g[:, ::-1], 0.4)
        for y in (0.13, 0.25, 0.37): ball(metal, "copper", (x, y, W + 0.016), 0.009, 1, 6)
    for x in (-1, 1):
        for z in (-1, 1): box(metal, "copper", (x * L, 0.12, z * W), (0.05, 0.05, 0.05), tile=0.4, rng=rng)
        tube(metal, "copper", [(x * (L + 0.02 + 0.04 * math.sin(q)), 0.3 - 0.05 * math.sin(q), 0.07 * math.cos(q)) for q in np.linspace(0, math.pi, 9)], [0.009] * 9, 6, 0.3, 1)
    box(metal, "copper", (0, 0.42, W + 0.016), (0.09, 0.11, 0.012), tile=0.4, rng=rng)
    lathe(mesh, "black", (0, 0.40, W + 0.02), [(0, 0), (0.012, 0), (0.012, 0.012), (0, 0.012)], 10)
    return mesh, metal


def bench():
    """What lies on the bench while it is worked: shavings, a mallet, a chisel, a try square and a pot of glue."""
    mesh, metal, rng = Mesh(), Mesh(), np.random.default_rng(931)
    for k in range(26):
        c, r, w = np.array([rng.uniform(-0.95, 0.95), 0.012, rng.uniform(-0.3, 0.32)]), rng.uniform(0.012, 0.024), rng.uniform(0.02, 0.035)
        yaw, turns = rng.uniform(0, 6.28), rng.uniform(1.0, 1.8)
        d = np.array([math.cos(yaw), 0, math.sin(yaw)])
        o = np.array([-d[2], 0, d[0]])
        g = np.array([[c + UP * r + o * (r * (1 - 0.25 * t) * math.cos(q)) + UP * (r * (1 - 0.25 * t) * math.sin(q)) + d * (w * u + 0.02 * t) for u in (-0.5, 0.5)] for t, q in ((i / 12, 6.28 * turns * i / 12) for i in range(13))])
        sheet(mesh, "shaving", g, 0.3)
        sheet(mesh, "shaving", g[:, ::-1], 0.3)
    stick(mesh, (0.72, 0.03, 0.26), (0.95, 0.03, 0.12), 0.026, 0.03, rng, "handle", UP)
    stick(mesh, (0.68, 0.045, 0.20), (0.76, 0.045, 0.33), 0.075, 0.08, rng, "oak", UP)
    stick(mesh, (-0.9, 0.02, 0.27), (-0.78, 0.02, 0.3), 0.026, 0.026, rng, "handle", UP)
    stick(metal, (-0.78, 0.018, 0.3), (-0.62, 0.016, 0.34), 0.02, 0.006, rng, "iron", UP)
    stick(mesh, (-0.88, 0.02, -0.28), (-0.88, 0.02, -0.12), 0.04, 0.022, rng, "handle", UP)
    stick(metal, (-0.87, 0.018, -0.27), (-0.62, 0.018, -0.27), 0.035, 0.004, rng, "iron", UP)
    lathe(metal, "copper", (0.86, 0, -0.24), [(0, 0), (0.06, 0), (0.066, 0.02), (0.062, 0.09), (0.07, 0.1), (0.058, 0.1), (0.054, 0.07), (0, 0.07)], 18)
    stick(mesh, (0.86, 0.06, -0.24), (0.93, 0.24, -0.2), 0.013, 0.013, rng, "handle")
    return mesh, metal


def sale_box():
    """The small sale box (economy.json stalls): a strongbox on legs with a shelf under it, its lid sloping to the front with a slot, copper straps and a
    lock, and behind it a post with the sign of the coin. Front +z, 1.62 m tall."""
    mesh, metal, rng = Mesh(), Mesh(), np.random.default_rng(941)
    L, W, y0, H = 0.36, 0.23, 0.50, 0.34
    back, front = y0 + H + 0.12, y0 + H
    for x in (-1, 1):
        for z in (-1, 1): stick(mesh, (x * (L + 0.02), 0, z * (W + 0.02)), (x * (L - 0.03), (front if z > 0 else back) - 0.03, z * (W - 0.03)), 0.06, 0.06, rng, "handle")
        stick(mesh, (x * (L - 0.005), 0.16, -W), (x * (L - 0.005), 0.16, W), 0.05, 0.03, rng)
        rise = lambda z: front + (back - front) * (0.5 - z / (2 * W))
        for k in range(3):
            y = y0 + H / 3 * (k + 0.5)
            box(mesh, "oak", (x * L, y, 0), (0.024, H / 3 - 0.004, 2 * W), tile=0.7, rng=rng)
        # the side's top plank, cut to the lid's slope
        a = [(x * L + s * 0.012, y, z) for s in (-1, 1) for y, z in ((y0 + H, -W), (y0 + H, W), (rise(W) - 0.002, W), (back - 0.012, -W))]
        for s, q in ((-1, a[:4]), (1, a[4:])):
            mesh.add("oak", q, [(s, 0, 0)] * 4, [(p[2] / 0.7, p[1] / 0.7) for p in q], (0, 1, 2, 0, 2, 3) if s < 0 else (0, 2, 1, 0, 3, 2))
    for k in range(3):
        y = y0 + H / 3 * (k + 0.5)
        for s in (-1, 1): box(mesh, "oak", (0, y, s * W), (2 * L + 0.024, H / 3 - 0.004, 0.024), tile=0.7, rng=rng)
    box(mesh, "oak", (0, y0 + H + 0.05, -W), (2 * L + 0.024, 0.11, 0.024), tile=0.7, rng=rng)
    box(mesh, "oak", (0, y0 + 0.01, 0), (2 * L, 0.024, 2 * W), tile=0.7, rng=rng)
    for k in range(4): box(mesh, "oak", (0, 0.195, -W + 0.06 + k * 0.113), (2 * L + 0.04, 0.02, 0.105), tile=0.7, rng=rng)
    # the lid: three boards down the slope, wider than the box
    slope = unit(np.array([0, front - back, 2 * W]))
    up = np.cross(slope, [1.0, 0, 0])
    mid, run = np.array([0, (front + back) / 2 + 0.014, 0.015]), math.hypot(2 * W, back - front) + 0.07
    axes = np.array([[1.0, 0, 0], up, slope])
    for k in range(3): box(mesh, "oak", mid + slope * run * (k - 1) / 3, (2 * L + 0.10, 0.026, run / 3 - 0.004), axes, 0.7, rng)
    top = mid + up * 0.0135
    box(metal, "copper", top + slope * -0.02 + up * 0.002, (0.20, 0.006, 0.075), axes, 0.4, rng)
    box(mesh, "black", top + slope * -0.02 + up * 0.0056, (0.13, 0.002, 0.018), axes, 0.4, rng)
    for x in (-0.25, 0.25):
        box(metal, "copper", top + np.array([x, 0, 0]) + up * 0.001, (0.042, 0.007, run + 0.004), axes, 0.4, rng)
        for k in (-0.42, -0.16, 0.16, 0.42): ball(metal, "copper", tuple(top + np.array([x, 0, 0]) + slope * run * k + up * 0.005), 0.009, 1, 6)
        box(metal, "copper", (x, y0 + H - 0.07, W + 0.014), (0.042, 0.13, 0.006), tile=0.4, rng=rng)
    for x in (-1, 1):
        for z in (-1, 1): box(metal, "copper", (x * L, y0 + 0.03, z * W), (0.055, 0.055, 0.055), tile=0.4, rng=rng)
    box(metal, "copper", (0, y0 + H - 0.10, W + 0.022), (0.075, 0.085, 0.022), tile=0.4, rng=rng)
    tube(metal, "copper", [(0.024 * math.cos(q), y0 + H - 0.06 + 0.04 * math.sin(q), W + 0.022) for q in np.linspace(0, math.pi, 9)], [0.006] * 9, 6, 0.3, 1)
    box(mesh, "black", (0, y0 + H - 0.11, W + 0.0335), (0.009, 0.026, 0.002), tile=0.4, rng=rng)
    # the post and its sign: a round board with a copper coin on it
    stick(mesh, (0, 0, -W - 0.055), (0, 1.40, -W - 0.055), 0.07, 0.07, rng, "handle", (0, 0, 1))
    at = np.array([0, 1.42, -W - 0.02])
    turned(mesh, "oak", at, [(0.0, 0.0), (0.185, 0.0), (0.195, 0.008), (0.195, 0.028), (0.185, 0.036), (0.0, 0.036)])
    turned(metal, "coin", at + np.array([0, 0, 0.034]), [(0.0, 0.0), (0.135, 0.0), (0.138, 0.012), (0.128, 0.018), (0.118, 0.010), (0.0, 0.010)])
    # the pine of the island's coin, cut dark in it
    for y, w in ((-0.040, 0.085), (0.000, 0.068), (0.040, 0.048)):
        p = [(-w, 1.42 + y, at[2] + 0.0465), (w, 1.42 + y, at[2] + 0.0465), (0, 1.42 + y + 0.058, at[2] + 0.0465)]
        mesh.add("black", p, [(0, 0, 1)] * 3, [(q[0], q[1]) for q in p], (0, 1, 2))
    box(mesh, "black", (0, 1.42 - 0.060, at[2] + 0.0455), (0.022, 0.042, 0.002), tile=0.4, rng=rng)
    return mesh, metal


def build(out, tex):
    def maps(name, color=(1, 1, 1), **more): return {**{k: f"{tex}/{name}_{k}.jpg" for k in ("albedo", "normal", "arm")}, "color": list(color), **more}
    mats = {"oak": maps("wood", (1.12, 0.86, 0.6)), "handle": maps("wood", (1.05, 0.82, 0.58)), "shaving": maps("wood", (1.5, 1.24, 0.9)), "rush": maps("wood", (1.25, 1.05, 0.66)), "black": {"color": [0.02, 0.016, 0.012], "roughness": 0.9},
        "tile_glazed": {"color": [0.03, 0.13, 0.2], "roughness": 0.18}, "tile_white": {"color": [0.55, 0.5, 0.4], "roughness": 0.2}, "iron": maps("earth", (0.34, 0.33, 0.34)), "copper": maps("brass", (0.84, 0.32, 0.14), metallic=1),
        "coin": {"color": [0.86, 0.42, 0.16], "roughness": 0.42, "metallic": 1}}
    count = {}

    def save(name, mesh):
        mesh.save(out / f"{name}.gltf", mats)
        count[name] = mesh.triangles()
    for stage, end in ((0, "_0"), (1, "_1"), (2, "")):
        save(f"chair{end}", chair(stage)); save(f"tile_table{end}", tile_table(stage))
        mesh, metal = chest(stage)
        save(f"chest{end}", mesh)
        if metal.parts: save(f"chest{end}_copper", metal)
    mesh, metal = sale_box()
    save("sale_box", mesh); save("sale_box_copper", metal)
    mesh, metal = bench()
    save("joinery", mesh); save("joinery_metal", metal)
    return count
