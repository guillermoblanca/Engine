"""The lookout on top of the monte and the foot of the lighthouse: the paved ledge with its parapet, its seat, the spyglass that still looks at the
sea; and below, the flags round the tower, what the keeper left there, and the lamp, out and lit. Metres, y up, the front toward +z."""
import math
import numpy as np
from bosque import skin, whole
from gltfio import Mesh
from house import UP, box, lathe
from plants import tube, unit
from pueblo import FLOOR, along, joint, palette
from quarry import ashlar

FLAGS = ("flag", "flag_grey", "flag_warm")


def paved(mesh, inside, keep, box_, rng):
    """Worn slabs in courses along x over the box (x0, z0, x1, z1), where `inside`(x, z); `keep`(x, z): how likely one is still there."""
    x0, z0, x1, z1 = box_
    z = z0
    while z < z1:
        d, x = rng.uniform(0.42, 0.66), x0 + rng.uniform(-0.4, 0)
        while x < x1:
            w = rng.uniform(0.45, 1.0)
            cx, cz = x + w / 2, z + d / 2
            if inside(cx, cz) and rng.uniform() < keep(cx, cz):
                ashlar(mesh, (cx, -0.035 + rng.normal(0, 0.008), cz), (w / 2 * 0.955, 0.075, d / 2 * 0.95), rng.normal(0, 0.02), rng, 0.09, 5, rng.normal(0, 0.01), FLAGS[rng.integers(3)])
            x += w
        z += d


def parapet(mesh, line, height, rng, thick=0.4):
    """A dressed wall along the points (x, z), in courses, its coping of long stones; `height`(s 0..1): what is left of it."""
    line = np.asarray(line, float)
    run = np.concatenate([[0], np.cumsum(np.linalg.norm(np.diff(line, axis=0), axis=1))])

    def at(s): return np.array([np.interp(s, run, line[:, 0]), np.interp(s, run, line[:, 1])])
    y, course = -0.12, 0
    top = max(height(t) for t in np.linspace(0, 1, 80))
    while y < top:
        last = y + 0.21 >= top
        h, s = 0.13 if last else 0.2, -0.15 * (course % 2)
        while s < run[-1]:
            w = min(rng.uniform(0.6, 1.0) if last else rng.uniform(0.32, 0.62), run[-1] - s + 0.05)
            a, b = at(max(s, 0)), at(min(s + w, run[-1]))
            m, d = (a + b) / 2, b - a
            if w > 0.1 and y + h * 0.7 < height(min(max((s + w / 2) / run[-1], 0), 1)):
                ashlar(mesh, (m[0], y + h / 2, m[1]), (np.linalg.norm(d) / 2 * 0.985, h / 2 * 0.98, thick / 2 * (1.18 if last else 1)), -math.atan2(d[1], d[0]) + rng.normal(0, 0.01), rng, 0.08, 5, rng.normal(0, 0.006), ("block", "block_grey", "block_warm")[rng.integers(3)])
            s += w
        y, course = y + h, course + 1


def lookout():
    """The ledge: slabs, and the parapet round its north side, fallen at one place; the sea is at -z."""
    mesh, rng = Mesh(), np.random.default_rng(901)

    def inside(x, z): return (abs(x) / 5.3) ** 4 + (abs(z + 0.1) / 2.75) ** 4 < 1
    paved(mesh, inside, lambda x, z: 0.98 - 0.75 * np.clip((z - 0.6) / 1.8, 0, 1) - 0.5 * np.clip((abs(x) - 3.6) / 1.6, 0, 1), (-5.3, -2.7, 5.3, 2.6), rng)
    line = [(5.15 * math.cos(a) * abs(math.cos(a)) ** -0.45, -2.5 * abs(math.sin(a)) ** 0.5) for a in np.linspace(math.pi * 0.995, math.pi * 0.10, 40)]
    parapet(mesh, line, lambda t: 0.62 - 0.55 * np.clip(1 - abs(t - 0.79) / 0.07, 0, 1) - 0.35 * np.clip((t - 0.93) / 0.07, 0, 1), rng)
    for x, z, k in ((3.2, -3.0, 0.2), (3.75, -2.85, 0.15), (2.8, -2.05, 0.13)): ashlar(mesh, (x, k * 0.45, z), (k * 1.3, k * 0.7, k), rng.uniform(0, 3), rng, 0.12, 5, 0.2, "block")
    return whole(mesh, 902, -0.88, 0.008, 0.4)   # (sun and wind: moss only in the shade of a joint)


