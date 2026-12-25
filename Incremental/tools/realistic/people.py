"""The people of the island: the other players of a shared game (four) and those who come back to the village (three). Persons made with MakeHuman's data: its body and its shapes (mpfb2, CC0), its photo skins, its clothes and
its hair (the assets of MakeHuman, CC0 since 2020; its images could already be taken as CC0 in the 1.1.1 package they are read from, see the README), dressed for work and
bound to the skeleton of the Mixamo clips of packs/full, so every clip of the game moves them. The clips are baked apart: clips.py."""
import gzip
import hashlib
import io
import json
import math
import re
import shutil
import tarfile
import urllib.request
from pathlib import Path
import numpy as np
from PIL import Image, ImageFilter

MPFB = "30c159e4632ce72a6c0c6ec9650987cf432608cc"   # github.com/makehumancommunity/mpfb2
DEB = ("http://archive.ubuntu.com/ubuntu/pool/universe/m/makehuman/makehuman-data_1.1.1-1_all.deb", "881a79c3a6640e2ecc579093f6895d161fd902856504b123ef750e843f4304a7")
SCALE = 0.1   # MakeHuman measures in decimetres

# `shape`: gender (0 woman, 1 man), age (0.5 = 25 years, 1 = 90), muscle, weight, height, proportions; `face`: more shapes by hand (targets/<name>: weight).
# `skin`, `eyes`, `hair`, `brows`; `wear`: garments; `paint`: how each image is recoloured (see `paint`).
PEOPLE = {
    "person_1": dict(shape=(1.0, 0.64, 0.55, 0.55, 0.54, 0.55), skin="middleage_lightskinned_male_diffuse", eyes="brown", hair="short02", brows="eyebrow001",
        face={"head/head-square": 0.35, "nose/nose-scale-vert-incr": 0.25, "chin/chin-width-incr": 0.3, "cheek/l-cheek-bones-incr": 0.3, "cheek/r-cheek-bones-incr": 0.3},
        wear=["clothes/male_worksuit01", "clothes/shoes04"], paint={"male_worksuit01": "dungarees", "shoes04": "leather", "short02": (0.075, 0.055, 0.042), "skin": (0.92, 0.80, 0.70)}),
    "person_2": dict(shape=(0.0, 0.53, 0.55, 0.47, 0.52, 0.75), skin="young_lightskinned_female_diffuse3", eyes="brownlight", hair="ponytail01", brows="eyebrow010",
        face={"head/head-oval": 0.4, "nose/nose-scale-vert-incr": 0.15, "cheek/l-cheek-bones-incr": 0.25, "cheek/r-cheek-bones-incr": 0.25},
        wear=["clothes/female_casualsuit01", "clothes/shoes04"], paint={"female_casualsuit01": "tee", "shoes04": "leather", "ponytail01": (0.11, 0.062, 0.036), "skin": (0.95, 0.84, 0.74)}),
    "person_3": dict(shape=(1.0, 0.86, 0.5, 0.60, 0.46, 0.6), skin="old_lightskinned_male_diffuse", eyes="grey", hair="short04", brows="eyebrow006",
        face={"head/head-rectangular": 0.3, "nose/nose-hump-incr": 0.4, "chin/chin-prominent-incr": 0.2},
        wear=["clothes/male_casualsuit05", "clothes/shoes04"], hat=True, paint={"male_casualsuit05": "jacket", "shoes04": "leather", "short04": (0.42, 0.41, 0.39), "eyebrow006": (0.40, 0.38, 0.36), "skin": (0.93, 0.81, 0.71)}),
    "person_4": dict(shape=(0.0, 0.66, 0.5, 0.56, 0.45, 0.65), skin="middleage_darkskinned_female_diffuse", eyes="brown", hair="braid01", brows="eyebrow011",
        face={"head/head-round": 0.3},
        wear=["clothes/male_casualsuit03", "clothes/shoes04"], paint={"male_casualsuit03": "shirt", "shoes04": "leather", "braid01": (0.05, 0.038, 0.032)}),
    # the village's (look_real.json `village`): who comes back first, who keeps the stall, who comes for the feast
    "person_5": dict(loose=0.09, shape=(0.0, 1.0, 0.2, 0.55, 0.30, 0.3), skin="old_lightskinned_female_diffuse", eyes="brown", hair="ponytail01", brows="eyebrow010",
        face={"head/head-oval": 0.3, "nose/nose-hump-incr": 0.25},
        wear=["clothes/female_elegantsuit01", "clothes/shoes04"], paint={"female_elegantsuit01": "blouse_grey", "shoes04": "leather", "ponytail01": (0.36, 0.35, 0.335), "eyebrow010": (0.45, 0.43, 0.41), "skin": (0.95, 0.83, 0.74)}),
    "person_6": dict(shape=(1.0, 0.72, 0.5, 0.74, 0.46, 0.45), skin="middleage_lightskinned_male_diffuse2", eyes="brown", hair="short01", brows="eyebrow001",
        face={"head/head-round": 0.5, "nose/nose-scale-horiz-incr": 0.3, "stomach/stomach-tone-decr": 0.4},
        wear=["clothes/male_casualsuit01", "clothes/shoes04"], hat=True, paint={"male_casualsuit01": "smock", "shoes04": "leather", "short01": (0.16, 0.12, 0.09), "skin": (0.88, 0.74, 0.62)}),
    "person_7": dict(loose=0.10, shape=(0.0, 0.56, 0.5, 0.5, 0.5, 0.65), skin="young_darkskinned_female_diffuse", eyes="brown", hair="long01", brows="eyebrow011",
        face={"head/head-oval": 0.3},
        wear=["clothes/female_elegantsuit01", "clothes/shoes04"], paint={"female_elegantsuit01": "blouse_red", "shoes04": "leather", "long01": (0.045, 0.034, 0.03)}),
}


