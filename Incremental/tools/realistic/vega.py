"""The vega and the stream: the kitchen garden (its beds and crops, the cistern under the cliff and the channel that waters them, the tool hut, vines,
orange trees, hives, the scarecrow, the clay pit), the stone bridge, the plants of the banks, and the water saw over the fall. Metres, y up, the front
toward +z."""
import math
import numpy as np
from gltfio import Mesh
from house import TILES, UP, barrel, box, lathe, masonry, pole
from mine import ball, basket, cask, crate, noise, sheet, timber, tool
from plants import Card, bush, leafy_card, mix, olive_tree, quad, tube, twig, unit
from props import stone


# ------------------------------------------------------------------------------------------------ the cards
def reed_card(path):
    """Reeds of a bank: long blades that bend at the tip, a few brown heads over them."""
    c = Card(31)
    for layer in range(3):
        for _ in range(34):
            x = c.r.normal(0, 1)
            col = mix((44, 66, 26), (134, 152, 74), 0.25 * layer + 0.4 * c.r.uniform()) if c.r.uniform() < 0.85 else (170, 150, 92)
            c.leaf((0.5 + 0.13 * x, 0), math.pi / 2 - 0.16 * x + c.r.normal(0, 0.06), c.r.uniform(0.5, 0.95), 0.021, col, -0.3 * x + c.r.normal(0, 0.3), 0.3)
    for _ in range(6):
        x = c.r.normal(0, 1)
        pts, a = twig(c, (0.5 + 0.12 * x, 0), math.pi / 2 - 0.1 * x, c.r.uniform(0.7, 0.88), 6, 0.02)
        c.stem(pts, 0.005, 0.004, (120, 128, 74))
        c.leaf(pts[-1] - [0, 0.02], a, 0.11, 0.026, (92, 60, 34), 0.0, 0.5)
    c.save(path)


def fern_card(path):
    """Fronds that arch out of a foot, each with its rows of leaflets."""
    c = Card(32)
    for k in c.r.permutation(13):
        t = (k + 0.5) / 13 * 2 - 1
        pts, a = [np.array([0.5 + 0.03 * t, 0.0])], math.pi / 2 - 0.55 * t
        for _ in range(14):
            a -= 0.085 * t
            pts.append(pts[-1] + np.array([math.cos(a), math.sin(a)]) * c.r.uniform(0.86, 1.0) * 0.068)
        tone = c.r.uniform()
        c.stem(pts, 0.006, 0.003, (92, 96, 48))
        for i in range(54):
            u = 1.2 + 12.7 * i / 54
            j = int(u)
            p, d = pts[j] + (pts[j + 1] - pts[j]) * (u - j), pts[j + 1] - pts[j]
            long = 0.115 * math.sin(math.pi * min(1.0, 0.16 + 0.9 * (i + 1) / 55)) + 0.008
            c.leaf(p, math.atan2(d[1], d[0]) + (1 if i % 2 else -1) * 1.15, long, 0.019, mix((38, 62, 22), (132, 158, 66), np.clip(0.65 * tone + 0.35 * c.r.uniform(), 0, 1)), 0.0, 0.3)
    c.save(path)


def cabbage_leaf(path, side=512):
    """The skin of a cabbage leaf, tiling: pale veins that branch over a blistered green."""
    from PIL import Image
    y, x = np.mgrid[0:side, 0:side] / side
    w = 0.02 * np.sin(6.2832 * 3 * y) + 0.012 * np.sin(6.2832 * (5 * y + 2 * x))
    main = np.exp(-((np.abs(((x + w) * 2 + 0.5) % 1 - 0.5)) / 0.035) ** 2)
    side_ = np.exp(-((np.abs((y * 6 + 2.4 * np.abs((x * 2 + 0.5) % 1 - 0.5) + 6 * w + 0.5) % 1 - 0.5)) / 0.085) ** 2)
    fine = 0.5 + 0.5 * np.sin(6.2832 * (17 * x + 3 * np.sin(6.2832 * 2 * y))) * np.sin(6.2832 * (19 * y + 2 * np.sin(6.2832 * 3 * x)))
    v = np.clip(main + 0.6 * side_, 0, 1)[..., None]
    a = np.array([92, 118, 58]) * (0.72 + 0.36 * fine[..., None]) * (1 - v) + np.array([176, 190, 128]) * v
    Image.fromarray(np.clip(a, 0, 255).astype(np.uint8)).save(path, quality=92)


def cards(out):
    cabbage_leaf(out / "cabbage.jpg")
    reed_card(out / "card_reed.png")
    fern_card(out / "card_fern.png")
    leafy_card(out / "card_orange.png", 33, (28, 50, 20), (104, 134, 48), 0.13, 0.052, 10, 20)
    leafy_card(out / "card_vine.png", 34, (58, 84, 30), (150, 172, 74), 0.17, 0.125, 7, 9, spread=1.1, height=0.8)
    leafy_card(out / "card_tomato.png", 35, (42, 66, 26), (118, 146, 62), 0.13, 0.055, 10, 15, spread=0.9, height=0.9)
    leafy_card(out / "card_dry_crop.png", 36, (112, 98, 42), (196, 176, 88), 0.15, 0.065, 8, 9, spread=1.2, height=0.7)


# ----------------------------------------------------------------------------------------------- the garden
def card_at(leaves, at, d, size, rng, lean=0.5, material="leaves"):
    """A card growing from `at` toward `d` and up."""
    up = unit(np.asarray(d, float) + UP * lean + rng.normal(0, 0.15, 3))
    quad(leaves, material, np.asarray(at, float), up, unit(np.cross(up, rng.normal(0, 1, 3))), size, size, lambda q: unit(np.asarray(d, float) * 0.5 + UP + rng.normal(0, 0.15, 3)))


def ridges(mesh, long, deep, height, rows, seed, material="soil", base=0.0):
    """Tilled earth: furrows along x, cloddy."""
    x, z = np.meshgrid(np.linspace(-long / 2, long / 2, int(long / 0.05)), np.linspace(deep / 2, -deep / 2, int(deep / 0.035)))
    p = np.stack([x, np.zeros_like(x), z], 2)
    edge = np.clip(np.minimum(long / 2 - np.abs(x), deep / 2 - np.abs(z)) / 0.08, 0, 1)
    clods = noise(p.reshape(-1, 3), 0.09, seed).reshape(x.shape) * 0.018 + noise(p.reshape(-1, 3), 0.3, seed + 1).reshape(x.shape) * 0.012
    p[..., 1] = base + (height * (0.5 - 0.5 * np.cos(2 * math.pi * rows * (z / deep + 0.5))) + clods) * edge
    sheet(mesh, material, p, 1.0)


