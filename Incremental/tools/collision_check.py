# What the player sees against what they bump into, model by model: the real shape of each mesh of the realistic look between the height of a
# step (0.4 m: lower is walked over) and the head (1.8 m), against the solids it has: `solids` of look_real.json for the look's own pieces,
# colliders.json for the game's elements (drawn with the look's models). For each one it prints
#   bare   m2 of mesh in the body's way with no solid within 15 cm (walked through)
#   wall   m2 of solid with no mesh within 25 cm of it (an invisible wall)
# and, with --out <dir>, a plan of each at scale 1 (grey = mesh, red = bare, blue outline = solid).
#
#   python -I Incremental/tools/collision_check.py [--out <dir>] [--only a,b] [--all] [--bare 0.5] [--wall 0.5]
#
# A report, not a test: ivy, twigs, crowns, planks one walks on and roofs lower than the head come out as bare and are meant to be. What is meant to be walked through is in `soft` of look_real.json. The test `incremental_look` checks the rest: that every
# model that is placed is either in `solids` or in `soft`, and that nothing solid stands on a path.
import json, math, multiprocessing, os, sys
import numpy as np

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "assets")
DATA = os.path.join(ROOT, "data", "incremental")
CELL, LOW, HIGH = 0.05, 0.4, 1.8
TYPES = {5120: np.int8, 5121: np.uint8, 5122: np.int16, 5123: np.uint16, 5125: np.uint32, 5126: np.float32}
SIZES = {"SCALAR": 1, "VEC2": 2, "VEC3": 3, "VEC4": 4, "MAT4": 16}


def load(path):
    if path.endswith(".glb"):
        raw = open(path, "rb").read()
        n = int.from_bytes(raw[12:16], "little")
        g, bufs = json.loads(raw[20:20 + n]), [raw[28 + n:]]
    else:
        g = json.load(open(path, encoding="utf-8"))
        bufs = [open(os.path.join(os.path.dirname(path), b["uri"]), "rb").read() for b in g["buffers"]]

    def acc(i):
        a = g["accessors"][i]
        v = g["bufferViews"][a["bufferView"]]
        dt, n = np.dtype(TYPES[a["componentType"]]), SIZES[a["type"]]
        start, stride = v.get("byteOffset", 0) + a.get("byteOffset", 0), v.get("byteStride", 0) or dt.itemsize * n
        raw = np.frombuffer(bufs[v["buffer"]], np.uint8)
        idx = start + np.arange(a["count"])[:, None] * stride + np.arange(dt.itemsize * n)[None, :]
        out = raw[idx].copy().view(dt).reshape(a["count"], n)
        if a.get("normalized"): out = out.astype(np.float32) / np.iinfo(dt).max
        return out

    tris = []

    def walk(n, m):
        nd = g["nodes"][n]
        if "matrix" in nd: local = np.array(nd["matrix"], float).reshape(4, 4).T
        else:
            x, y, z, w = nd.get("rotation", [0, 0, 0, 1])
            r = np.array([[1-2*(y*y+z*z), 2*(x*y-z*w), 2*(x*z+y*w)], [2*(x*y+z*w), 1-2*(x*x+z*z), 2*(y*z-x*w)], [2*(x*z-y*w), 2*(y*z+x*w), 1-2*(x*x+y*y)]])
            local = np.eye(4)
            local[:3, :3] = r * np.array(nd.get("scale", [1, 1, 1]))
            local[:3, 3] = nd.get("translation", [0, 0, 0])
        m = m @ local
        if "mesh" in nd:
            for p in g["meshes"][nd["mesh"]]["primitives"]:
                pos = acc(p["attributes"]["POSITION"]).astype(float) @ m[:3, :3].T + m[:3, 3]
                ix = acc(p["indices"]).ravel().astype(int) if "indices" in p else np.arange(len(pos))
                tris.append(pos[ix].reshape(-1, 3, 3))
        for c in nd.get("children", []): walk(c, m)

    for n in g["scenes"][g.get("scene", 0)]["nodes"]: walk(n, np.eye(4))
    return np.concatenate(tris) if tris else np.zeros((0, 3, 3))


def euler(rot):   # Ry Rx Rz, degrees
    y, x, z = (math.radians(a) for a in (rot or [0, 0, 0]))
    ry = np.array([[math.cos(y), 0, math.sin(y)], [0, 1, 0], [-math.sin(y), 0, math.cos(y)]])
    rx = np.array([[1, 0, 0], [0, math.cos(x), -math.sin(x)], [0, math.sin(x), math.cos(x)]])
    rz = np.array([[math.cos(z), -math.sin(z), 0], [math.sin(z), math.cos(z), 0], [0, 0, 1]])
    return ry @ rx @ rz


