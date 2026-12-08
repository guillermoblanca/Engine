#!/usr/bin/env python3
"""Biome bench: the same views of each biome, every time, beside its reference painting, with numbers to compare them.

Each shot in tools/biome_bench/shots.json is a world (type and seed), an hour, a camera and optionally a sky (clouds, haze, fog density, fog height falloff); the editor renders them without a window
(one run per world), and each render is measured against its reference (tests/biome_refs/<ref>.jpg) in CIELAB:

  - lightness: mean and spread (contrast) of L*;
  - colour: mean chroma (saturation) and the mean a*/b* (the hue cast);
  - palette: the overlap of the two images' Lab histograms (1 = the same colours in the same amounts);
  - layout: the same statistics on the top, middle and bottom thirds (sky, distance, foreground).

The score is 0..100, higher is closer to the reference. Outputs, in --out: <shot>.png (the render), bench.jpg (render | reference, with
the numbers), bench.md (a table) and bench.json (every number, for comparing two passes: --compare old/bench.json).

  python tools/biome_bench.py --editor build/Editor/Release/Editor.exe --out ../documentation/img/biomas/bench
  python tools/biome_bench.py --only desert,taiga --out out/bench          (some shots)
  python tools/biome_bench.py --measure-only --out out/bench               (measure the renders already there)

On Linux without a display, the editor runs under xvfb-run (it is used when found and DISPLAY is not set).
"""
import argparse
import json
import os
import shutil
import subprocess
import sys

import numpy as np
from PIL import Image, ImageDraw, ImageFont

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SHOTS = os.path.join(ROOT, "tools", "biome_bench", "shots.json")
REFS = os.path.join(ROOT, "tests", "biome_refs")
SKY = {"clouds": 0.3, "haze": 0.0, "fog": 0.0011, "falloff": 0.006}   # the editor's clear day (EditorApp: TimeOfDay, the scene's haze); a shot's "sky" overrides
SIZE = (448, 336)   # the size both images are measured at (the references' aspect, about 4:3)


# ---------------------------------------------------------------- colour
def srgb_to_lab(img):
    a = np.asarray(img.convert("RGB"), dtype=np.float64) / 255.0
    lin = np.where(a <= 0.04045, a / 12.92, ((a + 0.055) / 1.055) ** 2.4)
    m = np.array([[0.4124, 0.3576, 0.1805], [0.2126, 0.7152, 0.0722], [0.0193, 0.1192, 0.9505]])
    xyz = lin @ m.T / np.array([0.95047, 1.0, 1.08883])
    f = np.where(xyz > 216 / 24389, np.cbrt(xyz), (24389 / 27 * xyz + 16) / 116)
    L = 116 * f[..., 1] - 16
    A = 500 * (f[..., 0] - f[..., 1])
    B = 200 * (f[..., 1] - f[..., 2])
    return np.stack([L, A, B], axis=-1)


