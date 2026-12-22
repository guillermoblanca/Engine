"""The game's own models with texture coordinates in metres, and the pieces of the cove that are made here: dry-stone walls, the pergola."""
import math
import numpy as np
from gltfio import Mesh, read_glb


def base_of(name):
    """inc_wood.092 -> (inc_wood, 0.92): incmodel.py names a material by its shade."""
    head, _, tail = name.rpartition(".")
    return (head, int(tail) / 100.0) if head and tail.isdigit() else (name, 1.0)


def pieces(p, idx):
    """The connected pieces (welded by position) of a primitive: an array with each triangle's piece."""
    _, weld = np.unique(np.round(p, 4), axis=0, return_inverse=True)
    tri = weld.reshape(-1)[idx.reshape(-1, 3)]
    label = np.arange(weld.max() + 1)
    while True:
        low = label[tri].min(1)
        new = label.copy()
        for k in range(3): np.minimum.at(new, tri[:, k], low)
        new = new[new]
        if (new == label).all(): return label[tri[:, 0]]
        label = new


# the materials that take their maps from the look (visuals_real.json): the file keeps only their shade; the others keep their colour
MAPPED = {"inc_wood", "inc_pine_bark", "inc_limestone", "inc_stone_grey", "inc_lime", "inc_terracotta", "inc_clay", "inc_tilled", "inc_earth"}


