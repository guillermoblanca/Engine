"""The ruined village and the hidden story's things: roofless houses of rubble and old plaster under their ivy, the dry fountain and its square, the
forge, the wall with the mural, the old automatons that sat down, the tally stones, the crows and the lighthouse that is out. Metres, y up, the
front toward +z."""
import math
import numpy as np
from pathlib import Path
from bosque import fine_tube, mossed, rock, skin, whole
from gltfio import Mesh
from house import TILES, UP, barrel, box, lathe, pole
from mine import lantern, noise, timber
from plants import Card, mix, quad, tube, twig, unit
from props import stone
from quarry import ashlar

PICTURES = Path(__file__).parent / "murals"
FLOOR = 0.42   # a seat


# ---------------------------------------------------------------------------------------------- pictures
def wisteria_card(path):
    """Racemes that hang: pale lilac at the shoulder, violet at the tip, and a few leaves over them."""
    c = Card(61)
    for k in range(7):
        x, y = 0.12 + 0.127 * k + c.r.normal(0, 0.015), 0.97 - c.r.uniform(0, 0.12)
        long = c.r.uniform(0.5, 0.8)
        pts, _ = twig(c, (x, y), -math.pi / 2, long, 9, 0.03)
        c.stem(pts, 0.004, 0.002, (84, 88, 50))
        for i in range(120):
            t = i / 120
            j = min(int(t * 9), 8)
            p = pts[j] + (pts[j + 1] - pts[j]) * (t * 9 - j)
            wide = 0.062 * (1 - t) ** 0.7 + 0.008
            at = p + np.array([c.r.uniform(-wide, wide), c.r.normal(0, 0.008)])
            c.leaf(at, -math.pi / 2 + c.r.normal(0, 0.9), 0.034, 0.025, mix((206, 184, 226), (106, 74, 158), np.clip(t + c.r.normal(0, 0.22), 0, 1)))
    for _ in range(46):
        p = np.array([c.r.uniform(0.04, 0.96), c.r.uniform(0.86, 0.98)])
        c.leaf(p, -math.pi / 2 + c.r.normal(0, 0.9), 0.1, 0.034, mix((48, 64, 26), (122, 140, 62), c.r.uniform()))
    c.save(path)


def smooth(side, cells, rng):
    from PIL import Image
    return np.asarray(Image.fromarray(rng.uniform(0, 1, (cells, cells)).astype(np.float32)).resize((side, side), Image.BICUBIC))


def murals(out, side=1024):
    """The four paintings (the director's, murals/): their own plaster toned to the walls', and an edge eaten by the damp instead of a square."""
    from PIL import Image
    wall = np.asarray(Image.open(out / "plaster_albedo.jpg").convert("RGB"), float).mean((0, 1))
    for i, path in enumerate(sorted(PICTURES.glob("mural_*.jpg"))):
        a = np.asarray(Image.open(path).convert("RGB").resize((side, side), Image.LANCZOS), float)
        rng = np.random.default_rng(70 + i)
        border = np.concatenate([a[:60].reshape(-1, 3), a[-60:].reshape(-1, 3), a[:, :60].reshape(-1, 3), a[:, -60:].reshape(-1, 3)]).mean(0)
        a = a * (wall / border) ** 0.8
        y, x = np.mgrid[0:side, 0:side] / side * 2 - 1
        inside = 0.93 - np.maximum(np.abs(x), np.abs(y)) - 0.10 * np.clip(np.abs(x * y) - 0.45, 0, 1) * 4
        ragged = 0.11 * (smooth(side, 9, rng) - 0.4) + 0.08 * (smooth(side, 34, rng) - 0.5) + 0.05 * (smooth(side, 130, rng) - 0.5)
        lost = smooth(side, 7, rng) * 0.6 + smooth(side, 40, rng) * 0.4   # (a few flakes gone from it)
        alpha = np.clip((inside + ragged) / 0.012 + 0.5, 0, 1) * np.clip((0.86 - lost) / 0.01, 0, 1)
        Image.fromarray(np.dstack([np.clip(a, 0, 255), alpha * 255]).astype(np.uint8), "RGBA").save(out / f"mural_{i}.png", optimize=True)