def seat():
    """The seat of the lookout: one long stone on three, a back of two slabs, and what is cut in it."""
    mesh, rng = Mesh(), np.random.default_rng(911)
    for x in (-0.86, 0, 0.86): ashlar(mesh, (x, 0.15, 0), (0.15, 0.2, 0.22), 0.03 * x, rng, 0.1, 5, material="block_grey")
    ashlar(mesh, (0, FLOOR - 0.06, 0.03), (1.15, 0.075, 0.3), 0.0, rng, 0.07, 6, material="block")
    for x, w in ((-0.56, 0.55), (0.56, 0.55)): ashlar(mesh, (x, 0.58, -0.27), (w, 0.27, 0.07), rng.normal(0, 0.01), rng, 0.12, 6, 0.0, "block_warm" if x > 0 else "block")
    for x in (-1.13, 1.13): ashlar(mesh, (x, 0.5, 0.0), (0.09, 0.19, 0.27), 0, rng, 0.12, 5, material="block_grey")
    return whole(mesh, 912, -0.8, 0.01, 0.35)


def spyglass():
    """A spyglass of the ones who left, on its stone: seized, pointing out to sea (-z)."""
    mesh, metal, rng = Mesh(), Mesh(), np.random.default_rng(921)
    ashlar(mesh, (0, 0.05, 0), (0.33, 0.1, 0.33), 0.1, rng, 0.08, 5, material="block_grey")
    ashlar(mesh, (0, 0.5, 0), (0.17, 0.38, 0.17), 0.08, rng, 0.09, 6, material="block")
    ashlar(mesh, (0, 0.92, 0), (0.23, 0.06, 0.23), 0.12, rng, 0.08, 5, material="block_warm")
    lathe(metal, "rust_dark", (0, 0.97, 0), [(0, 0), (0.1, 0), (0.1, 0.02), (0.045, 0.035), (0.032, 0.05), (0.032, 0.2), (0.05, 0.22), (0.05, 0.24), (0, 0.24)], 20)
    a, d = np.array([0, 1.27, 0.0]), unit(np.array([0.0, -0.06, -1.0]))
    for s in (-1, 1): tube(metal, "rust_dark", [[0.05 * s, 1.18, 0], [0.085 * s, 1.21, 0], [0.085 * s, 1.27, 0]], [0.012] * 3, 8, 0.3, 1)
    for s in (-1, 1): joint(metal, (0.085 * s, 1.27, 0), 0.02)
    b = a - d * 0.46
    along(metal, "rust", b, d, [(0, 0.03), (0.03, 0.03), (0.042, 0), (0.047, 0.012), (0.036, 0.04), (0.036, 0.25), (0.043, 0.255), (0.043, 0.275), (0.048, 0.28), (0.048, 0.56), (0.056, 0.565), (0.056, 0.59), (0.062, 0.6), (0.062, 0.93), (0.074, 0.95), (0.076, 1.02), (0.066, 1.02), (0.062, 0.97), (0, 0.97)], 26, 1, UP)
    along(mesh, "glass", b + d * 0.965, d, [(0.062, 0), (0.04, 0.008), (0, 0.012)], 22, 1, UP)
    return whole(mesh, 922, -0.75, 0.01, 0.3), metal


def yard():
    """The flags round the tower, many gone toward the cliff, and the way up to its door (+z)."""
    mesh, rng, r = Mesh(), np.random.default_rng(931), 2.3
    while r < 4.7:
        d, a = rng.uniform(0.44, 0.62), rng.uniform(0, 1)
        end = a + 2 * math.pi
        while a < end - 0.02:
            w = min(rng.uniform(0.5, 1.0), (end - a) * r)
            t, m = a + w / 2 / r, r + d / 2
            rim = 5.4 - max(-m * math.sin(t) + 1.4, 0) * 0.62   # (the cliff cuts the ledge on the side of the sea)
            if w > 0.2 and m * math.cos(t) < rim - 0.35 and rng.uniform() > 0.03 + 0.6 * max(0.0, (r - 2.9) / 1.8) ** 1.4:
                ashlar(mesh, (m * math.cos(t), -0.035 + rng.normal(0, 0.008), m * math.sin(t)), (w / 2 * 0.95, 0.075, d / 2 * 0.94), -t + math.pi / 2, rng, 0.09, 5, rng.normal(0, 0.012), FLAGS[rng.integers(3)])
            a += w / r
        r += d
    paved(mesh, lambda x, z: abs(x) < 0.95 and z > 4.3, lambda x, z: 0.94 - 0.1 * max(z - 5, 0), (-1.0, 4.3, 1.0, 7.2), rng)
    return whole(mesh, 932, -0.74, 0.008, 0.4)