def shape(kind, size):
    if kind == "cylinder":
        a = np.linspace(0, 2 * math.pi, 17)
        lo = np.stack([np.cos(a) * size[0] / 2, 0 * a, np.sin(a) * size[0] / 2], 1)
        hi = np.stack([np.cos(a) * size[2] / 2, 0 * a + size[1], np.sin(a) * size[2] / 2], 1)
        return np.concatenate([np.stack([lo[:-1], lo[1:], hi[1:]], 1), np.stack([lo[:-1], hi[1:], hi[:-1]], 1)])
    c = np.array([[x, y, z] for x in (-.5, .5) for y in (-.5, .5) for z in (-.5, .5)]) * np.array(size)
    if kind == "blob": c = c * 0.8
    q = [(0, 1, 3, 2), (4, 5, 7, 6), (0, 1, 5, 4), (2, 3, 7, 6), (0, 2, 6, 4), (1, 3, 7, 5)]
    return np.array([[c[a], c[b], c[d]] for a, b, d, e in q] + [[c[a], c[d], c[e]] for a, b, d, e in q])


class Library:
    def __init__(self):
        self.models, self.files = {}, {}
        look = json.load(open(os.path.join(DATA, "look_real.json"), encoding="utf-8"))
        base = os.path.join(DATA, "visuals_incremental.json")
        for path in (base, os.path.join(DATA, "visuals_real.json")):
            if os.path.exists(path): self.models.update(json.load(open(path, encoding="utf-8"))["visuals"]["models"])

    def variants(self, name):
        parts = self.models.get(name, {}).get("parts", [])
        n = max([len(p.get("models", [])) for p in parts] + [1])
        seen, out = set(), []
        for v in range(n):
            key = tuple((p["models"][v % len(p["models"])] if "models" in p else p.get("model", "")) for p in parts)
            if key in seen: continue
            seen.add(key)
            tris = []
            for p, f in zip(parts, key):
                size, m = p.get("size", [1, 1, 1]), euler(p.get("rot"))
                if f:
                    if f not in self.files:
                        full = os.path.join(ROOT, f)
                        self.files[f] = load(full) if os.path.exists(full) else np.zeros((0, 3, 3))
                    t = self.files[f] * np.array(size)
                else: t = shape(p["shape"], size)
                tris.append(t @ m.T + np.array(p.get("pos") or [0, 0, 0]))
            out.append(np.concatenate(tris) if tris else np.zeros((0, 3, 3)))
        return out


def points(tris, low, high):   # the mesh between two heights as points, a point every CELL or closer
    if not len(tris): return np.zeros((0, 2))
    t = tris[(tris[:, :, 1].max(1) > low) & (tris[:, :, 1].min(1) < high)]
    edge = np.max([np.linalg.norm(t[:, i] - t[:, (i + 1) % 3], axis=1) for i in range(3)], axis=0) if len(t) else np.zeros(0)
    out = []
    for n in (1, 3, 8, 20, 60, 200):
        need = np.ceil(edge / (0.7 * CELL))
        pick = t[(need <= n) & (need > {1: -1, 3: 1, 8: 3, 20: 8, 60: 20, 200: 60}[n])] if n < 200 else t[need > 60]
        if not len(pick): continue
        i, j = np.meshgrid(np.arange(n + 1), np.arange(n + 1), indexing="ij")
        ok = i + j <= n
        a, b = (i[ok] / n)[None, :, None], (j[ok] / n)[None, :, None]
        for k in range(0, len(pick), 400):
            q = pick[k:k + 400]
            p = (q[:, None, 0] * (1 - a - b) + q[:, None, 1] * a + q[:, None, 2] * b).reshape(-1, 3)
            out.append(p[(p[:, 1] > low) & (p[:, 1] < high)][:, [0, 2]])
    return np.concatenate(out) if out else np.zeros((0, 2))


def inside(solids, xz, grow=0.0):   # solids: (round, x, z, sx, sz, yaw, bottom, top)
    hit = np.zeros(len(xz), bool)
    for rnd, x, z, sx, sz, yaw, lo, hi in solids:
        if hi <= LOW or lo >= HIGH: continue
        d = xz - np.array([x, z])
        if rnd: hit |= np.hypot(d[:, 0], d[:, 1]) < sx + grow
        else:
            c, s = math.cos(math.radians(yaw)), math.sin(math.radians(yaw))
            lx, lz = np.abs(d @ np.array([c, -s])) - sx / 2, np.abs(d @ np.array([s, c])) - sz / 2
            hit |= np.hypot(np.maximum(lx, 0), np.maximum(lz, 0)) + np.minimum(np.maximum(lx, lz), 0) < max(grow, 1e-6)
    return hit


