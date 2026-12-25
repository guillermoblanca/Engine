"""The big forest: the old wood (a holm oak, trunks fallen and mossed over, rocks, mushrooms, windfall) and the loggers' camp in it (the great saw in its
cut, the timber cart, the deck of logs by the flume, the shelter and its fire, cordwood, the charcoal mound), the stream's spring, the flume's mouth and the
small charger. Metres, y up, the front toward +z."""
import math
import numpy as np
from PIL import Image
from forest import disc, log, stump
from gltfio import Mesh
from house import UP, barrel, box, lathe, pole
from mine import crate, lump, noise, sheet, timber
from plants import curve, leafy_card, puff, quad, tube, unit
from props import stone


# ------------------------------------------------------------------------------------------------ the pictures
def moss_picture(out, side=512, seed=71):
    """Moss, about half a metre of it: cushions of tiny stars, bright on their tops and near black between them. Repeats both ways."""
    from textures import bumps, waves
    r = np.random.default_rng(seed)
    cushion, star, hair = waves(r, 9, 9, side), waves(r, 46, 46, side), waves(r, 120, 120, side)
    h = np.clip(0.5 * cushion + 0.32 * star + 0.18 * hair, 0, 1)
    h = (h - h.min()) / (h.max() - h.min())
    deep, mid, tip = np.array([0.055, 0.075, 0.018]), np.array([0.19, 0.25, 0.05]), np.array([0.44, 0.47, 0.12])
    t = h[..., None]
    rgb = np.where(t < 0.5, deep + (mid - deep) * t * 2, mid + (tip - mid) * (t * 2 - 1))
    brown = np.clip((waves(r, 5, 5, side) - 0.62) / 0.2, 0, 1)[..., None]
    rgb = rgb * (1 - 0.45 * brown) + np.array([0.30, 0.23, 0.10]) * t * 0.45 * brown
    Image.fromarray((np.clip(rgb, 0, 1) * 255).astype(np.uint8)).save(out / "moss_albedo.jpg", quality=93)
    Image.fromarray(bumps(h, 7.0)).save(out / "moss_normal.jpg", quality=94)
    Image.fromarray((np.dstack([0.45 + 0.55 * h, np.full_like(h, 0.96), np.zeros_like(h)]) * 255).astype(np.uint8)).save(out / "moss_arm.jpg", quality=90)


def cards(out):
    moss_picture(out)
    leafy_card(out / "card_oak.png", 72, (20, 33, 16), (74, 92, 42), 0.082, 0.036, 15, 34, back=(84, 94, 60), spread=1.1, height=0.9)


# ------------------------------------------------------------------------------------------------ moss
def finer(p, n, t, most, edge_of):
    """The triangles with every edge longer than `most` that is near the patches' edge (`edge_of`: 0 there) cut in two (the same for the two triangles of an edge: no gap opens between them)."""
    e = np.sort(np.stack([t, np.roll(t, -1, 1)], 2).reshape(-1, 2), axis=1)
    edges, which = np.unique(e, axis=0, return_inverse=True)
    long = np.linalg.norm(p[edges[:, 0]] - p[edges[:, 1]], axis=1) > most
    m = edge_of(p, n)
    long &= (np.abs(m[edges]).min(1) < 0.12) | (m[edges[:, 0]] * m[edges[:, 1]] < 0)
    at = np.where(long, len(p) + np.cumsum(long) - 1, -1)
    cut = edges[long]
    p, n = np.concatenate([p, p[cut].mean(1)]), np.concatenate([n, n[cut].mean(1)])
    n /= np.maximum(np.linalg.norm(n, axis=1, keepdims=True), 1e-9)
    out = []
    for (a, b, c), (x, y, z) in zip(t, at[which.reshape(-1)].reshape(-1, 3)):   # (x between a and b, y between b and c, z between c and a)
        if x < 0 and y >= 0: a, b, c, x, y, z = b, c, a, y, z, x
        if x < 0 and z >= 0: a, b, c, x, y, z = c, a, b, z, x, y
        if x < 0: out += [(a, b, c)]
        elif y >= 0 and z >= 0: out += [(a, x, z), (x, b, y), (z, y, c), (x, y, z)]
        elif y >= 0: out += [(a, x, c), (x, b, y), (x, y, c)]
        elif z >= 0: out += [(a, x, z), (x, b, z), (z, b, c)]
        else: out += [(a, x, c), (x, b, c)]
    return p, n, np.array(out)


def mossed(mesh, source, seed, cover=0.35, thick=0.035, scale=0.55, up=UP, skip=("end", "cut", "leaves", "rope", "iron", "steel", "handle", "plank", "torn", "char", "sack")):
    """A coat of moss over what faces `up` in `source`: one soft skin over its edges, in patches that thin out to nothing and end in a curve on the
    stone itself. `cover`: -1 bare .. 1 all."""
    up = unit(np.asarray(up, float))
    for name, (p, n, uv, idx, _) in list(source.parts.items()):
        if name in skip or name == "moss": continue
        p, n = np.concatenate(p).astype(float), np.concatenate(n).astype(float)
        t = np.concatenate(idx).reshape(-1, 3)
        # the corners of the faces that meet in a point are one, looking the way they look together
        _, first, one = np.unique(np.round(p, 4), axis=0, return_index=True, return_inverse=True)
        one = one.reshape(-1)
        soft = np.stack([np.bincount(one, n[:, k], len(first)) for k in range(3)], 1)
        p, n, t = p[first], soft / np.maximum(np.linalg.norm(soft, axis=1, keepdims=True), 1e-9), one[t]
        t = t[(t[:, 0] != t[:, 1]) & (t[:, 1] != t[:, 2]) & (t[:, 0] != t[:, 2])]
        thickness = lambda p, n: n @ up + 0.55 * noise(p, scale, seed) + 0.18 * noise(p, scale * 0.3, seed + 1) - (0.5 - cover)
        t = t[(thickness(p, n)[t] > -0.45).any(1)]
        for _ in range(2):
            if len(t): p, n, t = finer(p, n, t, max(0.11, scale * 0.16), thickness)
        if not len(t): continue
        m = thickness(p, n)
        # cut where it thins out to nothing
        whole_, cut = (m[t] > 0).all(1), (m[t] > 0).any(1) & ~(m[t] > 0).all(1)
        out, more, depth, count = [tuple(q) for q in t[whole_]], [], [], len(p)
        between = {}
        def edge(a, b):
            key = (min(a, b), max(a, b))
            if key not in between:
                k = m[a] / (m[a] - m[b])
                between[key] = count + len(more)
                more.append((p[a] + (p[b] - p[a]) * k, n[a] + (n[b] - n[a]) * k))
            return between[key]
        for q in t[cut]:
            while not (m[q[0]] > 0 and m[q[2]] <= 0): q = np.roll(q, -1)   # (the first is in, the last is out)
            a, b, c = q
            if m[b] > 0: x, y = edge(b, c), edge(a, c); out += [(a, b, x), (a, x, y)]
            else: out += [(a, edge(a, b), edge(a, c))]
        if not out: continue
        if more: p, n, m = np.concatenate([p, [q for q, _ in more]]), np.concatenate([n, [q for _, q in more]]), np.concatenate([m, np.zeros(len(more))])
        n /= np.maximum(np.linalg.norm(n, axis=1, keepdims=True), 1e-9)
        out = np.array(out)
        used, back = np.unique(out, return_inverse=True)
        p, n, m = p[used], n[used], m[used]
        lift = np.clip(0.003 + m * 0.12, 0.003, thick)
        major = np.abs(n).argmax(1)
        flat = np.stack([np.where(major == 0, p[:, 2], p[:, 0]), np.where(major == 1, p[:, 2], p[:, 1])], 1) / 0.42
        mesh.add("moss", p + n * lift[:, None], n, flat, back.reshape(-1))


def whole(source, seed, cover, thick=0.035, scale=0.55, up=UP):
    mossed(source, source, seed, cover, thick, scale, up)
    return source


def rock(mesh, at, half, rng, material, k=7, turn=0.0):
    """One of props' stones with a material of its own."""
    one = Mesh()
    stone(one, np.asarray(at, float), np.asarray(half, float), rng, turn, k, 0.9)
    for p, n, uv, idx, _ in one.parts.values(): mesh.add(material, p, n, uv, idx)


def mossy_rocks(seed, big):
    """A boulder sunk in the ground and its smaller neighbours, green on top."""
    mesh, rng = Mesh(), np.random.default_rng(seed)
    rock(mesh, (0, big * 0.28, 0), (big * 0.62, big * 0.46, big * 0.5), rng, "rock", 9, rng.uniform(0, 3))
    for i in range(3):
        a, k = rng.uniform(0, 6.28), big * rng.uniform(0.2, 0.36)
        rock(mesh, (math.cos(a) * big * 0.72, k * 0.3, math.sin(a) * big * 0.66), (k, k * 0.7, k * 0.85), rng, "rock", 6, rng.uniform(0, 3))
    return whole(mesh, seed, 0.28, 0.018, big * 0.55)


