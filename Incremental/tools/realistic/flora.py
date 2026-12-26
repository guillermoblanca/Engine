"""The low plants, made of scans (Poly Haven, CC0): their leaves, blades, twigs and flowers are photographs with their own relief and gloss. Each has
three variants and, for far away, light versions (`_far`): the same plant with fewer and wider leaves, or the ferns drawn on three crossed cards."""
import json
import math
import struct
import numpy as np
from PIL import Image
from gltfio import Mesh

SCANS = ("searsia_lucida", "wild_rooibos_bush", "didelta_spinosa", "shrub_03", "fern_02", "grass_medium_01", "grass_medium_02")
SIDE = 1024
UP = np.array([0.0, 1.0, 0.0])


def unit(v): return v / np.maximum(np.linalg.norm(v, axis=-1, keepdims=True), 1e-9)


# ---- what is read

def grey(path):
    """A mask as floats of 0 to 1 (the files have 8 or 16 bits)."""
    im = Image.open(path)
    a = np.asarray(im).astype(np.float32)
    return (a[..., 0] if a.ndim == 3 else a) / (65535.0 if im.mode.startswith("I") else 255.0)


class Scan:
    """A scan: its maps (albedo 0..255, alpha 0..1, normal, arm) and its meshes, name -> [(material, p, n, uv, triangles)]."""
    def __init__(self, cache, asset, dry=False, shapes=True):
        import textures
        path = textures.scan(cache, asset)
        info = textures.files(asset)

        def extra(kind):
            e = info[kind]["1k"]
            return textures.cached(cache, (e.get("png") or e["jpg"])["url"])
        folder = path.parent / "textures"
        self.albedo = np.asarray(Image.open(extra("dry_diff") if dry else folder / f"{asset}_diff_1k.jpg").convert("RGB")).astype(np.float32)
        self.normal, self.arm = (np.asarray(Image.open(folder / f"{asset}_{k}_1k.jpg").convert("RGB")).astype(np.float32) for k in ("nor_gl", "arm"))
        self.alpha = grey(extra("Alpha"))
        self.meshes = {}
        if not shapes: return
        doc, blob = json.loads(path.read_text()), (path.parent / f"{asset}.bin").read_bytes()

        def read(i):
            a = doc["accessors"][i]
            v = doc["bufferViews"][a["bufferView"]]
            kind, wide = {5126: "<f4", 5125: "<u4", 5123: "<u2"}[a["componentType"]], {"SCALAR": 1, "VEC2": 2, "VEC3": 3}[a["type"]]
            return np.frombuffer(blob, kind, a["count"] * wide, v.get("byteOffset", 0) + a.get("byteOffset", 0)).reshape(a["count"], wide)
        for m in doc["meshes"]:
            self.meshes[m["name"]] = [(doc["materials"][q["material"]]["name"], *(read(q["attributes"][k]).astype(np.float64) for k in ("POSITION", "NORMAL", "TEXCOORD_0")),
                read(q["indices"]).reshape(-1, 3).astype(np.int64)) for q in m["primitives"]]


def islands(p, t):
    """The loose piece each triangle belongs to."""
    _, weld = np.unique(np.round(p, 5), axis=0, return_inverse=True)
    tri = weld.reshape(-1)[t]
    label = np.arange(tri.max() + 1)
    while True:
        least, new = label[tri].min(1), label.copy()
        for c in range(3): np.minimum.at(new, tri[:, c], least)
        new = new[new]
        if (new == label).all(): return np.unique(label[tri[:, 0]], return_inverse=True)[1]
        label = new


# ---- pieces: arrays (p, n, uv, triangles) put together

class Plant:
    def __init__(self): self.parts, self.count = [], 0

    def add(self, p, n, uv, t):
        self.parts.append((p, n, uv, t + self.count))
        self.count += len(p)

    def arrays(self): return [np.concatenate(x) for x in zip(*self.parts)]

    def put(self, other, at=(0, 0, 0), yaw=0.0, scale=1.0):
        p, n, uv, t = other.arrays()
        c, s = math.cos(yaw), math.sin(yaw)
        r = np.array([[c, 0, s], [0, 1, 0], [-s, 0, c]])
        self.add(p @ r.T * scale + np.array(at), n @ r.T, uv, t)
        return self

    def fit(self, wide, tall, sink=0.0):
        """Its widest side and its height in metres, its foot in the middle, `sink` under the ground."""
        p, n, uv, t = self.arrays()
        lo, hi = p.min(0), p.max(0)
        low = p[p[:, 1] < lo[1] + 0.12 * (hi[1] - lo[1])]
        foot = np.array([(lo[0] + hi[0]) / 2 * 0.5 + low[:, 0].mean() * 0.5, lo[1], (lo[2] + hi[2]) / 2 * 0.5 + low[:, 2].mean() * 0.5])
        k = np.array([wide / max(hi[0] - lo[0], hi[2] - lo[2]), tall / (hi[1] - lo[1]), 0.0])
        k[2] = k[0]
        out = Plant()
        out.add((p - foot) * k - [0, sink, 0], unit(n / k), uv, t)
        return out