def sources(cache):
    """The two packages, downloaded once: MakeHuman's CC0 data (mpfb2) and the clothes, the hair and the skins (makehuman-data)."""
    home = cache / "makehuman"
    data, assets = home / "mpfb", home / "assets"
    if not data.exists():
        req = urllib.request.urlopen(f"https://codeload.github.com/makehumancommunity/mpfb2/tar.gz/{MPFB}", timeout=300).read()
        unpack(tarfile.open(fileobj=io.BytesIO(req)), data, re.compile(r"[^/]+/src/mpfb/data/((?:3dobjs|targets|rigs/standard|mesh_metadata)/.*)"))
    if not assets.exists():
        deb = urllib.request.urlopen(DEB[0], timeout=600).read()
        if hashlib.sha256(deb).hexdigest() != DEB[1]: raise ValueError("makehuman-data: not the file it should be")
        at = 8
        while at < len(deb):   # (a .deb is an `ar` of three files)
            name, size = deb[at:at + 16].decode().strip().rstrip("/"), int(deb[at + 48:at + 58])
            if name.startswith("data.tar"): unpack(tarfile.open(fileobj=io.BytesIO(deb[at + 60:at + 60 + size])), assets, re.compile(r"\./usr/share/makehuman/data/((?:skins|clothes|hair|eyebrows|eyelashes|eyes)/.*)"))
            at += 60 + size + size % 2
    return data, assets


def unpack(tar, to, wanted):
    part = to.with_name(to.name + ".part")
    shutil.rmtree(part, ignore_errors=True)
    for m in tar:
        hit = wanted.fullmatch(m.name)
        if not hit or not m.isfile() or ".." in m.name: continue
        out = part / hit[1]
        out.parent.mkdir(parents=True, exist_ok=True)
        out.write_bytes(tar.extractfile(m).read())
    part.rename(to)


# --- the body ---

