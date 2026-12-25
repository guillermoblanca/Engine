"""Downloads the CC0 textures, the sky and the scans of the realistic look from Poly Haven and prepares them for the engine."""
import io
import json
import math
import urllib.request
import zipfile
from concurrent.futures import ThreadPoolExecutor
import numpy as np
from PIL import Image, ImageDraw

AGENT = {"User-Agent": "realistic-pack-builder/1.0"}
# our name: (Poly Haven asset, mean colour it is brought to, sRGB 0..255; None keeps its own)
SURFACES = {
    "bark": ("pine_bark", (112, 84, 64)), "stone": ("sandstone_cracks", (190, 164, 126)),
    "plaster": ("painted_plaster_wall", (224, 215, 198), 1.0, "2k", 2.4), "tiles": ("clay_roof_tiles_03", (176, 98, 62)), "clay": ("dirt_floor", (170, 98, 62)),
    "earth": ("dirt_floor", (124, 90, 62)), "paint": ("weathered_brown_planks", (96, 116, 128), 0.12),
    "cliff": ("marble_cliff_03", (190, 158, 114)), "rockface": ("rock_face_03", (178, 146, 106)),
}
# the ground's layers (GB::SurfaceLayerKind names): made of one albedo + height map and one normal, roughness and occlusion map
GROUND = {"sand": ("sand_03", (222, 194, 150)), "rock": ("marble_cliff_03", (186, 158, 118)), "path": ("dirt_floor", (186, 154, 114)),
    "gravel": ("river_small_rocks", (142, 124, 94)), "dry": ("forest_leaves_02", (150, 128, 82)), "grass": ("forest_leaves_02", (122, 116, 66))}
RELIEF = {"sand": 0.45, "path": 0.8}   # (a low sun makes a rough field of a beach's grain)
# the skies of a day (look_real.json `day`): our name -> (Poly Haven asset, how the photograph is taken for another hour)
SKIES = {"sky": ("rocky_ridge_puresky", None), "dusk": ("belfast_sunset_puresky", None), "sky_dawn": ("qwantani_dusk_2_puresky", None),
    "sky_morning": ("kloppenheim_06_puresky", None), "sky_noon": ("kloofendal_48d_partly_cloudy_puresky", None), "sky_night": ("kloofendal_48d_partly_cloudy_puresky", "moonlit")}
SCANS = ["namaqualand_boulder_03", "namaqualand_boulder_05", "namaqualand_boulder_06", "rock_face_02", "namaqualand_cliff_02", "coast_rocks_05"]


def get(url):
    for attempt in range(3):
        try: return urllib.request.urlopen(urllib.request.Request(url, headers=AGENT), timeout=90).read()
        except OSError:
            if attempt == 2: raise


GLOW = 1.6   # how far over 1 the sky by the sun goes


def moonlit(rgb):
    """The midday's tall clouds as the moon lights them, seen the other way round: the blue between them deep and dark, where the game draws the
    stars (NightStars, lib/sky: under 0.16), and the clouds silver."""
    rgb = rgb[:, ::-1]
    light = np.array([0.21, 0.72, 0.07], np.float32) @ rgb
    blue = (rgb[2] - rgb[0]) / np.maximum(rgb.max(0), 1e-5)
    cloud = 1 - np.clip((blue - 0.22) / 0.30, 0, 1)
    cloud = cloud * cloud * (3 - 2 * cloud)
    return np.array([[0.038], [0.082], [0.185]]) * (0.5 + 0.8 * light) * (1 - cloud) + np.array([[0.50], [0.63], [0.88]]) * (0.05 + 0.62 * light ** 1.5 / (1 + 0.4 * light ** 1.5)) * cloud


