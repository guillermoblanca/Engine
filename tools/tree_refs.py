#!/usr/bin/env python3
"""Reference pictures of the trees of the world: each species alone in a clearing, and one sheet per biome (climate zone) with what each tree
gives in the game (its node, its wood and what it gives besides: trees.json "node" and "yield", nodes.json).

For each world below the editor (without a window) writes the list of the world's tree recipes (`visuals trees list`), then stands the first
recipe of each species alone at a spot of that world (`visuals trees <x> <z> <variant>`: the world's own trees and rocks round it are hidden)
and takes a picture of it. Then the pictures are put together: <out>/<zone>.png for each climate zone of trees.json (and "costa" for the
palms of the islands), and <out>/todas.png with every species.

  python tools/tree_refs.py --editor build/Editor/Release/Editor.exe --out referencias/arboles
"""
import argparse
import json
import os
import subprocess
import sys

from PIL import Image, ImageDraw, ImageFont

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
DATA = os.path.join(ROOT, "assets", "data")

# (world, seed, x, z of a spot on dry flat ground: the biome bench's views)
WORLDS = [("temperate", 5, -12.0, 10.0), ("desert", 5, 0.0, 0.0), ("island", 6, 0.0, -40.0), ("continent", 7, 0.0, -100.0)]

NAMES = {"oak": "roble", "beech": "haya", "fir": "abeto", "dead_tree": "árbol seco", "birch": "abedul", "lime": "tilo", "coconut_palm": "cocotero",
         "acacia": "acacia", "spruce": "pícea", "pine": "pino", "dwarf_conifer": "conífera enana", "swamp_tree": "árbol de pantano",
         "date_palm": "datilera", "palm": "palmera"}
ZONES = {"temperate": "templado", "taiga": "taiga", "tundra": "tundra", "steppe": "estepa (sabana)", "desert": "desierto", "wetland": "humedal",
         "costa": "costa (islas)"}
ITEMS = {"acorn": "bellotas", "nuts": "hayucos", "resin": "resina", "fiber": "fibra", "coconut": "cocos", "mushrooms": "setas", "branch": "ramas",
         "wood": "madera"}
USES = {"acorn": "harina de bellota, semilla", "nuts": "comida", "resin": "piragua y rollo", "fiber": "cordel, cestos",
        "coconut": "comida", "mushrooms": "comida", "branch": "leña, sin hacha"}


def shot_path(path):
    rel = os.path.relpath(path, ROOT).replace(os.sep, "/")
    if " " in rel:
        sys.exit("the output folder must be reachable from the engine's folder without spaces: " + rel)
    return rel


def run(editor, cmds, log):
    args = [editor, "--hidden", "--quality=high", "--exec=" + "; ".join(cmds + ["quit"])]
    with open(log, "w", encoding="utf-8", errors="replace") as f:
        subprocess.run(args, cwd=ROOT, stdout=f, stderr=subprocess.STDOUT, timeout=900)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--editor", default=os.path.join(ROOT, "build", "Editor", "Release", "Editor.exe"))
    ap.add_argument("--out", default=os.path.join(ROOT, "referencias", "arboles"))
    ap.add_argument("--sheets-only", action="store_true", help="only put the pictures already there together")
    a = ap.parse_args()
    out = os.path.abspath(a.out)
    os.makedirs(out, exist_ok=True)
    trees = json.load(open(os.path.join(DATA, "trees.json"), encoding="utf-8"))["species"]
    nodes = {n["id"]: n for n in json.load(open(os.path.join(DATA, "nodes.json"), encoding="utf-8"))["nodes"]}

    shots = {sp: os.path.join(out, f"{sp}.png") for sp in trees} if a.sheets_only else {}   # species -> picture
    for world, seed, x, z in ([] if a.sheets_only else WORLDS):
        listing = os.path.join(out, f"lista_{world}.txt")
        run(a.editor, [f"generate {world} {seed}", "wait 30", f"visuals trees list {shot_path(listing)}"], os.path.join(out, f"log_{world}_lista.txt"))
        if not os.path.exists(listing):
            print(f"{world}: no list (see the log)")
            continue
        first = {}
        for line in open(listing, encoding="utf-8"):
            v, species, height, tx, tz = line.rstrip("\n").split("\t")
            if species in trees and species not in first and species not in shots:
                # where the world grows one (its own biome), else the world's spot
                first[species] = (int(v), float(height), float(tx) if tx != "-" else x, float(tz) if tz != "-" else z)
        if not first:
            continue
        cmds = [f"generate {world} {seed}", "wait 30", "time 11", "set tod.clouds 0.3", "set tod.haze 0", "visuals undergrowth off"]
        for species, (v, h, sx, sz) in first.items():
            pic = os.path.join(out, f"{species}.png")
            dist = 1.6 * h + 5.0
            cmds += [f"visuals trees {sx:.1f} {sz:.1f} {v}", f"camera 25 8 {dist:.1f} {sx:.1f} ground+{0.45 * h:.1f} {sz:.1f}", "wait 4", f"screenshot {shot_path(pic)}"]
            shots[species] = pic
        run(a.editor, cmds, os.path.join(out, f"log_{world}.txt"))
        print(f"{world}: {', '.join(first)}")

    # the sheets
    try:
        font = ImageFont.truetype("arial.ttf", 18)
        small = ImageFont.truetype("arial.ttf", 14)
    except OSError:
        font = small = ImageFont.load_default()

    def card(species):
        s = trees[species]
        node = nodes.get(s.get("node", ""), {})
        y = nodes.get(s.get("yield", ""), {})
        img = Image.open(shots[species]).convert("RGB") if os.path.exists(shots.get(species, "")) else Image.new("RGB", (640, 480), (60, 60, 60))
        img = img.resize((420, int(420 * img.height / img.width)))
        c = Image.new("RGB", (420, img.height + 92), (32, 30, 26))
        c.paste(img, (0, 0))
        d = ImageDraw.Draw(c)
        d.text((10, img.height + 6), f"{NAMES.get(species, species)}  ({species})", fill=(240, 220, 170), font=font)
        wood = f"talar (hacha): {node.get('capacity', '?')} madera + ramas" + ("" if float(node.get("regenSeconds", 0)) > 0 else ", no rebrota")
        d.text((10, img.height + 32), wood, fill=(220, 220, 210), font=small)
        if y:
            item = y["item"]
            d.text((10, img.height + 52), f"además: {ITEMS.get(item, item)} a mano ({y['id']}) - {USES.get(item, '')}", fill=(190, 230, 170), font=small)
        return c

    groups = {}
    for species, s in trees.items():
        zones = s.get("zones") or ["costa"]
        for zone in zones:
            groups.setdefault(zone, []).append(species)
    groups["todas"] = list(trees)
    for zone, members in groups.items():
        cards = [card(sp) for sp in members]
        cols = min(4, len(cards))
        rows = (len(cards) + cols - 1) // cols
        w, h = 420, max(c.height for c in cards)
        sheet = Image.new("RGB", (cols * w + (cols + 1) * 8, rows * h + (rows + 1) * 8 + 40), (20, 19, 17))
        ImageDraw.Draw(sheet).text((10, 10), "Árboles: " + ZONES.get(zone, zone), fill=(250, 230, 180), font=font)
        for i, c in enumerate(cards):
            sheet.paste(c, (8 + (i % cols) * (w + 8), 48 + (i // cols) * (h + 8)))
        sheet.save(os.path.join(out, f"{zone}.png"))
    print("sheets:", ", ".join(sorted(groups)))


if __name__ == "__main__":
    main()
