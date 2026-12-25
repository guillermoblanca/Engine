"""The old automatons mended (elders.json): their body, head and right arm apart (they turn), each one's scarf and what its hand holds; the parts
they lacked, lying where they counted the days; and the wrench. Metres, +z forward. The app turns the head about HEAD and the arm about SHOULDER
(IncrementalApp.cpp kElderHead, kElderShoulder)."""
import math
import numpy as np
from gltfio import Mesh
from hands import loft, oval
from plants import tube, unit
from pueblo import along, old_automaton


UP, X, Z = np.array([0, 1.0, 0]), np.array([1.0, 0, 0]), np.array([0, 0, 1.0])
HEAD, SHOULDER, HAND = np.array([0, 1.51, 0.04]), np.array([-0.225, 1.382, 0.026]), np.array([-0.27, 0.99, 0.21])
SCARF = {"tomeu": (0.52, 0.16, 0.07), "biel": (0.17, 0.30, 0.10), "xisca": (0.10, 0.26, 0.42), "nofre": (0.62, 0.38, 0.08), "margalida": (0.72, 0.66, 0.56)}


def moved(mesh, by):
    for part in mesh.parts.values(): part[0] = [(p - by).astype(np.float32) for p in part[0]]
    return mesh


def joined(a, b):
    for name, part in b.parts.items(): a.parts[name] = part
    return a


def scarf(seed):
    """A strip of cloth wound about the neck, its two ends hanging on the chest."""
    mesh, rng = Mesh(), np.random.default_rng(seed)
    rings = []
    for a in np.linspace(0, 2 * math.pi, 41):
        out = np.array([math.sin(a), 0, math.cos(a)])
        fold = 0.007 * math.sin(5 * a + seed) + 0.004 * math.sin(11 * a)
        c = np.array([0, 1.455 - 0.022 * math.cos(a) + 0.5 * fold, 0.034]) + out * (0.112 + fold)
        rings.append(oval(c, out, UP, 0.024 + 0.4 * fold, 0.036 + fold, 2.6, 14))
    loft(mesh, "cloth", rings, 0.25)
    for s, long in ((-1, 0.30), (1, 0.22)):
        rows = []
        for t in np.linspace(0, 1, 14):
            y = 1.44 - long * t
            z = 0.150 + 0.045 * math.sin(math.pi * min(1, 1.3 * t)) + 0.006 * math.sin(9 * t + s)
            rows.append(oval(np.array([s * (0.022 + 0.05 * t) + 0.008 * math.sin(6 * t), y, z]), unit(np.array([1, 0, 0.12 * math.sin(7 * t + s)])), Z, 0.026 + 0.016 * t, 0.006 if t < 1 else 0.003, 2.6, 14))
        loft(mesh, "cloth", rows, 0.25)
    return mesh


# ---- what each hand holds, in the arm's frame moved back to the body's (HAND: the fist)
def hammer(mesh):
    way = unit(np.array([0, 0.10, 1.0]))
    along(mesh, "wood", HAND - way * 0.12, way, [(0, 0), (0.016, 0.004), (0.014, 0.12), (0.013, 0.40), (0.0, 0.41)], 14, 0.8, UP)
    at = HAND + way * 0.36
    down = unit(np.cross(X, way))
    along(mesh, "steel", at - down * 0.075, down, [(0, 0), (0.026, 0), (0.031, 0.008), (0.031, 0.045), (0.024, 0.055), (0.024, 0.095), (0.031, 0.105), (0.031, 0.142), (0.026, 0.15), (0, 0.15)], 20, 1, X)


def staff(mesh):
    pts = [np.array([HAND[0] - 0.01 + 0.012 * math.sin(4 * y), y, HAND[2] + 0.045 + 0.02 * math.sin(2.1 * y)]) for y in np.linspace(0.0, 1.62, 16)]
    tube(mesh, "bark", pts, np.linspace(0.019, 0.012, 16), 9, 0.5, 5)
    rng = np.random.default_rng(12)
    top = pts[-1]
    for k in range(9):   # a sprig of pine tied to its head
        a = 2.4 * k
        way = unit(np.array([math.cos(a), 0.9 + 0.5 * rng.uniform(), math.sin(a)]))
        root = top - UP * (0.17 - 0.02 * k)
        tube(mesh, "bark", [root, root + way * 0.05, root + way * 0.11 + UP * 0.01], [0.004, 0.0035, 0.002], 5, 0.3, k)
        for q in range(12):
            b = rng.uniform(0, 6.3)
            tip = root + way * (0.045 + 0.006 * q)
            tube(mesh, "needle", [tip, tip + unit(way + 0.8 * np.array([math.cos(b), 0.2, math.sin(b)])) * 0.055], [0.0016, 0.0006], 4, 0.2, q)