def fit(img):
    """Centre-crop to SIZE's aspect, then resize."""
    w, h = img.size
    target = SIZE[0] / SIZE[1]
    if w / h > target:
        nw = int(h * target)
        img = img.crop(((w - nw) // 2, 0, (w - nw) // 2 + nw, h))
    else:
        nh = int(w / target)
        img = img.crop((0, (h - nh) // 2, w, (h - nh) // 2 + nh))
    return img.resize(SIZE, Image.LANCZOS)


def stats(lab):
    L, A, B = lab[..., 0], lab[..., 1], lab[..., 2]
    C = np.hypot(A, B)
    return {"L": float(L.mean()), "Lstd": float(L.std()), "C": float(C.mean()), "a": float(A.mean()), "b": float(B.mean())}


def histogram(lab):
    h, _ = np.histogramdd(lab.reshape(-1, 3), bins=(10, 12, 12), range=((0, 100), (-60, 60), (-60, 60)))
    return h / h.sum()


def measure(render, ref):
    lr, lf = srgb_to_lab(fit(render)), srgb_to_lab(fit(ref))
    out = {"render": stats(lr), "ref": stats(lf), "bands": []}
    out["palette"] = float(np.minimum(histogram(lr), histogram(lf)).sum())
    third = SIZE[1] // 3
    for k in range(3):
        sr, sf = stats(lr[k * third:(k + 1) * third]), stats(lf[k * third:(k + 1) * third])
        out["bands"].append({"render": sr, "ref": sf})
    # the score: palette overlap, and the differences of lightness, contrast, chroma and cast, overall and by third (each mapped to 0..1)
    def closeness(r, f):
        return np.mean([
            max(0.0, 1 - abs(r["L"] - f["L"]) / 30),
            max(0.0, 1 - abs(r["Lstd"] - f["Lstd"]) / 15),
            max(0.0, 1 - abs(r["C"] - f["C"]) / 20),
            max(0.0, 1 - np.hypot(r["a"] - f["a"], r["b"] - f["b"]) / 25),
        ])
    parts = [out["palette"] * 1.5, closeness(out["render"], out["ref"])] + [closeness(b["render"], b["ref"]) * 0.5 for b in out["bands"]]
    out["score"] = float(100 * sum(parts) / (1.5 + 1 + 1.5))
    return out


# ---------------------------------------------------------------- rendering
def render(editor, shots, out, quality):
    worlds = {}
    for s in shots:
        worlds.setdefault((s["world"], s["seed"]), []).append(s)
    for (world, seed), group in worlds.items():
        cmds = [f"generate {world} {seed}", "wait 40"]
        for s in group:
            c = s["camera"]
            sky = {**SKY, **s.get("sky", {})}   # every shot sets the whole sky, so one shot's mist does not carry into the next
            cmds += [f"set tod.clouds {sky['clouds']}", f"set tod.haze {sky['haze']}", f"set fog.density {sky['fog']}", f"set fog.heightFalloff {sky['falloff']}",
                     f"time {s.get('hour', 11)}", f"camera {c[0]} {c[1]} {c[2]} {c[3]} {c[4]} {c[5]}", f"wait {s.get('wait', 5)}",
                     f"screenshot {os.path.join(out, s['name'] + '.png')}"]
        cmds.append("quit")
        args = [editor, "--hidden", f"--quality={quality}", "--exec=" + "; ".join(cmds)]
        if sys.platform.startswith("linux") and not os.environ.get("DISPLAY") and shutil.which("xvfb-run"):
            args = ["xvfb-run", "-a", "-s", "-screen 0 1600x900x24"] + args
        print(f"rendering {world} {seed}: {', '.join(s['name'] for s in group)}", flush=True)
        with open(os.path.join(out, f"log_{world}_{seed}.txt"), "w") as log:
            subprocess.run(args, cwd=ROOT, stdout=log, stderr=subprocess.STDOUT, timeout=900)


# ---------------------------------------------------------------- report
def report(shots, out, previous):
    try:
        font = ImageFont.truetype("DejaVuSans-Bold.ttf", 15)
        small = ImageFont.truetype("DejaVuSans.ttf", 13)
    except OSError:
        font = small = ImageFont.load_default()
    rows, results = [], {}
    for s in shots:
        path = os.path.join(out, s["name"] + ".png")
        ref_path = os.path.join(REFS, s["ref"] + ".jpg")
        if not os.path.exists(path):
            print(f"  {s['name']}: no render", file=sys.stderr)
            continue
        m = measure(Image.open(path), Image.open(ref_path))
        results[s["name"]] = m
        rows.append((s, m, path, ref_path))
    W, H, pad = SIZE[0], SIZE[1], 30
    sheet = Image.new("RGB", (W * 2 + 230, (H + pad) * len(rows)), (24, 24, 24))
    d = ImageDraw.Draw(sheet)
    lines = ["| toma | referencia | puntos | paleta | L (render/ref) | contraste | croma | antes |", "|---|---|---|---|---|---|---|---|"]
    for k, (s, m, path, ref_path) in enumerate(rows):
        y = k * (H + pad)
        sheet.paste(fit(Image.open(path).convert("RGB")), (0, y + pad))
        sheet.paste(fit(Image.open(ref_path).convert("RGB")), (W, y + pad))
        before = previous.get(s["name"], {}).get("score")
        delta = f" ({m['score'] - before:+.1f})" if before is not None else ""
        d.text((6, y + 6), f"{s['name']}  —  {s.get('note', '')}", fill=(240, 228, 200), font=font)
        r, f = m["render"], m["ref"]
        info = [f"puntos {m['score']:.1f}{delta}", f"paleta {m['palette']:.2f}", f"L {r['L']:.0f} / {f['L']:.0f}", f"contraste {r['Lstd']:.0f} / {f['Lstd']:.0f}",
                f"croma {r['C']:.0f} / {f['C']:.0f}", f"tono a {r['a']:+.0f}/{f['a']:+.0f}", f"tono b {r['b']:+.0f}/{f['b']:+.0f}"]
        for j, t in enumerate(info):
            d.text((W * 2 + 10, y + pad + 8 + j * 22), t, fill=(230, 230, 230), font=small)
        lines.append(f"| {s['name']} | {s['ref']} | {m['score']:.1f} | {m['palette']:.2f} | {r['L']:.0f} / {f['L']:.0f} | {r['Lstd']:.0f} / {f['Lstd']:.0f} | "
                     f"{r['C']:.0f} / {f['C']:.0f} | {'' if before is None else f'{before:.1f}'} |")
    if rows:
        mean = sum(m["score"] for _, m, _, _ in rows) / len(rows)
        lines.append(f"\nMedia: {mean:.1f}")
        print(f"mean score {mean:.1f} over {len(rows)} shots")
    sheet.save(os.path.join(out, "bench.jpg"), quality=86)
    with open(os.path.join(out, "bench.md"), "w", encoding="utf-8") as f:
        f.write("\n".join(lines) + "\n")
    with open(os.path.join(out, "bench.json"), "w", encoding="utf-8") as f:
        json.dump(results, f, indent=1)
    for line in lines[2:]:
        print(line)


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("--editor", default=None, help="the editor binary (default: build/Editor/Release/Editor.exe or build/Editor/Editor)")
    p.add_argument("--out", required=True)
    p.add_argument("--only", default="", help="comma-separated shot names")
    p.add_argument("--quality", default="medium")
    p.add_argument("--measure-only", action="store_true")
    p.add_argument("--compare", default="", help="a bench.json of an earlier pass: its scores are shown beside the new ones")
    a = p.parse_args()
    with open(SHOTS, encoding="utf-8") as f:
        shots = json.load(f)["shots"]
    if a.only:
        wanted = set(a.only.split(","))
        shots = [s for s in shots if s["name"] in wanted]
    os.makedirs(a.out, exist_ok=True)
    previous = {}
    if a.compare and os.path.exists(a.compare):
        with open(a.compare, encoding="utf-8") as f:
            previous = json.load(f)
    if not a.measure_only:
        editor = a.editor
        if not editor:
            for c in ("build/Editor/Release/Editor.exe", "build/Editor/Editor"):
                if os.path.exists(os.path.join(ROOT, c)):
                    editor = os.path.join(ROOT, c)
                    break
        if not editor:
            sys.exit("no editor found: pass --editor")
        render(os.path.abspath(editor), shots, os.path.abspath(a.out), a.quality)
    report(shots, os.path.abspath(a.out), previous)


if __name__ == "__main__":
    main()
