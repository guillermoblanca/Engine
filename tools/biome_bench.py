#!/usr/bin/env python3
"""Biome bench: the same views of each biome, every time, beside its reference painting, with numbers to compare them.

Each shot in tools/biome_bench/shots.json is a world (type and seed), an hour, a camera and optionally a sky (clouds, haze, fog density, fog height falloff); the editor renders them without a window
(one run per world), and each render is measured against its reference (tests/biome_refs/<ref>.jpg) in CIELAB:

  - lightness: mean and spread (contrast) of L*;
  - colour: mean chroma (saturation) and the mean a*/b* (the hue cast);
  - palette: the overlap of the two images' Lab histograms (1 = the same colours in the same amounts);
  - layout: the same statistics on the top, middle and bottom thirds (sky, distance, foreground);
  - form ("forma", apart from the colour score, strict on purpose): the sky's overlap, the skyline's height and how jagged it is, the
    edges' directions, where the edges are and the layout of lights and darks (32x24), each 0..1, their mean as 0..100.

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


def shot_path(out, name):
    """Where the editor writes a shot: relative to ROOT (the editor's folder) when it can be, since `screenshot` takes one word and an
    absolute path may hold a space (a user folder such as C:/Users/Name Surname)."""
    path = os.path.join(out, name + ".png")
    try:
        rel = os.path.relpath(path, ROOT)
    except ValueError:   # (another drive)
        return path
    return rel.replace(os.sep, "/") if " " not in rel else path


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
    out["form"] = form(lr, lf)
    return out


# ---------------------------------------------------------------- form
def blur(x, r):
    """A box blur of radius r, three times (about a gaussian)."""
    for _ in range(3):
        k = 2 * r + 1
        p = np.pad(x, ((r, r), (0, 0)), mode="edge")
        c = np.cumsum(np.vstack([np.zeros((1, p.shape[1])), p]), axis=0)
        x = (c[k:] - c[:-k]) / k
        p = np.pad(x, ((0, 0), (r, r)), mode="edge")
        c = np.cumsum(np.hstack([np.zeros((p.shape[0], 1)), p]), axis=1)
        x = (c[:, k:] - c[:, :-k]) / k
    return x


def sky_mask(lab):
    """Where the sky is: grown down from the top edge through pixels with little texture whose colour changes only gently from the one
    above (a sky's gradient, haze and soft clouds pass; a ridge, a canopy or a cliff edge stops it). Each channel is blurred on its own."""
    h, w, _ = lab.shape
    sm = np.stack([blur(lab[..., c], 1) for c in range(3)], axis=2)
    gx, gy = gradients(lab)
    tex = blur(np.hypot(gx, gy), 1)
    smooth = tex < 3.5
    top = max(2, h // 25)
    if (smooth[:top] & (sm[:top, :, 0] > 45)).mean() < 0.5:   # no smooth, light band at the top (a close view of the ground): no sky
        return np.zeros((h, w), bool)
    sky = np.median(sm[:top].reshape(-1, 3), axis=0)
    mask = np.zeros((h, w), bool)
    mask[0] = smooth[0]
    for y in range(1, h):                       # flood down a row at a time, with one pixel of sideways slack
        up = mask[y - 1] | np.roll(mask[y - 1], 1) | np.roll(mask[y - 1], -1)
        step = np.linalg.norm(sm[y] - sm[y - 1], axis=1) < 2.5
        like = np.linalg.norm(sm[y] - sky, axis=1) < 28        # but never far from the sky's colour (smooth sea or sand is not sky)
        mask[y] = smooth[y] & step & like & up
    return mask


def skyline(mask):
    """Per column, where the sky ends (0 top .. 1 bottom), from the sky mask."""
    h, w = mask.shape
    out = np.array([np.argmin(mask[:, x]) if not mask[:, x].all() else h for x in range(w)], float) / h
    k = 4                                       # a running median over 9 columns: a cloud's gap or a lone trunk is not the horizon
    p = np.pad(out, k, mode="edge")
    return np.median(np.stack([p[i:i + w] for i in range(2 * k + 1)]), axis=0)


def gradients(lab):
    L = blur(lab[..., 0], 1)
    gx = np.zeros_like(L); gy = np.zeros_like(L)
    gx[:, 1:-1] = L[:, 2:] - L[:, :-2]
    gy[1:-1] = L[2:] - L[:-2]
    return gx, gy


def pool(x, rows, cols):
    hs, ws = x.shape[0] // rows, x.shape[1] // cols
    return x[: hs * rows, : ws * cols].reshape(rows, hs, cols, ws).mean(axis=(1, 3))


def corr(a, b):
    a = (a - a.mean()) / max(a.std(), 1e-6)
    b = (b - b.mean()) / max(b.std(), 1e-6)
    return float(max(0.0, np.mean(a * b)))


def form(lr, lf):
    """How close the shapes are, whatever their colours. Strict on purpose: two different landscapes should score low.
    sky: overlap (IoU) of the sky masks; skyline: the horizon's height column by column (0 at a mean gap of 8% of the image);
    jagged: how broken the horizon is; edges: the edges' directions (beds and horizons against walls and trunks), as a 0.6..1 overlap;
    structure: where the edges are, correlated on a 32x24 grid; layout: lights and darks correlated on 32x24. Each 0..1."""
    out = {}
    mr, mf = sky_mask(lr), sky_mask(lf)
    union = (mr | mf).sum()
    out["sky"] = float((mr & mf).sum() / union) if union > 0.01 * mr.size else 1.0
    sr, sf = skyline(mr), skyline(mf)
    out["skyline"] = float(max(0.0, 1 - np.mean(np.abs(sr - sf)) / 0.08))
    def rough(s):                               # the horizon's roughness, in pixels: its distance from a smoothed copy of itself
        return float(np.mean(np.abs(s - blur(s[None, :], 12)[0])) * SIZE[1])
    jr, jf = rough(sr), rough(sf)
    out["jagged"] = float(max(0.0, 1 - abs(np.log((jr + 0.5) / (jf + 0.5))) / 1.2))
    hists, maps = [], []
    for lab in (lr, lf):
        gx, gy = gradients(lab)
        mag = np.hypot(gx, gy)
        ang = (np.arctan2(gy, gx) % np.pi) / np.pi
        strong = mag > np.percentile(mag, 70)
        hist, _ = np.histogram(ang[strong], bins=12, range=(0, 1), weights=mag[strong])
        hists.append(hist / max(hist.sum(), 1e-9))
        maps.append(pool(mag, 24, 32))
    out["edges"] = float(max(0.0, (np.minimum(hists[0], hists[1]).sum() - 0.6) / 0.4))
    out["structure"] = corr(maps[0], maps[1])
    out["layout"] = corr(pool(lr[..., 0], 24, 32), pool(lf[..., 0], 24, 32))
    keys = ["sky", "skyline", "jagged", "edges", "structure", "layout"]
    out["score"] = float(100 * np.mean([out[k] for k in keys]))
    return out


# ---------------------------------------------------------------- rendering
def render(editor, shots, out, quality):
    worlds = {}
    for s in shots:
        worlds.setdefault((s["world"], s.get("seed", 0), tuple(s.get("plan", []))), []).append(s)
    for (world, seed, plan), group in worlds.items():
        # "plan": [x, z, plan_seed, km(, size)]: a site of a large world's plan on its own ground (the editor's `generate plan`)
        made = f"generate plan {' '.join(str(v) for v in plan)}" if world == "plan" else f"generate {world} {seed}"
        cmds = [made, "wait 40"]
        for s in group:
            c = s["camera"]
            sky = {**SKY, **s.get("sky", {})}   # every shot sets the whole sky, so one shot's mist does not carry into the next
            cmds += [f"set tod.clouds {sky['clouds']}", f"set tod.haze {sky['haze']}", f"set fog.density {sky['fog']}", f"set fog.heightFalloff {sky['falloff']}",
                     f"time {s.get('hour', 11)}", f"camera {c[0]} {c[1]} {c[2]} {c[3]} {c[4]} {c[5]}", f"wait {s.get('wait', 5)}",
                     f"screenshot {shot_path(out, s['name'])}"]
        cmds.append("quit")
        args = [editor, "--hidden", f"--quality={quality}", "--exec=" + "; ".join(cmds)]
        if sys.platform.startswith("linux") and not os.environ.get("DISPLAY") and shutil.which("xvfb-run"):
            args = ["xvfb-run", "-a", "-s", "-screen 0 1600x900x24"] + args
        print(f"rendering {made}: {', '.join(s['name'] for s in group)}", flush=True)
        tag = f"plan_{plan[0]}_{plan[1]}" if world == "plan" else f"{world}_{seed}"
        with open(os.path.join(out, f"log_{tag}.txt"), "w") as log:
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
    lines = ["| toma | referencia | forma | puntos | paleta | L (render/ref) | contraste | croma | antes |", "|---|---|---|---|---|---|---|---|---|"]
    for k, (s, m, path, ref_path) in enumerate(rows):
        y = k * (H + pad)
        sheet.paste(fit(Image.open(path).convert("RGB")), (0, y + pad))
        sheet.paste(fit(Image.open(ref_path).convert("RGB")), (W, y + pad))
        before = previous.get(s["name"], {}).get("score")
        delta = f" ({m['score'] - before:+.1f})" if before is not None else ""
        d.text((6, y + 6), f"{s['name']}  —  {s.get('note', '')}", fill=(240, 228, 200), font=font)
        r, f = m["render"], m["ref"]
        fb = previous.get(s["name"], {}).get("form", {}).get("score")
        fdelta = f" ({m['form']['score'] - fb:+.1f})" if fb is not None else ""
        fm = m["form"]
        info = [f"forma {fm['score']:.1f}{fdelta}", f"  cielo {fm['sky']:.2f} horizonte {fm['skyline']:.2f} dentado {fm['jagged']:.2f}", f"  bordes {fm['edges']:.2f} estructura {fm['structure']:.2f} masas {fm['layout']:.2f}",
                f"puntos {m['score']:.1f}{delta}", f"paleta {m['palette']:.2f}", f"L {r['L']:.0f} / {f['L']:.0f}", f"contraste {r['Lstd']:.0f} / {f['Lstd']:.0f}",
                f"croma {r['C']:.0f} / {f['C']:.0f}", f"tono a {r['a']:+.0f}/{f['a']:+.0f}", f"tono b {r['b']:+.0f}/{f['b']:+.0f}"]
        for j, t in enumerate(info):
            d.text((W * 2 + 10, y + pad + 8 + j * 22), t, fill=(230, 230, 230), font=small)
        lines.append(f"| {s['name']} | {s['ref']} | {m['form']['score']:.1f} | {m['score']:.1f} | {m['palette']:.2f} | {r['L']:.0f} / {f['L']:.0f} | {r['Lstd']:.0f} / {f['Lstd']:.0f} | "
                     f"{r['C']:.0f} / {f['C']:.0f} | {'' if before is None else f'{before:.1f}'} |")
    if rows:
        mean = sum(m["score"] for _, m, _, _ in rows) / len(rows)
        fmean = sum(m["form"]["score"] for _, m, _, _ in rows) / len(rows)
        lines.append(f"\nMedia: color {mean:.1f}, forma {fmean:.1f}")
        print(f"mean score {mean:.1f}, form {fmean:.1f} over {len(rows)} shots")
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
    p.add_argument("--shots", default=SHOTS, help="another shots file (to try candidate sites or cameras; refs relative to the default's)")
    a = p.parse_args()
    with open(a.shots, encoding="utf-8") as f:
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