def basket(mesh):
    at = np.array([HAND[0], HAND[1] - 0.315, HAND[2] + 0.03])
    for k, y in enumerate(np.arange(0, 0.17, 0.0125)):
        r = 0.105 + 0.045 * (y / 0.17) ** 0.7
        pts = [at + np.array([1.25 * r * math.cos(a), y + 0.004 * math.sin(9 * a + math.pi * k), r * math.sin(a)]) for a in np.linspace(0, 2 * math.pi, 33)]
        tube(mesh, "wicker", pts, [0.0075] * 33, 6, 0.2, k)
    along(mesh, "wicker", at, UP, [(0, 0), (0.115, 0.0), (0.118, 0.012), (0, 0.012)], 20, 0.85, Z)
    pts = [at + np.array([0.19 * math.cos(a), 0.165 + 0.15 * math.sin(a), 0]) for a in np.linspace(0, math.pi, 21)]
    tube(mesh, "wicker", pts, [0.009] * 21, 8, 0.2, 3)
    rng = np.random.default_rng(3)
    for k in range(7):   # oranges
        a = 0.9 * k
        c = at + np.array([0.085 * math.cos(a) * (k > 0), 0.145 + 0.03 * (k == 0), 0.06 * math.sin(a) * (k > 0)])
        r = 0.035 + 0.004 * rng.uniform()
        along(mesh, "orange", c - UP * r, UP, [(r * math.sin(t), r - r * math.cos(t)) for t in np.linspace(0, math.pi, 10)], 14, 1, Z)


def spyglass(mesh):
    way = unit(np.array([0.10, 0.42, 1.0]))
    a = HAND - way * 0.05
    along(mesh, "brass", a, way, [(0, 0.0), (0.022, 0.0), (0.024, 0.01), (0.018, 0.02), (0.018, 0.12), (0.023, 0.125), (0.023, 0.135), (0.022, 0.24), (0.028, 0.245), (0.028, 0.255), (0.0265, 0.36), (0.033, 0.366), (0.033, 0.385), (0.027, 0.385), (0.026, 0.37), (0, 0.37)], 22, 1, UP)
    along(mesh, "leather", a, way, [(0.0235, 0.14), (0.0255, 0.142), (0.0255, 0.232), (0.0235, 0.235)], 22, 1, UP)


def lamp(mesh):
    at = np.array([HAND[0], HAND[1] - 0.30, HAND[2] + 0.03])
    along(mesh, "brass", at, UP, [(0, 0), (0.062, 0), (0.066, 0.01), (0.06, 0.035), (0.045, 0.045), (0, 0.045)], 22, 1, Z)
    along(mesh, "glass", at, UP, [(0.0, 0.046), (0.036, 0.047), (0.043, 0.09), (0.036, 0.145), (0.0, 0.15)], 20, 1, Z)
    along(mesh, "brass", at, UP, [(0.034, 0.145), (0.052, 0.147), (0.05, 0.16), (0.028, 0.185), (0.024, 0.2), (0, 0.202)], 22, 1, Z)
    for k in range(4):
        a = math.pi / 4 + k * math.pi / 2
        o = np.array([math.cos(a), 0, math.sin(a)])
        tube(mesh, "brass", [at + o * 0.055 + UP * 0.035, at + o * 0.057 + UP * 0.09, at + o * 0.046 + UP * 0.155], [0.003] * 3, 6, 0.2, k)
    pts = [at + np.array([0.052 * math.cos(a), 0.19 + 0.10 * math.sin(a), 0]) for a in np.linspace(0, math.pi, 15)]
    tube(mesh, "brass", pts, [0.0035] * 15, 7, 0.2, 9)


HELD = {"tomeu": hammer, "biel": staff, "xisca": basket, "nofre": spyglass, "margalida": lamp}


# ---- the parts, lying on the ground
def spring():
    mesh = Mesh()
    pts = []
    for t in np.linspace(0, 1, 170):   # a flat spiral let go: its end sprung up
        a, r = 2 * math.pi * 4.5 * t, 0.028 + 0.105 * t
        pts.append(np.array([r * math.cos(a), 0.022 + 0.006 * math.sin(3 * a) + 0.16 * max(0, t - 0.8) ** 1.4 * 5, r * math.sin(a)]))
    tube(mesh, "steel", pts, [0.0105] * len(pts), 8, 0.3, 1)
    along(mesh, "brass", (0, 0, 0), UP, [(0, 0), (0.026, 0), (0.026, 0.05), (0.02, 0.055), (0, 0.055)], 18, 1, Z)
    return mesh


