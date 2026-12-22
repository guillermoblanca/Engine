# Density of the island's loop (decisiones-2026-12-22 19: density before size). Over island.json and layout.json it measures, walking on the
# ground as the player does (incremental_data's walk: wading 0.6 m, slopes up to MaxSlope 0.85, the obstacles of the elements and the rubble
# of the passes not yet open in the way), for every work spot of the loop (the rocks, every pine, the benches and piles, the chutes' mouths,
# the sell box, the stall, the house and the automatons' station) the distance to the next useful thing of the loop and the seconds walking
# and running (hands.json walkSpeed, runSpeed; carrySpeed on the loaded legs). Distances go from the ring where the player stands to use a
# thing (its obstacle plus hands.json reach) to the next one's ring. Two stages: the start (nothing built) and hito 1 open with every work
# of the key curve before it built (T1, T2 and its stall, T3; not the flume, which comes after).
# It also lists the stretches of the paths open before hito 1 longer than 10 s walking with nothing to strike or use within 6 m.
#
#   python -I Incremental/tools/densidad.py assets/data/incremental --ground <file> [--speeds 4.5,7.5,4.2] [--md] [--ymax 125]
#
# Loaded legs go at carrySpeed walking or running (the README: carrying is 3.2 m/s, also running). --speeds walk,run,carry: a second pair of
# columns (marked *) with proposed speeds.
# --ground: the game's heights (`GBRenderTests incremental_data <dir> --ground <file>`); without it the script uses hmap.py's port (slow,
# no bumps). --md prints the tables in Markdown.
import argparse, array, heapq, json, math, os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))

MAX_SLOPE, WADE, NEAR, EMPTY_S = 0.85, 0.6, 6.0, 10.0
WOOD = {"pine", "pine_big", "olive"}
ROCK = {"stone_rock"}
BENCHES = {"workbench", "better_saw_bench", "planer", "log_pile", "plank_pile"}
USABLE = BENCHES | {"sell_box", "log_chute", "plank_chute", "stone_chute", "sawmill_stall", "water_saw", "bed", "house_f0", "bot_station", "flume_mouth"}
HOME = {"house_f0", "bed", "bot_station"}


def load(d, name):
    return json.load(open(os.path.join(d, name), encoding="utf-8"))


class Ground:
    def __init__(s, isl, ground, ymax):
        s.res = isl["resolution"]; s.sp = isl["size"] / (s.res - 1)
        s.minx = isl["center"][0] - isl["size"] * 0.5; s.minz = -isl["center"][1] - isl["size"] * 0.5
        n = s.res
        if ground:
            g = array.array("f"); g.frombytes(open(ground, "rb").read())
            assert len(g) == n * n, "the ground file does not match island.json's resolution"
            s.h = g
        else:
            import hmap
            port = hmap.Island(isl)
            s.h = array.array("f", [0.0] * (n * n))
            for j in range(n):
                for i in range(n):
                    x, y = s.plan(i, j)
                    s.h[j * n + i] = port.h((x, y)) if y < ymax + 5 else -1.0
        sea = isl.get("seaLevel", 0.0)
        s.walk = bytearray(n * n)
        for j in range(1, n - 1):
            if s.plan(0, j)[1] > ymax: continue
            for i in range(1, n - 1):
                c = j * n + i
                if s.h[c] < sea - WADE: continue
                gx = s.h[c + 1] - s.h[c - 1]; gz = s.h[c + n] - s.h[c - n]
                if math.sqrt(gx * gx + gz * gz) / (2 * s.sp) <= MAX_SLOPE: s.walk[c] = 1

    def plan(s, i, j):
        return s.minx + i * s.sp, -(s.minz + j * s.sp)

    def cell(s, x, y):
        return int(round((x - s.minx) / s.sp)), int(round((-y - s.minz) / s.sp))

    def disk(s, x, y, r):
        ci, cj = s.cell(x, y); k = int(math.ceil(r / s.sp)) + 1; n = s.res
        for j in range(max(cj - k, 0), min(cj + k + 1, n)):
            for i in range(max(ci - k, 0), min(ci + k + 1, n)):
                px, py = s.plan(i, j)
                if math.hypot(px - x, py - y) <= r: yield j * n + i


