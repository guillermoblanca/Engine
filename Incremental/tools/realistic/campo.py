"""What the sickle, the rod and the hand lantern bring (hands.json, fishing.json): the three of them, the left glove that holds the lantern, the tufts of
esparto and their stubble, the float, the line and the five fish. The tools in metres, y up along the handle, the cutting edge toward -x, the fist at
0.22 m; the lantern and the fish hang from the origin."""
import math
import numpy as np
from gltfio import Mesh
from hands import glove, loft, oval
from house import lathe
from mine import ball
from plants import tube, unit
from tools import X, Z, UP, handle, rivets, wrap


def ribbon(mesh, material, a, b, thick):
    """A blade between two lines of points, its two faces `thick` apart at the first line and none at the second."""
    for s in (1, -1):
        p, idx = [], []
        for i, (u, v) in enumerate(zip(a, b)):
            p += [np.array(u) + Z * s * thick[i] / 2, np.array(v) + Z * s * 0.0003]
            if i:
                q = [2 * i - 2, 2 * i - 1, 2 * i, 2 * i, 2 * i - 1, 2 * i + 1]
                idx += q
        p = np.array(p)
        if np.dot(np.cross(p[idx[1]] - p[idx[0]], p[idx[2]] - p[idx[0]]), Z * s) < 0: idx = idx[::-1]
        mesh.add(material, p, [Z * s] * len(p), p[:, :2] / 0.16, idx)


def sickle():
    mesh = Mesh()
    handle(mesh, 0.085, 0.365, 0.0195, 0.0165, 0.0, 1.3)
    loft(mesh, "band", [oval(np.array([0, y, 0]), X, Z, 0.0205 * k, 0.0185 * k, 2.2, 16) for y, k in ((0.338, 0.86), (0.341, 1), (0.366, 1), (0.369, 0.8))], 0.16)
    tube(mesh, "head", [np.array(q) for q in ((0, 0.36, 0), (0.004, 0.40, 0), (0.026, 0.435, 0), (0.05, 0.47, 0))], [0.0062, 0.006, 0.0055, 0.005], 8, 0.16, 1)
    # the crescent: the spine a circle, the edge another nearer the hand, both meeting at the point
    n, spine, mid, edge = 46, [], [], []
    for i in range(n + 1):
        t = i / n
        a = math.radians(-32 + 222 * t)
        wide = 0.040 * (0.55 + 0.45 * math.sin(math.pi * min(1, t * 1.6 + 0.18))) * (1 - t ** 5) + 0.0004
        c, r = np.array([-0.125, 0.575, 0]), 0.205 * (1 + 0.10 * t)
        d = np.array([math.cos(a), math.sin(a), 0])
        spine.append(c + d * r); mid.append(c + d * (r - 0.72 * wide)); edge.append(c + d * (r - wide))
    ribbon(mesh, "head", spine, mid, [0.0042] * (n + 1))
    ribbon(mesh, "edge", mid, edge, [0.0026] * (n + 1))
    tube(mesh, "head", spine, [0.0024 * (1 - 0.6 * i / n) for i in range(n + 1)], 6, 0.16, 2)
    return mesh


ROD = 2.75


