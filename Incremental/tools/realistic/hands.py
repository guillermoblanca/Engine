"""The player's hand in first person: a leather work glove closed round a handle, its cuff and a linen sleeve. Origin at the wrist, the fist toward -z, the
forearm back along +z, as the game's inc_hand (the app hangs the tools at GRIP, along AXIS)."""
import math
import numpy as np
from gltfio import Mesh
from fauna import outward
from plants import tube, unit

GRIP = np.array([0.0, 0.01, -0.06])
AXIS = np.array([0.0, math.cos(math.radians(50)), -math.sin(math.radians(50))])   # the handle, toward its head
OUT = np.array([0.0, -AXIS[2], AXIS[1]]) * -1.0                                   # away from the forearm: the fingers go round that side
SIDE = np.array([1.0, 0.0, 0.0])


def loft(mesh, material, rings, tile=0.25, grain=False):
    """A skin through rings of points (each going round the same way), its normals from its shape. `grain`: a turned or sawn trunk, the wood's grain (u) along it."""
    q = np.array([list(r) + [r[0]] for r in rings], float)
    along = np.gradient(q, axis=0)
    ring = q[:, :-1]
    round_ = np.roll(ring, -1, 1) - np.roll(ring, 1, 1)
    n = np.cross(np.concatenate([round_, round_[:, :1]], 1), along)
    n /= np.maximum(np.linalg.norm(n, axis=-1, keepdims=True), 1e-9)
    middle = ring.mean(1, keepdims=True)
    n *= np.where(((q - middle) * n).sum(-1).mean(1) < 0, -1.0, 1.0)[:, None, None]
    rows, cols = q.shape[:2]
    run = np.concatenate([[0], np.cumsum(np.linalg.norm(np.diff(middle[:, 0], axis=0), axis=-1))])
    uv = [[run[r] / tile, c / (cols - 1) * 0.5] if grain else [c / (cols - 1) * 1.2, run[r] / tile] for r in range(rows) for c in range(cols)]
    idx = [k for r in range(rows - 1) for c in range(cols - 1) for a in [r * cols + c] for k in (a, a + 1, a + cols, a + 1, a + cols + 1, a + cols)]
    outward(mesh, material, q.reshape(-1, 3), n.reshape(-1, 3), uv, idx)


def oval(centre, a, b, ra, rb, power=2.4, sides=20):
    out = []
    for k in range(sides):
        t = 2 * math.pi * k / sides
        c, s = math.cos(t), math.sin(t)
        out.append(centre + a * ra * math.copysign(abs(c) ** (2 / power), c) + b * rb * math.copysign(abs(s) ** (2 / power), s))
    return out


def finger(mesh, material, pts, radii, crease):
    """A finger of the glove: a smooth tube with a round tip and the leather pinched at its joints."""
    pts, t = np.asarray(pts, float), np.linspace(0, 1, len(pts))
    fine = np.linspace(0, 1, 34)
    p = np.stack([np.interp(fine, t, pts[:, k]) for k in range(3)], 1)
    for _ in range(5): p[1:-1] = 0.25 * p[:-2] + 0.5 * p[1:-1] + 0.25 * p[2:]
    r = np.interp(fine, np.linspace(0, 1, len(radii)), radii)
    for c in crease: r *= 1 - 0.13 * np.exp(-((fine - c) / 0.022) ** 2) + 0.05 * np.exp(-((fine - c) / 0.07) ** 2)
    end = np.linspace(0, 1, 7)[1:]
    way = unit(p[-1] - p[-2])
    tip = [p[-1] + way * r[-1] * math.sin(0.5 * math.pi * e) for e in end]
    p, r = np.concatenate([p, tip]), np.concatenate([r, [max(r[-1] * math.cos(0.5 * math.pi * e), 0.0004) for e in end]])
    side = unit(np.cross(way, [0.31, 0.77, 0.55]))
    rings = []
    for i in range(len(p)):
        d = unit(p[min(i + 1, len(p) - 1)] - p[max(i - 1, 0)])
        side = unit(side - d * float(side @ d))
        rings.append(oval(p[i], side, np.cross(d, side), r[i], r[i], 2.0, 14))
    loft(mesh, material, rings, 0.12)