def skin(mesh, material, g, tile, toward=UP, both=False):
    """mine.sheet with its face toward `toward` (a direction, or a function of the points' middle), whatever way the grid runs."""
    n = np.cross(np.gradient(g, axis=1), np.gradient(g, axis=0)).reshape(-1, 3)
    way = toward(g.reshape(-1, 3)) if callable(toward) else np.broadcast_to(np.asarray(toward, float), n.shape)
    front = g if (n * way).sum() > 0 else g[::-1]
    sheet(mesh, material, front, tile)
    if both: sheet(mesh, material, front[::-1], tile)


# ------------------------------------------------------------------------------------------------ the old wood
def fine_tube(mesh, material, pts, radii, sides, tile, seed, step=0.16):
    """A tube with its points close together (for the moss to have an edge)."""
    pts = np.asarray(pts, float)
    run = np.concatenate([[0], np.cumsum(np.linalg.norm(np.diff(pts, axis=0), axis=1))])
    s = np.linspace(0, run[-1], max(int(run[-1] / step), 2) + 1)
    # (rounded between the points: the mean of the straight and of the smoothed line)
    at = np.stack([np.interp(s, run, pts[:, k]) for k in range(3)], 1)
    soft = at.copy()
    for _ in range(3): soft[1:-1] = (soft[:-2] + 2 * soft[1:-1] + soft[2:]) / 4
    tube(mesh, material, soft, np.interp(s, run, radii), sides, tile, seed)
    return soft


def splinters(mesh, at, d, radius, rng, count=16, long=0.34):
    """The broken end of a trunk: a crown of torn wood."""
    s = unit(np.cross(d, [0.31, 0.12, 0.94]))
    t = np.cross(d, s)
    disc(mesh, "torn", np.asarray(at) - d * 0.02, d, radius * 0.96, 0.0, 14)
    for i in range(count):
        a, r = 2.39996 * i, radius * math.sqrt((i + 0.5) / count) * 0.88
        foot = np.asarray(at) + (s * math.cos(a) + t * math.sin(a)) * r
        w, l = radius * rng.uniform(0.16, 0.3), long * rng.uniform(0.3, 1.0) * (0.5 + 0.6 * r / radius)
        tube(mesh, "torn", [foot - d * 0.05, foot + d * l * 0.5, foot + d * l + rng.normal(0, 0.02, 3)], [w, w * 0.6, 0.004], 4, 0.5, i)


def bracket(mesh, at, out, r, rng):
    """A bracket fungus on a trunk: a half dish, pale below."""
    out = unit(np.array([out[0], 0.0, out[2]]))
    side = np.cross(UP, out)
    rows = [(0.0, 0.32), (0.6, 0.26), (0.9, 0.12), (1.0, 0.0), (0.92, -0.07), (0.0, -0.12)]
    g = np.array([[np.asarray(at) + (side * math.cos(a) * 1.15 + out * math.sin(a)) * r * k + UP * r * y for a in np.linspace(math.pi, 0, 9)] for k, y in rows])
    skin(mesh, "fungus", g[:4], 0.3, UP); skin(mesh, "fungus_pale", g[3:], 0.3, -UP)


def fern(leaves, at, size, rng, count=7, lean=0.55):
    """A fern growing where it can: its fronds all round."""
    for i in range(count):
        a = 2.39996 * i + rng.normal(0, 0.3)
        d = np.array([math.cos(a), 0, math.sin(a)])
        up = unit(UP + d * lean * rng.uniform(0.4, 1.3))
        k = size * rng.uniform(0.75, 1.15)
        quad(leaves, "leaves", np.asarray(at, float) + d * size * 0.06 - UP * 0.03, up, unit(np.cross(up, d) + d * rng.normal(0, 0.4)), k, k, lambda q, d=d: unit(d * 0.4 + UP))


def fallen(kind, seed):
    """0: a pine blown down with the plate of its roots; 1: an old trunk broken in two, hollow with age, half in the ground. Along x."""
    mesh, leaves, rng = Mesh(), Mesh(), np.random.default_rng(seed)
    if kind == 0:
        pts = [(-3.6, 0.56, 0.0), (-2.4, 0.50, 0.06), (-0.8, 0.40, 0.0), (1.0, 0.34, -0.10), (2.6, 0.27, -0.02), (4.0, 0.2, 0.12)]
        soft = fine_tube(mesh, "bark", pts, [0.60, 0.46, 0.42, 0.38, 0.33, 0.27], 26, 1.1, seed)
        splinters(mesh, soft[-1], unit(soft[-1] - soft[-3]), 0.27, rng)
        for x, side, long in ((1.6, 1, 1.5), (2.3, -1, 1.1), (3.0, 1, 0.8), (0.4, -1, 0.5)):   # (the stubs of its limbs)
            c = np.array([x, 0.42, 0.0])
            e = c + np.array([0.55 * long, rng.uniform(0.25, 0.75) * long, side * 0.75 * long])
            fine_tube(mesh, "bark", curve(c, e, (0.2, 0.3, side), rng, 5, 0.08), [0.13, 0.11, 0.095, 0.08, 0.065, 0.05], 9, 0.8, seed + 3)
            splinters(mesh, e, unit(e - c), 0.05, rng, 5, 0.12)
        # the plate: earth held by the roots, standing on edge, and the hollow it left
        q = np.array([[np.array([-3.75 - 0.36 * math.sqrt(max(1 - k * k, 0)) * rng.uniform(0.85, 1.1), 0.72 + 1.12 * k * math.sin(a), 1.28 * k * math.cos(a)]) for a in np.linspace(0, 2 * math.pi, 25)] for k in np.linspace(0.02, 1, 9)])
        q[:, -1] = q[:, 0]
        skin(mesh, "soil", q, 0.9, (-1, 0, 0))
        r = np.array([[np.array([-3.75 + 0.42 * (1 - k) + 0.02, 0.72 + 1.12 * k * math.sin(a), 1.28 * k * math.cos(a)]) for a in np.linspace(0, 2 * math.pi, 25)] for k in np.linspace(0.2, 1, 6)])
        skin(mesh, "soil", r, 0.9, (1, 0, 0))
        for i in range(17):
            a = 2.39996 * i
            d = np.array([rng.normal(-0.15, 0.2), math.sin(a), math.cos(a)])
            k = rng.uniform(1.0, 1.6)
            if 0.72 + d[1] * k < 0.05: k = 0.8
            foot = np.array([-3.72, 0.66, 0]) + d * 0.3
            fine_tube(mesh, "bark", curve(foot, foot + d * k, d + rng.normal(0, 0.3, 3), rng, 6, 0.1), [0.12, 0.1, 0.075, 0.055, 0.04, 0.028, 0.012], 7, 0.7, seed + i, 0.2)
        for i in range(9): lump(mesh, "rock", (-3.95 + rng.normal(0, 0.06), 0.72 + rng.uniform(-0.6, 0.8), rng.uniform(-0.8, 0.8)), rng.uniform(0.05, 0.13), rng, 2)
        for x, z in ((-1.9, 0.30), (-1.6, 0.33), (-0.3, 0.33), (0.0, 0.3)): bracket(mesh, (x, 0.42 + rng.uniform(-0.08, 0.1), z + 0.06), (0, 0, 1), rng.uniform(0.08, 0.13), rng)
        whole(mesh, seed, 0.38, 0.045, 0.8)
        for x, z, k in ((-2.9, 0.62, 0.7), (-1.1, -0.55, 0.75), (0.9, 0.5, 0.55), (-2.0, 0.0, 0.42), (2.0, -0.46, 0.6), (-3.2, -0.8, 0.8)): fern(leaves, (x, 0.95 if z == 0 else 0.0, z), k, rng)
    else:
        for a, b, r0, r1, turn in (((-2.3, 0.26, 0.0), (0.1, 0.22, 0.08), 0.42, 0.38, 1), ((0.55, 0.16, 0.22), (2.4, 0.1, -0.35), 0.36, 0.3, -1)):
            a, b = np.array(a), np.array(b)
            soft = fine_tube(mesh, "bark", [a, (a + b) / 2 + [0, 0.02, 0.03], b], [r0, (r0 + r1) / 2, r1], 24, 1.1, seed)
            d = unit(b - a)
            for end, dd, r in ((a, -d, r0), (b, d, r1)):
                if (end is a) == (turn > 0):   # the hollow end: a rim of wood round the dark
                    s = unit(np.cross(dd, UP)); t = np.cross(dd, s)
                    ring = lambda q, back: np.array([end + (s * math.cos(w) + t * math.sin(w)) * r * q * (1 + 0.08 * math.sin(3 * w)) - dd * back for w in np.linspace(0, 2 * math.pi, 21)])
                    skin(mesh, "torn", np.array([ring(0.99, 0.0), ring(0.74, 0.03)]), 0.5, dd)
                    inner = np.array([ring(0.74, 0.03), ring(0.66, 0.5), ring(0.05, 0.9)])
                    sheet(mesh, "dark", inner, 0.5); sheet(mesh, "dark", inner[::-1], 0.5)
                else: splinters(mesh, end, dd, r, rng, 18, 0.4)
        for x in (-1.7, -1.5, -0.6): bracket(mesh, (x, 0.3 + rng.uniform(-0.05, 0.1), 0.42), (0, 0, 1), rng.uniform(0.09, 0.15), rng)
        whole(mesh, seed, 0.6, 0.05, 0.7)
        for x, z, k in ((-2.0, 0.6, 0.65), (0.35, 0.2, 0.6), (1.4, -0.55, 0.7), (-0.9, -0.55, 0.55), (2.3, 0.35, 0.5)): fern(leaves, (x, 0, z), k, rng)
    return mesh, leaves


