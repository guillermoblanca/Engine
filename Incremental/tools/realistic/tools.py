"""The tools in the hand, by what they are made of (hands.json tools tiers): the axe, the pick, the hand saw and the great saw; and the seam of native
copper of the quarry. Metres, y up along the handle, the cutting edge toward -x, the fist at 0.22 m."""
import math
import numpy as np
from gltfio import Mesh
from hands import loft, oval
from house import lathe
from mine import lump, noise
from plants import tube, unit

UP, X, Z = np.array([0, 1.0, 0]), np.array([1.0, 0, 0]), np.array([0, 0, 1.0])


def handle(mesh, foot, top, ra, rb, bend=0.0, swell=1.35, material="handle", turn=0.0):
    """An oval haft, thinner over the fist, with its knob at the foot; `bend` metres toward -x at its middle."""
    c, s = math.cos(turn), math.sin(turn)
    a, b, rings = X * c + Z * s, Z * c - X * s, []
    for t in np.linspace(0, 1, 22):
        k = 1 + (swell - 1) * math.exp(-(t / 0.05) ** 2) - 0.12 * math.exp(-((t - 0.25) / 0.14) ** 2) + 0.1 * t
        end = 0.55 if t == 0 else 1.0
        rings.append(oval(np.array([bend * math.sin(math.pi * t) * -1, foot + (top - foot) * t, 0]), a, b, ra * k * end, rb * k * end, 2.3, 16))
    loft(mesh, material, rings, 0.35, True)


def wrap(mesh, material, y0, y1, ra, rb, r, bend=lambda y: 0.0):
    """A cord or a strap wound round the haft from y0 to y1."""
    turns = max(1, round((y1 - y0) / (2.05 * r)))
    q = np.linspace(0, 2 * math.pi * turns, turns * 12 + 1)
    pts = [np.array([bend(y) + (ra + r * 0.6) * math.cos(k), y, (rb + r * 0.6) * math.sin(k)]) for k, y in zip(q, np.linspace(y0, y1, len(q)))]
    tube(mesh, material, pts, [r] * len(pts), 6, 0.12, 1)


def axe(kind):
    mesh = Mesh()
    haft = lambda y: -0.018 * math.sin(math.pi * min(y / 0.83, 1.0))
    handle(mesh, 0.0, 0.83, 0.021, 0.014, 0.018)
    stone = kind == "stone"
    mid = 0.715
    # from the poll to the edge: how far (x), the middle's height, half its height, half its thickness
    if stone: cuts = [(0.085, 0, 0.012, 0.010), (0.078, 0, 0.034, 0.024), (0.05, 0, 0.044, 0.031), (0.0, 0, 0.052, 0.034), (-0.06, 0, 0.062, 0.031), (-0.12, 0, 0.071, 0.024), (-0.165, 0, 0.076, 0.013)]
    else: cuts = [(0.062, 0, 0.034, 0.014), (0.058, 0, 0.038, 0.019), (0.03, 0, 0.040, 0.023), (0.0, 0, 0.040, 0.025), (-0.035, -0.002, 0.037, 0.021), (-0.08, -0.006, 0.043, 0.0135), (-0.13, -0.014, 0.062, 0.0085), (-0.175, -0.022, 0.086, 0.0055)]
    x, dy, h, t = cuts[-1]
    edge = [(x, dy, h, t), (x - 0.02, dy - 0.003, h * 1.08, t * 0.62), (x - 0.036, dy - 0.005, h * 1.13, 0.0006)]

    def ring(cut):
        x, dy, h, t = cut
        r = np.array(oval(np.array([x, mid + dy, 0]), UP, Z, h, t, 2.2 if stone else 3.4, 28))
        k = np.clip(-x / 0.2, 0, 1) ** 2
        r[:, 0] += 0.035 * k * ((r[:, 1] - mid - dy) / h) ** 2   # (the edge is a bow)
        return r
    loft(mesh, "head", [ring(c) for c in cuts], 0.16)
    loft(mesh, "edge", [ring(c) for c in edge], 0.16)
    if stone:   # (hafted: bound over and under, crossed over the head)
        wrap(mesh, "cord", 0.61, 0.665, 0.022, 0.016, 0.0042, haft)
        wrap(mesh, "cord", 0.765, 0.80, 0.022, 0.016, 0.0042, haft)
        for s in (-1, 1):
            for w in (-0.008, 0.0, 0.008):
                for a, b in ((-1, 1), (1, -1)):
                    pts = [np.array([(0.034 + w) * a, 0.645, 0.012 * s]), np.array([(0.02 + w) * a, 0.68, 0.034 * s]), np.array([w * 0.5, mid, 0.0385 * s]), np.array([(0.02 + w) * b, 0.75, 0.034 * s]), np.array([(0.034 + w) * b, 0.785, 0.012 * s])]
                    tube(mesh, "cord", pts, [0.004] * 5, 5, 0.12, 2)
    else:
        lathe(mesh, "cut", (haft(0.83), 0.828, 0), [(0.0, 0.004), (0.013, 0.003), (0.0145, 0.0)], 12)
        for y in (0.68, 0.752): wrap(mesh, "band", y, y + 0.006, 0.024, 0.023, 0.0032, haft)   # (the eye's two lips)
    if kind in ("copper", "steel"): wrap(mesh, "leather", 0.12, 0.31, 0.0215, 0.0145, 0.0055, haft)
    if kind == "old": wrap(mesh, "cord", 0.50, 0.555, 0.022, 0.0155, 0.0036, haft)   # (mended where it split)
    return mesh


