"""The zip line of the mine (rides.json): its tower with the platform, the mast half way, the frame at the cove, the trolley, a metre of cable and the
old one, fallen. Metres, y up, the front (+z) down the line; every post's saddle is at its own height of rides.json, over the middle."""
import math
import numpy as np
from gltfio import Mesh
from fuster import stick
from house import UP, box, lathe, pole
from mine import timber
from station import coil
from plants import tube, unit

TOWER, MAST, END, DECK = 6.0, 10.0, 3.4, 3.58


def saddle(mesh, y, top):
    """What carries the cable: an iron plate under the beam and the grooved shoe the cable lies in."""
    stick(mesh, (0, top + 0.02, 0), (0, y + 0.03, 0), 0.05, 0.02, np.random.default_rng(1), "iron", (0, 0, 1))
    tube(mesh, "iron", [(0, y - 0.03 * abs(z / 0.16) ** 2 + 0.005, z) for z in np.linspace(-0.16, 0.16, 7)], [0.03] * 7, 8, 0.3, 2)
    for z in (-0.05, 0.05): lathe(mesh, "iron", (0, y + 0.1, z), [(0, 0), (0.02, 0), (0.02, 0.03), (0, 0.03)], 8)


def lash(mesh, at, r, turns=4, axis=1):
    """Rope wound round a joint."""
    at = np.asarray(at, float)
    pts = []
    for a in np.linspace(0, 6.28 * turns, 12 * turns):
        q = [r * math.cos(a), 0.02 * (a / 6.28 - turns / 2), r * math.sin(a)]
        pts.append(at + (q if axis == 1 else [q[1], q[0], q[2]]))
    tube(mesh, "rope", pts, [0.014] * len(pts), 5, 0.2, 1)


def tower():
    mesh, rng = Mesh(), np.random.default_rng(2101)
    foot, head = 0.86, 0.7
    for x in (-1, 1):
        for z in (-1, 1):
            tall = TOWER + 0.35 if z > 0 else DECK + 0.95
            timber(mesh, (x * foot, -0.5, z * foot), (x * (foot - (foot - head) * tall / 5.7), tall, z * (foot - (foot - head) * tall / 5.7)), 0.15, 0.15, rng, (1, 0, 0))
            box(mesh, "stone", (x * foot, 0.02, z * foot), (0.36, 0.2, 0.36), rng=rng)
        # its sides, braced in a cross, with a rail over the deck
        for a, b in ((0.35, DECK - 0.3), (DECK - 0.3, 0.35)): stick(mesh, (x * 0.93, a, -0.8), (x * 0.86, b, 0.8), 0.09, 0.035, rng, "beam", (1, 0, 0))
        for y in (DECK + 0.45, DECK + 0.88): stick(mesh, (x * 0.8, y, -0.76), (x * 0.8, y, 0.76), 0.07, 0.035, rng, "beam", (1, 0, 0))
        stick(mesh, (x * 0.72, TOWER - 0.55, 0.72), (x * 0.18, TOWER + 0.14, 0.72), 0.09, 0.07, rng, "beam")
    for z in (-0.8, 0.8): timber(mesh, (-0.98, DECK - 0.17, z), (0.98, DECK - 0.17, z), 0.12, 0.16, rng, (0, 0, 1))
    stick(mesh, (-0.92, 0.5, 0.86), (0.84, DECK - 0.4, 0.82), 0.09, 0.035, rng, "beam")
    for k in range(9):   # the deck: old boards, one a little short
        z = -0.86 + 0.215 * k
        box(mesh, "plank", (rng.normal(0, 0.012), DECK - 0.03 + rng.normal(0, 0.004), z), (1.92 - (0.16 if k == 6 else 0), 0.045, 0.2), rng=rng)
    timber(mesh, (-1.02, TOWER + 0.24, 0.7), (1.02, TOWER + 0.24, 0.7), 0.17, 0.17, rng, (0, 0, 1))
    timber(mesh, (0, TOWER + 0.2, -0.75), (0, TOWER + 0.2, 0.85), 0.12, 0.14, rng, (1, 0, 0))
    timber(mesh, (-0.62, TOWER + 0.02, -0.72), (0.62, TOWER + 0.02, -0.72), 0.1, 0.12, rng, (0, 0, 1))
    for x in (-1, 1): timber(mesh, (x * 0.76, DECK + 0.8, -0.74), (x * 0.6, TOWER + 0.08, -0.72), 0.11, 0.11, rng, (1, 0, 0))
    saddle(mesh, TOWER, TOWER + 0.15)
    # the ladder behind
    for x in (-0.24, 0.24): stick(mesh, (x, -0.1, -1.5), (x, DECK + 0.5, -0.95), 0.05, 0.075, rng, "beam")
    for k in range(10):
        t = (0.32 * k + 0.3) / (DECK + 0.6)
        z = -1.5 + 0.55 * t
        stick(mesh, (-0.29, 0.32 * k + 0.2, z), (0.29, 0.32 * k + 0.2, z), 0.034, 0.034, rng, "beam")
    for x in (-0.24, 0.24): lash(mesh, (x, DECK + 0.02, -1.0), 0.055)
    # the drum below that holds the cable's end, with its crank
    for x in (-0.44, 0.44):
        for z in (-0.32, 0.32): timber(mesh, (x, 0, z), (x, 0.72, 0), 0.08, 0.08, rng, (1, 0, 0))
        tube(mesh, "iron", [(x * 0.72, 0.62, 0), (x * 0.72 + 0.03 * np.sign(x), 0.62, 0)], [0.24, 0.24], 20, 0.4, 3)
    tube(mesh, "beam", [(-0.52, 0.62, 0), (0.52, 0.62, 0)], [0.1, 0.1], 14, 0.4, 4)
    tube(mesh, "iron", [(0.5, 0.62, 0), (0.62, 0.62, 0), (0.62, 0.4, 0.06), (0.76, 0.4, 0.06)], [0.016] * 4, 8, 0.3, 5)
    return mesh