def rod():
    """A cane, joint by joint, thinner to the tip; the cord of the grip, the rings the line goes through and the line itself along it."""
    mesh = Mesh()
    joints = np.concatenate([[0.0], np.cumsum(np.linspace(0.17, 0.31, 11))]); joints *= ROD / joints[-1]
    bow = lambda y: -0.05 * (y / ROD) ** 2
    pts, radii = [], []
    for a, b in zip(joints[:-1], joints[1:]):
        for k, f in ((0.0, 1.16), (0.06, 0.98), (0.5, 0.95), (0.94, 0.99)):
            y = a + (b - a) * k
            pts.append(np.array([bow(y), y, 0])); radii.append((0.0155 - 0.0115 * (y / ROD) ** 0.8) * f)
    pts.append(np.array([bow(ROD), ROD, 0])); radii.append(0.003)
    tube(mesh, "cane", pts, radii, 10, 0.4, 3)
    wrap(mesh, "cord", 0.12, 0.36, 0.0150, 0.0150, 0.0040)
    wrap(mesh, "cord", 0.62, 0.68, 0.0140, 0.0140, 0.0030)
    for y in joints[4:]:
        r = 0.0155 - 0.0115 * (y / ROD) ** 0.8
        q = np.linspace(0, 2 * math.pi, 13)
        tube(mesh, "band", [np.array([bow(y) + r + 0.010 + 0.010 * math.cos(k), y, 0.010 * math.sin(k)]) for k in q], [0.0016] * 13, 5, 0.1, 4)
    tube(mesh, "line", [np.array([bow(y) + 0.0155 - 0.0115 * (y / ROD) ** 0.8 + 0.010, y, 0]) for y in joints[2:]], [0.0012] * (len(joints) - 2), 4, 0.1, 5)
    # the line kept on two pegs over the grip
    for k in np.linspace(-0.018, 0.018, 9):
        q = np.linspace(0, 2 * math.pi, 17)
        tube(mesh, "line", [np.array([0.020 + 0.012 * math.cos(a), 0.50 + 0.055 * math.sin(a), k]) for a in q], [0.0019] * 17, 5, 0.1, 6)
    return mesh


def lantern():
    """A tin lantern hung from its ring at the origin; its glass apart."""
    mesh, glass = Mesh(), Mesh()
    q = np.linspace(-0.35, math.pi + 0.35, 17)
    tube(mesh, "tin", [np.array([0.052 * math.cos(a), -0.052 + 0.052 * math.sin(a), 0]) for a in q], [0.0030] * 17, 7, 0.1, 1)
    lathe(mesh, "tin", (0, -0.330, 0), [(0.001, 0), (0.060, 0), (0.064, 0.006), (0.064, 0.034), (0.056, 0.042), (0.030, 0.046), (0.022, 0.060), (0.001, 0.060)], 28, 0.16)
    lathe(mesh, "tin", (0, -0.150, 0), [(0.001, 0), (0.058, 0), (0.063, 0.006), (0.060, 0.016), (0.034, 0.044), (0.030, 0.050), (0.030, 0.066), (0.036, 0.070), (0.020, 0.084), (0.001, 0.088)], 28, 0.16)
    for k in range(4):
        a = math.radians(45 + 90 * k)
        at = lambda r, y: np.array([r * math.cos(a), y, r * math.sin(a)])
        tube(mesh, "tin", [at(0.057, -0.300), at(0.066, -0.27), at(0.066, -0.19), at(0.057, -0.145)], [0.0026] * 4, 6, 0.1, 2)
    for y in (-0.262, -0.200):
        q = np.linspace(0, 2 * math.pi, 29)
        tube(mesh, "tin", [np.array([0.066 * math.cos(a), y, 0.066 * math.sin(a)]) for a in q], [0.0016] * 29, 5, 0.1, 3)
    lathe(glass, "glass", (0, -0.288, 0), [(0.036, 0), (0.046, 0.030), (0.049, 0.070), (0.046, 0.110), (0.038, 0.138)], 28, 0.16)
    return mesh, glass


def left_glove():
    mesh = glove()
    for part in mesh.parts.values():
        for a in part[0] + part[1]: a[:, 0] *= -1
        part[3] = [i.reshape(-1, 3)[:, ::-1].reshape(-1) for i in part[3]]
    return mesh