def hawser(mesh, at, r, rng):
    """A coil of thick rope, one end let fall."""
    at, pts = np.asarray(at, float), []
    for k in range(150):
        t = k / 149
        a, rr = 2 * math.pi * 6 * t, r * (1 + 0.05 * math.sin(9 * t) - 0.12 * (t > 0.66))
        pts.append(at + [rr * math.cos(a), 0.04 + 0.066 * (6 * t if t < 0.66 else 6 * t - 1.6) * 0.62 + rng.normal(0, 0.003), rr * math.sin(a)])
    end = pts[0]
    tail = [end + np.array([0.1, -0.005, -0.3 - 0.22 * i]) + np.array([0.12 * math.sin(1.4 * i), 0, 0]) for i in range(5)][::-1]
    tube(mesh, "rope", tail + pts, [0.034] * (len(pts) + 5), 9, 0.12, 3)


def stores():
    """By the wall: the oil for a lamp nobody has lit, a coil of rope and the anchor of a boat that is not there."""
    mesh, metal, rng = Mesh(), Mesh(), np.random.default_rng(941)
    for x, z, k, y in ((-0.75, 0.0, 1.0, 0), (-0.12, -0.12, 0.96, 0)):
        lathe(metal, "rust" if k == 1.0 else "rust_dark", (x, y, z), [(q * k, h * k) for q, h in ((0, 0), (0.27, 0), (0.285, 0.015), (0.27, 0.03), (0.27, 0.28), (0.284, 0.29), (0.284, 0.31), (0.27, 0.32), (0.27, 0.56), (0.284, 0.57), (0.284, 0.59), (0.27, 0.6), (0.27, 0.85), (0.285, 0.865), (0.285, 0.88), (0.262, 0.88), (0.262, 0.86), (0, 0.86))], 30)
        lathe(metal, "rust_dark", (x + 0.14 * k, y + 0.86 * k, z + 0.05), [(0, 0), (0.035, 0), (0.035, 0.02), (0, 0.025)], 12)
    for i, (x, z) in enumerate(((0.42, 0.18), (0.68, 0.02))):   # the cans
        lathe(metal, "rust", (x, 0, z), [(0, 0), (0.11, 0), (0.115, 0.01), (0.115, 0.2), (0.1, 0.23), (0.04, 0.3), (0.035, 0.34), (0.045, 0.345), (0.045, 0.36), (0, 0.36)], 22)
        tube(metal, "rust_dark", [[x - 0.08, 0.25, z], [x - 0.09, 0.36, z], [x, 0.42, z], [x + 0.09, 0.36, z], [x + 0.08, 0.25, z]], [0.007] * 5, 7, 0.3, i)
    hawser(mesh, (1.2, 0.0, 0.8), 0.34, rng)
    # the anchor, leaning back on the wall behind (z -0.45)
    foot, top = np.array([1.95, 0.1, 0.5]), np.array([1.85, 1.38, -0.62])
    d = unit(top - foot)
    s = unit(np.cross(d, [0, 0.0, 1.0]))
    tube(metal, "rust", [foot, foot + d * 0.8, top], [0.062, 0.05, 0.042], 12, 0.5, 1)
    bar = unit(np.cross(d, s))
    ends = [top - d * 0.16 + bar * k for k in (-0.4, 0.4)]
    tube(metal, "rust_dark", ends, [0.028, 0.028], 10, 0.5, 1)
    for e in ends: joint(metal, e, 0.048)
    joint(metal, top, 0.05)
    ring = [top + d * 0.1 + (d * math.cos(a) + s * math.sin(a)) * 0.1 for a in np.linspace(0, 2 * math.pi, 22)]
    tube(metal, "rust_dark", ring, [0.016] * 22, 8, 0.3, 1)
    for k in (-1, 1):
        arm = [foot + s * k * 0.56 * math.sin(a) + d * 0.56 * (1 - math.cos(a)) for a in np.linspace(0, 1.15, 9)]
        tube(metal, "rust", arm, np.linspace(0.062, 0.03, 9), 12, 0.5, 1)
        tip, way = arm[-1], unit(arm[-1] - arm[-3])
        n = np.cross(way, np.cross(s, d))
        f = unit(np.cross(s, d))
        g = np.array([[tip - way * 0.2 + f * 0.13 * q - unit(n) * 0.0, tip + way * 0.05 + f * 0.02 * q] for q in (-1, 0, 1)])
        skin(metal, "rust_dark", g, 0.5, unit(n), True)
    return mesh, metal


