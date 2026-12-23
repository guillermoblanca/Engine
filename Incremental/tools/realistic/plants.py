"""The plants of the realistic look, made here (no downloads): their card textures drawn leaf by leaf and their models as glTF."""
import math
import numpy as np
from PIL import Image, ImageDraw
from gltfio import Mesh

SIDE = 1024


# --------------------------------------------------------------------------------------------- the cards' textures
def box_blur(a, radius):
    for axis in (0, 1):
        pad = [(0, 0)] * a.ndim
        pad[axis] = (radius + 1, radius)
        c = np.cumsum(np.pad(a, pad, mode="edge").astype(np.float64), axis=axis)
        n = c.shape[axis]
        a = (np.take(c, range(2 * radius + 1, n), axis) - np.take(c, range(0, n - 2 * radius - 1), axis)) / (2 * radius + 1)
    return a


class Card:
    """A square picture drawn at twice its size; leaf() paints a tapered blade, the later over the earlier (so: from the back to the front)."""
    def __init__(self, seed):
        self.s = SIDE * 2
        self.im = Image.new("RGBA", (self.s, self.s), (0, 0, 0, 0))
        self.d = ImageDraw.Draw(self.im)
        self.r = np.random.default_rng(seed)

    def pt(self, p): return (p[0] * self.s, (1 - p[1]) * self.s)

    def leaf(self, at, angle, length, width, color, bend=0.0, belly=0.45):
        a, n = np.array(at, float), 7
        left, right = [], []
        for i in range(n + 1):
            t = i / n
            ang = angle + bend * t
            w = width * (math.sin(math.pi * min(1.0, t / (2 * belly)) / 1.0) if t < belly else math.cos(0.5 * math.pi * (t - belly) / (1 - belly))) * 0.5 if 0 < t < 1 else 0.0
            side = np.array([-math.sin(ang), math.cos(ang)]) * w
            left.append(self.pt(a + side)); right.append(self.pt(a - side))
            a = a + np.array([math.cos(ang), math.sin(ang)]) * length / n
        self.d.polygon(left + right[::-1], fill=tuple(int(np.clip(c, 0, 255)) for c in color) + (255,))
        light = tuple(int(np.clip(c * 1.22 + 6, 0, 255)) for c in color) + (255,)
        if width * self.s > 9: self.d.line([((l[0] + r[0]) / 2, (l[1] + r[1]) / 2) for l, r in zip(left, right)], fill=light, width=max(1, int(width * self.s * 0.07)))

    def stem(self, pts, w0, w1, color):
        for i in range(len(pts) - 1):
            w = w0 + (w1 - w0) * i / max(len(pts) - 2, 1)
            self.d.line([self.pt(pts[i]), self.pt(pts[i + 1])], fill=tuple(color) + (255,), width=max(2, int(w * self.s)))

    def save(self, path, solid=1.0):
        """`solid` under 1: the leaves' alpha is that, so in the small mips only what is thick with leaves passes the cutoff (fine needles stay a lace)."""
        im = self.im.resize((SIDE, SIDE), Image.LANCZOS)
        a = np.asarray(im).astype(np.float32)
        # the colour of the leaves spread under the empty texels, so the mips do not take a dark rim
        rgb, alpha = a[..., :3] * (a[..., 3:] / 255), a[..., 3]
        out, have = a[..., :3].copy(), alpha > 128
        for radius in (2, 6, 18, 60):
            num, den = box_blur(rgb, radius), box_blur(alpha / 255, radius)
            fill = ~have & (den > 0.01)
            out[fill] = (num / np.maximum(den, 1e-3)[..., None])[fill]
            have |= fill
        out[~have] = rgb.sum((0, 1)) / max(alpha.sum() / 255, 1)
        Image.fromarray(np.dstack([np.clip(out, 0, 255), alpha * solid]).astype(np.uint8), "RGBA").save(path)


def mix(a, b, t): return [x + (y - x) * t for x, y in zip(a, b)]


def twig(c, start, angle, length, steps, wander):
    pts, a = [np.array(start, float)], angle
    for _ in range(steps):
        a += c.r.normal(0, wander)
        pts.append(pts[-1] + np.array([math.cos(a), math.sin(a)]) * length / steps)
    return pts, a