def mast():
    mesh = Mesh()
    rng = np.random.default_rng(2201)
    top = MAST + 0.42
    at = lambda x, z, y: np.array([x * (2.1 - 1.0 * y / top), y, z * (0.95 - 0.83 * y / top)])
    for x in (-1, 1):
        for z in (-1, 1):
            pole(mesh, at(x, z, -0.6), at(x, z, top + 0.25), 0.13, 2210 + 2 * x + z, 0.12, 10, "bark")
            for k in range(5):
                q = at(x, z, 0) + [0.3 * math.cos(1.26 * k + x), 0.05, 0.3 * math.sin(1.26 * k + x)]
                lathe(mesh, "stone", q - [0, 0.14, 0], [(0, 0), (0.17, 0.02), (0.19 + rng.uniform(-0.03, 0.03), 0.12), (0.12, 0.24 + rng.uniform(-0.04, 0.05)), (0, 0.27)], 7)
        for y in (1.7, 4.2, 6.4): pole(mesh, at(x, -1.12, y), at(x, 1.12, y), 0.06, 2230 + int(10 * y) + x, 0.1, 8, "bark")
        for y in (1.7, 4.2, 6.4): [lash(mesh, at(x, z, y), 0.15 - 0.004 * y) for z in (-1, 1)]
        pole(mesh, at(x, -1, 1.8), at(x, 1, 4.1), 0.05, 2250 + x, 0.1, 8, "bark")
        pole(mesh, at(x, 1, 4.3), at(x, -1, 6.3), 0.05, 2260 + x, 0.1, 8, "bark")
        # from the beam down to the legs, clear of who goes through
        pole(mesh, (x * 0.42, top, 0), (x * 1.24, MAST - 0.62, 0), 0.055, 2270 + x, 0.08, 8, "bark")
    for y, z in ((3.0, -1), (3.0, 1), (5.4, -1), (5.4, 1)): pole(mesh, at(-1.05, z, y), at(1.05, z, y), 0.065, 2280 + int(10 * y) + z, 0.08, 8, "bark")
    timber(mesh, (-1.5, top + 0.02, 0), (1.5, top + 0.02, 0), 0.19, 0.2, rng, (0, 0, 1))
    for x in (-1.07, 1.07): lash(mesh, (x, top + 0.05, 0), 0.17, 5)
    saddle(mesh, MAST, top - 0.08)
    return mesh