class Walk:
    def __init__(s, g, blocked):
        s.g = g; n = g.res; sp = g.sp
        s.free = bytearray(g.walk)
        for c in blocked: s.free[c] = 0
        s.dirs = [(1, 0), (-1, 0), (0, 1), (0, -1), (1, 1), (1, -1), (-1, 1), (-1, -1)]
        s.offs = [di + dj * n for di, dj in s.dirs]
        s.lens = [sp * math.hypot(di, dj) for di, dj in s.dirs]

    def field(s, sources):
        n = s.g.res; h = s.g.h; free = s.free
        dist = {}
        heap = []
        for c in sources:
            if free[c] and c not in dist: dist[c] = 0.0; heap.append((0.0, c))
        heapq.heapify(heap)
        offs, lens = s.offs, s.lens
        while heap:
            d, c = heapq.heappop(heap)
            if d > dist.get(c, 1e18): continue
            hc = h[c]
            for k in range(8):
                c2 = c + offs[k]
                if not free[c2]: continue
                dh = h[c2] - hc; L = lens[k]
                if abs(dh) > MAX_SLOPE * L: continue
                nd = d + math.sqrt(L * L + dh * dh)
                if nd < dist.get(c2, 1e18): dist[c2] = nd; heapq.heappush(heap, (nd, c2))
        return dist


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("dir"); ap.add_argument("--ground"); ap.add_argument("--speeds"); ap.add_argument("--md", action="store_true")
    ap.add_argument("--ymax", type=float, default=200.0)
    a = ap.parse_args()
    isl, lay, hands, els, econ = (load(a.dir, f) for f in ("island.json", "layout.json", "hands.json", "elements.json", "economy.json"))
    els = els["elements"]; P = lay["placements"]
    reach, walk, run, carry = hands["reach"], hands["walkSpeed"], hands["runSpeed"], hands["carrySpeed"]
    prop = [float(v) for v in a.speeds.split(",")] if a.speeds else None
    zone_opens = {z["id"]: z.get("opens", "") for z in isl["zones"]}
    curve = [c["id"] for c in econ["keyCurve"]]
    before_h1 = set(curve[:curve.index("hito1")])
    g = Ground(isl, a.ground, a.ymax)

    def ring_r(p):
        e = els.get(p["element"], {}); fp = e.get("footprint", [1, 1])
        return max(e.get("obstacle") or 0.0, 0.25 * min(fp)) * p["scale"] + reach

    stages = [("inicio", set(), False), ("hito 1", before_h1 | {"hito1"}, True)]
    rows_by_stage, legs = {}, []
    for stage, opened, works in stages:
        is_open = lambda p: zone_opens.get(p["zone"], "") in ("",) or zone_opens.get(p["zone"], "") in opened
        live = [p for p in P if is_open(p) and not p["element"].startswith("house_f") or p["element"] == "house_f0"]
        blocked = set()
        for p in live:
            ob = (els.get(p["element"], {}).get("obstacle") or 0.0) * p["scale"]
            if ob > 0: blocked.update(g.disk(p["x"], p["y"], ob))
        rub = (els["rubble_pass"]["obstacle"] or 0) + 0.3
        for f in isl["passes"]:
            if f["id"] not in opened: blocked.update(g.disk(f["at"][0], f["at"][1], rub))
        for f in isl["caves"]:
            if f["opens"] not in opened: blocked.update(g.disk(f["at"][0], f["at"][1], (els["cave_mouth"]["obstacle"] or 0) + 0.3))
        W = Walk(g, blocked)
        ring = {}
        def ring_of(p):
            k = id(p)
            if k not in ring: ring[k] = [c for c in g.disk(p["x"], p["y"], ring_r(p)) if W.free[c]]
            return ring[k]
        def group(names):
            return [p for p in live if p["element"] in names]
        built = lambda names: names if works else {n for n in names if n in ("workbench", "log_pile", "plank_pile", "sell_box", "better_saw_bench", "planer", "house_f0", "bed", "bot_station")}
        deposit = {"workbench", "log_pile"} | ({"log_chute"} if works else set())   # (the flume comes after hito 1: log_flume)
        sell = {"sell_box"} | ({"stone_chute"} if works else set())
        plank_out = {"sell_box"} | ({"sawmill_stall", "plank_chute"} if works else set())
        anyuse = WOOD | ROCK | BENCHES | {"sell_box"}
        succ = []   # (spot elements, target elements, loaded)
        succ.append(({"pine", "pine_big"}, deposit, True))   # (the vega's olives are not a work spot of the loop: their logs are a side)
        succ.append((ROCK, sell, True))
        succ.append((built(BENCHES), WOOD | plank_out, False))
        succ.append(({"sell_box"}, WOOD | ROCK, False))
        if works: succ += [({"log_chute", "plank_chute", "sawmill_stall"}, WOOD, False), ({"stone_chute"}, ROCK, False)]
        succ.append((HOME, anyuse, False))
        fields = {}
        def field(names):
            key = frozenset(names)
            if key not in fields:
                src = []
                for p in group(names): src += ring_of(p)
                fields[key] = W.field(src)
            return fields[key]
        def gap(p, names):
            f = field(names); best = 1e9
            for c in ring_of(p): best = min(best, f.get(c, 1e9))
            return best
        rows = []
        for spots, targets, loaded in succ:
            for p in group(spots):
                d = gap(p, targets)
                rows.append((p, sorted(targets & {q["element"] for q in group(targets)}), d, loaded))
        rows_by_stage[stage] = rows
        # the legs of the first loops (stage start): nearest rock to the box and back; nearest pine to the bench and back; bench to the box
        def set_gap(A, B):
            f = field(B); best = 1e9
            for p in group(A):
                for c in ring_of(p): best = min(best, f.get(c, 1e9))
            return best
        if stage == "inicio":
            legs.append(("roca -> caja (cargado)", set_gap(ROCK, {"sell_box"}), True))
            legs.append(("caja -> roca", set_gap({"sell_box"}, ROCK), False))
            legs.append(("pino -> banco o pila (cargado)", set_gap(WOOD, {"workbench", "log_pile"}), True))
            legs.append(("banco -> pino", set_gap({"workbench"}, WOOD), False))
            legs.append(("banco -> caja (vender tablones)", set_gap({"workbench"}, {"sell_box"}), False))
            legs.append(("caja -> banco", set_gap({"sell_box"}, {"workbench"}), False))
            legs.append(("casa -> caja", set_gap({"house_f0"}, {"sell_box"}), False))
            legs.append(("casa -> serreria (banco)", set_gap({"house_f0"}, {"workbench"}), False))
            legs.append(("casa -> roca", set_gap({"house_f0"}, ROCK), False))
            legs.append(("estacion -> roca / pino / banco", min(set_gap({"bot_station"}, ROCK), set_gap({"bot_station"}, WOOD), set_gap({"bot_station"}, {"workbench"})), False))

    # the empty stretches of the paths open before hito 1
    opened = before_h1
    useful = [p for p in P if (p["element"] in WOOD | ROCK or p["element"] in USABLE)
              and (zone_opens.get(p["zone"], "") == "" or zone_opens.get(p["zone"], "") in opened)]
    empties = []
    for pa in isl["paths"]:
        if pa.get("opens", "") not in ("",) and pa.get("opens") not in opened: continue
        pts = pa["points"]; run_len = 0.0; start = None; walked = 0.0; worst = 0.0
        samples = []
        for (ax, ay, _), (bx, by, _) in zip(pts, pts[1:]):
            L = math.hypot(bx - ax, by - ay); k = max(1, int(L / 0.5))
            for t in range(k):
                samples.append((ax + (bx - ax) * t / k, ay + (by - ay) * t / k, L / k))
        samples.append((pts[-1][0], pts[-1][1], 0.0))
        for x, y, step in samples:
            near = any(math.hypot(x - p["x"], y - p["y"]) <= NEAR for p in useful)
            if near:
                if start is not None and run_len / walk > EMPTY_S: empties.append((pa["id"], start, (x, y), run_len))
                worst = max(worst, run_len); start = None; run_len = 0.0
            else:
                if start is None: start = (x, y)
                run_len += step
        if start is not None:
            if run_len / walk > EMPTY_S: empties.append((pa["id"], start, samples[-1][:2], run_len))

    # print
    sec = lambda m, v: "%.1f" % (m / v) if m < 1e8 else "-"
    md = a.md
    head = ["puesto", "zona", "x", "y", "siguiente", "m", "s andar", "s correr"] + (["s andar*", "s correr*"] if prop else [])
    for stage, rows in rows_by_stage.items():
        print("\n## %s (%s)\n" % ("Puestos: lo siguiente util", stage))
        print("| " + " | ".join(head) + " |" if md else "\t".join(head))
        if md: print("|" + "---|" * len(head))
        over = over_p = 0; worst = 0.0
        for p, tg, d, loaded in rows:
            v = [p["element"], p["zone"], "%.1f" % p["x"], "%.1f" % p["y"], "/".join(tg) + (" (cargado)" if loaded else ""), "%.1f" % d,
                 sec(d, carry if loaded else walk), sec(d, carry if loaded else run)]
            if prop: v += [sec(d, prop[2] if loaded else prop[0]), sec(d, prop[2] if loaded else prop[1])]
            print("| " + " | ".join(v) + " |" if md else "\t".join(v))
            t = d / (carry if loaded else walk)
            if t > EMPTY_S: over += 1
            if prop and d / (prop[2] if loaded else prop[0]) > EMPTY_S: over_p += 1
            worst = max(worst, t if d < 1e8 else 0)
        print("\n%s: %d puestos, %d a mas de %.0f s andando (peor %.1f s)%s" % (stage, len(rows), over, EMPTY_S, worst,
              (", %d con la velocidad propuesta" % over_p) if prop else ""))
    print("\n## Tramos del bucle (inicio, sin toboganes)\n")
    h2 = ["tramo", "m", "s andar o cargado", "s correr"] + (["s andar*", "s correr*"] if prop else [])
    print("| " + " | ".join(h2) + " |" if md else "\t".join(h2))
    if md: print("|" + "---|" * len(h2))
    for name, d, loaded in legs:
        v = [name, "%.1f" % d, sec(d, carry if loaded else walk), sec(d, carry if loaded else run)] + ([sec(d, prop[2] if loaded else prop[0]), sec(d, prop[2] if loaded else prop[1])] if prop else [])
        print("| " + " | ".join(v) + " |" if md else "\t".join(v))
    print("\n## Tramos de camino vacios (> %.0f s andando sin nada a %.0f m), zonas abiertas antes del hito 1\n" % (EMPTY_S, NEAR))
    if not empties: print("ninguno")
    for pid, s0, s1, L in empties:
        print("- %s: de (%.0f, %.0f) a (%.0f, %.0f), %.1f m = %.1f s andando%s" % (pid, s0[0], s0[1], s1[0], s1[1], L, L / walk,
              (", %.1f s con %.1f m/s" % (L / prop[0], prop[0])) if prop else ""))


if __name__ == "__main__":
    main()