def tuft_of(c, r, at, angle, size, tone, count=60, fan=1.25, width=0.0034):
    """The needles of a shoot's end: fine and straight, all round it, the front ones lighter; `tone` 0 (deep in the crown) .. 1 (in the sun)."""
    for i in range(count):
        t = i / count
        a = angle + fan * r.normal(0, 0.62)
        foot = np.array(at) - np.array([math.cos(angle), math.sin(angle)]) * size * r.uniform(0.0, 0.5)
        color = mix((30, 42, 20), (150, 158, 76), min(1.0, max(0.0, tone * 0.72 + 0.3 * t + r.uniform(-0.1, 0.12))))
        c.leaf(foot, a, size * r.uniform(0.7, 1.08), width, color, r.normal(0, 0.12), 0.3)


def pine_card(path):
    """A bough of an umbrella pine: a branch that forks into short shoots, each ending in a dense tuft of fine needles; sky between the tufts."""
    c, r = Card(1), np.random.default_rng(1)
    main, _ = twig(c, (0.5, 0.0), math.pi / 2, 0.5, 6, 0.05)
    c.stem(main, 0.016, 0.007, (84, 64, 48))
    tufts = []
    for ring, (count, reach, fan) in enumerate(((13, 0.40, 3.7), (9, 0.24, 3.2), (4, 0.08, 2.4))):
        for k in range(count):
            a = math.pi / 2 + ((k + 0.5) / count - 0.5) * fan + r.normal(0, 0.06)
            q = np.array([0.5, 0.45]) + np.array([math.cos(a), math.sin(a)]) * reach * r.uniform(0.86, 1.06)
            tufts.append((ring, q, a, r.uniform(0.10, 0.135)))
    for ring, q, a, size in tufts: c.stem([main[r.integers(2, 6)], (q + main[4]) / 2 + r.normal(0, 0.012, 2), q], 0.007, 0.0045, (88, 66, 46))
    for ring, q, a, size in tufts: tuft_of(c, r, q, a, size, 0.10 + 0.27 * ring + r.uniform(0, 0.25), 26, 0.95, 0.0052)
    c.save(path, 0.7)


def sapling_card(path):
    """A young pine from the side: a straight stem with whorls of upright shoots, long needles of a light green."""
    c, r = Card(6), np.random.default_rng(6)
    stem, _ = twig(c, (0.5, 0.0), math.pi / 2, 0.8, 8, 0.012)
    c.stem(stem, 0.016, 0.006, (104, 82, 52))
    tufts = [(stem[-1], math.pi / 2, 0.15)]
    for y, reach in ((0.22, 0.27), (0.38, 0.27), (0.54, 0.22), (0.66, 0.16), (0.76, 0.09)):
        for s in (-1, 1):
            for k in (0.45, 1.0):
                foot, q = np.array([0.5, y - 0.03]), np.array([0.5 + s * reach * k, y + 0.12 * k + r.normal(0, 0.012)])
                c.stem([foot, (foot + q) / 2 - [0, 0.015], q], 0.008, 0.005, (112, 92, 54))
                tufts.append((q, math.pi / 2 - s * 0.55 * k, 0.13))
        tufts.append((np.array([0.5, y + 0.04]), math.pi / 2, 0.12))
    for q, a, size in tufts: tuft_of(c, r, q, a, size, 0.62 + r.uniform(0, 0.25), 40, 0.95, 0.0052)
    c.save(path, 0.72)


