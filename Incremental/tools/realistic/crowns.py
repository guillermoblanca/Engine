"""The leaves of the trees and of the ivy, from photos: real needles, leaves and sprays set on twigs in space and seen from the front, as the cards the
crowns are made of (colour, cut out and normals). The bark of the pines is a photo of a pine's.

Needles: `pine_sapling_small`, olive leaves: `shrub_02` (Poly Haven, CC0). Ivy: LeafSet029 and LeafSet017, cypress: LeafSet019, holm oak: LeafSet022
and LeafSet024 (ambientCG, CC0). Each card keeps the mean colour of the one it stands for (`TONE`): the island's greens do not move."""
import json
import math
from types import SimpleNamespace

import numpy as np
from PIL import Image

import textures
from flora import Atlas, Plant, cut, filled, grey, islands, portrait, spots, unit

W = 1024
TONE = {"pine": (78, 91, 47), "oak": (58, 73, 36), "olive": (128, 135, 100), "cypress": (59, 76, 39), "ivy": (74, 87, 41)}
DEEP = {"pine": 0.32, "oak": 0.35, "olive": 0.45}   # how light the foot of a spray is
FRONT = np.array([0.0, 0.0, 1.0])


def photo_set(cache, name):
    """An ambientCG set of leaves as `cut` and `spots` read a scan."""
    m = textures.ambient(cache, name)
    rgb = lambda k: np.asarray(m[k].resize((W, W), Image.LANCZOS)).astype(np.float32)
    return SimpleNamespace(albedo=rgb("Color"), alpha=rgb("Opacity")[..., 0] / 255, normal=rgb("NormalGL"), arm=np.full((W, W, 3), (255, 200, 0), np.float32))


def leaf(plant, box, foot, along, face, length, width, fold=0.25, bend=0.2):
    """A leaf from the picture's `box` (its tip up): folded a little on its middle and bent away from where it looks."""
    along = unit(along)
    side = unit(np.cross(along, face))
    face = np.cross(side, along)
    if face @ FRONT < 0: side, face = -side, -face
    v, u = (g.ravel() for g in np.mgrid[0:5, 0:3] / np.array([4, 2])[:, None, None])
    p = np.asarray(foot) + along * (v * length)[:, None] + side * ((u - 0.5) * width)[:, None] + face * ((np.abs(u - 0.5) * fold) * width - bend * v * v * length)[:, None]
    n = unit(face - side * ((u - 0.5) * 2 * fold * 1.6)[:, None] + along * (2 * bend * v)[:, None])
    k = np.array([[r * 3 + c, r * 3 + c + 1, r * 3 + c + 4, r * 3 + c, r * 3 + c + 4, r * 3 + c + 3] for r in range(4) for c in range(2)]).reshape(-1, 3)
    plant.add(p, n, np.stack([box[0] + u * (box[2] - box[0]), box[3] - v * (box[3] - box[1])], 1), k)


def stalk(plant, uv, points, thick, thin):
    """A twig as a ribbon that looks to the front, round by its normals; all of it of the picture's colour at `uv`."""
    q = np.asarray(points, float)
    d = unit(np.gradient(q, axis=0))
    side = unit(np.cross(d, FRONT))
    r = np.linspace(thick, thin, len(q))[:, None] / 2
    p = np.stack([q - side * r, q + FRONT * r, q + side * r], 1).reshape(-1, 3)
    n = np.stack([unit(-side + 0.3 * FRONT), np.tile(FRONT, (len(q), 1)), unit(side + 0.3 * FRONT)], 1).reshape(-1, 3)
    k = np.array([[r * 3 + c, r * 3 + c + 1, r * 3 + c + 4, r * 3 + c, r * 3 + c + 4, r * 3 + c + 3] for r in range(len(q) - 1) for c in range(2)]).reshape(-1, 3)
    plant.add(p, n, np.tile(uv, (len(p), 1)), k)


