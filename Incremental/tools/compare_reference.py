# La isla que se hace sola: side-by-side comparison of a capture with the reference image (plan-isla-referencia-2026-12-19, phase 1).
# The reference on the left, the capture on the right, both scaled to the same height; with --blend a third panel lays the capture over the
# reference at half opacity (both stretched to the reference's size) so the silhouettes and the zones can be matched.
#     python -I compare_reference.py <capture.png> <out.png> [--ref <reference.jpeg>] [--height 720] [--blend] [--title "text"]
import argparse
import os
from PIL import Image, ImageDraw

DEFAULT_REF = "D:/__game_engine__/documentation/01_diseno/incremental_isla/v2/referencia_isla_2026-12-19.jpeg"


def scaled(img, height):
    w = round(img.width * height / img.height)
    return img.resize((w, height), Image.LANCZOS)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("capture")
    ap.add_argument("out")
    ap.add_argument("--ref", default=DEFAULT_REF)
    ap.add_argument("--height", type=int, default=720)
    ap.add_argument("--blend", action="store_true")
    ap.add_argument("--title", default="")
    a = ap.parse_args()

    ref = Image.open(a.ref).convert("RGB")
    cap = Image.open(a.capture).convert("RGB")
    panels = [scaled(ref, a.height), scaled(cap, a.height)]
    if a.blend:
        over = Image.blend(ref, cap.resize(ref.size, Image.LANCZOS), 0.5)
        panels.append(scaled(over, a.height))
    gap, band = 8, 28 if a.title else 0
    width = sum(p.width for p in panels) + gap * (len(panels) - 1)
    out = Image.new("RGB", (width, a.height + band), (24, 24, 24))
    x = 0
    for p in panels:
        out.paste(p, (x, band))
        x += p.width + gap
    if a.title:
        ImageDraw.Draw(out).text((10, 7), a.title, fill=(235, 235, 235))
    os.makedirs(os.path.dirname(os.path.abspath(a.out)), exist_ok=True)
    out.save(a.out)
    print(f"{a.out}: {out.width}x{out.height} ({len(panels)} panels)")


if __name__ == "__main__":
    main()