def measure(tris, solids):
    p = points(tris, LOW, HIGH)
    cells = np.unique(np.floor(p / CELL).astype(int), axis=0) if len(p) else np.zeros((0, 2), int)
    xz = (cells + 0.5) * CELL
    bare = ~inside(solids, xz, 0.15)
    # the solids' own cells far from any mesh; what a closed shape holds inside counts as mesh
    live = [s for s in solids if s[7] > LOW and s[6] < HIGH]
    wall = 0.0
    blank = np.zeros((0, 2))
    if live:
        reach = [max(s[3], s[4]) for s in live]
        lo = np.min([[s[1] - r, s[2] - r] for s, r in zip(live, reach)], 0)
        hi = np.max([[s[1] + r, s[2] + r] for s, r in zip(live, reach)], 0)
        gx, gz = np.arange(lo[0], hi[0], CELL), np.arange(lo[1], hi[1], CELL)
        X, Z = np.meshgrid(gx, gz, indexing="ij")
        solid = inside(live, np.stack([X.ravel(), Z.ravel()], 1)).reshape(X.shape)
        mesh = np.zeros(X.shape, bool)
        every = points(tris, 0.1, HIGH)
        if len(every):
            i = np.floor((every - lo) / CELL).astype(int)
            i = i[(i >= 0).all(1) & (i[:, 0] < X.shape[0]) & (i[:, 1] < X.shape[1])]
            mesh[i[:, 0], i[:, 1]] = True
        for _ in range(5):   # 25 cm round it
            g = mesh.copy()
            g[1:] |= mesh[:-1]; g[:-1] |= mesh[1:]; g[:, 1:] |= mesh[:, :-1]; g[:, :-1] |= mesh[:, 1:]
            mesh = g
        # the outside, from the edge in: what it does not reach is inside something
        out = np.zeros(X.shape, bool)
        out[0] = out[-1] = True; out[:, 0] = out[:, -1] = True
        out &= ~mesh
        while True:
            g = out.copy()
            g[1:] |= out[:-1]; g[:-1] |= out[1:]; g[:, 1:] |= out[:, :-1]; g[:, :-1] |= out[:, 1:]
            g &= ~mesh
            if (g == out).all(): break
            out = g
        empty = solid & out
        wall = empty.sum() * CELL * CELL
        blank = np.stack([X[empty], Z[empty]], 1)
    return xz, bare, bare.sum() * CELL * CELL, wall, blank


def draw(path, title, xz, bare, solids, blank):
    from PIL import Image, ImageDraw
    live = [s for s in solids if s[6] < HIGH]
    ext = max([1.0] + [float(np.abs(xz).max(initial=0))] + [max(abs(s[1]), abs(s[2])) + max(s[3], s[4]) / 2 for s in live]) + 0.4
    n = 460
    k = n / (2 * ext)
    im = Image.new("RGB", (n, n + 18), "white")
    d = ImageDraw.Draw(im)
    for q in np.arange(-math.ceil(ext), math.ceil(ext) + 1):
        d.line([(n / 2 + q * k, 0), (n / 2 + q * k, n)], fill=(232, 232, 232)); d.line([(0, n / 2 + q * k), (n, n / 2 + q * k)], fill=(232, 232, 232))
    r = max(1, k * CELL / 2)
    for p in blank: d.rectangle([n / 2 + p[0] * k - r, n / 2 + p[1] * k - r, n / 2 + p[0] * k + r, n / 2 + p[1] * k + r], fill=(190, 215, 255))
    for p, b in zip(xz, bare):
        d.rectangle([n / 2 + p[0] * k - r, n / 2 + p[1] * k - r, n / 2 + p[0] * k + r, n / 2 + p[1] * k + r], fill=(215, 40, 30) if b else (120, 120, 120))
    for rnd, x, z, sx, sz, yaw, lo, hi in live:
        col = (20, 60, 230) if hi > LOW else (150, 190, 240)
        if rnd: d.ellipse([n / 2 + (x - sx) * k, n / 2 + (z - sx) * k, n / 2 + (x + sx) * k, n / 2 + (z + sx) * k], outline=col, width=2)
        else:
            c, s = math.cos(math.radians(yaw)), math.sin(math.radians(yaw))
            q = [(n / 2 + (x + a * sx / 2 * c + b * sz / 2 * s) * k, n / 2 + (z - a * sx / 2 * s + b * sz / 2 * c) * k) for a, b in ((-1, -1), (1, -1), (1, 1), (-1, 1), (-1, -1))]
            d.line(q, fill=col, width=2)
    d.text((4, n + 3), title, fill="black")
    im.save(path)


def look_solids(boxes, variant=-1):
    return [(b[3] <= 0, b[0], b[1], b[2] / 2 if b[3] <= 0 else b[2], b[3], 0, b[5] if len(b) > 5 else -0.5, b[4]) for b in boxes if variant < 0 or len(b) < 7 or b[6] == variant]


