"""Downloads the CC0 textures, the sky and the scans of the realistic look from Poly Haven and prepares them for the engine."""
import json
import urllib.request
from concurrent.futures import ThreadPoolExecutor
import numpy as np
from PIL import Image

AGENT = {"User-Agent": "realistic-pack-builder/1.0"}
# our name: (Poly Haven asset, mean colour it is brought to, sRGB 0..255; None keeps its own)
SURFACES = {
    "wood": ("weathered_brown_planks", (150, 112, 76)), "bark": ("pine_bark", (112, 84, 64)), "stone": ("sandstone_cracks", (190, 164, 126)),
    "plaster": ("painted_plaster_wall", (236, 229, 214)), "tiles": ("clay_roof_tiles_03", (176, 98, 62)), "clay": ("dirt_floor", (170, 98, 62)),
    "earth": ("dirt_floor", (124, 90, 62)), "paint": ("weathered_brown_planks", (96, 116, 128), 0.12),
}
# the ground's layers (GB::SurfaceLayerKind names): made of one albedo + height map and one normal, roughness and occlusion map
GROUND = {"sand": ("sand_03", (222, 194, 150)), "rock": ("marble_cliff_03", (186, 158, 118)), "path": ("dirt_floor", (186, 154, 114)),
    "gravel": ("river_small_rocks", (142, 124, 94)), "dry": ("forest_leaves_02", (150, 128, 82)), "grass": ("forest_leaves_02", (122, 116, 66))}
RELIEF = {"sand": 0.45, "path": 0.8}   # (a low sun makes a rough field of a beach's grain)
SKY = "kloppenheim_06_puresky"
SCANS = ["namaqualand_boulder_03", "namaqualand_boulder_05", "namaqualand_boulder_06", "rock_face_02", "namaqualand_cliff_02", "coast_rocks_05"]


def get(url):
    for attempt in range(3):
        try: return urllib.request.urlopen(urllib.request.Request(url, headers=AGENT), timeout=90).read()
        except OSError:
            if attempt == 2: raise