def twig(rng, foot, angle, length, steps, sway, z=0.0, lift=0.0):
    """Points of a twig in the card's plane from `foot`, that wanders; `z`, how far to the front, `lift`, how much its end comes forward."""
    out, a = [np.array([foot[0], foot[1], z])], angle
    for k in range(steps):
        a += rng.normal(0, sway)
        out.append(out[-1] + np.array([math.cos(a), math.sin(a), lift]) * length / steps)
    return np.array(out)


# ---- what each card is made of

def saplings(cache):
    """The scanned young pine: its maps and its three plants (p, n, uv, triangles, piece of each triangle)."""
    info = textures.files("pine_sapling_small")

    def rgb(k):
        e = info[k]["1k"]
        return textures.cached(cache, (e.get("png") or e["jpg"])["url"])
    maps = SimpleNamespace(albedo=np.asarray(Image.open(rgb("twig_diff")).convert("RGB")).astype(np.float32), alpha=np.clip(grey(rgb("twig_alpha")), 0, 1),
        arm=np.full((W, W, 3), 255, np.float32))
    path = textures.scan(cache, "pine_sapling_small")
    doc, blob = json.loads(path.read_text()), (path.parent / "pine_sapling_small.bin").read_bytes()

    def read(i):
        a = doc["accessors"][i]
        v = doc["bufferViews"][a["bufferView"]]
        kind, wide = {5126: "<f4", 5125: "<u4", 5123: "<u2"}[a["componentType"]], {"SCALAR": 1, "VEC2": 2, "VEC3": 3}[a["type"]]
        return np.frombuffer(blob, kind, a["count"] * wide, v.get("byteOffset", 0) + a.get("byteOffset", 0)).reshape(a["count"], wide)
    plants = []
    for m in doc["meshes"]:
        q = next(q for q in m["primitives"] if doc["materials"][q["material"]]["name"].endswith("twig"))
        p, n, uv = (read(q["attributes"][k]).astype(np.float64) for k in ("POSITION", "NORMAL", "TEXCOORD_0"))
        t = read(q["indices"]).reshape(-1, 3).astype(np.int64)
        plants.append((p, n, uv, t, islands(p, t)))
    return maps, plants


def shoots(plants, long=0.13, wide=0.05):
    """The ends of the scan's branches, each standing on the origin along +y, its length 1."""
    out = []
    for p, n, uv, t, piece in plants:
        count = np.bincount(piece)
        middle = np.stack([np.bincount(piece, p[t].mean(1)[:, k]) for k in range(3)], 1) / count[:, None]
        axis = np.array([0.0, 0.0])
        left = np.ones(len(count), bool)
        for _ in range(9):
            reach = np.where(left, np.hypot(middle[:, 0] - axis[0], middle[:, 2] - axis[1]) + 0.55 * middle[:, 1], -9)
            tip = middle[np.argmax(reach)]
            near = left & (np.linalg.norm(middle - tip, axis=1) < long)
            w, v = np.linalg.eigh(np.cov(middle[near].T))   # (which way the branch goes: the long way of what is round its end)
            d = v[:, 2] * np.sign(v[:, 2] @ (tip - middle[near].mean(0)))
            s = (middle - tip) @ d
            mine = left & (s > -long) & (np.linalg.norm(middle - tip - s[:, None] * d, axis=1) < wide)
            left &= ~(np.linalg.norm(middle - tip, axis=1) < long * 1.2)
            if mine.sum() < 60: continue
            mine &= count < 60   # (its own wood goes: it was part of a longer branch)
            side = unit(np.cross(d, [0.3, 0.2, 0.9]))
            turn = np.stack([side, d, np.cross(side, d)])
            tri = t[mine[piece]]
            at, k = np.unique(tri, return_inverse=True)
            out.append((((p[at] - (tip - d * long)) @ turn.T) / long, n[at] @ turn.T, uv[at], k.reshape(-1, 3)))
    return out


