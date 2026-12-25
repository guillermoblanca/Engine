"""A minimal glTF writer and .glb reader (numpy only) for the realistic pack: positions, normals, UVs, one primitive per material."""
import json
import struct
import numpy as np


# What a part's name says it is made of, for the ones that were given the photo of the bare earth in another colour: the picture it takes instead and
# the colour (None: its own; the cloth's picture has the earth's mean), and whether it is metal.
CLOTH = ("blanket", "blanket_blue", "canvas", "clay_cloth", "cord", "rag", "rag_red", "sack", "scarf", "shirt")
MADE_OF = {**{k: ("linen", None, 0) for k in CLOTH}, "leather": ("leather", None, 0), "iron": ("iron", (0.62, 0.60, 0.58), 1), "rail": ("iron", (0.74, 0.66, 0.60), 1),
    "bright": ("iron", (1.7, 1.7, 1.75), 1), "band": ("iron", (0.62, 0.50, 0.44), 1), "head": ("iron", (0.72, 0.58, 0.50), 1), "rivet": ("iron", (0.62, 0.50, 0.44), 1), "edge": ("iron", (1.2, 1.1, 1.05), 1)}


def made_of(name, d):
    """The maps and the colour of a part by what it is (MADE_OF)."""
    what = MADE_OF.get(name)
    if what is None or not d.get("arm", "").endswith(("/earth_arm.jpg", "/clay_arm.jpg")): return d
    picture, colour, metal = what
    out = {**d, **{k: d[k].rsplit("/", 1)[0] + f"/{picture}_{k}.jpg" for k in ("albedo", "normal", "arm")}}
    if colour is not None: out["color"] = list(colour)
    if metal: out["metallic"] = 1
    return out


class Mesh:
    """Triangles gathered by material: add(material, positions, normals, uvs, indices)."""
    def __init__(self):
        self.parts = {}

    def add(self, material, p, n, uv, idx):
        part = self.parts.setdefault(material, [[], [], [], [], 0])
        p = np.asarray(p, np.float32).reshape(-1, 3)
        part[0].append(p)
        part[1].append(np.asarray(n, np.float32).reshape(-1, 3))
        part[2].append(np.asarray(uv, np.float32).reshape(-1, 2))
        part[3].append(np.asarray(idx, np.uint32).reshape(-1) + part[4])
        part[4] += len(p)

    def triangles(self):
        return sum(len(i) for part in self.parts.values() for i in part[3]) // 3

    def save(self, path, materials):
        """`materials`: name -> dict(albedo=, normal=, arm=, color=, cutout=bool, metallic=, roughness=, emissive=); the images are paths relative to the .gltf."""
        blob, views, accessors, prims, mats, images, textures = bytearray(), [], [], [], [], [], []

        def texture(uri):
            if uri not in images: images.append(uri); textures.append({"source": len(images) - 1, "sampler": 0})
            return images.index(uri)

        def accessor(a, kind, component, target, bounds=False):
            a = np.ascontiguousarray(a, np.uint32 if component == 5125 else np.float32)   # (a part turned by hand may come back in doubles: the file says floats)
            if not np.isfinite(a).all(): raise ValueError(f"{path.name}: a vertex that is not a number")
            views.append({"buffer": 0, "byteOffset": len(blob), "byteLength": a.nbytes, "target": target})
            blob.extend(a.tobytes())
            acc = {"bufferView": len(views) - 1, "componentType": component, "count": len(a), "type": kind}
            if bounds: acc["min"], acc["max"] = a.min(0).tolist(), a.max(0).tolist()
            accessors.append(acc)
            return len(accessors) - 1

        for name, (p, n, uv, idx, _) in self.parts.items():
            d = made_of(name, materials.get(name, {}))
            m = {"name": name, "pbrMetallicRoughness": {"baseColorFactor": list(d.get("color", [1, 1, 1])) + [1], "metallicFactor": d.get("metallic", 0), "roughnessFactor": d.get("roughness", 1)}}
            if "emissive" in d: m["emissiveFactor"] = list(d["emissive"])
            if "albedo" in d: m["pbrMetallicRoughness"]["baseColorTexture"] = {"index": texture(d["albedo"])}
            if "arm" in d:
                m["pbrMetallicRoughness"]["metallicRoughnessTexture"] = {"index": texture(d["arm"])}
                m["occlusionTexture"] = {"index": texture(d["arm"])}
            if "normal" in d: m["normalTexture"] = {"index": texture(d["normal"])}
            if d.get("cutout"): m.update(alphaMode="MASK", alphaCutoff=0.4, doubleSided=True)
            mats.append(m)
            n = np.concatenate(n)
            n = n / np.maximum(np.linalg.norm(n, axis=1, keepdims=True), 1e-9)
            prims.append({"attributes": {"POSITION": accessor(np.concatenate(p), "VEC3", 5126, 34962, True), "NORMAL": accessor(n.astype(np.float32), "VEC3", 5126, 34962),
                "TEXCOORD_0": accessor(np.concatenate(uv), "VEC2", 5126, 34962)}, "indices": accessor(np.concatenate(idx), "SCALAR", 5125, 34963), "material": len(mats) - 1})
        doc = {"asset": {"version": "2.0", "generator": "GB realistic pack"}, "scene": 0, "scenes": [{"nodes": [0]}], "nodes": [{"mesh": 0}], "meshes": [{"primitives": prims}],
            "materials": mats, "accessors": accessors, "bufferViews": views, "buffers": [{"byteLength": len(blob), "uri": path.stem + ".bin"}]}
        if images:
            doc.update(images=[{"uri": u} for u in images], textures=textures, samplers=[{"wrapS": 10497, "wrapT": 10497, "magFilter": 9729, "minFilter": 9987}])
        path.with_suffix(".bin").write_bytes(bytes(blob))
        path.write_text(json.dumps(doc), encoding="utf-8")


