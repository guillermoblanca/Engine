# Floating check for the island's layout (plan-isla-referencia 1c): measures the ground (hmap.py's port of PlanHeight) under the four
# corners and the centre of every placement's footprint. The game stands an element on the ground at its centre, so a corner whose
# ground lies more than --max metres below the centre floats; for rigid props and buildings a corner more than --max above it is buried
# too (rocks and plants may sink into a slope, that is how they sit). Plants are measured on their trunk (0.8 m), not their crown.
# Elements built on piles or posts (the dock, the chutes' mouths) and the water saw over its stream are skipped; ones over the water are
# listed.
#
# It also lists the pairs of rigid props, buildings, stations and piles whose footprints overlap (an oriented-rectangle test); the open
# sheds, the floors (cobbles, rails) and what stands under them, plants, rocks and fences are left out of that test.
#
#   python -I Incremental/tools/float_check.py assets/data/incremental [--max 0.25] [--ymax 22] [--all]
#
# --ymax limits the check to the base (plan y below it); --all prints every placement measured. Exit code 1 if any is listed.
import json, math, os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import hmap

ON_PILES = {"dock", "pier", "boat", "log_chute", "log_chute_high", "ruin_lighthouse", "lighthouse"}
PLANTS = {"pine", "pine_big", "pine_young", "pine_sprout", "pine_stump", "shrub", "cypress", "olive"}
# machines meant to straddle a channel: the water saw's wheel stands in the stream bed, its frame on both banks
STRADDLES = {"water_saw"}
NATURAL = PLANTS | {"rock", "stone_rock", "rock_mound", "cliff", "cave_mouth", "rubble_pass"}


NO_OVERLAP_TEST = {"work_shed", "cobbles", "dirt_patch", "rails", "fence", "dock", "boat"}


def corners(p, w, d):
    s = p.get("scale", 1.0)
    f = math.radians(p.get("yaw", 90.0) - 90.0)
    zx, zy = math.cos(f), math.sin(f)
    xx, xy = zy, -zx
    hw, hd = 0.5 * w * s, 0.5 * d * s
    return [(p["x"] + xx * a * hw + zx * b * hd, p["y"] + xy * a * hw + zy * b * hd) for a, b in ((-1, -1), (1, -1), (1, 1), (-1, 1))]


def overlap(c1, c2):
    # separating axis test of two convex quads
    for poly in (c1, c2):
        for i in range(4):
            ax, ay = poly[(i + 1) % 4][1] - poly[i][1], poly[i][0] - poly[(i + 1) % 4][0]
            p1 = [ax * x + ay * y for x, y in c1]
            p2 = [ax * x + ay * y for x, y in c2]
            if max(p1) <= min(p2) or max(p2) <= min(p1):
                return False
    return True


def main():
    args = sys.argv[1:]
    if not args:
        print(__doc__ if __doc__ else "usage: float_check.py <data dir>")
        return 2
    data = args[0]
    max_drop = float(args[args.index("--max") + 1]) if "--max" in args else 0.25
    ymax = float(args[args.index("--ymax") + 1]) if "--ymax" in args else 22.0
    show_all = "--all" in args
    island = hmap.Island(json.load(open(os.path.join(data, "island.json"), encoding="utf-8")))
    elements = json.load(open(os.path.join(data, "elements.json"), encoding="utf-8"))["elements"]
    layout = json.load(open(os.path.join(data, "layout.json"), encoding="utf-8"))
    placements = layout["placements"] if "placements" in layout else layout["layout"]
    bad = 0
    for p in placements:
        el = p["element"]
        if el in ON_PILES or el in STRADDLES or p["y"] > ymax:
            continue
        w, d = (0.8, 0.8) if el in PLANTS else elements.get(el, {}).get("footprint", [1.0, 1.0])
        s = p.get("scale", 1.0)
        f = math.radians(p.get("yaw", 90.0) - 90.0)   # plan degrees of the element's front (local +Z)
        zx, zy = math.cos(f), math.sin(f)
        xx, xy = zy, -zx
        hw, hd = 0.5 * w * s, 0.5 * d * s
        pts = [(p["x"], p["y"])] + [(p["x"] + xx * a * hw + zx * b * hd, p["y"] + xy * a * hw + zy * b * hd) for a in (-1, 1) for b in (-1, 1)]
        hs = [island.h(q) for q in pts]
        floats = hs[0] - min(hs)
        buried = 0.0 if el in NATURAL else max(hs) - hs[0]
        drop = max(floats, buried)
        wet = min(hs) < 0.05
        flag = drop > max_drop or wet
        if flag or show_all:
            print("%-4s %-16s %-11s (%6.1f, %6.1f) yaw %4d  ground %5.2f at the centre, %5.2f..%5.2f  floats %.2f buried %.2f%s" % (
                "BAD" if flag else "ok", el, p.get("zone", ""), p["x"], p["y"], round(p.get("yaw", 0)), hs[0], min(hs), max(hs), floats, buried,
                "  (in the water)" if wet else ""))
        bad += flag
    print("%d placement(s) floating or buried by more than %.2f m, or in the water" % (bad, max_drop))
    rigid = [p for p in placements if p["y"] <= ymax and p["element"] not in NATURAL and p["element"] not in NO_OVERLAP_TEST
             and p["element"] not in STRADDLES]
    quads = [corners(p, *elements.get(p["element"], {}).get("footprint", [1.0, 1.0])) for p in rigid]
    pairs = 0
    for i in range(len(rigid)):
        for j in range(i + 1, len(rigid)):
            if overlap(quads[i], quads[j]):
                a, b = rigid[i], rigid[j]
                print("OVERLAP %s (%.1f, %.1f) and %s (%.1f, %.1f)" % (a["element"], a["x"], a["y"], b["element"], b["x"], b["y"]))
                pairs += 1
    print("%d overlapping pair(s)" % pairs)
    bad += pairs
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