def pine(cache, rng):
    maps, plants = saplings(cache)
    some = shoots(plants)
    big = np.bincount(plants[0][4])
    bark = np.median(plants[0][2][np.unique(plants[0][3][plants[0][4] == np.argmax(big)])], axis=0)
    out = Plant()
    main = twig(rng, (0.5, 0.0), math.pi / 2, 0.5, 6, 0.06)
    stalk(out, bark, main, 0.018, 0.009)
    for ring, (count, reach, fan) in enumerate(((15, 0.27, 4.1), (12, 0.17, 4.0), (8, 0.06, 4.4))):
        for k in range(count):
            a = math.pi / 2 + ((k + 0.5) / count - 0.5) * fan + rng.normal(0, 0.08)
            q = np.array([0.5 + math.cos(a) * reach * rng.uniform(0.85, 1.05), 0.46 + math.sin(a) * reach * rng.uniform(0.85, 1.05), 0.06 * ring])
            start = main[rng.integers(2, 6)]
            stalk(out, bark, [start, (start + q) / 2 + [0, -0.012, 0], q], 0.008, 0.006)
            d = unit(np.array([math.cos(a), math.sin(a), rng.uniform(0.0, 0.25) + 0.35 * ring]))
            p, n, uv, t = some[rng.integers(len(some))]
            spin = rng.uniform(0, 2 * math.pi)
            side = unit(np.cross(d, [math.cos(spin), 0.3, math.sin(spin)]))
            turn = np.stack([side, d, np.cross(side, d)])
            size = rng.uniform(0.21, 0.27)
            stalk(out, bark, [q, q + d * size * 0.3, q + d * size * 0.75], 0.006, 0.003)
            out.add(q + ((p - [0, 0.2, 0]) * size) @ turn, n @ turn, uv, t)
    return out, maps