def bed():
    """A garden bed, 2.4 x 1.2: an edging of field stones two courses high round three furrows of dark earth (the crop is drawn on it)."""
    mesh, rng = Mesh(), np.random.default_rng(301)
    for course in range(2):
        for side, long, turn in ((0, 2.4, 0.0), (1, 1.2, math.pi / 2), (2, 2.4, 0.0), (3, 1.2, math.pi / 2)):
            at = -long / 2 + rng.uniform(-0.03, 0.05)
            while at < long / 2 - 0.04:
                w = min(rng.uniform(0.17, 0.36), long / 2 - at + 0.03)
                q = (at + w / 2, (0.53 if side == 0 else -0.53)) if side in (0, 2) else ((1.12 if side == 1 else -1.12), at + w / 2)
                stone(mesh, np.array([q[0], 0.055 + 0.15 * course + rng.normal(0, 0.008), q[1]]), np.array([w / 2 * 1.02, 0.085, 0.1 - 0.015 * course]), rng, turn, 3)
                at += w
    ridges(mesh, 2.1, 0.94, 0.05, 3, 302, base=0.27)
    return mesh


SPOTS = [(x, z) for z in (-0.3, 0.0, 0.3) for x in (-0.75, -0.25, 0.25, 0.75)]


def crop(kind, stage):
    """Twelve plants of a bed: kind tomato, potato or bean; stage 0 a sprout, 1 the bush, 2 ripe. The places of inc_crop_*."""
    mesh, leaves, rng = Mesh(), Mesh(), np.random.default_rng(310 + 10 * ("tomato", "potato", "bean").index(kind) + stage)
    ground, tall = 0.31, {"tomato": 0.62, "potato": 0.3, "bean": 0.85}[kind]
    material = "dry" if kind == "potato" and stage == 2 else "leaves"
    for x, z in SPOTS:
        foot = np.array([x + rng.normal(0, 0.03), ground, z + rng.normal(0, 0.02)])
        if stage == 0:
            for k in range(3): card_at(leaves, foot - UP * 0.01, [math.cos(2.1 * k), 0, math.sin(2.1 * k)], 0.17, rng, 1.2)
            continue
        if kind == "tomato":
            pole(mesh, foot - UP * 0.1, foot + [rng.normal(0, 0.03), 0.85, rng.normal(0, 0.03)], 0.011, int(rng.integers(900)), 0.6, 5, "cane")
        elif kind == "bean":
            top = np.array([x, ground + 1.15, 0.0]) if abs(z) > 0.1 else foot + UP * 1.05
            pole(mesh, foot - UP * 0.1, top, 0.010, int(rng.integers(900)), 0.6, 5, "cane")
        for k in range({"tomato": 13, "potato": 9, "bean": 13}[kind]):
            t, a = (k + 0.4) / 13, 2.4 * k + rng.uniform()
            d = np.array([math.cos(a), 0, math.sin(a)])
            y = tall * (t if kind != "potato" else 0.25 * t)
            lean = foot + UP * y + (np.array([0, 0, -z * y / 1.15]) if kind == "bean" else 0)
            card_at(leaves, lean + d * 0.02, d, {"tomato": 0.36, "potato": 0.38, "bean": 0.33}[kind] * rng.uniform(0.8, 1.15) * (1.1 - 0.35 * t), rng, 0.75 if kind != "potato" else 0.55, material)
        if stage == 1 and kind == "potato":
            for k in range(3): ball(mesh, "blossom", foot + [rng.normal(0, 0.09), 0.3 + rng.uniform(0, 0.05), rng.normal(0, 0.07)], 0.014, 0.7, 6)
        if stage < 2: continue
        if kind == "tomato":
            for k in range(7):
                a = 2.4 * k + rng.uniform()
                ball(mesh, "tomato" if rng.uniform() < 0.8 else "tomato_green", foot + [0.13 * math.cos(a), 0.1 + 0.075 * k, 0.12 * math.sin(a)], rng.uniform(0.032, 0.046), 0.86, 10)
        elif kind == "potato":
            for k in range(5):
                a = 2.4 * k + rng.uniform()
                ball(mesh, "potato", foot + [0.15 * math.cos(a), 0.015, 0.1 * math.sin(a)], rng.uniform(0.032, 0.052), 0.75, 9)
        else:
            for k in range(8):
                a = 2.4 * k + rng.uniform()
                q = foot + [0.12 * math.cos(a), 0.2 + 0.08 * k, 0.1 * math.sin(a) - z * 0.3]
                tube(mesh, "pod", [q, q + [0.008, -0.05, 0.004], q + [0.012, -0.1, 0.01], q + [0.01, -0.14, 0.02]], [0.006, 0.013, 0.013, 0.004], 6, 0.3, k)
    return mesh, leaves


def cabbages(seed=341, long=3.0):
    """A strip of tilled earth with cabbages in two rows: their outer leaves open, the heart closed."""
    mesh, rng = Mesh(), np.random.default_rng(seed)
    ridges(mesh, long, 1.05, 0.09, 2, seed)
    for z in (-0.26, 0.26):
        for i in range(int(long / 0.5)):
            c = np.array([-long / 2 + 0.25 + 0.5 * i + rng.normal(0, 0.03), 0.09, z + rng.normal(0, 0.025)])
            size, tone = rng.uniform(0.85, 1.15), "cabbage" if rng.uniform() < 0.75 else "cabbage_blue"
            for ring, (count, reach, lift, w) in enumerate(((7, 0.26, 0.55, 0.2), (6, 0.19, 1.05, 0.17), (4, 0.11, 1.5, 0.13))):
                for k in range(count):
                    a = 6.2832 * k / count + 0.6 * ring + rng.normal(0, 0.12)
                    d, s = np.array([math.cos(a), 0, math.sin(a)]), np.array([-math.sin(a), 0, math.cos(a)])
                    g = np.zeros((7, 9, 3))
                    for r, v in enumerate(np.linspace(0, 1, 7)):
                        ang = lift - 1.0 * v * (1.0 if ring == 0 else 0.45)   # (the outer ones fall open)
                        spine = c + (d * math.cos(ang) + UP * math.sin(ang)) * reach * v * size + d * 0.03
                        wide = w * size * math.sin(math.pi * min(1.0, 0.13 + 0.78 * v)) ** 0.7
                        for q, u in enumerate(np.linspace(-1, 1, 9)):
                            g[r, q] = spine + s * wide * u * 0.62 + (UP * 0.35 - d * 0.55) * (0.10 * u * u * size * (1 if ring else 0.5)) + UP * 0.012 * math.sin(9 * u + 5 * v + k) * v
                    sheet(mesh, tone, g, 0.35)
                    sheet(mesh, tone, g[:, ::-1] - UP * 0.002, 0.35)
            ball(mesh, tone, c + UP * 0.1 * size, 0.09 * size, 0.92, 12)
    return mesh