def pick(kind):
    mesh = Mesh()
    handle(mesh, 0.0, 0.86, 0.022, 0.017)
    arc = lambda x: 0.80 - 0.62 * x * x
    def ring(x):
        k = 1 - abs(x) / 0.35
        across = 0.0075 + 0.021 * max(k, 0) ** 0.7
        flat = x > 0.2   # (one end a point, the other a chisel)
        thick, wide = (across * (1 - 0.75 * (x - 0.2) / 0.15), 0.019) if flat else (across, across)
        d = np.array([1, -1.24 * x, 0]); d /= np.linalg.norm(d)
        return oval(np.array([x, arc(x), 0]), np.cross(Z, d), Z, max(thick, 0.0012), wide, 3.2, 14)
    loft(mesh, "head", [ring(x) for x in np.linspace(-0.27, 0.27, 25)], 0.16)
    loft(mesh, "edge", [ring(x) for x in np.linspace(-0.27, -0.349, 7)][::-1], 0.16)
    loft(mesh, "edge", [ring(x) for x in np.linspace(0.27, 0.345, 6)], 0.16)
    loft(mesh, "band", [oval(np.array([0, y, 0]), X, Z, 0.034 * k, 0.030 * k, 3.4, 18) for y, k in ((0.752, 0.86), (0.758, 1), (0.838, 1), (0.844, 0.86))], 0.16)
    if kind in ("copper", "steel"): wrap(mesh, "leather", 0.12, 0.31, 0.0225, 0.0175, 0.0055)
    if kind == "old": wrap(mesh, "cord", 0.56, 0.61, 0.0225, 0.0175, 0.0036)
    return mesh


def blade(mesh, y0, y1, teeth, spine, tooth, n, chips=()):
    """A saw's blade in the plane z = 0: the teeth's line and the spine's (x by height 0..1), `n` teeth of `tooth` metres, some lost."""
    line, bevel = [], 0.012
    for i in range(2 * n + 1):
        t = i / (2 * n)
        out = tooth if i % 2 and i // 2 not in chips else 0.0
        line.append((t, teeth(t) - out, y0 + (y1 - y0) * t))
    for side in (1, -1):
        for name, a, b in (("edge", 0.0, bevel), ("head", bevel, None)):
            p, idx = [], []
            for i, (t, x, y) in enumerate(line):
                p += [(x if a == 0 else teeth(t) + a, y, 0.0014 * side), (spine(t) if b is None else teeth(t) + b, y, 0.0014 * side)]
                if i:
                    q = [2 * i - 2, 2 * i - 1, 2 * i, 2 * i, 2 * i - 1, 2 * i + 1]
                    idx += q if side > 0 else q[::-1]
            mesh.add(name, p, [Z * side] * len(p), [(q[0] / 0.16, q[1] / 0.16) for q in p], idx)
    p = [(spine(t), y, z) for t, _, y in line for z in (-0.0014, 0.0014)]
    q = [k for i in range(1, len(line)) for k in (2 * i - 2, 2 * i - 1, 2 * i, 2 * i, 2 * i - 1, 2 * i + 1)]
    mesh.add("head", p, [X] * len(p), [(v[1] / 0.16, v[2] / 0.16) for v in p], q + q[::-1])


def rivets(mesh, points):
    for x, y in points:
        for s in (-1, 1): loft(mesh, "rivet", [oval(np.array([x, y, z * s]), X, UP * s, r, r, 2.0, 10) for z, r in ((0.012, 0.0075), (0.0155, 0.0068), (0.0175, 0.0008))], 0.1)


