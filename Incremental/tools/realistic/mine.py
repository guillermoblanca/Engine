"""The mine's pieces made here: the face of rock with the timbered gallery in it, the rails, the cart, the sluice, the ore, the tools of the yard and the
brass miner. The gallery is a stage's: it is 12 m deep to the eye and 3.4 m in the hill, each depth drawn nearer and smaller by the same measure for one who
stands 9 m before it (the game's cave is closed: nobody walks in)."""
import math
import numpy as np
from gltfio import Mesh
from house import box, lathe, pole, UP
from plants import quad, tube, unit
from props import cube_sphere

EYE, EYE_HEIGHT, DEEP, REAL = 9.0, 1.62, 12.0, 3.4


def staged(p, face=-0.9):
    """A point of the deep gallery (z = 0 at its mouth, going to -DEEP) where it stands in the hill."""
    p = np.array(p, float)
    deep = np.clip(-p[:, 2], 0, None)
    p[:, 0] -= 0.026 * np.clip(deep - 4.0, 0, None) ** 2   # (it bends to the west: its end is not seen)
    d = np.where(p[:, 2] < 0, REAL * deep / DEEP, p[:, 2] * -1)
    k = np.where(p[:, 2] < 0, (EYE + d) / (EYE + deep), 1.0)
    return np.stack([p[:, 0] * k, EYE_HEIGHT + (p[:, 1] - EYE_HEIGHT) * k, face - d], 1)


def moved(mesh, source, how):
    """The parts of `source` into `mesh`, their points passed through `how` and their normals taken again from them (each triangle's own)."""
    for name, (p, n, uv, idx, _) in source.parts.items():
        p, uv, idx = how(np.concatenate(p)), np.concatenate(uv), np.concatenate(idx)
        q = p[idx].reshape(-1, 3, 3)
        f = np.cross(q[:, 1] - q[:, 0], q[:, 2] - q[:, 0])
        mesh.add(name, q.reshape(-1, 3), np.repeat(f, 3, 0) + 1e-9, uv[idx], np.arange(len(idx)))


def noise(p, scale, seed):
    """Smooth noise of points, about -1..1 (a few waves askew)."""
    rng = np.random.default_rng(seed)
    out = np.zeros(len(p))
    for k in range(3):
        w, f = rng.normal(0, 1, (5, 3)), rng.uniform(0, 6.28, 5)
        w = w / np.linalg.norm(w, axis=1, keepdims=True) * (6.28 / scale * 1.9 ** k)
        out += sum(np.sin(p @ a + b) for a, b in zip(w, f)) * 0.42 / 1.8 ** k
    return out


def sheet(mesh, material, p, tile, keep=None):
    """A grid of points (rows, columns, 3) as a smooth sheet, its picture laid on it by the lengths along it."""
    r, c, _ = p.shape
    n = np.cross(np.gradient(p, axis=1), np.gradient(p, axis=0))
    u = np.cumsum(np.linalg.norm(np.diff(p, axis=1, prepend=p[:, :1]), axis=2), 1).mean(0)
    v = np.cumsum(np.linalg.norm(np.diff(p, axis=0, prepend=p[:1]), axis=2), 0).mean(1)
    uv = np.stack(np.broadcast_arrays(u[None, :], -v[:, None]), 2) / tile
    i, j = np.meshgrid(np.arange(r - 1), np.arange(c - 1), indexing="ij")
    a = (i * c + j).reshape(-1)
    q = np.stack([a, a + 1, a + c, a + c, a + 1, a + c + 1], 1)
    if keep is not None: q = q[keep.reshape(-1)]
    mesh.add(material, p.reshape(-1, 3), n.reshape(-1, 3), uv.reshape(-1, 2), q.reshape(-1))


HALF, TALL = 1.28, 2.82   # the opening between the posts


def rock_face():
    """The cliff round the mouth: a sheet that goes along the wall, round its east corner and up to the brow, broken in beds of rock; and its flat top."""
    mesh = Mesh()
    turn = [(-5.0 + 0.11 * i, -0.82) for i in range(66)] + [(2.25 + 0.72 * math.sin(a), -1.55 + 0.73 * math.cos(a)) for a in np.linspace(0, math.pi / 2, 9)] + [(2.98, -1.6 - 0.13 * i) for i in range(1, 27)]
    plan = np.array(turn)
    out = np.gradient(plan, axis=0)
    out = np.stack([-out[:, 1], out[:, 0]], 1)
    out /= np.linalg.norm(out, axis=1, keepdims=True)
    up = np.linspace(-0.25, 7.75, 74)
    p = np.zeros((len(up), len(plan), 3))
    p[..., 0], p[..., 1], p[..., 2] = plan[:, 0], up[:, None], plan[:, 1]
    flat = p.reshape(-1, 3)
    beds = flat * [0.35, 1.0, 0.35] + np.stack([np.zeros(len(flat)), 0.25 * noise(flat, 3.0, 5), np.zeros(len(flat))], 1)
    ledge = np.abs(((beds[:, 1] / 0.92) % 1.0) - 0.5) * 2   # (0 in the crack between two beds, 1 in the belly of one)
    push = 0.42 * noise(flat, 2.6, 1) + 0.13 * noise(flat, 0.9, 2) + 0.03 * noise(flat, 0.33, 3) - 0.24 * np.clip(0.3 - ledge * -1 - 1.0, 0, 1) - 0.2 * (ledge > 0.86)
    push += 0.34 * np.exp(-((flat[:, 1] - TALL - 1.15) / 0.65) ** 2) * np.exp(-(flat[:, 0] / 2.4) ** 2)   # (the brow over the lintel)
    push = push.reshape(p.shape[:2])
    lean = np.interp(up, [-0.25, 4.9, 7.0, 7.75], [0.0, -0.22, -0.75, -1.5])[:, None]
    near = np.clip((np.abs(p[..., 0]) - HALF) / 0.8, 0, 1) + np.clip((p[..., 1] - TALL) / 0.6, 0, 1)
    push = np.where(near < 1, push * near + 0.02 * (1 - near), push)   # (flat by the timbers)
    fade = np.clip((plan[:, 0] + 5.0) / 1.6, 0, 1) if True else 0
    along = np.arange(len(plan))
    fade = fade * np.clip((len(plan) - 1 - along) / 9, 0, 1)
    push = (push + lean) * 1.0 - (1 - fade)[None, :] * 0.9
    p[..., 0] += out[:, 0] * push
    p[..., 2] += out[:, 1] * push
    middle = (p[:-1, :-1] + p[1:, 1:]) / 2
    hole = (np.abs(middle[..., 0]) < HALF + 0.12) & (middle[..., 1] < TALL + 0.1) & (middle[..., 2] > -1.6)
    sheet(mesh, "rock", p, 4.2, ~hole)
    leaves = climbers(p, plan)
    # the top, over the gallery
    x, z = np.meshgrid(np.linspace(-3.0, 2.9, 34), np.linspace(-1.55, -5.2, 24))
    q = np.stack([x, np.interp(-z, [1.55, 2.4, 4.6, 5.2], [6.9, 7.45, 7.85, 7.7]), z], 2)
    edge = np.minimum.reduce([np.clip((x + 3.0) / 0.8, 0, 1), np.clip((2.9 - x) / 0.5, 0, 1), np.clip((z + 5.2) / 0.6, 0, 1)])
    q[..., 1] += (0.1 * noise(q.reshape(-1, 3), 1.2, 7)).reshape(x.shape) + 0.1 - 0.7 * (1 - edge)
    sheet(mesh, "rock", q[::-1], 4.2)
    return mesh, leaves


def climbers(p, plan):
    """Ivy down the face of rock `p` (rows up, columns along `plan`): strands that hang from the brow and wander, thinning to their ends."""
    leaves, rng = Mesh(), np.random.default_rng(9)
    n = np.cross(np.gradient(p, axis=1), np.gradient(p, axis=0))
    n /= np.maximum(np.linalg.norm(n, axis=2, keepdims=True), 1e-9)
    # (where along the wall, from how high, how many strands, how far down, how wide)
    for x0, y0, count, drop, wide in ((-3.6, 7.0, 13, 3.6, 0.55), (-2.2, 4.7, 7, 2.4, 0.3), (-0.6, 7.0, 7, 1.7, 0.6), (1.2, 7.0, 10, 2.6, 0.5), (2.3, 6.2, 13, 4.6, 0.35), (2.5, 3.2, 6, 2.2, 0.25)):
        for _ in range(count):
            u, v = float(np.argmin(np.abs(plan[:60, 0] - x0 - rng.normal(0, wide)))), (y0 + rng.normal(0, 0.25) + 0.25) / 8.0 * (len(p) - 1)
            long, drift = drop * rng.uniform(0.35, 1.05), rng.normal(0, 0.25)
            steps = max(int(long / 0.17), 2)
            for i in range(steps):
                drift = 0.85 * drift + rng.normal(0, 0.35)
                u, v = np.clip(u + drift, 0, p.shape[1] - 1), v - 0.17 / 8.0 * (len(p) - 1)
                if v < 1: break
                r, c = int(v), int(u)
                if abs(p[r, c, 0]) < HALF + 0.1 and p[r, c, 1] < TALL + 0.5: break
                out = unit(n[r, c] + UP * 0.25)
                k = 0.52 * (1 - 0.6 * i / steps) * rng.uniform(0.75, 1.2)
                right = unit(np.cross(UP + rng.normal(0, 0.35, 3), out))
                up = unit(np.cross(out, right) + out * rng.uniform(0.0, 0.35))
                quad(leaves, "leaves", p[r, c] + out * rng.uniform(0.04, 0.13) - up * k * 0.5, up, right, k, k, lambda q: unit(out + rng.normal(0, 0.25, 3)))
    return leaves