def read_glb(path):
    """[(material name, base colour, positions, normals, indices)] in model space (the node transforms applied) of a .glb with float attributes."""
    data = path.read_bytes()
    size = struct.unpack("<I", data[12:16])[0]
    doc, blob = json.loads(data[20:20 + size]), data[20 + size + 8:]

    def array(i):
        a, types = doc["accessors"][i], {5121: np.uint8, 5123: np.uint16, 5125: np.uint32, 5126: np.float32}
        v, width = doc["bufferViews"][a["bufferView"]], {"SCALAR": 1, "VEC2": 2, "VEC3": 3, "VEC4": 4}[a["type"]]
        t = types[a["componentType"]]
        step = v.get("byteStride", width * np.dtype(t).itemsize)
        start = v.get("byteOffset", 0) + a.get("byteOffset", 0)
        raw = np.lib.stride_tricks.as_strided(np.frombuffer(blob, np.uint8, offset=start), (a["count"], width * np.dtype(t).itemsize), (step, 1))
        return np.ascontiguousarray(raw).view(t).reshape(a["count"], width)

    def matrix(n):
        if "matrix" in n: return np.array(n["matrix"], float).reshape(4, 4).T
        m = np.eye(4)
        x, y, z, w = n.get("rotation", [0, 0, 0, 1])
        r = np.array([[1 - 2 * (y * y + z * z), 2 * (x * y - z * w), 2 * (x * z + y * w)], [2 * (x * y + z * w), 1 - 2 * (x * x + z * z), 2 * (y * z - x * w)],
            [2 * (x * z - y * w), 2 * (y * z + x * w), 1 - 2 * (x * x + y * y)]])
        m[:3, :3] = r * np.array(n.get("scale", [1, 1, 1]))
        m[:3, 3] = n.get("translation", [0, 0, 0])
        return m

    out = []

    def walk(i, parent):
        node = doc["nodes"][i]
        m = parent @ matrix(node)
        if "mesh" in node:
            normal = np.linalg.inv(m[:3, :3]).T
            for prim in doc["meshes"][node["mesh"]]["primitives"]:
                p = array(prim["attributes"]["POSITION"]) @ m[:3, :3].T + m[:3, 3]
                n = array(prim["attributes"]["NORMAL"]) @ normal.T
                m0 = doc["materials"][prim["material"]]
                out.append((m0["name"], m0.get("pbrMetallicRoughness", {}).get("baseColorFactor", [1, 1, 1, 1])[:3], p, n, array(prim["indices"]).reshape(-1).astype(np.uint32)))
        for c in node.get("children", []): walk(c, m)

    for i in doc["scenes"][doc.get("scene", 0)]["nodes"]: walk(i, np.eye(4))
    return out