def hand_saw(kind):
    mesh = Mesh()
    blade(mesh, 0.33, 0.95, lambda t: -0.105 + 0.075 * t, lambda t: 0.085 - 0.06 * t, 0.009, 34, (7, 8, 21) if kind == "old" else ())
    # the closed grip: a ring of wood one's hand goes through, its horns on the blade
    pts = [(-0.02, 0.405), (0.0, 0.345), (0.0, 0.27), (-0.012, 0.19), (-0.004, 0.125), (0.035, 0.105), (0.075, 0.13), (0.092, 0.2), (0.092, 0.28), (0.082, 0.35), (0.06, 0.41)]
    q = np.array([(x, y, 0) for x, y in pts], float)
    fine = np.array([[np.interp(k, range(len(q)), q[:, c]) for c in range(3)] for k in np.linspace(0, len(q) - 1, 45)])
    for _ in range(3): fine[1:-1] = 0.25 * fine[:-2] + 0.5 * fine[1:-1] + 0.25 * fine[2:]
    rings = []
    for i, c in enumerate(fine):
        d = fine[min(i + 1, 44)] - fine[max(i - 1, 0)]
        d /= np.linalg.norm(d)
        k = min(1.0, 0.35 + min(i, 44 - i) / 5)
        rings.append(oval(c, np.cross(Z, d), Z, 0.017 * k, 0.0135 * (0.6 + 0.4 * k), 2.4, 14))
    loft(mesh, "handle", rings, 0.35, True)
    loft(mesh, "handle", [oval(np.array([0.025, y, 0]), X, Z, a, 0.0115 * k, 3.0, 20) for y, a, k in ((0.318, 0.05, 0.4), (0.326, 0.06, 1), (0.385, 0.05, 1), (0.41, 0.03, 0.9), (0.416, 0.02, 0.3))], 0.35, True)
    rivets(mesh, ((0.0, 0.355), (0.05, 0.355), (0.025, 0.392)))
    return mesh


def crosscut(kind):
    mesh = Mesh()
    bow = lambda t: -0.115 - 0.045 * math.sin(math.pi * t)
    blade(mesh, 0.33, 1.20, bow, lambda t: 0.018 + 0.012 * math.sin(math.pi * t), 0.022, 23, (5, 14, 15) if kind == "old" else ())
    handle(mesh, 0.0, 0.36, 0.0185, 0.0185, 0.0, 1.25)
    loft(mesh, "band", [oval(np.array([0, y, 0]), X, Z, 0.024 * k, 0.024 * k, 2.2, 16) for y, k in ((0.318, 0.9), (0.322, 1), (0.362, 1), (0.366, 0.85))], 0.16)
    # the other end's handle stands across: the second pair of hands
    loft(mesh, "handle", [oval(np.array([x, 1.225, 0]), UP, Z, r, r, 2.0, 14) for x, r in ((-0.135, 0.009), (-0.13, 0.017), (-0.06, 0.0145), (0.0, 0.0175), (0.06, 0.0145), (0.125, 0.017), (0.13, 0.009))], 0.35, True)
    rivets(mesh, ((-0.03, 0.405), (0.0, 0.405), (-0.03, 1.185), (0.0, 1.185)))
    return mesh