class Base:
    def __init__(self, data):
        self.data = data
        v, vt, f, ft, group, self.joints = [], [], [], [], "", {}
        for line in (data / "3dobjs" / "base.obj").read_text().splitlines():
            w = line.split()
            if not w: continue
            if w[0] == "v": v.append([float(x) for x in w[1:4]])
            elif w[0] == "vt": vt.append([float(x) for x in w[1:3]])
            elif w[0] == "g": group = w[1]
            elif w[0] == "f":
                c = [[int(k or 0) for k in p.split("/")[:2]] for p in w[1:5]]
                if group.startswith("joint-"): self.joints.setdefault(group, set()).update(k[0] - 1 for k in c)
                elif group == "body": f.append([k[0] - 1 for k in c]); ft.append([k[1] - 1 for k in c])
        self.v, self.vt, self.f, self.ft = np.array(v), np.array(vt), np.array(f), np.array(ft)
        self.bones = json.loads((data / "rigs/standard/rig.mixamo.json").read_text())["bones"]
        weights = json.loads((data / "rigs/standard/weights.mixamo.json").read_text())["weights"]
        self.names = self.order()
        self.w = np.zeros((len(self.v), len(self.names)))
        for name, l in weights.items():
            for i, x in l: self.w[i, self.names.index(name)] = x
        self.w /= np.maximum(self.w.sum(1, keepdims=True), 1e-9)

    def order(self):
        out = []
        def add(n):
            out.append(n)
            for c in sorted(self.bones):
                if self.bones[c]["parent"] == n: add(c)
        for n in sorted(self.bones):
            if not self.bones[n]["parent"]: add(n)
        return out

    def target(self, name):
        path = self.data / "targets" / (name + ".target.gz")
        d = np.zeros_like(self.v)
        for line in gzip.open(path, "rt"):
            w = line.split()
            if len(w) == 4 and w[0][0] != "#": d[int(w[0])] += [float(x) for x in w[1:]]
        return d

    def shaped(self, who):
        """MakeHuman's own sum: the shapes of the corners of gender, age, muscle and weight, each by how near the person is to it."""
        gender, age, muscle, weight, height, proportions = who["shape"]
        def between(x, low, mid, high): return {low: max(0, 1 - 2 * x), mid: 1 - abs(2 * x - 1), high: max(0, 2 * x - 1)}
        g = {"female": 1 - gender, "male": gender}
        a = {"young": 2 - 2 * age, "old": 2 * age - 1}
        m, w = between(muscle, "minmuscle", "averagemuscle", "maxmuscle"), between(weight, "minweight", "averageweight", "maxweight")
        h = {"minheight": max(0, 1 - 2 * height), "maxheight": max(0, 2 * height - 1)}
        p = {"uncommonproportions": max(0, 1 - 2 * proportions), "idealproportions": max(0, 2 * proportions - 1)}
        out = self.v.copy()
        for gn, gx in g.items():
            for an, ax in a.items():
                if gx * ax > 0: out += gx * ax * self.target(f"macrodetails/caucasian-{gn}-{an}")
                for mn, mx in m.items():
                    for wn, wx in w.items():
                        x = gx * ax * mx * wx
                        if x <= 0: continue
                        out += x * self.target(f"macrodetails/universal-{gn}-{an}-{mn}-{wn}")
                        for hn, hx in h.items():
                            if hx: out += x * hx * self.target(f"macrodetails/height/{gn}-{an}-{mn}-{wn}-{hn}")
                        for pn, px in p.items():
                            if px: out += x * px * self.target(f"macrodetails/proportions/{gn}-{an}-{mn}-{wn}-{pn}")
        for name, x in who["face"].items(): out += x * self.target(name)
        return out

    def heads(self, v):
        out = {}
        for n, b in self.bones.items():
            h = b["head"]
            ids = sorted(self.joints[h["cube_name"]]) if h["strategy"] == "CUBE" else h.get("vertex_indices", [h.get("vertex_index")])
            out[n] = v[ids].mean(0)
        return out


def garment(assets, base, v, path):
    """A piece fitted to this body: each vertex hangs from three of the body's (or of its helper skin) at an offset, as its .mhclo says. -> points, uv, faces, their uv, weights, body vertices it hides."""
    at = assets / path
    folder, stem = (at, at.name) if at.is_dir() else (at.parent, at.name)
    z = np.load(folder / (stem + ".npz"), allow_pickle=False)
    scale, binds, hide, mode = np.ones(3), [], set(), ""
    for line in (folder / (stem + ".mhclo")).read_text(errors="ignore").splitlines():
        w = line.split()
        if not w or w[0][0] == "#": continue
        if w[0] in ("x_scale", "y_scale", "z_scale"):
            k = "xyz".index(w[0][0])
            scale[k] = abs(v[int(w[1])][k] - v[int(w[2])][k]) / float(w[3])
        elif w[0] == "verts": mode = "verts"
        elif w[0] == "delete_verts": mode = "delete"
        elif w[0][0].isalpha(): continue
        elif mode == "verts": binds.append([float(x) for x in w] if len(w) >= 9 else [int(w[0]), int(w[0]), int(w[0]), 1, 0, 0, 0, 0, 0])
        elif mode == "delete":
            for m in re.finditer(r"(\d+)(?:\s*-\s*(\d+))?", line): hide.update(range(int(m[1]), int(m[2] or m[1]) + 1))
    b = np.array(binds)
    ids, k, off = b[:, :3].astype(int), b[:, 3:6], b[:, 6:9]
    p = (v[ids] * k[..., None]).sum(1) + off * scale
    w = (base.w[ids] * np.maximum(k, 0)[..., None]).sum(1)
    w /= np.maximum(w.sum(1, keepdims=True), 1e-9)
    if len(p) != len(z["coord"]): raise ValueError(f"{path}: {len(p)} vertices bound of {len(z['coord'])}")
    return p, z["texco"].astype(float), z["fvert"].astype(int), z["fuvs"].astype(int), w, hide, folder, stem


def normals(p, f):
    n = np.zeros_like(p)
    c = np.cross(p[f[:, 2]] - p[f[:, 0]], p[f[:, 3]] - p[f[:, 1]])
    for k in range(4): np.add.at(n, f[:, k], c)
    return n / np.maximum(np.linalg.norm(n, axis=1, keepdims=True), 1e-12)