def snag(seed=83):
    """A dead pine broken off at four metres, holes of a woodpecker in it, moss at its foot."""
    mesh, leaves, rng = Mesh(), Mesh(), np.random.default_rng(seed)
    pts = curve((0, -0.3, 0), (0.25, 3.9, -0.12), (0.06, 1, 0.04), rng, 8, 0.03)
    soft = fine_tube(mesh, "bark", pts, [0.62, 0.45, 0.38, 0.36, 0.34, 0.32, 0.31, 0.29, 0.27], 22, 1.1, seed)
    splinters(mesh, soft[-1], unit(soft[-1] - soft[-3]), 0.27, rng, 22, 0.7)
    for y, a, k in ((2.5, 0.4, 0.9), (3.1, 2.6, 0.7), (2.0, 4.4, 0.5)):
        c = soft[int(len(soft) * (y + 0.3) / 4.2)]
        d = np.array([math.cos(a), 0.35, math.sin(a)])
        fine_tube(mesh, "bark", curve(c, c + d * k, d, rng, 4, 0.1), [0.09, 0.07, 0.055, 0.04, 0.012], 8, 0.7, seed)
    for y in (0.7, 0.86, 1.02, 1.5, 1.62): bracket(mesh, soft[int(len(soft) * (y + 0.3) / 4.2)] + [0, 0, 0.36], (rng.normal(0, 0.3), 0, 1), rng.uniform(0.09, 0.16), rng)
    low = Mesh()
    mossed(low, mesh, seed, 0.95, 0.045, 0.7, (0.5, 0.35, -0.8))
    p, n, uv, idx, _ = low.parts["moss"]
    p, idx = np.concatenate(p), np.concatenate(idx).reshape(-1, 3)
    keep = p[idx][:, :, 1].max(1) < 2.3
    mesh.add("moss", p, np.concatenate(n), np.concatenate(uv), idx[keep].reshape(-1))
    for a, k in ((0.5, 0.7), (2.4, 0.6), (4.3, 0.75)): fern(leaves, (0.62 * math.cos(a), 0, 0.62 * math.sin(a)), k, rng)
    return mesh, leaves


def holm_oak(height, seed):
    """An old holm oak: a short trunk of three men's girth, limbs that go out before they go up, moss on them, a round dark crown to near the ground."""
    rng, wood, leaves, vine = np.random.default_rng(seed), Mesh(), Mesh(), Mesh()
    fork = np.array([rng.normal(0, 0.15), height * 0.24, rng.normal(0, 0.15)])
    r0 = 0.072 * height
    trunk = curve((0, -0.4, 0), fork, (0.15, 1, 0.1), rng, 6, 0.05)
    trunk = np.vstack([trunk, trunk[-1] + UP * 0.35, trunk[-1] + UP * 0.6])
    fine_tube(wood, "bark", trunk, [r0 * k for k in (1.55, 1.18, 1.0, 0.93, 0.9, 0.9, 0.86, 0.55, 0.05)], 26, 0.9, seed)
    for k in range(7):
        a = 0.8976 * k + rng.normal(0, 0.2)
        d = np.array([math.cos(a), 0, math.sin(a)])
        fine_tube(wood, "bark", curve(d * r0 * 0.7 + UP * 0.55, d * r0 * rng.uniform(2.2, 3.3) - UP * 0.3, d - UP * 0.7, rng, 5, 0.06), [r0 * f for f in (0.42, 0.4, 0.33, 0.25, 0.17, 0.06)], 9, 0.9, seed + k)
    middle, wide = np.array([0, height * 0.62, 0]), height * 0.52
    ends = []
    for i in range(74):
        y = -0.52 + 1.5 * (i + 0.5) / 74
        a, r = 2.39996 * i + rng.normal(0, 0.15), math.sqrt(max(1 - y * y * 0.9, 0.08))
        lump_ = 1 + 0.13 * math.sin(3 * a + 5 * y + seed)
        ends.append(middle + np.array([r * math.cos(a) * wide, y * height * 0.36, r * math.sin(a) * wide]) * lump_ * rng.uniform(0.86, 1.04))
    ends = np.array(ends)
    ang = np.arctan2(ends[:, 2], ends[:, 0]) + math.pi
    for k in range(6):
        mine = ends[(ang / (2 * math.pi) * 6).astype(int).clip(0, 5) == k]
        goal = mine.mean(0) * [0.72, 1, 0.72]
        limb = curve(fork - UP * rng.uniform(0.1, 0.5), goal, (goal[0], height * 0.13, goal[2]), rng, 7, 0.11)
        rl = r0 * rng.uniform(0.42, 0.56)
        fine_tube(wood, "bark", limb, [rl * (1 - 0.6 * i / 7) for i in range(8)], 13, 0.8, seed + k, 0.2)
        for j, e in enumerate(mine):
            c = limb[3 + j % 5]
            tube(wood, "bark", curve(c, e, limb[-1] - limb[3], rng, 5, 0.12), [rl * f for f in (0.34, 0.27, 0.2, 0.14, 0.08, 0.03)], 5, 0.7, seed + j)
    low = Mesh()
    mossed(low, wood, seed, 0.30, 0.04, 0.9)
    for name, part in low.parts.items(): wood.parts[name] = part
    for e in ends: puff(leaves, "leaves", e, wide * 0.30, 0.85, 34, height * 0.108, rng, middle - UP * height * 0.1, -0.55)
    return wood, leaves


def mushrooms(kind, seed):
    """0: milk caps (saffron, dished, ringed); 1: boletes; in their ring among the needles."""
    mesh, rng = Mesh(), np.random.default_rng(seed)
    for i in range(9 if kind == 0 else 6):
        a, r = 2.39996 * i, 0.34 * math.sqrt((i + 0.4) / 9)
        k = rng.uniform(0.6, 1.25)
        at = np.array([r * math.cos(a), -0.01, r * math.sin(a)])
        if kind == 0:
            lathe(mesh, "stem", at, [(0.0, 0), (0.012 * k, 0), (0.011 * k, 0.045 * k)], 9)
            lathe(mesh, "gills", at, [(0.011 * k, 0.04 * k), (0.05 * k, 0.068 * k)], 14)
            lathe(mesh, "milkcap", at, [(0.05 * k, 0.068 * k), (0.053 * k, 0.074 * k), (0.047 * k, 0.079 * k), (0.025 * k, 0.069 * k), (0.0, 0.06 * k)], 14)
        else:
            lathe(mesh, "stem", at, [(0.0, 0), (0.026 * k, 0), (0.029 * k, 0.02 * k), (0.018 * k, 0.075 * k)], 10)
            lathe(mesh, "gills", at, [(0.016 * k, 0.07 * k), (0.056 * k, 0.074 * k)], 14)
            lathe(mesh, "bolete", at, [(0.056 * k, 0.074 * k), (0.062 * k, 0.084 * k), (0.055 * k, 0.104 * k), (0.034 * k, 0.12 * k), (0.0, 0.126 * k)], 14)
    return mesh


def windfall(seed):
    """Fallen branches on the ground, lichen on them."""
    mesh, rng = Mesh(), np.random.default_rng(seed)
    for i in range(3):
        a, l = rng.uniform(0, 6.28), rng.uniform(0.5, 1.1)
        d, c = np.array([math.cos(a), 0, math.sin(a)]), np.array([rng.normal(0, 0.4), 0.03, rng.normal(0, 0.4)])
        r = rng.uniform(0.02, 0.036)
        main = curve(c - d * l, c + d * l, d + [0, 0.03, 0], rng, 6, 0.07) * [1, 0.35, 1] + [0, 0.02, 0]
        tube(mesh, "bark", main, [r * (1 - 0.75 * j / 6) for j in range(7)], 6, 0.6, seed + i)
        for j in (2, 3, 4, 5):
            b = a + (1 if j % 2 else -1) * rng.uniform(0.5, 1.0)
            e = main[j] + np.array([math.cos(b), rng.uniform(0.0, 0.25), math.sin(b)]) * l * rng.uniform(0.25, 0.5)
            tube(mesh, "bark", curve(main[j], e, e - main[j], rng, 3, 0.1), [r * f for f in (0.45, 0.35, 0.22, 0.06)], 5, 0.5, j)
    return mesh


def heather(seed=91):
    """Undergrowth of the pinewood: a low cushion of ferns and shoots, for the scatter."""
    leaves, rng = Mesh(), np.random.default_rng(seed)
    fern(leaves, (0, 0, 0), 0.85, rng, 9, 0.8)
    return leaves