def leaves(scan, prim, keep, grow, rng, crown=0.5):
    """Each leaf of a scan is a small card of a few triangles: as one flat card where it lies. `keep` of them, `grow` times as big. Their normals lean
    to where the crown looks, so that the plant has a lit and a shaded side."""
    _, p, n, uv, t = prim
    piece = islands(p, t)
    out, middle = Plant(), p.mean(0) * [1, 0.55, 1]
    for i in np.flatnonzero(rng.random(piece.max() + 1) < keep):
        at = np.unique(t[piece == i])
        q, w = p[at], uv[at]
        lo, hi = w.min(0), w.max(0)
        fit = np.linalg.lstsq(np.c_[w - w.mean(0), np.ones(len(w))], q, rcond=None)[0]
        corner = np.array([[lo[0], lo[1]], [hi[0], lo[1]], [hi[0], hi[1]], [lo[0], hi[1]]])
        c = np.c_[corner - w.mean(0), np.ones(4)] @ fit
        base = q[np.argmin(np.linalg.norm(q - middle, axis=1))]
        c = base + (c - base) * grow
        face = unit(np.cross(c[1] - c[0], c[3] - c[0]))
        away = unit(c.mean(0) - middle)
        if face @ (away + 0.6 * UP) < 0: face = -face
        out.add(c, np.tile(unit(face * (1 - crown) + away * crown), (4, 1)), corner, np.array([[0, 1, 2], [0, 2, 3]]))
    return out


def as_is(prim):
    out = Plant()
    out.add(*prim[1:])
    return out


def wood(prim, least, share):
    """The branches without the stalks of the leaves (pieces of `least` triangles or fewer), decimated to a share."""
    import bpy
    _, p, n, uv, t = prim
    piece = islands(p, t)
    t = t[np.bincount(piece)[piece] > least]
    used, t = np.unique(t, return_inverse=True)
    t = t.reshape(-1, 3)
    me = bpy.data.meshes.new("wood")
    me.from_pydata(p[used].tolist(), [], t.tolist())
    layer = me.uv_layers.new(name="uv")
    layer.data.foreach_set("uv", uv[used][np.array([l.vertex_index for l in me.loops])].astype(np.float32).ravel())
    o = bpy.data.objects.new("wood", me)
    bpy.context.scene.collection.objects.link(o)
    bpy.context.view_layer.objects.active = o
    m = o.modifiers.new("less", "DECIMATE")
    m.ratio = share
    bpy.ops.object.modifier_apply(modifier="less")
    me = o.data
    for f in me.polygons: f.use_smooth = True
    me.calc_loop_triangles()
    loops = np.array([f.loops for f in me.loop_triangles]).reshape(-1)
    verts = np.array([l.vertex_index for l in me.loops])[loops]
    rows = np.hstack([np.array([v.co for v in me.vertices])[verts], np.array([c.vector for c in me.corner_normals])[loops], np.array([d.uv for d in me.uv_layers.active.data])[loops]])
    rows, index = np.unique(np.round(rows, 5), axis=0, return_inverse=True)
    out = Plant()
    out.add(rows[:, :3], rows[:, 3:6], rows[:, 6:], index.reshape(-1, 3))
    bpy.data.objects.remove(o)
    return out


# ---- the picture of a plant: cut outs of the scans side by side

class Atlas:
    """Pieces cut from the scans' maps, each in a place of its own: add() says where it is (u0, v0, u1, v1)."""
    def __init__(self, side=SIDE):
        self.side = side
        self.albedo = np.zeros((side, side, 3), np.float32)
        self.alpha = np.zeros((side, side), np.float32)
        self.normal = np.full((side, side, 3), (128, 128, 255), np.float32)
        self.arm = np.full((side, side, 3), (255, 200, 0), np.float32)
        self.x = self.y = self.row = 0

    def add(self, piece, scale=1.0, tone=None):
        albedo, alpha, normal, arm = piece
        h, w = max(2, round(alpha.shape[0] * scale)), max(2, round(alpha.shape[1] * scale))
        if self.x + w + 4 > self.side: self.x, self.y, self.row = 0, self.y + self.row + 6, 0
        if self.y + h + 2 > self.side: raise ValueError("the atlas is full")
        def size(a): return np.asarray(Image.fromarray(np.clip(a, 0, 255).astype(np.uint8)).resize((w, h), Image.LANCZOS)).astype(np.float32)
        x, y = self.x + 2, self.y + 1
        at = np.s_[y:y + h, x:x + w]
        mask = size(alpha * 255) / 255
        paint = size(albedo)
        self.albedo[at], self.alpha[at], self.normal[at], self.arm[at] = tone(paint) if tone else paint, mask, size(normal), size(arm)
        self.x, self.row = self.x + w + 6, max(self.row, h)
        return np.array([x, y, x + w, y + h]) / self.side


