"""Turns the maps of GBSim --world-lab (map_start.ppm, map_end.ppm) and GBSim --nomads (map_all.ppm, map_player.ppm, days/*.ppm) into PNG.

    python tools/world_lab_png.py <out dir> [--size 800]

Writes <dir>/maps.png (the maps found, side by side) and, if <dir>/days holds the maps of --maps-every, <dir>/days.gif (one frame each).
Needs Pillow.
"""
import argparse
import glob
import os

from PIL import Image


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("dir")
    ap.add_argument("--size", type=int, default=800)
    a = ap.parse_args()
    names = ("map_start.ppm", "map_end.ppm", "map_all.ppm", "map_player.ppm")
    maps = [os.path.join(a.dir, n) for n in names if os.path.exists(os.path.join(a.dir, n))]
    days = sorted(glob.glob(os.path.join(a.dir, "days", "*.ppm")))
    if not maps and not days:
        raise SystemExit("no map_*.ppm in " + a.dir)
    if maps:
        images = [Image.open(p).convert("RGB").resize((a.size, a.size), Image.LANCZOS) for p in maps]
        out = Image.new("RGB", (a.size * len(images), a.size))
        for k, im in enumerate(images):
            out.paste(im, (k * a.size, 0))
        path = os.path.join(a.dir, "maps.png")
        out.save(path)
        print(path)
    if days:
        frames = [Image.open(p).convert("RGB").resize((a.size, a.size), Image.LANCZOS) for p in days]
        path = os.path.join(a.dir, "days.gif")
        frames[0].save(path, save_all=True, append_images=frames[1:], duration=120, loop=0)
        print(path)


if __name__ == "__main__":
    main()