# ------------------------------------------------------------------------------------------------ the loggers' camp
def rope(mesh, pts, r=0.016): tube(mesh, "rope", pts, [r] * len(pts), 6, 0.25, 1)


def great_saw():
    """A log of a big pine on two bucks, the two-man saw half through it, the dust under the cut, wedges and maul. Along x."""
    mesh, rng = Mesh(), np.random.default_rng(101)
    y, r = 0.98, 0.36
    log(mesh, (-2.1, y, 0), (2.1, y + 0.02, 0), r, r * 0.92, 102, 24)
    for x in (-1.25, 1.25):
        for dx in (-0.16, 0.16):
            for s in (-1, 1): pole(mesh, (x + dx, -0.05, 0.62 * s), (x + dx * 0.7, 1.12, -0.42 * s), 0.06, 103 + s, 0.12, 8, "bark")
        pole(mesh, (x - 0.24, 0.36, 0.33), (x + 0.24, 0.36, 0.33), 0.035, 105, 0.1, 7, "bark"); pole(mesh, (x - 0.24, 0.36, -0.33), (x + 0.24, 0.36, -0.33), 0.035, 106, 0.1, 7, "bark")
    # the cut and the blade standing in it
    box(mesh, "dark", (0.02, y + 0.16, 0), (0.014, 0.44, 0.76), rng=rng)
    top = [(0.0, z, y + 0.20 - 0.03 * (z / 0.95) ** 2) for z in np.linspace(-0.95, 0.95, 39)]
    edge = [(0.0, z, y + 0.02 + 0.07 * (z / 0.95) ** 2 + (0.022 if i % 2 else 0.0)) for i, z in enumerate(np.linspace(-0.95, 0.95, 39))]
    for s in (-1, 1): skin(mesh, "steel", np.array([[(0.02 + 0.003 * s, h, z) for _, z, h in line] for line in (top, edge)]), 0.6, (s, 0, 0))
    for s in (-1, 1): pole(mesh, (0.02, y + 0.1, 0.93 * s), (0.02, y + 0.62, 0.95 * s), 0.021, 107, 0.05, 8, "handle")
    # sawdust, a sawn round, wedges in it, the maul leaning
    g = np.array([[(0.02 + 0.62 * k * math.cos(a), 0.17 * (1 - k) ** 1.4 * (1 + 0.1 * math.sin(3 * a)) - 0.01, 0.75 * k * math.sin(a)) for a in np.linspace(0, 2 * math.pi, 25)] for k in np.linspace(1, 0.01, 9)])
    skin(mesh, "dust", g, 0.5)
    log(mesh, (1.1, 0.0, 1.25), (1.1, 0.42, 1.25), 0.34, 0.33, 108, 22)
    for x, z in ((1.0, 1.2), (1.2, 1.32)): box(mesh, "iron", (x, 0.47, z), (0.05, 0.14, 0.03), rng=rng)
    pole(mesh, (1.62, 0.02, 1.1), (1.36, 0.72, 1.2), 0.018, 109, 0.05, 7, "handle")
    box(mesh, "beam", (1.63, 0.08, 1.1), (0.16, 0.15, 0.26), rng=rng)
    for s in (-1, 1): box(mesh, "iron", (1.63, 0.08, 1.1 + 0.115 * s), (0.17, 0.16, 0.02), rng=rng)
    log(mesh, (-1.5, 0.0, 1.2), (-1.5, 0.36, 1.2), 0.3, 0.3, 110, 20)
    # an axe left in it
    d = unit(np.array([0.5, 0.75, 0.35])); side = unit(np.cross(d, UP))
    pole(mesh, np.array([-1.46, 0.48, 1.2]), np.array([-1.46, 0.48, 1.2]) + d * 0.68, 0.019, 111, 0.1, 7, "handle")
    box(mesh, "steel", (-1.47, 0.42, 1.19), (0.055, 0.2, 0.1), np.array([side, unit(np.cross(d, side)), d]))
    return mesh


def wheel(mesh, at, r, rng):
    """A cart wheel in the plane of x and y: hub, twelve spokes, felloes, an iron tyre."""
    at = np.asarray(at, float)
    a = np.linspace(0, 2 * math.pi, 41)
    for z in (-0.035, 0.0, 0.035): tube(mesh, "beam", [at + [(r - 0.07) * math.cos(t), (r - 0.07) * math.sin(t), z] for t in a], [0.052] * 41, 8, 0.5, 1)
    ring = lambda q, z: np.array([at + [q * math.cos(t), q * math.sin(t), z] for t in a])
    skin(mesh, "iron", np.array([ring(r, -0.05), ring(r, 0.05)]), 0.4, lambda p: p - at, True)
    for s in (-1, 1): skin(mesh, "iron", np.array([ring(r, 0.05 * s), ring(r - 0.018, 0.05 * s)]), 0.4, (0, 0, s))
    for t in np.linspace(0, 2 * math.pi, 12, endpoint=False): pole(mesh, at + [0.06 * math.cos(t), 0.06 * math.sin(t), 0], at + [(r - 0.08) * math.cos(t), (r - 0.08) * math.sin(t), 0], 0.026, 3, 0.0, 6, "beam")
    pole(mesh, at - [0, 0, 0.14], at + [0, 0, 0.14], 0.105, 2, 0.0, 14, "beam")
    for z in (-0.12, 0.12): tube(mesh, "iron", [at + [0, 0, z - 0.02], at + [0, 0, z + 0.02]], [0.115] * 2, 14, 0.4, 1)


def timber_cart():
    """The cart that drags trunks: two wheels as tall as a man, the axle bowed over a great log slung from it by chains, its pole out toward +x."""
    mesh, rng = Mesh(), np.random.default_rng(121)
    r = 0.86
    for s in (-1, 1): wheel(mesh, (0, r, 0.78 * s), r, rng)
    timber(mesh, (0, r, -0.72), (0, r + 0.26, -0.4), 0.17, 0.17, rng); timber(mesh, (0, r + 0.26, -0.44), (0, r + 0.26, 0.44), 0.18, 0.18, rng); timber(mesh, (0, r + 0.26, 0.4), (0, r, 0.72), 0.17, 0.17, rng)
    pole(mesh, (-0.55, r + 0.42, 0), (3.3, 0.5, 0), 0.07, 122, 0.08, 10, "beam")
    for s in (-1, 1): pole(mesh, (0.0, r + 0.33, 0.3 * s), (1.5, 0.96, 0.0), 0.035, 123, 0.05, 7, "beam")
    pole(mesh, (3.2, 0.52, 0), (3.2, -0.05, 0.03), 0.035, 124, 0.05, 7, "beam")   # (the prop it rests on)
    pole(mesh, (3.12, 0.55, -0.45), (3.12, 0.55, 0.45), 0.032, 125, 0.05, 8, "handle")
    log(mesh, (-2.3, 0.3, 0.02), (2.0, 0.55, -0.02), 0.3, 0.26, 126, 24)
    for x in (-0.14, 0.14):   # chains round the log, up to the axle
        y = 0.43 + 0.058 * x
        for k in range(26):
            a = 2 * math.pi * k / 26
            c = np.array([x, y + 0.31 * math.sin(a), 0.31 * math.cos(a)])
            t = np.array([0, math.cos(a), -math.sin(a)])
            box(mesh, "iron", c, (0.06, 0.03 if k % 2 else 0.012, 0.012 if k % 2 else 0.03), np.array([t, [1, 0, 0], np.cross(t, [1, 0, 0])]))
        box(mesh, "iron", (x, y + 0.45, 0), (0.03, 0.32, 0.03), rng=rng)
    return mesh


def log_deck():
    """Logs waiting for the flume: seven on two skids between stakes, a cant hook leaning. They lie along x."""
    mesh, rng = Mesh(), np.random.default_rng(131)
    for x in (-1.15, 1.15):
        log(mesh, (x, 0.09, -1.1), (x, 0.07, 1.15), 0.11, 0.1, 132, 12)
        for s in (-1, 1): pole(mesh, (x, -0.1, 1.02 * s), (x + rng.normal(0, 0.03), 1.02, 1.1 * s), 0.05, 133 + s, 0.12, 8, "bark")
    n = 0
    for row, count in enumerate((4, 3, 1)):
        for i in range(count):
            n += 1
            q = 0.235 * rng.uniform(0.94, 1.03)
            z = (i - (count - 1) / 2) * 0.485 + (0.24 if row == 2 else 0)
            slip = rng.uniform(-0.2, 0.2)
            log(mesh, (-1.95 + slip, 0.41 + row * 0.415, z), (1.95 + slip, 0.41 + row * 0.415, z), q, q * 0.92, 134 + n, 20)
    pole(mesh, (0.45, 0.0, 1.45), (0.2, 1.5, 1.02), 0.024, 141, 0.06, 8, "handle")
    tube(mesh, "iron", [(0.4, 0.3, 1.36), (0.48, 0.36, 1.5), (0.5, 0.2, 1.56), (0.46, 0.08, 1.5)], [0.012] * 4, 6, 0.3, 1)
    return mesh