def vines(long=3.0, seed=351):
    """A stretch of a vine row along x: a post at each end, two wires, three old stocks, the leaves along the wires and the grapes under them."""
    mesh, leaves, rng = Mesh(), Mesh(), np.random.default_rng(seed)
    for x in (-long / 2, long / 2): pole(mesh, (x, -0.4, 0), (x + rng.normal(0, 0.03), 1.55, rng.normal(0, 0.02)), 0.045, seed + int(x * 10), 0.3, 8)
    for y in (0.75, 1.3): pole(mesh, (-long / 2, y, 0), (long / 2, y + rng.normal(0, 0.02), 0), 0.004, seed + 7, 0.6, 4, "iron")
    for i in range(3):
        x = (i - 1) * long / 3
        pts = [np.array([x + rng.normal(0, 0.035), y, rng.normal(0, 0.035)]) for y in (-0.15, 0.12, 0.3, 0.5, 0.68, 0.78)]
        tube(mesh, "bark", pts, [0.06, 0.05, 0.042, 0.045, 0.04, 0.035], 8, 0.35, i)
        for s in (-1, 1): tube(mesh, "bark", [pts[-1], pts[-1] + [0.2 * s, 0.04, 0.02], pts[-1] + [0.48 * s, 0.0, 0.0]], [0.03, 0.022, 0.012], 6, 0.35, 2 * i + s + 1)
        for s in (-1, 1):
            at = np.array([x + s * rng.uniform(0.12, 0.36), 0.66, 0.1 * rng.choice([-1, 1])])
            for k in range(26):   # (a bunch: wide at the shoulder, one grape at its tip)
                t = (k / 26) ** 0.8
                r = 0.05 * (1 - t) + 0.006
                a = 2.4 * k
                ball(mesh, "grape", at + [r * math.cos(a), -0.17 * t, r * math.sin(a)], 0.0145, 1.0, 7)
    for _ in range(int(34 * long)):
        x, y = rng.uniform(-long / 2 - 0.1, long / 2 + 0.1), rng.choice([rng.uniform(0.7, 0.95), rng.uniform(1.0, 1.42)], p=(0.4, 0.6))
        d = np.array([rng.normal(0, 0.6), 0, rng.choice([-1, 1])])
        card_at(leaves, (x, y, 0), unit(d), rng.uniform(0.3, 0.46), rng, rng.uniform(-0.2, 0.9))
    return mesh, leaves


def orange_tree(seed):
    """A round glossy crown to the ground's edge, hung with oranges."""
    wood, leaves = olive_tree(3.1, seed)
    rng, fruit = np.random.default_rng(seed + 1), wood
    middle = np.array([0, 3.1 * 0.64, 0])
    for i in range(64):
        y = -0.75 + 1.55 * (i + 0.5) / 64
        a, r = 2.39996 * i, math.sqrt(max(1 - y * y * 0.8, 0.1))
        ball(fruit, "orange", middle + np.array([r * math.cos(a), y * 0.72, r * math.sin(a)]) * 3.1 * 0.5 * rng.uniform(0.86, 1.03), rng.uniform(0.036, 0.046), 0.95, 9)
    return wood, leaves


def fallen_oranges():
    mesh, rng = Mesh(), np.random.default_rng(365)
    for i in range(9):
        a, r = 2.4 * i, rng.uniform(0.4, 1.3)
        ball(mesh, "orange", (r * math.cos(a), 0.03, r * math.sin(a)), rng.uniform(0.036, 0.045), 0.95, 10)
    return mesh


def cistern():
    """The cistern against the cliff (toward -z): 3.4 x 2.0 m of rough masonry capped with slabs, brim full; a hollowed log brings the spring's water to
    it from the rock, and a notch in its front lets it out to the channel."""
    mesh, water, leaves, rng = Mesh(), Mesh(), Mesh(), np.random.default_rng(371)

    def level(t): return 0.72
    masonry(mesh, (-1.7, 0.85), (1.7, 0.85), lambda t: 0.72 if abs(t - 0.5) > 0.045 else 0.5, rng, 0.36)
    for x in (-1.6, 1.6): masonry(mesh, (x, -1.0), (x, 0.8), level, rng, 0.36)
    masonry(mesh, (-1.7, -1.0), (1.7, -1.0), lambda t: 1.25 + 0.12 * math.sin(17 * t), rng, 0.4)
    for x in np.arange(-1.55, 1.7, 0.44):
        if abs(x) > 0.2: stone(mesh, np.array([x, 0.79, 0.86]), np.array([0.225, 0.045, 0.24]), rng, 0, 3, 1.6)
    for s in (-1, 1):
        for z in np.arange(-0.65, 0.7, 0.42): stone(mesh, np.array([1.6 * s, 0.79, z]), np.array([0.24, 0.045, 0.215]), rng, 0, 3, 1.6)
    x, z = np.meshgrid(np.linspace(-1.46, 1.46, 40), np.linspace(0.7, -0.86, 24))
    r = np.hypot(x - 0.55, z + 0.25)
    sheet(water, "water", np.stack([x, 0.63 + 0.010 * np.sin(r * 24) * np.exp(-r * 1.7), z], 2), 1.0)
    # the log spout and its thread of water
    a, b = np.array([0.55, 1.62, -1.5]), np.array([0.55, 1.42, -0.42])
    half = [np.array([[*(a + (b - a) * t + [math.cos(q) * w, -math.sin(q) * w * 0.9, 0])] for q in np.linspace(0, math.pi, 9)]) for t in np.linspace(0, 1, 8) for w in (0.13,)]
    sheet(mesh, "wet", np.array(half), 0.7)
    sheet(mesh, "wet", np.array([[*(np.array(h) * 1.0 + (np.array(h) - h.mean(0)) * -0.22)] for h in half])[:, ::-1], 0.7)
    for s in (-1, 1): timber(mesh, (0.55 + 0.2 * s, 0.7, -0.78), (0.55 + 0.06 * s, 1.44, -0.72), 0.06, 0.06, rng, (0, 0, 1))
    p = np.array([[a + (b - a) * t + [0.085 * s, -0.03 + 0.006 * math.sin(30 * t), 0] for t in np.linspace(0, 1, 16)] for s in (1, -1)])
    sheet(water, "water", p[::-1], 1.0)
    for k, x0 in enumerate((-0.05, -0.01, 0.035)):
        strand = [[b + [x0 * (1 + 0.3 * t) + s * 0.02 * (1 - 0.3 * t) + 0.006 * math.sin(11 * t + k), -0.03 - 0.79 * t * t, 0.02 + 0.3 * t] for t in np.linspace(0, 1, 14)] for s in (1, -1)]
        sheet(water, "foam", np.array(strand), 0.5)
        sheet(water, "foam", np.array(strand)[::-1], 0.5)
    for _ in range(26):
        t = rng.uniform(-1.6, 1.6)
        card_at(leaves, (t, 1.0 + rng.uniform(0, 0.25), -0.86), (0, 0, 1), rng.uniform(0.3, 0.5), rng, rng.uniform(-0.6, 0.3))
    return mesh, water, leaves