def glove():
    mesh, rng = Mesh(), np.random.default_rng(5)
    # four fingers round the handle, from the knuckles over the far side and back into the palm
    for i in range(4):
        up = 0.0335 - 0.0222 * i
        r = [0.0118, 0.0124, 0.0118, 0.0105][i]
        reach = [0.034, 0.036, 0.035, 0.031][i]
        pts = [GRIP + AXIS * (up * 0.92) + SIDE * 0.026 - OUT * 0.030]
        for a in np.linspace(0.02, 1.36, 9) * math.pi: pts.append(GRIP + AXIS * (up - 0.004 * a) + (SIDE * math.cos(a) * 1.02 + OUT * math.sin(a) * 1.12) * reach * (1.0 if a < 2.6 else 0.92))
        finger(mesh, "leather", pts, [r * 1.06, r * 1.08, r, r * 0.95, r * 0.9], (0.30, 0.60, 0.82))
    # the back of the hand: from the wrist to the knuckles
    rings = []
    for t in np.linspace(0, 1, 16):
        e = t * t * (3 - 2 * t)
        centre = np.array([0.004, -0.002, 0.030]) * (1 - e) + (GRIP + SIDE * 0.027 - OUT * 0.012) * e
        a = unit(np.array([0, 1, 0]) * (1 - e) + AXIS * e)
        b = unit(np.cross(a, unit(np.array([-0.15, 0, -1.0]) * (1 - e) + (OUT * 0.8 - SIDE * 0.0 + np.array([0.25, 0, 0])) * e)))
        rings.append(oval(centre, a, b, 0.030 + 0.0145 * e + 0.004 * math.sin(math.pi * t), 0.0235 - 0.0075 * e + 0.004 * math.sin(math.pi * t), 2.5, 24))
    end = rings[-1]; middle = np.mean(end, 0)
    for k in (0.8, 0.45, 0.02): rings.append([middle + (q - middle) * k + OUT * 0.012 * (1 - k * k) ** 0.5 for q in end])
    loft(mesh, "leather", rings, 0.16)
    # the heel of the palm and the thumb over the fingers
    finger(mesh, "leather", [np.array([-0.012, 0.004, 0.022]), np.array([-0.022, 0.018, -0.008]), GRIP - SIDE * 0.024 + AXIS * 0.030 - OUT * 0.026, GRIP - SIDE * 0.036 + AXIS * 0.047 + OUT * 0.002,
        GRIP - SIDE * 0.024 + AXIS * 0.050 + OUT * 0.028], [0.019, 0.0185, 0.0150, 0.0135, 0.0120], (0.62, 0.84))
    # seams of the back, a strap at the wrist and its cuff
    for i in range(3):
        a = 0.022 - 0.022 * i
        tube(mesh, "seam", [np.array([0.027, a * 0.75, 0.012]), GRIP * 0.5 + SIDE * 0.040 + AXIS * a * 0.9 - OUT * 0.012, GRIP + SIDE * 0.044 + AXIS * a - OUT * 0.002], [0.0016, 0.0018, 0.0014], 6, 0.05, i)
    def cuff(z0, z1, r0, r1, name, fold, seed, steps=22):
        out, k = [], np.random.default_rng(seed).uniform(0, 2 * math.pi, 5)
        for t in np.linspace(0, 1, steps):
            z, r = z0 + (z1 - z0) * t, r0 + (r1 - r0) * t
            ring = oval(np.array([0.004 * (1 - t), -0.002 - 0.02 * t * abs(z1), z]), np.array([0, 1.0, 0]), SIDE, r, r * 0.86, 2.1, 28)
            c = np.mean(ring, 0)
            out.append([c + (q - c) * (1 + fold * (math.sin(26 * t + 2.0 * math.sin(2 * math.pi * j / 28 + k[0]) + k[1]) * 0.55 + 0.45 * math.sin(11 * t + 3 * 2 * math.pi * j / 28 + k[2]))) for j, q in enumerate(ring)])
        loft(mesh, name, out, 0.2)
        return out
    a = cuff(0.012, 0.085, 0.031, 0.046, "leather", 0.018, 3)
    tube(mesh, "leather", [*a[-1], a[-1][0]], [0.0034] * (len(a[-1]) + 1), 7, 0.1, 9)
    b = cuff(0.030, 0.043, 0.0365, 0.0385, "strap", 0.004, 4, 4)
    for ring in (b[0], b[-1]): tube(mesh, "strap", [*ring, ring[0]], [0.0016] * (len(ring) + 1), 6, 0.1, 9)
    cuff(0.062, 0.46, 0.0365, 0.064, "linen", 0.050, 7, 60)
    return mesh


def build(out, tex):
    mats = {"leather": {"albedo": f"{tex}/canvas.jpg", "color": [0.36, 0.185, 0.085], "roughness": 0.62}, "strap": {"albedo": f"{tex}/canvas.jpg", "color": [0.13, 0.065, 0.035], "roughness": 0.5},
        "seam": {"color": [0.30, 0.19, 0.10], "roughness": 0.8}, "linen": {"albedo": f"{tex}/canvas.jpg", "color": [0.78, 0.74, 0.66], "roughness": 0.95}}
    mesh = glove()
    mesh.save(out / "glove.gltf", mats)
    return {"glove": mesh.triangles()}