LAMP = 14.98   # the middle of the lens over the lighthouse's foot (pueblo.lighthouse, 13 m to its gallery)


def lens(mesh, glass, grow=0.0):
    """The lens: rings of glass over and under a belt, on a turning foot."""
    for y0, r0, n, up in ((0.13, 0.4, 6, 1), (-0.13, 0.4, 6, -1)):
        for k in range(n):
            a, b = r0 - 0.012 * k * k * 0.75, y0 + up * 0.062 * k
            prof = [(a - 0.07, b), (a + grow, b + up * 0.008), (a - 0.03 + grow, b + up * 0.054), (a - 0.07, b + up * 0.056)]
            lathe(glass, "lens", (0, LAMP, 0), prof if up > 0 else prof[::-1], 40, 0.5)
    lathe(glass, "lens", (0, LAMP, 0), [(0.36, -0.13), (0.39 + grow, -0.12), (0.43 + grow, -0.05), (0.44 + grow, 0), (0.43 + grow, 0.05), (0.39 + grow, 0.12), (0.36, 0.13)], 40, 0.5)
    if mesh is None: return
    for k in range(6):
        a = 2 * math.pi * k / 6
        e = np.array([math.cos(a), 0, math.sin(a)])
        tube(mesh, "rust_dark", [e * r + UP * (LAMP + y) for r, y in ((0.25, -0.52), (0.4, -0.36), (0.452, -0.14), (0.462, 0), (0.452, 0.14), (0.4, 0.36), (0.25, 0.52))], [0.012] * 7, 6, 0.3, 1)
    for y in (-0.55, 0.5): lathe(mesh, "rust_dark", (0, LAMP + y, 0), [(0, 0), (0.27, 0), (0.28, 0.02), (0.27, 0.05), (0, 0.05)], 30)
    lathe(mesh, "rust", (0, 14.2, 0), [(0, 0), (0.34, 0), (0.34, 0.05), (0.16, 0.09), (0.12, 0.16), (0.2, 0.235), (0, 0.235)], 26)


def build(out, tex):
    mats, metal = palette(tex)
    mats = {**mats, "rope": {**mats["old"], "color": [0.72, 0.6, 0.42]}, "glass": {"color": [0.05, 0.075, 0.08], "roughness": 0.08}, "lens": {"color": [0.16, 0.21, 0.19], "roughness": 0.12}}
    count = {}

    def save(name, mesh, materials=mats):
        mesh.save(out / f"{name}.gltf", materials)
        count[name] = mesh.triangles()
    save("lookout", lookout()); save("lookout_seat", seat()); save("faro_yard", yard())
    for name, (mesh, rust) in (("spyglass", spyglass()), ("faro_stores", stores())):
        save(name, mesh)
        for part in rust.parts:
            one = Mesh()
            one.parts = {part: rust.parts[part]}
            save(f"{name}_{part}", one, metal)
    mesh, glass = Mesh(), Mesh()
    lens(mesh, glass)
    save("faro_lens", glass)
    for part in mesh.parts:
        one = Mesh()
        one.parts = {part: mesh.parts[part]}
        save(f"faro_lens_{part}", one, metal)
    lit = Mesh()
    lens(None, lit, 0.006)
    save("faro_lit", lit, {"lens": {"color": [1.0, 0.78, 0.45], "roughness": 0.3, "emissive": [16.0, 10.0, 4.4]}})
    return count