def channel(long=3.0, seed=381):
    """A stretch of the watering channel along x: two lines of field stones and the water between them, its top a hand over the ground."""
    mesh, water, rng = Mesh(), Mesh(), np.random.default_rng(seed)
    for s in (-1, 1):
        x = -long / 2 + rng.uniform(-0.04, 0.02)
        while x < long / 2 - 0.05:
            w = rng.uniform(0.16, 0.38)
            stone(mesh, np.array([x + w / 2, 0.02 + rng.normal(0, 0.012), 0.27 * s + rng.normal(0, 0.012)]), np.array([w / 2, 0.105, 0.085]), rng, 0, 3)
            x += w
    for x in np.arange(-long / 2 + 0.1, long / 2, 0.2): stone(mesh, np.array([x, -0.07, rng.normal(0, 0.05)]), np.array([0.12, 0.05, 0.2]), rng, 0, 2)
    x = np.linspace(-long / 2 - 0.02, long / 2 + 0.02, 50)
    g = np.array([[(q, 0.07 + 0.006 * math.sin(9 * q + 3 * s) + 0.004 * math.sin(23 * q), 0.215 * s) for q in x] for s in (1, 0, -1)])
    sheet(water, "water", g, 1.0)
    return mesh, water


def tilled(seed=386):
    """A strip of earth ready for what climbs or is still to come up: 3 x 1.05 m."""
    mesh = Mesh()
    ridges(mesh, 3.0, 1.05, 0.09, 2, seed)
    return mesh


def hut():
    """The tool hut, 3.2 x 2.5 m: rough masonry with corners of dressed stone, one slope of old tiles on round rafters that falls toward the front, a
    plank door ajar, tools leant beside it and a vine over a corner."""
    mesh, leaves, rng = Mesh(), Mesh(), np.random.default_rng(391)
    w, d, low, high = 1.6, 1.25, 1.95, 2.75
    masonry(mesh, (-w, d), (-0.62, d), lambda t: low, rng, 0.42)
    masonry(mesh, (0.42, d), (w, d), lambda t: low, rng, 0.42)
    masonry(mesh, (-w, -d), (w, -d), lambda t: high, rng, 0.42)
    for s in (-1, 1): masonry(mesh, (s * w, -d), (s * w, d), lambda t: high + (low - high) * t, rng, 0.42)
    for s in (-1, 1):
        for k in range(8): stone(mesh, np.array([s * w, 0.1 + 0.25 * k, d]), np.array([0.27 if k % 2 else 0.2, 0.125, 0.2 if k % 2 else 0.27]), rng, 0, 3)
    timber(mesh, (-0.8, 1.86, d + 0.02), (0.6, 1.86, d + 0.02), 0.17, 0.3, rng, (0, 1, 0), "post")
    # the dark inside, and the door half open
    mesh.add("black", [(-0.62, -0.05, d - 0.35), (0.42, -0.05, d - 0.35), (0.42, 1.8, d - 0.35), (-0.62, 1.8, d - 0.35)], [(0, 0, 1)] * 4, [(0, 0)] * 4, [0, 1, 2, 0, 2, 3])
    c, s_ = math.cos(0.9), math.sin(0.9)
    axes = np.array([[c, 0, s_], [0, 1, 0], [-s_, 0, c]])
    for i in range(5): box(mesh, "plank", np.array([-0.6, 0.9, d + 0.12]) + axes[0] * (0.1 + 0.19 * i), (0.18, 1.72 + rng.normal(0, 0.015), 0.035), axes, rng=rng)
    for y in (0.4, 1.4): box(mesh, "beam", np.array([-0.6, y, d + 0.12]) + axes[0] * 0.48 + axes[2] * 0.035, (0.9, 0.1, 0.03), axes, rng=rng)
    # the roof
    fall = unit(np.array([0, low - high, 2 * d]))
    over = np.cross(fall, [1.0, 0, 0])
    over = over if over[1] > 0 else -over
    top = np.array([0, high + 0.16, -d - 0.25])
    long = (2 * d + 0.75) / fall[2]
    for i in range(6):
        x = -w - 0.12 + (2 * w + 0.24) * i / 5
        pole(mesh, top + [x, -0.07, 0], top + [x, -0.07, 0] + fall * (long + 0.08), 0.055, 700 + i, 0.15)
    box(mesh, "plank", top + fall * long / 2, (2 * w + 0.5, 0.035, long), np.array([[1.0, 0, 0], over, fall]), 1.6, rng)
    for i in range(int((2 * w + 0.55) / 0.225)):
        x = -w - 0.25 + 0.225 * i
        for k in range(int(long / 0.36) + 1):
            q = long + 0.06 - 0.36 * k + rng.normal(0, 0.014)
            up_ = max(q - 0.45, 0.0)
            if q < 0.12: continue
            slip = rng.normal(0, 0.01)
            barrel(mesh, top + [x + 0.112, 0, 0] + fall * (q - 0.04) + over * 0.122, top + [x + 0.112, 0, 0] + fall * up_ + over * 0.127, np.array([1.0, 0, 0]), -over, 0.095, 0.1, rng, 3)
            barrel(mesh, top + [x + slip, 0, 0] + fall * q + over * (0.07 + 0.012 * (k % 2)), top + [x, 0, 0] + fall * up_ + over * 0.052, np.array([1.0, 0, 0]), over, 0.09, 0.074, rng, 5)
    for x in np.arange(-w - 0.2, w + 0.2, 0.42): stone(mesh, top + np.array([x, 0.15, 0.1]), np.array([0.2, 0.05, 0.13]), rng, 0, 2)
    # what leans on it
    tool(mesh, "shovel", (0.85, 0, d + 0.62), (0.98, 1.4, d + 0.24), rng)
    tool(mesh, "pick", (1.25, 0, d + 0.55), (1.32, 1.2, d + 0.24), rng)
    cask(mesh, (-1.35, 0, d + 0.62), 0.27, 0.72)
    for _ in range(90):
        t = rng.uniform() ** 1.6
        at = (w - 0.1 - 1.9 * t + rng.normal(0, 0.08), low - 0.1 + rng.normal(0, 0.12) + 0.15 * t, d + 0.27) if rng.uniform() < 0.62 else (w + 0.05 + rng.normal(0, 0.1), rng.uniform(0.1, low), d + 0.28)
        card_at(leaves, at, (rng.normal(0, 0.4), 0, 1), rng.uniform(0.26, 0.44), rng, rng.uniform(-0.6, 0.6))
    tube(mesh, "bark", [(w + 0.12, -0.1, d + 0.3), (w + 0.05, 0.6, d + 0.27), (w - 0.02, 1.3, d + 0.28), (w - 0.3, 1.85, d + 0.27), (w - 1.0, 1.95, d + 0.27)], [0.04, 0.034, 0.03, 0.024, 0.012], 7, 0.4, 5)
    return mesh, leaves


