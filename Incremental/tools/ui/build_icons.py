"""The HUD's icon atlas (assets/ui/incremental/icons.png + icons.json) cut out of the painted sheets "Atlas de iconos" (hoja 2: mejoras,
oficios y autómatas; hoja 3: zonas, historia e interfaz; 1600 x 1600 each). The sheets are not in the repo: pass where they are.

    python Incremental/tools/ui/build_icons.py <hoja2> <hoja3>
"""
import json, pathlib, sys
from PIL import Image

CELL, COLUMNS = 128, 6
# where the painting of each card is: its columns, its rows, and the square cut out of it (x, y of its corner within the card, side)
SHEET2 = ([33, 292, 550, 807, 1063, 1318], [246, 565, 886, 1206], (12, 8, 222))
SHEET3 = ([40, 261, 481, 700, 916, 1130, 1348], [244, 576, 902, 1228], (6, 44, 196))
ICONS = {
    2: {"fist": (0, 0), "rhythm": (0, 1), "target": (0, 2), "crit": (0, 3), "strike": (0, 4), "pack": (0, 5), "boot": (1, 0), "feller": (1, 1), "mason": (1, 2), "miner": (1, 3),
        "porter": (1, 4), "battery": (1, 5), "charger": (2, 0), "sawmill": (2, 1), "flume": (2, 2), "bench": (2, 3), "hearth": (2, 4), "bed": (2, 5), "house": (3, 0), "scales": (3, 3)},
    3: {"mine": (0, 3), "lantern": (0, 4), "boat": (1, 6), "goal": (2, 1), "eye": (2, 2), "map": (2, 3), "sun": (2, 4), "moon": (2, 5), "energy": (2, 6), "coins": (3, 0), "check": (3, 1),
        "lock": (3, 2), "gear": (3, 3)},
}
OWN = {"coins": (28, 30, 146), "lantern": (76, 128, 118), "check": (14, 46, 180), "lock": (14, 46, 180), "gear": (14, 46, 180)}   # (cut closer, or clear of a caption)


def main(paths):
    cells = []
    for number, path, (xs, ys, cut) in ((2, paths[0], SHEET2), (3, paths[1], SHEET3)):
        sheet = Image.open(path).convert("RGB")
        for name, (row, column) in ICONS[number].items():
            x, y, side = OWN.get(name, cut)
            x, y = xs[column] + x, ys[row] + y
            cells.append((name, sheet.crop((x, y, x + side, y + side)).resize((CELL, CELL), Image.LANCZOS)))
    atlas = Image.new("RGB", (CELL * COLUMNS, CELL * -(-len(cells) // COLUMNS)))
    for i, (_, icon) in enumerate(cells):
        atlas.paste(icon, (i % COLUMNS * CELL, i // COLUMNS * CELL))
    out = pathlib.Path(__file__).resolve().parents[3] / "assets/ui/incremental"
    out.mkdir(parents=True, exist_ok=True)
    atlas.quantize(256, dither=Image.Dither.FLOYDSTEINBERG).save(out / "icons.png", optimize=True)
    (out / "icons.json").write_text(json.dumps({"_doc": "cut by Incremental/tools/ui/build_icons.py", "cell": CELL, "columns": COLUMNS, "icons": [n for n, _ in cells]}, indent=1) + "\n")


main(sys.argv[1:])