def end():
    mesh, rng = Mesh(), np.random.default_rng(2301)
    for x in (-1, 1):
        timber(mesh, (x * 0.6, -0.6, 0), (x * 0.54, END + 0.4, 0), 0.17, 0.17, rng, (1, 0, 0))
        timber(mesh, (x * 0.6, -0.4, 0.85), (x * 0.56, END - 0.5, 0.05), 0.13, 0.13, rng, (1, 0, 0))   # the stays, on the far side
        stick(mesh, (x * 0.56, END - 0.45, 0), (x * 0.2, END + 0.16, 0), 0.09, 0.07, rng, "beam")
        box(mesh, "stone", (x * 0.6, 0.0, 0), (0.4, 0.22, 0.4), rng=rng)
        box(mesh, "stone", (x * 0.6, 0.0, 0.83), (0.34, 0.2, 0.34), rng=rng)
    timber(mesh, (-0.8, END + 0.24, 0), (0.8, END + 0.24, 0), 0.18, 0.18, rng, (0, 0, 1))
    stick(mesh, (-0.6, 0.75, 0.02), (0.6, 0.75, 0.02), 0.12, 0.05, rng, "beam")
    saddle(mesh, END, END + 0.16)
    # a straw sack hung against the posts, for who does not let go in time
    prof = [(0, -0.42), (0.2, -0.4), (0.27, -0.25), (0.285, 0), (0.27, 0.27), (0.2, 0.4), (0.06, 0.45), (0.075, 0.52), (0, 0.53)]
    lathe(mesh, "sack", (0, 1.62, -0.16), prof, 20, 0.5)
    for x in (-1, 1): tube(mesh, "rope", [(0, 2.1, -0.16), (x * 0.3, 2.45, -0.08), (x * 0.52, END + 0.12, 0)], [0.014] * 3, 6, 0.2, 3)
    lash(mesh, (0, 2.08, -0.16), 0.08, 3)
    # what is left of the cable, made fast to a stake
    tube(mesh, "cable", [(0, END, 0), (0, END - 0.35, 0.35), (0, 0.35, 1.05), (0, 0.1, 1.17)], [0.012] * 4, 6, 0.2, 4)
    pole(mesh, (0, -0.5, 1.32), (0, 0.42, 1.14), 0.07, 2310, 0.1, 9, "bark")
    return mesh


def trolley():
    """The wheels on the cable (its bottom of the groove at y = 0), a strap and the bar for the hands."""
    mesh, rng = Mesh(), np.random.default_rng(2401)
    for z in (-0.09, 0.09):
        for s in (-1, 1):   # each wheel lies on its side, its axle along x
            ring = [(0.0, 0.0), (0.05, 0.0), (0.05, 0.004), (0.036, 0.014), (0.0, 0.014)]
            p = [(s * h, 0.036 + r * math.cos(a), z + r * math.sin(a)) for r, h in ring[1:4] for a in np.linspace(0, 6.283, 17)]
            idx = [i for k in range(2) for j in range(16) for i in (k * 17 + j, (k + 1) * 17 + j, k * 17 + j + 1, k * 17 + j + 1, (k + 1) * 17 + j, (k + 1) * 17 + j + 1)]
            n = [(0, math.cos(a), math.sin(a)) for _ in range(3) for a in np.linspace(0, 6.283, 17)]
            mesh.add("steel", p, n, [(q[1] * 3, q[2] * 3) for q in p], idx if s > 0 else [idx[i + o] for i in range(0, len(idx), 3) for o in (0, 2, 1)])
    for x in (-0.026, 0.026):
        box(mesh, "iron", (x, 0.02, 0), (0.006, 0.13, 0.27), rng=rng)
        for z in (-0.09, 0.09): tube(mesh, "iron", [(x, 0.036, z), (x * 1.5, 0.036, z)], [0.012, 0.012], 8, 0.3, 1)
    tube(mesh, "iron", [(0, -0.04, 0), (0.03, -0.08, 0), (0, -0.12, 0), (-0.03, -0.08, 0), (0, -0.04, 0)], [0.007] * 5, 7, 0.3, 2)
    for x in (-1, 1): stick(mesh, (0, -0.1, 0), (x * 0.2, -0.43, 0), 0.035, 0.006, rng, "leather", (0, 0, 1))
    tube(mesh, "handle", [(-0.3, -0.45, 0), (0, -0.452, 0), (0.3, -0.45, 0)], [0.017, 0.019, 0.017], 12, 0.4, 3)
    for x in (-0.2, 0.2): tube(mesh, "leather", [(x - 0.05, -0.45, 0), (x + 0.05, -0.45, 0)], [0.0225, 0.0225], 12, 0.2, 4)
    return mesh