def timber(mesh, a, b, w, h, rng, side=None, material="beam"):
    """A hewn beam from a to b, w across and h the other way, in three lengths a little out of true, its corners worn by smaller boxes let into it."""
    a, b = np.asarray(a, float), np.asarray(b, float)
    d = unit(b - a)
    s = unit(np.cross(d, UP)) if side is None else unit(np.asarray(side, float) - d * np.dot(side, d))
    t = np.cross(s, d)
    for k, (e, f) in enumerate(((1.0, 0.72), (0.72, 1.0), (0.9, 0.9))):
        box(mesh, material, (a + b) / 2 + rng.normal(0, 0.004, 3), (np.linalg.norm(b - a) * (1 - 0.004 * k), w * e, h * f), np.array([d, s, t]), rng=rng)


def set_of(mesh, z, rng, half=HALF, tall=TALL, thick=0.24, braces=True):
    """A set of the gallery's timbers: two posts, a cap and its braces."""
    for s in (-1, 1):
        timber(mesh, (s * (half + 0.05), -0.2, z), (s * half * 0.97, tall, z), thick, thick * 0.95, rng, (1, 0, 0))
        if braces: timber(mesh, (s * (half - 0.02), tall - 0.6, z), (s * (half - 0.56), tall - 0.02, z), thick * 0.6, thick * 0.6, rng, (0, 0, 1))
    timber(mesh, (-half - 0.28, tall + 0.1, z), (half + 0.28, tall + 0.1 + rng.normal(0, 0.03), z), thick, thick, rng, (0, 1, 0))


def lantern(mesh, glass, at, scale=1.0, hang=0.0):
    """An oil lantern: its foot, the glass between wires, the hood and the ring; `hang` metres of chain over it."""
    at = np.asarray(at, float)
    lathe(mesh, "iron", at, scaled([(0, 0), (0.085, 0), (0.09, 0.03), (0.07, 0.06), (0.05, 0.075), (0, 0.075)], scale), 12)
    lathe(glass, "glass", at, scaled([(0.045, 0.075), (0.066, 0.12), (0.066, 0.19), (0.043, 0.24)], scale), 12)
    lathe(mesh, "iron", at, scaled([(0.05, 0.235), (0.08, 0.25), (0.05, 0.29), (0.03, 0.33), (0.0, 0.335)], scale), 12)
    for k in range(4):
        a = math.pi * k / 2 + 0.4
        d = np.array([math.cos(a), 0, math.sin(a)]) * 0.078 * scale
        tube(mesh, "iron", [at + d + UP * 0.03 * scale, at + d + UP * 0.25 * scale], [0.005 * scale] * 2, 4, 0.3, 1)
    ring = [at + np.array([0.075 * math.cos(a), 0.29 + 0.13 * math.sin(a), 0]) * scale for a in np.linspace(0, math.pi, 9)]
    tube(mesh, "iron", ring, [0.005 * scale] * 9, 4, 0.3, 1)
    if hang > 0: tube(mesh, "iron", [at + UP * 0.42 * scale, at + UP * (0.42 * scale + hang)], [0.006 * scale] * 2, 4, 0.3, 1)


def scaled(profile, k): return [(r * k, y * k) for r, y in profile]


LAMPS = [((-0.98, 1.72, 0.32), 1.15, 0.52), ((0.72, 0.42, -3.2), 1.0, 0.0), ((-0.85, 1.7, -7.0), 1.0, 0.5), ((0.8, 1.65, -10.2), 1.0, 0.5)]   # (at, size, chain); the first hangs outside


def gallery():
    """The mouth's frame and the gallery behind it: timbers every 1.5 m, lagging boards overhead, walls and floor of broken rock, and its lanterns."""
    inside, glass_in, mesh, glass, rng = Mesh(), Mesh(), Mesh(), Mesh(), np.random.default_rng(8)
    # the bore: an arch of rock, open below, and the floor of earth
    depth, around = np.linspace(0.3, -DEEP, 44), np.linspace(0, 1, 26)
    a = math.pi * (1.12 - 1.24 * around)
    ring = np.stack([1.52 * np.sign(np.cos(a)) * np.abs(np.cos(a)) ** 0.75, 1.35 + 1.82 * np.sign(np.sin(a)) * np.abs(np.sin(a)) ** 0.8], 1)
    p = np.zeros((len(depth), len(around), 3))
    p[..., 0], p[..., 1], p[..., 2] = ring[:, 0], ring[:, 1], depth[:, None]
    f = p.reshape(-1, 3)
    k = 1 + (0.09 * noise(f, 1.3, 11) + 0.05 * noise(f, 0.5, 12)).reshape(p.shape[:2])
    p[..., 0] *= k
    p[..., 1] = 1.35 + (p[..., 1] - 1.35) * k
    sheet(inside, "dark", p, 2.2)
    x, z = np.meshgrid(np.linspace(-1.9, 1.9, 14), np.linspace(0.3, -DEEP, 40))
    q = np.stack([x, np.zeros_like(x), z], 2)
    q[..., 1] = 0.03 + (0.035 * noise(q.reshape(-1, 3), 0.8, 13)).reshape(x.shape)
    sheet(inside, "earth", q, 1.6)
    sheet(inside, "black", np.array([[[2.2, 3.6, -DEEP], [-2.2, 3.6, -DEEP]], [[2.2, -0.2, -DEEP], [-2.2, -0.2, -DEEP]]], float), 1.0)
    for i, z0 in enumerate(np.arange(-1.25, -DEEP + 0.5, -1.5)):
        set_of(inside, z0, rng, HALF - 0.03 + 0.05 * (i % 2), TALL - 0.12 - 0.06 * (i % 3), 0.17, i % 3 == 1)
        for b in range(7) if i % 2 else (1, 2, 5):   # (lagging: boards from cap to cap)
            box(inside, "beam", ((b - 3) * 0.37 + rng.normal(0, 0.02), TALL + 0.2, z0 + 0.7), (0.26, 0.05, 1.56), rng=rng)
    for s in (-1, 1): timber(inside, (s * 0.4, 0.1, 0.3), (s * 0.4, 0.1, -DEEP), 0.055, 0.09, rng, (1, 0, 0), "rail")
    for z0 in np.arange(-0.3, -DEEP, -0.72): box(inside, "beam", (rng.normal(0, 0.02), 0.045, z0), (1.18, 0.07, 0.17), rng=rng)
    pole(inside, (-1.02, 0.02, -2.0), (-1.2, 1.35, -2.1), 0.022, 4, 0.1, 6, "handle")
    pole(inside, (-0.95, 0.02, -2.3), (-1.18, 1.3, -2.35), 0.022, 5, 0.1, 6, "handle")
    lathe(inside, "board", (0.72, 0.03, -3.2), [(0, 0), (0.17, 0), (0.16, 0.37), (0, 0.37)], 10)
    for at, size, chain in LAMPS[1:]: lantern(inside, glass_in, at, size, chain)
    moved(mesh, inside, staged)
    moved(glass, glass_in, staged)
    # the frame outside: heavy posts, a lintel that runs past them, a second beam over it, braces, iron straps
    z = -0.52
    for s, top, w in ((-1, TALL + 0.05, 0.36), (1, TALL + 0.72, 0.42)):
        timber(mesh, (s * (HALF + 0.2), -0.35, z), (s * (HALF + 0.17), top, z), w, 0.36, rng, (1, 0, 0))
        for y in (1.55, TALL - 0.5): box(mesh, "iron", (s * (HALF + 0.185), y, z), (w + 0.05, 0.07, 0.4), rng=rng)
        timber(mesh, (s * (HALF + 0.02), TALL - 1.0, z), (s * (HALF - 0.86), TALL + 0.04, z), 0.17, 0.2, rng, (0, 0, 1))
    timber(mesh, (-HALF - 0.62, TALL + 0.17, z + 0.03), (HALF + 0.82, TALL + 0.24, z + 0.03), 0.34, 0.38, rng, (0, 1, 0))
    timber(mesh, (-HALF - 0.2, TALL + 0.42, z - 0.2), (HALF + 0.1, TALL + 0.46, z - 0.2), 0.16, 0.3, rng, (0, 1, 0))
    for x0 in (-0.9, 0.55): box(mesh, "beam", (x0, TALL + 0.47, z + 0.05), (0.2, 0.14, 0.3), rng=rng)
    timber(mesh, (-HALF + 0.03, -0.3, z + 0.12), (-HALF + 0.08, TALL - 0.1, z + 0.02), 0.2, 0.2, rng, (1, 0, 0))   # (a prop put in later beside the post)
    at, size, chain = LAMPS[0]
    box(mesh, "iron", (at[0], at[1] + 1.02, z + 0.42), (0.03, 0.03, 0.55), rng=rng)
    lantern(mesh, glass, (at[0], at[1], z + 0.62), size, chain)
    # a coil of rope and a spare on the other post
    for r, turns, dx in ((0.2, 4, 0.0), (0.17, 3, 0.03)):
        c = np.array([-HALF - 0.52 + dx, 1.45, z + 0.24])
        tube(mesh, "rope", [c + np.array([r * math.cos(b), 1.5 * r * math.sin(b), 0.012 * b / 6.28]) for b in np.linspace(0, 6.28 * turns, 18 * turns)], [0.016] * (18 * turns), 5, 0.2, 2)
    return mesh, glass


