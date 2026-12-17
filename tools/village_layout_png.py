"""Draws the villages of `GBSim --layout-demo` (or of `GBSim --layout=<f.csv>`, in a game) from above, one panel per grammar or clan.

    python tools/village_layout_png.py <demo.csv> <out.png> [--size=130] [--river] [--economy=<report.txt>] [--territory=<report.txt>]

Each building is its footprint turned by its yaw (its front, the door, is the dark notch), coloured by its zone (houses by their lineage in
a clusters village); the plaza is the dashed circle, a line village's street the brown band, a lineage's anchor a ring. --river draws the
demo's river (x > 26 + 3 sin(0.05 z)). North (-z, the cold side) is up and the sunny south (+z) down, as seen from above.
A game's CSV (`GBSim --layout`) is drawn round each clan's centre (from each row's distance and bearing), its old buildings left
elsewhere (`elsewhere` 1) greyed, with the footprints of assets/data/buildings.json.
--economy reads the `economy:` lines of that game's `GBSim --report` (one per clan, in order) and writes under each clan what it trades: what
goes out and comes in most (units), what it works to export and what it relies on others for (step 4, emergent specialisation).
"""
import csv
import math
import sys
from collections import defaultdict

from PIL import Image, ImageDraw, ImageFont

ZONE = {
    "homes": (196, 120, 64), "civic": (205, 70, 60), "sacred": (150, 80, 190), "store": (230, 190, 60), "food": (120, 170, 60),
    "craft": (90, 110, 150), "market": (40, 150, 160), "farm": (215, 200, 120), "defense": (80, 80, 80), "work": (235, 135, 175), "": (160, 160, 160),
}
LINEAGE = [(196, 92, 52), (70, 120, 200), (210, 160, 40), (140, 80, 170), (60, 150, 90), (200, 80, 140)]
NAMES = {"hearth_ring": "Corro de la hoguera", "river_line": "Calle del río", "road_line": "Calle del camino", "lineage_clusters": "Aldeas de linaje", "grid_city": "Ciudad en retícula",
         "hill_fort": "Fortín en el cerro", "harbour": "Puerto"}


