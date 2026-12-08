"""Turns the maps of GBSim --world-lab (map_start.ppm, map_end.ppm) into PNG, side by side in one image.

    python tools/world_lab_png.py <out dir of the lab> [--size 800]

Writes <dir>/maps.png (the start on the left, the end on the right). Needs Pillow.
"""
import argparse
import os

from PIL import Image


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("dir")
    ap.add_argument("--size", type=int, default=800)
    a = ap.parse_args()
    maps = [os.path.join(a.dir, n) for n in ("map_start.ppm", "map_end.ppm") if os.path.exists(os.path.join(a.dir, n))]
    if not maps:
        raise SystemExit("no map_*.ppm in " + a.dir)
    images = [Image.open(p).convert("RGB").resize((a.size, a.size), Image.LANCZOS) for p in maps]
    out = Image.new("RGB", (a.size * len(images), a.size))
    for k, im in enumerate(images):
        out.paste(im, (k * a.size, 0))
    path = os.path.join(a.dir, "maps.png")
    out.save(path)
    print(path)


if __name__ == "__main__":
    main()