def shelter():
    """The loggers' shelter, open to +z: a canvas thrown over a pole on forked trees, stretched to pegs behind; a bed of branches, a chest, a lamp."""
    mesh, rng = Mesh(), np.random.default_rng(151)
    top, half = 2.15, 1.75
    for s in (-1, 1):
        pole(mesh, (half * s, -0.2, 0.55), (half * s * 0.98, top + 0.02, 0.5), 0.065, 152 + s, 0.12, 9, "bark")
        for k in (-1, 1): pole(mesh, (half * s * 0.98, top - 0.12, 0.5), (half * s * 0.98 + 0.03, top + 0.2, 0.5 + 0.14 * k), 0.035, 154, 0.1, 7, "bark")
    pole(mesh, (-half - 0.3, top + 0.08, 0.5), (half + 0.35, top + 0.1, 0.5), 0.055, 155, 0.1, 9, "bark")
    # the canvas: down behind to its pegs, a flap over the front, sagging between
    path = [(1.18, 1.72), (0.85, 1.98), (0.56, top + 0.16), (0.42, top + 0.13), (0.0, 1.72), (-0.6, 1.10), (-1.2, 0.52), (-1.62, 0.12)]
    s_ = np.linspace(0, 1, len(path)); t_ = np.linspace(0, 1, 25)
    zz, yy = np.interp(t_, s_, [q[0] for q in path]), np.interp(t_, s_, [q[1] for q in path])
    x_ = np.linspace(-1, 1, 41)
    g = np.array([[(x * (half + 0.12), y - 0.10 * (1 - x * x) * math.sin(math.pi * t) - 0.05 * abs(math.sin(5 * math.pi * x / 2)) * math.sin(math.pi * min(1, t * 1.02)) + 0.012 * math.sin(23 * x + 9 * t), z) for x in x_] for t, z, y in zip(t_, zz, yy)])
    skin(mesh, "canvas", g, 1.4); skin(mesh, "canvas", g - [0, 0.012, 0], 1.4, -UP)
    for s in (-1, 0, 1):
        foot = np.array([s * half, 0.0, -1.95])
        rope(mesh, [g[-1][20 + 20 * s], foot + [0, 0.12, 0]], 0.009); pole(mesh, foot + [0, -0.1, -0.03], foot + [0, 0.22, 0.05], 0.022, 156, 0.05, 6, "handle")
    for s in (-1, 1):
        foot = np.array([s * (half + 0.45), 0, 2.0])
        rope(mesh, [g[0][20 + 20 * s], foot + [0, 0.12, 0]], 0.009); pole(mesh, foot + [0, -0.1, 0.03], foot + [0, 0.22, -0.05], 0.022, 157, 0.05, 6, "handle")
    # the bed of boughs with its blanket, a chest, a coil of rope, two axes against the post
    for i in range(11): pole(mesh, (-1.35 + 0.12 * i, 0.06 + 0.02 * (i % 2), -1.0), (-1.35 + 0.12 * i + rng.normal(0, 0.03), 0.07, 0.62), 0.045, 158 + i, 0.2, 6, "bark")
    g = np.array([[(-1.42 + 1.32 * u, 0.15 + 0.03 * math.sin(7 * u + 5 * v) + 0.05 * math.sin(math.pi * u) - (0.12 if u in (0, 1) else 0), 0.55 - 1.4 * v) for u in np.linspace(0, 1, 13)] for v in np.linspace(0, 1, 13)])
    skin(mesh, "blanket", g, 0.7)
    tube(mesh, "blanket_blue", [(-1.36, 0.24, -0.72), (-0.2, 0.24, -0.72)], [0.12, 0.12], 12, 0.5, 1)
    for x, d in ((-1.36, -1), (-0.2, 1)): disc(mesh, "blanket_blue", (x, 0.24, -0.72), (d, 0, 0), 0.12)
    crate(mesh, (0.95, 0, -0.35), (0.8, 0.42, 0.5), 0.12, rng)
    box(mesh, "plank", (0.95, 0.44, -0.35), (0.84, 0.035, 0.54), np.array([[math.cos(0.12), 0, -math.sin(0.12)], [0, 1, 0], [math.sin(0.12), 0, math.cos(0.12)]]), rng=rng)
    for k in range(5): tube(mesh, "rope", [np.array([0.95 + (0.16 + 0.008 * (k % 2)) * math.cos(a), 0.48 + 0.026 * k, -0.35 + 0.16 * math.sin(a)]) for a in np.linspace(0, 6.2832, 21)], [0.015] * 21, 6, 0.3, 1)
    for x, z in ((1.52, 0.72), (1.38, 0.76)):
        pole(mesh, (x, 0.02, z + 0.12), (x + 0.12, 0.86, z - 0.12), 0.018, 170, 0.06, 7, "handle")
        box(mesh, "steel", (x + 0.17, 0.8, z - 0.1), (0.2, 0.1, 0.04), rng=rng)
    return mesh


def fire():
    """The camp's fire: a ring of stones, ash and burnt ends, a tripod with its pot, two logs to sit on."""
    mesh, ember, rng = Mesh(), Mesh(), np.random.default_rng(181)
    for i in range(11):
        a = 2 * math.pi * i / 11 + rng.normal(0, 0.06)
        rock(mesh, (0.52 * math.cos(a), 0.07, 0.52 * math.sin(a)), (0.13, 0.1, 0.11), rng, ("rock", "stone", "stone_grey")[i % 3], 4, a)
    g = np.array([[(0.46 * k * math.cos(a), 0.06 * (1 - k * k) + 0.012 * math.sin(5 * a + 9 * k), 0.46 * k * math.sin(a)) for a in np.linspace(0, 2 * math.pi, 21)] for k in np.linspace(1, 0.01, 6)])
    skin(mesh, "ash", g, 0.4)
    for i in range(7):
        a = 0.9 * i
        c = np.array([math.cos(a), 0, math.sin(a)])
        pole(mesh, c * 0.4 + UP * 0.06, c * 0.03 + UP * rng.uniform(0.12, 0.2), 0.034, 182 + i, 0.2, 7, "char")
        lump(ember, "ember", (0.13 * math.cos(2.4 * i), 0.065, 0.13 * math.sin(2.4 * i)), 0.035, rng, 2)
    head = np.array([0, 1.5, 0])
    for a in (0.3, 2.4, 4.5): pole(mesh, (0.78 * math.cos(a), -0.05, 0.78 * math.sin(a)), head + [-0.08 * math.cos(a), 0.12, -0.08 * math.sin(a)], 0.026, 190, 0.12, 7, "bark")
    for k in range(4): tube(mesh, "rope", [head + [0.055 * math.cos(a), -0.03 + 0.02 * k, 0.055 * math.sin(a)] for a in np.linspace(0, 6.28, 13)], [0.011] * 13, 5, 0.3, 1)
    tube(mesh, "iron", [(0, 1.46, 0), (0, 0.76, 0)], [0.008] * 2, 5, 0.3, 1)
    lathe(mesh, "iron", (0, 0.4, 0), [(0, 0), (0.1, 0.005), (0.155, 0.07), (0.165, 0.14), (0.14, 0.2), (0.155, 0.215), (0.13, 0.2), (0.13, 0.12), (0.0, 0.1)], 20)
    tube(mesh, "iron", [(0.15 * math.cos(a), 0.6 + 0.16 * math.sin(a), 0) for a in np.linspace(0, math.pi, 11)], [0.008] * 11, 5, 0.3, 1)
    log(mesh, (-0.75, 0.19, -1.25), (0.85, 0.19, -1.32), 0.21, 0.2, 191, 18)
    log(mesh, (-1.42, 0.18, -0.55), (-1.3, 0.18, 0.95), 0.2, 0.19, 192, 18)
    lathe(mesh, "iron", (-1.36, 0.36, 0.3), [(0, 0), (0.04, 0), (0.042, 0.08), (0.037, 0.08), (0.035, 0.01), (0, 0.01)], 12)
    return mesh, ember