def sea_below(hdr, tone=None, bright=True):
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
    def decoded(a):
        row = np.zeros((4, w), np.uint8)
        for c in range(4):
            x = 0
            while x < w:
                n = hdr[a]
                if n > 128: row[c, x:x + n - 128], x, a = hdr[a + 1], x + n - 128, a + 2
                else: row[c, x:x + n], x, a = np.frombuffer(hdr[a + 1:a + 1 + n], np.uint8), x + n, a + 1 + n
        return row[:3] * np.exp2(row[3].astype(np.float32) - 136)
    toned = tone or (lambda rgb: rgb)
    line = toned(decoded(rows[int(h * 0.494)][0] + 4))
    # what is under the horizon, as bright as the sky over it asks (`bright`: as it was written, for a full afternoon), and cold in the moonlight
    ground = 1 if bright else np.mean([np.minimum(toned(decoded(rows[y][0] + 4)), 8).mean() for y in range(h // 8, h // 2, 24)]) / 0.75
    deep = np.array([[0.05], [0.085], [0.13]]) * min(ground, 1)
    lit = np.array([[0.40], [0.235], [0.11]] if tone is None else [[0.16], [0.21], [0.29]]) * ground
    k = np.exp(-0.5 * ((np.arange(w) - w / 2) / (w * 0.04)) ** 2)
    line = np.real(np.fft.ifft(np.fft.fft(line, axis=1) * np.fft.fft(np.fft.ifftshift(k / k.sum())), axis=1)).clip(1e-4)
    out = [hdr[:start]]
    def put(rgb):
        e = np.ceil(np.log2(rgb.max(0)) + 1e-3)
        px = np.vstack([(rgb * np.exp2(8 - e)).clip(0, 255), e + 128]).astype(np.uint8)
        out.append(bytes([2, 2, w >> 8, w & 255]))
        for c in range(4):
            for x in range(0, w, 128): out.append(bytes([len(px[c, x:x + 128])]) + px[c, x:x + 128].tobytes())
    # (the sun's own disc off, whose light the game gives, and the glow round it brought down softly: the clouds before it still show)
    for first, _ in rows[:h // 2]:
        rgb = decoded(first + 4)
        top = np.maximum(rgb.max(0), 1e-5)
        rgb = (rgb * np.where(top > 1, (1 + (top - 1) / (1 + (top - 1) / GLOW)) / top, 1))
        put(toned(rgb).clip(1e-5))
    for y in range(h // 2, h):
        t = min((y - h // 2 + 1) / 2, 1.0)   # (at once: the sea the game draws ends a hair under the horizon, and a pale sky would show as a line there)
        # (and farther down, the light the sunlit ground gives back: nobody sees it, but the trunks and the undersides take their shade from it)
        g = min(max((y - h * 0.525) / (h * 0.12), 0), 1)
        below = deep * (1 - g) + lit * g
        put(line * (1 - t) + below * t)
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


def surface(cache, out, name, asset, mean, own=1.0, size="2k", relief=1.0):
    """`own`: how much of the picture's own colour stays (0: its light and dark alone, for paint). `relief`: times its slopes (a trowel's marks are lost in the sun)."""
    info = files(asset)
    rgb = np.asarray(channel(cache, info, "Diffuse", size).convert("RGB")).astype(np.float32)
    rgb = rgb.mean(2, keepdims=True) * (1 - own) + rgb * own
    Image.fromarray(toward(rgb, mean)).save(out / f"{name}_albedo.jpg", quality=90)
    normal = channel(cache, info, "nor_gl", size).convert("RGB")
    if relief != 1.0:
        n = np.asarray(normal, np.float32) / 127.5 - 1
        n[..., :2] *= relief
        normal = Image.fromarray(((n / np.linalg.norm(n, axis=2, keepdims=True) * 0.5 + 0.5) * 255).astype(np.uint8))
    normal.save(out / f"{name}_normal.jpg", quality=91)
    channel(cache, info, "arm").convert("RGB").save(out / f"{name}_arm.jpg", quality=90)   # (half the side: roughness and occlusion change slowly)


def ambient(cache, name, size="1K"):
    """The pictures of an ambientCG material (CC0) by what they are: Color, NormalGL, Roughness, Metalness, AmbientOcclusion (what it has)."""
    path = cache / f"{name}_{size}-JPG.zip"
    if not path.exists(): path.write_bytes(get(f"https://ambientcg.com/get?file={path.name}"))
    with zipfile.ZipFile(path) as z:
        return {n.rsplit("_", 1)[1][:-4]: Image.open(io.BytesIO(z.read(n))).convert("RGB") for n in z.namelist() if n.endswith(".jpg") and "_" in n}


def packed(maps, side):
    """The occlusion, roughness and metal of an ambientCG material as one picture."""
    one = lambda k, default: np.asarray(maps[k].convert("L").resize((side, side), Image.LANCZOS)) if k in maps else np.full((side, side), default, np.uint8)
    return np.dstack([one("AmbientOcclusion", 255), one("Roughness", 230), one("Metalness", 0)])


def tangled(normal, more, share):
    """The slopes of two normal maps added up (the second one's by `share`)."""
    a, b = (np.asarray(m, np.float32) / 127.5 - 1 for m in (normal, more))
    n = np.dstack([a[..., 0] / np.maximum(a[..., 2], 0.2) + share * b[..., 0] / np.maximum(b[..., 2], 0.2), a[..., 1] / np.maximum(a[..., 2], 0.2) + share * b[..., 1] / np.maximum(b[..., 2], 0.2), np.ones_like(a[..., 0])])
    return ((n / np.linalg.norm(n, axis=2, keepdims=True) * 0.5 + 0.5) * 255).astype(np.uint8)


def old_wood(cache, out, side=2048, mean=(135, 103, 71)):
    """The wood of one board, its grain along u and no joint across it: a scanned old timber with its cracks (half a metre of it, laid twice each way)
    whose tone is a second board's, over the whole tile, so the eye does not catch the first one's repeat."""
    info = files("rough_wood")
    turn = lambda im: im.convert("RGB").resize((side // 2, side // 2), Image.LANCZOS).transpose(Image.ROTATE_90)
    twice = lambda a: np.tile(a, (2, 2, 1))
    crack = twice(np.asarray(turn(channel(cache, info, "Diffuse", "1k")), np.float32) / 255) ** 2.2
    n = np.asarray(turn(channel(cache, info, "nor_gl", "1k")), np.float32)
    n = twice(np.dstack([255 - n[..., 1], n[..., 0], n[..., 2]]))   # (the slopes turn with the picture)
    arm = twice(np.asarray(turn(channel(cache, info, "arm", "1k"))))
    board_ = ambient(cache, "Wood049")
    tone = np.asarray(board_["Color"].resize((side, side), Image.LANCZOS), np.float32) / 255
    tone = tone ** 2.2
    rgb = crack * 0.75 * (0.35 + 0.65 * tone / tone.mean((0, 1))) + 0.25 * tone * crack.mean() / tone.mean()
    grey = rgb.mean(2, keepdims=True)
    rgb = grey * np.array([1.18, 0.98, 0.78]) * 0.55 + rgb * 0.45   # (dry pine, not driftwood)
    rgb *= ((np.array(mean) / 255.0) ** 2.2) / rgb.mean((0, 1))
    Image.fromarray((np.clip(rgb, 0, 1) ** (1 / 2.2) * 255).astype(np.uint8)).save(out / "wood_albedo.jpg", quality=90)
    grain = np.asarray(board_["NormalGL"].resize((side, side), Image.LANCZOS), np.float32)
    Image.fromarray(tangled(n, grain, 0.6)).save(out / "wood_normal.jpg", quality=91)
    arm = arm.copy()
    arm[..., 2] = 0
    Image.fromarray(arm).resize((side // 2, side // 2), Image.LANCZOS).save(out / "wood_arm.jpg", quality=90)


# our name: (ambientCG material or Poly Haven asset, mean colour, ...): what is not stone nor wood. The cloth keeps the mean the clothes' colours were chosen on.
SCANNED = {"iron": ("Metal021", (112, 108, 106), 1024, "1K", 0.6), "moss": ("Moss001", (62, 74, 22))}
CLOTH = {"linen": ("hessian_230", (124, 90, 62), 0.3), "leather": ("brown_leather", (150, 104, 70))}


def materials(cache, out):
    """What the photos of SURFACES do not give: the wood of a board, iron, moss, cloth and leather."""
    old_wood(cache, out)
    for name, v in SCANNED.items(): scanned(cache, out, name, *v)
    for name, v in CLOTH.items(): surface(cache, out, name, *v, size="1k")


def scanned(cache, out, name, asset, mean, side=1024, size="1K", metal=None):
    """A surface of ambientCG as the pack's: its colour brought to `mean`, its four other maps in one."""
    maps = ambient(cache, asset, size)
    Image.fromarray(toward(np.asarray(maps["Color"].resize((side, side), Image.LANCZOS)), mean)).save(out / f"{name}_albedo.jpg", quality=91)
    maps["NormalGL"].resize((side, side), Image.LANCZOS).save(out / f"{name}_normal.jpg", quality=92)
    arm = packed(maps, side)
    if metal is not None:   # (iron left out in the weather: under its skin of rust it mirrors little)
        arm[..., 2] = (arm[..., 2] * metal).astype(np.uint8)
        arm[..., 1] = (110 + arm[..., 1] * 0.55).clip(0, 255).astype(np.uint8)
    Image.fromarray(arm).save(out / f"{name}_arm.jpg", quality=91)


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


def brass(out, side=512, seed=6):
    """Old brass, light grey for a material's colour: rubbed bright in patches, dull and dark in others, with fine scratches."""
    rng = np.random.default_rng(seed)
    f = np.hypot(*np.meshgrid(np.fft.fftfreq(side) * side, np.fft.fftfreq(side) * side))

    def cloud(low, high):
        a = np.real(np.fft.ifft2(np.fft.fft2(rng.normal(0, 1, (side, side))) * ((f >= low) & (f <= high)) / np.maximum(f, 1) ** 1.1))
        return a / a.std()
    dull = np.clip(0.3 + 0.2 * cloud(1, 9) + 0.05 * cloud(30, 200), 0, 1)[..., None]
    grey = 235 * (1 - dull) + np.array([112, 116, 96.0]) * dull
    Image.fromarray(np.clip(grey, 0, 255).astype(np.uint8)).save(out / "brass_albedo.jpg", quality=93)
    arm = np.concatenate([np.full_like(dull, 255), 255 * (0.24 + 0.42 * dull), 255 * (1 - 0.45 * dull)], 2)
    Image.fromarray(np.clip(arm, 0, 255).astype(np.uint8)).save(out / "brass_arm.jpg", quality=93)
    bump = cloud(6, 60) * 0.12
    n = np.stack([-np.gradient(bump, axis=1) * 1.5, np.gradient(bump, axis=0) * 1.5, np.ones((side, side))], 2)
    Image.fromarray((127.5 + 127.5 * n / np.linalg.norm(n, axis=2, keepdims=True)).astype(np.uint8)).save(out / "brass_normal.jpg", quality=95)


def ore(out, side=512, seed=5):
    """Copper ore: a rusty stone with verdigris in its hollows and along its veins, on the relief of the walls' stone."""
    rng = np.random.default_rng(seed)
    grey = np.asarray(Image.open(out / "stone_albedo.jpg").convert("L").resize((side, side), Image.LANCZOS)).astype(np.float32)
    grey = np.clip(grey / grey.mean(), 0.35, 1.7)

    def cloud(low, high):
        f = np.hypot(*np.meshgrid(np.fft.fftfreq(side) * side, np.fft.fftfreq(side) * side))
        a = np.real(np.fft.ifft2(np.fft.fft2(rng.normal(0, 1, (side, side))) * ((f >= low) & (f <= high)) / np.maximum(f, 1) ** 1.3))
        return a / a.std()

    def ramp(x, lo, hi): return np.clip((x - lo) / (hi - lo), 0, 1)[..., None]
    green, vein, dark, pale = cloud(2, 60), np.abs(cloud(3, 40)), cloud(2, 50), cloud(5, 90)
    col = np.array([196, 104, 58.0]) * (1 - ramp(dark, 0.2, 1.1)) + np.array([112, 66, 50.0]) * ramp(dark, 0.2, 1.1)
    col = col + (np.array([222, 170, 122.0]) - col) * ramp(pale, 1.0, 1.7) * 0.8
    t = np.maximum(ramp(green, 0.35, 0.75), ramp(-vein, -0.13, -0.05) * 0.7)
    teal = np.array([74, 158, 142.0]) + (np.array([134, 196, 172.0]) - np.array([74, 158, 142.0])) * ramp(pale, -0.6, 1.0)
    col = col + (teal - col) * t
    Image.fromarray(np.clip(col * grey[..., None] ** 0.8, 0, 255).astype(np.uint8)).save(out / "ore_albedo.jpg", quality=93)
    for kind in ("normal", "arm"): Image.open(out / f"stone_{kind}.jpg").resize((side, side), Image.LANCZOS).save(out / f"ore_{kind}.jpg", quality=93)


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


def waves(rng, across, along, side=1024, low=0.0):
    """Even noise that repeats both ways, 0..1: `across` waves over v, `along` over u, none slower than `low` of them."""
    f = np.fft.fft2(rng.normal(0, 1, (side, side)))
    kv, ku = np.meshgrid(np.fft.fftfreq(side) * side, np.fft.fftfreq(side) * side, indexing="ij")
    r = np.hypot(kv / across, ku / along)
    n = np.fft.ifft2(f * np.exp(-r * r) * (r > low)).real
    return 0.5 + 0.5 * np.clip(n / (2.2 * n.std()), -1, 1)


def bumps(height, strength):
    """A normal map (OpenGL) of a height of 0..1, the pictures being a texel tall per unit of `strength`."""
    h = height * strength
    gx, gy = (np.roll(h, -1, 1) - np.roll(h, 1, 1)) / 2, (np.roll(h, -1, 0) - np.roll(h, 1, 0)) / 2
    n = np.dstack([-gx, gy, np.ones_like(h)])
    return ((n / np.linalg.norm(n, axis=2, keepdims=True) * 0.5 + 0.5) * 255).astype(np.uint8)


def board(out):
    """The wood of one board, its grain along u and no joint across it (a photo of planks shows its joints on every board): weathered pine."""
    r = np.random.default_rng(31)
    v = np.mgrid[0:1024, 0:1024][0] / 1024
    warp = waves(r, 5, 1.6) - 0.5
    rings = 0.5 + 0.5 * np.sin(2 * math.pi * (9 * v + 1.1 * warp + 0.35 * (waves(r, 14, 2) - 0.5)))
    fine, hair, blotch = waves(r, 90, 3), waves(r, 260, 9), waves(r, 4, 2)
    split = np.clip((waves(r, 110, 1.8, low=0.2) - 0.9) / 0.08, 0, 1) * np.clip((waves(r, 5, 5) - 0.45) / 0.2, 0, 1)   # (a few cracks along the grain)
    tone = np.clip(0.40 * rings ** 1.6 + 0.34 * fine + 0.26 * hair, 0, 1)
    dark, pale, grey = np.array([0.36, 0.235, 0.14]), np.array([0.74, 0.575, 0.395]), np.array([0.60, 0.53, 0.45])
    rgb = dark + (pale - dark) * tone[..., None]
    rgb = rgb + (grey * (0.5 + 0.6 * tone[..., None]) - rgb) * (0.35 * blotch[..., None])
    rgb *= 1 - 0.6 * split[..., None]
    Image.fromarray((np.clip(rgb, 0, 1) * 255).astype(np.uint8)).save(out / "wood_albedo.jpg", quality=93)
    Image.fromarray(bumps(0.45 * fine + 0.35 * hair + 0.3 * rings - 1.1 * split, 5.0)).save(out / "wood_normal.jpg", quality=95)
    arm = np.dstack([1 - 0.6 * split, 0.88 - 0.16 * tone, np.zeros_like(tone)])
    Image.fromarray((arm * 255).astype(np.uint8)).save(out / "wood_arm.jpg", quality=92)


def log_end(out, side=512):
    """A sawn end of a pine log: its rings round a heart off the middle, the red heartwood, radial cracks and the rim of bark."""
    r = np.random.default_rng(32)
    y, x = np.mgrid[0:side, 0:side] / side * 2 - 1
    a, d = np.arctan2(y - 0.05, x + 0.07), np.hypot(x + 0.07, y - 0.05)
    wob = sum(r.uniform(0.002, 0.008) * np.sin(k * a + r.uniform(0, 6.28)) for k in (2, 3, 5, 8))
    q = d * (1 + 2.4 * wob)
    ring = 0.5 + 0.5 * np.sin(2 * math.pi * 21 * q ** 0.85)
    heart = np.clip((0.55 - q) / 0.12, 0, 1)[..., None]
    rgb = np.array([0.84, 0.645, 0.40]) * (1 - heart) + np.array([0.74, 0.46, 0.25]) * heart
    rgb = rgb * (0.70 + 0.36 * ring[..., None]) * (0.9 + 0.2 * waves(r, 40, 40, side)[..., None])
    for _ in range(9):
        at, reach = r.uniform(-math.pi, math.pi), r.uniform(0.35, 0.95)
        off = np.abs(np.angle(np.exp(1j * (a - at - 0.08 * np.sin(9 * d))))) * d
        rgb *= 1 - 0.75 * (np.clip(1 - off / 0.012, 0, 1) * (d < reach) * (d > 0.05))[..., None]
    rim = np.clip((np.hypot(x, y) - 0.93) / 0.03, 0, 1)[..., None]
    rgb = rgb * (1 - rim) + np.array([0.24, 0.15, 0.10]) * rim
    Image.fromarray((np.clip(rgb, 0, 1) * 255).astype(np.uint8)).save(out / "log_end_albedo.jpg", quality=93)


def needles(out, side=1024):
    """The ground under pines: a carpet of fallen needles in pairs, rust over brown over earth, with cones' scales and bits of bark. Repeats both ways."""
    r = np.random.default_rng(33)
    big = side * 2
    base = 0.6 * waves(r, 12, 12, side) + 0.4 * waves(r, 60, 60, side)
    rgb = Image.fromarray((np.array([0.21, 0.13, 0.076]) * (0.7 + 0.6 * base[..., None]) * 255).astype(np.uint8)).resize((big, big))
    tall = Image.fromarray((base * 60).astype(np.uint8)).resize((big, big))
    d, h = ImageDraw.Draw(rgb), ImageDraw.Draw(tall)
    old, fresh, pale = np.array([82, 56, 36]), np.array([156, 104, 62]), np.array([202, 160, 106])

    def around(points, colour, level, width):
        q = np.array(points)
        for ox in (-big, 0, big):
            for oy in (-big, 0, big):
                m = q + [ox, oy]
                if m.max(0)[0] < 0 or m.max(0)[1] < 0 or m.min(0)[0] > big or m.min(0)[1] > big: continue
                d.line([tuple(k) for k in m], fill=tuple(int(c) for c in colour), width=width)
                h.line([tuple(k) for k in m], fill=int(level), width=width)
    count = 15000
    for i in range(count):
        t = i / count   # (the later over the earlier: from the old, dark ones up)
        at, a, length = r.uniform(0, big, 2), r.uniform(0, 2 * math.pi), r.uniform(0.045, 0.075) * big
        k = r.uniform(0, 1)
        colour = (old + (fresh - old) * min(1, t * 0.9 + 0.25 * k)) * r.uniform(0.85, 1.36)
        if k > 0.93: colour = pale * r.uniform(0.8, 1.0)
        for s in (-1, 1):
            bend = a + s * r.uniform(0.03, 0.12)
            mid = at + np.array([math.cos(bend), math.sin(bend)]) * length * 0.5
            end = mid + np.array([math.cos(bend + s * 0.1), math.sin(bend + s * 0.1)]) * length * 0.5
            around([at, mid, end], colour, 60 + 190 * t, 4 if t > 0.5 else 5)
    for _ in range(150):   # (scales and bark)
        at, a, w = r.uniform(0, big, 2), r.uniform(0, 6.28), r.uniform(8, 20)
        around([at, at + np.array([math.cos(a), math.sin(a)]) * w * 1.5], np.array([104, 70, 48]) * r.uniform(0.6, 1.3), 235, int(w))
    albedo = np.asarray(rgb.resize((side, side), Image.LANCZOS))
    height = np.asarray(tall.resize((side, side), Image.LANCZOS), np.float32) / 255
    normal = bumps(height, 5.0)
    Image.fromarray(np.dstack([albedo, (height * 255).astype(np.uint8)]), "RGBA").save(out / "ground_litter_albedo.png")
    rough, dim = np.full((side, side), 235, np.uint8), (255 * (0.55 + 0.45 * height)).astype(np.uint8)
    Image.fromarray(np.dstack([normal[..., 0], 255 - normal[..., 1], rough, dim]), "RGBA").save(out / "ground_litter_surface.png")


def mine_ground(cache, out, side=2048):
    """The mine's floor, 4 m of it: a stony trail over dark mud, laid by their own heights (the stones stand out of the mud, no fade between them)."""
    def load(asset, times):
        info, px = files(asset), side // times
        get_ = lambda ch, mode: np.asarray(channel(cache, info, ch).convert(mode).resize((px, px), Image.LANCZOS)).astype(np.float32)
        height = np.asarray(channel(cache, info, "Displacement"), np.float32)
        height = height.mean(2) if height.ndim == 3 else height
        lo, hi = np.percentile(height, (1, 99))
        height = np.asarray(Image.fromarray(np.clip((height - lo) / (hi - lo), 0, 1).astype(np.float32)).resize((px, px), Image.LANCZOS))
        return [np.tile(a, (times, times) + (1,) * (a.ndim - 2))[:side, :side] for a in (get_("Diffuse", "RGB"), get_("nor_gl", "RGB"), get_("arm", "RGB"), height)]
    stony, mud = load("rocky_trail", 2), load("brown_mud_rocks_01", 4)
    r = np.random.default_rng(61)
    patch = 0.62 * waves(r, 2, 3, side) + 0.38 * waves(r, 9, 8, side)
    patch = (patch - patch.mean()) / patch.std()
    w = np.clip((stony[3] - 0.5 * mud[3] + 0.20 * patch - 0.10) / 0.09 + 0.5, 0, 1)[..., None]
    albedo = toward(np.clip(stony[0], 0, 255), (134, 112, 85)) * w + toward(np.clip(mud[0], 0, 255), (96, 75, 54)) * (1 - w)
    normal, arm = stony[1] * w + mud[1] * (1 - w), stony[2] * w + mud[2] * (1 - w)
    arm[..., 1:2] *= 0.72 + 0.28 * w   # (the mud is damp: it shines a little)
    for name, a, q in (("albedo", albedo, 93), ("normal", normal, 95), ("arm", arm, 92)):
        Image.fromarray(np.clip(a, 0, 255).astype(np.uint8)).save(out / f"mineground_{name}.jpg", quality=q)


def sky(cache, out, name):
    asset, tone = SKIES[name]
    raw = cached(cache, files(asset)["hdri"]["2k"]["hdr"]["url"]).read_bytes()
    (out / f"{name}.hdr").write_bytes(sea_below(raw, globals()[tone] if tone else None, name in ("sky", "dusk")))


def download(cache, out):
    mine_ground(cache, out)
    materials(cache, out)
    log_end(out)
    needles(out)
    with ThreadPoolExecutor(8) as pool:
        jobs = [pool.submit(surface, cache, out, n, *v) for n, v in SURFACES.items()] + [pool.submit(ground, cache, out, n, *v) for n, v in GROUND.items()]
        skies = [pool.submit(sky, cache, out, n) for n in SKIES]
        scans = {a: pool.submit(scan, cache, a) for a in SCANS}
        for j in jobs + skies: j.result()
        return {a: j.result() for a, j in scans.items()}


def sawn(out, side=1024):
    """Quarried limestone: a cream and gold face in thin beds, the slanting marks of the pick, pits and the brown runs of the rain."""
    r = np.random.default_rng(37)
    v, u = np.mgrid[0:side, 0:side] / side
    beds, broad, fine, grain = waves(r, 2, 16), waves(r, 3, 4), waves(r, 60, 60), waves(r, 200, 200)
    marks = np.clip(np.sin(2 * math.pi * (26 * u + 38 * v) + 3.0 * (waves(r, 6, 6) - 0.5)), 0, 1) ** 3 * np.clip((waves(r, 5, 7) - 0.4) / 0.3, 0, 1)
    pits = np.clip((waves(r, 70, 55) - 0.78) / 0.1, 0, 1)
    runs = np.clip((waves(r, 26, 2) - 0.6) / 0.3, 0, 1) * np.clip((waves(r, 3, 3) - 0.35) / 0.4, 0, 1)
    crack = np.clip(1 - np.abs(waves(r, 3, 9) - 0.5) / 0.007, 0, 1) * np.clip((waves(r, 5, 5) - 0.5) / 0.2, 0, 1)
    tone = 0.80 + 0.22 * (beds - 0.5) + 0.12 * (broad - 0.5) + 0.16 * (fine - 0.5) + 0.12 * (grain - 0.5) + 0.05 * marks
    pale, gold, brown = np.array([0.92, 0.83, 0.67]), np.array([0.87, 0.72, 0.50]), np.array([0.58, 0.45, 0.32])
    rgb = pale + (gold - pale) * np.clip(1.5 * (0.6 * beds + 0.4 * broad) - 0.35, 0, 1)[..., None]
    rgb = rgb * tone[..., None]
    rgb += (brown - rgb) * (0.42 * runs + 0.28 * pits + 0.6 * crack)[..., None].clip(0, 0.8)
    Image.fromarray((np.clip(rgb, 0, 1) * 255).astype(np.uint8)).save(out / "sawn_albedo.jpg", quality=93)
    Image.fromarray(bumps(0.5 * beds + 0.5 * fine + 0.25 * grain + 0.35 * marks - 0.9 * pits - 1.0 * crack, 2.0)).save(out / "sawn_normal.jpg", quality=95)
    Image.fromarray((np.dstack([1 - 0.5 * np.maximum(pits, crack), np.full_like(tone, 0.94), np.zeros_like(tone)]) * 255).astype(np.uint8)).save(out / "sawn_arm.jpg", quality=92)


def shards(rng, count, side, stretch=1.0):
    """Broken planes that repeat both ways: for each texel the lean of the plane it is on (-1..1) and how far it is from the next (in widths)."""
    p = rng.random((count, 2))
    p = np.concatenate([p + (i, j) for i in (-1, 0, 1) for j in (-1, 0, 1)])
    p = p[((p > -0.35) & (p < 1.35)).all(1)]
    lean, tone = rng.normal(0, 1, (count * 9, 2)), rng.uniform(-1, 1, count * 9)
    v, u = np.mgrid[0:side, 0:side] / side
    near, second, value = np.full((side, side), 9.0), np.full((side, side), 9.0), np.zeros((side, side))
    for k, (x, y) in enumerate(p):
        # (the copies over the edges lean as the plane they copy: by its place in the tile)
        n = int(((x % 1) * 7919 + (y % 1) * 104729) * 1000) % len(lean)
        d = np.hypot((u - x) * stretch, v - y)
        closer = d < near
        second = np.where(closer, near, np.minimum(second, d))
        value = np.where(closer, tone[n] * 0.6 + ((u - x) * lean[n][0] + (v - y) * lean[n][1]) * math.sqrt(count) * 0.8, value)
        near = np.where(closer, d, near)
    return np.clip(value, -1.5, 1.5), (second - near) * math.sqrt(count)


def gem(out, name, dark, mid, pale, seed, rough=0.3, metal=0.0, side=512):
    """A mineral broken in glassy planes, of a colour from its depth to its edges: planes inside planes, bright where they meet."""
    r = np.random.default_rng(seed)
    big, edge = shards(r, 14, side)
    small, thin = shards(r, 70, side)
    cloud, grain = waves(r, 4, 5, side) - 0.5, waves(r, 90, 80, side) - 0.5
    t = 0.42 + 0.22 * big + 0.13 * small + 0.55 * cloud + 0.16 * grain
    line = np.clip(1 - edge / 0.07, 0, 1) * np.clip(0.5 + 2.4 * cloud, 0, 1) + 0.5 * np.clip(1 - thin / 0.08, 0, 1) * np.clip(0.3 + 2.4 * grain, 0, 1)
    t = np.clip(t, 0, 1)[..., None]
    dark, mid, pale = (np.array(c, np.float64) for c in (dark, mid, pale))
    rgb = dark + (mid - dark) * np.clip(t / 0.55, 0, 1) + (pale - mid) * np.clip((t - 0.55) / 0.45, 0, 1) ** 1.4
    rgb += (pale - rgb) * (0.65 * np.clip(line, 0, 1))[..., None]
    Image.fromarray(np.clip(rgb, 0, 255).astype(np.uint8)).save(out / f"{name}_albedo.jpg", quality=93)
    Image.fromarray(bumps(0.5 + 0.25 * big + 0.12 * small + 0.1 * grain, 5.0)).save(out / f"{name}_normal.jpg", quality=95)
    arm = np.dstack([0.75 + 0.25 * np.clip(edge / 0.2, 0, 1), np.clip(rough + 0.35 * cloud + 0.2 * grain + 0.25 * np.clip(line, 0, 1), 0.08, 1), np.full((side, side), metal)])
    Image.fromarray((np.clip(arm, 0, 1) * 255).astype(np.uint8)).save(out / f"{name}_arm.jpg", quality=92)


def patina(out, side=1024, seed=19):
    """Copper in its rock: brown stone under a crust of blue-green, rust in the cracks and where the crust has gone."""
    r = np.random.default_rng(seed)
    grey = np.asarray(Image.open(out / "rockface_albedo.jpg").convert("L").resize((side, side), Image.LANCZOS)).astype(np.float32)
    grey = np.clip(grey / grey.mean(), 0.4, 1.7)[..., None]
    broad, mid, fine = waves(r, 4, 4, side) - 0.5, waves(r, 16, 15, side) - 0.5, waves(r, 70, 75, side) - 0.5
    crust = np.clip((1.0 * broad + 0.8 * mid + 0.45 * fine + 0.55 * (grey[..., 0] - 1) + 0.27) / 0.16, 0, 1)[..., None]
    thick = np.clip(0.5 + 1.6 * mid + 1.0 * fine, 0, 1)[..., None]
    teal = np.array([40, 84, 84.0]) + (np.array([112, 166, 156.0]) - np.array([40, 84, 84.0])) * thick
    rust = np.array([88, 44, 26.0]) + (np.array([158, 84, 46.0]) - np.array([88, 44, 26.0])) * np.clip(0.5 + 1.8 * broad + 1.2 * fine, 0, 1)[..., None]
    rgb = (rust + (teal - rust) * crust) * grey ** 0.9
    Image.fromarray(np.clip(rgb, 0, 255).astype(np.uint8)).save(out / "patina_albedo.jpg", quality=93)
    for kind in ("normal", "arm"): Image.open(out / f"rockface_{kind}.jpg").resize((side, side), Image.LANCZOS).save(out / f"patina_{kind}.jpg", quality=93)


def quartz(out, seed=43, columns=18, wide=112, tall=1024):
    """The faces of the quartz: three crystals of six faces side by side, from the root (milky, stained) to the point (clear, cold). The prism
    ends at 0.75 of the height and the faces of its point draw in over it; the edges catch the light, planes of old breaks cross the inside."""
    r = np.random.default_rng(seed)
    side = max(columns * wide, tall)
    big, edge = shards(r, 26, 1024, 1.6)
    pick = lambda a: np.asarray(Image.fromarray(a.astype(np.float32)).resize((columns * wide, tall), Image.BILINEAR))
    cloud, wisps = waves(r, 5, 14, 1024) - 0.5, waves(r, 40, 30, 1024) - 0.5
    big, edge, cloud, wisps = (pick(a) for a in (big, edge, cloud, wisps))
    y = 1 - (np.arange(tall)[:, None] + 0.5) / tall                       # 1 at the point
    x = ((np.arange(columns * wide)[None, :] + 0.5) / wide) % 1.0
    face = np.repeat(r.uniform(-1, 1, columns), wide)[None, :]
    root = np.clip(1.05 - 2.3 * y + 1.3 * cloud, 0, 1)
    tone = np.clip(0.50 + 0.17 * face + 0.15 * big + 0.5 * cloud + 0.08 * wisps, 0, 1)
    deep, clear, white = np.array([112, 122, 140.0]), np.array([200, 208, 220.0]), np.array([250, 248, 244.0])
    rgb = deep + (clear - deep) * tone[..., None]
    milk = np.array([206, 184, 154.0]) * (0.86 + 0.22 * (wisps + big))[..., None]
    rgb += (milk - rgb) * (0.85 * root)[..., None]
    breaks = np.clip(1 - edge / 0.05, 0, 1) * np.clip(0.35 + 2.5 * cloud, 0, 1)
    sheet = np.clip((big - 0.45) / 0.5, 0, 1) * np.clip(0.7 + wisps, 0, 1)
    half = np.where(y < 0.75, 0.5, np.maximum(0.5 * (1 - (y - 0.75) / 0.25), 1e-3))
    gap = np.minimum((half - np.abs(x - 0.5)) * wide, np.abs(y - 0.75) * tall * 0.35)
    rim = np.exp(-np.maximum(gap, 0) / 3.0) * 0.9 + np.exp(-np.maximum(gap, 0) / 16.0) * 0.28
    glow = np.clip(rim + 0.6 * breaks + 0.35 * sheet, 0, 1)[..., None]
    rgb += (white - rgb) * glow
    Image.fromarray(np.clip(rgb, 0, 255).astype(np.uint8)).save(out / "quartz_albedo.jpg", quality=95)
    steps = np.asarray(Image.fromarray(np.repeat(waves(r, 90, 1, 1024)[:, :1], columns * wide, 1).astype(np.float32)))   # (the growth lines across the prism)
    Image.fromarray(bumps(0.015 * steps + 0.16 * big + 0.02 * wisps, 1.6)).save(out / "quartz_normal.jpg", quality=95)
    arm = np.dstack([np.ones_like(tone), np.clip(0.20 + 0.45 * root + 0.06 * (wisps + 0.5), 0.08, 1), np.zeros_like(tone)])
    Image.fromarray((np.clip(arm, 0, 1) * 255).astype(np.uint8)).save(out / "quartz_arm.jpg", quality=92)


def minerals(out):
    patina(out)
    quartz(out)
    gem(out, "gem_green", (12, 44, 34), (44, 118, 84), (164, 206, 176), 3)
    gem(out, "gem_red", (38, 12, 11), (112, 36, 28), (206, 128, 104), 8, 0.34, 0.25)
    gem(out, "gem_silver", (98, 103, 112), (182, 188, 197), (244, 247, 251), 12, 0.3, 0.3)
    gem(out, "gem_quartz", (126, 132, 146), (200, 204, 212), (250, 248, 244), 15, 0.22)