def copper_seam():
    """The seam of native copper: an outcrop of the quarry's stone, bands of it gone green, the bare metal in threads along their middle."""
    mesh, copper, rng = Mesh(), Mesh(), np.random.default_rng(97)
    for at, size in (((-0.75, 0.42, -0.1), 0.78), ((0.15, 0.62, -0.25), 0.98), ((0.95, 0.36, -0.05), 0.68), ((-0.2, 0.18, 0.5), 0.46), ((0.6, 0.14, 0.55), 0.38), ((-1.05, 0.12, 0.45), 0.34)):
        lump(mesh, "stone", at, size, rng, 13)
    # the bands: planes through the rock, a little wavy, so they go on from stone to stone and round their sides
    p, n, uv = (np.concatenate(mesh.parts["stone"][i]).astype(float) for i in range(3))
    planes = (((0.62, -0.78, 0.10), -0.62, 0.075), ((-0.45, 0.86, -0.22), 0.52, 0.10), ((0.80, 0.55, 0.15), 0.98, 0.055), ((0.20, 0.97, 0.12), 0.24, 0.045))

    def off(q, plane):
        d, h, _ = plane
        return q @ unit(np.array(d)) - h + 0.09 * noise(q, 0.55, 11) + 0.03 * noise(q, 0.16, 12)
    mid = p.reshape(-1, 3, 3).mean(1)
    band = np.zeros(len(mid), bool)
    for plane in planes: band |= np.abs(off(mid, plane)) < plane[2] * (0.75 + 0.5 * noise(mid, 0.4, 13))
    each = np.repeat(band, 3)
    mesh.parts.clear()
    mesh.add("stone", p[~each], n[~each], uv[~each], np.arange((~each).sum()))
    out = n / np.maximum(np.linalg.norm(n, axis=1, keepdims=True), 1e-9)
    mesh.add("green", p[each], n[each], uv[each], np.arange(each.sum()))
    # the metal: small flat nuggets half sunk in the green, thick along its middle
    face = out.reshape(-1, 3, 3)[:, 0]
    for plane in planes:
        near = np.flatnonzero((np.abs(off(mid, plane)) < 0.35 * plane[2]) & (mid[:, 1] > 0.05) & (face[:, 2] > -0.3))
        for i in rng.choice(near, min(len(near), 45), False):
            k = rng.uniform(0.014, 0.04)
            lump(copper, "copper", mid[i] + rng.normal(0, 0.012, 3) + face[i] * 0.1 * k, k, rng, 2)
    for _ in range(26):
        a, r = rng.uniform(-0.2, 3.3), rng.uniform(0.75, 1.35)
        lump(mesh, "green" if rng.uniform() < 0.3 else "stone", (r * math.cos(a), 0.02, 0.45 + 0.5 * r * math.sin(a)), rng.uniform(0.03, 0.1), rng, 2)
    return mesh, copper


def build(out, tex):
    def maps(name, color=(1, 1, 1), **more): return {**{k: f"{tex}/{name}_{k}.jpg" for k in ("albedo", "normal", "arm")}, "color": list(color), **more}
    def metal(*color): return maps("brass", color, metallic=1)
    common = {"cord": maps("wood", (1.0, 0.84, 0.6)), "leather": {"albedo": f"{tex}/canvas.jpg", "color": [0.3, 0.15, 0.07], "roughness": 0.65}, "cut": maps("wood", (1.2, 1.0, 0.8))}
    rust, bronze = maps("earth", (0.40, 0.33, 0.32)), metal(0.95, 0.55, 0.17)
    kinds = {
        "old": {"handle": maps("wood", (0.74, 0.70, 0.66)), "head": rust, "band": rust, "rivet": rust, "edge": maps("earth", (0.74, 0.70, 0.72))},
        "stone": {"handle": maps("wood", (0.98, 0.74, 0.5)), "head": maps("stone", (0.30, 0.40, 0.37)), "edge": maps("stone", (0.46, 0.60, 0.55))},
        "copper": {"handle": maps("wood", (1.05, 0.8, 0.55)), "head": metal(0.80, 0.36, 0.17), "band": metal(0.6, 0.26, 0.12), "rivet": bronze, "edge": metal(1.1, 0.62, 0.38)},
        "iron": {"handle": maps("wood", (0.92, 0.72, 0.5)), "head": metal(0.20, 0.205, 0.22), "band": metal(0.12, 0.12, 0.13), "rivet": bronze, "edge": metal(0.62, 0.63, 0.66)},
        "steel": {"handle": maps("wood", (0.52, 0.32, 0.20)), "head": metal(0.66, 0.70, 0.77), "band": bronze, "rivet": bronze, "edge": metal(1.15, 1.2, 1.28)}}
    count = {}
    for name, make, has in (("axe", axe, ("old", "stone", "copper", "iron", "steel")), ("pick", pick, ("old", "copper", "iron", "steel")), ("hand_saw", hand_saw, ("old", "copper", "iron", "steel")), ("crosscut_saw", crosscut, ("old", "iron", "steel"))):
        for kind in has:
            mesh = make(kind)
            mesh.save(out / f"tool_{name}_{kind}.gltf", {**common, **kinds[kind]})
            count[f"{name}_{kind}"] = mesh.triangles()
    mesh, copper = copper_seam()
    mesh.save(out / "copper_seam.gltf", {"stone": maps("cliff"), "green": maps("patina", (0.80, 0.98, 0.76))})
    copper.save(out / "copper_seam_metal.gltf", {"copper": metal(0.95, 0.42, 0.2)})
    count["copper_seam"] = mesh.triangles() + copper.triangles()
    return count