def sea_below(hdr):
    """The sky map (Radiance, run-length rows) with the half under the horizon, streaks in this one, as even haze that darkens to deep sea."""
    start = hdr.index(b"\n", hdr.index(b"\n\n") + 2) + 1
    size = hdr[:start].split(b"\n")[-2].split()
    h, w, rows, at = int(size[1]), int(size[3]), [], start
    for _ in range(h):
        first = at
        if hdr[at:at + 4] != bytes([2, 2, w >> 8, w & 255]): raise ValueError("the sky map is not a run-length Radiance file")
        at += 4
        for _ in range(4):
            x = 0
            while x < w:
                n = hdr[at]
                if n > 128: x, at = x + n - 128, at + 2
                else: x, at = x + n, at + 1 + n
        rows.append((first, at))
    row, a = np.zeros((4, w), np.uint8), rows[int(h * 0.494)][0] + 4
    for c in range(4):
        x = 0
        while x < w:
            n = hdr[a]
            if n > 128: row[c, x:x + n - 128], x, a = hdr[a + 1], x + n - 128, a + 2
            else: row[c, x:x + n], x, a = np.frombuffer(hdr[a + 1:a + 1 + n], np.uint8), x + n, a + 1 + n
    line = row[:3] * np.exp2(row[3].astype(np.float32) - 136)
    k = np.exp(-0.5 * ((np.arange(w) - w / 2) / (w * 0.04)) ** 2)
    line = np.real(np.fft.ifft(np.fft.fft(line, axis=1) * np.fft.fft(np.fft.ifftshift(k / k.sum())), axis=1)).clip(1e-4)
    out = [hdr[:rows[h // 2][0]]]
    for y in range(h // 2, h):
        t = min((y - h // 2 + 1) / 2, 1.0)   # (at once: the sea the game draws ends a hair under the horizon, and a pale sky would show as a line there)
        rgb = line * (1 - t) + np.array([[0.05], [0.085], [0.13]]) * t
        e = np.ceil(np.log2(rgb.max(0)) + 1e-3)
        px = np.vstack([(rgb * np.exp2(8 - e)).clip(0, 255), e + 128]).astype(np.uint8)
        out.append(bytes([2, 2, w >> 8, w & 255]))
        for c in range(4):
            for x in range(0, w, 128): out.append(bytes([len(px[c, x:x + 128])]) + px[c, x:x + 128].tobytes())
    return b"".join(out)


def files(asset): return json.loads(get("https://api.polyhaven.com/files/" + asset))


def cached(cache, url):
    path = cache / url.rsplit("/", 1)[1]
    if not path.exists():
        data = get(url)
        path.write_bytes(data)
    return path


def channel(cache, info, name, size="1k"):
    if name not in info: return None
    kinds = info[name][size]
    return Image.open(cached(cache, (kinds.get("jpg") or kinds["png"])["url"]))


def toward(rgb, mean):
    """The picture with its mean (linear) moved to `mean` (sRGB 0..255), its contrast kept."""
    if mean is None: return rgb
    linear = (rgb.astype(np.float32) / 255.0) ** 2.2
    linear *= ((np.array(mean, np.float32) / 255.0) ** 2.2) / np.maximum(linear.mean((0, 1)), 1e-4)
    return (np.clip(linear, 0, 1) ** (1 / 2.2) * 255 + 0.5).astype(np.uint8)


def surface(cache, out, name, asset, mean, own=1.0):
    """`own`: how much of the picture's own colour stays (0: its light and dark alone, for paint)."""
    info = files(asset)
    rgb = np.asarray(channel(cache, info, "Diffuse").convert("RGB")).astype(np.float32)
    rgb = rgb.mean(2, keepdims=True) * (1 - own) + rgb * own
    Image.fromarray(toward(rgb, mean)).save(out / f"{name}_albedo.jpg", quality=92)
    channel(cache, info, "nor_gl").convert("RGB").save(out / f"{name}_normal.jpg", quality=95)
    channel(cache, info, "arm").convert("RGB").save(out / f"{name}_arm.jpg", quality=92)


def ground(cache, out, name, asset, mean, side=1024):
    info = files(asset)

    def load(ch, mode): return np.asarray(channel(cache, info, ch).convert(mode).resize((side, side), Image.LANCZOS))
    albedo = toward(load("Diffuse", "RGB"), mean)
    height = np.asarray(channel(cache, info, "Displacement"), np.float32)
    height = height.mean(2) if height.ndim == 3 else height
    lo, hi = np.percentile(height, (0.5, 99.5))
    height = Image.fromarray((np.clip((height - lo) / max(hi - lo, 1e-6), 0, 1) * 255).astype(np.uint8)).resize((side, side), Image.LANCZOS)
    normal, arm = load("nor_gl", "RGB").astype(np.float32), load("arm", "RGB")
    normal[..., :2] = 127.5 + (normal[..., :2] - 127.5) * RELIEF.get(name, 1.0)
    normal = normal.astype(np.uint8)
    Image.fromarray(np.dstack([albedo, np.asarray(height)]), "RGBA").save(out / f"ground_{name}_albedo.png")
    # (the ground's v runs down the picture: the green of an OpenGL normal map turns round)
    Image.fromarray(np.dstack([normal[..., 0], 255 - normal[..., 1], arm[..., 1], arm[..., 0]]), "RGBA").save(out / f"ground_{name}_surface.png")


def scan(cache, asset):
    """The scan's glTF with its 1k textures in the cache; returns its path."""
    folder = cache / asset
    folder.mkdir(exist_ok=True)
    entry = files(asset)["gltf"]["1k"]["gltf"]
    target = folder / (asset + ".gltf")
    for name, url in [(target.name, entry["url"])] + [(n, v["url"]) for n, v in entry["include"].items()]:
        path = (folder / name).resolve()
        if folder.resolve() not in path.parents: raise ValueError("unexpected path in the answer: " + name)
        path.parent.mkdir(parents=True, exist_ok=True)
        if not path.exists(): path.write_bytes(get(url))
    return target


def download(cache, out):
    with ThreadPoolExecutor(8) as pool:
        jobs = [pool.submit(surface, cache, out, n, *v) for n, v in SURFACES.items()] + [pool.submit(ground, cache, out, n, *v) for n, v in GROUND.items()]
        sky = pool.submit(lambda: (out / "sky.hdr").write_bytes(sea_below(cached(cache, files(SKY)["hdri"]["2k"]["hdr"]["url"]).read_bytes())))
        scans = {a: pool.submit(scan, cache, a) for a in SCANS}
        for j in jobs + [sky]: j.result()
        return {a: j.result() for a, j in scans.items()}