def corners(p, n, w, uv, f, ft):
    """Quads with their own uv indices -> one vertex per (point, uv) and triangles."""
    keys, idx = np.unique(np.stack([f.ravel(), ft.ravel()], 1), axis=0, return_inverse=True)
    q = idx.reshape(-1, 4)
    tri = np.concatenate([q[:, [0, 1, 2]], q[:, [0, 2, 3]]])
    tri = tri[(tri[:, 0] != tri[:, 1]) & (tri[:, 1] != tri[:, 2]) & (tri[:, 0] != tri[:, 2])]
    t = uv[keys[:, 1]].copy()
    t[:, 1] = 1 - t[:, 1]
    return p[keys[:, 0]], n[keys[:, 0]], t, w[keys[:, 0]], tri


# --- a straw hat ---

def band(base, v):
    """Where a hat sits: its middle on the head, the half width and the half depth of the head there, how it leans back, and the top of the head."""
    head = v[:13380][base.w[:13380, base.names.index("mixamorig:Head")] > 0.5]
    top = head[:, 1].max()
    ring = head[np.abs(head[:, 1] - (top - 0.62)) < 0.12]
    a, b = ring.min(0), ring.max(0)
    return np.array([0, top - 0.60, (a[2] + b[2]) / 2]), (b[0] - a[0]) / 2 + 0.10, (b[2] - a[2]) / 2 + 0.10, math.radians(-7), top


def under_hat(p, where):
    """The hair a hat presses down: whatever stands higher than its band goes inside the crown."""
    c, rx, rz, _, top = where
    d = p - c
    up = np.clip((d[:, 1] + 0.12) / 0.2, 0, 1)
    r = np.hypot(d[:, 0] / rx, d[:, 2] / rz)
    k = np.where(r > 0.9, 0.9 / np.maximum(r, 1e-6), 1)
    out = p.copy()
    out[:, 0] = c[0] + d[:, 0] * (1 + (k - 1) * up)
    out[:, 2] = c[2] + d[:, 2] * (1 + (k - 1) * up)
    out[:, 1] = np.minimum(p[:, 1], top + 0.12)
    return out


def straw_hat(where, bone, bones):
    c, rx, rz, lean, top = where
    high = top - c[1] + 0.30
    # its line from the middle of the crown to the edge of the brim: how far out (of the head's own size, and then in dm), how high
    line = [(0.0, high - 0.10, 0), (0.45, high - 0.05, 0), (0.78, high, 0), (0.92, high - 0.06, 0), (0.985, high - 0.22, 0), (1.0, high * 0.5, 0), (1.02, 0.06, 0), (1.03, 0.0, 0.0), (1.03, -0.005, 0.12), (1.03, -0.02, 0.45), (1.03, -0.07, 0.80), (1.03, -0.09, 0.88), (1.03, -0.12, 0.86)]
    sides, p, uv, run = 40, [], [], 0.0
    for i, (k, y, out) in enumerate(line):
        if i: run += math.hypot((k - line[i - 1][0]) * rx + out - line[i - 1][2], y - line[i - 1][1])
        for s in range(sides + 1):
            t = 2 * math.pi * s / sides
            x, z = math.sin(t), math.cos(t)
            wave = 0.10 * out * math.cos(2 * t) * -1 + 0.03 * out * math.sin(3 * t + 0.6)   # (the brim rises at the sides and falls before and behind)
            dent = -0.10 * max(0, 1 - (x * k / 0.35) ** 2) * (1 if i < 3 else 0)            # (pinched along the crown)
            q = np.array([x * (k * rx + out), y + wave + dent, z * (k * rz + out)])
            q[1], q[2] = q[1] * math.cos(lean) - q[2] * math.sin(lean), q[1] * math.sin(lean) + q[2] * math.cos(lean)
            p.append(c + q)
            uv.append([s / sides * 6, 1 - run / 0.9])
    p = np.array(p)
    f = np.array([[r * (sides + 1) + s, (r + 1) * (sides + 1) + s, (r + 1) * (sides + 1) + s + 1, r * (sides + 1) + s + 1] for r in range(len(line) - 1) for s in range(sides)])
    n = normals(p, f)
    first, last = np.arange(len(line)) * (sides + 1), np.arange(len(line)) * (sides + 1) + sides
    n[first] = n[last] = (n[first] + n[last]) / np.maximum(np.linalg.norm(n[first] + n[last], axis=1, keepdims=True), 1e-9)
    n[:sides + 1] = [0, 1, 0]
    w = np.zeros((len(p), bones))
    w[:, bone] = 1
    return corners(p, n, w, np.array(uv), f, f)