LINE = [(0.0, -3.0), (0.0, -1.0), (0.0, 1.6), (0.3, 5.0), (1.3, 8.4), (3.1, 11.4), (5.6, 13.6), (8.8, 14.4), (12.6, 13.9)]   # the rails' way in the yard, x and z from the mouth


def spline(pts, step=0.25):
    """A smooth line through the points: (points, directions) every `step` metres."""
    pts = np.asarray(pts, float)
    ext = np.vstack([2 * pts[0] - pts[1], pts, 2 * pts[-1] - pts[-2]])
    fine = []
    for i in range(1, len(ext) - 2):
        for t in np.linspace(0, 1, 24, endpoint=False):
            a, b, c, d = ext[i - 1:i + 3]
            fine.append(0.5 * (2 * b + (c - a) * t + (2 * a - 5 * b + 4 * c - d) * t * t + (3 * b - a - 3 * c + d) * t ** 3))
    fine = np.array(fine + [pts[-1]])
    run = np.concatenate([[0], np.cumsum(np.linalg.norm(np.diff(fine, axis=0), axis=1))])
    s = np.linspace(0, run[-1], int(run[-1] / step) + 1)
    at = np.stack([np.interp(s, run, fine[:, k]) for k in range(2)], 1)
    d = np.gradient(at, axis=0)
    return at, d / np.linalg.norm(d, axis=1, keepdims=True)


def rails():
    """The line out of the gallery to the ore's chute: two worn rails with their heads bright, split sleepers half sunk in the gravel."""
    mesh, rng = Mesh(), np.random.default_rng(14)
    at, d = spline(LINE)
    at, d = at[10:], d[10:]   # (from the mouth out: the gallery has its own)
    for s in (-1, 1):
        line = at + np.stack([-d[:, 1], d[:, 0]], 1) * 0.4 * s
        for material, w, lo, hi in (("rail", 0.045, 0.05, 0.15), ("rail", 0.085, 0.045, 0.062), ("bright", 0.036, 0.15, 0.153)):
            across = np.stack([-d[:, 1], d[:, 0]], 1) * w / 2
            p = np.stack([np.stack([line[:, 0] + across[:, 0] * k, np.full(len(line), y), line[:, 1] + across[:, 1] * k], 1) for k, y in ((-1, lo), (-1, hi), (1, hi), (1, lo))], 1)
            for j in range(3): sheet_flat(mesh, material, p[:, j], p[:, j + 1])
    for i in range(1, len(at), 3):
        x = np.array([d[i, 0], 0, d[i, 1]]) + rng.normal(0, 0.03, 3) * [1, 0.2, 1]
        x = unit(x)
        side = unit(np.cross(x, UP))
        box(mesh, "sleeper", (at[i, 0], 0.012 + rng.normal(0, 0.006), at[i, 1]), (rng.uniform(1.15, 1.38), 0.1, rng.uniform(0.15, 0.21)), np.array([side, np.cross(x, side), x]), rng=rng)
    return mesh


def track():
    """Six metres of the same line, straight, along z: the quarry's, which stands at 0.7 of its size (so all of it but its length is made larger)."""
    global LINE
    kept, LINE = LINE, [(0.0, -4.6), (0.0, -2.1), (0.0, 0.0), (0.0, 2.1)]
    mesh = rails()
    LINE = kept
    for part in mesh.parts.values(): part[0] = [p / 0.7 for p in part[0]]
    return mesh


def floor():
    """A floor of 7 x 5 m where stone was dressed: chips and flat stones trodden in."""
    mesh, rng = Mesh(), np.random.default_rng(27)
    for _ in range(330):
        a, r = rng.uniform(0, 6.28), math.sqrt(rng.uniform())
        k = rng.uniform(0.02, 0.06) if rng.uniform() < 0.8 else rng.uniform(0.08, 0.17)
        lump(mesh, ("pale", "warm", "stone_warm")[rng.integers(3)], (3.4 * r * math.cos(a), -k * 0.35, 2.4 * r * math.sin(a)), k, rng, 2 if k < 0.07 else 3)
    return mesh


def mound():
    """Broken rock heaped, 5 m across: big stones below, rubble between."""
    mesh, rng = Mesh(), np.random.default_rng(28)
    for i in range(150):
        a, r = rng.uniform(0, 6.28), math.sqrt(rng.uniform())
        k = rng.uniform(0.3, 0.62) if i < 46 else rng.uniform(0.08, 0.24)
        y = 2.0 * (1 - r) ** 1.1
        lump(mesh, ("rock", "warm", "pale")[rng.choice(3, p=[0.6, 0.25, 0.15])], (2.3 * r * math.cos(a), y + (0.1 if i < 46 else 0.32) * (1 - 0.7 * r), 2.3 * r * math.sin(a)), k, rng, 4 if i < 46 else 2)
    return mesh


def rubble():
    """The rockfall that closes a pass, 4 m across the way (x): angular blocks to 1.6 m and a broken beam."""
    mesh, rng = Mesh(), np.random.default_rng(30)
    for i in range(120):
        x, z = 2.0 * rng.uniform(-1, 1), rng.normal(0, 0.5)
        big = i < 34
        k = rng.uniform(0.3, 0.55) if big else rng.uniform(0.07, 0.2)
        top = 1.35 * math.sqrt(max(1 - (x / 2.1) ** 2, 0)) * math.exp(-(z / 0.75) ** 2)
        lump(mesh, ("rock", "warm", "pale")[rng.choice(3, p=[0.6, 0.2, 0.2])], (x, top * (rng.uniform(0, 0.85) if big else 1.0) + (0.1 if big else 0.16), z * (1 if big else 1.5)), k, rng, 4 if big else 2)
    timber(mesh, (-1.5, 0.3, 0.75), (0.85, 1.6, 0.35), 0.18, 0.2, rng)
    return mesh


def tank():
    """The plank tank the trough runs into, brim full."""
    mesh, water, rng = Mesh(), Mesh(), np.random.default_rng(29)
    for y in (0.12, 0.35, 0.58):
        for s in (-1, 1):
            box(mesh, "plank", (0, y, s * 0.6), (2.0, 0.225, 0.06), rng=rng)
            box(mesh, "plank", (s * 1.0, y, 0), (0.06, 0.225, 1.2), rng=rng)
    for x in (-0.8, 0.0, 0.8):
        for s in (-1, 1): box(mesh, "beam", (x, 0.36, s * 0.66), (0.1, 0.78, 0.08), rng=rng)
    for s in (-1, 1): box(mesh, "iron", (s * 0.98, 0.35, 0), (0.12, 0.05, 1.3), rng=rng)
    x, z = np.meshgrid(np.linspace(-0.97, 0.97, 24), np.linspace(0.57, -0.57, 14))
    r = np.hypot(x, z)
    sheet(water, "water", np.stack([x, 0.6 + 0.008 * np.sin(r * 26) * np.exp(-r * 2), z], 2), 1.0)
    return mesh, water


def sheet_flat(mesh, material, a, b):
    """A ribbon between two lines, lit flat across, seen from both sides."""
    p = np.stack([a, b], 1)
    n = np.cross(np.gradient(a, axis=0), b - a)
    run = np.arange(len(a)) * 0.25
    uv = np.stack([np.stack([run, np.zeros(len(a))], 1), np.stack([run, np.full(len(a), 0.1)], 1)], 1)
    i = np.arange(len(a) - 1) * 2
    q = np.stack([i, i + 2, i + 1, i + 1, i + 2, i + 3], 1).reshape(-1)
    mesh.add(material, p.reshape(-1, 3), np.repeat(n, 2, 0), uv.reshape(-1, 2), q)
    mesh.add(material, p.reshape(-1, 3), np.repeat(-n, 2, 0), uv.reshape(-1, 2), q[::-1])


