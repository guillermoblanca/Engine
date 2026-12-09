#!/usr/bin/env python3
"""The plan's biomes from above: relief shading with a colour mask per biome, its borders, a label in each biome and a key with its share.

    build/Sim/GBSim --biome-map --out=<dir> [--plan-seed=7] [--plan-km=64] [--mpp=32]
    python tools/biome_map.py <dir> [--out <dir>/biome_map.png] [--mask 0.6] [--sites tools/biome_bench/shots.json]

Reads what GBSim --biome-map writes (biome.pgm, water.pgm, height.pfm, biomes.txt). With --sites, marks the plan sites of the biome bench
(its shots with "world": "plan" of the same seed and size).
"""
import argparse
import json
import os

import numpy as np
from PIL import Image, ImageDraw, ImageFont

# One clear colour each, picked to tell the biomes apart (not their look: that is the catalogue's "color").
MASK = {
    "glacier": (240, 248, 255), "tundra": (150, 160, 220), "taiga": (30, 120, 100), "temperate_forest": (120, 200, 70),
    "steppe": (235, 210, 70), "desert": (245, 140, 50), "savanna": (200, 40, 110), "tropical_forest": (10, 90, 30),
    "wetland": (60, 200, 190), "mangrove": (120, 60, 170), "alpine": (150, 105, 90),
}
WATER = {1: (40, 80, 150), 2: (60, 120, 200), 3: (70, 140, 220)}   # ocean, lake, river (WorldWater)
NAMES_WATER = {1: "Mar", 2: "Lago", 3: "Río"}


def read_pnm(path):
    with open(path, "rb") as f:
        data = f.read()
    parts, pos = [], 0
    while len(parts) < 4:   # magic, width, height, max / scale
        while data[pos:pos + 1].isspace():
            pos += 1
        end = pos
        while not data[end:end + 1].isspace():
            end += 1
        parts.append(data[pos:end].decode())
        pos = end
    pos += 1
    w, h = int(parts[1]), int(parts[2])
    if parts[0] == "P5":
        return np.frombuffer(data, np.uint8, w * h, pos).reshape(h, w)
    return np.frombuffer(data, "<f4", w * h, pos).reshape(h, w)


def font(size, bold=False):
    name = "DejaVuSans-Bold.ttf" if bold else "DejaVuSans.ttf"
    for root in ("/usr/share/fonts/truetype/dejavu", "C:/Windows/Fonts"):
        p = os.path.join(root, name)
        if os.path.exists(p):
            return ImageFont.truetype(p, size)
    return ImageFont.load_default()


def chamfer(mask):
    """Distance in pixels to the nearest pixel outside `mask` (two-pass 3-4 chamfer, /3)."""
    h, w = mask.shape
    d = np.where(mask, 1e9, 0.0)
    d = np.pad(d, 1)
    for j in range(1, h + 1):
        row, up = d[j], d[j - 1]
        np.minimum(row[1:-1], np.minimum(up[1:-1] + 3, np.minimum(up[:-2] + 4, up[2:] + 4)), out=row[1:-1])
        for i in range(1, w + 1):
            if row[i - 1] + 3 < row[i]:
                row[i] = row[i - 1] + 3
    for j in range(h, 0, -1):
        row, dn = d[j], d[j + 1]
        np.minimum(row[1:-1], np.minimum(dn[1:-1] + 3, np.minimum(dn[:-2] + 4, dn[2:] + 4)), out=row[1:-1])
        for i in range(w, 0, -1):
            if row[i + 1] + 3 < row[i]:
                row[i] = row[i + 1] + 3
    return d[1:-1, 1:-1] / 3.0


def box(a, r):
    """Sum over a (2r+1)^2 window, by cumulative sums (edges clamped)."""
    p = np.pad(a, r + 1, mode="edge").astype(np.float32)
    c = p.cumsum(0).cumsum(1)
    return c[2 * r + 1:, 2 * r + 1:] - c[:-2 * r - 1, 2 * r + 1:] - c[2 * r + 1:, :-2 * r - 1] + c[:-2 * r - 1, :-2 * r - 1]