def straw(to):
    """Plaits of straw sewn round and round: v goes out from the crown, one plait each eighth."""
    size, rng = 512, np.random.default_rng(11)
    y, x = np.mgrid[0:size, 0:size] / size
    row = y * 8
    inside = row - np.floor(row)
    slant = (x * 26 + np.where(inside < 0.5, inside, 1 - inside) * 2.2 + np.floor(row) * 0.37) % 1
    high = np.sin(np.pi * inside) ** 0.5 * (0.55 + 0.45 * np.sin(np.pi * slant) ** 0.6)
    tone = rng.random((8, 27))[np.floor(row).astype(int) % 8, np.floor(x * 26 + np.where(inside < 0.5, inside, 1 - inside) * 2.2 + np.floor(row) * 0.37).astype(int) % 26]
    fibre = soft(rng.random((size, size)).astype(np.float32), 0.8)
    c = np.array([0.72, 0.57, 0.34], np.float32) * ((0.42 + 0.58 * high) * (0.82 + 0.30 * tone) * (0.92 + 0.16 * fibre))[..., None]
    write(c.astype(np.float32), to / "straw.jpg")
    gx, gy = np.roll(high, -1, 1) - np.roll(high, 1, 1), np.roll(high, -1, 0) - np.roll(high, 1, 0)
    n = np.dstack([-gx * 3, gy * 3, np.ones_like(gx)])
    write((n / np.linalg.norm(n, axis=-1, keepdims=True) * 0.5 + 0.5).astype(np.float32), to / "straw_normal.jpg")


# --- its images ---

def pixels(path, size=None):
    im = Image.open(path)
    if size and im.size[0] > size: im = im.resize((size, size), Image.LANCZOS)
    a = np.asarray(im.convert("RGBA"), np.float32) / 255
    return a[..., :3].copy(), a[..., 3].copy()


def write(rgb, path, alpha=None):
    a = np.clip(rgb * 255 + 0.5, 0, 255).astype(np.uint8)
    if alpha is None: Image.fromarray(a).save(path, quality=90)
    else: Image.fromarray(np.dstack([a, np.clip(alpha * 255, 0, 255).astype(np.uint8)])).save(path, optimize=True)


def grey(c): return c @ np.array([0.3, 0.59, 0.11], np.float32)


def soft(a, r): return np.asarray(Image.fromarray(np.clip(a * 255, 0, 255).astype(np.uint8)).filter(ImageFilter.GaussianBlur(r)), np.float32) / 255


def dyed(c, colour, keep=1.0, mean=None):
    """The same cloth in another colour: its light and dark threads stay."""
    g = grey(c)
    m = mean if mean is not None else max(float(np.median(g)), 0.02)
    return np.clip(np.array(colour, np.float32) * (1 + keep * (g / m - 1))[..., None], 0, 1)


def grime(shape, seed, low=0.86):
    """Uneven wash and dust: slow noise in three sizes."""
    rng = np.random.default_rng(seed)
    out = np.zeros(shape, np.float32)
    for n, k in ((6, 0.5), (24, 0.3), (110, 0.2)):
        out += k * np.asarray(Image.fromarray((rng.random((n, n)) * 255).astype(np.uint8)).resize(shape[::-1], Image.BICUBIC), np.float32) / 255
    return low + (1 - low) * np.clip((out - 0.25) * 2, 0, 1)


def weave(shape, seed):
    """The threads of a plain cloth where the image is a flat colour."""
    rng = np.random.default_rng(seed)
    a = soft(rng.random(shape).astype(np.float32), 0.6)
    line = np.asarray(Image.fromarray((rng.random((shape[0], 16)) * 255).astype(np.uint8)).resize(shape[::-1], Image.BICUBIC), np.float32) / 255
    return 1 + 0.16 * (a - 0.5) + 0.07 * (line - 0.5) + 0.07 * (line.T - 0.5)


