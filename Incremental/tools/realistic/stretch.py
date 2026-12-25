"""Where a photo is drawn out over a steep side (the uv of a rock or of its moss are its plan seen from above), the triangle takes it from the side it
faces instead, at the same size. Only for what repeats and has no grain to follow.

    python Incremental/tools/realistic/stretch.py [name...]     (build_pack.py runs it over the whole pack)"""
import json
import sys
from pathlib import Path
import numpy as np

MODELS = Path(__file__).resolve().parents[3] / "assets" / "realistic" / "models"
LOOSE = ("moss", "cliff", "earth", "rockface", "sawn", "stone")   # the pictures without a grain
MOST = 1.6   # times longer one way than the other
TYPES, WIDTH = {5121: np.uint8, 5123: np.uint16, 5125: np.uint32, 5126: np.float32}, {"SCALAR": 1, "VEC2": 2, "VEC3": 3, "VEC4": 4}


def drawn_out(p, uv, tri):
    """For each triangle: how many times longer the picture is one way than the other, how many tiles a metre holds the denser way, its normal."""
    e1, e2 = p[tri[:, 1]] - p[tri[:, 0]], p[tri[:, 2]] - p[tri[:, 0]]
    n = np.cross(e1, e2)
    area = np.linalg.norm(n, axis=1)
    fine = area > 1e-9
    out, tiles = np.ones(len(tri)), np.zeros(len(tri))
    l1 = np.linalg.norm(e1[fine], axis=1)
    x = e1[fine] / l1[:, None]
    y = np.cross(n[fine] / area[fine][:, None], x)
    m = np.stack([np.stack([l1, (e2[fine] * x).sum(1)], 1), np.stack([0 * l1, (e2[fine] * y).sum(1)], 1)], 1)
    q = np.stack([uv[tri[fine, 1]] - uv[tri[fine, 0]], uv[tri[fine, 2]] - uv[tri[fine, 0]]], 2)
    s = np.linalg.svd(q @ np.linalg.inv(m), compute_uv=False)
    out[fine], tiles[fine] = s[:, 0] / np.maximum(s[:, 1], 1e-9), s[:, 0]
    return out, tiles, n


def mend(path):
    """How many triangles were laid again."""
    doc = json.loads(path.read_text(encoding="utf-8"))
    if "meshes" not in doc or doc.get("skins") or len(doc["buffers"]) != 1 or "uri" not in doc["buffers"][0]: return 0
    blob = path.with_name(doc["buffers"][0]["uri"]).read_bytes()

    def read(i):
        a = doc["accessors"][i]
        v = doc["bufferViews"][a["bufferView"]]
        if v.get("byteStride"): raise ValueError(f"{path.name}: interleaved")
        w = WIDTH[a["type"]]
        return np.frombuffer(blob, TYPES[a["componentType"]], a["count"] * w, v.get("byteOffset", 0) + a.get("byteOffset", 0)).reshape(-1, w)
    arrays, count = {}, 0
    for mesh in doc["meshes"]:
        for prim in mesh["primitives"]:
            material = doc["materials"][prim["material"]]
            picture = material.get("pbrMetallicRoughness", {}).get("metallicRoughnessTexture")
            if picture is None or "TEXCOORD_0" not in prim["attributes"]: continue
            name = doc["images"][doc["textures"][picture["index"]]["source"]]["uri"].rsplit("/", 1)[1]
            if name.rsplit("_", 1)[0] not in LOOSE: continue
            at = prim["attributes"]
            p, uv, tri = read(at["POSITION"]).astype(np.float64), read(at["TEXCOORD_0"]).astype(np.float64), read(prim["indices"]).astype(np.int64).reshape(-1, 3)
            out, tiles, n = drawn_out(p, uv, tri)
            bad = out > MOST
            if bad.sum() < 1: continue
            good = tiles[(out < 1.5) & (tiles > 0)]
            size = float(np.median(good)) if len(good) > 20 else float(np.median(tiles[bad]))
            size = min(size, float(np.median(tiles[bad])) * 1.5) if len(good) <= 20 else size
            axis = np.abs(n[bad]).argmax(1)
            corners = tri[bad]
            fresh = np.zeros((len(corners), 3, 2))
            for k, (a, b) in enumerate(((2, 1), (0, 2), (0, 1))):
                of = axis == k
                fresh[of] = np.stack([p[corners[of]][..., a], -p[corners[of]][..., b] if b == 1 else p[corners[of]][..., b]], -1) * size
            # (a corner shared by triangles laid the same way stays one vertex)
            key = np.stack([corners.reshape(-1), np.repeat(axis, 3)], 1)
            keep, first, back = np.unique(key, axis=0, return_index=True, return_inverse=True)
            for attribute, i in at.items():
                a = read(i)
                arrays[i] = np.concatenate([a, fresh.reshape(-1, 2)[first].astype(a.dtype) if attribute == "TEXCOORD_0" else a[keep[:, 0]]])
            tri = tri.copy()
            tri[bad] = (len(p) + back.reshape(-1)).reshape(-1, 3)
            arrays[prim["indices"]] = tri.reshape(-1, 1).astype(np.uint32)
            count += int(bad.sum())
    if not count: return 0
    data, views = bytearray(), []
    for i, a in enumerate(doc["accessors"]):
        values = arrays.get(i, read(i))
        view = {k: v for k, v in doc["bufferViews"][a["bufferView"]].items() if k == "target"}
        while len(data) % 4: data.append(0)
        views.append({"buffer": 0, "byteOffset": len(data), "byteLength": values.nbytes, **view})
        data.extend(values.tobytes())
        a.update(bufferView=i, count=len(values))
        a.pop("byteOffset", None)
        if values.dtype == np.uint32: a["componentType"] = 5125
    doc["bufferViews"], doc["buffers"][0]["byteLength"] = views, len(data)
    path.with_name(doc["buffers"][0]["uri"]).write_bytes(bytes(data))
    path.write_text(json.dumps(doc), encoding="utf-8")
    return count


def main(names=()):
    for path in [MODELS / f"{n}.gltf" for n in names] or sorted(MODELS.glob("*.gltf")):
        if n := mend(path): print(f"{path.stem}: {n} triangles laid again", flush=True)


if __name__ == "__main__": main(sys.argv[1:])