def bark_plates(out, side=1024, seed=12):
    """The bark of an old pine: long plates, grey and rust, with deep dark furrows; the photo's grain over them. Repeats both ways."""
    r = np.random.default_rng(seed)
    nx, ny = 12, 5
    pts = np.array([((i + 0.5 * (j % 2) + r.uniform(-0.15, 1.15)) / nx % 1, (j + r.uniform(0.05, 0.95)) / ny) for j in range(ny) for i in range(nx)])
    v, u = np.mgrid[0:side, 0:side] / side
    u = u + 0.012 * np.sin(2 * math.pi * (3 * v + 2 * u)) + 0.006 * np.sin(2 * math.pi * (11 * v + 5 * u))
    v = v + 0.010 * np.sin(2 * math.pi * (7 * u + 2 * v))
    first, second, owner = np.full(u.shape, 9.0), np.full(u.shape, 9.0), np.zeros(u.shape, int)
    for i, (x, y) in enumerate(pts):
        dx, dy = np.abs(u - x), np.abs(v - y)
        d = np.hypot(np.minimum(dx, 1 - dx) * 1.0, np.minimum(dy, 1 - dy) * 0.27)
        closer = d < first
        second = np.where(closer, first, np.minimum(second, d))
        owner[closer] = i
        first = np.where(closer, d, first)
    edge = second - first
    fine = np.asarray(Image.open(out / "bark_albedo.jpg").convert("L").resize((side, side)), np.float32) / 255
    fine = np.clip(0.5 + (fine - box_blur(fine, 24)) * 2.2, 0, 1)   # (the photo's grain without its broad patches)
    plate = np.clip((edge + 0.018 * (fine - 0.5)) / 0.030, 0, 1)
    plate = plate * plate * (3 - 2 * plate)
    tone = r.uniform(0, 1, len(pts))[owner]
    layer = np.clip((edge - 0.05 - 0.03 * fine) / 0.02, 0, 1)   # (a plate is flakes laid one on another: its middle stands over its rim)
    base = np.array([0.50, 0.335, 0.235]) * (1 - tone[..., None]) + np.array([0.57, 0.445, 0.35]) * tone[..., None]
    rgb = base * (0.62 + 0.62 * fine[..., None]) * (0.88 + 0.16 * layer[..., None])
    rgb = np.array([0.25, 0.165, 0.12]) * (1 - plate[..., None]) + rgb * plate[..., None]
    Image.fromarray((np.clip(rgb, 0, 1) * 255).astype(np.uint8)).save(out / "plates_albedo.jpg", quality=92)
    h = plate * 5.0 + layer * 1.6 + fine * 2.2 + tone * plate * 1.2
    gx, gy = (np.roll(h, -1, 1) - np.roll(h, 1, 1)) / 2, (np.roll(h, -1, 0) - np.roll(h, 1, 0)) / 2
    n = np.dstack([-gx, gy, np.ones_like(h)])
    n /= np.linalg.norm(n, axis=2, keepdims=True)
    Image.fromarray(((n * 0.5 + 0.5) * 255).astype(np.uint8)).save(out / "plates_normal.jpg", quality=95)
    arm = np.dstack([0.45 + 0.55 * plate, np.full_like(plate, 0.97), np.zeros_like(plate)])
    Image.fromarray((np.clip(arm, 0, 1) * 255).astype(np.uint8)).save(out / "plates_arm.jpg", quality=92)


def leafy_card(path, seed, dark, light, leaf, width, twigs=9, per=26, back=None, flowers=None, spread=0.9, height=0.9):
    """A spray of upright twigs with paired leaves: olive, mastic, vine, vegetables; flowers: (colour, how many, size)."""
    c = Card(seed)
    order = np.argsort(c.r.uniform(size=twigs))
    for k in order:
        t = (k + 0.5) / twigs * 2 - 1
        pts, _ = twig(c, (0.5 + 0.08 * t, 0.0), math.pi / 2 - t * spread + c.r.normal(0, 0.08), height * c.r.uniform(0.72, 1.0) * (1 - 0.16 * abs(t)), 10, 0.07)
        depth = c.r.uniform(0, 1)
        c.stem(pts, 0.008, 0.003, (104, 88, 64))
        for i in range(per):
            u = 0.12 + 0.88 * (i + 0.5) / per
            j = min(int(u * 10), 9)
            p = pts[j] + (pts[j + 1] - pts[j]) * (u * 10 - j)
            d = pts[j + 1] - pts[j]
            a = math.atan2(d[1], d[0]) + (1 if i % 2 else -1) * c.r.uniform(0.35, 1.1)
            col = mix(dark, light, np.clip(0.55 * depth + 0.45 * c.r.uniform(), 0, 1))
            if back is not None and c.r.uniform() < 0.3: col = mix(back, light, 0.25)
            c.leaf(p, a, leaf * c.r.uniform(0.7, 1.15) * (1 - 0.35 * u), width * c.r.uniform(0.8, 1.1), col, c.r.normal(0, 0.25))
        if flowers:
            for _ in range(flowers[1]):
                j = c.r.integers(5, 11)
                p = pts[min(j, 10)] + c.r.normal(0, 0.02, 2)
                for q in range(5): c.leaf(p, q * 1.257 + c.r.uniform(), flowers[2], flowers[2] * 0.7, mix(flowers[0], (255, 244, 190), 0.25 * c.r.uniform()))
    c.save(path)


def cypress_card(path):
    c = Card(5)
    for layer in range(3):
        for _ in range(26):
            x = c.r.uniform(0.2, 0.8)
            pts, a = twig(c, (0.5 + (x - 0.5) * 0.6, c.r.uniform(0, 0.35)), math.pi / 2 + (0.5 - x) * 0.9, c.r.uniform(0.35, 0.6), 7, 0.08)
            for i in range(40):
                u = i / 40 * 6.99
                j = int(u)
                p = pts[j] + (pts[j + 1] - pts[j]) * (u - j)
                col = mix((26, 40, 22), (84, 104, 52), 0.25 * layer + 0.4 * c.r.uniform())
                c.leaf(p, a + (1 if i % 2 else -1) * c.r.uniform(0.3, 0.8), 0.045 * (1.1 - i / 60), 0.009, col)
    c.save(path)