def cut(scan, box, turn=0):
    """The box (u0, v0, u1, v1) of a scan's maps, tight round what is in it; `turn` quarter turns to the left (the normals turn with it)."""
    x0, y0, x1, y1 = (int(round(b * SIDE)) for b in box)
    maps = [scan.albedo[y0:y1, x0:x1], scan.alpha[y0:y1, x0:x1], scan.normal[y0:y1, x0:x1], scan.arm[y0:y1, x0:x1]]
    solid = maps[1] > 0.3
    rows, cols = np.flatnonzero(solid.any(1)), np.flatnonzero(solid.any(0))
    maps = [m[rows[0]:rows[-1] + 1, cols[0]:cols[-1] + 1].copy() for m in maps]
    for _ in range(turn):
        maps = [np.rot90(m).copy() for m in maps]
        x, y = maps[2][..., 0].copy(), maps[2][..., 1].copy()
        maps[2][..., 0], maps[2][..., 1] = 255 - y, x
    return maps


def spots(alpha, least=300):
    """The boxes of the separate things of a mask."""
    small = alpha[::2, ::2] > 0.5
    label = np.where(small, np.arange(small.size).reshape(small.shape) + 1, 0)
    while True:
        new = label.copy()
        for axis in (0, 1):
            for s in (1, -1): new = np.maximum(new, np.where(small, np.roll(new, s, axis), 0))
        flat = np.r_[0, new.ravel()]
        new = np.where(small, flat[new], 0)
        if (new == label).all(): break
        label = new
    out = []
    for k, n in zip(*np.unique(label[small], return_counts=True)):
        if n * 4 < least: continue
        y, x = np.nonzero(label == k)
        out.append(np.array([x.min(), y.min(), x.max() + 1, y.max() + 1]) * 2 / alpha.shape[0])
    return out


def filled(rgb, alpha):
    """The colour carried past the edge of the cut out: the lighter mips do not bring in what was behind."""
    import plants
    a = alpha[..., None]
    out, have = rgb.copy(), alpha > 0.5
    for radius in (2, 6, 18, 60):
        num, den = plants.box_blur((rgb * a).astype(np.float64), radius), plants.box_blur(np.repeat(a, 3, 2).astype(np.float64), radius)
        put = ~have & (den[..., 0] > 1e-3)
        out[put] = (num / np.maximum(den, 1e-6))[put]
        have |= put
    out[~have] = (rgb * a).sum((0, 1)) / max(a.sum(), 1)
    return out


def write(tex, name, maps, solid=1.0):
    maps.arm = maps.arm.copy()
    maps.arm[..., 1], maps.arm[..., 2] = np.maximum(maps.arm[..., 1], 185), 0   # (a leaf scanned under lamps shines like wax: a whole bush of them mirrors the sky)
    maps.albedo = filled(maps.albedo, maps.alpha)
    rgba = np.dstack([np.clip(maps.albedo, 0, 255), np.clip(maps.alpha * solid, 0, 1) * 255]).astype(np.uint8)
    Image.fromarray(rgba, "RGBA").save(tex / f"flora_{name}_albedo.png", optimize=True)
    for kind in ("normal", "arm"): Image.fromarray(np.clip(getattr(maps, kind), 0, 255).astype(np.uint8)).save(tex / f"flora_{name}_{kind}.jpg", quality=88)


# ---- the plant from the side, for the cards of far away