def cable():
    mesh = Mesh()
    tube(mesh, "cable", [(0, 0, 0), (0, 0, 0.5), (0, 0, 1)], [0.012] * 3, 6, 0.2, 1)
    return mesh


def fallen():
    """The old cable: its end hanging from the tower's saddle, the rest in the grass."""
    mesh, rng = Mesh(), np.random.default_rng(2501)
    tube(mesh, "rust", [(0, 0.86, 0), (0.02, 2.6, -0.62), (0, TOWER, -0.3), (0, TOWER, 0.12), (0.03, TOWER - 0.35, 0.42), (0.05, TOWER - 1.3, 0.5), (0.02, TOWER - 1.9, 0.47)], [0.011] * 7, 6, 0.2, 1)
    for k in range(5):
        a = 1.2566 * k
        tube(mesh, "rust", [(0.02, TOWER - 1.9, 0.47), (0.02 + 0.05 * math.cos(a), TOWER - 1.99, 0.47 + 0.05 * math.sin(a))], [0.004, 0.003], 4, 0.2, k)
    coil(mesh, (-0.25, 0.0, 1.45), 0.36, 5, "y", "rust")
    pts = [(0.1 + 0.25 * math.sin(1.7 * t), 0.02, 1.55 + 1.7 * t) for t in np.linspace(0, 1, 12)]
    tube(mesh, "rust", pts, [0.011] * len(pts), 5, 0.2, 2)
    return mesh


def build(out, tex):
    def maps(name, color=(1, 1, 1), **more): return {**{k: f"{tex}/{name}_{k}.jpg" for k in ("albedo", "normal", "arm")}, "color": list(color), **more}
    mats = {"beam": maps("wood", (0.9, 0.88, 0.86)), "plank": maps("wood", (0.8, 0.76, 0.72)), "handle": maps("wood", (1.05, 0.82, 0.58)), "bark": maps("plates", (1.5, 1.4, 1.3)), "cut": maps("wood", (1.2, 1.0, 0.8)),
        "rope": maps("wood", (1.1, 0.96, 0.74)), "stone": maps("stone", (0.92, 0.8, 0.64)), "sack": maps("earth", (1.3, 1.25, 1.1)), "leather": maps("clay", (0.3, 0.22, 0.15)),
        "iron": maps("earth", (0.34, 0.33, 0.34)), "steel": maps("brass", (0.62, 0.64, 0.68), metallic=0.9), "cable": maps("brass", (0.42, 0.42, 0.43), metallic=0.7), "rust": maps("brass", (0.5, 0.26, 0.14), metallic=0.5)}
    count = {}
    for name, make in (("zip_tower", tower), ("zip_mast", mast), ("zip_end", end), ("zip_trolley", trolley), ("zip_cable", cable), ("zip_fallen", fallen)):
        mesh = make()
        mesh.save(out / f"{name}.gltf", mats)
        count[name] = mesh.triangles()
    return count
