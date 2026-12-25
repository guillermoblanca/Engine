"""The faces of the pack's models: which triangles look the wrong way and which parts are open sheets, whose back would be seen as a hole (the engine
draws only the front of a face unless its material is double sided).

    python Incremental/tools/realistic/faces.py [names...]        what each model shows from its back (nothing is written)
    python Incremental/tools/realistic/faces.py --fix [names...]  turns the triangles wound against their normals and marks the open parts double sided

build_pack.py ends with it; after making a few models by hand, run it on them."""
import argparse
import json
import math
from pathlib import Path
import numpy as np

SIDE = 112            # the picture each model is looked at with, in pixels
EYE = 1.2             # metres over its foot: nobody sees what is lower than this from under it
GROUND = ("scan", "mountain", "rock")   # (their open side is in the ground: from under, nobody)
SHOWN = 0.004         # more of the model than this seen from the back, in a view, and the part is double sided


def turned(p, n, idx):
    """The triangles with their winding agreeing with their vertices' normals, and how many had to be turned."""
    t = idx.reshape(-1, 3).copy()
    face = np.cross(p[t[:, 1]] - p[t[:, 0]], p[t[:, 2]] - p[t[:, 0]])
    wrong = (face * (n[t[:, 0]] + n[t[:, 1]] + n[t[:, 2]])).sum(1) < -1e-12
    if wrong.any():   # (a sheet given both its faces, one the other's back, is as it should be)
        corner = np.unique(np.round(p, 4), axis=0, return_inverse=True)[1].reshape(-1)
        key = np.sort(corner[t], axis=1)
        _, which, count = np.unique(key, axis=0, return_inverse=True, return_counts=True)
        wrong &= count[which.reshape(-1)] < 2
    t[wrong] = t[wrong][:, [0, 2, 1]]
    return t.reshape(-1), int(wrong.sum())


def views():
    """From all round, over the horizon and under it (who stands below a roof looks up)."""
    for high in (-50, -20, 8, 35, 70):
        for k in range(8): yield np.array([math.cos(math.radians(high)) * math.cos(k * math.pi / 4 + 0.2), math.sin(math.radians(high)), math.cos(math.radians(high)) * math.sin(k * math.pi / 4 + 0.2)])


def backs(parts, buried=False):
    """`parts`: [(points, triangles, double sided)] of one model -> for each, the largest share of the model's picture that is its back seen first."""
    tri = [p[idx.reshape(-1, 3)].astype(float) for p, idx, _ in parts]
    if not sum(map(len, tri)): return [0.0] * len(parts)
    every = np.concatenate([t.reshape(-1, 3) for t in tri])
    middle, reach = (every.min(0) + every.max(0)) / 2, max(np.linalg.norm(every.max(0) - every.min(0)) / 2, 1e-6)
    pixel, rng = 2 * reach / SIDE, np.random.default_rng(1)
    at, normal, whose, twice = [], [], [], []
    for k, t in enumerate(tri):
        c = np.cross(t[:, 1] - t[:, 0], t[:, 2] - t[:, 0])
        area = np.linalg.norm(c, axis=1) / 2
        want = area / pixel ** 2 * 3
        n = np.minimum(np.floor(want + rng.random(len(t))).astype(int), 4000)
        if n.sum() > 300000: n = np.floor(n * (300000 / n.sum()) + rng.random(len(t))).astype(int)
        i = np.repeat(np.arange(len(t)), n)
        a, b = rng.random(len(i)), rng.random(len(i))
        over = a + b > 1
        a[over], b[over] = 1 - a[over], 1 - b[over]
        at.append(t[i, 0] + (t[i, 1] - t[i, 0]) * a[:, None] + (t[i, 2] - t[i, 0]) * b[:, None] - middle)
        normal.append(c[i] / np.maximum(2 * area[i], 1e-12)[:, None])
        whose.append(np.full(len(i), k)); twice.append(np.full(len(i), parts[k][2]))
    at, normal, whose, twice = map(np.concatenate, (at, normal, whose, twice))
    worst = np.zeros(len(parts))
    for d in views():
        if buried and d[1] < 0: continue
        u = np.cross([0, 1, 0], d); u /= np.linalg.norm(u)
        v = np.cross(d, u)
        cell = (np.clip((at @ u / reach + 1) / 2 * SIDE, 0, SIDE - 1).astype(int) * SIDE + np.clip((at @ v / reach + 1) / 2 * SIDE, 0, SIDE - 1).astype(int))
        depth = at @ d
        order = np.lexsort((-depth, cell))
        first = order[np.r_[True, np.diff(cell[order]) != 0]]
        facing = normal[first] @ d
        # (a face edge on is neither; and two sheets back to back a hair apart are one: the back has to be alone in front)
        front = np.full(SIDE * SIDE, -1e9)
        ahead = np.where(normal @ d > 0)[0]
        high = d[1] > 0 or at[first][:, 1] + middle[1] > EYE
        np.maximum.at(front, cell[ahead], depth[ahead])
        bare = high & (facing < -0.12) & ~twice[first] & (depth[first] - front[cell[first]] > max(1.5 * pixel, 0.006))
        if len(first): worst = np.maximum(worst, np.bincount(whose[first[bare]], minlength=len(parts)) / len(first))
    return worst.tolist()