def lavender_card(path):
    c = Card(6)
    for layer in range(2):
        for _ in range(60):
            c.leaf((c.r.uniform(0.3, 0.7), 0), math.pi / 2 + c.r.normal(0, 0.42), c.r.uniform(0.25, 0.5), 0.011, mix((70, 82, 58), (142, 152, 112), c.r.uniform()), c.r.normal(0, 0.2))
        for _ in range(22):
            x = c.r.normal(0, 1)
            pts, a = twig(c, (0.5 + 0.06 * x, 0), math.pi / 2 - 0.22 * x, c.r.uniform(0.66, 0.92), 8, 0.03)
            c.stem(pts, 0.004, 0.003, (112, 124, 84))
            for i in range(44):
                u = 5.4 + 2.55 * i / 44
                j = min(int(u), 7)
                p = pts[j] + (pts[j + 1] - pts[j]) * (u - j)
                col = mix((104, 88, 98), (180, 160, 166), np.clip(0.4 * layer + 0.6 * c.r.uniform(), 0, 1))
                c.leaf(p, a + (1 if i % 2 else -1) * c.r.uniform(0.3, 1.2), 0.024, 0.012, col)
    c.save(path)


def grass_card(path):
    c = Card(7)
    for layer in range(3):
        for _ in range(90):
            x = c.r.normal(0, 1)
            col = mix((104, 92, 44), (206, 180, 112), 0.25 * layer + 0.45 * c.r.uniform()) if c.r.uniform() < 0.65 else mix((66, 78, 34), (136, 142, 72), c.r.uniform())
            c.leaf((0.5 + 0.12 * x, 0), math.pi / 2 - 0.25 * x + c.r.normal(0, 0.1), c.r.uniform(0.35, 0.92), 0.0085, col, -0.35 * x + c.r.normal(0, 0.2), 0.2)
    c.save(path)


def ivy_card(path):
    c = Card(8)
    for layer in range(4):
        for _ in range(85):
            p = np.array([c.r.uniform(0.06, 0.94), c.r.uniform(0.05, 0.95)])
            if abs(p[0] - 0.5) > 0.44 * (0.55 + 0.45 * p[1]): continue   # (a curtain that narrows to its foot)
            col = mix((36, 48, 24), (104, 114, 54), 0.2 * layer + 0.35 * c.r.uniform())
            down = -math.pi / 2 + c.r.normal(0, 0.5)
            for q in (-0.75, 0.75, 0.0): c.leaf(p, down + q, 0.062 * (1.0 if q == 0 else 0.75), 0.036, col)
    c.save(path)


def cards(out):
    bark_plates(out)
    pine_card(out / "card_pine.png")
    sapling_card(out / "card_sapling.png")
    leafy_card(out / "card_olive.png", 2, (74, 84, 54), (156, 164, 118), 0.115, 0.019, 11, 24, back=(176, 182, 160))
    leafy_card(out / "card_mastic.png", 3, (40, 54, 24), (122, 134, 62), 0.075, 0.026, 13, 26)
    leafy_card(out / "card_broom.png", 4, (66, 78, 34), (130, 138, 62), 0.05, 0.010, 15, 22, flowers=((236, 184, 40), 13, 0.024), spread=0.7)
    leafy_card(out / "card_crop.png", 9, (46, 76, 26), (120, 156, 62), 0.2, 0.09, 8, 9, spread=1.1, height=0.75)
    cypress_card(out / "card_cypress.png")
    lavender_card(out / "card_lavender.png")
    grass_card(out / "card_grass.png")
    ivy_card(out / "card_ivy.png")


# --------------------------------------------------------------------------------------------- the models
def unit(v): return v / max(np.linalg.norm(v), 1e-9)