def scarecrow():
    """A cross of poles in an old shirt stuffed with straw, a sack for a head under a straw hat."""
    mesh, leaves, rng = Mesh(), Mesh(), np.random.default_rng(401)
    pole(mesh, (0, -0.35, 0), (0.03, 1.62, 0), 0.032, 1, 0.3, 8)
    pole(mesh, (-0.72, 1.27, 0.0), (0.72, 1.34, 0.03), 0.024, 2, 0.4, 7)

    def tubeish(a, b, r0, r1, material, flat=0.7, folds=5, n=26, rows=14):
        a, b = np.asarray(a, float), np.asarray(b, float)
        d = unit(b - a)
        s = unit(np.cross(d, [0.02, 0.05, 1.0]))
        f = np.cross(s, d)
        g = np.zeros((rows, n, 3))
        for i, t in enumerate(np.linspace(0, 1, rows)):
            r = r0 + (r1 - r0) * t
            for j, q in enumerate(np.linspace(0, 6.2832, n)): g[i, j] = a + (b - a) * t + (s * math.cos(q) + f * math.sin(q) * flat) * r * (1 + 0.09 * math.sin(folds * q + 5 * t) * t + 0.05 * math.sin(11 * t + 2 * q))
        sheet(mesh, material, g, 0.5)
        sheet(mesh, material, g[:, ::-1], 0.5)
    tubeish((0.02, 1.4, 0), (0.0, 0.62, 0), 0.2, 0.31, "shirt")
    for s in (-1, 1):
        tubeish((0.1 * s, 1.31, 0), (0.62 * s, 1.27, 0.02), 0.12, 0.09, "shirt", 0.9, 4)
        for k in range(9): pole(mesh, (0.58 * s, 1.27, 0.02), (0.58 * s + s * rng.uniform(0.14, 0.24), 1.27 + rng.normal(0, 0.05), 0.02 + rng.normal(0, 0.05)), 0.0045, k, 0.5, 4, "straw")
    for k in range(20): pole(mesh, (rng.normal(0, 0.1), 0.66, rng.normal(0, 0.07)), (rng.normal(0, 0.17), rng.uniform(0.4, 0.55), rng.normal(0, 0.13)), 0.0045, k, 0.5, 4, "straw")
    ball(mesh, "sack", (0.03, 1.62, 0.0), 0.135, 1.15, 18)
    pole(mesh, (-0.06, 1.49, 0.0), (0.12, 1.49, 0.02), 0.03, 3, 0.2, 7, "rope")
    lathe(mesh, "straw", (0.04, 1.68, 0.0), [(0.0, 0.17), (0.085, 0.165), (0.12, 0.11), (0.135, 0.02), (0.25, 0.0), (0.335, -0.035), (0.33, -0.045), (0.13, 0.005)][::-1], 26, 0.2)
    for s in (-1, 1): ball(mesh, "black", (0.03 + 0.048 * s, 1.64, 0.128), 0.014, 1.0, 7)
    return mesh


def hives():
    """Three hives of cork bark, each under its slab and stone."""
    mesh, rng = Mesh(), np.random.default_rng(411)
    for i, (x, z) in enumerate(((-0.85, 0.05), (0.0, -0.08), (0.82, 0.06))):
        r, h = rng.uniform(0.2, 0.23), rng.uniform(0.62, 0.72)
        stone(mesh, np.array([x, 0.03, z]), np.array([0.3, 0.07, 0.28]), rng, 0, 3)
        lathe(mesh, "bark", (x, 0.09, z), [(r * 0.94, 0), (r * 1.03, h * 0.3), (r * 0.98, h * 0.65), (r * 1.02, h)], 16, 0.5)
        for y in (0.25, 0.75): tube(mesh, "rope", [(x + r * 1.045 * math.cos(a), 0.09 + h * y, z + r * 1.045 * math.sin(a)) for a in np.linspace(0, 6.2832, 19)], [0.012] * 19, 5, 0.2, i)
        box(mesh, "black", (x, 0.16, z + r * 0.98), (0.09, 0.035, 0.03))
        stone(mesh, np.array([x, 0.13 + h, z]), np.array([0.3, 0.035, 0.29]), rng, rng.normal(0, 0.2), 3, 1.6)
        stone(mesh, np.array([x + 0.05, 0.21 + h, z]), np.array([0.11, 0.06, 0.09]), rng, rng.normal(0, 1), 3)
    return mesh