def esparto(cut):
    """A tussock: thin blades that rise from one foot and arch out, some of last year's among them; cut, the stubble."""
    mesh, rng = Mesh(), np.random.default_rng(311)
    for i in range(95 if cut else 190):
        a, r = rng.uniform(0, 6.283), 0.17 * math.sqrt(rng.uniform())
        d = np.array([math.cos(a), 0, math.sin(a)])
        foot = d * r + np.array([0, -0.04, 0])
        dry = rng.uniform() < (0.75 if cut else 0.30)
        if cut:
            tall = rng.uniform(0.09, 0.16)
            tip = foot + np.array([0, tall, 0]) + d * tall * rng.uniform(0.0, 0.4)
            tube(mesh, "dry" if dry else "green", [foot, tip], [0.0024, 0.0019], 3, 0.3, i)
            continue
        long, lean = rng.uniform(0.55, 1.0), rng.uniform(0.05, 0.75) * (0.35 + r / 0.17)
        side = np.array([-d[2], 0, d[0]]) * rng.normal(0, 0.12)
        pts = []
        for t in np.linspace(0, 1, 6):
            bend = lean * t + 0.55 * lean * t ** 3
            pts.append(foot + long * (np.array([0, t * math.cos(0.9 * bend) , 0]) + (d + side) * t * math.sin(0.9 * bend)))
        tube(mesh, "dry" if dry else "green", pts, [0.0027, 0.0025, 0.0022, 0.0018, 0.0012, 0.0003], 3, 0.3, i)
        if i % 21 == 0:   # (an ear over the rest)
            top = foot + np.array([0, 0, 0]) + long * 1.15 * unit(np.array([0, 1, 0]) + d * 0.18)
            tube(mesh, "dry", [foot, top], [0.0020, 0.0012], 3, 0.3, i)
            tube(mesh, "ear", [top - unit(top - foot) * 0.13, top - unit(top - foot) * 0.05, top + unit(top - foot) * 0.03], [0.003, 0.0075, 0.001], 5, 0.3, i)
    return mesh


def cork():
    mesh = Mesh()
    lathe(mesh, "cork", (0, -0.030, 0), [(0.001, 0), (0.020, 0.008), (0.029, 0.030), (0.027, 0.040)], 18, 0.1)
    lathe(mesh, "red", (0, -0.030, 0), [(0.0275, 0.040), (0.024, 0.054), (0.012, 0.066), (0.004, 0.070), (0.004, 0.125), (0.001, 0.127)], 18, 0.1)
    return mesh


def line():
    """A metre of line along +z, a millimetre thick: scaled to what it spans."""
    mesh = Mesh()
    tube(mesh, "line", [np.array([0, 0, z]) for z in (0.0, 0.5, 1.0)], [0.001] * 3, 4, 0.1, 1)
    return mesh


def body(mesh, rows, sides=22, bend=lambda t: 0.0):
    """A fish hung by its mouth: rows of (metres down, half its height, half its thickness, the middle's shift toward the back); back, side and belly in their own colours."""
    names = lambda a: "back" if math.cos(a) > 0.45 else "belly" if math.cos(a) < -0.55 else "side"
    at = lambda i, a: np.array([rows[i][3] + math.cos(a) * rows[i][1], -rows[i][0], math.sin(a) * rows[i][2] + bend(rows[i][0])])
    for i in range(len(rows) - 1):
        for k in range(sides):
            a, b = 2 * math.pi * k / sides, 2 * math.pi * (k + 1) / sides
            p = [at(i, a), at(i, b), at(i + 1, a), at(i + 1, b)]
            n = [unit(np.array([math.cos(q) / max(rows[j][1], 1e-4), 0, math.sin(q) / max(rows[j][2], 1e-4)])) for j, q in ((i, a), (i, b), (i + 1, a), (i + 1, b))]
            idx = [0, 1, 2, 1, 3, 2]
            if np.dot(np.cross(p[1] - p[0], p[2] - p[0]) + np.cross(p[3] - p[1], p[2] - p[1]), n[0]) < 0: idx = idx[::-1]
            mesh.add(names((a + b) / 2), p, n, [(q[1] / 0.08, q[2] / 0.08) for q in p], idx)


def fin(mesh, pts, z=0.0, tilt=0.0, name="fin"):
    """A flat fin, both faces: the points of its fan, the first its root."""
    p = np.array([[x, y, z + tilt * abs(x)] for x, y in pts])
    idx = [k for i in range(1, len(p) - 1) for k in (0, i, i + 1)]
    for s, order in ((1, idx), (-1, idx[::-1])): mesh.add(name, p + [0, 0, 0.0004 * s], [Z * s] * len(p), p[:, :2] / 0.08, order)