def lump(mesh, material, at, size, rng, k=3):
    """A broken stone: flat faces, sharp edges."""
    q, idx = cube_sphere(k)
    r = unit(rng.normal(0, 1, 3))
    q = q / np.linalg.norm(q, axis=1, keepdims=True)
    for _ in range(9):   # (cut by planes)
        d, h = unit(rng.normal(0, 1, 3)), rng.uniform(0.62, 0.86)
        over = np.clip(q @ d - h, 0, None)
        q = q - over[:, None] * d
    q = q * (1 + 0.05 * noise(q, 0.8, int(rng.integers(10 ** 6))))[:, None] * rng.uniform(0.75, 1.15, 3) * size
    c, s = math.cos(r[0] * 3), math.sin(r[0] * 3)
    q = q @ np.array([[c, 0, s], [0, 1, 0], [-s, 0, c]]) + np.asarray(at, float)
    t = q[idx].reshape(-1, 3, 3)
    n = np.repeat(np.cross(t[:, 1] - t[:, 0], t[:, 2] - t[:, 0]), 3, 0)
    major = np.abs(n).argmax(1)
    flat = t.reshape(-1, 3)
    uv = np.stack([np.where(major == 0, flat[:, 2], flat[:, 0]), np.where(major == 1, flat[:, 2], flat[:, 1])], 1) / (1.1 if material == "ore" else 0.45) + rng.uniform(0, 1, 2)
    mesh.add(material, flat, n + 1e-9, uv, np.arange(len(flat)))


def ore_heap(mesh, at, reach, height, count, rng, size=(0.06, 0.12), shape=(1.0, 1.0), material="ore"):
    """Lumps of ore heaped to a cone; the small ones roll out."""
    for i in range(count):
        a, r = rng.uniform(0, 6.28), math.sqrt(rng.uniform()) if i > count // 8 else rng.uniform(1.0, 1.35)
        y = height * max(1 - r, 0) ** 0.9 * rng.uniform(0.75, 1.0)
        k = rng.uniform(*size) * (0.65 if r > 1 else 1)
        lump(mesh, material, np.asarray(at) + [reach * shape[0] * r * math.cos(a), y + k * 0.45, reach * shape[1] * r * math.sin(a)], k, rng, 2)


def wheel(mesh, at, r, rng):
    at = np.asarray(at, float)
    m = Mesh()
    lathe(m, "rail", (0, 0, 0), [(0, -0.03), (r * 1.16, -0.03), (r * 1.16, -0.012), (r, -0.01), (r, 0.045), (r * 0.8, 0.045), (r * 0.76, 0.02), (r * 0.3, 0.02), (r * 0.26, 0.06), (0, 0.06)], 20)
    for name, (p, n, uv, idx, _) in m.parts.items():
        t = np.array([[0, 1, 0], [np.sign(at[0]), 0, 0], [0, 0, 1]], float)   # (its axle, up in the lathe, points out along x)
        p, n = np.concatenate(p) @ t, np.concatenate(n) @ t
        mesh.add(name, p + at, n, np.concatenate(uv), np.concatenate(idx) if at[0] < 0 else np.concatenate(idx)[::-1])


def spoked(mesh, at, r):
    """A cast iron wheel, open between its six spokes: its flange inwards, the hub and its cap outwards."""
    at, out3 = np.asarray(at, float), np.array([np.sign(at[0]), 0, 0.0])
    m = Mesh()
    lathe(m, "rail", (0, 0, 0), [(r * 0.8, -0.03), (r * 1.17, -0.03), (r * 1.17, -0.012), (r, -0.008), (r, 0.05), (r * 0.8, 0.05), (r * 0.8, -0.03)], 26)
    lathe(m, "rail", (0, 0, 0), [(0, -0.03), (r * 0.3, -0.03), (r * 0.3, 0.05), (r * 0.2, 0.075), (r * 0.12, 0.085), (0, 0.085)], 12)
    for name, (p, n, uv, idx, _) in m.parts.items():
        t = np.array([[0, 1, 0], [np.sign(at[0]), 0, 0], [0, 0, 1]], float)
        p, n = np.concatenate(p) @ t, np.concatenate(n) @ t
        mesh.add(name, p + at, n, np.concatenate(uv), np.concatenate(idx) if at[0] < 0 else np.concatenate(idx)[::-1])
    for k in range(6):
        a = math.pi * k / 3 + 0.3
        d = np.array([0, math.cos(a), math.sin(a)])
        tube(mesh, "rail", [at + out3 * 0.02 + d * r * 0.24, at + out3 * 0.012 + d * r * 0.55, at + out3 * 0.02 + d * r * 0.86], [0.022, 0.015, 0.02], 6, 0.3, 1)


def wagon():
    """The mine's own wagon, along z, empty: a deep box of thick boards let into broad iron at its corners, a band round its middle, a rim, a
    handle on brackets at each end, and spoked wheels standing out under a heavy frame."""
    mesh, rng = Mesh(), np.random.default_rng(15)
    lo, hi, w, l = 0.47, 1.12, 0.47, 0.68
    n = 4
    for i in range(n):
        y = lo + (hi - lo) * (i + 0.5) / n
        for s in (-1, 1):
            box(mesh, "plank", (s * (w + rng.normal(0, 0.003)), y, 0), (0.055, (hi - lo) / n - 0.012, 2 * l), rng=rng)
            box(mesh, "plank", (0, y, s * (l + rng.normal(0, 0.003))), (2 * w, (hi - lo) / n - 0.012, 0.055), rng=rng)
    box(mesh, "plank", (0, lo + 0.02, 0), (2 * w, 0.05, 2 * l), rng=rng)
    mid, tall = (lo + hi) / 2, hi - lo + 0.03
    def bolt(at, axis):
        at, axis = np.asarray(at, float), np.asarray(axis, float)
        tube(mesh, "rail", [at, at + axis * 0.012, at + axis * 0.018], [0.017, 0.016, 0.006], 7, 0.3, 1)
    for s in (-1, 1):
        for t in (-1, 1):
            # the corners: an angle of broad iron, bolted through each board
            box(mesh, "iron", (s * (w + 0.036), mid, t * (l - 0.045)), (0.018, tall, 0.15), rng=rng)
            box(mesh, "iron", (s * (w - 0.045), mid, t * (l + 0.036)), (0.15, tall, 0.018), rng=rng)
            for y in np.linspace(lo + 0.08, hi - 0.09, 4):
                bolt((s * (w + 0.045), y, t * (l - 0.06)), (s, 0, 0))
                bolt((s * (w - 0.06), y, t * (l + 0.045)), (0, 0, t))
            box(mesh, "iron", (s * 0.3, 0.33, t * 0.4), (0.07, 0.13, 0.15), rng=rng)   # (the axle's box)
        for z in (-0.22, 0.22):
            box(mesh, "iron", (s * (w + 0.034), mid, z), (0.012, tall, 0.06), rng=rng)
            for y in (lo + 0.1, hi - 0.1): bolt((s * (w + 0.04), y, z), (s, 0, 0))
        box(mesh, "iron", (s * (w + 0.008), hi + 0.005, 0), (0.1, 0.03, 2 * l + 0.11), rng=rng)
        box(mesh, "iron", (0, hi + 0.005, s * (l + 0.008)), (2 * w + 0.11, 0.03, 0.1), rng=rng)
        box(mesh, "iron", (s * (w + 0.034), lo + 0.03, 0), (0.014, 0.07, 2 * l + 0.05), rng=rng)
        box(mesh, "iron", (0, lo + 0.03, s * (l + 0.034)), (2 * w + 0.05, 0.07, 0.014), rng=rng)
        box(mesh, "beam", (s * 0.27, 0.39, 0), (0.13, 0.13, 2 * l + 0.26), rng=rng)
        box(mesh, "beam", (0, 0.39, s * (l + 0.06)), (0.72, 0.13, 0.12), rng=rng)
        # the handle: a bar held off the boards by two brackets
        z = s * (l + 0.13)
        pole(mesh, (-0.36, 0.87, z), (0.36, 0.87, z), 0.02, 3, 0, 9, "rail")
        for x in (-0.27, 0.27):
            box(mesh, "iron", (x, 0.87, s * (l + 0.036)), (0.06, 0.16, 0.016), rng=rng)
            tube(mesh, "iron", [(x, 0.82, s * (l + 0.04)), (x, 0.84, s * (l + 0.1)), (x, 0.87, z)], [0.017, 0.017, 0.019], 7, 0.3, 1)
        box(mesh, "iron", (0, 0.39, s * (l + 0.13)), (0.1, 0.09, 0.05), rng=rng)
    return mesh


def wheelset():
    """The wagon's axle with its two wheels, about its middle: the game turns it."""
    mesh = Mesh()
    for s in (-1, 1): spoked(mesh, (s * 0.43, 0, 0), 0.17)
    pole(mesh, (-0.42, 0, 0), (0.42, 0, 0), 0.028, 3, 0, 8, "rail")
    return mesh


def wagon_hook():
    """The iron that holds a lantern over the wagon's end (+z): a post strapped to the boards, bent out, its tip where MineView hangs the lantern."""
    mesh, rng = Mesh(), np.random.default_rng(41)
    z = 0.68 + 0.05
    tube(mesh, "iron", [(0.3, 0.62, z), (0.3, 1.1, z), (0.3, 1.5, z), (0.3, 1.63, z + 0.03), (0.3, 1.69, z + 0.1), (0.3, 1.68, z + 0.17), (0.3, 1.62, z + 0.21), (0.3, 1.625, z + 0.235)], [0.014, 0.014, 0.013, 0.012, 0.011, 0.01, 0.009, 0.007], 8, 0.3, 1)
    for y in (0.72, 1.0): box(mesh, "iron", (0.3, y, z), (0.11, 0.035, 0.04), rng=rng)
    return mesh