def sprays(atlas, boxes, rng, twigs, per, size, wide, spread, height, twigs_uv, pairs=False, foot=0.0):
    """Twigs that rise from the foot of the card and open, with leaves on both sides: in pairs or one by one."""
    out = Plant()
    for k in rng.permutation(twigs):
        t = (k + 0.5) / twigs * 2 - 1
        z = rng.uniform(0, 0.22)
        pts = twig(rng, (0.5 + 0.08 * t, foot), math.pi / 2 - t * spread + rng.normal(0, 0.08), height * rng.uniform(0.72, 1.0) * (1 - 0.16 * abs(t)), 10, 0.07, z, 0.12)
        stalk(out, twigs_uv, pts, 0.009, 0.004)
        for i in range(per):
            u = 0.12 + 0.88 * (i // 2 * 2 + 1 if pairs else i + 0.5) / per
            j = min(int(u * 10), 9)
            p, d = pts[j] + (pts[j + 1] - pts[j]) * (u * 10 - j), unit(pts[j + 1] - pts[j])
            side = unit(np.cross(d, FRONT)) * (1 if i % 2 else -1)
            open_ = rng.uniform(0.35, 1.1)
            along = d * math.cos(open_) + side * math.sin(open_) + FRONT * rng.normal(0.1, 0.35)
            face = FRONT + rng.normal(0, 0.45, 3) + [0, 0.35, 0]
            long = size * rng.uniform(0.72, 1.15) * (1 - 0.3 * u)
            b = boxes[rng.integers(len(boxes))]
            leaf(out, b, p, along, face, long, long * wide * rng.uniform(0.85, 1.1), 0.3, rng.uniform(0.0, 0.3))
    return out, atlas


def collected(pieces, twig_colour):
    """An atlas of leaves [(maps, scale, tone)], where each lies, and where a twig's colour is."""
    atlas = Atlas(W)
    atlas.arm[:] = 255
    boxes = []
    for piece, scale, tone in pieces: boxes.append(atlas.add(piece, scale, tone))
    atlas.arm[:] = 255
    atlas.albedo[-12:, -12:], atlas.alpha[-12:, -12:] = twig_colour, 1
    return atlas, boxes, np.array([1 - 6 / W, 1 - 6 / W])


def oak(cache, rng):
    a, b = photo_set(cache, "LeafSet022"), photo_set(cache, "LeafSet024")
    good = [cut(a, box) for box in spots(a.alpha, 4000)][:6]
    good = [g for g in good if g[0][g[1] > 0.5].mean(0)[0] < 130]   # (not the yellow ones)
    more = [cut(b, box) for box in spots(b.alpha, 4000)][:3]
    back = lambda c: c.mean(2, keepdims=True) * np.array([0.95, 1.0, 0.82]) * 0.6 + c * 0.55   # (a holm oak's leaf is grey felt below)
    atlas, boxes, twigs = collected([(g, 0.8, None) for g in good] + [(m, 0.7, lambda c: c * [0.8, 0.86, 0.9]) for m in more] + [(good[0], 0.8, back), (good[-1], 0.8, back)], (92, 80, 62))
    return sprays(atlas, boxes, rng, 21, 40, 0.10, 0.52, 1.15, 0.92, twigs)


def olive(cache, rng):
    from flora import Scan
    s = Scan(cache, "shrub_02", shapes=False)
    s.alpha = np.where(s.alpha > 0.6, s.alpha, 0)
    boxes = [(0.51, 0.31, 0.64, 0.86), (0.68, 0.40, 0.81, 0.83), (0.82, 0.36, 0.95, 0.83)]
    pieces = []
    for b in boxes:
        x0, y0, x1, y1 = (int(v * W) for v in b)
        one = SimpleNamespace(albedo=s.albedo.copy(), alpha=s.alpha.copy(), normal=s.normal, arm=s.arm)
        keep = np.zeros_like(one.alpha)
        spot = max(spots(np.pad(one.alpha[y0:y1, x0:x1], ((0, W - (y1 - y0)), (0, W - (x1 - x0)))), 1000), key=lambda q: (q[2] - q[0]) * (q[3] - q[1]))
        sx0, sy0, sx1, sy1 = (int(v * W) for v in spot)
        keep[y0 + sy0:y0 + sy1, x0 + sx0:x0 + sx1] = 1
        one.alpha *= keep
        pieces.append(cut(one, b))
    top = lambda c: c * [0.86, 0.9, 0.8]
    silver = lambda c: c.mean(2, keepdims=True) * np.array([1.12, 1.16, 1.02]) * 1.18
    atlas, boxes, twigs = collected([(p, 0.55, top) for p in pieces] * 2 + [(p, 0.55, silver) for p in pieces], (128, 116, 92))
    return sprays(atlas, boxes, rng, 14, 32, 0.14, 0.2, 0.95, 0.9, twigs, True)


def cypress(cache, rng):
    s = photo_set(cache, "LeafSet019")
    pieces = [cut(s, b, 3) for b in sorted(spots(s.alpha, 3000), key=lambda q: q[1])]
    atlas, boxes, twigs = collected([(p, 0.98, None) for p in pieces], (92, 74, 50))
    out = Plant()
    for layer in range(4):
        for k in range(20):
            x = rng.uniform(0.2, 0.8)
            foot = np.array([0.5 + (x - 0.5) * 0.75, rng.uniform(-0.02, 0.52), 0.05 * layer])
            along = np.array([(x - 0.5) * 0.9 + rng.normal(0, 0.15), 1, rng.uniform(0, 0.3)])
            b = boxes[rng.integers(len(boxes))]
            long = rng.uniform(0.3, 0.42)
            leaf(out, b, foot, along, FRONT + rng.normal(0, 0.35, 3), long, long * (b[2] - b[0]) / (b[3] - b[1]) * 0.9, 0.2, rng.uniform(0, 0.15))
    return out, atlas


def ivy(cache, rng):
    a, b = photo_set(cache, "LeafSet029"), photo_set(cache, "LeafSet017")
    young = [cut(a, box, 1) for box in spots(a.alpha, 3000)]
    young.sort(key=lambda m: m[0][m[1] > 0.5].mean(0)[0] - m[0][m[1] > 0.5].mean(0)[1])   # (the greenest first; the two of autumn, last)
    old = [cut(b, box) for box in spots(b.alpha, 3000)]
    deep = lambda c: c * [0.78, 0.82, 0.7]
    dark = lambda c: (c - c.mean(2, keepdims=True)) * 0.35 + c.mean(2, keepdims=True) * np.array([0.80, 0.94, 0.42])   # (scanned under a cold light)
    atlas, boxes, twigs = collected([(m, 0.6, deep) for m in young[:5]] + [(m, 0.5, dark) for m in old[:5]] + [(young[-1], 0.6, None)], (84, 66, 46))
    out = Plant()
    for k in range(9):
        x = 0.1 + 0.8 * (k + 0.5) / 9
        stalk(out, twigs, twig(rng, (x, 0.98), -math.pi / 2 + (0.5 - x) * 0.4, rng.uniform(0.5, 0.8), 10, 0.05), 0.007, 0.004)
    for layer in range(4):
        for _ in range(130):
            p = np.array([rng.uniform(0.07, 0.93), rng.uniform(0.10, 0.99), 0.03 * layer])
            if abs(p[0] - 0.5) > 0.44 * (0.55 + 0.45 * p[1]): continue   # (a curtain that narrows to its foot)
            a = -math.pi / 2 + rng.normal(0, 0.55)
            i = rng.choice(len(boxes), p=[0.11] * 5 + [0.089] * 5 + [0.005])
            size = rng.uniform(0.06, 0.105)
            leaf(out, boxes[i], p, [math.cos(a), math.sin(a), rng.uniform(0.0, 0.4)], FRONT + rng.normal(0, 0.3, 3) + [0, 0.3, 0], size, size * 0.95, 0.2, rng.uniform(0.1, 0.4))
    return out, atlas


CARDS = {"pine": (pine, 1), "oak": (oak, 72), "olive": (olive, 2), "cypress": (cypress, 5), "ivy": (ivy, 8)}


def centred(plant):
    """The card's foot is at x = 0.5; a portrait has it at 0."""
    out = Plant()
    p, n, uv, t = plant.arrays()
    p = p - [0.5, 0, 0]
    out.add(p * [min(1, 0.485 / np.abs(p[:, 0]).max()), min(1, 0.985 / p[:, 1].max()), 1], n, uv, t)   # (nothing cut by the card's edge)
    return out


def card(cache, tex, name):
    make, seed = CARDS[name]
    plant, maps = make(cache, np.random.default_rng(seed))
    colour, alpha, normal = portrait(centred(plant), maps, 0.0, 1.0, 1.0, W, W)
    if name in DEEP:   # (a crown is dark within and light at its ends: in the picture, it is so from any distance)
        y, x = np.mgrid[0:W, 0:W] / W
        out = np.clip(np.hypot(x - 0.5, (1 - y) * 0.9) / 0.78, 0, 1)
        colour *= (DEEP[name] + (1.25 - DEEP[name]) * out ** 1.5)[..., None]
    solid = alpha > 0.5
    colour *= np.array(TONE[name]) / colour[solid].mean(0)
    colour = filled(np.clip(colour, 0, 255), alpha)
    Image.fromarray(np.dstack([np.clip(colour, 0, 255), alpha * 255]).astype(np.uint8), "RGBA").save(tex / f"card_{name}.png", optimize=True)
    Image.fromarray(np.clip(normal, 0, 255).astype(np.uint8)).save(tex / f"card_{name}_normal.jpg", quality=88)
    return name, len(plant.arrays()[3]), round(float(solid.mean()), 2)


def cards(cache, tex, only=None): return [card(cache, tex, n) for n in CARDS if not only or n in only]


def pine_bark(cache, tex):
    """The bark of a pine from a photo (Poly Haven's pine_bark), where the drawn plates were: its colour a little warmer, its relief whole."""
    info = textures.files("pine_bark")

    def load(k): return Image.open(textures.cached(cache, info[k]["2k"]["jpg"]["url"])).convert("RGB").resize((W, W), Image.LANCZOS)
    c = np.asarray(load("Diffuse")).astype(np.float32)
    Image.fromarray(np.clip(c * np.array([94, 70, 54]) / c.mean((0, 1)), 0, 255).astype(np.uint8)).save(tex / "plates_albedo.jpg", quality=92)
    load("nor_gl").save(tex / "plates_normal.jpg", quality=93)
    load("arm").save(tex / "plates_arm.jpg", quality=90)