def harvest():
    """What was picked: a crate of tomatoes, a crate of oranges, a basket of potatoes and two pumpkins."""
    mesh, rng = Mesh(), np.random.default_rng(421)
    for at, size, yaw, load, r in (((0, 0, 0), (0.62, 0.28, 0.42), 0.2, "tomato", 0.043), ((0.75, 0, -0.12), (0.62, 0.28, 0.42), -0.12, "orange", 0.045)):
        put = crate(mesh, at, size, yaw, rng, 2)
        for i in range(7):
            for j in range(4):
                ball(mesh, load, put(-0.255 + 0.085 * i + rng.normal(0, 0.008), 0.23 + 0.05 * math.cos(1.1 * (i - 3) / 3) * math.cos(1.1 * (j - 1.5) / 1.5) + rng.normal(0, 0.008), -0.14 + 0.093 * j + rng.normal(0, 0.008)), r, 0.9, 9)
    for part, (p, n, uv, idx, _) in basket("potato", 0.7).parts.items():
        for a, b, c, d in zip(p, n, uv, idx): pass
        mesh.add(part, np.concatenate(p) * 0.8 + [-0.68, 0, 0.18], np.concatenate(n), np.concatenate(uv), np.concatenate(idx))
    for at, r in (((-0.2, 0.0, 0.52), 0.17), ((0.25, 0.0, 0.58), 0.13)):
        n = 40
        g = np.array([[(at[0] + r * (1 + 0.09 * abs(math.sin(5 * q))) * math.sin(t) * math.cos(q), at[1] + r * 0.72 * (1 - math.cos(t)) - 0.02 * math.exp(-8 * (t - math.pi) ** 2), at[2] + r * (1 + 0.09 * abs(math.sin(5 * q))) * math.sin(t) * math.sin(q)) for q in np.linspace(0, 6.2832, n)]
            for t in np.linspace(0.02, math.pi - 0.02, 16)])
        sheet(mesh, "pumpkin", g[:, ::-1], 0.5)
        pole(mesh, (at[0], r * 1.38, at[2]), (at[0] + 0.03, r * 1.38 + 0.07, at[2] + 0.01), 0.014, 3, 0.4, 6, "pod")
    return mesh


def clay_pit():
    """Where the clay is dug, 3 x 3 m: a hollow with stepped spade cuts, a puddle at its bottom, the clay heaped wet beside it and a spade in it."""
    mesh, water, rng = Mesh(), Mesh(), np.random.default_rng(431)
    n = 72
    x, z = np.meshgrid(np.linspace(-1.75, 1.75, n), np.linspace(1.75, -1.75, n))
    p = np.stack([x, np.zeros_like(x), z], 2)
    a, b = noise(p.reshape(-1, 3), 0.7, 5).reshape(x.shape), noise(p.reshape(-1, 3), 0.16, 6).reshape(x.shape)
    r = np.hypot(x + 0.55, (z + 0.45) * 1.1) + 0.12 * a
    rim = 0.19 * np.exp(-((r - 1.02) / 0.26) ** 2)
    heap = 0.52 * np.exp(-(((x - 0.75) / 0.52) ** 2 + ((z - 0.55) / 0.42) ** 2) ** 1.2) * (1 + 0.25 * b)
    hollow = np.clip(0.03 + 0.19 * np.clip((r - 0.45) / 0.5, 0, 1), 0, 1)
    y = np.where(r < 1.0, np.maximum(np.round(hollow / 0.07) * 0.07 * 0.6 + hollow * 0.4, 0.03), 0) + rim + heap + 0.022 * b
    y = y * np.clip((1.72 - np.maximum(abs(x), abs(z)) + 0.16 * a) / 0.35, 0, 1) - 0.03
    p[..., 1] = y
    sheet(mesh, "clay_wet", p, 0.9)
    q = np.linspace(0, 6.2832, 33)
    g = np.array([[(-0.55 + 0.62 * k * math.cos(t), 0.075, -0.45 + 0.56 * k * math.sin(t)) for t in q] for k in np.linspace(1, 0.02, 7)])
    sheet(water, "water", g[::-1], 1.0)
    tool(mesh, "shovel", (0.72, 0.22, 0.45), (1.02, 1.42, 0.2), rng)
    for i in range(11):
        t = 2.4 * i
        stone(mesh, np.array([0.7 + 0.62 * math.cos(t), 0.03, 0.55 + 0.5 * math.sin(t)]), np.array([0.07, 0.045, 0.06]) * rng.uniform(0.7, 1.4), rng, t, 2)
    mesh.parts = {("clay_wet" if name.startswith("stone") else name): part for name, part in mesh.parts.items() if not name.startswith("stone")} | ({"clay_lump": joined([mesh.parts[k] for k in mesh.parts if k.startswith("stone")])})
    return mesh, water


def joined(parts):
    out = [[], [], [], [], 0]
    for p, n, uv, idx, count in parts:
        out[0] += p; out[1] += n; out[2] += uv; out[3] += [i + out[4] for i in idx]; out[4] += count
    return out


# ----------------------------------------------------------------------------------------------- the stream
def bridge(span=0.95, deck=3.55, wide=2.0):
    """The old stone bridge, its road along x at y 0 (the road itself is the path's earth): two faces of rough stone with an arch of cut voussoirs, a low
    parapet on each, the dark of the vault behind them. The water runs 1.8 m under the road."""
    mesh, rng = Mesh(), np.random.default_rng(441)
    spring, crown = -1.42, -1.42 + span
    for s in (-1, 1):
        z = wide * s
        y = -2.7
        while y < 0.42:
            h = rng.uniform(0.17, 0.26)
            x = -deck + rng.uniform(-0.12, 0.05)
            while x < deck:
                w = rng.uniform(0.24, 0.56)
                mid, my = x + w / 2, y + h / 2
                ring = math.hypot(mid, max(my - spring, 0.0))
                inside = (ring < span + 0.27 and my > spring - 0.1) or (my <= spring - 0.1 and abs(mid) < span + 0.05)
                if not inside: stone(mesh, np.array([mid, my, z - 0.05 * s]), np.array([w / 2 * 1.03, h / 2 * 1.08, 0.23]), rng, 0, 3)
                elif my <= spring - 0.1 and abs(abs(mid) - span) < w / 2: stone(mesh, np.array([math.copysign(span + 0.17, mid), my, z - 0.05 * s]), np.array([0.19, h / 2 * 1.06, 0.24]), rng, 0, 3)
                x += w
            y += h * 0.95
        for k in range(13):   # the voussoirs
            a = math.pi * (k + 0.5) / 13
            at = np.array([math.cos(a) * (span + 0.15), spring + math.sin(a) * (span + 0.15), z])
            piece = Mesh()
            stone(piece, np.zeros(3), np.array([0.185, 0.128, 0.27]), rng, 0, 3)
            c, q = math.cos(a), math.sin(a)
            turn = np.array([[c, q, 0], [-q, c, 0], [0, 0, 1]])
            for name, (p, n, uv, idx, _) in piece.parts.items(): mesh.add(name, np.concatenate(p) @ turn + at, np.concatenate(n) @ turn, np.concatenate(uv), np.concatenate(idx))
        x = -deck
        while x < deck:   # the coping
            w = rng.uniform(0.38, 0.62)
            stone(mesh, np.array([x + w / 2, 0.49 + rng.normal(0, 0.01), z - 0.04 * s]), np.array([w / 2 * 1.02, 0.06, 0.27]), rng, 0, 3, 1.6)
            x += w
        # the vault's skin a little way in, and its dark
        g = np.array([[(math.cos(a) * (span + 0.02), spring + math.sin(a) * (span + 0.02), z - s * d) for a in np.linspace(0, math.pi, 17)] for d in np.linspace(-0.15, 0.15, 4)])
        g = np.concatenate([np.stack([np.full((4, 1), span + 0.02), np.full((4, 1), -2.6), g[:, :1, 2]], 2), g, np.stack([np.full((4, 1), -span - 0.02), np.full((4, 1), -2.6), g[:, -1:, 2]], 2)], 1)
        sheet(mesh, "stone_wet", g if s < 0 else g[:, ::-1], 0.9)
        dark = [(math.cos(a) * (span + 0.05), spring + math.sin(a) * (span + 0.05), z - 0.13 * s) for a in np.linspace(0, math.pi, 17)] + [(-span - 0.05, -2.6, z - 0.13 * s), (span + 0.05, -2.6, z - 0.13 * s)]
        fan = [i for k in range(1, len(dark) - 1) for i in ((0, k, k + 1) if s > 0 else (0, k + 1, k))]
        mesh.add("black", dark, [(0, 0, s)] * len(dark), [(0, 0)] * len(dark), fan)
        for x in (-deck, deck):   # (its ends: squared stones laid crosswise)
            for k in range(6): stone(mesh, np.array([x, -0.72 + 0.23 * k, z - 0.04 * s]), np.array([0.3 if k % 2 else 0.22, 0.122, 0.24 if k % 2 else 0.29]), rng, 0, 3)
    return mesh


