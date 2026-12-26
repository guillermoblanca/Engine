"""Builds the pack of the realistic look (assets/realistic, not in git): python Incremental/tools/realistic/build_pack.py

Needs numpy and pillow; the scanned rocks also need Blender's Python module (pip install bpy). Everything downloaded is CC0 from Poly Haven
(polyhaven.com/license); the plants, the walls and the house's pieces are made here. See README.md beside this file."""
import argparse
import sys
import time
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
sys.path.insert(0, str(HERE))


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--out", type=Path, default=ROOT / "assets" / "realistic")
    ap.add_argument("--cache", type=Path, help="where the downloads are kept (default: <out>/.cache)")
    ap.add_argument("--only", default="textures,plants,props,mountains,scans", help="the steps to run")
    args = ap.parse_args()
    steps = set(args.only.split(","))
    tex, models = args.out / "tex", args.out / "models"
    cache = args.cache or args.out / ".cache"
    for d in (tex, models, cache): d.mkdir(parents=True, exist_ok=True)
    import alfar, bosque, campo, crowns, dock, elders, faro, faroles, fauna, flora, forest, fuster, hands, house, mine, mountains, people, plants, props, pueblo, quarry, regreso, scans, station, textures, tirolina, tools, vega
    start = time.time()

    def say(what): print(f"[{time.time() - start:5.1f} s] {what}", flush=True)
    if "textures" in steps:
        textures.download(cache, tex)
        textures.ore(tex)
        textures.brass(tex)
        textures.sawn(tex)
        textures.minerals(tex)
        say("textures, sky and scans ready")
    if "plants" in steps:
        plants.cards(tex)
        vega.cards(tex)
        say(f"the leaves of the trees, from photos: {crowns.cards(cache, tex)}")
        crowns.pine_bark(cache, tex)
        pueblo.cards(tex)
        say(f"plants (triangles): {plants.models(models, '../tex')}")
    if "plants" in steps: say(f"the scanned plants (triangles): {flora.build(cache, models, tex, '../tex')}")
    if "props" in steps: say(f"props (triangles): {props.build(ROOT / 'assets' / 'models' / 'incremental', models, '../tex')}")
    if "props" in steps: say(f"the house's (triangles): {house.build(models, '../tex')}")
    if "props" in steps: say(f"the forest's (triangles): {forest.build(models, '../tex')}")
    if "props" in steps: say(f"the mine's (triangles): {mine.build(models, '../tex')}")
    if "props" in steps: say(f"the quarry's (triangles): {quarry.build(models, '../tex')}")
    if "props" in steps: say(f"the station's (triangles): {station.build(models, '../tex')}")
    if "props" in steps: say(f"the vega's (triangles): {vega.build(models, '../tex')}")
    if "props" in steps: say(f"the big forest's (triangles): {bosque.build(models, '../tex')}")
    if "props" in steps: say(f"the village's (triangles): {pueblo.build(models, '../tex')}")
    if "props" in steps: say(f"the village come back (triangles): {regreso.build(models, '../tex')}")
    if "props" in steps: say(f"the lookout's and the lighthouse's (triangles): {faro.build(models, '../tex')}")
    if "props" in steps:
        fauna.cards(tex)
        say(f"what lives and moves (triangles): {fauna.build(models, tex, cache, '../tex')}")
        say(f"the player's glove (triangles): {hands.build(models, '../tex')}")
        say(f"the dock (triangles): {dock.build(models, '../tex')}")
        say(f"the lanterns by the paths and the lit window (triangles): {faroles.build(models, '../tex')}")
        say(f"the old automatons mended, their parts and the wrench (triangles): {elders.build(models, '../tex')}")
        say(f"the clay of the vega: its kiln, its tiles and what they build (triangles): {alfar.build(models, '../tex')}")
        say(f"the carpenter's bench and its furniture (triangles): {fuster.build(models, '../tex')}")
        say(f"the zip line of the mine (triangles): {tirolina.build(models, '../tex')}")
        say(f"the sickle, the rod, the hand lantern and the fish (triangles): {campo.build(models, '../tex')}")
        say(f"the tools in the hand and the seam of copper (triangles): {tools.build(models, '../tex')}")
    if "people" in steps: say(f"the people (triangles, metres), their clips to be made again (README): {people.build(models, tex, cache, '../tex')}")
    if "mountains" in steps: say(f"mountains (triangles): {mountains.build(models, tex, '../tex')}")
    if "scans" in steps: say(f"scans (triangles, size): {scans.build({a: textures.scan(cache, a) for a in textures.SCANS}, models, tex, '../tex')}")

    import subprocess
    if steps & {"textures", "plants", "props"}: subprocess.run([sys.executable, str(HERE / "relief.py"), "--tex", str(tex)], check=True, stdout=subprocess.DEVNULL); say("the heights of the surfaces")
    if steps & {"plants", "props"} and args.out == ROOT / "assets" / "realistic": subprocess.run([sys.executable, str(HERE / "stretch.py")], check=True, stdout=subprocess.DEVNULL); say("the drawn out photos laid again")
    if steps & {"plants", "props", "scans"}: subprocess.run([sys.executable, str(HERE / "faces.py"), "--fix", "--models", str(models)], check=True, stdout=subprocess.DEVNULL); say("the faces turned and the open parts double sided")


if __name__ == "__main__": main()