def tube(mesh, material, pts, radii, sides=9, tile=1.2, seed=0):
    """A bark tube along the points; the UVs in tiles of `tile` metres, a whole number of them round it."""
    pts = np.asarray(pts, float)
    side = unit(np.cross(unit(pts[1] - pts[0]), [0.31, 0.12, 0.94]))
    phase = np.random.default_rng(seed).uniform(0, 6.28, 3)
    p, n, uv, run = [], [], [], 0.0
    turns = max(1, round(2 * math.pi * radii[0] / tile))
    for i, c in enumerate(pts):
        d = unit(pts[min(i + 1, len(pts) - 1)] - pts[max(i - 1, 0)])
        side = unit(side - d * side.dot(d))
        up = np.cross(d, side)
        if i: run += np.linalg.norm(c - pts[i - 1])
        for k in range(sides + 1):
            a = 2 * math.pi * k / sides
            w = side * math.cos(a) + up * math.sin(a)
            r = radii[i] * (1 + 0.09 * math.sin(3 * a + phase[0]) + 0.05 * math.sin(5 * a + phase[1] + i))
            p.append(c + w * r); n.append(w); uv.append((turns * k / sides, -run / tile))
    idx = []
    for i in range(len(pts) - 1):
        for k in range(sides):
            a, b = i * (sides + 1) + k, (i + 1) * (sides + 1) + k
            idx += [a, a + 1, b, a + 1, b + 1, b]
    # (outward: the ring turns side -> up = d x side, so a, a + 1, b winds round the axis d)
    mesh.add(material, p, n, uv, idx)


def curve(a, b, sag, rng, steps=7, wander=0.05):
    """From a to b, leaving a along `sag` (a direction) and wandering a little."""
    a, b = np.asarray(a, float), np.asarray(b, float)
    length = np.linalg.norm(b - a)
    mid = a + unit(np.asarray(sag, float)) * length * 0.45
    out = []
    for i in range(steps + 1):
        t = i / steps
        q = (1 - t) ** 2 * a + 2 * t * (1 - t) * mid + t * t * b
        if 0 < i < steps: q = q + rng.normal(0, wander * length * 0.35, 3)
        out.append(q)
    return np.array(out)


def quad(mesh, material, base, up, right, w, h, normals):
    """A card standing on `base`: its foot in the middle of the bottom edge."""
    p = [base - right * w / 2, base + right * w / 2, base + right * w / 2 + up * h, base - right * w / 2 + up * h]
    mesh.add(material, p, [normals(q) for q in p], [(0, 1), (1, 1), (1, 0), (0, 0)], [0, 1, 2, 0, 2, 3])


def puff(mesh, material, centre, radius, flat, count, size, rng, crown, low=-0.25):
    """A clump of cards growing out of its middle; the normals lean out of the clump and of the crown, so it lights as a round mass."""
    for k in range(count):
        y = low + (1 - low) * (k + 0.5) / count
        a = 2.39996 * k + rng.uniform(0, 0.6)
        r = math.sqrt(max(1 - y * y, 0))
        d = unit(np.array([r * math.cos(a), y, r * math.sin(a)]) + rng.normal(0, 0.18, 3))
        at = centre + d * np.array([radius, radius * flat, radius]) * rng.uniform(0.25, 0.62)
        up = unit(d + np.array([0, 0.45, 0]) + rng.normal(0, 0.2, 3))
        right = unit(np.cross(up, rng.normal(0, 1, 3)))
        s = size * rng.uniform(0.8, 1.2)
        quad(mesh, material, at, up, right, s, s, lambda q: unit(unit(q - centre) * 0.55 + unit(q - crown) * 0.6 + np.array([0, 0.35, 0])))