def element_solids(cols, eid):
    e = cols.get(eid)
    if e is None: return None
    base = []
    if isinstance(e, dict): base, e = element_solids(cols, e["like"]) or [], e.get("add", [])
    for s in e:
        lo, hi = s.get("y", [0, 1])
        if "circle" in s: base = base + [(True, s["circle"][0], s["circle"][1], s["circle"][2], 0, 0, lo, hi)]
        else: base = base + [(False, *s["box"], s.get("yaw", 0), lo, hi)]
    return base


def one(job):
    (name, v, tris, solids, scale, _), out = job
    xz, bare, m2, wall, blank = measure(tris, solids)
    if out: draw(os.path.join(out, f"{name.replace(':', '_')}_{v}.png"), f"{name} v{v} x{scale:.2f} bare {m2:.2f} wall {wall:.2f}", xz, bare, solids, blank)
    return m2, wall


def main():
    a = sys.argv[1:]
    opt = lambda k, d: a[a.index(k) + 1] if k in a else d
    out, only, most_bare, most_wall = opt("--out", ""), opt("--only", ""), float(opt("--bare", "0.5")), float(opt("--wall", "0.5"))
    look = json.load(open(os.path.join(DATA, "look_real.json"), encoding="utf-8"))
    cols = json.load(open(os.path.join(DATA, "colliders.json"), encoding="utf-8"))["elements"]
    elements = json.load(open(os.path.join(DATA, "elements.json"), encoding="utf-8"))["elements"]
    lib = Library()
    own = look.get("elementSolids", {})
    soft = look.get("soft", [])
    story = json.load(open(os.path.join(DATA, "story.json"), encoding="utf-8")).get("props", [])
    count, big = {}, {}
    for p in look["decor"]:
        count[p["model"]] = count.get(p["model"], 0) + 1
        big[p["model"]] = max(big.get(p["model"], 0), p.get("scale", 1))
    for r in look["scatter"]:
        count.setdefault(r["model"], 0)
        big[r["model"]] = max(big.get(r["model"], 0), r.get("scale", [1, 1])[1])
    for p in story:
        if p.get("model"): count.setdefault(p["model"], 0); big.setdefault(p["model"], 1)
    rows = []
    wanted = lambda m: not only or m in only.split(",")
    for m in count:
        if not wanted(m): continue
        if (m in soft and "--all" not in a) or m.startswith("real_mountain"): continue
        rows.append((m, big[m], look["solids"].get(m, []), lib.variants(m), m in soft))
    placed = {p["element"] for p in json.load(open(os.path.join(DATA, "layout.json"), encoding="utf-8")).get("placements", [])}
    for eid in sorted(placed | set(cols)):
        e = elements.get(eid)
        if not e or not wanted("el:" + eid): continue
        s = element_solids(cols, eid)
        if s is None:
            f, o = e.get("footprint", [1, 1]), e.get("obstacle", 0)
            s = [] if o <= 0 else [(True, 0, 0, o, 0, 0, 0, e.get("height", 1))] if e.get("kind") == "node" else [(False, 0, 0, f[0], f[1], 0, 0, e.get("height", 1))]
        tris = []
        for p in e.get("parts", []):
            v = lib.variants(p["model"])[0]
            if len(v): tris.append((v * (p.get("scale") or 1)) @ euler(p.get("rot")).T + np.array(p.get("pos") or [0, 0, 0]))
        if eid in own: s = look_solids(own[eid])
        rows.append(("el:" + eid, 1, s, [np.concatenate(tris)] if tris else [np.zeros((0, 3, 3))], False))
    jobs = [(name, v, tris * scale, [(q[0], q[1] * scale, q[2] * scale, q[3] * scale, q[4] * scale, q[5], q[6] * scale, q[7] * scale) for q in (solids if name.startswith("el:") else look_solids(solids, v))], scale, walk)
            for name, scale, solids, variants, walk in rows for v, tris in enumerate(variants)]   # (at its largest scale: the body does not grow with the piece)
    if out: os.makedirs(out, exist_ok=True)
    fails = 0
    with multiprocessing.Pool() as pool:
        for (name, v, tris, solids, scale, walk), (m2, wall) in zip(jobs, pool.imap(one, [(j, out) for j in jobs])):
            bad = not walk and (m2 > most_bare or wall > most_wall)
            fails += bad
            if bad or "--all" in a:
                top = tris[:, :, 1].max() if len(tris) else 0
                print(f"{'!' if bad else ' '} {name:26s} v{v} x{scale:<4.2f} {len(solids):2d} solids  top {top:5.2f}  bare {m2:6.2f}  wall {wall:6.2f}{'  (soft)' if walk else ''}", flush=True)
    print(f"{fails} of {len(rows)} models go over the limits")
    return 0


if __name__ == "__main__": sys.exit(main())