def saw_frame():
    """The water saw's frame (inc_water_saw_frame's places): the posts of the wheel, the trough over it, the saw's table with a log on it, the case of its
    belts; and the water in the trough and off its end."""
    from forest import log
    mesh, water, rng = Mesh(), Mesh(), np.random.default_rng(451)
    for z in (0.1, -1.4):
        for t in (-1, 1): timber(mesh, (-1.6 + 0.42 * t, -1.2 if z < 0 else -0.3, z), (-1.6 + 0.04 * t, 1.36, z), 0.14, 0.14, rng, (0, 0, 1))
        box(mesh, "beam", (-1.6, 1.2, z), (0.34, 0.12, 0.17), rng=rng)
    pole(mesh, (-1.6, 1.3, -1.6), (-1.6, 1.3, 0.72), 0.07, 5, 0.02, 12, "wet")
    a, b = np.array([-3.4, 2.92, -0.65]), np.array([-1.5, 2.66, -0.65])
    d = unit(b - a)
    u = np.cross([0, 0, 1.0], d)
    axes, long = np.array([d, u, [0, 0, 1.0]]), np.linalg.norm(b - a)
    box(mesh, "beam", (a + b) / 2, (long, 0.05, 0.5), axes, rng=rng)
    for s in (-1, 1): box(mesh, "beam", (a + b) / 2 + u * 0.13 + [0, 0, 0.25 * s], (long, 0.27, 0.05), axes, rng=rng)
    for x in (-3.0, -2.75):
        for s in (-1, 1): timber(mesh, (x, -0.6, -0.65 + 0.36 * s), (x, 2.84, -0.65 + 0.3 * s), 0.1, 0.1, rng, (1, 0, 0))
        timber(mesh, (x, 2.72, -1.1), (x, 2.72, -0.2), 0.1, 0.09, rng, (0, 1, 0))
    p = np.array([[a + d * long * t + u * (0.11 + 0.012 * math.sin(26 * t + j)) + [0, 0, 0.225 * s] for t in np.linspace(0, 1, 40)] for j, s in enumerate((1, -1))])
    sheet(water, "water", p, 1.0)
    for k, z0 in enumerate((-0.17, -0.1, -0.03, 0.04, 0.11, 0.17)):
        reach, w = rng.uniform(0.75, 0.95), rng.uniform(0.03, 0.05)
        strand = np.array([[b + u * 0.1 + [reach * t, -0.05 * t - 2.6 * t * t, z0 * (1 + 0.3 * t) + s * w * (1 - 0.4 * t) + 0.012 * math.sin(9 * t + k)] for t in np.linspace(0, 1, 18)] for s in (1, -1)])
        sheet(water, "foam", strand, 0.5); sheet(water, "foam", strand[::-1], 0.5)
    # the table: two thick boards with the blade's slot between them
    for z in (-0.25, 0.25): box(mesh, "plank", (0.9, 0.88, z), (2.6, 0.08, 0.42), rng=rng)
    for x in (-0.2, 2.0):
        for s in (-1, 1): timber(mesh, (x, -0.3, 0.42 * s), (x, 0.84, 0.34 * s), 0.12, 0.12, rng, (1, 0, 0))
        timber(mesh, (x, 0.35, -0.42), (x, 0.35, 0.42), 0.08, 0.08, rng, (0, 1, 0))
    box(mesh, "plank", (-0.9, 1.0, 0.75), (1.5, 0.5, 0.05), rng=rng); box(mesh, "plank", (-0.9, 1.0, 0.6), (1.5, 0.5, 0.05), rng=rng); box(mesh, "plank", (-0.9, 1.27, 0.68), (1.56, 0.04, 0.26), rng=rng)
    for x in (-1.55, -0.25): timber(mesh, (x, -0.3, 0.68), (x, 1.24, 0.68), 0.11, 0.11, rng, (1, 0, 0))
    log(mesh, (1.15, 1.08, 0.2), (2.95, 1.08, 0.2), 0.155, 0.145, 77, 16)
    return mesh, water


def upright(mesh):
    """A wheel with its axle along z laid with it along y (the game's motions turn it round y)."""
    turn = np.array([[1, 0, 0], [0, 0, -1], [0, 1, 0]], float)   # rows: where x, y, z go
    for part in mesh.parts.values():
        part[0] = [p @ turn for p in part[0]]
        part[1] = [n @ turn for n in part[1]]
    return mesh


def flume_trough():
    """Six metres of the logs' flume along x: its boards on crossed legs, the water in it."""
    mesh, water, rng = Mesh(), Mesh(), np.random.default_rng(461)
    for k in range(2):
        box(mesh, "beam", (-1.5 + 3 * k, 0.62, 0), (3.02, 0.05, 0.55), rng=rng)
        for s in (-1, 1): box(mesh, "beam", (-1.5 + 3 * k, 0.8, 0.28 * s), (3.02, 0.34, 0.045), rng=rng)
    for x in (-2.7, -0.9, 0.9, 2.7):
        for s in (-1, 1): timber(mesh, (x, -0.8, 0.42 * s), (x, 0.98, 0.31 * s), 0.09, 0.09, rng, (1, 0, 0))
        timber(mesh, (x, 0.55, -0.4), (x, 0.55, 0.4), 0.09, 0.08, rng, (0, 1, 0))
    g = np.array([[(x, 0.75 + 0.01 * math.sin(7 * x + s) + 0.006 * math.sin(19 * x), 0.255 * s) for x in np.linspace(-3, 3, 70)] for s in (1, 0, -1)])
    sheet(water, "water", g, 1.0)
    return mesh, water