def read(path):
    doc = json.loads(path.read_text(encoding="utf-8"))
    if "skins" in doc or "meshes" not in doc: return doc, bytearray(), []
    blob, out = bytearray(path.with_suffix(".bin").read_bytes()), []
    for prim in doc["meshes"][0]["primitives"]:
        def array(i, kind, width):
            a = doc["accessors"][i]
            v = doc["bufferViews"][a["bufferView"]]
            return np.frombuffer(blob, kind, a["count"] * width, v["byteOffset"] + a.get("byteOffset", 0)).reshape(-1, width)
        out.append((prim, array(prim["attributes"]["POSITION"], np.float32, 3), array(prim["attributes"]["NORMAL"], np.float32, 3), array(prim["indices"], np.uint32, 1).reshape(-1)))
    return doc, blob, out


def look(path, beside=(), fix=False):
    """-> [(material, triangles turned, share seen from the back)] of what is wrong; with `fix`, put right in the file. `beside`: the other models drawn with it."""
    doc, blob, prims = read(path)
    if not prims: return []
    twice = [doc["materials"][prim["material"]].get("doubleSided", False) for prim, *_ in prims]
    good = [(i, 0) if t else turned(p, n, i) for (_, p, n, i), t in zip(prims, twice)]   # (a leaf's normals are its tree's, not its own)
    parts = [(p, g[0], t) for (_, p, _, _), g, t in zip(prims, good, twice)]
    for other in beside: parts += [(p, i, True) for _, p, _, i in read(other)[2]]
    seen = backs(parts, all(doc["materials"][prim["material"]].get("name") in GROUND for prim, *_ in prims))
    family = [doc["materials"][prim["material"]].get("name", "").rstrip("0123456789").rstrip("_.") for prim, *_ in prims]
    seen = [max(1.0 if two else s for s, f, two in zip(seen, family, twice) if f == mine) if shown > 0.0002 and not already else shown for shown, mine, already in zip(seen, family, twice)]   # (tile_0 .. tile_4 are the same tiles)
    wrong, bin_changed, doc_changed = [], False, False
    for (prim, p, _, _), (idx, count), share in zip(prims, good, seen):
        m = doc["materials"][prim["material"]]
        if count or share > SHOWN: wrong.append((m.get("name", "?"), count, share))
        if not fix: continue
        if count:
            v = doc["bufferViews"][doc["accessors"][prim["indices"]]["bufferView"]]
            blob[v["byteOffset"]:v["byteOffset"] + idx.nbytes] = idx.astype(np.uint32).tobytes()
            bin_changed = True
        if share > SHOWN: m["doubleSided"] = doc_changed = True
    if bin_changed: path.with_suffix(".bin").write_bytes(bytes(blob))
    if doc_changed: path.write_text(json.dumps(doc), encoding="utf-8")
    return wrong


def together(visuals, models):
    """Each model of the pack -> the others of the same piece of visuals_real.json."""
    out = {}
    def walk(v):
        if isinstance(v, list): [walk(x) for x in v]
        if not isinstance(v, dict): return
        if isinstance(v.get("parts"), list):
            group = {models / Path(p["model"]).name for p in v["parts"] if isinstance(p, dict) and str(p.get("model", "")).startswith("realistic/") and "pos" not in p and "rot" not in p}
            for m in group: out.setdefault(m, set()).update(g for g in group - {m} if g.exists())
        for x in v.values(): walk(x)
    walk(json.loads(visuals.read_text(encoding="utf-8")))
    return out


if __name__ == "__main__":
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("names", nargs="*")
    ap.add_argument("--fix", action="store_true")
    ap.add_argument("--part", default="0/1", help="k/n: only the k-th of n shares of the models")
    ap.add_argument("--models", type=Path, default=Path(__file__).resolve().parents[3] / "assets" / "realistic" / "models")
    a = ap.parse_args()
    files = [a.models / f"{n}.gltf" for n in a.names] or sorted(a.models.glob("*.gltf"))
    share, shares = map(int, a.part.split("/"))
    files = files[share::shares]
    from concurrent.futures import ProcessPoolExecutor
    beside = together(Path(__file__).resolve().parents[3] / "assets/data/incremental/visuals_real.json", a.models)
    with ProcessPoolExecutor() as pool:
        for f, wrong in zip(files, pool.map(look, files, [sorted(beside.get(f, ())) for f in files], [a.fix] * len(files))):
            if wrong: print(f.stem, ", ".join(f"{m}: " + " ".join(([f"{n} turned"] if n else []) + ([f"{100 * s:.1f} %"] if s > SHOWN else [])) for m, n, s in wrong))