def call_bell():
    """The bell of a stop: a post in the ground, an iron arm (+z) with its brace, the bronze bell and its cord."""
    mesh, brass, rng = Mesh(), Mesh(), np.random.default_rng(42)
    timber(mesh, (0, -0.3, 0), (0.02, 1.95, 0), 0.15, 0.15, rng, (1, 0, 0))
    for a in np.linspace(0, 6.28, 6)[:-1]: lump(mesh, "rock", (0.17 * math.cos(a), 0.0, 0.17 * math.sin(a)), rng.uniform(0.06, 0.1), rng, 3)
    box(mesh, "iron", (0.01, 1.8, 0.21), (0.03, 0.045, 0.42), rng=rng)
    tube(mesh, "iron", [(0.01, 1.45, 0.07), (0.01, 1.62, 0.14), (0.01, 1.79, 0.32)], [0.011] * 3, 7, 0.3, 1)
    tube(mesh, "iron", [(0.01, 1.79, 0.34), (0.01, 1.7, 0.34)], [0.012] * 2, 7, 0.3, 1)
    lathe(brass, "brass", (0.01, 1.5, 0.34), [(0.105, 0.0), (0.118, 0.006), (0.098, 0.05), (0.074, 0.11), (0.066, 0.17), (0.045, 0.205), (0.0, 0.212)], 24)
    lathe(brass, "brass", (0.01, 1.5, 0.34), [(0.0, 0.19), (0.05, 0.17), (0.066, 0.1), (0.1, 0.0)], 24)
    tube(mesh, "iron", [(0.01, 1.66, 0.34), (0.01, 1.5, 0.34)], [0.008] * 2, 6, 0.3, 1)
    lathe(mesh, "iron", (0.01, 1.465, 0.34), [(0, 0), (0.02, 0.008), (0.024, 0.024), (0.014, 0.042), (0, 0.046)], 10)
    tube(mesh, "rope", [(0.01, 1.47, 0.34), (0.012, 1.3, 0.342), (0.006, 1.12, 0.338)], [0.007, 0.007, 0.008], 6, 0.2, 2)
    lathe(mesh, "rope", (0.006, 1.07, 0.338), [(0, 0), (0.017, 0.012), (0.017, 0.035), (0, 0.055)], 8)
    return mesh, brass


def lever():
    """The points' lever: its foot bolted to a long sleeper that runs to the rails (+x), the rod to the blades; the arm apart, about its pin."""
    mesh, arm, rng = Mesh(), Mesh(), np.random.default_rng(43)
    timber(mesh, (-0.35, -0.02, 0), (1.1, -0.02, 0), 0.24, 0.21, rng, (0, 0, 1))
    for s in (-1, 1):
        box(mesh, "iron", (s * 0.045, 0.16, 0), (0.02, 0.18, 0.2), rng=rng)
        box(mesh, "iron", (s * 0.09, 0.095, 0), (0.1, 0.02, 0.24), rng=rng)
    pole(mesh, (-0.07, 0.2, 0), (0.07, 0.2, 0), 0.016, 3, 0, 8, "rail")
    tube(mesh, "rail", [(0.03, 0.13, 0.05), (0.5, 0.115, 0.07), (0.98, 0.11, 0.07)], [0.014] * 3, 7, 0.3, 1)
    tube(arm, "rail", [(0, -0.07, 0), (0, 0.3, 0), (0, 0.74, 0)], [0.018, 0.016, 0.014], 8, 0.3, 1)
    lathe(arm, "iron", (0, 0.4, 0), [(0, 0), (0.05, 0.006), (0.078, 0.04), (0.082, 0.075), (0.072, 0.11), (0.045, 0.14), (0, 0.146)], 18)
    lathe(arm, "handle", (0, 0.7, 0), [(0, 0), (0.017, 0.004), (0.023, 0.06), (0.021, 0.13), (0.026, 0.16), (0.016, 0.182), (0, 0.186)], 12)
    return mesh, arm


def cart(load="ore", wheels=True):
    """The ore cart, along z: a deep box of boards in iron straps on a heavy frame with four flanged wheels, heaped with ore (or the quarry's stone)."""
    mesh, rng = Mesh(), np.random.default_rng(15)
    lo, hi, w, l = 0.42, 1.12, 0.47, 0.68
    for i in range(4):
        y = lo + (hi - lo) * (i + 0.5) / 4
        for s in (-1, 1):
            box(mesh, "plank", (s * w, y, rng.normal(0, 0.003)), (0.05, (hi - lo) / 4 - 0.006, 2 * l), rng=rng)
            box(mesh, "plank", (0, y, s * l), (2 * w, (hi - lo) / 4 - 0.006, 0.05), rng=rng)
    box(mesh, "plank", (0, lo + 0.02, 0), (2 * w, 0.05, 2 * l), rng=rng)
    for s in (-1, 1):
        for t in (-1, 1):
            box(mesh, "iron", (s * (w + 0.03), (lo + hi) / 2, t * (l - 0.035)), (0.014, hi - lo + 0.04, 0.09), rng=rng)
            box(mesh, "iron", (s * (w - 0.035), (lo + hi) / 2, t * (l + 0.03)), (0.09, hi - lo + 0.04, 0.014), rng=rng)
            for y in np.linspace(lo + 0.08, hi - 0.08, 5):
                lathe(mesh, "rail", (s * (w + 0.036), y, t * (l - 0.035)), [(0, -0.012), (0.012, -0.012), (0.012, 0.012), (0, 0.012)], 6)
            if wheels: wheel(mesh, (s * 0.4, 0.29, t * 0.4), 0.135, rng)
        box(mesh, "iron", (s * (w + 0.012), hi, 0), (0.09, 0.025, 2 * l + 0.09), rng=rng)
        box(mesh, "iron", (0, hi, s * (l + 0.012)), (2 * w + 0.09, 0.025, 0.09), rng=rng)
        box(mesh, "beam", (s * 0.27, 0.355, 0), (0.12, 0.13, 2 * l + 0.24), rng=rng)
        tube(mesh, "rail", [(s * 0.3, 0.8, l + 0.03), (s * 0.3, 0.8, l + 0.13), (0, 0.8, l + 0.14)], [0.013] * 3, 6, 0.3, 1)
        if wheels: pole(mesh, (-0.42, 0.29, s * 0.4), (0.42, 0.29, s * 0.4), 0.028, 3, 0, 8, "rail")
    if load: ore_heap(mesh, (0, hi - 0.1, 0), 0.4, 0.3, 66, rng, (0.09, 0.155), (0.95, 1.4), load)
    return mesh


def cart_wheels():
    """One axle of the ore cart about its middle, for the one that rides (look_real.json `ride`)."""
    mesh, rng = Mesh(), np.random.default_rng(44)
    for s in (-1, 1): wheel(mesh, (s * 0.4, 0, 0), 0.135, rng)
    pole(mesh, (-0.42, 0, 0), (0.42, 0, 0), 0.028, 3, 0, 8, "rail")
    return mesh


def sluice(length=12.6, drop=5.9):
    """The water's trough from the hill: from the origin along +x, `drop` lower at its far end, on trestles whose feet go down past any ground."""
    mesh, water, rng = Mesh(), Mesh(), np.random.default_rng(16)
    d = unit(np.array([length, -drop, 0.0]))
    up, z = np.cross([0, 0, 1.0], d), np.array([0, 0, 1.0])
    run = math.hypot(length, drop)
    parts = 5
    for i in range(parts):
        a, m = d * run * i / parts, run / parts
        c = a + d * m / 2
        lift = up * 0.02 * (i % 2)
        box(mesh, "beam", c + lift, (m + 0.25, 0.06, 0.52), np.array([d, up, z]), rng=rng)
        for s in (-1, 1): box(mesh, "beam", c + lift + up * 0.16 + z * s * 0.27, (m + 0.25, 0.32, 0.055), np.array([d, up, z]), rng=rng)
        for e in (0.1, 0.5, 0.9):
            q = a + d * m * e
            box(mesh, "beam", q + up * 0.35, (0.09, 0.06, 0.66), np.array([d, up, z]), rng=rng)
            for s in (-1, 1): box(mesh, "beam", q + up * 0.14 + z * s * 0.33, (0.08, 0.42, 0.06), np.array([d, up, z]), rng=rng)
    n = 90
    p = np.zeros((2, n, 3))
    for i, t in enumerate(np.linspace(0, run, n)):
        for j, s in enumerate((1, -1)): p[j, i] = d * t + up * (0.2 + 0.012 * math.sin(t * 9 + j) + 0.008 * math.sin(t * 23)) + z * s * 0.245
    sheet(water, "water", p, 1.0)
    fall = np.array([[d * run + d * 0.05 + up * 0.2 + z * s * 0.23 + d * 0.9 * t * [1, 0, 1] - UP * 1.7 * t * t for t in np.linspace(0, 1, 9)] for s in (1, -1)])
    sheet(water, "water", fall, 1.0)
    return mesh, water


