"""Each village of a nomad-phase run then and now, side by side (GBSim --nomads --photos=5,100 --out=<dir>).

    python tools/village_photos.py <dir> [--then 5] [--now 100] [--width 460]

Reads <dir>/photos/index.tsv and the photos y<year>_b<id>.ppm, writes <dir>/photos/pueblos.png (one row a village: the first photo, the last,
with what the village was and is), the same in sheets of --per-page villages (pueblos_<n>.png) and one pueblo_<id>.png a village. Villages founded later than the first photo show only the second, with
the village they came from; villages gone by the second show "ya no existe".
"""
import argparse
import csv
import os
import sys

from PIL import Image, ImageDraw, ImageFont

SKILLS = {
    "tillage": "labranza", "pottery": "alfarería", "flint_knapping": "talla de sílex", "basketry": "cestería",
    "food_storage": "conservas", "fishing": "pesca", "smelting": "fundición",
}


def font(size):
    for name in ("DejaVuSans.ttf", "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf", "arial.ttf"):
        try:
            return ImageFont.truetype(name, size)
        except OSError:
            pass
    return ImageFont.load_default()


AGES = {"stone": "piedra", "clay": "barro", "copper": "cobre", "bronze": "bronce"}


def describe(row):
    age = row.get("age") or ""
    skills = ", ".join(SKILLS.get(s, s) for s in row["skills"].split(",")) if row["skills"] != "-" else "ninguna"
    lines = [
        f"{float(row['people']):.0f} personas, {float(row['fields']):.1f} ha de campos" + (f", edad del {AGES.get(age, age)}" if age and age != "-" else ""),
        f"{row['allies']} aliados, {row['wars']} guerras abiertas, {row['fights']} peleas, {row['trades']} tratos",
    ]
    # the skills, wrapped
    words, line = ("técnicas: " + skills).split(" "), ""
    for w in words:
        if len(line) + len(w) + 1 > 58:
            lines.append(line)
            line = "   " + w
        else:
            line = (line + " " + w).strip() if line else w
    lines.append(line)
    return lines


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("dir")
    ap.add_argument("--then", type=int, default=None)
    ap.add_argument("--now", type=int, default=None)
    ap.add_argument("--width", type=int, default=460)
    ap.add_argument("--per-page", type=int, default=7)
    a = ap.parse_args()
    photos = os.path.join(a.dir, "photos")
    with open(os.path.join(photos, "index.tsv"), encoding="utf-8") as f:
        rows = list(csv.DictReader(f, delimiter="\t"))
    if not rows:
        sys.exit("no photos")
    years = sorted({int(r["year"]) for r in rows})
    then = a.then if a.then is not None else years[0]
    now = a.now if a.now is not None else years[-1]
    by = {}
    for r in rows:
        by.setdefault(int(r["id"]), {})[int(r["year"])] = r
    ids = sorted(by)
    w = a.width
    caption = 98
    title_h = 40
    f_title, f_name, f_text = font(22), font(18), font(14)
    tiles = []
    for vid in ids:
        rec = by[vid]
        name = (rec.get(now) or rec.get(then))["name"]
        tile = Image.new("RGB", (2 * w + 30, w + caption + title_h), (245, 238, 220))
        d = ImageDraw.Draw(tile)
        first = rec.get(then)
        origin = (rec.get(now) or first)["origin"]
        head = name + (f"  (fundado desde {origin}, año {(rec.get(now) or first)['settled']})" if origin != "-" else "")
        biome = (rec.get(now) or first)["biome"]
        d.text((10, 8), head + f"  ·  {biome}", fill=(60, 40, 20), font=f_name)
        for col, year in enumerate((then, now)):
            x = 10 + col * (w + 10)
            y = title_h
            r = rec.get(year)
            if r is None:
                d.rectangle([x, y, x + w, y + w], fill=(200, 192, 175))
                msg = "aún no se había fundado" if year == then else "ya no existe"
                d.text((x + 20, y + w // 2 - 10), f"año {year}: {msg}", fill=(80, 60, 40), font=f_name)
                continue
            img = Image.open(os.path.join(photos, r["file"])).convert("RGB").resize((w, w), Image.LANCZOS)
            tile.paste(img, (x, y))
            d.text((x + 6, y + 6), f"año {year}", fill=(255, 255, 255), font=f_name, stroke_width=2, stroke_fill=(0, 0, 0))
            for k, line in enumerate(describe(r)):
                d.text((x, y + w + 6 + k * 18), line, fill=(50, 35, 20), font=f_text)
        tile.save(os.path.join(photos, f"pueblo_{vid:03d}.png"))
        tiles.append(tile)
    def sheet_of(part, name, title):
        sheet = Image.new("RGB", (tiles[0].width, 50 + sum(t.height + 8 for t in part)), (230, 220, 200))
        d = ImageDraw.Draw(sheet)
        d.text((10, 10), title, fill=(40, 30, 20), font=f_title)
        y = 50
        for t in part:
            sheet.paste(t, (0, y))
            y += t.height + 8
        sheet.save(os.path.join(photos, name))

    title = f"Cada pueblo a los {then} años y a los {now} años (1,2 km de lado, norte arriba)"
    sheet_of(tiles, "pueblos.png", title)
    pages = [tiles[k:k + a.per_page] for k in range(0, len(tiles), a.per_page)]
    for k, part in enumerate(pages):
        sheet_of(part, f"pueblos_{k + 1}.png", f"{title} - hoja {k + 1} de {len(pages)}")
    print(f"{len(tiles)} pueblos -> {os.path.join(photos, 'pueblos.png')} ({len(pages)} hojas pueblos_N.png)")


if __name__ == "__main__":
    main()