def cordwood(seed=201):
    """Split wood stacked between stakes, 2.6 m of it along x."""
    mesh, rng = Mesh(), np.random.default_rng(seed)
    for x in (-1.36, 1.36):
        for z in (-0.22, 0.22): pole(mesh, (x, -0.15, z), (x * 1.02, 1.28, z), 0.04, 202, 0.12, 7, "bark")
    y = 0.08
    for row in range(8):
        x = -1.27 + rng.uniform(0, 0.05)
        while x < 1.24:
            w = rng.uniform(0.12, 0.19)
            slip, r = rng.normal(0, 0.035), w * 0.5
            c, a = np.array([x + r, y + rng.normal(0, 0.008), slip]), rng.uniform(0, 6.28)
            if rng.uniform() < 0.35: log(mesh, c - [0, 0, 0.42], c + [0, 0, 0.42], r * 0.98, r * 0.96, int(rng.integers(10 ** 6)), 9)
            else:   # a split billet: a wedge of the round, bark on its back
                ring = [c + [0, 0, 0]] + [c + np.array([math.cos(a + q) * r * 1.12, math.sin(a + q) * r * 0.95, 0]) for q in np.linspace(-1.15, 1.15, 5)]
                ring[0] = c - np.array([math.cos(a) * r * 0.95, math.sin(a) * r * 0.8, 0])
                ring = np.array(ring); m = len(ring)
                for i in range(m):
                    p, q = ring[i], ring[(i + 1) % m]
                    nrm = np.array([q[1] - p[1], p[0] - q[0], 0.0]); mid = (p + q) / 2
                    if nrm @ (mid - ring.mean(0)) < 0: nrm = -nrm
                    quad4 = [p - [0, 0, 0.42], q - [0, 0, 0.42], q + [0, 0, 0.42], p + [0, 0, 0.42]]
                    o = rng.uniform(0, 1)
                    tri = [0, 1, 2, 0, 2, 3] if np.cross(quad4[1] - quad4[0], quad4[2] - quad4[0]) @ nrm > 0 else [0, 2, 1, 0, 3, 2]
                    mesh.add("bark" if 1 <= i < m - 1 else "pale", quad4, [nrm] * 4, [(0, o), (0, o + 0.12), (0.8, o + 0.12), (0.8, o)], tri)
                for s in (-1, 1):
                    pts = ring + [0, 0, 0.42 * s]
                    t = [k for i in range(1, m - 1) for k in (0, i, i + 1)]
                    if np.cross(pts[1] - pts[0], pts[2] - pts[0])[2] * s < 0: t = [k for i in range(1, m - 1) for k in (0, i + 1, i)]
                    mesh.add("pale", pts, [(0, 0, s)] * m, (ring[:, :2] - c[:2]) / 0.5 + 0.5, t)
            x += w
        y += 0.142
    return mesh


def charcoal():
    """The charcoal burner's mound: billets on end under earth and turf, one side still open, the ladder up to its vent; rakes and sacks."""
    mesh, leaves, rng = Mesh(), Mesh(), np.random.default_rng(211)
    R, H = 1.95, 1.62
    open_at = lambda a: abs((a - math.pi / 2 + math.pi) % (2 * math.pi) - math.pi) < 0.56   # (the side toward +z)
    rows, cols = 19, 73
    a_, k_ = np.linspace(math.pi / 2, math.pi * 2.5, cols), np.linspace(1, 0.06, rows)
    q = np.array([[(R * k * math.cos(a), H * (1 - k ** 2.3) ** 0.8, R * k * math.sin(a)) for a in a_] for k in k_])
    f = q.reshape(-1, 3)
    rough = (0.045 * noise(f, 0.9, 3) + 0.022 * noise(f, 0.25, 4)).reshape(rows, cols)
    rough[:, -1] = rough[:, 0]
    q = q + (q - [0, 0.1, 0]) / np.linalg.norm(q - [0, 0.1, 0], axis=2, keepdims=True) * rough[..., None]
    q[0, :, 1] = -0.1
    mid_a = (a_[:-1] + a_[1:]) / 2
    keep = np.array([[not (open_at(a) and k > 0.42 + 0.05 * math.sin(11 * a)) for a in mid_a] for k in k_[:-1]])
    sheet(mesh, "soil", q[::-1], 0.9, keep[::-1]); sheet(mesh, "char", (q * [0.97, 0.97, 0.97]), 0.9, keep)
    for i in range(64):   # the billets that show in the opening, and those round the foot
        a = math.pi / 2 + rng.uniform(-0.66, 0.66)
        for k0, y0, k1, y1 in ((0.93, 0.0, 0.76, 0.74), (0.74, 0.66, 0.46, 1.22)):
            if rng.uniform() < 0.75: pole(mesh, (R * k0 * math.cos(a), y0, R * k0 * math.sin(a)), (R * k1 * math.cos(a + rng.normal(0, 0.03)), y1 + rng.normal(0, 0.03), R * k1 * math.sin(a)), rng.uniform(0.045, 0.075), int(rng.integers(1000)), 0.15, 7, "bark" if rng.uniform() < 0.7 else "char")
    lathe(mesh, "char", (0, H - 0.06, 0), [(0.2, 0.0), (0.17, 0.1), (0.1, 0.09), (0.08, -0.1), (0.0, -0.1)], 14)
    for i in range(26):   # stones that hold the turf at the foot
        a = 2 * math.pi * i / 26
        if not open_at(a): rock(mesh, (R * 1.03 * math.cos(a), 0.05, R * 1.03 * math.sin(a)), (0.13, 0.09, 0.11), rng, "rock", 3, a)
    # a notched trunk for a ladder
    a = 2.6
    lo, hi = np.array([2.15 * math.cos(a), 0, 2.15 * math.sin(a)]), np.array([0.62 * math.cos(a), 1.6, 0.62 * math.sin(a)])
    side = unit(np.cross(hi - lo, UP))
    for s in (-1, 1): pole(mesh, lo + side * 0.17 * s, hi + side * 0.15 * s, 0.036, 212, 0.08, 7, "beam")
    for t in np.linspace(0.1, 0.92, 6): pole(mesh, lo + (hi - lo) * t - side * 0.21, lo + (hi - lo) * t + side * 0.21, 0.024, 213, 0.05, 6, "beam")
    # sacks of charcoal and what is left on the ground
    for x, z, h in ((2.25, 0.75, 0.62), (2.55, 0.35, 0.58), (2.35, 1.25, 0.5)): lathe(mesh, "sack", (x, 0, z), [(0, 0), (0.19, 0.0), (0.225, 0.05), (0.215, h * 0.35), (0.225, h * 0.6), (0.2, h * 0.84), (0.13, h * 0.95), (0.055, h * 0.98), (0.085, h * 1.1), (0.0, h * 1.06)], 9)
    for i in range(46): lump(mesh, "char", (rng.normal(1.6, 0.6), 0.02, rng.normal(1.75, 0.3)), rng.uniform(0.02, 0.05), rng, 2)
    mossed(mesh, mesh, 214, -0.12, 0.035, 1.1, skip=("bark", "char", "sack", "cut", "beam"))
    return mesh


def bench():
    """A split log on two rounds."""
    mesh, rng = Mesh(), np.random.default_rng(221)
    half = [(0.2 * math.cos(a), 0.2 * math.sin(a)) for a in np.linspace(math.pi, 2 * math.pi, 11)]
    g = np.array([[(x, 0.5 + y, z) for x in np.linspace(-0.95, 0.95, 9)] for z, y in half])
    skin(mesh, "bark", g, 1.0, -UP)
    box(mesh, "plank", (0, 0.495, 0), (1.9, 0.02, 0.395), rng=rng)
    for s in (-1, 1):
        mesh.add("cut", [(0.95 * s, 0.5, 0)] + [(0.95 * s, 0.5 + y, z) for z, y in half], [(s, 0, 0)] * 12, [(0.5, 0.5)] + [(0.5 + z, 0.5 + y) for z, y in half], [k for i in range(10) for k in ((0, 2 + i, 1 + i) if s > 0 else (0, 1 + i, 2 + i))])
        log(mesh, (0.62 * s, -0.05, 0), (0.62 * s, 0.33, 0), 0.17, 0.17, 222 + s, 14)
    return whole(mesh, 224, -0.3, 0.02, 0.5)