def paint(how, c, seed=3, seen=None):
    hue = c.max(-1) - c.min(-1)
    if how == "dungarees":   # washed blue cloth over a shirt of raw linen
        blue = np.clip((c[..., 2] - c[..., 0] - 0.05) * 6, 0, 1)
        white = (grey(c) > 0.93).astype(np.float32)
        out = c * (1 - blue[..., None]) + dyed(c, (0.205, 0.275, 0.36), 1.25, 0.52) * blue[..., None]
        linen = np.array([0.74, 0.68, 0.57], np.float32) * weave(c.shape[:2], seed)[..., None]
        out = out * (1 - white[..., None]) + linen * white[..., None]
    elif how == "tee":   # its drawing goes: ochre, over brown trousers
        s = c.shape[0]
        top = np.zeros(c.shape[:2], np.float32)
        top[:int(0.425 * s)] = 1
        top[int(0.55 * s):int(0.86 * s), int(0.725 * s):] = 1
        g = grey(c)
        plain = 1 + np.where(np.abs(g - 0.33) < 0.07, g / 0.33 - 1, 0)
        plain[int(0.13 * s):int(0.33 * s), int(0.69 * s):int(0.89 * s)] = 1
        ochre = np.array([0.55, 0.385, 0.205], np.float32) * (plain * weave(c.shape[:2], seed))[..., None]
        out = dyed(c, (0.27, 0.225, 0.175), 1.0, 0.36) * (1 - top[..., None]) + ochre * top[..., None]
    elif how == "jacket":   # waxed brown jacket, cream shirt, dark trousers
        red = np.clip((c[..., 0] - c[..., 1] - 0.06) * 8, 0, 1)
        blue = np.clip((c[..., 2] - c[..., 0] - 0.06) * 8, 0, 1)
        stripes = soft((red > 0.3).astype(np.float32), c.shape[0] / 90) > 0.12
        s = c.shape[0]
        lower = np.zeros(c.shape[:2], bool)
        lower[int(0.555 * s):, :int(0.60 * s)] = True
        out = dyed(c, (0.235, 0.185, 0.13), 1.1, 0.33)
        out = np.where(lower[..., None], dyed(c, (0.20, 0.19, 0.175), 0.9, 0.42), out)
        out = np.where((stripes & ~lower)[..., None], striped(c, seed), out)
    elif how == "shirt":   # faded stripes on cream, washed trousers
        s = c.shape[0]
        lower = np.zeros(c.shape[:2], bool)
        lower[:int(0.60 * s), int(0.05 * s):int(0.83 * s)] = True
        blue = soft((c[..., 2] > c[..., 0] + 0.02).astype(np.float32), s / 200) > 0.35
        out = np.where((lower & blue)[..., None], dyed(c, (0.30, 0.285, 0.235), 1.0, 0.42), striped(c, seed))
    elif how in ("blouse_grey", "blouse_red"):   # a striped blouse and a plain skirt
        red = soft((c[..., 0] > c[..., 1] + 0.10).astype(np.float32), c.shape[0] / 90) > 0.12
        blouse, line, skirt = {"blouse_grey": ((0.66, 0.62, 0.56), (0.40, 0.38, 0.42), (0.155, 0.15, 0.165)), "blouse_red": ((0.72, 0.66, 0.55), (0.46, 0.14, 0.09), (0.26, 0.10, 0.075))}[how]
        k = np.clip((c[..., 0] - 0.16) * 3.2, 0, 1)[..., None]
        top = np.array(blouse, np.float32) * (1 - k) + np.array(line, np.float32) * k
        out = np.where(red[..., None], top, np.array(skirt, np.float32)) * weave(c.shape[:2], seed)[..., None]
    elif how == "smock":   # a shirt of faded green over grey trousers
        s = c.shape[0]
        trousers = np.zeros(c.shape[:2], bool)
        trousers[:, int(0.355 * s):int(0.71 * s)] = True
        out = np.where(trousers[..., None], dyed(c, (0.21, 0.195, 0.17), 1.0, 0.30), dyed(c, (0.36, 0.40, 0.29), 0.9, 0.28)) * weave(c.shape[:2], seed)[..., None]
    elif how == "leather":
        g = grey(c)
        out = np.array([0.36, 0.215, 0.125], np.float32) * (0.35 + 2.6 * g)[..., None]
        sock = (g > 0.45)[..., None]
        out = np.where(sock, c * np.array([0.72, 0.66, 0.56], np.float32), out)
    elif isinstance(how, tuple): return dyed(c, how, 0.8, max(float((grey(c) * seen).sum() / max(seen.sum(), 1e-6)), 0.02))   # (hair: what is cut away does not count)
    else: return c
    return out * grime(c.shape[:2], seed)[..., None]


def striped(c, seed):
    """The dark shirt with red stripes turned into a cream one with faded blue stripes."""
    k = np.clip((c[..., 0] - 0.16) * 3.2, 0, 1)[..., None]
    return (np.array([0.70, 0.645, 0.54], np.float32) * (1 - k) + np.array([0.33, 0.375, 0.40], np.float32) * k) * weave(c.shape[:2], seed)[..., None]


# --- the file ---

def stretched(heads):
    """The arms of the body (made with them half down and the elbows bent) turned to the pose the clips start from: straight out, the palms down. The turns of its bones in
    the rest pose; the skin stays bound where it was made, so whoever hands a clip over sees two bodies that stand alike, the roll of the wrists too."""
    def frame(a, b):
        a = a / np.linalg.norm(a)
        b = b - a * (b @ a)
        b = b / np.linalg.norm(b)
        return np.stack([a, b, np.cross(a, b)], 1)
    out = {}
    for side, x in (("Right", -1.0), ("Left", 1.0)):
        at = lambda bone: heads[f"mixamorig:{side}{bone}"]
        out_, up = np.array([x, 0, 0]), np.array([0, -x, 0.0])
        upper, fore = at("ForeArm") - at("Arm"), at("Hand") - at("ForeArm")
        hinge = np.cross(upper, fore)
        turns = {"Arm": frame(out_, up) @ frame(upper, hinge).T, "ForeArm": frame(out_, up) @ frame(fore, hinge).T,
            "Hand": frame(out_, np.array([0, 0, 1.0])) @ frame(at("HandMiddle1") - at("Hand"), at("HandIndex1") - at("HandPinky1")).T}
        above = np.eye(3)
        for bone, r in turns.items():
            out[f"mixamorig:{side}{bone}"] = quaternion(above.T @ r)
            above = r
    return out


