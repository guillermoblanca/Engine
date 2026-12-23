"""The mine's plan, from its data: python Incremental/tools/mine_plan.py <out.png>

Its halls to scale (assets/data/incremental/mine.json, metres), the line, the walkway, the veins, the lanterns by stretch, what closes each way
and the ways one can walk. Needs pillow."""
import json, math, sys
from pathlib import Path
from PIL import Image, ImageDraw, ImageFont

ROOT = Path(__file__).resolve().parents[2]
d = json.loads((ROOT / "assets/data/incremental/mine.json").read_text(encoding="utf-8"))
es = json.loads((ROOT / "assets/data/incremental/lang/es.json").read_text(encoding="utf-8"))
SECTION = es["names"]["mineSection"]
SS, K = 2, 13 * 2                      # supersampling; pixels a metre
X0, X1, Y0, Y1 = -23.0, 21.0, -9.0, 97.0   # (y goes to the right of the picture: the mine lies along it)
W, H = int((Y1 - Y0) * K), int((X1 - X0) * K)
TOP = 90 * SS
im = Image.new("RGB", (W, H + TOP + 275 * SS), (24, 27, 33))
g = ImageDraw.Draw(im)
fonts = {}


def font(size, bold=False):
    if (size, bold) not in fonts:
        for name in (("DejaVuSans-Bold.ttf" if bold else "DejaVuSans.ttf"), "LiberationSans-Bold.ttf" if bold else "LiberationSans-Regular.ttf"):
            try: fonts[size, bold] = ImageFont.truetype(name, size * SS); break
            except OSError: continue
        else: fonts[size, bold] = ImageFont.load_default(size * SS)
    return fonts[size, bold]


def P(p): return ((p[1] - Y0) * K, TOP + (p[0] - X0) * K)


def way(line, half, colour):
    pts = [P(p) for p in line]
    g.line(pts, fill=colour, width=int(2 * half * K), joint="curve")
    for x, y in pts: g.ellipse((x - half * K, y - half * K, x + half * K, y + half * K), fill=colour)


ROCK, OPEN, EDGE = (24, 27, 33), (96, 82, 66), (150, 128, 98)
TINT = {"entrada": (120, 94, 62), "boca": (120, 94, 62), "ramal": (128, 78, 58), "galeria": (112, 92, 70), "fondo": (74, 88, 112), "paso": (92, 104, 74), "gatera": (74, 70, 112), "geoda": (98, 78, 142)}
c, r = d["chamber"]["center"], d["chamber"]["radii"]
for grow, pick in ((0.28, lambda i: EDGE), (0.0, lambda i: TINT.get(i, OPEN))):
    for h in d["halls"]: way(h["line"], h["half"] + grow, pick(h["id"]))
    x, y = P(c)
    g.ellipse((x - (r[1] + grow) * K, y - (r[0] + grow) * K, x + (r[1] + grow) * K, y + (r[0] + grow) * K), fill=EDGE if grow else (128, 104, 66))
for o in d["outcrops"]:
    x, y = P(o["at"]); a, b = o["radii"][1] * K, o["radii"][0] * K
    g.ellipse((x - a, y - b, x + a, y + b), fill=(52, 48, 46), outline=EDGE, width=SS)
s = d["skylight"]; x, y = P(s["at"]); q = s["radius"] * K
g.ellipse((x - q, y - q, x + q, y + q), fill=(236, 214, 150))
deck = d["deck"]
g.line([P(p) for p in deck["line"]], fill=(178, 132, 82), width=int(deck.get("width", 2.0) * K), joint="curve")
for st in d.get("stairs", []): g.line([P(st["from"]), P(st["to"])], fill=(222, 178, 118), width=int(1.4 * K))
for key in ("track", "branch"):
    if key in d and d[key]: g.line([P(p) for p in d[key]], fill=(28, 24, 22), width=int(0.55 * K), joint="curve")
for key in ("track", "branch"):
    if key in d and d[key]: g.line([P(p) for p in d[key]], fill=(196, 150, 112), width=int(0.25 * K), joint="curve")
for b in d["barriers"]:
    a = math.radians(b.get("face", 0)); h = b.get("half", 1.95) + 0.5
    e = (math.cos(a) * h, -math.sin(a) * h)
    g.line([P((b["at"][0] - e[0], b["at"][1] - e[1])), P((b["at"][0] + e[0], b["at"][1] + e[1]))], fill=(226, 74, 58), width=int(0.6 * K))
for sec in d["sections"]:
    for l in sec["lamps"]:
        x, y = P(l); g.ellipse((x - 5 * SS, y - 5 * SS, x + 5 * SS, y + 5 * SS), fill=(255, 196, 92), outline=(90, 54, 12), width=SS)