def trestle(height=4.0):
    """Two raking legs with their cross pieces and a sill for the trough to lie on: its head at the origin, its feet `height` under it."""
    mesh, rng = Mesh(), np.random.default_rng(int(height * 10))
    timber(mesh, (0, -0.1, -0.48), (0, -0.1, 0.48), 0.13, 0.13, rng, (1, 0, 0))
    for s in (-1, 1): timber(mesh, (0, -height, s * (0.36 + 0.13 * height)), (0, -0.04, s * 0.34), 0.13, 0.13, rng, (1, 0, 0))
    for k, y in enumerate(np.arange(0.9, height - 0.3, 1.1)): timber(mesh, (0.09, -y, -0.42 - 0.13 * y), (0.09, -y - 0.25 * (-1) ** k, 0.42 + 0.13 * y), 0.09, 0.05, rng, (0, 1, 0))
    return mesh


def tool(mesh, kind, foot, head, rng):
    """A pick, a shovel or a bar standing from `foot` to `head`."""
    foot, head = np.asarray(foot, float), np.asarray(head, float)
    d = unit(head - foot)
    side = unit(np.cross(d, [0.2, 0, 1.0]))
    if kind == "bar":
        pole(mesh, foot, head, 0.014, 3, 0.05, 6, "iron")
        return
    pole(mesh, foot + (d * 0.3 if kind == "shovel" else 0), head, 0.019, 3, 0.12, 8, "handle")
    if kind == "pick":
        pts = [head - d * 0.05 + side * 0.36 * t - d * 0.13 * t * t for t in np.linspace(-1, 1, 11)]
        tube(mesh, "iron", pts, [0.007 + 0.021 * (1 - abs(t)) ** 0.7 for t in np.linspace(-1, 1, 11)], 6, 0.3, 1)
        return
    f = unit(np.cross(side, d))
    g = np.zeros((7, 7, 3))
    for i, v in enumerate(np.linspace(0, 1, 7)):
        for j, u in enumerate(np.linspace(-1, 1, 7)):
            w = 0.135 * (1 - 0.95 * max(0.0, 0.42 - v) ** 2 / 0.18)
            g[i, j] = foot + d * 0.36 * v + side * w * u + f * (0.035 * u * u - 0.02)
    sheet(mesh, "iron", g, 0.5)
    sheet(mesh, "iron", g[:, ::-1] + f * 0.004, 0.5)


def tools():
    """Tools leant on the rock (toward -z) and a sack at their foot."""
    mesh, rng = Mesh(), np.random.default_rng(17)
    tool(mesh, "pick", (-0.75, 0, 0.5), (-0.62, 1.22, 0.02), rng)
    tool(mesh, "shovel", (-0.28, 0, 0.55), (-0.1, 1.35, 0.0), rng)
    tool(mesh, "shovel", (0.12, 0, 0.62), (0.3, 1.3, 0.02), rng)
    tool(mesh, "bar", (0.5, 0, 0.4), (0.55, 1.5, 0.0), rng)
    lathe(mesh, "sack", (0.82, 0, 0.42), [(0, 0), (0.25, 0.0), (0.32, 0.07), (0.31, 0.2), (0.22, 0.34), (0.08, 0.4), (0.12, 0.48), (0.05, 0.47), (0, 0.44)], 18, 0.6)
    ruffle(mesh, "sack", 0.05)
    return mesh


def ruffle(mesh, name, amount):
    part = mesh.parts[name]
    for p in part[0]: p += (noise(p.astype(float), 0.3, 21)[:, None] * amount).astype(np.float32) * [1, 0.4, 1]


def bench():
    """The miners' bench: thick boards on crossed trestles, a vice, chisels, a hammer, wedges; a barrel of tools beside it."""
    mesh, rng = Mesh(), np.random.default_rng(18)
    for i in range(4): box(mesh, "board", (rng.normal(0, 0.03), 0.84, (i - 1.5) * 0.19), (1.95, 0.07, 0.183), rng=rng)
    for x in (-0.75, 0.75):
        for s in (-1, 1): timber(mesh, (x, 0, s * 0.38), (x, 0.8, s * 0.26), 0.1, 0.1, rng, (1, 0, 0))
        timber(mesh, (x, 0.28, -0.33), (x, 0.28, 0.33), 0.08, 0.06, rng, (0, 1, 0))
        timber(mesh, (x, 0.75, -0.36), (x, 0.75, 0.36), 0.09, 0.08, rng, (0, 1, 0))
    timber(mesh, (-0.85, 0.3, 0), (0.85, 0.3, 0), 0.08, 0.06, rng, (0, 1, 0))
    for k in range(9):
        a, x, z = rng.uniform(0, 3.14), rng.uniform(-0.8, 0.6), rng.uniform(-0.28, 0.28)
        axes = np.array([[math.cos(a), 0, -math.sin(a)], [0, 1, 0], [math.sin(a), 0, math.cos(a)]])
        box(mesh, "iron", (x, 0.888, z), (rng.uniform(0.12, 0.26), 0.022, 0.026), axes, rng=rng)
        if k % 2: box(mesh, "handle", np.array([x, 0.89, z]) + axes[0] * 0.18, (0.16, 0.03, 0.034), axes, rng=rng)
    box(mesh, "iron", (0.78, 0.95, 0.1), (0.12, 0.15, 0.2), rng=rng)
    box(mesh, "iron", (0.78, 1.02, 0.24), (0.14, 0.09, 0.05), rng=rng)
    pole(mesh, (0.78, 0.95, 0.24), (0.78, 0.95, 0.42), 0.014, 2, 0, 6, "iron")
    lathe(mesh, "clay", (-0.55, 0.875, -0.16), [(0, 0), (0.05, 0), (0.065, 0.07), (0.035, 0.14), (0.04, 0.17), (0, 0.17)], 12)
    return mesh


def cask(mesh, at, r=0.27, h=0.78):
    n = 16
    for k in range(n):   # (staves: each its own piece of the wood)
        a = 2 * math.pi * k / n
        rows = []
        for y in np.linspace(0, 1, 7):
            q = r * (0.84 + 0.16 * math.sin(math.pi * y))
            rows.append([np.asarray(at) + [q * math.cos(b), h * y, q * math.sin(b)] for b in (a + math.pi / n * 0.97, a - math.pi / n * 0.97)])
        g = np.array(rows)
        i = np.arange(6) * 2
        idx = np.stack([i, i + 2, i + 1, i + 1, i + 2, i + 3], 1).reshape(-1)
        out = g.reshape(-1, 3) - np.asarray(at) - [0, h / 2, 0]
        uv = np.stack([g[..., 1].reshape(-1) / 1.2 + k * 0.37, np.tile([0, 0.08], 7) + k * 0.13], 1)
        mesh.add("plank", g.reshape(-1, 3), out * [1, 0.2, 1], uv, np.concatenate([idx, idx[::-1]]))
    for y in (0.1, 0.3, 0.7, 0.9):
        q = r * (0.84 + 0.16 * math.sin(math.pi * y)) + 0.004
        lathe(mesh, "iron", np.asarray(at) + [0, h * y - 0.02, 0], [(q, 0), (q + 0.007, 0.0), (q + 0.007, 0.045), (q, 0.045)], 24)


def tool_barrel():
    mesh, rng = Mesh(), np.random.default_rng(19)
    cask(mesh, (0, 0, 0))
    lathe(mesh, "black", (0, 0.6, 0), [(0.24, 0), (0, 0.001)], 16)
    for k in range(7):
        a = 0.9 * k + rng.uniform(0, 0.5)
        o = np.array([math.cos(a), 0, math.sin(a)])
        tool(mesh, ("bar", "shovel", "pick")[(k * 2) % 3] if k % 3 == 0 else "bar", o * -0.1 + UP * 0.35, o * 0.21 + UP * rng.uniform(0.95, 1.15), rng)
    return mesh


def crate(mesh, at, size, yaw, rng, boards=3):
    """An open crate of boards with corner posts."""
    c, s = math.cos(yaw), math.sin(yaw)
    axes = np.array([[c, 0, -s], [0, 1, 0], [s, 0, c]])
    w, h, d = size

    def put(x, y, z): return np.asarray(at, float) + axes[0] * x + UP * y + axes[2] * z
    for i in range(boards):
        y = h * (i + 0.5) / boards
        for t in (-1, 1):
            box(mesh, "plank", put(rng.normal(0, 0.006), y, t * d / 2), (w, h / boards - 0.012, 0.026), axes, rng=rng)
            box(mesh, "plank", put(t * w / 2, y, rng.normal(0, 0.006)), (0.026, h / boards - 0.012, d), axes, rng=rng)
    box(mesh, "plank", put(0, 0.02, 0), (w, 0.03, d), axes, rng=rng)
    for t in (-1, 1):
        for u in (-1, 1): box(mesh, "beam", put(t * (w / 2 + 0.012), h / 2, u * (d / 2 + 0.012)), (0.06, h + 0.03, 0.06), axes, rng=rng)
    return put