def with_uvs(path, out, rng):
    """A .glb of the game again, each piece mapped as a box with u across and v along its longest side (the grain of a board), its own offset."""
    mesh = Mesh()
    shades = {}
    for name, color, p, n, idx in read_glb(path):
        base, shade = base_of(name)
        if base == "inc_lime": shade = 0.85 + 0.15 * shade   # (whitewash: the patches of bare stone hardly show)
        shades[name] = {"color": [shade] * 3 if base in MAPPED else color}
        tri = idx.reshape(-1, 3)
        label = pieces(p, idx)
        for piece in np.unique(label):
            t = tri[label == piece]
            q = p[t.reshape(-1)]
            centred = q - q.mean(0)
            _, _, axes = np.linalg.svd(centred[:: max(1, len(centred) // 400)], full_matrices=False)
            size = np.ptp(centred @ axes.T, axis=0)
            long_piece = size[0] > 1.8 * max(size[1], 1e-4) and base in ("inc_wood", "inc_pine_bark")
            if not long_piece: axes = np.eye(3)[[1, 0, 2]]   # (v up, u level)
            face = np.repeat(np.cross(q[1::3] - q[0::3], q[2::3] - q[0::3]), 3, axis=0)
            local, flat = q @ axes.T, np.abs(face @ axes.T)
            side = np.where(flat[:, 1] >= flat[:, 2], 2, 1)
            end = (flat[:, 0] > flat[:, 1]) & (flat[:, 0] > flat[:, 2])
            u = np.where(end, local[:, 1], local[np.arange(len(q)), side])
            v = np.where(end, local[:, 2], local[:, 0])
            uv = np.stack([u, -v], 1) + rng.uniform(0, 1, 2)
            mesh.add(name, q, n[t.reshape(-1)], uv, np.arange(len(q)))
    # (no textures in the file: the visuals material of the same name brings them, VisualMaterial::Maps)
    mesh.save(out / (path.stem + ".gltf"), shades)
    return mesh.triangles()


def cube_sphere(k):
    """A cube of k x k squares a side pushed toward a sphere: (points on the unit cube, triangles)."""
    pts, idx = [], []
    for axis in range(3):
        for sign in (-1, 1):
            start = len(pts)
            for i in range(k + 1):
                for j in range(k + 1):
                    q = np.zeros(3)
                    q[axis] = sign
                    q[(axis + 1) % 3] = -1 + 2 * i / k
                    q[(axis + 2) % 3] = (-1 + 2 * j / k) * sign
                    pts.append(q)
            for i in range(k):
                for j in range(k):
                    a = start + i * (k + 1) + j
                    idx += [a, a + k + 1, a + 1, a + 1, a + k + 1, a + k + 2]
    return np.array(pts), np.array(idx)


def stone(mesh, centre, half, rng, turn=0.0, k=3):
    """One rough stone: a box with its corners worn and its faces dented."""
    q, idx = cube_sphere(k)
    round_ = q / np.maximum(np.linalg.norm(q, axis=1, keepdims=True), 1e-6)
    edge = rng.uniform(0.16, 0.42)   # (how worn: some sharp blocks, some rounded)
    shape = q * (1 - edge) + round_ * edge * 1.15
    waves = rng.normal(0, 1.6, (4, 3))
    phase = rng.uniform(0, 6.28, 4)
    bump = sum(np.sin(shape @ w + f) for w, f in zip(waves, phase)) * 0.075
    shape = shape * (1 + bump[:, None])
    shape = shape * (1 + rng.normal(0, 0.10, 3) * q[:, [1, 2, 0]])   # (its faces out of square)
    a = turn + rng.normal(0, 0.13)
    c, s, tilt = math.cos(a), math.sin(a), rng.normal(0, 0.1)
    r = np.array([[c, 0, s], [0, 1, 0], [-s, 0, c]]) @ np.array([[1, -tilt, 0], [tilt, 1, 0], [0, 0, 1]])
    p = shape * half
    n = np.zeros_like(p)
    tri = idx.reshape(-1, 3)
    f = np.cross(p[tri[:, 1]] - p[tri[:, 0]], p[tri[:, 2]] - p[tri[:, 0]])
    for m in range(3): np.add.at(n, tri[:, m], f)
    n = n / np.maximum(np.linalg.norm(n, axis=1, keepdims=True), 1e-12) * 0.55 + round_ * 0.45
    offset = rng.uniform(0, 1, 2)
    major = np.abs(q).argmax(1)
    uv = np.stack([p[np.arange(len(p)), np.where(major == 0, 2, 0)], p[np.arange(len(p)), np.where(major == 1, 2, 1)]], 1) * 1.1 + offset
    mesh.add(("stone", "stone_grey", "stone_warm")[rng.integers(3)], p @ r.T + centre, n @ r.T, uv, idx)


def dry_wall(length, height, seed):
    """A dry-stone wall along x: courses of stones of uneven width on both faces, capped by flat ones."""
    rng, mesh = np.random.default_rng(seed), Mesh()
    y = -0.18
    while y < height:
        h = rng.uniform(0.09, 0.2)
        cap = y + h >= height
        for face in ((0.0,) if cap else (-1.0, 1.0)):
            x = -length / 2 + rng.uniform(-0.15, 0.05)
            while x < length / 2:
                w = rng.uniform(0.12, 0.3) * (1.8 if rng.uniform() < 0.25 else 1.0)
                rise = h * rng.uniform(0.78, 1.3)
                stone(mesh, np.array([x + w / 2, y + rise / 2, face * 0.13 + rng.normal(0, 0.028)]), np.array([w / 2 * 1.02, rise / 2 * 1.08, (0.27 if cap else 0.17)]), rng)
                x += w
        y += h * 0.94
    return mesh


def beam(mesh, a, b, r, seed):
    from plants import tube
    a, b = np.array(a, float), np.array(b, float)
    rng = np.random.default_rng(seed)
    pts = [a + (b - a) * t + (rng.normal(0, r * 0.25, 3) if 0 < t < 1 else 0) for t in np.linspace(0, 1, 5)]
    tube(mesh, "bark", pts, [r, r * 0.96, r * 0.93, r * 0.9, r * 0.86], 8, 0.7, seed)


def pergola(width=5.0, depth=2.6, height=2.35):
    """Round posts, two beams and a roof of poles, with vine leaves over it (a second mesh)."""
    from plants import quad, unit
    wood, vine, rng = Mesh(), Mesh(), np.random.default_rng(71)
    for i in range(3):
        for z in (-depth / 2, depth / 2): beam(wood, (width * (i - 1) / 2, -0.3, z), (width * (i - 1) / 2, height, z), 0.075, 10 * i + int(z > 0))
    for z in (-depth / 2, depth / 2): beam(wood, (-width / 2 - 0.3, height, z), (width / 2 + 0.3, height, z), 0.07, 50 + int(z > 0))
    for i in range(11): beam(wood, (width * (i / 10 - 0.5), height + 0.1, -depth / 2 - 0.3), (width * (i / 10 - 0.5), height + 0.1, depth / 2 + 0.3), 0.035, 60 + i)
    for _ in range(95):
        at = np.array([rng.uniform(-0.52, 0.52) * width, height + rng.uniform(0.05, 0.28), rng.uniform(-0.55, 0.5) * depth])
        hang = rng.uniform() < 0.35
        up = unit(np.array([rng.normal(0, 0.5), -1.2 if hang else 0.35, rng.normal(0, 0.6)]))
        s = rng.uniform(0.55, 0.85)
        quad(vine, "leaves", at, up, unit(np.cross(up, rng.normal(0, 1, 3))), s, s, lambda q: unit(np.array([rng.normal(0, 0.25), 1.0, rng.normal(0, 0.25)])))
    return wood, vine


def build(models_in, out, tex):
    rng = np.random.default_rng(5)
    count = {}
    for path in sorted(models_in.glob("*.glb")): count[path.stem] = with_uvs(path, out, rng)
    maps = {k: f"{tex}/stone_{k}.jpg" for k in ("albedo", "normal", "arm")}
    stones = {"stone": maps, "stone_grey": {**maps, "color": [0.66, 0.68, 0.70]}, "stone_warm": {**maps, "color": [0.86, 0.74, 0.58]}}
    for i, (length, height) in enumerate(((3.0, 0.8), (3.0, 1.0), (1.6, 0.7))):
        wall = dry_wall(length, height, 81 + i)
        wall.save(out / f"drywall_{i}.gltf", stones)
        count[f"drywall_{i}"] = wall.triangles()
    wood, vine = pergola()
    wood.save(out / "pergola_wood.gltf", {"bark": {k: f"{tex}/bark_{k}.jpg" for k in ("albedo", "normal", "arm")}})
    vine.save(out / "pergola_leaves.gltf", {"leaves": {"albedo": f"{tex}/card_crop.png", "cutout": True}})
    return count