def main():
    args = [a for a in sys.argv[1:] if not a.startswith("--")]
    opts = dict(a[2:].split("=", 1) if "=" in a else (a[2:], "1") for a in sys.argv[1:] if a.startswith("--"))
    if len(args) != 2:
        print(__doc__)
        return 2
    size = float(opts.get("size", 130))
    defs = {}
    if "trades" in opts:   # --trades[=buildings.json]: draw the smoke and the seek lines (phase 3)
        import json, os
        path = opts["trades"] if opts["trades"] != "1" else os.path.join(os.path.dirname(__file__), "..", "assets", "data", "buildings.json")
        defs = json.load(open(path, encoding="utf-8"))["buildings"]
    river = "river" in opts
    panels = defaultdict(list)
    with open(args[0], newline="") as f:
        rows = list(csv.DictReader(f))
    if rows and "kind" not in rows[0]:   # a game's CSV (VillageLayout's LayoutCsv): buildings only, in world coordinates
        import json, os
        lib = defs or json.load(open(os.path.join(os.path.dirname(__file__), "..", "assets", "data", "buildings.json"), encoding="utf-8"))["buildings"]
        centres = defaultdict(list)
        for r in rows:
            b = math.radians(float(r["bearing"]))
            dist = float(r["distance"])
            centres[r["clan"]].append((float(r["x"]) - dist * math.sin(b), float(r["z"]) - dist * math.cos(b)))
        for r in rows:
            cs = centres[r["clan"]]
            cx, cz = sum(c[0] for c in cs) / len(cs), sum(c[1] for c in cs) / len(cs)
            r["kind"], r["id"], r["lineage"] = "building", r["building"], ""
            r["x"], r["z"] = str(float(r["x"]) - cx), str(float(r["z"]) - cz)
            fp = lib.get(r["id"], {}).get("footprint", [3, 3])
            r["w"], r["d"] = str(fp[0]), str(fp[1])
            if r.get("elsewhere") == "1":
                r["zone"] = ""
    for r in rows:
        key = r.get("grammar") or r.get("clan")
        panels[key].append(r)
    economy = {}
    if "economy" in opts:   # the clans' trade, from the report (Clan 1, Clan 2... in order)
        import re
        lines = [l for l in open(opts["economy"], encoding="utf-8", errors="replace") if l.startswith("  economy:")]
        clans = sorted({r["clan"] for r in rows if r.get("clan")}, key=lambda c: (len(c), c))

        def part(line, key):
            m = re.search(r"\b" + key + r" ([^;]*);", line)
            return [] if not m or m[1].strip() == "-" else m[1].split()

        for clan, line in zip(clans, lines):
            def top(key):
                w = part(line, key)
                pairs = [(w[i], int(w[i + 1].split("/")[0])) for i in range(0, len(w) - 1, 2)]
                return ", ".join("%s %d" % p for p in sorted(pairs, key=lambda p: -p[1])[:3]) or "-"
            exp = part(line, "export")
            rel = part(line, "relied")
            economy[clan] = ["sale: " + top("out") + "   entra: " + top("in"),
                             "produce para fuera: " + (", ".join(exp[0::2]) or "-") + "   depende de: " + (", ".join(rel[0::2]) or "-")]
    territory = {}
    if "territory" in opts:   # the territory line of each clan (Clan 1, Clan 2... in order): its reach and its core, as circles
        import re
        lines = [l for l in open(opts["territory"], encoding="utf-8", errors="replace") if l.startswith("  territory:")]
        clans = sorted({r["clan"] for r in rows if r.get("clan")}, key=lambda c: (len(c), c))
        for clan, line in zip(clans, lines):
            m = re.search(r"reach (\d+) m .*core (\d+) m, bands \+(\d+) m", line)
            if m:
                territory[clan] = (float(m[1]), float(m[2]), float(m[3]))
    order = [k for k in ("hearth_ring", "river_line", "road_line", "lineage_clusters", "grid_city", "hill_fort", "harbour") if k in panels] + [k for k in panels if k not in NAMES]
    px = 5.0
    side = int(size * px)
    cols = int(opts.get("cols", 3 if len(order) > 4 else 2 if len(order) > 1 else 1))
    rows_n = (len(order) + cols - 1) // cols
    title_h = 34 + (40 if economy else 0)
    try:
        font = ImageFont.truetype("DejaVuSans.ttf", 20)
        small = ImageFont.truetype("DejaVuSans.ttf", 13)
    except OSError:
        font = small = ImageFont.load_default()
    width = cols * side + (cols + 1) * 10
    # legend items wrap to the image width (it used to run off the right edge)
    labels = [("homes", "casas"), ("civic", "cívico"), ("sacred", "sagrado"), ("store", "almacén"), ("food", "comida"), ("craft", "talleres"),
              ("market", "mercado"), ("farm", "granero"), ("work", "oficios"), ("defense", "defensa")]
    notes = ["barra negra = puerta"] + (["gris = humo de horno o curtido", "línea clara = taller junto a lo que busca"] if defs else [])
    measure = ImageDraw.Draw(Image.new("RGB", (1, 1)))
    items = [(zone, label, 22 + int(measure.textlength(label, font=font))) for zone, label in labels] + \
            [(None, note, int(measure.textlength(note, font=font))) for note in notes]
    legend_rows, row, x = [], [], 14
    for item in items:
        if row and x + item[2] > width - 14:
            legend_rows.append(row)
            row, x = [], 14
        row.append((x, item))
        x += item[2] + 24
    legend_rows.append(row)
    legend_h = 16 + 30 * len(legend_rows)
    img = Image.new("RGB", (width, rows_n * (side + title_h) + (rows_n + 1) * 10 + legend_h), (34, 34, 30))
    for n, key in enumerate(order):
        ox = 10 + (n % cols) * (side + 10)
        oy = 10 + (n // cols) * (side + title_h + 10)
        panel = Image.new("RGB", (side, side), (126, 150, 92))
        d = ImageDraw.Draw(panel)

        def to(x, z):
            return (side / 2 + x * px, side / 2 + z * px)   # north (-z) up: the world seen from above

        # grass texture: a faint grid every 10 m
        for k in range(-int(size), int(size) + 1, 10):
            d.line([to(k, -size), to(k, size)], fill=(118, 142, 86))
            d.line([to(-size, k), to(size, k)], fill=(118, 142, 86))
        if river:
            pts = [to(26 + 3 * math.sin(z * 0.05), z) for z in range(-int(size), int(size) + 1, 2)]
            d.polygon(pts + [to(size, size), to(size, -size)], fill=(70, 120, 170))
        if key in territory:   # the reach (where the clan works) and the core (plaza, civic, sacred)
            reach, core, grow = territory[key]
            c = to(0, 0)
            for rad, col, w in ((reach, (236, 228, 200), 2), (core, (200, 150, 60), 2)):
                rr = rad * px
                for k in range(0, 360, 6):   # dashed
                    d.arc([c[0] - rr, c[1] - rr, c[0] + rr, c[1] + rr], k, k + 3, fill=col, width=w)
            d.text((c[0] - reach * px + 6, c[1] - 8), "territorio %d m" % reach, fill=(236, 228, 200), font=small)
        rs = panels[key]
        lineages = sorted({r["lineage"] for r in rs if r["kind"] == "anchor"})
        street = [to(float(r["x"]), float(r["z"])) for r in rs if r["kind"] == "street"]
        if len(street) > 1:
            d.line(street, fill=(160, 130, 90), width=int(4 * px), joint="curve")
        for r in rs:
            if r["kind"] == "grid":
                ax, az, block = float(r["x"]), float(r["z"]), float(r["d"])
                pxv, pzv = -az, ax
                reach = size * 0.75
                n = int(reach // block) + 1
                for k in range(-n, n + 1):
                    o = k * block
                    wide = 5 if k == 0 else 3.5   # the main avenue a little wider
                    a = to(ax * o - pxv * reach, az * o - pzv * reach)
                    b = to(ax * o + pxv * reach, az * o + pzv * reach)
                    d.line([a, b], fill=(168, 140, 100), width=int(wide * px))
                    a = to(pxv * o - ax * reach, pzv * o - az * reach)
                    b = to(pxv * o + ax * reach, pzv * o + az * reach)
                    d.line([a, b], fill=(168, 140, 100), width=int(wide * px))
        if river:   # the water over the streets drawn past the shore
            d.polygon(pts + [to(size, size), to(size, -size)], fill=(70, 120, 170))
        for r in rs:
            if r["kind"] == "axis":
                ax, az, length = float(r["x"]), float(r["z"]), float(r["w"])
                half = length / 2 + 15
                a, b = to(-ax * half, -az * half), to(ax * half, az * half)
                d.line([a, b], fill=(160, 130, 90), width=int(4 * px))
        for r in rs:
            if r["kind"] == "plaza":
                rad = float(r["w"]) * px
                c = to(0, 0)
                d.ellipse([c[0] - rad, c[1] - rad, c[0] + rad, c[1] + rad], fill=(176, 152, 110))
            if r["kind"] == "anchor":
                c = to(float(r["x"]), float(r["z"]))
                col = LINEAGE[lineages.index(r["lineage"]) % len(LINEAGE)]
                rad = 9 * px
                d.ellipse([c[0] - rad, c[1] - rad, c[0] + rad, c[1] + rad], outline=col, width=3)
                d.ellipse([c[0] - 6, c[1] - 6, c[0] + 6, c[1] + 6], fill=col)
                d.text((c[0] + 8, c[1] - 20), r["lineage"], fill=(20, 20, 20), font=small)
        if defs:   # phase 3: each repeller's smoke (its repel past its edge) and each seeker's line to what it seeks
            halo = Image.new("RGBA", panel.size, (0, 0, 0, 0))
            hd = ImageDraw.Draw(halo)
            blds = [r for r in rs if r["kind"] in ("building", "")]
            for r in blds:
                lay = defs.get(r["id"], {}).get("layout", {})
                if lay.get("repel"):
                    rad = (lay["repel"] + max(float(r.get("w") or 3), float(r.get("d") or 3)) / 2) * px
                    c = to(float(r["x"]), float(r["z"]))
                    hd.ellipse([c[0] - rad, c[1] - rad, c[0] + rad, c[1] + rad], fill=(90, 80, 70, 70), outline=(70, 60, 50, 200), width=2)
            for r in blds:
                seek = defs.get(r["id"], {}).get("layout", {}).get("seek", [])
                best = None
                for q in blds:
                    if q is r:
                        continue
                    ok = any((e[5:] == q.get("zone") if e.startswith("zone:") else e == q["id"]) for e in seek)
                    dist = math.dist((float(r["x"]), float(r["z"])), (float(q["x"]), float(q["z"])))
                    if ok and (best is None or dist < best[0]):
                        best = (dist, q)
                if best:
                    q = best[1]
                    hd.line([to(float(r["x"]), float(r["z"])), to(float(q["x"]), float(q["z"]))], fill=(250, 240, 200, 230), width=3)
            panel.paste(Image.alpha_composite(panel.convert("RGBA"), halo).convert("RGB"))
            d = ImageDraw.Draw(panel)
        for r in rs:
            if r["kind"] not in ("building", ""):
                continue
            x, z = float(r["x"]), float(r["z"])
            yaw = math.radians(float(r.get("yaw") or 0))
            w = float(r.get("w") or 3) / 2
            dd = float(r.get("d") or 3) / 2
            fwd = (math.sin(yaw), math.cos(yaw))            # the front (local +z turned)
            right = (math.cos(yaw), -math.sin(yaw))         # local +x turned
            corners = [(x + sx * w * right[0] + sz * dd * fwd[0], z + sx * w * right[1] + sz * dd * fwd[1]) for sx, sz in ((-1, -1), (1, -1), (1, 1), (-1, 1))]
            col = ZONE.get(r.get("zone", ""), ZONE[""])
            if r.get("zone") == "homes" and r.get("lineage") and lineages and key == "lineage_clusters":
                col = LINEAGE[lineages.index(r["lineage"]) % len(LINEAGE)] if r["lineage"] in lineages else col
            d.polygon([to(*c) for c in corners], fill=col, outline=(30, 25, 20))
            door = [to(x + fwd[0] * dd + right[0] * s * min(w, 0.6), z + fwd[1] * dd + right[1] * s * min(w, 0.6)) for s in (-1, 1)]
            d.line(door, fill=(25, 20, 15), width=4)
        d.ellipse([side / 2 - 3, side / 2 - 3, side / 2 + 3, side / 2 + 3], fill=(250, 120, 20))
        # scale bar: 20 m
        d.line([(12, side - 14), (12 + 20 * px, side - 14)], fill=(250, 250, 250), width=3)
        d.text((14, side - 34), "20 m", fill=(250, 250, 250), font=small)
        img.paste(panel, (ox, oy + title_h))
        ImageDraw.Draw(img).text((ox + 4, oy + 4), NAMES.get(key, key), fill=(235, 225, 200), font=font)
        for k, text in enumerate(economy.get(key, [])):
            ImageDraw.Draw(img).text((ox + 4, oy + 32 + 18 * k), text, fill=(210, 200, 170), font=small)
    # legend: the zones' colours, then the notes, wrapped
    lg = ImageDraw.Draw(img)
    y = img.size[1] - legend_h + 8
    for row in legend_rows:
        for x, (zone, label, _) in row:
            if zone:
                lg.rectangle([x, y + 4, x + 16, y + 20], fill=ZONE[zone], outline=(20, 20, 20))
                lg.text((x + 22, y + 2), label, fill=(235, 225, 200), font=font)
            else:
                lg.text((x, y + 2), label, fill=(235, 225, 200), font=font)
        y += 30
    img.save(args[1])
    print("written", args[1])
    return 0


if __name__ == "__main__":
    sys.exit(main())