def stone_pine(height, seed, clumps=30, cards_per=24, spread=0.62):
    """An umbrella pine: a bare plated trunk, limbs that rise and fork to a flat dome of needle clumps."""
    rng, wood, leaves = np.random.default_rng(seed), Mesh(), Mesh()
    lean = rng.normal(0, 0.05, 2) * height
    fork = np.array([lean[0], height * rng.uniform(0.46, 0.54), lean[1]])
    r0 = height * 0.031 + 0.05
    trunk = curve((0, -0.25, 0), fork, (rng.normal(0, 0.1), 1, rng.normal(0, 0.1)), rng, 9, 0.035)
    radii = [r0 * (1.32 if i == 0 else 1.0) * (1 - 0.32 * i / 9) for i in range(10)]
    tube(wood, "bark", trunk, radii, 12, 1.1, seed)
    crown_r, crown_h = height * spread, height * 0.17
    middle = np.array([lean[0], height * 0.80, lean[1]])
    limbs, ends = 7, []
    for i in range(clumps):
        rr = math.sqrt((i + 0.4) / clumps)
        a = 2.39996 * i + rng.normal(0, 0.22)
        out = rr * crown_r * rng.uniform(0.86, 1.05)
        ends.append(middle + np.array([out * math.cos(a), crown_h * (math.sqrt(max(1 - rr * rr * 0.93, 0)) - 0.25) + rng.normal(0, 0.05) * height * 0.4, out * math.sin(a)]))
    ends = np.array(ends)
    ang = np.arctan2(ends[:, 2] - middle[2], ends[:, 0] - middle[0])
    for k in range(limbs):
        mine = [e for e, a in zip(ends, ang) if int((a + math.pi) / (2 * math.pi) * limbs * 0.9999) == k]
        if not mine: continue
        goal = np.mean(mine, 0)
        start = trunk[-1] if k % 2 else trunk[-2] + (trunk[-1] - trunk[-2]) * rng.uniform(0.1, 0.9)
        knee = start + (goal - start) * 0.55 - np.array([0, 0.03 * height, 0])
        limb = curve(start, knee, (goal[0] - start[0], 0.55 * height * 0.4, goal[2] - start[2]), rng, 6, 0.09)
        rl = r0 * 0.44
        tube(wood, "bark", limb, [rl * (1 - 0.42 * i / 6) for i in range(7)], 8, 0.9, seed + k)
        for e in mine:
            branch = curve(limb[-1] if rng.uniform() < 0.6 else limb[-2], e - np.array([0, 0.12, 0]), limb[-1] - limb[-2], rng, 5, 0.1)
            tube(wood, "bark", branch, [rl * 0.5 * (1 - 0.8 * i / 5) for i in range(6)], 6, 0.7, seed + 31)
    size = height * 0.03 + 0.3
    for e in ends:
        puff(leaves, "needles", e, crown_r * 0.255, 0.55, cards_per, size, rng, middle - np.array([0, height * 0.3, 0]))
    return wood, leaves


def great_pine(height, seed, clumps=120, cards_per=24, spread=0.6, light=False):
    """An old umbrella pine: a trunk as thick as a man is wide on a flared foot, few heavy limbs that fork twice, and a broad crown of flat
    clumps in layers. `light`: the same tree for far off, its clumps fewer and larger."""
    rng, wood, leaves = np.random.default_rng(seed), Mesh(), Mesh()
    sides = 7 if light else 16
    r0 = 0.052 * height
    lean = rng.normal(0, 0.06, 2) * height
    fork = np.array([lean[0], height * rng.uniform(0.50, 0.56), lean[1]])
    trunk = curve((0, -0.5, 0), fork, (rng.normal(0, 0.16), 1, rng.normal(0, 0.16)), rng, 12, 0.03)
    radii = [r0 * ((1.75, 1.42, 1.18)[i] if i < 3 else 1.06 - 0.028 * i) for i in range(13)]
    tube(wood, "bark", trunk, radii, sides, 1.2, seed)
    for k in range(5):   # the roots
        a = 1.2566 * k + rng.normal(0, 0.25)
        d = np.array([math.cos(a), 0, math.sin(a)])
        if not light: tube(wood, "bark", curve(d * r0 * 0.75 + [0, 0.42, 0], d * r0 * rng.uniform(2.6, 3.6) - [0, 0.3, 0], d - np.array([0, 0.75, 0]), rng, 5, 0.05), [r0 * f for f in (0.42, 0.38, 0.3, 0.22, 0.14, 0.05)], 7, 1.1, seed + 40 + k)
    crown, middle = height * spread, np.array([lean[0], height * 0.80, lean[1]])
    ends = []
    for i in range(clumps):
        rr = math.sqrt((i + 0.4) / clumps)
        a = 2.39996 * i + rng.normal(0, 0.2)
        if math.sin(3.7 * a + 6.0 * rr + 1.9 * seed) < -0.72: continue   # (gaps the sun comes through to the ground)
        lump = 0.055 * math.sin(3 * a + seed) + 0.04 * math.sin(5 * a + 2 * seed)   # (the dome is not even: lobes with sky between them)
        out = crown * rr * rng.uniform(0.9, 1.06) * (1 + 1.6 * lump)
        layer = -0.10 * height * (i % 3 == 2) * (0.35 + 0.65 * rr)
        y = height * (0.175 * math.sqrt(max(1 - 0.95 * rr * rr, 0)) - 0.03 + lump * 0.6) + layer
        ends.append(middle + [out * math.cos(a), y + rng.normal(0, 0.012) * height, out * math.sin(a)])
    ends = np.array(ends)
    ang = np.arctan2(ends[:, 2] - middle[2], ends[:, 0] - middle[0]) + math.pi
    limbs = 5
    for k in range(limbs):
        mine = ends[(ang / (2 * math.pi) * limbs).astype(int).clip(0, limbs - 1) == k]
        goal = mine.mean(0)
        start = trunk[-1] if k % 2 else trunk[-2] + (trunk[-1] - trunk[-2]) * rng.uniform(0.0, 0.8)
        limb = curve(start, start + (goal - start) * 0.62 - [0, 0.035 * height, 0], (goal[0] - start[0], 0.16 * height, goal[2] - start[2]), rng, 7, 0.08)
        rl = r0 * rng.uniform(0.46, 0.56)
        tube(wood, "bark", limb, [rl * (1 - 0.4 * i / 7) for i in range(8)], 5 if light else 10, 0.95, seed + k)
        sub = np.arctan2(mine[:, 2] - limb[-1][2], mine[:, 0] - limb[-1][0])
        order = np.argsort(sub)
        for part in np.array_split(order, 4):
            hub = mine[part].mean(0) - [0, 0.045 * height, 0]
            arm = curve(limb[-1] if rng.uniform() < 0.5 else limb[-2], hub, limb[-1] - limb[-3], rng, 5, 0.1)
            tube(wood, "bark", arm, [rl * 0.5 * (1 - 0.55 * i / 5) for i in range(6)], 4 if light else 7, 0.9, seed + 9)
            if light: continue
            for e in mine[part]:
                tube(wood, "bark", curve(arm[-1] if rng.uniform() < 0.6 else arm[-3], e - [0, 0.1, 0], arm[-1] - arm[-3], rng, 4, 0.1), [rl * f for f in (0.2, 0.16, 0.12, 0.08, 0.03)], 4, 0.7, seed + 31)
    below = middle - np.array([0, height * 0.32, 0])
    for e in ends[:: 2 if light else 1]:
        puff(leaves, "needles", e, crown * (0.21 if light else 0.165), 0.55, 34 if light else 62, height * (0.082 if light else 0.056), rng, below, -0.2)
    return wood, leaves