def portrait(plant, maps, yaw, wide, tall, w, h, slab=None):
    """What an eye very far away sees at `yaw`: (albedo, alpha, normal), w x h; the box is wide x tall from the ground up. `slab`: only what lies
    between these depths."""
    p, n, uv, t = plant.arrays()
    right, front = np.array([math.cos(yaw), 0, -math.sin(yaw)]), np.array([math.sin(yaw), 0, math.cos(yaw)])
    over = 2
    W, H = w * over, h * over
    x, y, z = (p @ right / wide + 0.5) * W, (1 - p[:, 1] / tall) * H, p @ front
    if slab is not None:
        depth = z[t].mean(1)
        t = t[(depth >= slab[0]) & (depth < slab[1])]
    q = np.stack([x, y], 1)[t]
    e1, e2 = q[:, 1] - q[:, 0], q[:, 2] - q[:, 0]
    long = np.maximum(np.linalg.norm(e1, axis=1), np.linalg.norm(e2, axis=1))
    colour, normal = np.zeros((H * W, 3), np.float32), np.zeros((H * W, 3), np.float32)
    near = np.full(H * W, -1e9)
    side = maps.alpha.shape[0]
    for steps in np.unique(np.ceil(long * 1.3).astype(int)):
        at = np.flatnonzero(np.ceil(long * 1.3).astype(int) == steps)
        steps = max(int(steps), 1)
        i, j = np.meshgrid(np.arange(steps + 1), np.arange(steps + 1))
        inside = i + j <= steps
        b1, b2 = i[inside] / steps, j[inside] / steps
        b = np.stack([1 - b1 - b2, b1, b2], 1)
        for some in np.array_split(at, max(1, len(at) * len(b) // 2000000)):
            tri = t[some]
            px, py, pz = (np.einsum("kc,tc->tk", b, v[tri]).ravel() for v in (x, y, z))
            tuv = np.einsum("kc,tcd->tkd", b, uv[tri]).reshape(-1, 2)
            sx, sy = ((tuv[:, 0] % 1) * side).astype(int) % side, ((tuv[:, 1] % 1) * side).astype(int) % side
            ix, iy = px.astype(int), py.astype(int)
            ok = (maps.alpha[sy, sx] > 0.45) & (ix >= 0) & (ix < W) & (iy >= 0) & (iy < H)
            nn = np.repeat(unit(n[tri].mean(1)), len(b), 0)[ok]
            ix, iy, pz, sx, sy = ix[ok], iy[ok], pz[ok], sx[ok], sy[ok]
            cell = iy * W + ix
            order = np.argsort(pz, kind="stable")
            cell, pz, sx, sy, nn = cell[order], pz[order], sx[order], sy[order], nn[order]
            top = np.full(H * W, -1)
            top[cell] = np.arange(len(cell))   # (the nearest is written last)
            c = np.flatnonzero(top >= 0)
            k = top[c]
            win = pz[k] > near[c]
            c, k = c[win], k[win]
            near[c] = pz[k]
            colour[c] = maps.albedo[sy[k], sx[k]] * (maps.arm[sy[k], sx[k], :1] / 255) ** 0.35
            normal[c] = np.stack([nn[k] @ right, nn[k][:, 1], np.abs(nn[k] @ front) + 0.25], 1)
    hit = near > -1e8
    if hit.any():   # (what is behind is in the shade of what is in front)
        deep = np.clip((near - near[hit].min()) / max(np.ptp(near[hit]), 1e-6), 0, 1)
        colour *= (0.74 + 0.26 * deep)[:, None]
    def less(a): return a.reshape(h, over, w, over, -1).mean((1, 3))
    a = less(hit.astype(np.float32))[..., 0]
    colour = less(colour) / np.maximum(a, 1e-3)[..., None]
    normal = unit(less(normal) / np.maximum(a, 1e-3)[..., None] + [0, 0, 1e-3])
    normal[a < 0.02] = [0, 0, 1]
    return colour, a, (normal * 0.5 + 0.5) * 255


def cards(plants, maps, round_, cuts=3):
    """The plants as cards: `cuts` upright planes through the middle of each. Returns their light versions and their picture."""
    out = []
    atlas = Atlas(1024)
    cell_w, cell_h = 1024 // cuts - 8, 1024 // len(plants) - 8
    for i, plant in enumerate(plants):
        p = plant.arrays()[0]
        wide, tall = 2 * np.abs(p[:, [0, 2]]).max() * 1.02, p[:, 1].max() * 1.02
        k = min(cell_w / wide, cell_h / tall)
        w, h = int(wide * k), int(tall * k)
        light = Plant()
        for c in range(cuts):
            yaw = math.pi * (c + 0.17 * i) / cuts
            right, front = np.array([math.cos(yaw), 0, -math.sin(yaw)]), np.array([math.sin(yaw), 0, math.cos(yaw)])
            colour, alpha, normal = portrait(plant, maps, yaw, wide, tall, w, h)
            x, y = c * (cell_w + 8) + 4, i * (cell_h + 8) + 4
            at = np.s_[y:y + h, x:x + w]
            atlas.albedo[at], atlas.alpha[at], atlas.normal[at] = colour, alpha, normal
            u0, v0, u1, v1 = np.array([x, y, x + w, y + h]) / 1024
            q = np.array([-right * wide / 2 + UP * tall, right * wide / 2 + UP * tall, right * wide / 2, -right * wide / 2])
            light.add(q, unit(UP + np.array([-right, right, right, -right]) * round_), np.array([[u0, v0], [u1, v0], [u1, v1], [u0, v1]]), np.array([[0, 2, 1], [0, 3, 2]]))
        out.append(light)
    atlas.arm[...] = (255, 205, 0)
    return out, atlas


# ---- the plants

def in_box(uv, box): return (uv[..., 0] >= box[0]) & (uv[..., 1] >= box[1]) & (uv[..., 0] <= box[2]) & (uv[..., 1] <= box[3])


def graded(scan, box, gain, grey_share=0.0):
    """The colour of a part of a scan's picture, times `gain`, part of the way to grey."""
    out = Atlas()
    out.albedo, out.alpha, out.normal, out.arm = scan.albedo.copy(), scan.alpha.copy(), scan.normal, scan.arm
    y, x = np.mgrid[0:SIDE, 0:SIDE] / SIDE
    at = in_box(np.stack([x, y], -1), box)
    part = out.albedo[at] * np.array(gain, np.float32)
    out.albedo[at] = part + (part.mean(1, keepdims=True) - part) * grey_share
    return out


def rosette(rng, spread, lean): return rng.uniform(0, 2 * math.pi), spread * math.sqrt(rng.random()), lean * rng.random() ** 0.8


def blade(plant, box, foot, yaw, lean, length, width, bend, steps, twist=0.0):
    """A strip of a picture (its foot at the bottom of the box) standing at `foot`, leaning out toward `yaw` and bent down by `bend` along it."""
    out, side = np.array([math.cos(yaw), 0, math.sin(yaw)]), np.array([-math.sin(yaw), 0, math.cos(yaw)])
    side = side * math.cos(twist) + out * math.sin(twist)
    at, p, n = np.array(foot, float), [], []
    for i in range(steps + 1):
        a = lean + bend * (i / steps) ** 1.5
        along = out * math.sin(a) + UP * math.cos(a)
        face = unit(np.cross(side, along))
        if face[1] < 0: face = -face
        p += [at - side * width / 2, at + side * width / 2]
        n += [unit(face * 0.55 + UP * 0.6 + out * 0.25)] * 2
        if i < steps: at = at + along * length / steps
    v = np.linspace(box[3], box[1], steps + 1)
    uv = np.stack([np.tile([box[0], box[2]], steps + 1), np.repeat(v, 2)], 1)
    t = np.array([[2 * i, 2 * i + 1, 2 * i + 3] for i in range(steps)] + [[2 * i, 2 * i + 3, 2 * i + 2] for i in range(steps)])
    plant.add(np.array(p), np.array(n), uv, t)
    return at


def mastics(cache, report):
    """The mastic (its cousin Searsia lucida): dense, dark and round, 2 m wide; the big one, Searsia burchellii, 3.4 m."""
    rng = np.random.default_rng(601)
    lucida, box = Scan(cache, "searsia_lucida"), (0, 0, 0.62, 0.42)
    maps = graded(lucida, box, (0.74, 0.80, 0.56))
    names = sorted(lucida.meshes, key=lambda k: -len(lucida.meshes[k][0][4]))   # (from the tallest to the smallest)

    def made(name, keep, grow, share):
        bark, leaf, twigs = lucida.meshes[name]
        return Plant().put(leaves(lucida, leaf, keep, grow, rng)).put(as_is(twigs)).put(wood(bark, 9, share))
    young = [made(names[4], 1.0, 1.0, 0.16), made(names[5], 1.0, 1.05, 0.3), made(names[3], 0.75, 1.1, 0.08)]
    out = []
    for k, (first, second, third) in enumerate(((0, 1, 1), (2, 1, 0), (0, 0, 1))):
        m = Plant().put(young[first].fit(1.45, 1.35, 0.30), (0.1, 0, 0), 0.7 * k)
        for i, (who, wide, tall) in enumerate(((second, 1.1, 1.0), (third, 1.1, 0.95), (1, 1.0, 0.85), (1, 0.9, 0.75))):
            a = 1.57 * i + 0.6 * k + rng.normal(0, 0.2)
            m.put(young[who].fit(wide, tall, 0.26), (0.48 * math.cos(a), 0, 0.48 * math.sin(a)), rng.uniform(0, 6.3))
        out.append(m)
    big = []
    for k, keep in ((0, 0.55), (1, 0.6), (2, 0.65)):
        m = Plant().put(made(names[k], keep, 1.25, 0.05).fit(2.6, 2.3, 0.4), (0.2, 0, 0.1))
        for i, (who, wide, tall) in enumerate(((2, 1.8, 1.7), (0, 1.7, 1.45), (0, 1.6, 1.3), (1, 1.4, 1.1), (1, 1.4, 1.0))):
            a = 1.26 * i + 0.8 * k + rng.normal(0, 0.2)
            m.put(young[who].fit(wide, tall, 0.35), (0.95 * math.cos(a), 0, 0.95 * math.sin(a)), rng.uniform(0, 6.3))
        big.append(m)
    report["mastic"], report["mastic_big"] = out, big
    return maps


def brooms(cache, report):
    """The broom (the wild rooibos, of its family, for the green rods) in flower: sprays of small yellow flowers put together from photographed petals."""
    rng = np.random.default_rng(602)
    scan, petals = Scan(cache, "wild_rooibos_bush"), Scan(cache, "didelta_spinosa", shapes=False)
    maps = graded(scan, (0, 0, 0.62, 0.16), (0.95, 1.12, 0.62))
    petal = cut(petals, (0.83, 0.17, 0.88, 0.40))
    from PIL import ImageDraw
    one = Image.fromarray(np.dstack([np.clip(petal[0] * (1.18, 1.02, 0.42), 0, 255), petal[1] * 255]).astype(np.uint8), "RGBA")
    spray = Image.new("RGBA", (240, 240))
    d = ImageDraw.Draw(spray)
    d.line([(120, 239), (116, 130), (124, 40)], fill=(96, 112, 48, 255), width=5)
    for fx, fy, k, out_to in ((62, 168, 1.0, -50), (178, 140, 1.0, 48), (84, 84, 0.85, -32), (142, 50, 0.7, 14)):   # (each a banner of two petals, two wings and the keel)
        d.line([(120, fy + 34), (fx, fy)], fill=(110, 122, 52, 255), width=4)
        shade = rng.uniform(0.84, 1.0)
        for turn, s, dark in ((-34, 1.0, 0.9), (30, 1.0, 1.0), (-2, 1.05, 0.95), (-104, 0.8, 0.86), (100, 0.8, 0.82), (180, 0.75, 0.72)):
            leaf = one.resize((round(27 * k * s), round(52 * k * s)), Image.LANCZOS)
            leaf = Image.fromarray((np.asarray(leaf) * np.array([shade * dark, shade * dark, shade * dark, 1])).astype(np.uint8), "RGBA")
            big = Image.new("RGBA", (130, 130))
            big.alpha_composite(leaf, (65 - leaf.width // 2, 65 - leaf.height))
            big = big.rotate(-turn - out_to + rng.normal(0, 8), Image.BICUBIC)
            spray.alpha_composite(big, (max(0, fx - 65), max(0, fy - 65)))
    im = np.asarray(spray.resize((132, 132), Image.LANCZOS)).astype(np.float32)
    x, y = 4, 146   # (a place of the picture that no part of the scan reads)
    solid = im[..., 3] / 255
    spot = np.s_[y:y + 132, x:x + 132]
    free = maps.alpha[spot].max()
    maps.albedo[spot], maps.alpha[spot] = im[..., :3], solid
    maps.normal, maps.arm = maps.normal.copy(), maps.arm.copy()
    maps.normal[spot] = (128, 128, 255)
    relief = solid * (im[..., 0] / 255)
    maps.normal[spot][..., 0] = np.clip(128 - np.gradient(relief, axis=1) * 260, 0, 255)
    maps.normal[spot][..., 1] = np.clip(128 + np.gradient(relief, axis=0) * 260, 0, 255)
    maps.arm[spot] = (255, 190, 0)
    box = np.array([x, y, x + 132, y + 132]) / SIDE
    print(f"  the broom's spray over the scan's twigs: alpha {free:.2f}")
    out = []
    for k, name in enumerate(list(scan.meshes)[1:4]):
        parts = {q[0].rsplit("_", 1)[1]: q for q in scan.meshes[name]}
        bush = Plant().put(leaves(scan, parts["leaves"], 1.0, 1.15, rng)).put(as_is(parts["twigs"])).put(wood(parts["bush"], 20, 0.3))
        plant = Plant().put(bush.fit(1.15, 0.95), (0.05, 0, 0)).put(bush.fit(0.95, 0.8), (-0.2, 0, 0.2), 2.4).fit(1.35, 1.2, 0.2)
        p = plant.arrays()[0]
        middle = np.array([0, 0.3, 0])
        away = unit(p - middle)
        rim = np.flatnonzero((np.linalg.norm((p - middle) * [1, 0.95, 1], axis=1) > 0.38) & (p[:, 1] > 0.3))
        for i in rng.choice(rim, 620):
            d = unit(away[i] * [0.8, 1, 0.8] + UP * 0.35 + rng.normal(0, 0.42, 3))
            yaw, lean = math.atan2(d[2], d[0]), math.acos(np.clip(d[1], -1, 1))
            blade(plant, box, p[i] - d * 0.02 + rng.normal(0, 0.012, 3), yaw, lean, *([rng.uniform(0.05, 0.08)] * 2), 0.2, 1, rng.uniform(-1.5, 1.5))
        out.append(plant)
    report["broom"] = out
    return maps


def straw(cache, report):
    """Tussocks of dry grass: photographed dry blades, bent out all round, some green still at the heart, and a few tall stems in seed."""
    rng = np.random.default_rng(603)
    dry, green, seed = Scan(cache, "grass_medium_02", True, False), Scan(cache, "grass_medium_02", False, False), Scan(cache, "grass_medium_01", True, False)
    atlas, blades, fresh = Atlas(), [], []
    boxes = sorted((b for b in spots(dry.alpha) if b[3] - b[1] > 0.3), key=lambda b: b[0])
    for b in boxes: blades.append((atlas.add(cut(dry, b), 0.6, lambda c: (c + (c.mean(-1, keepdims=True) - c) * 0.25) * (0.94, 0.93, 0.76)), (b[2] - b[0]) / (b[3] - b[1])))
    for b in boxes[:3] + boxes[-2:]: fresh.append((atlas.add(cut(green, b), 0.4, lambda c: c * (1.05, 1.0, 0.72)), (b[2] - b[0]) / (b[3] - b[1])))
    heads = []
    for b in ((0.850, 0.016, 0.889, 0.160), (0.924, 0.015, 0.981, 0.185), (0.944, 0.227, 0.977, 0.503), (0.683, 0.293, 0.702, 0.510)):
        piece = cut(seed, b)
        heads.append((atlas.add(piece, 1.0, lambda c: np.minimum(c, 225) * (0.88, 0.84, 0.66)), piece[1].shape[1] / piece[1].shape[0]))
    stem = atlas.add(cut(seed, (0.781, 0.30, 0.7875, 0.50)), 1.0, lambda c: c * (0.92, 0.88, 0.66))
    out = []
    for k in range(3):
        plant = Plant()
        for i in range(230):
            yaw, off, lean = rosette(rng, 0.11, 0.85)
            box, thin = blades[rng.integers(len(blades))] if rng.random() > 0.12 else fresh[rng.integers(len(fresh))]
            length = rng.uniform(0.26, 0.54) * (1.1 - 0.35 * lean)
            blade(plant, box, (math.cos(yaw) * off, -0.03, math.sin(yaw) * off), yaw + rng.normal(0, 0.35), lean, length, max(0.004, min(length * thin * 0.42, 0.017)), rng.uniform(0.15, 1.35), 4, rng.normal(0, 0.5))
        for i in range((4, 9, 2)[k]):
            yaw, off, lean = rosette(rng, 0.07, 0.3)
            length, bend = rng.uniform(0.38, 0.56), rng.uniform(0.1, 0.4)
            top = blade(plant, stem, (math.cos(yaw) * off, -0.03, math.sin(yaw) * off), yaw, lean, length, 0.0035, bend, 3)
            box, wide = heads[(i + k) % 4]
            tall = rng.uniform(0.11, 0.17)
            for twist in (0.0, 1.57): blade(plant, box, top - UP * 0.03, yaw, lean + bend, tall, tall * wide, 0.35, 2, twist)
        out.append(plant)
    report["drygrass"] = out
    return atlas


def lavenders(cache, report):
    """Lavender: a cushion of narrow grey leaves and the spikes over it (a photographed spike of its family, in its colour)."""
    rng = np.random.default_rng(604)
    grass, mint = Scan(cache, "grass_medium_02", False, False), Scan(cache, "shrub_03", False, False)
    atlas = Atlas(512)

    def violet(c):
        light = c.mean(-1, keepdims=True)
        return np.clip(light * np.array([0.80, 0.68, 1.05]) + np.array([16, 10, 24]), 0, 255)
    whorls = cut(mint, (0.03, 0.905, 0.42, 0.99), 3)

    def full(shifts):
        """The spike with its whorls close together: the photograph over itself, moved along and turned over."""
        maps, n = [m.copy() for m in whorls], len(whorls[1])
        for s, mirror in shifts:
            other = [np.roll(m, s, 0) for m in whorls]
            if mirror: other = [m[:, ::-1] for m in other]
            put = other[1] > 0.4
            put[:max(s, 0)] = False
            for a, b in zip(maps, other): a[put] = b[put] * (0.86 if a is maps[0] else 1)
        return maps
    spike = atlas.add(full(((15, True),)), 0.8, violet)
    spike2 = atlas.add(full(((9, True), (19, False))), 0.8, violet)
    stem = atlas.add(cut(mint, (0.50, 0.93, 0.92, 0.985), 3), 0.5, lambda c: (c + (c.mean(-1, keepdims=True) - c) * 0.5) * (0.92, 1.1, 0.86))
    leaf = [atlas.add(cut(grass, b), 0.42, lambda c: (c + (c.mean(-1, keepdims=True) - c) * 0.45) * (1.02, 1.12, 1.02)) for b in spots(grass.alpha) if b[3] - b[1] > 0.4 and b[2] - b[0] < 0.18][:4]
    out = []
    for k in range(3):
        plant = Plant()
        for i in range(190):
            yaw, off, lean = rosette(rng, 0.17, 1.0)
            blade(plant, leaf[rng.integers(len(leaf))], (math.cos(yaw) * off, rng.uniform(-0.02, 0.1), math.sin(yaw) * off), yaw + rng.normal(0, 0.5), lean, rng.uniform(0.14, 0.30), 0.011, rng.uniform(-0.2, 0.5), 2, rng.normal(0, 0.7))
        for i in range(130):
            yaw, off, lean = rosette(rng, 0.17, 0.62)
            bend = rng.uniform(-0.15, 0.2)
            top = blade(plant, stem, (math.cos(yaw) * off, 0.0, math.sin(yaw) * off), yaw, lean, rng.uniform(0.32, 0.50), 0.006, bend, 2)
            box = spike if i % 3 else spike2
            tall = rng.uniform(0.06, 0.13)
            for twist in (0.0, 1.57): blade(plant, box, top - UP * 0.02, yaw, lean + bend, tall, tall * 0.17, 0.1, 1, twist)
        out.append(plant)
    report["lavender"] = out
    return atlas


def ferns(cache, report):
    """The ferns of the water and those of the wood: the scan as it is."""
    scan = Scan(cache, "fern_02")
    maps = graded(scan, (0, 0, 1, 1), (0.95, 0.98, 0.80))
    big = [as_is(q[0]) for q in sorted(scan.meshes.values(), key=lambda q: -len(q[0][4]))]
    report["ferns"] = [big[k].fit(1.15, 0.52, 0.03) for k in (0, 1, 2)]
    report["wood_fern"] = [Plant().put(big[a].fit(1.25, 0.6)).put(big[b].fit(0.8, 0.42), (0.42, 0, 0.3), 2.0).fit(1.55, 0.62, 0.03) for a, b in ((0, 3), (1, 2), (1, 3))]
    return maps


# plant -> the share of its leaves or blades that its light version keeps, and how much wider (blades) or bigger (leaves) they are
THIN = {"drygrass": (0.24, 2.6), "lavender": (0.3, 2.0), "mastic": (0.13, 2.3), "mastic_big": (0.09, 2.7), "broom": (0.2, 1.9)}


def thinned(plant, share, grow, rng):
    """The plant with a share of its strips and leaves, each wider for those that are gone, and the few big pieces of its wood as they are."""
    p, n, uv, t = plant.arrays()
    piece = islands(p, t)
    order = np.argsort(piece, kind="stable")
    starts = np.r_[0, np.flatnonzero(np.diff(piece[order])) + 1, len(order)]
    out = Plant()
    for a, b in zip(starts[:-1], starts[1:]):
        tri = t[order[a:b]]
        if b - a > 8 or rng.random() > share: continue   # (twigs and stalks are thinner than a pixel from there)
        at = np.unique(tri)
        q = p[at]
        if len(at) == 4 and b - a == 2 and np.ptp(uv[at], axis=0).min() > 0:   # a leaf: bigger round its middle
            out.add(q.mean(0) + (q - q.mean(0)) * grow, n[at], uv[at], np.searchsorted(at, tri))
        elif len(at) % 2 == 0 and b - a == len(at) - 2:   # a strip: its rows wider, every other one
            rows = np.arange(0, len(at), 2)
            if len(rows) >= 5: rows = rows[::2]
            left, right = q[rows], q[rows + 1]
            middle, half = (left + right) / 2, (right - left) / 2 * grow
            k = len(rows)
            out.add(np.stack([middle - half, middle + half], 1).reshape(-1, 3), n[at][np.stack([rows, rows + 1], 1).ravel()], uv[at][np.stack([rows, rows + 1], 1).ravel()],
                np.array([[2 * i, 2 * i + 1, 2 * i + 3] for i in range(k - 1)] + [[2 * i, 2 * i + 3, 2 * i + 2] for i in range(k - 1)]))
    return out


def build(cache, models, tex_dir, tex, only=None):
    """Every plant's three variants and their light versions; returns the triangles of each."""
    import bpy
    bpy.ops.wm.read_factory_settings(use_empty=True)
    count = {}
    for name, make, solid in (("mastic", mastics, 1.0), ("broom", brooms, 1.0), ("straw", straw, 1.0), ("lavender", lavenders, 1.0), ("fern", ferns, 1.0)):
        if only and name not in only: continue
        report = {}
        maps = make(cache, report)
        write(tex_dir, name, maps, solid)
        look = {"leaves": {**{"albedo": f"{tex}/flora_{name}_albedo.png"}, **{k: f"{tex}/flora_{name}_{k}.jpg" for k in ("normal", "arm")}, "cutout": True}}
        for plant, variants in report.items():
            for i, v in enumerate(variants):
                m = Mesh()
                p, n, uv, t = v.arrays()
                m.add("leaves", p, n, uv, t.ravel())
                m.save(models / f"flora_{plant}_{i}.gltf", look)
                count[f"{plant}_{i}"] = len(t)
            if plant in THIN:   # (its light version is itself with fewer and wider blades or bigger leaves: the light falls on it the same way)
                for i, v in enumerate(variants):
                    m = Mesh()
                    p, n, uv, t = thinned(v, *THIN[plant], np.random.default_rng(640 + i)).arrays()
                    m.add("leaves", p, n, uv, t.ravel())
                    m.save(models / f"flora_{plant}_{i}_far.gltf", look)
                    count[f"{plant}_{i}_far"] = len(t)
                continue
            light, atlas = cards(variants, maps, 0.35)
            atlas.albedo = filled(atlas.albedo, atlas.alpha)
            Image.fromarray(np.dstack([np.clip(atlas.albedo, 0, 255), np.clip(atlas.alpha * 1.1, 0, 1) * 255]).astype(np.uint8), "RGBA").save(tex_dir / f"flora_{plant}_far.png", optimize=True)
            for i, v in enumerate(light):
                m = Mesh()
                p, n, uv, t = v.arrays()
                m.add("leaves", p, n, uv, t.ravel())
                m.save(models / f"flora_{plant}_{i}_far.gltf", {"leaves": {"albedo": f"{tex}/flora_{plant}_far.png", "cutout": True}})
    return count


if __name__ == "__main__":
    import argparse
    from pathlib import Path
    pack = Path(__file__).resolve().parents[3] / "assets" / "realistic"
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--only", help="mastic, broom, straw, lavender, fern")
    args = ap.parse_args()
    print(build(pack / ".cache", pack / "models", pack / "tex", "../tex", args.only and args.only.split(",")))