def quaternion(m):
    w = math.sqrt(max(0, 1 + m[0, 0] + m[1, 1] + m[2, 2])) / 2
    q = np.array([m[2, 1] - m[1, 2], m[0, 2] - m[2, 0], m[1, 0] - m[0, 1], 4 * w * w]) / (4 * max(w, 1e-4))
    return (q / np.linalg.norm(q)).tolist()


def save(path, base, heads, parts, materials):
    """A .gltf with its skin: its bones have the world's axes where the skin is bound, and only the arms turn in the rest pose (stretched)."""
    blob, views, acc, images, textures = bytearray(), [], [], [], []

    def accessor(a, kind, component, target=None, bounds=False):
        while len(blob) % 4: blob.append(0)
        view = {"buffer": 0, "byteOffset": len(blob), "byteLength": a.nbytes}
        if target: view["target"] = target
        views.append(view)
        blob.extend(np.ascontiguousarray(a).tobytes())
        acc.append({"bufferView": len(views) - 1, "componentType": component, "count": len(a), "type": kind})
        if bounds: acc[-1].update(min=a.min(0).tolist(), max=a.max(0).tolist())
        return len(acc) - 1

    def texture(uri):
        if uri not in images: images.append(uri); textures.append({"source": len(images) - 1, "sampler": 0})
        return {"index": images.index(uri)}

    prims, mats = [], []
    for name, (p, n, uv, w, tri) in parts.items():
        top = np.argsort(-w, 1)[:, :4]
        weight = np.take_along_axis(w, top, 1)
        weight /= weight.sum(1, keepdims=True)
        d = materials[name]
        m = {"name": f"{path.stem}_{name}", "pbrMetallicRoughness": {"baseColorTexture": texture(d["albedo"]), "metallicFactor": 0, "roughnessFactor": d.get("roughness", 0.9)}}
        if "normal" in d: m["normalTexture"] = texture(d["normal"])
        if "ao" in d: m["occlusionTexture"] = texture(d["ao"])
        if d.get("cutout"): m.update(alphaMode="MASK", alphaCutoff=d["cutout"], doubleSided=True)
        if d.get("double"): m["doubleSided"] = True
        mats.append(m)
        prims.append({"attributes": {"POSITION": accessor((p * SCALE).astype(np.float32), "VEC3", 5126, 34962, True), "NORMAL": accessor(n.astype(np.float32), "VEC3", 5126, 34962),
            "TEXCOORD_0": accessor(uv.astype(np.float32), "VEC2", 5126, 34962), "JOINTS_0": accessor(top.astype(np.uint8), "VEC4", 5121, 34962),
            "WEIGHTS_0": accessor(weight.astype(np.float32), "VEC4", 5126, 34962)}, "indices": accessor(tri.astype(np.uint32).ravel(), "SCALAR", 5125, 34963), "material": len(mats) - 1})
    nodes = [{"name": path.stem, "mesh": 0, "skin": 0}]
    at = {n: i + 1 for i, n in enumerate(base.names)}
    turned = stretched(heads)
    inverse = np.tile(np.eye(4, dtype=np.float32), (len(at), 1, 1))
    for i, n in enumerate(base.names):
        parent = base.bones[n]["parent"]
        nodes.append({"name": n, "translation": ((heads[n] - (heads[parent] if parent else 0)) * SCALE).tolist()})
        if n in turned: nodes[-1]["rotation"] = turned[n]
        kids = [at[c] for c in base.names if base.bones[c]["parent"] == n]
        if kids: nodes[-1]["children"] = kids
        inverse[i, 3, :3] = -heads[n] * SCALE
    root = [at[n] for n in base.names if not base.bones[n]["parent"]]
    doc = {"asset": {"version": "2.0", "generator": "GB realistic pack"}, "scene": 0, "scenes": [{"nodes": [0] + root}], "nodes": nodes, "meshes": [{"primitives": prims}],
        "skins": [{"joints": [at[n] for n in base.names], "skeleton": root[0], "inverseBindMatrices": accessor(inverse, "MAT4", 5126)}], "materials": mats, "accessors": acc,
        "bufferViews": views, "images": [{"uri": u} for u in images], "textures": textures, "samplers": [{"wrapS": 10497, "wrapT": 10497, "magFilter": 9729, "minFilter": 9987}],
        "buffers": [{"byteLength": len(blob), "uri": path.stem + ".bin"}]}
    path.write_text(json.dumps(doc))
    path.with_suffix(".bin").write_bytes(blob)
    return sum(len(t[4]) for t in parts.values())