def eyes(mesh, x, y, z, r):
    for s in (-1, 1):
        ball(mesh, "eye_rim", (x, y, s * (z - r * 0.35)), r, 1.0, 10)
        ball(mesh, "eye", (x, y, s * (z + r * 0.12)), r * 0.62, 1.0, 10)


def bream(long, deep, thick):
    """A sea bream or a trout: how long, how deep and how thick at its shoulder."""
    mesh = Mesh()
    shape = ((0.0, 0.05), (0.03, 0.24), (0.09, 0.50), (0.18, 0.80), (0.30, 0.98), (0.42, 1.0), (0.55, 0.88), (0.68, 0.62), (0.78, 0.38), (0.86, 0.24), (0.90, 0.25))
    body(mesh, [(t * long, deep * k, thick * min(1, k * 1.15) * (1 - 0.35 * t), 0.10 * deep * math.sin(math.pi * t)) for t, k in shape])
    y = lambda t: -t * long
    fin(mesh, [(0, y(0.88)), (deep * 0.95, y(1.12)), (deep * 0.35, y(1.03)), (0, y(1.0)), (-deep * 0.35, y(1.03)), (-deep * 0.95, y(1.12))])
    fin(mesh, [(deep * 0.6, y(0.5)), (deep * 1.02, y(0.24)), (deep * 1.42, y(0.31)), (deep * 1.36, y(0.46)), (deep * 1.12, y(0.62)), (deep * 0.6, y(0.72))])
    fin(mesh, [(-deep * 0.4, y(0.66)), (-deep * 0.80, y(0.58)), (-deep * 1.12, y(0.66)), (-deep * 0.6, y(0.77))])
    fin(mesh, [(-deep * 0.5, y(0.36)), (-deep * 0.90, y(0.30)), (-deep * 1.22, y(0.44)), (-deep * 0.8, y(0.42))])
    for s in (-1, 1): fin(mesh, [(-deep * 0.1, y(0.27)), (-deep * 0.02, y(0.36)), (-deep * 0.34, y(0.47)), (-deep * 0.42, y(0.36))], s * thick * 1.02, 0.0)
    eyes(mesh, deep * 0.26, y(0.10), thick * 0.62, max(0.0075, deep * 0.11))
    return mesh


def eel():
    mesh = Mesh()
    bend = lambda d: 0.045 * math.sin(d * 8.5)
    body(mesh, [(d, 0.021 * k, 0.018 * k, 0.03 * math.sin(d * 6.0)) for d, k in ((0, 0.12), (0.012, 0.5), (0.04, 0.8), (0.09, 1.0), (0.18, 1.05), (0.27, 1.0), (0.36, 0.95), (0.45, 0.85), (0.53, 0.68), (0.60, 0.45), (0.66, 0.2), (0.69, 0.04))], 16, bend)
    eyes(mesh, 0.006, -0.028, 0.0125, 0.0042)
    return mesh


def squid():
    """Hung by its arms: the head under them, the mantle and its two fins below."""
    mesh = Mesh()
    body(mesh, [(d, r, r * 0.92, 0.0) for d, r in ((0.10, 0.018), (0.115, 0.027), (0.145, 0.027), (0.155, 0.022), (0.158, 0.036), (0.20, 0.044), (0.28, 0.041), (0.35, 0.029), (0.41, 0.012), (0.435, 0.002))], 20)
    for s in (-1, 1): fin(mesh, [(0.01 * s, -0.30), (0.055 * s, -0.31), (0.085 * s, -0.345), (0.05 * s, -0.395), (0.0, -0.435)], 0.0, 0.0, "back")
    rng = np.random.default_rng(5)
    for k in range(8):
        a = 2 * math.pi * k / 8
        d = np.array([math.cos(a), 0, math.sin(a)])
        q = [np.array([0, -0.108, 0]) + d * 0.012, np.array([0, -0.07, 0]) + d * rng.uniform(0.018, 0.03), np.array([0, -0.035, 0]) + d * rng.uniform(0.01, 0.03), np.array([0, rng.uniform(-0.01, 0.005), 0]) + d * 0.006]
        tube(mesh, "side", q, [0.0062, 0.005, 0.0035, 0.001], 6, 0.1, k)
    eyes(mesh, 0.0, -0.128, 0.0245, 0.0095)
    return mesh