# ------------------------------------------------------------------------------------------------ the spring, the flume's mouth, the charger, the steps
def spring():
    """The stream's spring, its back (toward -z) in the bank: an old arch of stone over the dark, a spout, the basin it fills and spills from, all mossed."""
    from quarry import ashlar
    mesh, water, leaves, rng = Mesh(), Mesh(), Mesh(), np.random.default_rng(231)
    # the wall in courses, with the arch left open
    y = 0.0
    for row in range(7):
        h = rng.uniform(0.25, 0.32)
        x = -1.55 + rng.uniform(-0.12, 0.05)
        top = 1.75 - 0.35 * (abs(x) > 1.2)
        while x < 1.55 and y < 1.85:
            w = rng.uniform(0.34, 0.6)
            c = x + w / 2
            in_arch = abs(c) < 0.5 and y < 1.0 or (y >= 0.95 and math.hypot(c, y + h / 2 - 0.95) < 0.52)
            if not in_arch and not (y > 1.45 and abs(c) > 1.15 + 0.2 * rng.uniform()): ashlar(mesh, (c, y + h / 2, -0.32 + rng.normal(0, 0.012)), (w / 2 - 0.006, h / 2 - 0.004, 0.3), rng.normal(0, 0.02), rng, 0.12, 5, rng.normal(0, 0.012), ("block", "block_grey", "block_warm")[rng.integers(3)])
            x += w
        y += h * 0.96
    for i in range(9):   # the voussoirs
        a = math.pi * (i + 0.5) / 9
        one = Mesh()
        ashlar(one, (0, 0, 0), (0.12, 0.098, 0.27), 0.0, rng, 0.1, 4, 0.0, "block_warm")
        c, s = math.cos(a), math.sin(a)
        r = np.array([[c, s, 0], [-s, c, 0], [0, 0, 1]])
        for name, (p, n, uv, idx, _) in one.parts.items(): mesh.add(name, np.concatenate(p) @ r + [0.6 * c, 0.95 + 0.6 * s, -0.22], np.concatenate(n) @ r, np.concatenate(uv), np.concatenate(idx))
    box(mesh, "dark", (0, 0.74, -0.2), (1.15, 1.6, 0.05), rng=rng)
    # the spout: a hollowed half log out of the arch; the water off it
    tube(mesh, "wet", [(0, 0.93, -0.55), (0, 0.9, 0.22)], [0.085, 0.08], 12, 0.6, 3)
    g = np.array([[(x, 0.955 - 0.03 * v, -0.5 + 0.76 * v) for x in (-0.05, 0, 0.05)] for v in np.linspace(1, 0, 5)])
    skin(water, "water", g, 0.6)
    fall = np.array([[(0.052 * u * (1 - 0.25 * t), 0.93 - 0.46 * t * t, 0.24 + 0.17 * t + 0.03 * math.sqrt(1 - u * u)) for u in np.linspace(-1, 1, 7)] for t in np.linspace(1, 0, 9)])
    skin(water, "foam", fall, 0.4, (0, 0, 1), True)
    # the basin: a kerb of long stones round the water, worn where it spills
    for i in range(15):
        a = math.pi * (i / 14)
        low = 0.09 if 6 <= i <= 8 else 0.0
        c = np.array([1.12 * math.cos(a), 0.2 - low, 0.02 + 0.98 * math.sin(a)])
        ashlar(mesh, c, (0.125, 0.23, 0.13), -a + math.pi / 2, rng, 0.2, 5, rng.normal(0, 0.03), ("block", "block_grey", "block_warm")[i % 3])
    g = np.array([[(1.05 * k * math.cos(a), 0.36 + 0.004 * math.sin(9 * a + 14 * k), 0.02 + 0.92 * k * math.sin(a)) for a in np.linspace(0, math.pi, 25)] for k in np.linspace(1, 0.0, 7)])
    skin(water, "water", g, 1.0)
    lip = np.array([[(0.17 * u, 0.365 - 0.4 * max(t - 0.35, 0) ** 1.5 * 1.4, 0.86 + 0.42 * t) for u in np.linspace(-1, 1, 7)] for t in np.linspace(1, 0, 10)])
    skin(water, "foam", lip, 0.4)
    for i in range(16): rock(mesh, (rng.uniform(-1.7, 1.7), 0.03, rng.uniform(1.0, 1.6)), (rng.uniform(0.07, 0.2),) * 3, rng, "rock", 4)
    whole(mesh, 232, 0.0, 0.022, 1.2)
    for x, yy, z, k in ((-1.35, 0.0, 0.5, 0.75), (1.4, 0.0, 0.35, 0.8), (-1.0, 1.62, -0.25, 0.5), (0.75, 1.7, -0.3, 0.55), (1.25, 0.0, 1.1, 0.6), (-1.3, 0, 1.2, 0.55), (0.1, 1.78, -0.35, 0.45)): fern(leaves, (x, yy, z), k, rng)
    return mesh, water, leaves


def flume_mouth():
    """The flume's mouth (the footprint of inc_flume_mouth): a box of heavy boards on a dry-stone footing, full to the brim, its spout toward +z, a ramp of
    two peeled poles where the logs are rolled in, one log afloat."""
    mesh, water, rng = Mesh(), Mesh(), np.random.default_rng(241)
    for y in (0.08, 0.24):
        for x in np.arange(-0.62, 0.63, 0.31):
            for z in (-0.62, 0.38): rock(mesh, (x + rng.normal(0, 0.02), y, z), (0.165, 0.095, 0.14), rng, ("stone", "stone_grey", "rock")[rng.integers(3)], 4)
        for z in (-0.32, -0.02):
            for x in (-0.62, 0.62): rock(mesh, (x, y, z + 0.08), (0.14, 0.095, 0.165), rng, ("stone", "stone_grey", "rock")[rng.integers(3)], 4)
    for k in range(5): box(mesh, "wet", (0, 0.36, -0.54 + 0.22 * k), (1.36, 0.05, 0.21), rng=rng)
    for j, y in enumerate((0.47, 0.65, 0.83)):
        for s in (-1, 1): box(mesh, "beam", (0.66 * s, y, -0.1 + rng.normal(0, 0.008)), (0.055, 0.172, 1.08), rng=rng)
        box(mesh, "beam", (rng.normal(0, 0.008), y, -0.62), (1.38, 0.172, 0.055), rng=rng)
        if j == 0: box(mesh, "wet", (0, y, 0.42), (1.38, 0.172, 0.055), rng=rng)
        else:
            for s in (-1, 1): box(mesh, "beam", (0.52 * s, y, 0.42), (0.34, 0.172, 0.055), rng=rng)
    for x in (-0.72, 0.72):
        for z in (-0.6, 0.4): timber(mesh, (x, -0.1, z), (x, 1.12, z), 0.1, 0.1, rng, (1, 0, 0), "post")
        timber(mesh, (x, 0.95, -0.72), (x, 0.95, 0.52), 0.085, 0.08, rng, (1, 0, 0), "post")
    box(mesh, "wet", (0, 0.545, 0.72), (0.7, 0.04, 0.66), rng=rng)
    for s in (-1, 1): box(mesh, "beam", (0.35 * s, 0.7, 0.72), (0.045, 0.3, 0.66), rng=rng)
    g = np.array([[(x, 0.80 + 0.006 * math.sin(13 * x + 9 * z), z) for x in np.linspace(-0.62, 0.62, 15)] for z in np.linspace(0.42, -0.58, 13)])
    skin(water, "water", g, 1.0)
    g = np.array([[(x, 0.795 - 0.07 * max(t, 0) + 0.008 * math.sin(17 * x + 20 * t), 0.40 + 0.66 * t) for x in np.linspace(-0.32, 0.32, 9)] for t in np.linspace(1, 0, 9)])
    skin(water, "water", g, 1.0)
    log(mesh, (-0.12, 0.83, -0.5), (0.1, 0.83, 0.42), 0.13, 0.12, 242, 16)
    return whole(mesh, 243, -0.02, 0.022, 0.4), water


def flume_run():
    """Two metres of the running flume along z, its foot at y 0 (inc_flume_run: laid end to end down the hill): boards, ribs, the water in it."""
    mesh, water, rng = Mesh(), Mesh(), np.random.default_rng(245)
    for s in (-1, 1): box(mesh, "wet", (0.18 * s, 0.05, 0), (0.35, 0.055, 2.04), rng=rng)
    for s in (-1, 1):
        for j in range(2): box(mesh, "beam", (0.38 * s, 0.14 + 0.165 * j, rng.normal(0, 0.006)), (0.05, 0.16, 2.04), rng=rng)
    for z in (-0.78, 0.78):
        box(mesh, "post", (0, -0.01, z), (1.0, 0.075, 0.09), rng=rng)
        for s in (-1, 1): box(mesh, "post", (0.44 * s, 0.2, z), (0.06, 0.46, 0.08), rng=rng)
    g = np.array([[(x, 0.23 + 0.006 * math.sin(15 * x + 3.08 * k), z) for x in np.linspace(-0.355, 0.355, 9)] for k, z in enumerate(np.linspace(-1.02, 1.02, 17))])
    skin(water, "water", g, 1.0)
    return mesh, water


def trestle():
    """A trestle a metre tall (stretched to the height under the trough): two peeled legs splayed, a cap and a brace."""
    mesh = Mesh()
    for s in (-1, 1): pole(mesh, (0.56 * s, -0.12, 0), (0.36 * s, 1.0, 0), 0.06, 246 + s, 0.1, 9, "bark")
    pole(mesh, (-0.52, 0.95, 0), (0.52, 0.95, 0), 0.05, 248, 0.1, 8, "bark")
    pole(mesh, (-0.5, 0.22, 0.05), (0.42, 0.78, 0.05), 0.032, 249, 0.1, 7, "bark")
    return mesh