def build(models, tex, cache, tex_uri, only=None):
    data, assets = sources(cache)
    base, out = Base(data), {}
    (tex / "people").mkdir(exist_ok=True)
    uri = tex_uri + "/people"
    for name, who in PEOPLE.items():
        if only and name not in only: continue
        v = base.shaped(who)
        floor = v[:13380, 1].min()
        parts, mats, hidden = {}, {}, set()
        for path in [*who["wear"], "hair/" + who["hair"], "eyebrows/" + who["brows"], "eyelashes/eyelashes01", "eyes/low-poly"]:
            p, uv, f, ft, w, hide, folder, stem = garment(assets, base, v, path)
            hidden |= hide
            kind = path.split("/")[0]
            if kind == "clothes" and stem.startswith("shoes"): floor = min(floor, p[:, 1].min())
            if kind == "hair" and who.get("hat"): p = under_hat(p, band(base, v))
            if kind == "clothes": p = p + who.get("loose", 0.02) * normals(p, f)   # (2 mm looser: no skin comes through in a stride)
            parts[stem] = corners(p, normals(p, f), w, uv, f, ft)
            image = {"clothes": f"{stem}_diffuse.png", "hair": f"{stem}_diffuse.png", "eyebrows": f"{stem}.png", "eyelashes": f"{stem}.png"}.get(kind)
            src = folder / image if image else assets / "eyes/materials" / f"{who['eyes']}_eye.png"
            c, a = pixels(src, {"clothes": 2048, "hair": 1024}.get(kind, 512))
            if stem.startswith("shoes"): c, a = pixels(src, 1024)
            how = who["paint"].get(stem)
            if kind == "eyebrows" and how is None: how = who["paint"][who["hair"]]
            c = paint(how, c, seen=a)
            cut = kind in ("hair", "eyebrows", "eyelashes")
            file = f"{name}_{stem}.{'png' if cut else 'jpg'}" if stem != "low-poly" else f"eye_{who['eyes']}.jpg"
            if kind == "eyes": c *= 0.86
            write(c, tex / "people" / file, a if cut else None)
            d = mats[stem] = {"albedo": f"{uri}/{file}", "roughness": {"eyes": 0.12, "hair": 0.62}.get(kind, 0.55 if stem.startswith("shoes") else 0.92)}
            if cut: d["cutout"] = 0.35
            if kind == "clothes": d["double"] = True
            for what in ("normal", "ao"):
                from_ = folder / f"{stem}_{what}.png"
                if not from_.exists(): continue
                to = f"{stem}_{what}.jpg"
                if not (tex / "people" / to).exists(): write(pixels(from_, 1024)[0], tex / "people" / to)
                d[what] = f"{uri}/{to}"
        if who.get("hat"):
            parts["hat"] = straw_hat(band(base, v), base.names.index("mixamorig:Head"), len(base.names))
            if not (tex / "people" / "straw.jpg").exists(): straw(tex / "people")
            mats["hat"] = {"albedo": f"{uri}/straw.jpg", "normal": f"{uri}/straw_normal.jpg", "roughness": 0.85, "double": True}
        # The skin that shows: what the clothes cover is not drawn, and its edge goes under them.
        n = normals(v, base.f)
        gone = np.zeros(len(v), bool)
        gone[sorted(hidden)] = True
        keep = ~gone[base.f].all(1)
        body = v - np.where(gone[:, None], 0.05, 0) * n
        parts = {"skin": corners(body, n, base.w, base.vt, base.f[keep], base.ft[keep]), **parts}
        c, _ = pixels(assets / "skins/textures" / (who["skin"] + ".png"), 2048)
        write(c * np.array(who["paint"].get("skin", (1, 1, 1)), np.float32), tex / "people" / f"{name}_skin.jpg")
        mats["skin"] = {"albedo": f"{uri}/{name}_skin.jpg", "roughness": 0.62}
        lift = np.array([0, -floor, 0])
        parts = {k: (q[0] + lift, *q[1:]) for k, q in parts.items()}
        heads = {k: h + lift for k, h in base.heads(v).items()}
        out[name] = (save(models / f"{name}.gltf", base, heads, parts, mats), round(float((v[:13380, 1].max() - floor) * SCALE), 2))
    return out


if __name__ == "__main__":
    import argparse
    a = argparse.ArgumentParser()
    a.add_argument("--out", type=Path, default=Path(__file__).resolve().parents[3] / "assets" / "realistic")
    a.add_argument("--only", help="person_5,person_6...: just these")
    a = a.parse_args()
    (a.out / "models").mkdir(parents=True, exist_ok=True)
    (a.out / "tex").mkdir(parents=True, exist_ok=True)
    print("people (triangles, height in m):", build(a.out / "models", a.out / "tex", a.out / ".cache", "../tex", a.only and a.only.split(",")))
