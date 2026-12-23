"""The game's own models with texture coordinates in metres, and the pieces of the cove that are made here: dry-stone walls."""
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
MAPPED = {"inc_wood", "inc_pine_bark", "inc_limestone", "inc_stone_grey", "inc_lime", "inc_terracotta", "inc_clay", "inc_tilled", "inc_earth", "inc_shutter", "inc_deck", "inc_hull", "inc_post"}
WOODS = {"inc_wood": "inc_deck", "inc_shutter": "inc_hull", "inc_pine_bark": "inc_post"}
TRUNKS = {"inc_log", "inc_log_stack", "inc_pine", "inc_olive", "inc_cypress", "inc_chute_run"}
SUNNED = {"inc_dock_long", "inc_boat"}   # models whose boards are pale and oiled: a wood of their own


def whitewashed(model, base, shade, q):
    """The stone house of the look is limewashed all over: the blocks of its walls and corners take the lime, its plinth and its doorway stay stone."""
    if model != "inc_house_walls_stone" or base != "inc_limestone": return ""
    x, y, z = q.mean(0)
    if y < 0.5 or (z > 2.6 and -1.9 < x < 0.9): return ""
    return f"inc_lime.{round(shade * 100):03d}"


def with_uvs(path, out, rng):
    """A .glb of the game again, each piece mapped as a box with u across and v along its longest side (the grain of a board), its own offset."""
    mesh = Mesh()
    shades = {}
    for name, color, p, n, idx in read_glb(path):
        base, shade = base_of(name)
        if path.stem in SUNNED and base in WOODS:
            base = WOODS[base]
            name = f"{base}.{round(shade * 100):03d}"
        if base == "inc_pine_bark" and path.stem not in TRUNKS:   # (squared posts and beams: a darker wood, not bark)
            base, shade = "inc_wood", shade * 0.78
            name = f"{base}.{round(shade * 100):03d}"
        if base == "inc_lime": shade = 0.85 + 0.15 * shade   # (whitewash: the patches of bare stone hardly show)
        shades[name] = {"color": [shade] * 3 if base in MAPPED else color}
        tri = idx.reshape(-1, 3)
        label = pieces(p, idx)
        for piece in np.unique(label):
            t = tri[label == piece]
            q = p[t.reshape(-1)]
            kept = whitewashed(path.stem, base, shade, q)   # (the name this piece is kept under)
            if kept: shades[kept] = {"color": [0.97] * 3}
            centred = q - q.mean(0)
            _, _, axes = np.linalg.svd(centred[:: max(1, len(centred) // 400)], full_matrices=False)
            size = np.ptp(centred @ axes.T, axis=0)
            long_piece = size[0] > 1.8 * max(size[1], 1e-4) and base in ("inc_wood", "inc_deck", "inc_hull", "inc_post", "inc_pine_bark")
            if not long_piece: axes = np.eye(3)[[1, 0, 2]]   # (v up, u level)
            face = np.repeat(np.cross(q[1::3] - q[0::3], q[2::3] - q[0::3]), 3, axis=0)
            local, flat = q @ axes.T, np.abs(face @ axes.T)
            side = np.where(flat[:, 1] >= flat[:, 2], 2, 1)
            end = (flat[:, 0] > flat[:, 1]) & (flat[:, 0] > flat[:, 2])
            u = np.where(end, local[:, 1], local[np.arange(len(q)), side])
            v = np.where(end, local[:, 2], local[:, 0])
            uv = np.stack([u, -v], 1) + rng.uniform(0, 1, 2)
            if long_piece and base != "inc_pine_bark": uv = uv[:, ::-1]   # (the board's grain runs along u, a trunk's along v)
            mesh.add(kept or name, q, n[t.reshape(-1)], uv, np.arange(len(q)))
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


def stone(mesh, centre, half, rng, turn=0.0, k=3, tile=0.9):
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
    major = np.repeat(np.arange(3), 2 * (k + 1) ** 2)   # (the face each point is of, as cube_sphere lays them: its edges are not its neighbour's)
    uv = np.stack([p[np.arange(len(p)), np.where(major == 0, 2, 0)], p[np.arange(len(p)), np.where(major == 1, 2, 1)]], 1) / tile + offset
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


def pebbles(seed, reach=0.75, count=26):
    """A patch of the sea's bed: worn stones of a hand to a head, half sunk, the big ones toward its middle."""
    rng, mesh = np.random.default_rng(seed), Mesh()
    for i in range(count):
        size = rng.uniform(0.1, 0.17) if i < 3 else rng.uniform(0.035, 0.09)
        far, turn = reach * (rng.uniform(0.0, 0.5) if i < 3 else math.sqrt(rng.uniform())), rng.uniform(0, 2 * math.pi)
        k = 4 if i < 3 else 2
        q, idx = cube_sphere(k)
        round_ = q / np.linalg.norm(q, axis=1, keepdims=True)
        shape = round_ * (1 + sum(np.sin(round_ @ rng.normal(0, 1.7, 3) + rng.uniform(0, 6.28)) for _ in range(4)) * 0.13)[:, None]
        shape = shape * (1 - 0.35 * rng.uniform()) + np.clip(q, -0.72, 0.72) * 0.35   # (a few flat sides)
        half = size * np.array([rng.uniform(0.9, 1.35), rng.uniform(0.5, 0.8), rng.uniform(0.75, 1.0)])
        c, s = math.cos(turn), math.sin(turn)
        r = np.array([[c, 0, s], [0, 1, 0], [-s, 0, c]])
        major, at = np.repeat(np.arange(3), 2 * (k + 1) ** 2), np.arange(len(q))   # (the face each point is of: no stretched sides)
        n = round_ / half
        n /= np.linalg.norm(n, axis=1, keepdims=True)
        p = shape * half
        mesh.add(("pebble", "pebble_dark", "pebble_moss", "pebble_pale")[rng.choice(4, p=(0.4, 0.27, 0.13, 0.2))], p @ r.T + np.array([far * s, half[1] * 0.35, far * c]), n @ r.T,
            np.stack([p[at, np.where(major == 0, 2, 0)], p[at, np.where(major == 1, 2, 1)]], 1) / 0.45 + rng.uniform(0, 1, 2), idx)
    return mesh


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
    beds = {"pebble": {**maps, "color": [0.84, 0.70, 0.50]}, "pebble_dark": {**maps, "color": [0.44, 0.36, 0.27]}, "pebble_moss": {**maps, "color": [0.50, 0.42, 0.20]},
        "pebble_pale": {**maps, "color": [1.0, 0.94, 0.82]}}
    for i in range(3):
        bed = pebbles(41 + i)
        bed.save(out / f"pebbles_{i}.gltf", beds)
        count[f"pebbles_{i}"] = bed.triangles()
    return count