def build(out, tex):
    def maps(name, color=(1, 1, 1), **more): return {**{k: f"{tex}/{name}_{k}.jpg" for k in ("albedo", "normal", "arm")}, "color": list(color), **more}
    def flat(color, rough=0.8, **more): return {"color": list(color), "roughness": rough, **more}
    iron, count = maps("brass", (0.20, 0.205, 0.22), metallic=1), {}

    def save(name, mesh, mats):
        mesh.save(out / f"{name}.gltf", mats)
        count[name] = mesh.triangles()
    wood = maps("wood", (0.98, 0.76, 0.52))
    cord = maps("wood", (1.0, 0.84, 0.6))
    save("tool_sickle", sickle(), {"handle": wood, "band": maps("brass", (0.95, 0.55, 0.17), metallic=1), "head": iron, "edge": maps("brass", (0.70, 0.71, 0.74), metallic=1)})
    save("tool_rod", rod(), {"cane": maps("wood", (1.15, 0.92, 0.55)), "cord": cord, "band": iron, "line": flat((0.70, 0.62, 0.42), 0.9)})
    mesh, glass = lantern()
    tin = maps("brass", (0.42, 0.30, 0.17), metallic=0.9)
    save("tool_lantern", mesh, {"tin": tin})
    save("tool_lantern_lit", glass, {"glass": flat((0.8, 0.42, 0.12), 0.4, emissive=[1.7, 0.78, 0.22])})
    mats = {"leather": {"albedo": f"{tex}/canvas.jpg", "color": [0.36, 0.185, 0.085], "roughness": 0.62}, "strap": {"albedo": f"{tex}/canvas.jpg", "color": [0.13, 0.065, 0.035], "roughness": 0.5},
        "seam": flat((0.30, 0.19, 0.10)), "linen": {"albedo": f"{tex}/canvas.jpg", "color": [0.78, 0.74, 0.66], "roughness": 0.95}}
    save("glove_left", left_glove(), mats)
    grass = {"green": flat((0.27, 0.31, 0.13), 0.75), "dry": flat((0.55, 0.45, 0.24), 0.85), "ear": flat((0.66, 0.55, 0.32), 0.9)}
    save("esparto", esparto(False), grass)
    save("esparto_cut", esparto(True), grass)
    save("fish_float", cork(), {"cork": maps("wood", (1.0, 0.8, 0.55)), "red": flat((0.62, 0.05, 0.03), 0.35)})
    save("fish_line", line(), {"line": flat((0.80, 0.78, 0.70), 0.6)})
    eye = {"eye": flat((0.01, 0.01, 0.012), 0.15), "eye_rim": flat((0.72, 0.62, 0.30), 0.3)}

    def skin(back, side, belly, fins): return {"back": flat(back, 0.32), "side": flat(side, 0.28, metallic=0.35), "belly": flat(belly, 0.35), "fin": flat(fins, 0.5), **eye}
    save("fish_bream", bream(0.24, 0.052, 0.020), skin((0.20, 0.22, 0.23), (0.56, 0.58, 0.58), (0.78, 0.77, 0.72), (0.25, 0.25, 0.24)))
    save("fish_gilt", bream(0.36, 0.068, 0.030), skin((0.16, 0.20, 0.26), (0.62, 0.60, 0.50), (0.84, 0.80, 0.66), (0.42, 0.36, 0.22)))
    save("fish_trout", bream(0.30, 0.036, 0.022), skin((0.17, 0.17, 0.08), (0.48, 0.40, 0.24), (0.76, 0.66, 0.44), (0.40, 0.27, 0.13)))
    save("fish_eel", eel(), skin((0.07, 0.075, 0.045), (0.20, 0.19, 0.10), (0.62, 0.58, 0.40), (0.1, 0.1, 0.06)))
    save("fish_squid", squid(), skin((0.52, 0.22, 0.18), (0.74, 0.50, 0.44), (0.86, 0.72, 0.66), (0.6, 0.3, 0.25)))
    return count