def crates():
    mesh, rng = Mesh(), np.random.default_rng(20)
    crate(mesh, (0, 0, 0), (0.95, 0.48, 0.66), 0.25, rng)
    put = crate(mesh, (0.95, 0, 0.75), (0.82, 0.42, 0.6), -0.3, rng)
    for _ in range(14): lump(mesh, "slag", put(rng.uniform(-0.3, 0.3), rng.uniform(0.18, 0.34), rng.uniform(-0.2, 0.2)), rng.uniform(0.05, 0.09), rng, 2)
    pole(mesh, put(0.1, 0.2, 0), put(0.35, 0.62, -0.12), 0.018, 5, 0.1, 7, "handle")
    return mesh


def basket(load="ore", squat=1.0):
    """A wicker basket of ore (or of the quarry's stone); `squat`: how tall for its width."""
    mesh, rng = Mesh(), np.random.default_rng(22)
    rows, n = 15, 40

    def radius(t): return 0.24 + 0.1 * math.sin(math.pi * (0.12 + 0.6 * t))
    for j in range(rows):
        t = j / (rows - 1)
        r = radius(t)
        pts = [((r + 0.012 * (-1) ** (i // 2 + j)) * math.cos(2 * math.pi * i / n), 0.02 + 0.4 * t, (r + 0.012 * (-1) ** (i // 2 + j)) * math.sin(2 * math.pi * i / n)) for i in range(n + 1)]
        tube(mesh, "wicker", pts, [0.0165 if j < rows - 1 else 0.026] * (n + 1), 5, 0.3, j)
    for i in range(n // 2):
        a = 2 * math.pi * (i + 0.25) / (n // 2)
        tube(mesh, "wicker", [(radius(t) * math.cos(a), 0.02 + 0.4 * t, radius(t) * math.sin(a)) for t in np.linspace(0, 1, 5)], [0.011] * 5, 4, 0.3, i)
    lathe(mesh, "black", (0, 0.2, 0), [(0.3, 0), (0, 0.001)], 16)
    ore_heap(mesh, (0, 0.3, 0), 0.26, 0.2, 44, rng, (0.055, 0.09), material=load)
    for part in mesh.parts.values():
        for p in part[0]: p[:, 1] *= squat
    return mesh


def heaps():
    """Dressed grey stone stacked, and the ore heaped before it."""
    mesh, rng = Mesh(), np.random.default_rng(23)
    from props import stone
    for j in range(5):
        n = 5 - j
        for i in range(n):
            for k in range(3 - j // 2):
                half = np.array([rng.uniform(0.12, 0.17), 0.085, rng.uniform(0.1, 0.13)])
                grey = Mesh()
                stone(grey, np.array([(i - (n - 1) / 2) * 0.31 + rng.normal(0, 0.02), 0.08 + j * 0.155, -0.55 + (k - 1) * 0.25 + rng.normal(0, 0.02)]), half, rng, rng.normal(0, 0.1), 3, 0.6)
                for p, nn, uv, idx, _ in grey.parts.values(): mesh.add("grey", p, nn, uv, idx)
    ore_heap(mesh, (-0.35, 0, 0.35), 0.62, 0.42, 120, rng, (0.055, 0.115), (1.15, 0.8))
    return mesh


def gravel():
    """What lies about a yard where stone is broken: chips and stones on an 11 x 11 m floor, ore dropped along the line."""
    mesh, rng = Mesh(), np.random.default_rng(24)
    for _ in range(520):
        x, z = rng.uniform(-5.5, 5.5, 2)
        k = rng.uniform(0.018, 0.045) if rng.uniform() < 0.9 else rng.uniform(0.05, 0.1)
        lump(mesh, ("pale", "warm", "grey")[rng.integers(3)], (x, k * 0.2, z), k, rng, 2)
    at, d = spline(LINE)
    for _ in range(46):
        i = rng.integers(14, len(at))
        k = rng.uniform(0.025, 0.055)
        off = rng.normal(0, 0.55, 2)
        x, z = at[i] + off - [0, 6.6]
        if max(abs(x), abs(z)) < 5.5: lump(mesh, "ore", (x, k * 0.4, z), k, rng, 2)
    return mesh


def ball(mesh, material, at, r, squash=1.0, sides=20):
    lathe(mesh, material, at, [(r * math.sin(a), -r * squash * math.cos(a)) for a in np.linspace(0, math.pi, 13)], sides)


def limb(mesh, a, b, r0, r1):
    a, b = np.asarray(a, float), np.asarray(b, float)
    ts = [0, 0.06, 0.12, 0.5, 0.88, 0.94, 1]
    tube(mesh, "brass", [a + (b - a) * t for t in ts], [r0 * 0.8, r0 * 1.25, r0, (r0 + r1) / 2, r1, r1 * 1.25, r1 * 0.8], 14, 0.4, 1)


def miner(mason=False):
    """The brass miner, 1.2 m, front toward +z: helmet with its lamp, a kettle of a body, ball joints, a pick on its shoulder and a satchel. The quarry's
    `mason` holds a chisel before it and a hammer raised."""
    mesh, brass, glass, rng = Mesh(), Mesh(), Mesh(), np.random.default_rng(25)
    for s in (-1, 1):
        x = 0.12 * s
        lathe(brass, "brass", (x * 1.15, 0, 0.03), [(0, 0), (0.085, 0), (0.09, 0.025), (0.075, 0.07), (0.05, 0.1), (0, 0.105)], 16)
        limb(brass, (x * 1.1, 0.09, 0.0), (x, 0.24, 0.01), 0.05, 0.042)
        ball(brass, "brass", (x, 0.265, 0.012), 0.052)
        limb(brass, (x, 0.28, 0.01), (x * 0.9, 0.42, 0), 0.044, 0.052)
        ball(brass, "brass", (0.225 * s, 0.735, 0), 0.068)
    lathe(brass, "brass", (0, 0.4, 0), [(0, 0), (0.12, 0.0), (0.15, 0.03), (0.155, 0.055), (0.145, 0.065), (0.17, 0.14), (0.19, 0.25), (0.18, 0.34), (0.13, 0.4), (0.135, 0.415), (0.07, 0.425), (0.06, 0.47), (0, 0.47)], 28)
    for y, r in ((0.475, 0.158), (0.66, 0.194), (0.785, 0.146)): lathe(brass, "copper", (0, y, 0), [(r - 0.01, -0.01), (r + 0.006, -0.008), (r + 0.006, 0.008), (r - 0.01, 0.01)], 28)
    for a in np.linspace(0, 6.28, 14, endpoint=False): ball(brass, "copper", (0.196 * math.cos(a), 0.685, 0.196 * math.sin(a)), 0.009, 1, 6)
    lathe(brass, "copper", (0, 0.57, 0.0), [(0, 0)] * 2 + [(0.001, 0)], 4)
    # the head: a round pot, two eyes in rings, the miner's helmet with its brim and its lamp
    lathe(brass, "brass", (0, 0.86, 0), [(0, 0), (0.09, 0.0), (0.118, 0.035), (0.125, 0.1), (0.12, 0.15), (0, 0.16)], 24)
    for s in (-1, 1):
        turned(brass, "copper", (0.05 * s, 0.945, 0.108), [(0, 0), (0.036, 0), (0.036, 0.022), (0.026, 0.024), (0.026, 0.01), (0, 0.01)])
        turned(glass, "glass", (0.05 * s, 0.945, 0.119), [(0.025, 0), (0.018, 0.008), (0, 0.011)])
    lathe(brass, "brass", (0, 0.985, 0), [(0.1, 0), (0.178, -0.012), (0.182, -0.002), (0.146, 0.016), (0.142, 0.07), (0.115, 0.125), (0.06, 0.158), (0, 0.166)], 28)
    lathe(brass, "copper", (0, 1.0, 0), [(0.145, 0), (0.152, 0.004), (0.152, 0.02), (0.143, 0.024)], 28)
    turned(brass, "copper", (0.0, 1.09, 0.105), [(0, 0), (0.05, 0), (0.062, 0.05), (0.066, 0.075), (0.056, 0.078), (0.05, 0.05), (0, 0.045)])
    turned(glass, "glass", (0.0, 1.09, 0.155), [(0.05, 0), (0.035, 0.012), (0, 0.017)])
    # its right arm holds the pick over the shoulder, the left hangs
    arms = ((-1, (-0.33, 0.66, 0.12), (-0.24, 0.86, 0.27)), (1, (0.3, 0.6, 0.12), (0.13, 0.6, 0.34))) if mason else ((-1, (-0.3, 0.6, 0.06), (-0.26, 0.58, 0.24)), (1, (0.31, 0.58, 0.02), (0.31, 0.43, 0.13)))
    for s, elbow, hand in arms:
        limb(brass, (0.24 * s, 0.72, 0), elbow, 0.036, 0.034)
        ball(brass, "brass", elbow, 0.043)
        limb(brass, elbow, hand, 0.034, 0.03)
        ball(brass, "brass", hand, 0.045)
        for k in range(3): limb(brass, np.array(hand) + [0.018 * (k - 1), -0.02, 0.02], np.array(hand) + [0.022 * (k - 1), -0.055, 0.055], 0.011, 0.009)
    if mason:
        pole(mesh, (0.15, 0.7, 0.33), (0.06, 0.5, 0.4), 0.012, 3, 0, 6, "iron")
        pole(mesh, (-0.27, 0.78, 0.24), (-0.16, 1.04, 0.33), 0.013, 4, 0.05, 7, "handle")
        d = unit(np.array([0.11, 0.26, 0.09]))
        x = unit(np.cross(d, [1.0, 0, -0.4]))
        box(mesh, "iron", (-0.155, 1.05, 0.335), (0.15, 0.055, 0.055), np.array([x, d, np.cross(x, d)]), rng=rng)
        tool(mesh, "pick", (-0.2, 0.42, -0.2), (0.2, 0.95, -0.24), rng)
    else: tool(mesh, "pick", (-0.25, 0.46, 0.33), (-0.3, 1.02, -0.14), rng)
    box(mesh, "leather", (0.235, 0.5, -0.04), (0.09, 0.19, 0.23), np.array([[0.98, 0.17, 0], [-0.17, 0.98, 0], [0, 0, 1]]), rng=rng)
    box(mesh, "leather", (0.265, 0.55, -0.04), (0.07, 0.11, 0.24), np.array([[0.98, 0.17, 0], [-0.17, 0.98, 0], [0, 0, 1]]), rng=rng)
    tube(mesh, "leather", [(0.24, 0.6, 0.05), (0.13, 0.73, 0.165), (-0.06, 0.82, 0.12), (-0.13, 0.82, 0.0), (-0.05, 0.8, -0.13), (0.14, 0.7, -0.165), (0.24, 0.6, -0.12)], [0.014] * 7, 5, 0.3, 1)
    return mesh, brass, glass


def turned(mesh, material, at, profile):
    """A lathe's piece laid with its axis along +z."""
    m = Mesh()
    lathe(m, material, (0, 0, 0), profile, 20)
    t = np.array([[1, 0, 0], [0, 0, 1], [0, -1, 0]], float)
    for name, (p, n, uv, idx, _) in m.parts.items(): mesh.add(name, np.concatenate(p) @ t + at, np.concatenate(n) @ t, np.concatenate(uv), np.concatenate(idx))


def corner():
    """Where the miner works: a flat stone, split logs, a stool, a bucket of ore."""
    mesh, rng = Mesh(), np.random.default_rng(26)
    from forest import bucket, log
    from props import stone
    for x, z, w, d in ((-0.35, 0.05, 0.55, 0.42), (0.55, 0.15, 0.48, 0.4), (0.1, -0.5, 0.6, 0.3)): stone(mesh, np.array([x, -0.01, z]), np.array([w, 0.07, d]), rng, rng.normal(0, 0.2), 4, 0.9)
    for i, (x, y) in enumerate(((0, 0.1), (0.17, 0.09), (0.35, 0.1), (0.09, 0.24), (0.26, 0.23))): log(mesh, (-1.5 + x, y + 0.0, 0.32), (-1.42 + x, y, -0.36), 0.082, 0.075, 40 + i, 10)
    for k in range(16): lump(mesh, "ore", (-0.95 + rng.normal(0, 0.24), 0.05, 0.62 + rng.normal(0, 0.12)), rng.uniform(0.035, 0.075), rng, 2)
    lathe(mesh, "board", (0.98, 0.44, -0.3), [(0, 0), (0.17, 0), (0.175, 0.02), (0.17, 0.045), (0, 0.045)], 16)
    for k in range(3): pole(mesh, (0.98 + 0.17 * math.cos(2.1 * k), -0.05, -0.3 + 0.17 * math.sin(2.1 * k)), (0.98 + 0.1 * math.cos(2.1 * k), 0.45, -0.3 + 0.1 * math.sin(2.1 * k)), 0.022, k, 0.1, 7, "handle")
    b = bucket()
    for name, (p, n, uv, idx, _) in b.parts.items(): mesh.add({"stake": "plank", "steel": "iron"}.get(name, name), np.concatenate(p) * 1.15 + [0.62, 0.05, 0.12], np.concatenate(n), np.concatenate(uv), np.concatenate(idx))
    ore_heap(mesh, (0.62, 0.3, 0.12), 0.11, 0.08, 12, rng, (0.035, 0.05))
    return mesh


def build(out, tex):
    def maps(name, color=(1, 1, 1)): return {**{k: f"{tex}/{name}_{k}.jpg" for k in ("albedo", "normal", "arm")}, "color": list(color)}
    iron, rust = maps("earth", (0.34, 0.33, 0.34)), maps("earth", (0.62, 0.52, 0.48))
    mats = {"beam": maps("wood", (0.98, 0.98, 0.98)), "board": maps("wood", (1.0, 0.98, 0.94)), "plank": maps("wood", (0.8, 0.76, 0.72)), "handle": maps("wood", (1.05, 0.82, 0.58)), "sleeper": maps("wood", (0.8, 0.76, 0.72)),
        "wicker": maps("wood", (0.86, 0.66, 0.42)), "rope": maps("wood", (1.1, 0.96, 0.74)), "cut": maps("wood", (1.2, 1.0, 0.8)), "bark": maps("plates", (1.5, 1.4, 1.3)), "end": {"albedo": f"{tex}/log_end_albedo.jpg"}, "stake": maps("wood", (0.95, 0.74, 0.52)),
        "rock": maps("cliff"), "dark": maps("cliff", (0.5, 0.41, 0.33)), "earth": maps("earth", (0.95, 0.8, 0.64)), "black": {"color": [0.004, 0.003, 0.002]},
        "iron": iron, "steel": iron, "rail": rust, "bright": maps("earth", (1.0, 1.05, 1.15)), "slag": maps("stone", (0.3, 0.28, 0.3)),
        "ore": {"albedo": f"{tex}/ore_albedo.jpg", "normal": f"{tex}/stone_normal.jpg", "arm": f"{tex}/stone_arm.jpg"},
        "grey": maps("stone", (0.68, 0.7, 0.74)), "pale": maps("stone", (0.95, 0.88, 0.76)), "warm": maps("stone", (0.86, 0.66, 0.46)), "stone": maps("stone"), "stone_grey": maps("stone", (0.74, 0.74, 0.74)), "stone_warm": maps("stone", (0.92, 0.8, 0.64)),
        "sack": maps("earth", (1.3, 1.25, 1.1)), "leather": maps("clay", (0.5, 0.3, 0.17)), "clay": maps("clay", (0.9, 0.64, 0.5))}
    count = {}

    def save(name, mesh, materials=mats):
        mesh.save(out / f"{name}.gltf", materials)
        count[name] = mesh.triangles()
    plain = {"glass": {"color": [1.0, 0.62, 0.25], "roughness": 0.4, "emissive": [6.0, 2.5, 0.6]}, "water": {"color": [0.1, 0.24, 0.23], "roughness": 0.06},
        "brass": {**maps("brass", (0.95, 0.55, 0.17)), "metallic": 1}, "copper": {**maps("brass", (0.8, 0.36, 0.17)), "metallic": 1}}
    mesh, leaves = rock_face()
    save("mine_rock", mesh)
    save("mine_rock_ivy", leaves, {"leaves": {"albedo": f"{tex}/card_ivy.png", "cutout": True}})
    mesh, glass = gallery()
    save("mine_gallery", mesh)
    save("mine_gallery_glass", glass, plain)
    for name, make in (("rails", rails), ("cart", cart), ("cart_stone", lambda: cart("pale")), ("wagon", wagon), ("wheels", wheelset), ("wagon_hook", wagon_hook), ("cart_box", lambda: cart(wheels=False)), ("cart_empty", lambda: cart(None, False)), ("cart_wheels", cart_wheels), ("tools", tools), ("bench", bench), ("barrel", tool_barrel), ("crates", crates), ("basket", basket), ("heaps", heaps), ("gravel", gravel), ("corner", corner), ("track", track), ("floor", floor), ("mound", mound), ("rubble", rubble)): save(f"mine_{name}", make())
    mesh, glass = Mesh(), Mesh()   # the lanterns of the tunnels (mine.json lamps): the lamp's light is at the flame, the origin a little under it
    lantern(mesh, glass, (0, -0.16, 0), 1.45, 0.02)
    save("mine_lantern", mesh)
    save("mine_lantern_glass", glass, plain)
    mesh, brass = call_bell()
    for name, (p, n, uv, idx, _) in brass.parts.items(): mesh.add(name, np.concatenate(p), np.concatenate(n), np.concatenate(uv), np.concatenate(idx))
    save("mine_bell", mesh, {**mats, "brass": plain["brass"]})
    mesh, arm = lever()
    save("mine_lever", mesh)
    save("mine_lever_arm", arm)
    mesh, water = sluice()
    save("mine_sluice", mesh)
    save("mine_sluice_water", water, plain)
    mesh, water = tank()
    save("mine_tank", mesh)
    save("mine_tank_water", water, plain)
    for h in (2, 4, 6): save(f"mine_trestle_{h}", trestle(h))
    mesh, brass, glass = miner()
    save("miner", mesh)
    for part in ("brass", "copper"):
        one = Mesh()
        one.parts = {part: brass.parts[part]}
        save(f"miner_{part}", one, plain)
    save("miner_glass", glass, {"glass": {**plain["glass"], "emissive": [1.3, 0.7, 0.28]}})
    return count