def dominant(biome, land, count, r):
    """The commonest biome round each pixel (the samples mix biomes by patches near a border)."""
    if r <= 0:
        return biome
    best = np.full(biome.shape, -1.0, np.float32)
    out = biome.copy()
    for b in range(count):
        s = box((biome == b) & land, r)[: biome.shape[0], : biome.shape[1]]
        take = s > best
        best[take] = s[take]
        out[take & land] = b
    return out


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("dir")
    ap.add_argument("--out")
    ap.add_argument("--mask", type=float, default=0.6, help="how much of the mask colour over the relief (0..1)")
    ap.add_argument("--smooth", type=int, default=6, help="pixels round each one that pick its dominant biome (0 = the raw samples)")
    ap.add_argument("--sites", help="shots.json of the biome bench: marks its plan sites")
    a = ap.parse_args()

    biome = read_pnm(os.path.join(a.dir, "biome.pgm"))
    water = read_pnm(os.path.join(a.dir, "water.pgm"))
    height = read_pnm(os.path.join(a.dir, "height.pfm")).astype(np.float32)
    ids, names, meta = [], [], {}
    with open(os.path.join(a.dir, "biomes.txt"), encoding="utf-8") as f:
        for line in f:
            if line.startswith("#"):
                w = line[1:].replace(",", "").split()
                meta = {"seed": int(w[1]), "km": float(w[2]), "mpp": float(w[4]), "min": (float(w[-2]), float(w[-1]))}
                continue
            _, bid, name = line.rstrip("\n").split(" ", 2)
            ids.append(bid)
            names.append(name)
    n = biome.shape[0]
    mpp = meta["mpp"]

    # Relief: light from the north-west, exaggerated so the 32 m pixels show the hills.
    gz, gx = np.gradient(height, mpp)
    nx, nz, ny = -gx * 3.0, -gz * 3.0, np.ones_like(height)
    length = np.sqrt(nx * nx + ny * ny + nz * nz)
    light = np.array([-0.6, 0.7, -0.4])
    light /= np.linalg.norm(light)
    shade = np.clip((nx * light[0] + ny * light[1] + nz * light[2]) / length, 0, 1)
    shade = 0.45 + 0.75 * shade

    land = water == 0
    raw = biome
    biome = dominant(biome, land, len(ids), a.smooth)
    rgb = np.zeros((n, n, 3), np.float32)
    for b, bid in enumerate(ids):
        rgb[biome == b] = MASK.get(bid, (255, 0, 255))
    rgb *= np.where((raw != biome) & land, 0.88, 1.0)[..., None]   # the mixed samples of each border, faintly
    base = 150 + 0.02 * np.clip(height, 0, 3000)[..., None]   # grey relief under the mask
    rgb = (a.mask * rgb + (1 - a.mask) * base) * shade[..., None]
    for k, c in WATER.items():
        sel = water == k
        depth = np.clip(-height[sel] / 60.0, 0, 1)[..., None] if k == 1 else 0.0
        rgb[sel] = np.array(c, np.float32) * (1 - 0.35 * depth)
    # Borders between biomes (on land) in dark.
    edge = np.zeros_like(land)
    edge[:, 1:] |= (biome[:, 1:] != biome[:, :-1]) & land[:, 1:] & land[:, :-1]
    edge[1:, :] |= (biome[1:, :] != biome[:-1, :]) & land[1:, :] & land[:-1, :]
    rgb[edge] *= 0.35
    img = Image.fromarray(np.clip(rgb, 0, 255).astype(np.uint8))   # row 0 = north (min z) on top
    draw = ImageDraw.Draw(img)

    # A label in the roomiest place of each biome (distance transform on a coarser grid).
    step = max(1, n // 250)
    small = biome[::step, ::step]
    landsmall = land[::step, ::step]
    lab = font(max(14, n // 70), True)
    share = {}
    total = float(land.sum())
    for b, bid in enumerate(ids):
        share[b] = float((raw[land] == b).sum()) / total if total else 0.0
        if share[b] < 0.0005:
            continue
        d = chamfer((small == b) & landsmall)
        if d.max() < 1:   # all mixed away by the smoothing: where its own samples are
            d = chamfer((raw[::step, ::step] == b) & landsmall)
        j, i = np.unravel_index(np.argmax(d), d.shape)
        if d[j, i] < 1:
            continue
        x, y = i * step + step // 2, j * step + step // 2
        text = names[b]
        tb = draw.textbbox((0, 0), text, font=lab)
        tw, th = tb[2] - tb[0], tb[3] - tb[1]
        if d[j, i] < 4:   # a small biome: a ring round it and the name beside
            draw.ellipse((x - 14, y - 14, x + 14, y + 14), outline=(255, 255, 255), width=3)
            x += tw / 2 + 20
        x = min(max(x, tw / 2 + 6), n - tw / 2 - 6)
        y = min(max(y, th / 2 + 6), n - th / 2 - 6)
        draw.text((x - tw / 2, y - th / 2), text, font=lab, fill=(255, 255, 255), stroke_width=3, stroke_fill=(20, 20, 20))

    # The bench's plan sites.
    if a.sites:
        with open(a.sites, encoding="utf-8") as f:
            shots = json.load(f)
        small_font = font(max(11, n // 110))
        for s in shots.get("shots", shots) if isinstance(shots, dict) else shots:
            if not isinstance(s, dict) or s.get("world") != "plan":
                continue
            x, z, seed, km, size = s["plan"]
            if seed != meta["seed"] or abs(km - meta["km"]) > 0.5:
                continue
            px, py = (x - meta["min"][0]) / mpp, (z - meta["min"][1]) / mpp
            r = size / 2 / mpp
            draw.rectangle((px - r, py - r, px + r, py + r), outline=(255, 255, 255), width=2)
            draw.text((px - r, py + r + 3), s["name"], font=small_font, fill=(255, 255, 255), stroke_width=2, stroke_fill=(0, 0, 0))

    # Key on the right: colour, name, share of the land; those the world lacks, greyed.
    pad = n // 50
    kw = max(420, n // 4)
    sheet = Image.new("RGB", (n + kw, n), (30, 30, 34))
    sheet.paste(img, (0, 0))
    dk = ImageDraw.Draw(sheet)
    title, body = font(max(18, n // 55), True), font(max(14, n // 80))
    y = pad
    dk.text((n + pad, y), "Biomas del plan", font=title, fill=(240, 240, 240))
    y += int(title.size * 1.4)
    dk.text((n + pad, y), f"semilla {meta['seed']}, {meta['km']:.0f} km, {mpp:.0f} m/píxel", font=body, fill=(180, 180, 180))
    y += int(body.size * 2.2)
    sw = body.size * 2
    order = sorted(range(len(ids)), key=lambda b: -share[b])
    for b in order:
        present = share[b] >= 0.0005
        c = MASK.get(ids[b], (255, 0, 255))
        dk.rectangle((n + pad, y, n + pad + sw, y + body.size + 4), fill=c if present else (60, 60, 64), outline=(200, 200, 200) if present else (90, 90, 90))
        label = f"{names[b]}  {100 * share[b]:.1f} %" if present else f"{names[b]}  (no aparece)"
        dk.text((n + pad + sw + 12, y), label, font=body, fill=(235, 235, 235) if present else (120, 120, 120))
        y += int(body.size * 1.9)
    y += body.size
    for k, c in WATER.items():
        dk.rectangle((n + pad, y, n + pad + sw, y + body.size + 4), fill=c, outline=(200, 200, 200))
        dk.text((n + pad + sw + 12, y), NAMES_WATER[k], font=body, fill=(235, 235, 235))
        y += int(body.size * 1.9)
    y += body.size
    dk.text((n + pad, y), "% sobre la tierra firme.\nx crece a la derecha, z hacia abajo.", font=body, fill=(160, 160, 160))
    # Scale bar: 10 km.
    bar = 10000 / mpp
    dk.rectangle((pad, n - pad - 8, pad + bar, n - pad), fill=(255, 255, 255), outline=(0, 0, 0))
    dk.text((pad, n - pad - 12 - body.size), "10 km", font=body, fill=(255, 255, 255), stroke_width=2, stroke_fill=(0, 0, 0))

    out = a.out or os.path.join(a.dir, "biome_map.png")
    sheet.save(out)
    print(out)
    for b in order:
        print(f"  {ids[b]:18s} {100 * share[b]:5.1f} %")


if __name__ == "__main__":
    main()