def small_charger():
    """The small charger by a trade's work (inc_bot_post's measures: posts at x 1.5, three chargers at -1, 0 and 1, z -0.75)."""
    from station import charger, stand
    mesh, brass, glass, rng = Mesh(), Mesh(), Mesh(), np.random.default_rng(251)
    for x in np.arange(-1.5, 1.6, 0.375):
        for s in (-1, 1): rock(mesh, (x, -0.02, 0.92 * s), (0.2, 0.15, 0.12), rng, ("stone", "stone_grey", "rock")[rng.integers(3)], 4)
    for z in np.arange(-0.56, 0.6, 0.37):
        for s in (-1, 1): rock(mesh, (1.52 * s, -0.02, z), (0.12, 0.15, 0.2), rng, ("stone", "stone_grey", "rock")[rng.integers(3)], 4)
    for i in range(9): box(mesh, "plank", (-1.36 + 0.34 * i, 0.12, 0), (0.325, 0.05, 1.76), rng=rng)
    slope = lambda z: 2.62 - 0.30 * (z + 0.95)
    for s in (-1, 1):
        pole(mesh, (1.5 * s, 0, -0.85), (1.5 * s, slope(-0.85) - 0.1, -0.85), 0.075, 252 + s, 0.1, 10, "bark")
        pole(mesh, (1.52 * s, slope(-1.1) - 0.06, -1.1), (1.52 * s, slope(1.05) - 0.06, 1.05), 0.055, 254 + s, 0.1, 9, "bark")
        pole(mesh, (1.5 * s, 1.35, -0.82), (1.51 * s, slope(0.35) - 0.12, 0.35), 0.045, 256 + s, 0.1, 8, "bark")
    for z in (-0.95, 0.0, 0.95): pole(mesh, (-1.72, slope(z), z), (1.72, slope(z) + 0.01, z), 0.05, 258, 0.1, 9, "bark")
    across, up = np.array([1.0, 0, 0]), unit(np.array([0, 1.0, 0.30]))
    for i in range(16):
        x = -1.72 + 0.23 * i
        for k in range(6):
            z0, z1 = 1.18 - 0.4 * k, 1.18 - 0.4 * k - 0.46
            barrel(mesh, (x + rng.normal(0, 0.006), slope(z0) + 0.075 + 0.02 * rng.uniform(), z0), (x, slope(z1) + 0.06, max(z1, -1.2)), across, up, 0.108, 0.092, rng, 5)
            if i < 15: barrel(mesh, (x + 0.115, slope(z1) + 0.115, max(z1, -1.2)), (x + 0.115, slope(z0) + 0.125, z0), -across, -up, 0.092, 0.108, rng, 4)
    for x in (-1, 0, 1): charger(mesh, brass, glass, x, -0.75, 0.14, rng); stand(mesh, x, 0.08, 0.36, rng, 0.14)
    return mesh, brass, glass


def pass_step():
    """A step of the way up to the forest: a log across it pegged by stakes, earth and a tread behind, a post of the handrail."""
    mesh, rng = Mesh(), np.random.default_rng(261)
    log(mesh, (-0.78, 0.13, 0.1), (0.78, 0.13, 0.1), 0.145, 0.135, 262, 18)
    for k in range(2): box(mesh, "plank", (0, 0.2, -0.1 - 0.17 * k), (1.36, 0.05, 0.16), rng=rng)
    box(mesh, "soil", (0, 0.07, -0.18), (1.36, 0.22, 0.4), rng=rng)
    for x in (-0.6, 0.6): pole(mesh, (x, -0.1, 0.29), (x, 0.36, 0.27), 0.035, 263, 0.1, 7, "bark")
    pole(mesh, (-0.7, -0.1, 0), (-0.69, 0.98, 0), 0.05, 264, 0.1, 8, "bark")
    pole(mesh, (-0.69, 0.92, -0.47), (-0.69, 0.94, 0.47), 0.035, 265, 0.1, 8, "handle")
    return whole(mesh, 266, -0.1, 0.02, 0.4)


def build(out, tex):
    from house import TILES

    def maps(name, color=(1, 1, 1)): return {**{k: f"{tex}/{name}_{k}.jpg" for k in ("albedo", "normal", "arm")}, "color": list(color)}

    def card(name): return {"albedo": f"{tex}/card_{name}.png", "cutout": True}
    mats = {"beam": maps("wood", (0.92, 0.84, 0.74)), "plank": maps("wood", (0.8, 0.68, 0.56)), "post": maps("wood", (0.72, 0.5, 0.34)), "handle": maps("wood", (1.05, 0.82, 0.58)), "wet": maps("wood", (0.46, 0.38, 0.31)),
        "wood": maps("wood"), "pale": maps("wood", (1.15, 1.02, 0.82)), "torn": maps("wood", (1.0, 0.72, 0.46)), "cut": maps("wood", (1.2, 1.0, 0.8)), "bark": maps("plates"), "end": {"albedo": f"{tex}/log_end_albedo.jpg"},
        "rope": maps("wood", (1.0, 0.86, 0.62)), "iron": maps("earth", (0.34, 0.33, 0.34)), "steel": {"color": [0.2, 0.185, 0.165], "roughness": 0.45}, "soil": maps("earth", (0.62, 0.47, 0.36)), "sack": maps("earth", (0.62, 0.68, 0.72)),
        "canvas": maps("earth", (1.05, 1.22, 1.4)), "blanket": maps("earth", (0.95, 0.32, 0.22)), "blanket_blue": maps("earth", (0.42, 0.55, 0.78)), "dust": maps("earth", (1.7, 1.25, 0.75)), "ash": maps("earth", (0.85, 0.85, 0.88)),
        "char": maps("plates", (0.12, 0.11, 0.11)), "dark": {"color": [0.012, 0.010, 0.008]}, "black": {"color": [0.02, 0.016, 0.012]}, "moss": maps("moss", (1.35, 1.25, 1.0)), "rock": maps("cliff", (0.5, 0.53, 0.56)),
        "stone": maps("stone"), "block": maps("sawn", (0.62, 0.6, 0.54)), "block_grey": maps("sawn", (0.5, 0.5, 0.47)), "block_warm": maps("sawn", (0.68, 0.61, 0.5)), "stone_grey": maps("stone", (0.74, 0.74, 0.74)), "stone_warm": maps("stone", (0.92, 0.8, 0.64)), "fungus": {"color": [0.42, 0.24, 0.11], "roughness": 0.85}, "fungus_pale": {"color": [0.72, 0.62, 0.46], "roughness": 0.9},
        "stem": {"color": [0.66, 0.52, 0.34], "roughness": 0.9}, "gills": {"color": [0.72, 0.42, 0.18], "roughness": 0.95}, "milkcap": {"color": [0.68, 0.24, 0.05], "roughness": 0.7}, "bolete": {"color": [0.24, 0.11, 0.045], "roughness": 0.55},
        "water": {"color": [0.022, 0.042, 0.034], "roughness": 0.16}, "foam": {"color": [0.2, 0.25, 0.25], "roughness": 0.3}, "cord": maps("earth", (0.42, 0.2, 0.17)), "brick": maps("clay", (0.78, 0.86, 0.84)), "earth": maps("earth", (0.95, 0.8, 0.64)),
        "dial": {"color": [0.5, 0.43, 0.31], "roughness": 0.6}, **{k: maps("clay", v) for k, v in TILES.items()}}
    oak = {**mats, "bark": maps("bark", (0.8, 0.8, 0.78))}
    plain = {"glass": {"color": [0.8, 0.3, 0.06], "roughness": 0.4, "emissive": [1.0, 0.27, 0.035]}, "ember": {"color": [0.5, 0.08, 0.01], "emissive": [2.2, 0.42, 0.04]},
        "brass": {**maps("brass", (1.0, 0.48, 0.16)), "metallic": 1}, "copper": {**maps("brass", (0.84, 0.32, 0.14)), "metallic": 1}}
    count = {}

    def save(name, mesh, materials=mats, leaf=None):
        if not mesh.parts: return
        mesh.save(out / f"{name}.gltf", {**materials, "leaves": card(leaf)} if leaf else materials)
        count[name] = mesh.triangles()
    for i in range(2):
        for name, (mesh, leaves), leaf in ((f"fallen_{i}", fallen(i, 81 + i), "fern"), (f"holm_oak_{i}", holm_oak((7.6, 6.2)[i], 86 + i), "oak")):
            save(name, mesh, oak if "oak" in name else mats); save(name + "_leaves", leaves, mats, leaf)
        save(f"moss_rock_{i}", mossy_rocks(76 + i, (0.95, 0.6)[i]))
        save(f"mushrooms_{i}", mushrooms(i, 94 + i))
        save(f"windfall_{i}", windfall(97 + i))
    mesh, leaves = snag()
    save("snag", mesh); save("snag_leaves", leaves, mats, "fern")
    save("wood_fern", heather(), mats, "fern")
    for name, made in (("great_saw", great_saw()), ("timber_cart", timber_cart()), ("log_deck", log_deck()), ("log_shelter", shelter()), ("cordwood", cordwood()), ("charcoal", charcoal()), ("log_bench", bench()), ("pass_step", pass_step())): save(name, made)
    mesh, ember = fire()
    save("camp_fire", mesh); save("camp_fire_ember", ember, plain)
    mesh, water, leaves = spring()
    save("spring", mesh); save("spring_water", water); save("spring_leaves", leaves, mats, "fern")
    mesh, water = flume_mouth()
    save("flume_mouth", mesh); save("flume_mouth_water", water)
    mesh, water = flume_run()
    save("flume_run", mesh); save("flume_run_water", water); save("trestle", trestle())
    mesh, brass, glass = small_charger()
    save("bot_post", mesh); save("bot_post_glass", glass, plain)
    for part in brass.parts:   # (a metal's picture is one with its shine: a file each)
        one = Mesh()
        one.parts = {part: brass.parts[part]}
        save(f"bot_post_{part}", one, plain)
    return count