def standing(seed, count, size, reach, lean):
    """Upright cards round a foot, wide apart: reeds, ferns."""
    rng, leaves = np.random.default_rng(seed), Mesh()
    for i in range(count):
        a = 2.39996 * i + rng.normal(0, 0.2)
        d = np.array([math.cos(a), 0, math.sin(a)])
        up = unit(UP + d * lean * rng.uniform(0.4, 1.2))
        k = rng.uniform(0.75, 1.15)
        quad(leaves, "leaves", d * reach * rng.uniform(0.1, 1) - UP * 0.05, up, unit(np.cross(up, d) + d * rng.normal(0, 0.4)), size * k, size * k, lambda q, d=d: unit(d * 0.4 + UP))
    return leaves


def build(out, tex):
    from station import water_wheel

    def maps(name, color=(1, 1, 1)): return {**{k: f"{tex}/{name}_{k}.jpg" for k in ("albedo", "normal", "arm")}, "color": list(color)}

    def card(name): return {"albedo": f"{tex}/card_{name}.png", "cutout": True}
    mats = {"beam": maps("wood", (0.92, 0.84, 0.74)), "plank": maps("wood", (0.8, 0.68, 0.56)), "post": maps("wood", (0.72, 0.5, 0.34)), "handle": maps("wood", (1.05, 0.82, 0.58)), "wet": maps("wood", (0.46, 0.38, 0.31)),
        "wood": maps("wood"), "bark": maps("bark", (1.0, 0.92, 0.8)), "cut": maps("clay", (1.0, 1.15, 1.2)), "end": {"albedo": f"{tex}/log_end_albedo.jpg"}, "wicker": maps("wood", (0.86, 0.66, 0.42)), "rope": maps("wood", (1.0, 0.86, 0.62)),
        "cane": maps("wood", (1.0, 0.82, 0.5)), "straw": maps("wood", (1.35, 1.12, 0.62)), "iron": maps("earth", (0.34, 0.33, 0.34)), "shirt": maps("earth", (0.62, 0.72, 0.98)), "sack": maps("earth", (1.5, 1.3, 1.0)),
        "soil": maps("earth", (0.62, 0.47, 0.36)), "clay_wet": maps("earth", (0.92, 0.56, 0.38)), "clay_lump": maps("earth", (1.0, 0.62, 0.42)), "black": {"color": [0.012, 0.011, 0.010]},
        "stone": maps("stone"), "stone_grey": maps("stone", (0.74, 0.74, 0.74)), "stone_warm": maps("stone", (0.92, 0.8, 0.64)), "stone_wet": maps("stone", (0.3, 0.28, 0.24)), **{k: maps("clay", v) for k, v in TILES.items()},
        "tomato": {"color": [0.55, 0.035, 0.015], "roughness": 0.32}, "tomato_green": {"color": [0.30, 0.34, 0.06], "roughness": 0.4}, "orange": {"color": [0.78, 0.25, 0.015], "roughness": 0.5}, "grape": {"color": [0.085, 0.03, 0.09], "roughness": 0.42},
        "pumpkin": {"color": [0.62, 0.22, 0.035], "roughness": 0.55}, "potato": maps("clay", (0.86, 0.72, 0.48)), "pod": {"color": [0.24, 0.34, 0.08], "roughness": 0.55}, "blossom": {"color": [0.85, 0.82, 0.74], "roughness": 0.8},
        "cabbage": {"albedo": f"{tex}/cabbage.jpg", "color": [1.0, 1.0, 1.0], "roughness": 0.95}, "cabbage_blue": {"albedo": f"{tex}/cabbage.jpg", "color": [0.78, 0.86, 0.9], "roughness": 0.95},
        "water": {"color": [0.022, 0.042, 0.034], "roughness": 0.16}, "foam": {"color": [0.2, 0.25, 0.25], "roughness": 0.3}, "leaves": card("crop"), "dry": card("dry_crop")}
    count = {}

    def save(name, mesh, leaf="crop"):
        if not mesh.parts: return
        mesh.save(out / f"{name}.gltf", {**mats, "leaves": card(leaf)})
        count[name] = mesh.triangles()
    save("garden_bed", bed())
    for kind, leaf in (("tomato", "tomato"), ("potato", "crop"), ("bean", "vine")):
        for stage, name in enumerate(("sprout", "bush", "ripe")):
            mesh, leaves = crop(kind, stage)
            save(f"crop_{kind}_{name}", mesh); save(f"crop_{kind}_{name}_leaves", leaves, leaf)
    for i in range(2): save(f"cabbages_{i}", cabbages(341 + i))
    for i in range(2):
        mesh, leaves = vines(seed=351 + 9 * i)
        save(f"vines_{i}", mesh); save(f"vines_{i}_leaves", leaves, "vine")
    for i in range(2):
        mesh, leaves = orange_tree(361 + i)
        save(f"orange_{i}", mesh); save(f"orange_{i}_leaves", leaves, "orange")
    save("oranges_fallen", fallen_oranges())
    mesh, water, leaves = cistern()
    save("cistern", mesh); save("cistern_water", water); save("cistern_leaves", leaves, "fern")
    for i in range(2):
        mesh, water = channel(seed=381 + i)
        save(f"channel_{i}", mesh); save(f"channel_{i}_water", water)
    mesh, leaves = hut()
    save("hut", mesh); save("hut_leaves", leaves, "vine")
    save("tilled", tilled()); save("scarecrow", scarecrow()); save("hives", hives()); save("harvest", harvest()); save("bridge", bridge())
    mesh, water = clay_pit()
    save("clay_pit", mesh); save("clay_pit_water", water)
    mesh, water = saw_frame()
    save("saw_frame", mesh); save("saw_frame_water", water)
    save("saw_wheel", upright(water_wheel()))
    mesh, water = flume_trough()
    save("flume_trough", mesh); save("flume_trough_water", water)
    save("reeds", standing(471, 7, 1.15, 0.3, 0.3), "reed")
    save("ferns", standing(472, 9, 0.62, 0.12, 1.1), "fern")
    return count