def olive_tree(height, seed):
    rng, wood, leaves = np.random.default_rng(seed), Mesh(), Mesh()
    middle = np.array([0, height * 0.64, 0])
    trunk = curve((0, -0.2, 0), (rng.normal(0, 0.12), height * 0.33, rng.normal(0, 0.12)), (0.35, 1, 0.1), rng, 6, 0.16)
    tube(wood, "bark", trunk, [0.24 * (1.45 if i == 0 else 1.05 - 0.05 * i) for i in range(7)], 11, 0.8, seed)
    for i in range(22):
        y = -0.55 + 1.5 * (i + 0.5) / 22
        a, r = 2.39996 * i, math.sqrt(max(1 - y * y * 0.8, 0.1))
        e = middle + np.array([r * math.cos(a) * height * 0.40, y * height * 0.27, r * math.sin(a) * height * 0.40]) * rng.uniform(0.8, 1.05)
        if i % 2 == 0: tube(wood, "bark", curve(trunk[-1], e, (e[0], height * 0.3, e[2]), rng, 5, 0.12), [0.10 * (1 - 0.8 * k / 5) for k in range(6)], 6, 0.6, seed + i)
        puff(leaves, "leaves", e, height * 0.17, 0.9, 15, 0.62, rng, middle, -0.8)
    return wood, leaves


def cypress_tree(height, seed):
    rng, wood, leaves = np.random.default_rng(seed), Mesh(), Mesh()
    tube(wood, "bark", [(0, -0.2, 0), (0, height * 0.3, 0), (0, height * 0.9, 0)], [0.13, 0.1, 0.02], 8, 0.6, seed)
    rows = int(height * 7)
    for i in range(rows):
        t = (i + 0.5) / rows
        y = 0.25 + (height - 0.55) * t
        r = height * 0.098 * (math.sin(math.pi * min(1, (t + 0.12) * 0.86)) ** 0.7) * (1 - 0.35 * t)
        for k in range(6):
            a = 2.39996 * (i * 6 + k) + rng.normal(0, 0.2)
            d = np.array([math.cos(a), 0, math.sin(a)])
            up = unit(d * 0.3 + np.array([0, 1, 0]) + rng.normal(0, 0.08, 3))
            right = unit(np.cross(up, d) + d * rng.normal(0, 0.5))
            quad(leaves, "leaves", d * r * 0.62 + np.array([0, y, 0]), up, right, 0.46, 0.62, lambda q, d=d: unit(d + np.array([0, 0.3, 0])))
    return wood, leaves