def toothed(mesh, material, at, r, thick, teeth, hub):
    at = np.asarray(at, float)
    def outline(k):
        out = []
        for i in range(teeth):
            for f, h in ((0.0, 0), (0.22, 1), (0.5, 1), (0.72, 0)):
                a, q = 2 * math.pi * (i + f) / teeth, r * k + 0.16 * r * h
                out.append(at + np.array([q * math.cos(a), 0, q * math.sin(a)]))
        return np.array(out)
    lo, hi = outline(1.0), outline(1.0) + UP * thick
    loft(mesh, material, [at + (lo - at) * 0.45, lo, lo + UP * 0.002, hi - UP * 0.002, hi, at + UP * thick + (hi - at - UP * thick) * 0.72, at + UP * thick * 0.7 + (hi - at - UP * thick) * 0.70, at + UP * thick * 0.7 + (hi - at - UP * thick) * 0.42], 0.2)
    along(mesh, material, at, UP, [(0.45 * r, thick * 0.65), (hub, thick * 0.7), (hub, thick * 1.35), (hub * 0.55, thick * 1.35), (hub * 0.5, thick * 0.4), (0, thick * 0.4)], 22, 1, Z)


def gear():
    mesh = Mesh()
    toothed(mesh, "brass", (0, 0.012, 0), 0.115, 0.024, 18, 0.034)
    toothed(mesh, "steel", (0, 0.036, 0), 0.046, 0.028, 11, 0.018)
    return mesh


def key():
    """A winding key, lying: its square shank and its two wings."""
    mesh = Mesh()
    along(mesh, "steel", (0, 0.03, -0.12), Z, [(0, 0), (0.02, 0), (0.02, 0.055), (0.014, 0.06), (0.014, 0.19), (0.02, 0.2), (0, 0.205)], 16, 1, UP)
    for s in (-1, 1):
        c, pts = np.array([s * 0.068, 0.03, 0.115]), []
        for a in np.linspace(0, 2 * math.pi, 29): pts.append(c + np.array([0.066 * math.cos(a), 0.0, 0.05 * math.sin(a)]))
        tube(mesh, "brass", pts, [0.0115] * 29, 10, 0.2, 1)
    return mesh


def lens():
    mesh = Mesh()
    along(mesh, "brass", (0, 0.012, 0), unit(np.array([0.12, 1, 0.3])), [(0.062, 0), (0.084, 0.0), (0.088, 0.008), (0.088, 0.03), (0.08, 0.036), (0.066, 0.034), (0.062, 0.02)], 30, 1, X)
    along(mesh, "lens", (0, 0.012, 0), unit(np.array([0.12, 1, 0.3])), [(0.068, 0.012), (0.066, 0.022), (0.045, 0.036), (0.022, 0.042), (0, 0.044)], 30, 1, X)
    return mesh


def valve():
    """The valve of a lamp: a wheel of four spokes on its stem."""
    mesh = Mesh()
    n = unit(np.array([0.1, 1, 0.55]))
    s, t, c = unit(np.cross(n, X)), None, np.array([0, 0.075, 0.02])
    t = np.cross(n, s)
    pts = [c + 0.088 * (s * math.cos(a) + t * math.sin(a)) for a in np.linspace(0, 2 * math.pi, 37)]
    tube(mesh, "red", pts, [0.0105] * 37, 10, 0.2, 1)
    for k in range(4):
        a = math.pi / 4 + k * math.pi / 2
        o = s * math.cos(a) + t * math.sin(a)
        tube(mesh, "red", [c + o * 0.012, c + o * 0.05, c + o * 0.085], [0.0085, 0.0065, 0.0075], 8, 0.2, k)
    along(mesh, "brass", c - n * 0.085, n, [(0, 0), (0.017, 0), (0.017, 0.03), (0.026, 0.032), (0.026, 0.05), (0.013, 0.054), (0.013, 0.082), (0.02, 0.085), (0.02, 0.1), (0, 0.104)], 16, 1, X)
    return mesh


