"""The height of every surface of the pack, as a grey picture beside its other maps: <name>_height.jpg, that the engine puts with the occlusion, the
roughness and the metal in one texture (GB/Renderer/SurfaceMaps.h) and looks into (parallax occlusion).

    python Incremental/tools/realistic/relief.py [--tex assets/realistic/tex] [name...]

The height comes from the normal map itself: its slopes are added up round the tile (which repeats both ways), so the two always agree and the height
comes out in shares of the tile's side, whatever photo it is of. 1 is the surface of the mesh; 0 lies DEPTH of a tile under it (SurfaceMaps::kDepth)."""
import argparse
from pathlib import Path
import numpy as np
from PIL import Image

DEPTH = 0.06
LEAST = 0.002   # (under this the normal map says it all)
# what is looked into (the scans have the shape in their mesh; the gems and the brass are smooth)
SURFACES = ["wood", "bark", "stone", "plaster", "tiles", "clay", "earth", "paint", "cliff", "rockface", "plates", "sawn", "moss", "mineground", "ore", "iron", "linen", "leather"]
# how much of the relief is kept: a photo's slopes over what a flat face with straight edges can show without sliding
SHARE = {"cliff": 0.6, "rockface": 0.6}


def height_of(normal):
    """The height (shares of the side, any level) whose slopes are the ones of an OpenGL normal map that repeats."""
    n = normal.astype(np.float64) / 127.5 - 1
    z = np.maximum(n[..., 2], 0.25)
    du, dv = -n[..., 0] / z, n[..., 1] / z   # (v runs down the picture: green up)
    du, dv = du - du.mean(), dv - dv.mean()
    rows, cols = du.shape
    kv, ku = np.meshgrid(np.fft.fftfreq(rows) * rows, np.fft.fftfreq(cols) * cols, indexing="ij")
    kv, ku = kv * (cols / rows), ku   # (a picture that is not square: the tile's side is its width)
    square = np.maximum(ku * ku + kv * kv, 1e-9)
    f = (-1j * ku * np.fft.fft2(du) - 1j * kv * np.fft.fft2(dv)) / (2 * np.pi * square)
    f *= 1 - np.exp(-(ku * ku + kv * kv) / 5.0)   # (the slow swell a photo's normals drift into is no relief)
    return np.fft.ifft2(f).real


def write(tex, name):
    normal = np.asarray(Image.open(tex / f"{name}_normal.jpg").convert("RGB"))
    h = height_of(normal) * SHARE.get(name, 1.0)
    top = np.percentile(h, 99.0)
    span = top - np.percentile(h, 1.0)
    if span < LEAST:
        print(f"{name}: {100 * span:.2f} % of the tile deep, nothing to look into")
        return (tex / f"{name}_height.jpg").unlink(missing_ok=True)
    grey = np.clip(1 + (h - top) / DEPTH, 0, 1)
    side = Image.open(tex / f"{name}_arm.jpg").size
    Image.fromarray((grey * 255 + 0.5).astype(np.uint8)).resize(side, Image.LANCZOS).save(tex / f"{name}_height.jpg", quality=92)
    print(f"{name}: {100 * span:.2f} % of the tile deep, {100 * (grey <= 0).mean():.1f} % at the bottom", flush=True)


if __name__ == "__main__":
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--tex", type=Path, default=Path(__file__).resolve().parents[3] / "assets" / "realistic" / "tex")
    ap.add_argument("names", nargs="*")
    args = ap.parse_args()
    for name in args.names or SURFACES: write(args.tex, name)
