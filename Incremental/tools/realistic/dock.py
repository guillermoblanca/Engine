"""The cove's dock, where every new game comes ashore, in the game's own measures (inc_dock_long: rooted at x -0.3, 9 m out along +x, 2 m wide, the head
x 6.7..8.7, z -4.9..-0.9, the deck's top at 0.81 m, the piles down to -2.2 m): sun-bleached boards that do not lie quite even, nailed to two stringers,
round piles dark and weedy to the tide's line, bollards worn by the ropes wound on them."""
import math
import numpy as np
from fauna import spar
from gltfio import Mesh
from hands import loft, oval
from house import UP, box
from plants import tube, unit

TOP, THICK = 0.81, 0.055
UNDER = TOP - THICK - 0.07
SEA = -0.46                  # the water at rest, from the sand it is rooted on


def turned(yaw, pitch):
    c, s, cp, sp = math.cos(yaw), math.sin(yaw), math.cos(pitch), math.sin(pitch)
    x, z = np.array([c, 0, -s]), np.array([s * cp, sp, c * cp])
    return np.array([x, np.cross(z, x), z])


def board(mesh, rng, centre, along, wide, long, nails):
    """A board across the walk (along z) or along the head (along x); its ends worn, two nails over each stringer."""
    name = f"board{rng.integers(0, 4)}"
    tilt = turned((math.pi / 2 if along == "x" else 0) + rng.normal(0, 0.008), rng.normal(0, 0.004))
    c = np.array(centre) + UP * rng.normal(0, 0.004)
    # (three lengths of one plank, its ends a little lower and narrower: feet and salt round them)
    body = long - 0.10
    box(mesh, name, c, (wide, THICK, body), tilt, rng=rng)
    for s in (-1, 1): box(mesh, name, c + tilt[2] * s * (body / 2 + 0.02) - UP * 0.002, (wide - 0.006, THICK - 0.005, 0.05), tilt, rng=rng)
    for t in nails:
        for s in (-0.28, 0.28):
            p = c + tilt[2] * t + tilt[0] * s * wide + UP * (THICK / 2 + 0.001)
            box(mesh, "nail", p, (0.013, 0.004, 0.013), turned(rng.uniform(0, 1), 0))


def pile(mesh, rng, x, z, top):
    lean = rng.normal(0, 0.03, 2)
    rings, weed = [], []
    phase = rng.uniform(0, 6.28, 4)
    def ring(y, grow, top_of=None):
        t = (y + 2.2) / (top + 2.2)
        c = np.array([x + lean[0] * (1 - t), y, z + lean[1] * (1 - t)])
        r = 0.122 - 0.018 * t
        return [c + (q - c) * (1 + (grow if top_of is None else grow - 0.35 * max(0.0, y - top_of(a))) + 0.035 * math.sin(3 * a + phase[0] + 0.8 * y) + 0.02 * math.sin(7 * a + phase[1] - 1.7 * y)) for a, q in zip(np.linspace(0, 2 * math.pi, 18, endpoint=False), oval(c, np.array([1.0, 0, 0]), np.array([0, 0, 1.0]), r, r, 2.0, 18))]
    for y in np.linspace(-2.2, top, 16): rings.append(ring(y, 0))
    loft(mesh, "pile", rings, 1.3, True)
    # what the tide wets: a sleeve of weed with a ragged top, gone into the wood under the water
    def edge(a): return SEA + 0.10 + 0.05 * math.sin(2 * a + phase[2]) + 0.035 * math.sin(5 * a + phase[3]) + 0.025 * math.sin(11 * a + phase[0])
    for y in np.linspace(SEA - 0.9, SEA + 0.30, 22): weed.append(ring(y, 0.045 * min(1.0, (y - SEA + 0.85) / 0.4) + 0.02 * rng.random(), edge))
    loft(mesh, "weed", weed, 0.35)
    for _ in range(14):
        a, y = rng.uniform(0, 6.28), SEA + rng.uniform(-0.20, 0.22)
        p = np.array([x + 0.118 * math.cos(a), y, z + 0.118 * math.sin(a)])
        r = rng.uniform(0.010, 0.022)
        box(mesh, "shell", p, (r, r * 1.2, r), turned(-a, 0.4), rng=rng)


def bollard(mesh, rng, x, z):
    c = np.array([x, 0.0, z])
    def ring(y, r, sides=20): return oval(c + UP * y, np.array([1.0, 0, 0]), np.array([0, 0, 1.0]), r * (1 + 0.02 * math.sin(9 * y)), r, 2.0, sides)
    loft(mesh, "pile", [ring(TOP - 0.06, 0.115), ring(TOP + 0.05, 0.112), ring(TOP + 0.10, 0.100), ring(TOP + 0.24, 0.094), ring(TOP + 0.31, 0.104), ring(TOP + 0.36, 0.122), ring(TOP + 0.41, 0.126), ring(TOP + 0.45, 0.114), ring(TOP + 0.472, 0.07), ring(TOP + 0.476, 0.002)], 1.0, True)
    turns, pts = 4.3, []
    for t in np.linspace(0, turns, int(turns * 18)):
        a = 2 * math.pi * t + 0.4
        pts.append(c + np.array([0.114 * math.cos(a), TOP + 0.115 + 0.027 * t + 0.004 * math.sin(5 * a), 0.114 * math.sin(a)]))
    # its end hangs over the deck and lies there
    last = pts[0]; out = unit(np.array([last[0] - x, 0, last[2] - z]))
    side = np.cross(UP, out)
    tail = [last + out * 0.02 - UP * 0.05 + side * -0.05, last * [1, 0, 1] + out * 0.10 - side * 0.10 + UP * (TOP + 0.014), last * [1, 0, 1] + out * 0.24 - side * 0.05 + UP * (TOP + 0.013), last * [1, 0, 1] + out * 0.34 + side * 0.10 + UP * (TOP + 0.013)]
    rope(mesh, list(reversed(tail)) + pts, 0.0135)