def bush(radius, height, seed, count, size):
    """A low plant without a trunk: clumps on the ground."""
    rng, leaves = np.random.default_rng(seed), Mesh()
    for i in range(count):
        y = (i + 0.3) / count
        a = 2.39996 * i + rng.normal(0, 0.3)
        r = math.sqrt(max(1 - y * y, 0))
        d = unit(np.array([r * math.cos(a), y * 0.9 + 0.12, r * math.sin(a)]))
        at = np.array([d[0] * radius * 0.45 * rng.uniform(0.3, 1), max(y * height * 0.42 - 0.05, -0.05), d[2] * radius * 0.45 * rng.uniform(0.3, 1)])
        up = unit(d + np.array([0, 0.7, 0]))
        s = size * rng.uniform(0.85, 1.15)
        quad(leaves, "leaves", at, up, unit(np.cross(up, rng.normal(0, 1, 3))), s, s, lambda q: unit(q * np.array([1, 0.8, 1]) + np.array([0, 0.45 * height, 0])))
    return leaves


def tuft(seed, count, w, h, reach):
    """Upright cards round a foot: lavender, grass, crops."""
    rng, leaves = np.random.default_rng(seed), Mesh()
    for i in range(count):
        a = 2.39996 * i + rng.normal(0, 0.2)
        d = np.array([math.cos(a), 0, math.sin(a)])
        up = unit(np.array([0, 1, 0]) + d * rng.uniform(0.05, 0.4))
        right = unit(np.cross(up, d) + d * rng.normal(0, 0.45))
        k = rng.uniform(0.8, 1.15)
        quad(leaves, "leaves", d * reach * rng.uniform(0.1, 1) + np.array([0, -0.03, 0]), up, right, w * k, h * k, lambda q, d=d: unit(d * 0.35 + np.array([0, 1, 0])))
    return leaves


def ivy(seed, width=1.5, drop=1.7):
    """A curtain hanging from the origin down a wall that faces +z."""
    rng, leaves = np.random.default_rng(seed), Mesh()
    for i in range(7):
        x = (i / 6 - 0.5) * width
        s = rng.uniform(0.8, 1.15)
        up = unit(np.array([rng.normal(0, 0.08), 1, rng.uniform(-0.3, -0.1)]))
        right = unit(np.cross(up, [rng.normal(0, 0.3), 0, 1.0]))
        quad(leaves, "leaves", np.array([x, -drop * s * 0.94, 0.12 + rng.uniform(0, 0.16)]), up, right, 0.95 * s, drop * s, lambda q: unit(np.array([rng.normal(0, 0.2), 0.45, 1.0])))
    return leaves


def models(out, tex):
    """Every plant's .gltf. The crowns are apart from the trunks: each is one part of the element with its own visuals material."""
    def card(name): return {"albedo": f"{tex}/card_{name}.png", "cutout": True}
    plates = {"bark": {k: f"{tex}/plates_{k}.jpg" for k in ("albedo", "normal", "arm")}}
    bark = {"bark": {k: f"{tex}/bark_{k}.jpg" for k in ("albedo", "normal", "arm")}}
    done = {}

    def tree(name, made, leaf, card_name):
        wood, leaves = made
        wood.save(out / f"{name}_wood.gltf", plates if card_name == "pine" else bark)
        leaves.save(out / f"{name}_leaves.gltf", {leaf: card(card_name)})
        done[name] = wood.triangles() + leaves.triangles()
    for v in range(3):
        tree(f"pine_{v}", stone_pine(8.6, 11 + v, 36, 66, 0.44), "needles", "pine")
        tree(f"pine_big_{v}", great_pine(11.0, 21 + v), "needles", "pine")
        tree(f"pine_big_{v}_far", great_pine(11.0, 21 + v, light=True), "needles", "pine")
        tree(f"olive_{v}", olive_tree(3.6, 41 + v), "leaves", "olive")
    tree("cypress_0", cypress_tree(6.1, 51), "leaves", "cypress")
    small = {"mastic": bush(1.0, 1.1, 61, 46, 0.8), "mastic_big": bush(1.7, 1.9, 62, 90, 1.05), "broom": bush(0.8, 1.0, 63, 34, 0.75), "lavender": tuft(64, 12, 0.7, 0.72, 0.22),
        "drygrass": tuft(65, 8, 0.62, 0.55, 0.18), "crop": tuft(66, 9, 0.5, 0.45, 0.14), "ivy": ivy(67)}
    for name, m in small.items():
        m.save(out / f"{name}.gltf", {"leaves": card({"mastic_big": "mastic", "drygrass": "grass"}.get(name, name))})
        done[name] = m.triangles()
    return done