def wrench():
    """An adjustable wrench, its handle up from the fist at 0.22 m, the jaws at the top open to -x (as the tools of tools.py)."""
    mesh = Mesh()
    loft(mesh, "steel", [oval(np.array([0, y, 0]), X, Z, a, b, 3.0, 20) for y, a, b in ((0.02, 0.004, 0.003), (0.024, 0.022, 0.012), (0.06, 0.026, 0.014), (0.10, 0.022, 0.012), (0.30, 0.019, 0.011), (0.46, 0.021, 0.012), (0.52, 0.032, 0.016), (0.55, 0.034, 0.017))], 0.2)
    loft(mesh, "leather", [oval(np.array([0, y, 0]), X, Z, a, b, 3.0, 20) for y, a, b in ((0.10, 0.024, 0.014), (0.105, 0.0265, 0.0165), (0.31, 0.0235, 0.0155), (0.315, 0.021, 0.013))], 0.2)
    def bar(points, half, material="steel"):   # a flat jaw through (x, y, half its width)
        loft(mesh, material, [oval(np.array([x, y, 0]), unit(np.array([nx, ny, 0])), Z, w, half, 3.6, 18) for x, y, w, nx, ny in points], 0.2)
    bar([(0.03, 0.53, 0.03, 1, 0), (0.028, 0.60, 0.032, 1, 0.1), (0.018, 0.66, 0.034, 0.75, 0.6), (-0.03, 0.695, 0.03, 0.1, 1), (-0.085, 0.70, 0.024, 0, 1), (-0.105, 0.70, 0.018, 0, 1)], 0.018)
    bar([(0.02, 0.56, 0.02, 0, 1), (-0.04, 0.575, 0.024, 0, 1), (-0.085, 0.58, 0.02, 0, 1), (-0.10, 0.58, 0.015, 0, 1)], 0.0165)
    along(mesh, "brass", (-0.012, 0.525, 0), X, [(0, -0.02), (0.017, -0.02), (0.017, 0.02), (0, 0.02)], 18, 1, UP)
    along(mesh, "brass", (0, 0.045, -0.0155), Z, [(0, 0), (0.009, 0), (0.009, 0.031), (0, 0.031)], 14, 1, UP)
    return mesh


def build(out, tex):
    def maps(name, color=(1, 1, 1), **more): return {**{k: f"{tex}/{name}_{k}.jpg" for k in ("albedo", "normal", "arm")}, "color": list(color), **more}
    glow = {"color": [0.8, 0.5, 0.2], "roughness": 0.4, "emissive": [3.2, 1.7, 0.55]}
    mats = {"rust": maps("brass", (0.66, 0.40, 0.21), metallic=0.75), "rust_dark": maps("brass", (0.36, 0.20, 0.11), metallic=0.7), "dark": {"color": [0.012, 0.011, 0.01], "roughness": 0.35}, "glass": glow,
        "steel": maps("brass", (0.62, 0.66, 0.72), metallic=1), "brass": maps("brass", (1.05, 0.72, 0.28), metallic=1), "wood": maps("wood", (0.9, 0.68, 0.46)), "bark": maps("bark", (0.8, 0.7, 0.58)), "needle": {"color": [0.07, 0.15, 0.035], "roughness": 0.7},
        "wicker": maps("wood", (0.95, 0.72, 0.42)), "orange": {"color": [0.85, 0.27, 0.03], "roughness": 0.5}, "leather": {"albedo": f"{tex}/canvas.jpg", "color": [0.3, 0.15, 0.07], "roughness": 0.65},
        "lens": {"color": [0.10, 0.28, 0.30], "roughness": 0.05, "emissive": [0.02, 0.10, 0.11]}, "red": maps("plaster", (0.62, 0.10, 0.06))}
    count = {}

    def save(name, mesh, more=None):
        mesh.save(out / f"{name}.gltf", {**mats, **(more or {})})
        count[name] = mesh.triangles()
    save("elder_body", joined(*old_automaton("standing", "body")))
    save("elder_head", moved(joined(*old_automaton("standing", "head")), HEAD))
    save("elder_arm", moved(joined(*old_automaton("standing", "arm")), SHOULDER))
    for pose in ("seated", "fallen"): save(f"old_bot_{pose}_eyes", old_automaton(pose, "eyes")[0])
    for i, (who, held) in enumerate(HELD.items()):
        save(f"elder_scarf_{who}", scarf(i + 1), {"cloth": {"albedo": f"{tex}/canvas.jpg", "color": list(SCARF[who]), "roughness": 0.9}})
        mesh = Mesh()
        held(mesh)
        save(f"elder_held_{who}", moved(mesh, SHOULDER))
    for name, make in (("spring", spring), ("gear", gear), ("key", key), ("lens", lens), ("valve", valve)): save(f"part_{name}", make())
    save("tool_wrench", wrench())
    return count