ORE = {"iron": (214, 104, 60), "iron_ore": (214, 104, 60), "malachite": (30, 200, 150), "hematite": (176, 40, 48), "ore": (64, 196, 176), "silver_ore": (214, 222, 234), "silver": (214, 222, 234), "quartz": (238, 230, 255)}
for i, v in enumerate(d["veins"]):
    a = math.radians(v["face"]); half = 2.2
    x, y = P((v["at"][0] + math.sin(a) * half, v["at"][1] + math.cos(a) * half)); q = 11 * SS
    g.regular_polygon((x, y, q), 4, rotation=45, fill=ORE.get(v["resource"], (90, 200, 160)), outline=(12, 12, 12), width=SS)
    g.text((x, y), str(i + 1), font=font(11, True), fill=(10, 10, 10), anchor="mm")

LONG = {h["id"]: sum(math.dist(a, b) for a, b in zip(h["line"], h["line"][1:])) for h in d["halls"]}


def label(at, text, dy=0, size=15, colour=(244, 238, 226)):
    x, y = P(at); g.text((x, y + dy * SS), text, font=font(size, True), fill=colour, anchor="mm", stroke_width=2 * SS, stroke_fill=(20, 20, 22), align="center")


label((-7.2, 4.6), "ENTRADA\n9 × 8 m, 5,9 m de alto")
label((-10.2, 24.0), "GALERÍA\n32 m, 6 m de ancho")
label((14.0, 9.6), "RAMAL DEL HIERRO\n14 m")
label((17.4, 34.0), f"PASO (nuevo)\n{LONG['paso']:.0f} m, 3,1 m de ancho")
label((-19.6, 50.5), "GRAN CÁMARA  30 × 28 m, 13 m de alto")
label((0.4, 54.5), "tragaluz", size=11)
label((14.6, 57.5), "PASARELA a 4 m\n48 m de recorrido")
label((-1.0, 71.0), "FONDO DE LA VÍA\n18 m")
label((-20.0, 88.0), "GEODA (nueva)\n9 m, sin faroles")
g.text((24 * SS, 24 * SS), "La mina por dentro: plano y recorridos", font=font(28, True), fill=(248, 240, 224))
x, y = P((X1 - 1.6, Y0 + 2)); g.line([(x, y), (x + 10 * K, y)], fill=(240, 240, 240), width=3 * SS); g.text((x + 10 * K + 10 * SS, y), "10 m", font=font(14), fill=(240, 240, 240), anchor="lm")

y = TOP + H + 14 * SS
def row(col, k, mark, text):
    x = (28, 310, 910)[col] * SS; yy = y + k * 27 * SS
    mark(x, yy); g.text((x + 26 * SS, yy), text, font=font(14), fill=(232, 228, 218), anchor="lm")
dot = lambda colour: (lambda x, yy: g.ellipse((x - 6 * SS, yy - 6 * SS, x + 6 * SS, yy + 6 * SS), fill=colour))
bar = lambda colour: (lambda x, yy: g.line([(x - 10 * SS, yy), (x + 10 * SS, yy)], fill=colour, width=6 * SS))
ORENAME = {"iron": "hierro", "iron_ore": "hierro", "malachite": "malaquita", "hematite": "hematites", "ore": "cobre", "silver_ore": "plata", "quartz": "cuarzo"}
for k, v in enumerate(d["veins"]):
    row(0, k, lambda x, yy, v=v: g.rectangle((x - 7 * SS, yy - 7 * SS, x + 7 * SS, yy + 7 * SS), fill=ORE.get(v["resource"], (90, 200, 160))), f"{k + 1}. {ORENAME.get(v['resource'], v['resource'])}" + (" (en la pasarela)" if v.get("deck") else ""))
for k, sec in enumerate(d["sections"]):
    row(1, k, dot((255, 196, 92)), f"{SECTION[sec['id']]}: {len(sec['lamps'])} faroles, {sec['cost']:,} monedas".replace(",", ".").replace("faroles.", "faroles,") + (" (tras apuntalar)" if sec.get("after") else ""))
for k, b in enumerate(d["barriers"]):
    row(2, k, bar((226, 74, 58)), "cerrado hasta " + ("apuntalar la galería" if b["until"] == "shoring" else "restaurar " + SECTION[b["until"]]))
row(2, 3, bar((196, 150, 112)), "vía (72 m) y ramal")
row(2, 4, bar((178, 132, 82)), "pasarela y escalera")
im = im.resize((im.width // SS, im.height // SS), Image.LANCZOS)
im.save(sys.argv[1])
print(im.size)