def rope(mesh, pts, r):
    """Three strands laid round each other."""
    p = np.asarray(pts, float)
    run = np.concatenate([[0], np.cumsum(np.linalg.norm(np.diff(p, axis=0), axis=1))])
    fine = np.linspace(0, run[-1], max(int(run[-1] / 0.016), 8))
    q = np.stack([np.interp(fine, run, p[:, k]) for k in range(3)], 1)
    d = np.gradient(q, axis=0); d /= np.maximum(np.linalg.norm(d, axis=1, keepdims=True), 1e-9)
    a = np.cross(d, UP + np.array([0.01, 0, 0.02])); a /= np.maximum(np.linalg.norm(a, axis=1, keepdims=True), 1e-9)
    b = np.cross(d, a)
    for s in range(3):
        t = fine / (r * 7.5) * 2 * math.pi / 2 + 2 * math.pi * s / 3
        tube(mesh, "rope", q + (a * np.cos(t)[:, None] + b * np.sin(t)[:, None]) * r * 0.52, [r * 0.56] * len(q), 5, 0.2, s)


def dock():
    mesh, rng = Mesh(), np.random.default_rng(53)
    for x in (0.0, 2.1, 4.2, 6.3, 8.4):
        for z in (-0.9, 0.9): pile(mesh, rng, x + rng.uniform(-0.05, 0.05), z, UNDER + 0.05)
        box(mesh, "beam", (x, UNDER - 0.10, 0), (0.15, 0.15, 2.3), rng=rng)
    for z in (-0.8, 0.8): box(mesh, "beam", (4.2, UNDER, z), (9.0, 0.14, 0.12), rng=rng)
    x = -0.3
    while x < 8.68:
        w = min(rng.uniform(0.17, 0.25), 8.7 - x)
        if w > 0.05: board(mesh, rng, (x + w / 2, TOP - THICK / 2, rng.uniform(-0.03, 0.03)), "z", w - rng.uniform(0.010, 0.020), 2.0 + rng.uniform(-0.05, 0.08), (-0.8, 0.8))
        x += w
    for z in (-2.3, -3.6, -4.8):
        for x in (6.8, 8.6): pile(mesh, rng, x + rng.uniform(-0.04, 0.04), z, UNDER + 0.05)
    for x in (6.85, 8.55): box(mesh, "beam", (x, UNDER, -2.93), (0.12, 0.14, 3.95), rng=rng)
    z = -1.03
    while z > -4.86:
        w = min(rng.uniform(0.17, 0.25), z + 4.92)
        if w > 0.05: board(mesh, rng, (7.7 + rng.uniform(-0.03, 0.03), TOP - THICK / 2, z - w / 2), "x", w - rng.uniform(0.010, 0.020), 2.0 + rng.uniform(-0.04, 0.08), (-0.85, 0.85))
        z -= w
    bollard(mesh, rng, 8.4, 0.75)
    bollard(mesh, rng, 8.45, -4.65)
    # a coil left on the boards
    pts = [np.array([7.75 + r * math.cos(a), TOP + 0.016 + 0.030 * layer, 0.42 + r * math.sin(a)]) for layer in range(2) for k in range(100)
           for a, r in [(2 * math.pi * k / 25 + layer, (0.13 + 0.030 * k / 25) if layer == 0 else (0.25 - 0.030 * k / 25))]]
    rope(mesh, pts, 0.0135)
    return mesh


def build(out, tex):
    def maps(name, color): return {**{k: f"{tex}/{name}_{k}.jpg" for k in ("albedo", "normal", "arm")}, "color": list(color)}
    # (over 1: the wood's picture is a dark oiled one, and the sun and the salt take its red)
    pale = [(1.60, 1.95, 2.35), (1.35, 1.68, 2.05), (1.62, 1.82, 1.95), (1.20, 1.48, 1.80)]
    mats = {**{f"board{i}": maps("wood", c) for i, c in enumerate(pale)}, "beam": maps("wood", (1.0, 1.12, 1.25)), "pile": maps("wood", (1.05, 1.12, 1.2)), "weed": maps("moss", (0.42, 0.44, 0.26)),
        "rope": maps("wood", (1.9, 2.2, 2.3)), "nail": {"color": [0.10, 0.065, 0.045], "roughness": 0.7}, "shell": {"color": [0.62, 0.60, 0.54], "roughness": 0.8}}
    mesh = dock()
    mesh.save(out / "dock.gltf", mats)
    return {"dock": mesh.triangles()}