def tallies(out):
    """Marks of five by hand: two walls of them (the upper and the lower half of the picture) in the mural's own red earth; and one new, dark, alone."""
    from PIL import Image, ImageDraw
    for name, seed, w, h, tone in (("tally", 81, 1024, 1024, (96, 38, 22)), ("tally_new", 82, 256, 256, (58, 22, 14))):
        r, im = np.random.default_rng(seed), Image.new("L", (w, h), 0)
        d = ImageDraw.Draw(im)

        def stroke(a, b, wide):
            a, b = np.asarray(a, float), np.asarray(b, float)
            side = np.array([-(b - a)[1], (b - a)[0]]) / np.linalg.norm(b - a)
            for i in range(60):
                t = i / 59
                p = a + (b - a) * t + side * (3.0 * math.sin(3 * t + a[0]) + r.normal(0, 0.8))
                q = wide * (0.75 + 0.35 * math.sin(math.pi * t)) * r.uniform(0.8, 1.1)
                d.ellipse([p[0] - q, p[1] - q, p[0] + q, p[1] + q], fill=255)

        def five(x, y, s, count=5):
            for k in range(min(count, 4)): stroke((x + k * 0.23 * s + r.normal(0, 0.02 * s), y + r.normal(0, 0.05 * s)), (x + k * 0.23 * s + r.normal(0, 0.05 * s), y + s + r.normal(0, 0.07 * s)), 0.032 * s)
            if count == 5: stroke((x - 0.16 * s, y + 0.74 * s + r.normal(0, 0.05 * s)), (x + 0.86 * s, y + 0.24 * s + r.normal(0, 0.05 * s)), 0.034 * s)
        if name == "tally":
            for half in range(2):
                for row in range(3):
                    x = 70 + r.uniform(0, 30)
                    while x < 860:
                        five(x, half * 512 + 42 + 150 * row + r.normal(0, 8), 112 * r.uniform(0.9, 1.1), 5 if x < 660 or row < 2 else int(r.integers(2, 5)))
                        x += r.uniform(140, 175)
        else: stroke((120, 34), (132, 222), 11)
        a = np.asarray(im, float) / 255
        worn = np.asarray(Image.fromarray(r.uniform(0, 1, (h // 5, w // 5)).astype(np.float32)).resize((w, h), Image.BICUBIC))
        a = a * (worn < (0.74 if name == "tally" else 0.93))
        rgb = np.array(tone) * (0.75 + 0.5 * worn[..., None])
        Image.fromarray(np.dstack([np.clip(rgb, 0, 255), a * 255]).astype(np.uint8), "RGBA").save(out / f"{name}.png", optimize=True)


def weathered(out, side=1024, name="oldwall", damp=1.0, seed=91):
    """Limewash that nobody has renewed: the plaster's own picture with its broad stains, the runs under the rain, grey damp and a little green."""
    from PIL import Image
    from textures import waves
    a = np.asarray(Image.open(out / "plaster_albedo.jpg").convert("RGB").resize((side, side)), float) / 255
    r = np.random.default_rng(seed)
    broad, blot, fine = waves(r, 3, 3, side), waves(r, 9, 8, side), waves(r, 60, 50, side)
    runs = np.clip((waves(r, 3, 34, side) - 0.5) / 0.35, 0, 1) * np.clip((waves(r, 4, 3, side) - 0.3) / 0.4, 0, 1)
    dirt = np.clip(0.75 * broad + 0.5 * blot + 0.25 * fine - 0.42, 0, 1)[..., None]
    a = a * (1 - 0.5 * dirt * np.array([0.72, 0.9, 1.0])) * (1 - 0.34 * runs[..., None] * np.array([0.85, 0.95, 1.0]))
    green = np.clip((waves(r, 6, 5, side) + 0.3 * fine - 0.78) / 0.2, 0, 1)[..., None]
    a = a * (1 - damp * green * np.array([0.5, 0.36, 0.62]))
    Image.fromarray((np.clip(a, 0, 1) * 255).astype(np.uint8)).save(out / f"{name}_albedo.jpg", quality=92)


def cards(out):
    weathered(out)
    weathered(out, name="seawall", damp=0.0, seed=92)   # the lighthouse's: salt and sun, nothing green
    wisteria_card(out / "card_wisteria.png")
    murals(out)
    tallies(out)


# ------------------------------------------------------------------------------------------------ the walls
def broken(base, *peaks, seed=0):
    def height(t): return base + sum(h * max(0.0, 1 - abs(t - at) / reach) ** 0.8 for at, reach, h in peaks) + 0.10 * math.sin(23 * t + base + seed) + 0.07 * math.sin(51 * t + seed)
    return height


def wall(mesh, leaves, a, b, height, seed, thick=0.52, holes=(), plaster=0.35, ivy=0.4, clean=None, faces=(-1, 1)):
    """A wall of rubble from a to b (x, z) under old plaster that has come off in patches; its top broken by `height`(0..1). `holes`: doors and
    windows (from, to along it, sill, head, metres). `clean` (from, to, low, high): plaster that held, flat, on the face +1. Face +1 looks to the
    left of a -> b as seen from above with z down... that is, along (-dz, dx)."""
    rng = np.random.default_rng(seed)
    a, b = np.asarray(a, float), np.asarray(b, float)
    length, yaw = float(np.linalg.norm(b - a)), math.atan2(-(b - a)[1], (b - a)[0])
    along, across = (b - a) / length, np.array([-(b - a)[1], (b - a)[0]]) / float(np.linalg.norm(b - a))

    def at(s, y, off): return np.array([a[0] + along[0] * s + across[0] * off, y, a[1] + along[1] * s + across[1] * off])

    def hole(s, y): return any(f < s < t and lo < y < hi for f, t, lo, hi in holes)
    top, y = max(height(t) for t in np.linspace(0, 1, 60)), -0.2
    while y < top:
        h = rng.uniform(0.16, 0.26)
        for face in (-1, 1):
            s = rng.uniform(-0.1, 0.0)
            while s < length:
                w = min(rng.uniform(0.24, 0.54), max(length - s + 0.03, 0.12))
                m = min(max((s + w / 2) / length, 0), 1)
                if y + h * 0.6 < height(m) and not hole(s + w / 2, y + h / 2):
                    stone(mesh, at(s + w / 2, y + h / 2, face * thick * 0.25), np.array([w / 2 * 1.03, h / 2 * 1.07, thick * 0.27]), rng, yaw, 2)
                s += w
        y += h * 0.95
    # the plaster: a skin that sinks behind the stones where it came off, so its edge is where the two cross
    cuts = sorted({round(v, 3) for v in np.arange(0, length + 0.05, 0.1)} | {q for f, t, _, _ in holes for q in (f, t)})
    rises = sorted({round(v, 3) for v in np.arange(-0.1, top + 0.1, 0.1)} | {q for _, _, lo, hi in holes for q in (lo, hi)})
    S, Y = np.meshgrid(cuts, rises)
    tops = np.array([height(min(max(s / length, 0), 1)) for s in cuts])
    for face in faces:
        q = np.stack([S.ravel(), Y.ravel(), np.full(S.size, face * 7.0 + seed)], 1)
        m = plaster + 0.85 * noise(q, 2.0, seed + face) + 0.22 * noise(q, 0.6, seed + 5) + 0.07 * noise(q, 0.25, seed + 9)
        m = np.minimum(m, (np.tile(tops, len(rises)) - q[:, 1] - 0.3) * 4)   # (none at the broken top)
        m = np.minimum(m, 0.5 + (q[:, 1] - 0.12) * 3 + 0.4 * noise(q, 0.6, seed + 3))   # (nor at the damp foot)
        off = np.clip(m * 0.16, -0.12, 0.016) + 0.006 * noise(q, 0.9, seed + 11)
        if clean is not None and face == 1:
            f, t, lo, hi = clean
            d = np.maximum(np.maximum(f - q[:, 0], q[:, 0] - t), np.maximum(lo - q[:, 1], q[:, 1] - hi))
            k = np.clip(1 - d / 0.25, 0, 1)
            off = off * (1 - k) + 0.02 * k
        off = off + thick * 0.55
        p = np.stack([a[0] + along[0] * q[:, 0] + across[0] * off * face, q[:, 1], a[1] + along[1] * q[:, 0] + across[1] * off * face], 1).reshape(len(rises), len(cuts), 3)
        n = np.cross(np.gradient(p, axis=1), np.gradient(p, axis=0))
        way = np.array([across[0], 0, across[1]]) * face
        flip = (n.reshape(-1, 3) @ way).sum() < 0
        idx, c = [], len(cuts)
        gone = m.reshape(len(rises), c) < -0.72
        over = (q[:, 1] > np.tile(tops, len(rises)) - 0.16).reshape(len(rises), c)
        for i in range(len(rises) - 1):
            for j in range(c - 1):
                if hole((cuts[j] + cuts[j + 1]) / 2, (rises[i] + rises[i + 1]) / 2) or gone[i:i + 2, j:j + 2].all() or over[i:i + 2, j:j + 2].any(): continue
                k = i * c + j
                idx += [k, k + c, k + 1, k + 1, k + c, k + c + 1] if flip else [k, k + 1, k + c, k + c, k + 1, k + c + 1]
        if idx: mesh.add("lime", p, (-n if flip else n), np.stack([q[:, 0] + 0.37 * seed, -q[:, 1]], 1) / 3.1, idx)
    for f, t, lo, hi in holes:   # the heads, of old wood; a sill
        if height((f + t) / 2 / length) > hi + 0.05: timber(mesh, at(f - 0.2, hi + 0.08, 0), at(t + 0.2, hi + 0.07, 0), 0.18, thick * 0.9, rng, (0, 1, 0), "old")
        if lo > 0.2: ashlar(mesh, at((f + t) / 2, lo - 0.02, 0), ((t - f) / 2 + 0.1, 0.05, thick * 0.6), yaw, rng, 0.1, 3, material="block")
    if leaves is None: return
    count = int(length * top * 7 * ivy)
    for _ in range(count * 3):
        s, u = rng.uniform(0, length), rng.uniform()
        y = height(s / length) * (1 - u ** 2.2 * 0.9)
        face = rng.choice(faces)
        q = np.array([[s, y, face * 7.0 + seed + 40]])
        if noise(q, 2.2, seed + 21)[0] + 1.1 * (y / height(s / length) - 0.6) < 0.62 - ivy or hole(s, y): continue
        if clean is not None and face == 1 and clean[0] + 0.05 < s < clean[1] - 0.05 and clean[2] - 0.1 < y < clean[3] + 0.35: continue
        out = np.array([across[0], 0, across[1]]) * face
        size = rng.uniform(0.34, 0.62)
        up = unit(UP + out * rng.uniform(0.05, 0.5) + np.array([along[0], 0, along[1]]) * rng.normal(0, 0.45))
        quad(leaves, "leaves", at(s, y - size * 0.75, face * (thick * 0.55 + 0.02 + rng.uniform(0, 0.09))), up, unit(np.cross(up, out + rng.normal(0, 0.2, 3))), size, size, lambda p, out=out: unit(out + UP * 0.45 + rng.normal(0, 0.2, 3)))
    for _ in range(int(length * 5 * ivy)):   # over the top, both ways
        s = rng.uniform(0, length)
        out = np.array([across[0], 0, across[1]]) * rng.choice((-1, 1))
        size = rng.uniform(0.4, 0.75)
        up = unit(UP * 0.5 + out * rng.uniform(-0.3, 1.0) + rng.normal(0, 0.3, 3))
        quad(leaves, "leaves", at(s, height(s / length) - 0.12, 0), up, unit(np.cross(up, rng.normal(0, 1, 3))), size, size, lambda p: unit(UP + rng.normal(0, 0.3, 3)))


def fallen_stones(mesh, at, reach, count, rng, tall=0.4):
    for _ in range(count):
        a, r = rng.uniform(0, 6.28), reach * math.sqrt(rng.uniform())
        k = rng.uniform(0.08, 0.2)
        lie = max(0.0, tall * (1 - r / reach)) * rng.uniform(0, 1)
        stone(mesh, np.array([at[0] + r * math.cos(a), lie + k * 0.25, at[1] + r * math.sin(a)]), np.array([k * 1.3, k * 0.72, k]), rng, a, 2)


def litter(leaves, at, reach, count, rng):
    """Dry leaves blown into a corner."""
    for _ in range(count):
        a, r = rng.uniform(0, 6.28), reach * math.sqrt(rng.uniform())
        p = np.array([at[0] + r * math.cos(a), 0.012 + 0.03 * rng.uniform(), at[1] + r * math.sin(a)])
        d = unit(np.array([rng.normal(), 0.18 * rng.normal(), rng.normal()]))
        s = unit(np.cross(d, UP + rng.normal(0, 0.25, 3)))
        w, l = rng.uniform(0.02, 0.035), rng.uniform(0.045, 0.08)
        q = [p - d * l / 2, p + s * w / 2 + UP * 0.006, p + d * l / 2, p - s * w / 2 + UP * 0.006]
        n = unit(np.cross(q[1] - q[0], q[3] - q[0]))
        n = n if n[1] > 0 else -n
        leaves.add(("leaf_0", "leaf_1", "leaf_2")[rng.integers(3)], q, [n] * 4, [(0, 0)] * 4, [0, 1, 2, 0, 2, 3, 0, 2, 1, 0, 3, 2])


def picture(mesh, material, width, height, low, z, uv=(0, 0, 1, 1)):
    """A painting on a wall that faces +z: from `low` up, its middle at x 0."""
    p = [(-width / 2, low, z), (width / 2, low, z), (width / 2, low + height, z), (-width / 2, low + height, z)]
    mesh.add(material, p, [(0, 0, 1)] * 4, [(uv[0], uv[3]), (uv[2], uv[3]), (uv[2], uv[1]), (uv[0], uv[1])], [0, 1, 2, 0, 2, 3])


def mural_wall():
    """The main wall of the square, its plaster whole where the mural is; the house it was of goes back from it, and a door beside it."""
    mesh, leaves, art = Mesh(), Mesh(), Mesh()
    rng = np.random.default_rng(601)
    z = -0.29
    wall(mesh, leaves, (-2.7, z), (2.45, z), broken(3.75, (0.0, 0.3, 0.35), (0.92, 0.2, 0.25)), 602, plaster=0.75, ivy=0.6, clean=(0.7, 4.45, 0.25, 3.62))
    wall(mesh, leaves, (3.6, z), (5.0, z), broken(3.0, (0.2, 0.6, 0.5)), 603, ivy=0.95)          # past the door
    wall(mesh, leaves, (-2.45, z - 0.2), (-2.45, z - 3.4), broken(1.7, (0.0, 0.5, 1.8)), 604)
    wall(mesh, leaves, (2.2, z - 0.2), (2.2, z - 3.0), broken(1.4, (0.0, 0.45, 1.9)), 605)
    timber(mesh, (2.2, 2.55, z), (3.9, 2.6, z), 0.2, 0.42, rng, (0, 1, 0), "old")                # the door's head
    # the iron bracket of a sign, a tile or two still on the edge
    tube(mesh, "iron", [(-2.35, 2.75, z + 0.3), (-2.35, 2.78, z + 1.0)], [0.016] * 2, 6, 0.3, 1)
    tube(mesh, "iron", [(-2.35, 2.3, z + 0.3), (-2.35, 2.52, z + 0.45), (-2.35, 2.74, z + 0.72)], [0.012] * 3, 6, 0.3, 1)
    for k in range(2): tube(mesh, "iron", [(-2.35, 2.77, z + 0.55 + 0.3 * k), (-2.35, 2.5 + 0.1 * k, z + 0.55 + 0.3 * k)], [0.008] * 2, 5, 0.3, 1)
    fallen_stones(mesh, (-2.2, 0.5), 0.6, 22, rng, 0.3)
    fallen_stones(mesh, (4.3, 0.5), 0.8, 30, rng, 0.35)
    picture(art, "mural", 3.35, 3.35, 0.3, z + 0.52 * 0.55 + 0.032)
    litter(leaves_dry := Mesh(), (0.4, 0.55), 1.6, 260, rng)
    return mesh, leaves, art, leaves_dry


def house(seed, wide=5.0, deep=4.0, art=False):
    """What is left of a house: a wall with its door and window, the sides broken down, the back higher, the beams on its floor."""
    mesh, leaves, picture_, rng = Mesh(), Mesh(), Mesh(), np.random.default_rng(seed)
    x, z = wide / 2, deep / 2
    f = seed % 2
    wall(mesh, leaves, (-x, z - 0.26), (x, z - 0.26), broken(2.1, ((0.0, 0.45, 1.1), (1.0, 0.4, 1.3))[f], (0.6, 0.2, 0.4)), seed + 1, holes=((1.0, 2.0, -0.3, 2.0), (3.2, 4.0, 1.0, 1.9)), ivy=0.35)
    wall(mesh, leaves, (-x, -z + 0.26), (x, -z + 0.26), broken(2.5, (0.3, 0.4, 1.0)), seed + 2, ivy=0.5, plaster=0.6, clean=(1.2, 3.8, 0.4, 2.7) if art else None)
    for s, k in ((-1, 0.9 if f else 1.7), (1, 1.7 if f else 0.8)): wall(mesh, leaves, (s * (x - 0.26), -z + 0.4), (s * (x - 0.26), z - 0.4), broken(k, (0.0, 0.5, 1.1), (1.0, 0.25, 0.5)), seed + 4 + s, ivy=0.45)
    if art: picture(picture_, "mural", 2.3, 2.3, 0.4, -z + 0.26 + 0.52 * 0.55 + 0.032)
    fallen_stones(mesh, (x * 0.5 * (1 if f else -1), 0.2), 1.0, 60, rng, 0.5)
    pole(mesh, (-x * 0.5, 0.12, 0.7), (x * 0.55, 1.2, -z + 0.7), 0.1, seed + 9, 0.12, 10, "old")
    pole(mesh, (-x * 0.7, 0.08, -0.4), (x * 0.2, 0.1, 0.2), 0.07, seed + 10, 0.2, 9, "old")
    for _ in range(24):
        a, r = rng.uniform(0, 6.28), 1.7 * math.sqrt(rng.uniform())
        d = unit(np.array([math.cos(a * 3), rng.uniform(-0.2, 0.2), math.sin(a * 3)]))
        side = unit(np.cross(UP, d))
        at = np.array([r * math.cos(a), 0.06, r * math.sin(a) * 0.8])
        barrel(mesh, at, at + d * rng.uniform(0.2, 0.42), side, unit(np.cross(d, side)), 0.093, 0.078, rng, 5)
    dry = Mesh()
    litter(dry, (0, 0), 1.9, 220, rng)
    return mesh, leaves, picture_, dry


def tall_house():
    """The one that had an upper floor: a corner of it still stands to the eaves, stepped down to both sides, with a window up there; a wisteria has
    taken the door."""
    mesh, leaves, flowers, rng = Mesh(), Mesh(), Mesh(), np.random.default_rng(631)
    wall(mesh, leaves, (-2.6, 1.6), (2.6, 1.6), broken(1.5, (0.0, 0.62, 4.4), (1.0, 0.3, 0.9)), 632, 0.56, holes=((2.1, 3.3, -0.3, 2.05), (0.75, 1.5, 3.1, 4.1)), ivy=0.42)
    wall(mesh, leaves, (-2.33, 1.4), (-2.33, -1.9), broken(1.8, (0.0, 0.8, 4.2)), 633, 0.56, holes=((1.1, 1.8, 1.1, 2.0),), ivy=0.5)
    wall(mesh, leaves, (-2.6, -1.7), (2.6, -1.7), broken(2.2, (0.0, 0.5, 1.0), (0.8, 0.3, 1.2)), 634, 0.52, ivy=0.6)
    wall(mesh, leaves, (2.33, -1.5), (2.33, 1.3), broken(1.6, (0.0, 0.5, 1.2)), 635, 0.52, ivy=0.55)
    for i in range(4): pole(mesh, (-2.2, 2.75, 1.1 - 0.75 * i), (-2.2 + (0.7, 1.5, 0.9, 2.2)[i], 2.72 - 0.05 * i, 1.1 - 0.75 * i), 0.085, 640 + i, 0.15, 9, "old")   # the floor's beams, broken off
    trunk = fine_tube(mesh, "bark", [(0.9, -0.1, 2.05), (0.75, 0.9, 2.15), (0.5, 1.9, 2.0), (0.0, 2.4, 2.02), (-0.9, 2.5, 2.05), (-1.9, 2.75, 2.0)], [0.085, 0.07, 0.06, 0.05, 0.04, 0.025], 8, 0.6, 645)
    fine_tube(mesh, "bark", [(0.55, 1.8, 2.05), (1.1, 2.3, 2.1), (1.9, 2.45, 2.05), (2.6, 2.3, 2.0)], [0.05, 0.045, 0.035, 0.02], 7, 0.6, 646)
    for i in range(46):
        x = rng.uniform(-2.1, 2.7)
        y = 2.55 + 0.12 * math.sin(3 * x) + rng.normal(0, 0.07)
        s = rng.uniform(0.55, 0.85)
        a = rng.normal(0, 0.45)
        quad(flowers, "leaves", np.array([x, y - s, 1.98 + rng.uniform(0, 0.28)]), unit(np.array([rng.normal(0, 0.05), 1, rng.uniform(-0.12, 0.02)])), unit(np.array([math.cos(a), 0, math.sin(a)])), s, s, lambda q: unit(np.array([rng.normal(0, 0.2), 0.4, 1.0])))
        if i % 2: 
            up = unit(np.array([rng.normal(0, 0.6), 0.6, rng.uniform(0, 0.8)]))
            quad(leaves, "leaves", np.array([x, y - 0.12, 2.0]), up, unit(np.cross(up, rng.normal(0, 1, 3))), 0.5, 0.5, lambda q: unit(np.array([rng.normal(0, 0.2), 0.7, 0.8])))
    fallen_stones(mesh, (1.9, 2.4), 0.9, 55, rng, 0.5)
    fallen_stones(mesh, (0.4, -0.3), 1.6, 80, rng, 0.7)
    return mesh, leaves, flowers


def forge():
    """The forge: its back wall and one side, the hearth with its chimney standing alone, the anvil on its block, a bench, and the vine over the beams
    where the roof was."""
    mesh, leaves, vine, metal, rng = Mesh(), Mesh(), Mesh(), Mesh(), np.random.default_rng(651)
    wall(mesh, leaves, (-3.6, -1.35), (3.6, -1.35), broken(2.35, (0.0, 0.3, 0.3), (0.75, 0.2, 0.35)), 652, holes=((4.6, 5.4, 1.0, 1.9),), ivy=0.45)
    wall(mesh, leaves, (-3.35, -1.1), (-3.35, 1.3), broken(2.1, (0.0, 0.5, 0.4)), 653, holes=((0.8, 1.6, -0.3, 1.95),), ivy=0.6)
    wall(mesh, leaves, (3.35, -1.1), (3.35, 0.2), broken(1.3, (0.0, 0.8, 1.2)), 654, ivy=0.6)
    for i, x in enumerate((-3.35, -0.9, 1.3)):   # the piers in front, and the beams on them
        for k in range(6 if i != 1 else 7): ashlar(mesh, (x + rng.normal(0, 0.012), 0.18 + 0.36 * k, 1.35 + rng.normal(0, 0.012)), (0.23, 0.18, 0.23), rng.normal(0, 0.05), rng, 0.13, 3, material=("block", "block_grey", "block_warm")[rng.integers(3)])
    timber(mesh, (-3.7, 2.4, 1.35), (1.75, 2.46, 1.35), 0.2, 0.2, rng, None, "old")
    for i in range(9):
        x = -3.4 + 0.62 * i
        pole(mesh, (x, 2.44 + 0.02 * i, -1.35), (x + rng.normal(0, 0.06), 2.6, 1.5 + rng.uniform(0, 0.25)), 0.05, 660 + i, 0.3, 7, "old")
    fine_tube(mesh, "bark", [(-3.75, -0.1, 1.6), (-3.65, 1.0, 1.65), (-3.5, 2.2, 1.6), (-2.6, 2.7, 1.2), (-0.8, 2.7, 0.7), (1.0, 2.68, 0.9)], [0.08, 0.07, 0.06, 0.05, 0.035, 0.02], 8, 0.6, 670)
    for _ in range(230):
        t = rng.uniform() ** 1.4
        at = np.array([-3.8 + 5.7 * t, 2.55 + rng.uniform(0.0, 0.25), rng.uniform(-1.1, 1.7)])
        hang = rng.uniform() < 0.45
        if hang: at[2] = 1.5 + rng.uniform(-0.15, 0.25)
        up = unit(np.array([rng.normal(0, 0.5), -1.2 if hang else 0.35, rng.normal(0, 0.6)]))
        s = rng.uniform(0.38, 0.66)
        quad(vine, "leaves", at, up, unit(np.cross(up, rng.normal(0, 1, 3))), s, s, lambda q: unit(np.array([rng.normal(0, 0.25), 1.0, rng.normal(0, 0.25)])))
    # the hearth: a table of blocks with its bed of ash, the hood and the stack
    for j in range(2):
        for i in range(4):
            for z in (-0.95, -0.45): ashlar(mesh, (0.35 + 0.44 * i + 0.1 * j, 0.2 + 0.4 * j, z), (0.22, 0.2, 0.25), rng.normal(0, 0.03), rng, 0.1, 3, material=("block", "block_grey", "block_warm")[rng.integers(3)])
    for _ in range(130):
        k = rng.uniform(0.02, 0.05)
        rock(mesh, (1.05 + rng.normal(0, 0.36), 0.81 + rng.uniform(0, 0.05), -0.7 + rng.normal(0, 0.16)), (k * 1.2, k * 0.8, k), rng, "char" if rng.uniform() < 0.6 else "ash", 2, rng.uniform(0, 3))
    for j in range(16):
        k = 1 - 0.028 * j if j < 9 else 0.76
        for s, (dx, dz, w, d) in enumerate(((0, -0.36, 0.5, 0.13), (0, 0.36, 0.5, 0.13), (-0.42, 0, 0.13, 0.26), (0.42, 0, 0.13, 0.26))):
            if j < 4 and s == 1: continue   # (the mouth)
            ashlar(mesh, (1.05 + dx * k + rng.normal(0, 0.01), 1.02 + 0.2 * j, -0.98 + dz * k), (w * k, 0.105, d), rng.normal(0, 0.03), rng, 0.14, 2, material=("block", "block_grey", "block_warm")[rng.integers(3)])
    for x in (-0.3, 0.3):
        for z in (-0.24, 0.24): box(mesh, "tile_2", (1.05 + x, 4.32, -0.98 + z), (0.12, 0.26, 0.12), rng=rng)
    ashlar(mesh, (1.05, 4.5, -0.98), (0.46, 0.05, 0.4), 0.03, rng, 0.1, 3, material="block_grey")
    # the anvil, the bench and what was left on it
    lathe(mesh, "old", (-0.75, -0.05, 0.1), [(0, 0), (0.26, 0), (0.24, 0.5), (0.23, 0.55), (0, 0.55)], 14, 0.7)
    c = np.array([-0.75, 0.5, 0.1])
    box(metal, "iron", c + UP * 0.03, (0.3, 0.06, 0.2), rng=rng)
    box(metal, "iron", c + UP * 0.11, (0.16, 0.12, 0.11), rng=rng)
    box(metal, "iron", c + UP * 0.22, (0.36, 0.11, 0.14), rng=rng)
    tube(metal, "iron", [c + [0.16, 0.225, 0], c + [0.3, 0.235, 0], c + [0.44, 0.27, 0]], [0.062, 0.045, 0.01], 10, 0.4, 1)
    for x in (-2.6, -1.5): box(mesh, "old", (x, 0.38, -0.72), (0.09, 0.78, 0.5), rng=rng)
    for k in range(3): box(mesh, "old", (-2.05, 0.8, -0.92 + 0.19 * k), (1.5, 0.05, 0.18), rng=rng)
    box(metal, "iron", (-2.3, 0.86, -0.7), (0.17, 0.07, 0.07), rng=rng)
    pole(mesh, (-2.3, 0.86, -0.7), (-1.95, 0.85, -0.6), 0.013, 690, 0.1, 6, "old")
    for i, x in enumerate((-1.7, -1.62, -1.54)): tube(metal, "iron", [(x, 0.835, -0.95), (x + 0.03 * i, 0.838, -0.5)], [0.009] * 2, 5, 0.3, 1)
    lathe(mesh, "old", (2.45, 0, 0.35), [(0, 0.03), (0.2, 0.03), (0.2, 0), (0.24, 0.0), (0.27, 0.22), (0.25, 0.44), (0.22, 0.44), (0.24, 0.22), (0.2, 0.08), (0, 0.08)], 16, 0.5)
    for y in (0.08, 0.36): lathe(metal, "iron", (2.45, y, 0.35), [(0.25, 0), (0.272, 0.0), (0.274, 0.035), (0.25, 0.035)], 16)
    fallen_stones(mesh, (3.2, 0.9), 0.6, 26, rng, 0.35)
    return mesh, leaves, vine, metal


# ----------------------------------------------------------------------------------------------- the square
def fountain():
    """The dry fountain: a ring of worn blocks and its coping, one of them pushed out; leaves where the water was, and the foot of the bowl."""
    mesh, dry, green, rng = Mesh(), Mesh(), Mesh(), np.random.default_rng(701)
    kinds = ("block", "block_grey", "block_warm")
    for i in range(22):
        a = 2 * math.pi * i / 22
        ashlar(mesh, (1.86 * math.cos(a), 0.2, 1.86 * math.sin(a)), (0.265, 0.24, 0.14), -a + math.pi / 2, rng, 0.08, 3, material=kinds[rng.integers(3)])
    for i in range(16):
        a = 2 * math.pi * (i + 0.3) / 16
        push = 0.1 if i == 5 else 0.0
        ashlar(mesh, ((1.86 + push) * math.cos(a), 0.485 - push * 0.2, (1.86 + push) * math.sin(a)), (0.365, 0.055, 0.215), -a + math.pi / 2, rng, 0.07, 4, push * 0.6, kinds[rng.integers(3)])
    for i, a in enumerate((0.5, 2.6, 4.5)):   # the posts that held the chains
        ashlar(mesh, (2.0 * math.cos(a), 0.42, 2.0 * math.sin(a)), (0.17, 0.42, 0.17), -a, rng, 0.1, 4, material=kinds[i])
        ashlar(mesh, (2.0 * math.cos(a), 0.88, 2.0 * math.sin(a)), (0.21, 0.05, 0.21), -a, rng, 0.1, 3, material=kinds[i])
    rings = np.array([0.0, 0.5, 1.0, 1.4, 1.75])
    g = np.array([[(r * math.cos(t), 0.13 + 0.05 * math.sin(5 * t + 3 * r) * (r > 0) + 0.05 * (r / 1.75) ** 2, r * math.sin(t)) for t in np.linspace(0, 2 * math.pi, 33)] for r in rings])
    skin(mesh, "soil", g, 1.2)
    litter_at = Mesh()
    litter(litter_at, (0, 0), 1.6, 480, rng)
    for name, (p, n, uv, idx, _) in litter_at.parts.items(): dry.add(name, np.concatenate(p) + UP * 0.17, np.concatenate(n), np.concatenate(uv), np.concatenate(idx))
    lathe(mesh, "block", (0, 0.05, 0), [(0, 0), (0.36, 0), (0.36, 0.14), (0.3, 0.17), (0.2, 0.25), (0.15, 0.36), (0.18, 0.5), (0.24, 0.6), (0.19, 0.68), (0.2, 0.74), (0.4, 0.84), (0.5, 0.96), (0.47, 0.97), (0.36, 0.87), (0, 0.84)], 28, 0.9)
    for k in range(7):
        a = 0.9 * k
        rock(mesh, (0.3 * math.cos(a), 0.93, 0.3 * math.sin(a)), (0.1, 0.05, 0.08), rng, "soil", 3, a)
    for _ in range(26):
        a, r = rng.uniform(0, 6.28), rng.uniform(0, 0.42)
        out = np.array([math.cos(a), 0, math.sin(a)])
        up = unit(UP * rng.uniform(-0.2, 1) + out * rng.uniform(0.2, 1))
        quad(green, "leaves", np.array([r * out[0], 0.92, r * out[2]]), up, unit(np.cross(up, rng.normal(0, 1, 3))), 0.36, 0.36, lambda q: unit(UP + rng.normal(0, 0.3, 3)))
    return whole(mesh, 702, -0.38, 0.02, 0.4), dry, green


def square(reach=6.6):
    """The flagstones round the fountain: rings of worn slabs, many sunk or gone, moss along their edges."""
    mesh, rng = Mesh(), np.random.default_rng(711)
    r = 2.35
    while r < reach:
        d = rng.uniform(0.42, 0.62)
        a, end = rng.uniform(0, 1), None
        end = a + 2 * math.pi
        while a < end - 0.02:
            w = min(rng.uniform(0.45, 0.95), (end - a) * r)
            t = a + w / 2 / r
            lost = 0.04 + 0.55 * max(0.0, (r - 3.6) / (reach - 3.6)) ** 1.5
            if rng.uniform() > lost and w > 0.2:
                m = r + d / 2 + rng.normal(0, 0.02)
                ashlar(mesh, (m * math.cos(t), -0.035 + rng.normal(0, 0.008), m * math.sin(t)), (w / 2 * 0.95, 0.075, d / 2 * 0.94), -t + math.pi / 2 + rng.normal(0, 0.03), rng, 0.09, 5, rng.normal(0, 0.012), ("flag", "flag_grey", "flag_warm")[rng.integers(3)])
            a += w / r
        r += d
    return whole(mesh, 712, -0.42, 0.008, 0.45)


def way(long=5.0, wide=1.7, seed=721):
    """The street's flags, along z, fewer toward its ends."""
    mesh, rng, z = Mesh(), np.random.default_rng(seed), -long / 2
    while z < long / 2:
        d, x = rng.uniform(0.4, 0.62), -wide / 2 + rng.uniform(-0.2, 0.2)
        while x < wide / 2:
            w = rng.uniform(0.4, 0.8)
            if rng.uniform() > 0.12 + 0.4 * abs(2 * z / long) ** 3:
                ashlar(mesh, (x + w / 2, -0.035 + rng.normal(0, 0.008), z + d / 2 + rng.normal(0, 0.03)), (w / 2 * 0.94, 0.075, d / 2 * 0.93), rng.normal(0, 0.06), rng, 0.1, 5, rng.normal(0, 0.012), ("flag", "flag_grey", "flag_warm")[rng.integers(3)])
            x += w
        z += d
    return whole(mesh, seed + 1, -0.4, 0.008, 0.45)


def bench():
    """A seat of one long stone on two."""
    mesh, rng = Mesh(), np.random.default_rng(731)
    for x in (-0.55, 0.55): ashlar(mesh, (x, 0.15, 0), (0.16, 0.19, 0.2), 0.05 * x, rng, 0.1, 3, material="block_grey")
    ashlar(mesh, (0, FLOOR - 0.06, 0), (0.85, 0.07, 0.26), 0.01, rng, 0.08, 5, material="block")
    return whole(mesh, 732, 0.0, 0.02, 0.4)


def low_wall(seed=741, long=3.0):
    """A garden wall that comes to the knee, its stones under moss."""
    mesh, rng = Mesh(), np.random.default_rng(seed)
    y = -0.15
    while y < 0.52:
        h = rng.uniform(0.12, 0.2)
        for face in (-1, 1):
            x = -long / 2
            while x < long / 2:
                w = rng.uniform(0.2, 0.5)
                if y + h < 0.58 - 0.4 * max(0, abs(2 * x / long) - 0.6): rock(mesh, (x + w / 2, y + h / 2, face * 0.13), (w / 2 * 1.03, h / 2 * 1.08, 0.18), rng, ("stone", "stone_grey", "stone_warm")[rng.integers(3)], 5)
                x += w
        y += h * 0.94
    return whole(mesh, seed + 1, -0.12, 0.025, 0.5)


def big_lantern():
    mesh, glass = Mesh(), Mesh()
    lantern(mesh, glass, (0, 0, 0), 1.35)
    return mesh, glass


def pots():
    """Jars that nobody took: one standing, one lying, one broken."""
    mesh, rng = Mesh(), np.random.default_rng(751)
    from house import scaled
    jar = [(0, 0), (0.11, 0), (0.17, 0.12), (0.2, 0.26), (0.16, 0.38), (0.11, 0.43), (0.13, 0.47), (0.1, 0.47), (0.08, 0.42), (0.14, 0.34), (0, 0.05)]
    lathe(mesh, "clay", (0, -0.02, 0), jar, 20, 0.6)
    lathe(mesh, "clay_dark", (0.46, -0.01, 0.12), scaled(jar[:4] + [(0.18, 0.25), (0.1, 0.1), (0, 0.06)], 0.9), 18, 0.6)
    lying = Mesh()
    lathe(lying, "clay_dark", (0, 0, 0), scaled(jar, 0.8), 18, 0.6)
    t = np.array([[0.0, -1, 0], [1, 0, 0], [0, 0, 1]])
    for name, (p, n, uv, idx, _) in lying.parts.items(): mesh.add(name, np.concatenate(p) @ t + [-0.2, 0.135, 0.42], np.concatenate(n) @ t, np.concatenate(uv), np.concatenate(idx))
    return mesh


# ------------------------------------------------------------------------------------------- the old automatons
def along(mesh, material, a, axis, profile, sides=20, flat=1.0, front=(0, 0, 1)):
    """A lathe's piece with its axis along `axis` from a; `flat` presses it front to back."""
    m, y = Mesh(), unit(np.asarray(axis, float))
    x = unit(np.cross(y, np.asarray(front, float)))
    z = np.cross(x, y)
    lathe(m, material, (0, 0, 0), profile, sides, 0.5)
    t = np.array([x, y, z])
    for name, (p, n, uv, idx, _) in m.parts.items(): mesh.add(name, (np.concatenate(p) * [1, 1, flat]) @ t + a, (np.concatenate(n) * [1, 1, 1 / flat]) @ t, np.concatenate(uv), np.concatenate(idx))


def bone(m, a, b, r0, r1):
    """A limb of tube with its rings."""
    a, b = np.asarray(a, float), np.asarray(b, float)
    l = float(np.linalg.norm(b - a))
    along(m, "rust", a, b - a, [(0, 0), (r0 * 0.7, 0), (r0 * 1.2, 0.02), (r0 * 1.2, 0.05), (r0, 0.06), ((r0 + r1) / 2 * 1.08, l * 0.45), (r1, l - 0.07), (r1 * 1.25, l - 0.055), (r1 * 1.25, l - 0.025), (r1 * 0.7, l), (0, l)], 14, 1.0, (0.3, 0.2, 1))


def joint(m, at, r): along(m, "rust_dark", np.asarray(at, float) - UP * r, UP, [(r * math.sin(a), r - r * math.cos(a)) for a in np.linspace(0, math.pi, 11)], 16)


def old_automaton(pose, only=None):
    """An automaton of the ones before, 1.7 m standing: a kettle of a chest, a round helmet with its rim, long limbs. It is switched off. `pose`:
    "seated" on a bench (FLOOR high) with its head bowed, "fallen" against the wall behind it (at z 0), or "standing", mended (elders.py), of
    which `only` "body", "head" or "arm" (the right one) is made; "eyes": just their light, for one awake where it sat."""
    def has(part): return only is None or only == part
    mesh, rust, rng = Mesh(), Mesh(), np.random.default_rng(761)
    if pose == "seated":
        hip, chest, neck = np.array([0, FLOOR + 0.1, 0.0]), np.array([0, FLOOR + 0.33, 0.03]), np.array([0, FLOOR + 0.66, 0.1])
        head = neck + np.array([0.02, 0.05, 0.05])
        nod = np.array([0.05, 0.9, 0.42])
        knees = [(-0.17, FLOOR + 0.09, 0.45), (0.19, FLOOR + 0.1, 0.44)]
        feet = [(-0.19, 0.0, 0.5), (0.2, 0.0, 0.42)]
        elbows = [(-0.33, FLOOR + 0.33, 0.15), (0.34, FLOOR + 0.32, 0.17)]
        hands = [(-0.17, FLOOR + 0.19, 0.42), (0.18, FLOOR + 0.2, 0.4)]
    elif pose == "standing":
        hip, chest, neck = np.array([0, 0.9, 0.0]), np.array([0, 1.13, 0.01]), np.array([0, 1.46, 0.03])
        head = neck + np.array([0, 0.05, 0.01])
        nod = np.array([0, 1.0, 0.03])
        knees = [(-0.13, 0.49, 0.06), (0.14, 0.49, 0.04)]
        feet = [(-0.15, 0.0, 0.0), (0.17, 0.0, 0.05)]
        elbows = [(-0.29, 1.12, -0.03), (0.3, 1.11, -0.04)]
        hands = [(-0.27, 0.99, 0.21), (0.31, 0.86, 0.06)]
    else:
        hip, chest, neck = np.array([0, 0.13, 0.5]), np.array([0.06, 0.32, 0.36]), np.array([0.16, 0.58, 0.2])
        head = neck + np.array([0.05, 0.05, 0.02])
        nod = np.array([0.62, 0.7, 0.3])
        knees = [(-0.16, 0.36, 0.9), (0.26, 0.12, 0.98)]
        feet = [(-0.14, 0.02, 1.26), (0.42, 0.07, 1.42)]
        elbows = [(-0.24, 0.3, 0.42), (0.52, 0.24, 0.36)]
        hands = [(-0.42, 0.06, 0.66), (0.72, 0.06, 0.62)]
    spine = unit(neck - hip)
    fore = unit(np.array([0, 0, 1.0]) - spine * spine[2]) if pose != "fallen" else unit(np.array([0.1, 0.55, 1.0]) - spine * (np.array([0.1, 0.55, 1.0]) @ spine))
    side = np.cross(spine, fore)
    tall = float(np.linalg.norm(neck - hip))
    if has("body"):
        along(rust, "rust", hip - spine * 0.09, spine, [(0, 0), (0.09, 0.0), (0.145, 0.05), (0.15, 0.1), (0.12, 0.15), (0, 0.15)], 24, 0.85, fore)
        along(rust, "rust", hip, spine, [(0, 0.05), (0.105, 0.05), (0.11, 0.1), (0.125, 0.14), (0.175, tall * 0.55), (0.2, tall * 0.74), (0.185, tall * 0.88), (0.12, tall * 0.97), (0.06, tall), (0.055, tall + 0.07), (0, tall + 0.07)], 28, 0.8, fore)
        for t, r in ((0.27, 0.133), (0.62, 0.196), (0.86, 0.196)): along(rust, "rust_dark", hip + spine * tall * t, spine, [(r - 0.012, -0.012), (r + 0.006, -0.01), (r + 0.006, 0.01), (r - 0.012, 0.012)], 28, 0.8, fore)
        for k in range(9):   # the plate over its works, hanging open by a screw
            a = -0.62 + 0.155 * k
            joint(rust, hip + spine * (tall * 0.68) + side * 0.2 * math.sin(a) + fore * 0.162 * math.cos(a), 0.009)
        along(rust, "rust_dark", hip + spine * tall * 0.5 + fore * 0.115, fore, [(0, 0), (0.062, 0), (0.062, 0.03), (0.05, 0.034), (0.046, 0.016), (0, 0.016)], 20, 1, spine)
        along(mesh, "dark", hip + spine * tall * 0.5 + fore * 0.132, fore, [(0.046, 0), (0, 0.001)], 16, 1, spine)
    if has("head") or only == "eyes":   # the head
        nod = unit(nod)
        look = unit(np.array([0, -0.35, 1.0]) - nod * (np.array([0, -0.35, 1.0]) @ nod))
        turn = np.cross(nod, look)
        if only != "eyes": along(rust, "rust", head, nod, [(0, 0), (0.075, 0.0), (0.108, 0.035), (0.118, 0.1), (0.112, 0.16), (0, 0.17)], 22, 1, look)
        if only != "eyes": along(rust, "rust", head + nod * 0.15, nod, [(0.09, 0), (0.172, -0.012), (0.176, 0.0), (0.137, 0.014), (0.134, 0.06), (0.11, 0.115), (0.06, 0.148), (0, 0.156)], 26, 1, look)
        if only != "eyes": along(rust, "rust_dark", head + nod * 0.165, nod, [(0.136, 0), (0.144, 0.004), (0.144, 0.02), (0.134, 0.024)], 26, 1, look)
        for s in (-1, 1):
            eye = head + nod * 0.095 + turn * 0.046 * s + look * 0.1
            if only == "eyes":
                along(mesh, "glass", eye + look * 0.011, look, [(0.024, 0), (0.017, 0.006), (0, 0.009)], 14, 1, nod)
                continue
            along(rust, "rust_dark", eye, look, [(0, 0), (0.034, 0), (0.034, 0.02), (0.025, 0.022), (0.025, 0.008), (0, 0.008)], 16, 1, nod)
            along(mesh, "glass" if pose == "standing" else "dark", eye + look * 0.009, look, [(0.024, 0), (0.016, 0.004), (0, 0.006)], 14, 1, nod)
        for k in range(0 if only == "eyes" else 5): along(rust, "rust_dark", head + nod * 0.035 + turn * 0.018 * (k - 2) + look * 0.099, nod, [(0, 0), (0.0045, 0), (0.0045, 0.026), (0, 0.026)], 6, 1, look)
    for i, s in enumerate((-1, 1)) if only != "eyes" else ():
        if has("arm" if pose == "standing" and i == 0 else "body"):
            shoulder = hip + spine * tall * 0.86 + side * 0.225 * s
            joint(rust, shoulder, 0.078)
            bone(rust, shoulder, elbows[i], 0.046, 0.04); joint(rust, elbows[i], 0.05); bone(rust, elbows[i], hands[i], 0.041, 0.033)
            hand = np.array(hands[i])
            joint(rust, hand, 0.044)
            reach = unit(hand - np.array(elbows[i]))
            reach = unit(reach + np.array([0, -0.35, 0.25]))
            across_ = unit(np.cross(UP, reach))
            for k in range(4):
                root = hand + reach * 0.03 + across_ * 0.02 * (k - 1.5)
                tip = root + reach * 0.05 - UP * 0.012
                tube(rust, "rust_dark", [root, tip, tip + reach * 0.028 - UP * 0.026], [0.0105, 0.0095, 0.007], 7, 0.3, k)
        if not has("body"): continue
        h = hip + side * 0.105 * s - spine * 0.02
        joint(rust, h, 0.07)
        bone(rust, h, knees[i], 0.058, 0.05); joint(rust, knees[i], 0.06); bone(rust, knees[i], np.array(feet[i]) + (UP * 0.09 if pose != "fallen" else 0), 0.05, 0.042)
        foot = np.array(feet[i], float)
        if pose != "fallen": along(rust, "rust", foot + [0, 0, 0.05], UP, [(0, 0), (0.075, 0), (0.08, 0.025), (0.068, 0.06), (0.045, 0.1), (0, 0.105)], 18, 1.55, (0, 0, 1))
        else: along(rust, "rust", foot + [0, 0.03, 0], (0.05, 0.25, 1.0), [(0, 0), (0.06, 0), (0.075, 0.03), (0.07, 0.07), (0, 0.075)], 18, 1.5, (0.25, 1, 0))
    if pose == "standing" or only: return mesh, rust
    moss = Mesh()
    mossed(moss, rust, 770 + (pose == "fallen"), -0.02, 0.012, 0.3)
    for name, part in moss.parts.items(): mesh.parts[name] = part
    if pose == "fallen": fallen_stones(mesh, (-0.7, 0.35), 0.3, 6, rng, 0.05)
    return mesh, rust


# ------------------------------------------------------------------------------------------------ the marks
def tally_stone(variant):
    """An upright stone with a flat face to +z and the marks on it."""
    mesh, art, rng = Mesh(), Mesh(), np.random.default_rng(781 + variant)
    half = np.array([(0.5, 0.42)[variant], (0.52, 0.4)[variant], 0.15])
    ashlar(mesh, (0, half[1] - 0.16, -half[2]), half, 0, rng, 0.12, 6, 0.0, "block_warm" if variant else "block")
    for name, part in mesh.parts.items(): part[0] = [p - np.array([0, 0, 1], np.float32) * np.clip(p[:, 2:3] + 0.004, 0, None) for p in part[0]]   # (the face dressed flat)
    fallen_stones(mesh, (0.1, -0.2), 0.6, 9, rng, 0.05)
    tall = half[0] * 1.7 * 0.5
    picture(art, "tally", half[0] * 1.7, tall, half[1] * 2 - 0.16 - tall - 0.14, 0.004, (0, 0.5 * variant, 1, 0.5 * variant + 0.5))
    done = Mesh()
    mossed(done, mesh, 790 + variant, -0.15, 0.02, 0.5)
    for name, part in done.parts.items(): mesh.parts[name] = part
    return mesh, art


def new_mark():
    mesh = Mesh()
    picture(mesh, "tally_new", 0.26, 0.26, 0, 0)
    return mesh


# ------------------------------------------------------------------------------------------------- the crows
def crow(part):
    """A crow, 0.45 m from bill to tail, its feet at the origin, looking to +z. `part`: "whole" perched; "body" and "wing" (its root at the origin, out
    to +x) flying."""
    mesh = Mesh()

    def body(tilt, lift):
        c, s = math.cos(tilt), math.sin(tilt)
        def put(z, y): return np.array([0, lift + z * s + y * c, z * c - y * s])
        rows = [(-0.13, 0.01, 0.012), (-0.09, 0.0, 0.04), (-0.03, -0.004, 0.06), (0.04, 0.0, 0.062), (0.09, 0.016, 0.046), (0.12, 0.036, 0.037), (0.15, 0.048, 0.038), (0.175, 0.05, 0.03), (0.19, 0.047, 0.014)]
        tube(mesh, "feather", [put(z, y) for z, y, _ in rows], [r for _, _, r in rows], 14, 0.3, 1)
        tube(mesh, "bill", [put(0.183, 0.048), put(0.215, 0.044), put(0.243, 0.034)], [0.014, 0.0105, 0.002], 8, 0.3, 1)
        for x in (-1, 1): lathe(mesh, "eye", put(0.162, 0.056) + [0.032 * x, 0, 0], [(0, -0.005), (0.005, 0), (0, 0.005)], 8)
        for k in range(5):   # the tail
            a = 0.09 * (k - 2)
            foot, tip = put(-0.1, 0.008), put(-0.235, -0.004 - 0.002 * abs(k - 2)) + [0.1 * math.sin(a) * 1.4, 0, 0]
            blade(foot, tip, 0.034)
        return put

    def blade(a, b, w, up=UP):
        a, b = np.asarray(a, float), np.asarray(b, float)
        d = unit(b - a)
        s = unit(np.cross(d, up))
        n = np.cross(s, d)
        p = [a - s * w * 0.35, a + s * w * 0.35, a + (b - a) * 0.75 + s * w * 0.5, b, a + (b - a) * 0.75 - s * w * 0.5]
        for q, f in ((n, 1), (-n, -1)): mesh.add("feather", np.array(p) + q * 0.0015, [q] * 5, [(0, 0)] * 5, [0, 1, 2, 0, 2, 4, 4, 2, 3] if f > 0 else [0, 2, 1, 0, 4, 2, 4, 3, 2])
    if part == "whole":
        put = body(0.42, 0.135)
        for x in (-1, 1):
            for k in range(6): blade(put(0.055 - 0.02 * k, 0.03 - 0.006 * k) + [0.05 * x, 0, 0], put(-0.1 - 0.022 * k, 0.012 - 0.004 * k) + [(0.052 - 0.007 * k) * x, 0, 0], 0.05, unit(np.array([x * 1.0, 0.45, 0])))
            foot = np.array([0.026 * x, 0.0, 0.012])
            tube(mesh, "bill", [put(-0.005, -0.045) + [0.026 * x, 0, 0], foot + UP * 0.035, foot + UP * 0.006], [0.011, 0.005, 0.005], 6, 0.3, 1)
            for a in (-0.4, 0.0, 0.4, math.pi): tube(mesh, "bill", [foot + UP * 0.006, foot + np.array([0.035 * math.sin(a), 0.004, 0.035 * math.cos(a)])], [0.0045, 0.003], 5, 0.3, 1)
    elif part == "body": body(0.0, 0.0)
    else:
        flip = -1 if part == "wing_left" else 1
        for k in range(12):
            t = k / 11
            root = np.array([0.04 + 0.27 * min(t * 1.3, 1), 0.004, 0.05 + 0.02 * math.sin(3 * t) - 0.02 * t])
            a = -math.pi / 2 + 1.35 * t ** 1.5
            blade(root * [flip, 1, 1], (root + np.array([math.cos(a), 0, math.sin(a)]) * (0.15 + 0.11 * t)) * [flip, 1, 1], 0.055)
        tube(mesh, "feather", [np.array(p) * [flip, 1, 1] for p in ((0.03, 0, 0.05), (0.16, 0.004, 0.07), (0.31, 0, 0.045))], [0.017, 0.014, 0.008], 8, 0.3, 1)
    return mesh


# --------------------------------------------------------------------------------------------- the lighthouse
def lighthouse_door(mesh, a, radius, rng):
    """The way into the tower: an arch of dressed stone standing out of it, two steps, and its door left ajar."""
    d = np.array([math.cos(a), 0, math.sin(a)])
    s = np.cross(UP, d)
    yaw = math.atan2(d[0], d[2])

    def at(x, y, z): return s * x + UP * y + d * z
    face = radius(0.8) + 0.12
    box(mesh, "dark", at(0, 1.08, face - 0.1), (0.98, 2.1, 0.12), np.array([s, UP, d]))
    for x in (-0.64, 0.64):
        y = -0.1
        while y < 1.6:
            h = rng.uniform(0.26, 0.36)
            ashlar(mesh, at(x, y + h / 2, face - 0.02), (0.17 + 0.02 * (rng.uniform() < 0.5), h / 2 * 0.98, 0.24), yaw, rng, 0.09, 4, material=("block", "block_grey", "block_warm")[rng.integers(3)])
            y += h
        spring = y
    for k in range(9):
        t = math.pi * (k + 0.5) / 9
        ashlar(mesh, at(0.62 * math.cos(t), spring + 0.02 + 0.62 * math.sin(t), face), (0.115, 0.17, 0.24 + 0.03 * (k == 4)), yaw, rng, 0.08, 4, t - math.pi / 2, ("block", "block_warm")[k % 2])
    g = np.array([[at(0.5 * math.cos(t) * r, spring + 0.5 * math.sin(t) * r, face - 0.045) for t in np.linspace(0, math.pi, 13)] for r in (0, 1.05)])
    skin(mesh, "dark", g, 1.0, d)
    for k in range(2): ashlar(mesh, at(0, 0.075 - 0.09 * k, face + 0.3 + 0.3 * k), (0.72 + 0.16 * k, 0.1, 0.24), yaw, rng, 0.08, 6, material="block_grey")
    # the leaf, let into the arch, a hand open
    hinge, turn = at(-0.47, 0, face + 0.06), 0.62
    along_, out_ = s * math.cos(turn) + d * math.sin(turn), d * math.cos(turn) - s * math.sin(turn)
    ax = np.array([along_, UP, out_])
    for k in range(6):
        x = 0.075 + 0.152 * k
        tall = 1.62 + math.sqrt(max(0.47 ** 2 - (x - 0.47) ** 2, 0)) * 0.92
        box(mesh, "old", hinge + along_ * x + UP * (0.17 + tall / 2), (0.146, tall, 0.045), ax, rng=rng)
    for y in (0.45, 1.5):
        box(mesh, "iron", hinge + along_ * 0.42 + UP * y + out_ * 0.028, (0.8, 0.07, 0.014), ax)
        for k in range(5): lathe(mesh, "iron", hinge + along_ * (0.1 + 0.16 * k) + UP * y + out_ * 0.036, [(0, -0.014), (0.014, 0), (0, 0.014)], 7)
    ring = [hinge + along_ * (0.78 + 0.05 * math.sin(q)) + UP * (1.02 + 0.05 * math.cos(q)) + out_ * 0.045 for q in np.linspace(0, 2 * math.pi, 14)]
    tube(mesh, "iron", ring, [0.008] * 14, 6, 0.3, 1)


def lighthouse(height=13.0):
    """The lighthouse on its cliff, out for years: a tower of plastered stone, the gallery on its brackets, the bare ribs of the lantern room, the
    keeper's house without a roof at its foot."""
    mesh, leaves, rng = Mesh(), Mesh(), np.random.default_rng(801)

    def radius(y): return 2.15 - 0.75 * (y / height) ** 0.85
    ys, ts = np.linspace(-0.8, height, 75), np.linspace(0, 2 * math.pi, 73)
    for layer in ("block", "lime"):
        q = np.array([[(math.cos(t), y, math.sin(t)) for t in ts] for y in ys]).reshape(-1, 3)
        r = np.array([radius(max(y, 0)) for y in q[:, 1]])
        p = q * np.stack([r, np.ones_like(r), r], 1)
        if layer == "lime": r = r + np.clip(0.03 + 0.12 * (0.15 + 0.8 * noise(p, 3.2, 802) + 0.35 * noise(p, 0.9, 803)), -0.09, 0.035)
        else: r = r + 0.02 * np.round(np.sin(q[:, 1] * 2 * math.pi / 0.42))
        g = (q * np.stack([r, np.ones_like(r), r], 1)).reshape(len(ys), len(ts), 3)
        skin(mesh, "lime_sea" if layer == "lime" else layer, g, 2.2, lambda m: m * [1, 0, 1])
    for y, a in ((3.4, 2.4), (6.6, 2.9), (9.8, 2.2), (9.4, 5.0), (4.8, 5.4)):   # its narrow windows
        d = np.array([math.cos(a), 0, math.sin(a)])
        ax = np.array([np.cross(UP, d), UP, d])
        box(mesh, "dark", d * (radius(y) + 0.02) + UP * y, (0.5, 0.95, 0.12), ax)
        box(mesh, "block", d * (radius(y) + 0.06) + UP * (y - 0.55), (0.8, 0.14, 0.24), ax, rng=rng)
        box(mesh, "block", d * (radius(y) + 0.05) + UP * (y + 0.56), (0.76, 0.16, 0.2), ax, rng=rng)
    lighthouse_door(mesh, 1.92, radius, rng)
    lathe(mesh, "block", (0, height - 0.55, 0), [(1.4, 0), (1.52, 0.08), (1.55, 0.2), (1.42, 0.26)], 36, 1.0)
    for k in range(18):
        a = 2 * math.pi * k / 18
        d = np.array([math.cos(a), 0, math.sin(a)])
        box(mesh, "block", d * 1.62 + UP * (height - 0.08), (0.18, 0.42, 0.5), np.array([np.cross(UP, d), UP, d]), rng=rng)
    lathe(mesh, "block", (0, height + 0.12, 0), [(0, 0), (1.95, 0), (2.02, 0.05), (2.02, 0.2), (1.95, 0.24), (0, 0.24)], 40, 1.0)
    for k in range(20):   # the railing, broken off on the sea's side
        a = 2 * math.pi * k / 20
        if 1.0 < a < 1.9: continue
        d = np.array([math.cos(a), 0, math.sin(a)])
        lean = rng.normal(0, 0.05)
        tube(mesh, "iron", [d * 1.9 + UP * (height + 0.34), d * (1.9 + lean) + UP * (height + 1.2)], [0.022] * 2, 6, 0.3, 1)
        b = a + 2 * math.pi / 20
        if not 1.0 < b < 1.9:
            e = np.array([math.cos(b), 0, math.sin(b)])
            for y in (0.72, 1.18): tube(mesh, "iron", [d * 1.9 + UP * (height + y), e * 1.9 + UP * (height + y + rng.normal(0, 0.03))], [0.016] * 2, 5, 0.3, 1)
    lathe(mesh, "block_grey", (0, height + 0.3, 0), [(1.12, 0), (1.12, 0.75), (1.18, 0.8), (1.18, 0.92), (0.95, 0.92), (0.95, 0)], 24, 1.0)
    for k in range(8):   # the lantern room: its ribs, two of them gone, and what is left of the dome
        a = 2 * math.pi * (k + 0.5) / 8
        d = np.array([math.cos(a), 0, math.sin(a)])
        if k != 2: tube(mesh, "iron", [d * 1.06 + UP * (height + 1.2), d * 1.05 + UP * (height + 2.75)], [0.05] * 2, 6, 0.4, 1)
        if k not in (2, 3): tube(mesh, "iron", [d * 1.1 + UP * (height + 2.75), d * 0.85 + UP * (height + 3.3), d * 0.4 + UP * (height + 3.68), UP * (height + 3.8)], [0.05, 0.045, 0.04, 0.04], 6, 0.4, 1)
    lathe(mesh, "iron", (0, height + 2.7, 0), [(1.0, 0), (1.18, 0), (1.18, 0.1), (1.0, 0.1)], 28)
    g = np.array([[(r * math.cos(t), height + y, r * math.sin(t)) for t in np.linspace(2.9, 6.6, 20)] for r, y in ((1.14, 2.78), (0.9, 3.3), (0.42, 3.72), (0.05, 3.84))])
    skin(mesh, "iron", g, 1.0, UP, True)
    tube(mesh, "iron", [UP * (height + 3.75), np.array([0.05, height + 4.7, 0.02])], [0.04, 0.012], 6, 0.3, 1)
    for k in range(120):   # the ivy up its foot
        a, y = rng.normal(2.9, 0.6), 5.5 * rng.uniform() ** 1.5
        d = np.array([math.cos(a), 0, math.sin(a)])
        s = rng.uniform(0.6, 1.0)
        quad(leaves, "leaves", d * (radius(y) + 0.1) + UP * (y - 0.4), unit(UP + d * 0.25 + rng.normal(0, 0.2, 3)), unit(np.cross(UP, d)), s, s, lambda q, d=d: unit(d + UP * 0.4))
    wall(mesh, leaves, (-5.6, 1.6), (-1.7, 1.6), broken(2.0, (0.0, 0.5, 0.9)), 811, holes=((1.5, 2.4, -0.3, 2.0),), ivy=0.4)
    wall(mesh, leaves, (-5.35, 1.4), (-5.35, -1.6), broken(1.7, (0.0, 0.4, 1.0), (0.5, 0.4, 0.9)), 812, ivy=0.4)
    wall(mesh, leaves, (-5.6, -1.7), (-1.6, -1.7), broken(1.4, (1.0, 0.6, 1.2)), 813, ivy=0.4)
    return mesh, leaves


def rockfall():
    """The rockfall that closes a pass, 4.4 m across the way (x): great blocks bedded in the ground, the lesser ones in the hollows between them, each
    set down on what is under it; earth, and a torn trunk across."""
    mesh, rng = Mesh(), np.random.default_rng(821)
    grid = np.full((60, 90), -0.05)   # the top of what is already there (z, x: 0.1 m)

    def under(x, z, r):
        i0, i1 = int((z - r * 0.55 + 3) / 0.1), int((z + r * 0.55 + 3) / 0.1) + 1
        j0, j1 = int((x - r * 0.55 + 4.5) / 0.1), int((x + r * 0.55 + 4.5) / 0.1) + 1
        return slice(max(i0, 0), i1), slice(max(j0, 0), j1)
    y, x = np.mgrid[0:60, 0:90]
    X, Z = x * 0.1 - 4.5, y * 0.1 - 3.0
    g = 0.62 * np.sqrt(np.clip(1 - (X / 2.2) ** 2, 0, 1)) * np.exp(-(Z / 0.85) ** 2) - 0.16 - 0.5 * np.clip((np.abs(X) - 1.7) / 0.4, 0, 1)   # (its ends dive: the ground falls away beside the way)
    q = np.stack([X, g + 0.05 * noise(np.stack([X.ravel(), Z.ravel(), X.ravel() * 0], 1), 0.6, 822).reshape(g.shape), Z], 2)
    skin(mesh, "soil", q[14:47, 24:67], 1.2)
    grid = np.maximum(grid, q[..., 1])
    for i in range(150):
        big = i < 15
        k = rng.uniform(0.36, 0.62) if big else rng.uniform(0.13, 0.28) if i < 70 else rng.uniform(0.05, 0.12)
        reach = 0.42 if big else 0.7 if i < 70 else 1.0
        px, pz = rng.uniform(-2.0, 2.0) if not big else -1.95 + 0.28 * i + rng.normal(0, 0.1), rng.normal(0, reach)
        a = under(px, pz, k)
        foot = float(np.mean(grid[a])) if big else float(np.median(grid[a]))   # (it settles into the hollow it found)
        half = np.array([k * rng.uniform(0.9, 1.25), k * rng.uniform(0.62, 0.85), k * rng.uniform(0.8, 1.1)])
        cy = foot + half[1] * (0.55 if big else 0.62)
        rock(mesh, (px, cy, pz), half, rng, ("rock", "rock", "rock_warm")[rng.integers(3)], 7 if big else 4 if i < 70 else 2, rng.uniform(0, 3.1))
        d = ((X - px) / half[0]) ** 2 + ((Z - pz) / half[2]) ** 2
        grid = np.maximum(grid, np.where(d < 1, cy + half[1] * np.sqrt(np.clip(1 - d, 0, 1)) * 0.9, -9))
    lay = lambda px, pz: float(grid[min(max(int((pz + 3) / 0.1), 0), 59), min(max(int((px + 4.5) / 0.1), 0), 89)])
    a, b = np.array([-2.1, 0, 0.95]), np.array([1.5, 0, -0.35])
    pts = [a + (b - a) * t for t in np.linspace(0, 1, 9)]
    line = max(lay(p[0], p[2]) - (0.1 + 0.95 * t) for p, t in zip(pts, np.linspace(0, 1, 9)))
    fine_tube(mesh, "bark", [p + UP * (0.1 + 0.95 * t + line + 0.08) for p, t in zip(pts, np.linspace(0, 1, 9))], np.linspace(0.17, 0.11, 9), 14, 0.7, 823)
    return whole(mesh, 824, 0.05, 0.03, 0.6)


def palette(tex):
    """The village's materials, and those of its old metal."""
    def maps(name, color=(1, 1, 1)): return {**{k: f"{tex}/{name}_{k}.jpg" for k in ("albedo", "normal", "arm")}, "color": list(color)}

    mats = {"lime": {**maps("plaster", (1.0, 0.94, 0.84)), "albedo": f"{tex}/oldwall_albedo.jpg"}, "lime_sea": {**maps("plaster", (1.0, 0.95, 0.87)), "albedo": f"{tex}/seawall_albedo.jpg"}, "stone": maps("stone", (0.9, 0.88, 0.84)), "stone_grey": maps("stone", (0.68, 0.68, 0.68)), "stone_warm": maps("stone", (0.84, 0.74, 0.6)),
        "block": maps("sawn", (0.66, 0.64, 0.58)), "block_grey": maps("sawn", (0.54, 0.54, 0.51)), "block_warm": maps("sawn", (0.72, 0.64, 0.53)), "flag": maps("sawn", (0.72, 0.69, 0.62)), "flag_grey": maps("sawn", (0.58, 0.58, 0.55)),
        "flag_warm": maps("sawn", (0.76, 0.67, 0.55)), "old": maps("wood", (0.5, 0.42, 0.34)), "bark": maps("bark", (0.7, 0.64, 0.56)), "cut": maps("wood", (0.6, 0.5, 0.4)), "iron": maps("earth", (0.3, 0.24, 0.2)), "soil": maps("earth", (0.55, 0.43, 0.33)),
        "char": maps("plates", (0.12, 0.11, 0.11)), "ash": maps("earth", (0.85, 0.85, 0.88)), "moss": maps("moss", (1.0, 0.84, 0.66)), "rock": maps("cliff", (0.72, 0.7, 0.66)), "rock_warm": maps("cliff", (0.84, 0.74, 0.6)), "clay": maps("clay", (0.7, 0.66, 0.6)),
        "clay_dark": maps("clay", (0.5, 0.44, 0.4)), "dark": {"color": [0.012, 0.011, 0.01], "roughness": 0.35}, "leaf_0": {"color": [0.30, 0.13, 0.045]}, "leaf_1": {"color": [0.38, 0.21, 0.07]}, "leaf_2": {"color": [0.19, 0.085, 0.035]},
        "feather": {"color": [0.012, 0.013, 0.017], "roughness": 0.75}, "bill": {"color": [0.02, 0.02, 0.022], "roughness": 0.4}, "eye": {"color": [0.05, 0.03, 0.02], "roughness": 0.1}, **{k: maps("clay", v) for k, v in TILES.items()}}
    metal = {"rust": {**maps("brass", (0.95, 0.56, 0.28)), "metallic": 0.7}, "rust_dark": {**maps("brass", (0.6, 0.33, 0.17)), "metallic": 0.6}, "iron": mats["iron"]}
    return mats, metal


def build(out, tex):
    def card(name): return {"leaves": {"albedo": f"{tex}/card_{name}.png", "cutout": True}}

    def art(name): return {"mural": {"albedo": f"{tex}/{name}.png", "cutout": True}, "tally": {"albedo": f"{tex}/tally.png", "cutout": True}, "tally_new": {"albedo": f"{tex}/tally_new.png", "cutout": True}}
    mats, metal = palette(tex)
    glow = {"glass": {"color": [0.8, 0.42, 0.12], "roughness": 0.4, "emissive": [3.0, 1.25, 0.32]}}
    count = {}

    def save(name, mesh, materials=mats):
        if not mesh.parts: return
        mesh.save(out / f"{name}.gltf", materials)
        count[name] = mesh.triangles()
    mesh, leaves, picture_, dry = mural_wall()
    save("ruins_mural", mesh); save("ruins_mural_leaves", leaves, card("ivy")); save("ruins_mural_art", picture_, art("mural_0")); save("ruins_mural_dry", dry)
    for i in range(3):
        mesh, leaves, picture_, dry = house(610 + 5 * i, (5.0, 5.2, 4.6)[i], (4.0, 4.2, 3.6)[i], True)
        save(f"ruins_house_{i}", mesh); save(f"ruins_house_{i}_leaves", leaves, card("ivy")); save(f"ruins_house_{i}_art", picture_, art(f"mural_{i + 1}")); save(f"ruins_house_{i}_dry", dry)
    mesh, leaves, flowers = tall_house()
    save("ruins_tall", mesh); save("ruins_tall_leaves", leaves, card("ivy")); save("ruins_tall_wisteria", flowers, card("wisteria"))
    mesh, leaves, vine, iron = forge()
    save("ruins_forge", mesh); save("ruins_forge_leaves", leaves, card("ivy")); save("ruins_forge_vine", vine, card("vine")); save("ruins_forge_iron", iron)
    mesh, dry, green = fountain()
    save("ruins_fountain", mesh); save("ruins_fountain_dry", dry); save("ruins_fountain_leaves", green, card("fern"))
    save("ruins_square", square()); save("ruins_way", way()); save("ruins_bench", bench()); save("ruins_low_wall", low_wall()); save("ruins_pots", pots())
    mesh, glass = big_lantern()
    save("ruins_lantern", mesh); save("ruins_lantern_glass", glass, glow)
    for pose in ("seated", "fallen"):
        mesh, rust = old_automaton(pose)
        save(f"old_bot_{pose}", mesh)
        for part in rust.parts:
            one = Mesh()
            one.parts = {part: rust.parts[part]}
            save(f"old_bot_{pose}_{part}", one, metal)
    for i in range(2):
        mesh, marks = tally_stone(i)
        save(f"tally_{i}", mesh); save(f"tally_{i}_art", marks, art("mural_0"))
    save("tally_new", new_mark(), art("mural_0"))
    for part in ("whole", "body", "wing", "wing_left"): save("crow" if part == "whole" else f"crow_{part}", crow(part))
    mesh, leaves = lighthouse()
    save("ruin_lighthouse", mesh, {**mats, "lime": mats["lime_sea"]}); save("ruin_lighthouse_leaves", leaves, card("ivy"))
    save("rockfall", rockfall())
    return count
