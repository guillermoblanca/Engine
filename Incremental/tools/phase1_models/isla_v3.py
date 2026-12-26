# Map v3 of La isla que se hace sola (documentation/01_diseno/incremental_isla/v3/mapa-isla-v3.md, decisiones-2026-12-22.md): the island
# x2.9, with room between the zones. This batch writes island.json (ISLAND) and the layout (LAYOUT_V3), and holds the marker pieces of the
# map v3's new works (the house in its phases, the bed, the automatons' station, the chutes T2-T4, the sawmill's stall, the garden beds).
# The coast, the zones' centres, the paths and the stream are the numbers of v3/tools/mapa_isla_v3.py (copied, not imported: that script
# draws with matplotlib), in the game's plan coordinates: [x, y] in metres, x east, y toward the far coast; world X = x, Z = -y.
#
# What the terrain adds to the plan, so that the walk of incremental_data holds (the closed zones open one by one, nothing floats):
#  - background shelves (faldas, ladera, valle, oeste, lomas, costa_este, norte) between the zones, each at the height the paths pass it at;
#  - the closed zones walled by a cliff (an edge of 0.8-1.2 m and a step of a metre or more) all round, the paths their only way in;
#  - every hito's pass where its path crosses the closed zone's wall, through a gate of rock (puerta_*), so the rubble closes the gorge;
#  - two crags (risco_oeste, the monte to the east coast) close the strips along the coast between the forest and the village.
# The decisions of 2026-12-22 (2): the vega and the mine are opened by the house's phases F2 and F4 (the goals house2 and house4), not by
# hito2 and hito3: their zones, paths, passes (the rubble of H2 and H3 goes when the phase is built) and the mine's mouth name the goal.
import math
from common import P, M, K, part, E

# ---------------------------------------------------------------- the island (mapa_isla_v3.py COAST, 35 vertices)
COAST = [(-40, 12), (-30, 5), (-18, 1), (-6, -2), (6, -2), (18, 0), (30, 3), (42, 2), (52, 8), (58, 20),
         (60, 36), (56, 52), (60, 70), (61, 92), (58, 112), (57, 130), (54, 148), (48, 162), (40, 174),
         (28, 182), (12, 186), (-4, 185), (-20, 182), (-32, 175), (-42, 164), (-46, 150), (-46, 134),
         (-50, 118), (-49, 102), (-54, 86), (-64, 72), (-70, 56), (-69, 40), (-63, 26), (-52, 17)]


def ell(id_, c, r, h, h2=None, axis=90, edge=1.2, rot=0, opens="", note="", **kw):
    z = {"id": id_, "center": list(c), "radii": list(r), "rot": rot, "height": h}
    if h2 is not None:
        z["height2"] = h2
        z["axis"] = axis
    z["edge"] = edge
    z.update(kw)
    z["opens"] = opens
    if note: z["note"] = note
    return z


def rect(id_, c, half, h, h2=None, axis=90, edge=0.8, rot=0, corner=1.5, rough=0.3, opens="", note=""):
    z = {"id": id_, "shape": "rect", "center": list(c), "half": list(half), "rot": rot, "corner": corner, "height": h}
    if h2 is not None:
        z["height2"] = h2
        z["axis"] = axis
    z.update({"edge": edge, "rough": rough, "opens": opens})
    if note: z["note"] = note
    return z


ZONES = [
    # the beaches
    ell("cala", (0, 8), (33, 9), 0.3, 1.2, axis=90, edge=4.0, beach=True, shoal=0.3,
        note="1 the cove and the dock (0.3-1.2 m): wide sand, the boat, the spawn, the dock with the sale; T2 and T3 end here; the west beach at the stream's mouth"),
    ell("costa", (16, 180), (20, 4.5), 0.3, 1.0, axis=270, edge=4.0, beach=True, shoal=0.0, opens="hito4",
        note="12 the far coast (hito 4): the village's harbour, a natural pier; a deep bay, so nobody wades to the lighthouse rocks"),
    ell("faro", (60, 182), (6, 4.5), 3.0, edge=2.0, island=True, opens="hito5",
        note="13 the lighthouse rocks: an islet off the far coast, joined by the breakwater of hito 5 (not built yet)"),
    # the background shelves: the climb between the zones (each walled from the next, the paths carve their ramps)
    ell("valle", (-33, 32), (9, 26), 1.6, 3.0, axis=90, edge=1.5,
        note="the stream's valley west of the house: low, so the vega's wall stands over it"),
    ell("faldas", (6, 46), (50, 18), 2.2, 6.5, axis=90, edge=2.0,
        note="the lower slopes: the house, the quarry and the automatons' station stand on them"),
    ell("ladera", (-2, 77), (46, 13), 7.0, 10.5, axis=90, edge=2.0,
        note="the middle slopes: the sawmill's terrace and the water saw's step"),
    ell("oeste", (-47, 82), (10, 24), 10.0, edge=1.5,
        note="the west upland over the vega: rock and scrub, its cliff closes the vega from the north"),
    ell("repecho", (-9, 99), (12, 11), 9.5, 11.5, axis=90, edge=1.5,
        note="the slope over the sawmill: the zigzag of hito 1 climbs it to the forest"),
    ell("costa_este", (54, 68), (7, 38), 6.0, 10.0, axis=90, edge=1.5,
        note="the east coast's strip: the path of the east (sendero_este) climbs it from the quarry to the mine yard"),
    ell("norte", (0, 158), (44, 12), 9.0, 5.0, axis=90, edge=1.5, opens="hito4",
        note="the north slope under the forest (hito 4): the descent to the village zigzags down it"),
    ell("risco_oeste", (-40, 146), (7, 20), 19.0, edge=1.2,
        note="a limestone crag on the west coast: it closes the strip between the forest and the sea (nobody walks round to the village)"),
    # the zones of the game
    ell("pinar", (20, 96), (19, 13), 12.0, 13.0, axis=90, edge=1.2,
        note="5 the pines (12-13 m): 20 small and middling pines, the mouth of T1 on its south edge"),
    ell("bosque", (-14, 129), (30, 16), 14.0, 15.0, axis=90, edge=1.2, opens="hito1",
        note="8 the big forest (hito 1): big pines, the stream's spring, the mouth of the log flume"),
    ell("monte", (40, 139), (17, 17), 19.0, 25.0, axis=90, edge=1.5, opens="hito5",
        note="13 the monte (hito 5): its south face over the mine yard holds the mine's mouth; the bench of the lookout on top"),
    ell("lomo_pinar", (10, 113.5), (11, 4), 16.0, edge=1.2,
        note="a limestone ridge between the pines and the big forest: the pines stand under the forest's wall, the zigzag of hito 1 its only way up"),
    rect("loma_vega", (-37.5, 48.5), (2.5, 11.5), 7.0, edge=0.8, corner=0.6, rough=0.2,
         note="a ridge of rock between the lower slopes and the vega: the vega's east wall, so the bridge is its only way in. Square down to y 37, against the rubble of the bridge's pass (the controller of 2026-12-22 climbs 0.5 m steps, 1 m jumps and 48 degree slopes: the tip of the old ellipse let it into the vega at y 44)"),
    ell("espolon", (37.5, 102.5), (7, 3.5), 15.5, edge=1.0, rot=-45,
        note="a rock spur between the pines and the mine yard: the path of hito 3 goes through it in a gorge"),
    rect("casa", (-8, 32), (15, 11), 3.0, corner=2.0,
         note="2 the player's house (3 m): a terrace of 30 x 22 m over the sand; the ruined house rebuilt in phases, the bed, the yard of arrivals"),
    rect("cantera", (40, 23), (13, 10), 5.0, corner=2.0,
         note="3 the stone quarry (5 m), east, across the house from the sawmill: boulders, the quarry's shed, the mouth of T3"),
    rect("estacion", (20, 60), (12, 9), 6.0, corner=1.5,
         note="7 the automatons' station (6 m), in the middle: 40-50 m from the quarry, the pines and the sawmill"),
    rect("serreria", (-7, 74), (14, 11), 9.0, corner=1.5,
         note="4 the sawmill and the benches (9 m), up west, 36 m from the quarry: workbench, saw bench, planer, the piles, the mouth of T2"),
    rect("salto", (-25.5, 72), (3.5, 5), 8.3, corner=0.8,
         note="6 the stream's fall beside the sawmill: the water saw's step, its wheel in the water"),
    rect("vega", (-52, 40), (12, 14), 4.0, corner=2.0, rough=0.5, opens="house2",
         note="9 the vega (4 m): the garden beds watered by the stream, clay on the bank (the house's F2 opens it, decisiones 2026-12-22 2)"),
    rect("mina", (46, 114), (11, 8.5), 12.0, corner=1.5, opens="house4",
         note="10 the mine yard (12 m): the mine's mouth in the monte's face, the mouth of T4 (the house's F4 opens it, decisiones 2026-12-22 2)"),
    rect("pueblo", (-6, 168), (21, 6.5), 5.0, corner=2.0, opens="hito4",
         note="11 the ruined village (5 m): a street, the square with its well, the plots of the houses; the first neighbour comes back here"),
]

# ---------------------------------------------------------------- the paths (mapa_isla_v3.py PATHS, by their ends' heights)
def path(id_, pts, h0, h1, width, opens="", note="", fixed=None):
    # a uniform grade from h0 to h1 along the polyline (fixed: {index: height} where a point must stand at a height)
    L = [0.0]
    for a, b in zip(pts, pts[1:]): L.append(L[-1] + math.dist(a, b))
    out = []
    for (x, y), s in zip(pts, L):
        out.append([x, y, round(h0 + (h1 - h0) * s / L[-1], 2)])
    for i, h in (fixed or {}).items(): out[i][2] = h
    d = {"id": id_, "width": width, "points": out}
    if opens: d["opens"] = opens
    if note: d["_doc"] = note
    return d


PATHS = [
    path("playa_casa", [(4, 4), (10, 12), (15, 20), (13, 27), (7, 30)], 0.6, 3.0, 4.0, note="the cove up to the house's east gate (main)"),
    path("casa_cantera", [(7, 30), (20, 27), (27, 24)], 3.0, 5.0, 3.5, note="the house to the quarry (main)"),
    path("escalera_cala", [(-3, 26), (-2.5, 18), (-2, 11)], 3.0, 0.9, 3.0,
         note="density pass (decisiones 2026-12-22 19): stairs straight down the house terrace's south wall to the cove, so the house, the foot of the zigzag and the rocks by the house reach the sell box without the walk round by the east gate (branch)"),
    path("cantera_muelle", [(38, 13), (31, 9), (14, 5), (6, 4)], 5.0, 0.5, 3.0, note="the quarry down to the dock (branch)"),
    path("cuesta", [(-10, 43), (-18, 49), (-4, 54), (-13, 59), (-8, 63)], 3.0, 9.0, 4.0, note="the zigzag from the house's north gate up to the sawmill (main)"),
    path("cuesta_estacion", [(-4, 54), (9, 57)], 6.6, 6.0, 3.0, note="off the zigzag's bend to the automatons' station (branch)"),
    path("estacion_pinar", [(20, 69), (32, 72), (24, 77), (32, 81), (20, 84)], 6.0, 12.0, 3.0, note="the station up to the pines (branch)"),
    path("serreria_pinar", [(7, 78), (14, 74), (12, 82), (20, 84)], 9.0, 12.0, 3.5, note="the sawmill up to the pines (main)"),
    path("estacion_cantera", [(32, 58), (42, 46), (40, 33)], 6.0, 5.0, 3.0, note="the station down to the quarry's north edge (branch)"),
    path("arroyo_alto", [(-21, 70), (-25, 56), (-25, 33)], 9.0, 3.0, 3.0, note="the stream's path: the sawmill down to the house's west gate (branch)"),
    path("arroyo_bajo", [(-23, 33), (-25, 30), (-25, 20), (-18, 8)], 3.0, 1.0, 3.0, note="the house's west gate down to the west beach (branch)"),
    path("playa_muelle", [(-18, 8), (-6, 4), (4, 3)], 1.0, 0.5, 3.0, note="the west beach along the sand to the dock (branch)"),
    path("subida_bosque", [(-8, 85), (-18, 91), (-2, 96), (-14, 102), (-2, 105), (-5, 116)], 9.0, 14.1, 3.5, opens="hito1",
         note="the zigzag over the sawmill up to the forest (main); hito 1's pass where it enters the forest"),
    path("atajo_pinar", [(-2, 105), (6, 101)], 13.21, 12.7, 3.0,
         note="density pass (decisiones 2026-12-22 19): from the last bend of the zigzag, under hito 1's pass, across to the pines: the forest's logs reach T1 without the zigzag down and up (branch; the pass still closes the forest)"),
    path("puente_vega", [(-25, 33), (-34, 34), (-40, 36)], 3.0, 4.0, 3.0, opens="house2", note="the bridge over the stream to the vega (main); its pass at the vega's wall"),
    path("pinar_mina", [(34, 99), (40.5, 105.5)], 12.0, 12.0, 3.0, opens="house4", note="the pines to the mine yard through the spur (main)"),
    path("sendero_este", [(46, 33), (50, 37), (53, 60), (55, 84), (52, 105.5)], 5.0, 12.0, 2.5, opens="house4",
         note="the quarry up the east coast to the mine yard (branch); its pass at the yard"),
    path("escalera_mirador", [(44, 122.5), (51, 126.5), (37, 130), (51, 134), (36, 138), (48, 142), (37, 146)], 12.0, 23.0, 2.5, opens="hito5",
         note="the stairs from the mine's mouth up the monte to the lookout (branch)"),
    path("bajada_pueblo", [(-10, 143), (8, 146.5), (-14, 151.5), (8, 156.5), (-4, 161.5)], 15.0, 5.0, 3.5, opens="hito4",
         note="the forest down to the village (main)"),
    path("pueblo_costa", [(-14, 174.5), (2, 177.5), (14, 180)], 5.0, 0.6, 3.0, opens="hito4", note="the village down to the far coast (main)"),
]

STREAM = [(-24, 140), (-27, 124), (-31, 106), (-30, 90), (-26, 76), (-29, 62), (-33, 46), (-34, 30), (-36, 10)]
FLUME_MOUTH = (-25.0, 121.8)
FLUME_LINE = [FLUME_MOUTH, (-28.6, 112), (-31, 106), (-30, 90), (-26, 76), (-26.4, 74.2)]
WATER_SAW = (-25.2, 72.4)
# T2 and T3 (mapa_isla_v3.py CHUTES): from the mouth down to the dock
T2_LINE = [(-19, 64), (-28, 50), (-28, 20), (-4, 6)]
T3_LINE = [(32, 12), (12, 4)]

# the hitos' passes: (hito, at, facing, steps, note). Each where its path crosses the closed zone's wall, facing along the path
def facing_of(a, b):
    return round(math.degrees(math.atan2(b[1] - a[1], b[0] - a[0])), 1)


PASSES = [
    ("hito1", (-3.8, 111.6), facing_of((-2, 105), (-5, 116)), 5, "steps and a log walkway where the zigzag over the sawmill enters the forest"),
    ("house2", (-38.2, 35.4), facing_of((-34, 34), (-40, 36)), 0, "the bridge over the stream to the vega: a rockfall at the vega's wall"),
    ("house4", (37.25, 102.25), facing_of((34, 99), (40.5, 105.5)), 0, "the gorge through the spur from the pines to the mine yard"),
    ("house4", (52.3, 103.0), facing_of((55, 84), (52, 105.5)), 0, "the path of the east coast at the mine yard's wall"),
    ("hito4", (-6.5, 143.7), facing_of((-10, 143), (8, 146.5)), 0, "the descent from the forest to the village, where it leaves the forest"),
    ("hito4", (31, 30.5), -90.0, 0, "the second work of hito 4 in the quarry's north wall: the face of blocks with its crane (later)"),
    ("hito5", (47.5, 124.5), facing_of((44, 122.5), (51, 126.5)), 0, "the stairs up the monte, where they leave the mine yard"),
]

def path_height_at(q):
    best = (1e9, 0.0)
    for p in PATHS:
        pts = p["points"]
        for a, b in zip(pts, pts[1:]):
            abx, aby = b[0] - a[0], b[1] - a[1]
            t = max(0.0, min(1.0, ((q[0] - a[0]) * abx + (q[1] - a[1]) * aby) / max(abx * abx + aby * aby, 1e-9)))
            d = math.hypot(q[0] - a[0] - abx * t, q[1] - a[1] - aby * t)
            if d < best[0]: best = (d, a[2] + (b[2] - a[2]) * t)
    return best[0], round(best[1], 2)


# nothing floats (plan-isla-referencia phase 2): a landing at each pass, as wide as the rubble, flat at the path's height, so the heap lies
# on ground in its gorge (its obstacle still closes it)
for _k, (_h, _at, _f, _s, _n) in enumerate(PASSES):
    _d, _ph = path_height_at(_at)
    if _d > 3.0: continue   # (the quarry's face of hito 4 stands on the quarry's floor)
    ZONES.append(rect("rellano_%s_%d" % (_h, _k), _at, (1.6, 2.4), _ph, rot=_f, edge=0.6, corner=0.3, rough=0.2,
                      note="landing of the pass of %s (nothing floats): the rubble lies on it" % _h))

# rims of rock on the tops over the closed zones (2026-12-22, the controller's tuning: the engine lets the player walk off any height, and
# from the forest, once hito 1 is open, it walked down the north slope into the closed village's slope): a row of short rock walls just
# inside the forest's north edge, 2 m over its floor (more than a jump), the descent of hito 4 carved through them at its pass (the rubble closes the cut)
def rim_along(id_, c, r, inset, h, a0, a1, seg=5.0, note="", skip=None, skip_r=0.0):
    out, pts = [], []
    steps = max(2, int(math.pi * (r[0] + r[1]) * 0.5 * math.radians(a1 - a0) / seg))
    for k in range(steps + 1):
        a = math.radians(a0 + (a1 - a0) * k / steps)
        pts.append((c[0] + (r[0] - inset) * math.cos(a), c[1] + (r[1] - inset) * math.sin(a)))
    for k, (a, b) in enumerate(zip(pts, pts[1:])):
        mid = ((a[0] + b[0]) / 2, (a[1] + b[1]) / 2)
        if skip and math.dist(mid, skip) < skip_r: continue   # (a pass's gorge: its own walls and the rubble close it)
        half = (math.dist(a, b) / 2 + 0.4, 0.7)
        out.append(rect("%s_%d" % (id_, k), (round(mid[0], 2), round(mid[1], 2)), (round(half[0], 2), half[1]), h,
                        rot=round(math.degrees(math.atan2(b[1] - a[1], b[0] - a[0])), 1), edge=0.6, corner=0.2, rough=0.2, note=note))
    return out


ZONES += rim_along("pretil_bosque", (-14, 129), (30, 16), 2.0, 17.0, 0, 180,
                   note="the forest's north rim (2 m over it): the slope of the village (hito 4) below is not walked down to but by the descent")

# ... and where the descent leaves the forest at the forest's own height (its pass), two walls along its south edge from the rubble on
# (clear of its carve: a shoulder of 0.25 m by the pass, 1.4 m from 9 m on) and one back to the rim, so the descent is reached only past the rubble
def wall(id_, a, b, h, note=""):
    mid = ((a[0] + b[0]) / 2, (a[1] + b[1]) / 2)
    return rect(id_, (round(mid[0], 2), round(mid[1], 2)), (round(math.dist(a, b) / 2 + 0.3, 2), 0.7), h,
                rot=round(math.degrees(math.atan2(b[1] - a[1], b[0] - a[0])), 1), edge=0.6, corner=0.2, rough=0.2, note=note)


def _along(o, d, n, s_, off):
    return (o[0] + d[0] * s_ + n[0] * off, o[1] + d[1] * s_ + n[1] * off)


_o = (-6.5, 143.7)
_d = (18 / math.hypot(18, 3.5), 3.5 / math.hypot(18, 3.5))
_n = (_d[1], -_d[0])
ZONES += [
    wall("pretil_bajada_0", _along(_o, _d, _n, 0.0, 2.75), _along(_o, _d, _n, 7.0, 2.75), 17.0, note="the descent's wall by the rubble"),
    wall("pretil_bajada_1", _along(_o, _d, _n, 6.5, 3.9), _along(_o, _d, _n, 17.0, 3.9), 17.0, note="the descent's wall"),
    wall("pretil_bajada_2", _along(_o, _d, _n, 17.0, 3.9), (11.5, 135.0), 17.0, note="the descent's wall back to the forest's rim"),
    wall("pretil_bajada_3", _along(_o, _d, _n, 0.0, -2.75), _along(_o, _d, _n, -6.5, -2.75), 17.0, note="the wall north of the descent's start (no drop to the slope)"),
    wall("pretil_bajada_4", _along(_o, _d, _n, -6.5, -2.75), (-13.5, 142.5), 17.0, note="the wall north of the descent's start back to the forest's rim"),
    # the ground at the forest's height runs on past its east tip, between it and the monte, to over the slope: a wall across it
    wall("pretil_monte", (13.3, 129.5), (24.5, 137.5), 17.0, note="the wall from the forest's rim to the monte: no way round the forest's east tip down to the slope"),
]
# the upland over the vega (10 m) looks down its 6 m north wall: a wall along its top, from the sea to the ridge (the vega opens with F2)
ZONES += [wall("pretil_vega", (-72.0, 56.2), (-32.5, 56.2), 12.0, note="the wall along the top of the vega's north cliff: it is not walked down to before the house's F2")]

# the passes' own walls (2026-12-22, round the rubble: the landing is 4.8 m wide and the heap 4.2, so from the path beside it the player got
# round either end into the closed zone, 14 times in 20 at house4's gorge): on each side of the heap, on its line across the path, a wall from
# just inside the heap's end (1.9 m off the path's line; the gorge's carve stops at 1.75 m) to past the landing's rim, 3 m over the path. The
# path between them is the heap's, so the paths and the automatons pass once the work opens it. The east coast's pass (house4 at the mine
# yard's wall) has a ledge of the sea cliff 6-8 m east of its path, where the coast lowers whatever stands on it over its last 2.5 m
# (island.json cliff): its wall on that side goes on to the cliff's edge and stands taller, so that what the coast leaves of it is still a face
PASS_WALL_FROM, PASS_WALL_TO, PASS_WALL_HEIGHT = 1.9, 6.5, 3.0
PASS_WALL_SIDE_A = {3: (7.4, 7.0)}   # pass index: its wall on side a (right of the way in, here the east): to (m off the path), over the path
for _k, (_h, _at, _f, _s, _n) in enumerate(PASSES):
    _dist, _ph = path_height_at(_at)
    if _dist > 3.0: continue   # (the quarry's face of hito 4: no path through it)
    _dd = (math.cos(math.radians(_f)), math.sin(math.radians(_f)))
    _nn = (_dd[1], -_dd[0])
    _a = PASS_WALL_SIDE_A.get(_k, (PASS_WALL_TO, PASS_WALL_HEIGHT))
    for _side, _sign, _to, _over in (("a", 1.0, _a[0], _a[1]), ("b", -1.0, PASS_WALL_TO, PASS_WALL_HEIGHT)):
        ZONES.append(wall("pretil_paso_%s_%d%s" % (_h, _k, _side), _along(_at, _dd, _nn, 0.0, _sign * PASS_WALL_FROM), _along(_at, _dd, _nn, 0.0, _sign * _to),
                          round(_ph + _over, 2), note="the pass of %s's wall beside its rubble: no way round the heap" % _h))

CAVES = [
    {"id": "bocamina", "at": [40.0, 121.6], "height": 12.0, "facing": -90, "opens": "house4", "resource": "ore",
     "note": "the mine's mouth in the monte's south face over the yard (v3 9: the grid of tunnels under the monte opens behind it)"},
]


def island():
    return {
        "_doc": "La isla que se hace sola, map v3 (documentation/01_diseno/incremental_isla/v3/mapa-isla-v3.md; decisiones-2026-12-22.md): the island x2.9 of the one played (6.692 -> 19.567 m2), still a climb by terraces with the product going down. Generated by Incremental/tools/phase1_models/build.py from isla_v3.py: edit that, not this file. Coordinates [x, y] in metres, y toward the far coast; the engine's world is X = x, Z = -y. Heights in metres over the sea.",
        "seed": 1,
        "size": 230.0,
        "center": [-4.5, 92.0],
        "resolution": 461,
        "seaLevel": 0.0,
        "seaFloor": -7.0,
        "_coast": "the island's outline (plan, mapa_isla_v3.py COAST); coastWander: metres the line wanders; cliff: metres over which a cliff coast falls into the sea (the beaches of the zones with beach: true fall over beachWidth)",
        "coast": [list(c) for c in COAST],
        "coastWander": 1.5,
        "cliff": 2.5,
        "beachWidth": 6.0,
        "ground": {"_doc": "the ground's material layers (engine SurfaceLayer), flat colours for the whitebox", "sandRise": 1.1, "rockSlope": 0.3, "rockPatches": 0.12,
                   "tint": {"sand": [1.1, 1.17, 1.3], "dry": [1.16, 1.02, 1.1], "grass": [1.12, 0.9, 1.0], "rock": [1.55, 1.48, 1.25], "path": [1.12, 0.94, 0.7]}},
        "sea": {"_doc": "the sea's look (engine WaterParams of the sea)", "shallow": [0.028, 0.392, 0.352], "deep": [0.007, 0.117, 0.254], "clarity": 1.8},
        "_zones": "the zones: an ellipse is a shelf (centre, radii, rot); every point of the island belongs to the shelf it lies deepest in, and where two meet the step spans the narrower edge (<= 2 m: a cliff). height2 makes it a slope along axis (degrees from +x toward +y). shape rect: a terrace laid over the shelves, a rounded rectangle (half sizes, corner) with a wall edge metres wide; rough: how much of the ground's unevenness it keeps. opens: the hito (economy.json) whose work opens it. island: land of its own outside the coast. shoal (beaches): how much shallow sand lies off its shore",
        "zones": ZONES,
        "_paths": "the walked routes, each a polyline of [x, y, height] at an even grade, carved into the ground width metres wide (map v3: main paths 3.5-4, branches 2.5-3) with a shoulder; the grade at most maxGrade measured on the ground every half metre (incremental_data). opens: the hito whose pass closes it (only a note: the rubble closes it)",
        "pathWidth": 3.0,
        "pathShoulder": 1.4,
        "maxGrade": 0.2,
        "paths": PATHS,
        "_stream": "the stream (v3 10): born in the forest, down past the water saw's fall beside the sawmill, between the house and the vega, out on the west beach. A channel carved into the ground (a ford where a path crosses it); its water is phase 2",
        "stream": {"width": 1.6, "depth": 0.7, "points": [list(p) for p in STREAM]},
        "_flume": "the log flume's line (it replaces hands.json flume.line: the geography is the island's): from its mouth's spout in the forest along the stream down to the water saw",
        "flume": {"line": [list(p) for p in FLUME_LINE]},
        "_chutes": "the chutes that run to another zone (mapa-isla-v3.md 5, the draft's CHUTES): by their mouth's element, plan points from the mouth down to the dock. T2 goes down the west of the house between its wall and the stream; T3 from the quarry's south wall to the dock. Where they cross a path they pass over it on a bridge",
        "chutes": {"plank_chute": [list(p) for p in T2_LINE], "stone_chute": [list(p) for p in T3_LINE]},
        "_caves": "the cave mouths, closed until their hito: one in v3, the mine's (v3 9). facing: degrees the mouth looks toward, from +x toward +y (-90 = toward the cove)",
        "caves": CAVES,
        "_passes": "where each hito's work stands: the pass it opens, closed by rubble until bought, its pillar beside the first. Each where its path crosses the closed zone's wall. steps: the log steps its work lays along the path",
        "passes": [dict({"id": h, "at": list(at), "facing": f}, **({"steps": s, "stepSpacing": 0.75} if s else {}), note=n) for h, at, f, s, n in PASSES],
        "spawn": {"x": 3.0, "y": 7.0, "yaw": 0.0, "_doc": "on the cove's sand behind the dock; yaw 0 looks up the island (+y): the house ahead, the sawmill up left, the quarry right"},
        "showroom": [20.0, 60.0],
    }


ISLAND = island()

# ---------------------------------------------------------------- the marker pieces of the new works (primitives, phase 1 style)
# The house (economia-progresion-v3 7.1): F0 broken walls without a roof and a straw bed; F1 a roof of planks and loose tiles, a new door;
# F2 stone walls, the chimney smoking; F3 a big shed against it and a weathervane; F4 the dug cellar and the carpenter's bench; F5 a first
# floor with its balcony. Its body is 8 x 6.5 m on the west of a 12 x 10 m plot (the shed of F3 fills the east), front toward +Z.
HB = -1.5   # the body's centre in x
MODELS = {
    "inc_house_ruin": M("F0, the ruined house: limestone walls broken off at uneven heights round an 8 x 6.5 m body, no roof, rubble, a fallen beam inside (the straw pallet is furniture: house_furniture.py).", [
        P("Back Wall", "box", "inc_limestone", (HB, 0.8, -3.0), (8.0, 1.6, 0.5)),
        P("Gable Stub", "box", "inc_limestone", (HB - 1.6, 2.2, -3.0), (3.6, 1.2, 0.5)),
        P("Left Wall", "box", "inc_limestone", (HB - 3.75, 1.1, 0.0), (0.5, 2.2, 6.5)),
        P("Right Wall", "box", "inc_limestone", (HB + 3.75, 0.35, -1.1), (0.5, 0.7, 4.3)),
        P("Front Wall", "box", "inc_limestone", (HB - 2.2, 0.7, 3.0), (3.6, 1.4, 0.5)),
        P("Front Stub", "box", "inc_limestone", (HB + 2.9, 0.3, 3.0), (1.6, 0.6, 0.5)),
        P("Rubble", "blob", "inc_stone_grey", (HB + 3.9, 0.25, 1.6), (1.3, 0.5, 1.1), count=3, layout="scatter", radius=1.4, detail=1, rough=0.35),
        P("Fallen Beam", "cylinder", "inc_pine_bark", (HB + 1.0, 0.15, 0.6), (0.24, 4.2, 0.22), (0, 30, 84), sides=6),
    ]),
    # F1 and F2's walls are Blender models (2026-12-22, models/inc_house_walls_*.py with inchouse.py): the same wall boxes and doorways as
    # the primitives they replace (colliders.json copies them), dressed with blocks, whitewash in tones, a zocalo, quoins and an open door
    "inc_house_walls_patched": M("F1 (Blender model): the broken walls built up again: limestone blocks in courses with old whitewash on the back and sides to 1.6 m and boards on top to 2.6 m, the front left of the door stone to 2.6 m with the bedroom window, a lintel beam, the new blue door open inward.", [
        K("Walls", "inc_house_walls_patched", "inc_limestone"),
    ]),
    "inc_house_roof_planks": M("F1: a roof of planks on a ridge beam with loose tiles laid on it.", [
        P("Slope", "box", "inc_wood", (HB, 3.35, -1.75), (8.6, 0.12, 3.9), (-24, 0, 0)),
        P("Slope Front", "box", "inc_wood", (HB, 3.35, 1.75), (8.6, 0.12, 3.9), (24, 0, 0)),
        P("Ridge", "cylinder", "inc_pine_bark", (HB - 4.3, 4.15, 0.0), (0.2, 8.6, 0.2), (0, 0, -90), sides=6),
        P("Loose Tile", "box", "inc_terracotta", (HB, 3.3, 1.9), (0.5, 0.06, 0.4), (24, 0, 0), count=5, layout="scatter", radius=2.6),
    ]),
    "inc_house_walls_stone": M("F2 (Blender model): whitewashed stone walls of 2.8 m in several tones of lime, a zocalo of limestone blocks, quoins, a limestone doorway with the double blue door open inward, the kitchen window shuttered and the bedroom window bare (for furn_shutters), a floor of terracotta tiles inside.", [
        K("Walls", "inc_house_walls_stone", "inc_lime"),
    ]),
    "inc_house_roof_tiles": M("F2: a roof of barrel tiles over the stone walls.", [
        P("Slope", "box", "inc_terracotta", (HB, 3.6, -1.75), (8.8, 0.16, 3.95), (-24, 0, 0)),
        P("Slope Front", "box", "inc_terracotta", (HB, 3.6, 1.75), (8.8, 0.16, 3.95), (24, 0, 0)),
        P("Ridge", "box", "inc_terracotta", (HB, 4.42, 0.0), (8.9, 0.22, 0.32)),
    ]),
    "inc_house_chimney": M("F2: the kitchen's chimney on the west gable, its cap, a curl of smoke breathing over it.", [
        P("Stack", "box", "inc_lime", (HB - 3.2, 2.7, -1.0), (0.8, 5.4, 0.8)),   # whitewashed: inside the room the limestone's grain read as a cloudy sky (the lead, 2026-12-22)
        P("Cap", "box", "inc_terracotta", (HB - 3.2, 5.5, -1.0), (1.0, 0.18, 1.0)),
    ]),
    "inc_house_smoke": M("the chimney's smoke: a pale puff that breathes (its pivot at its foot).", [
        P("Puff", "blob", "inc_lime", (0, 0.3, 0), (0.45, 0.6, 0.45), detail=1, rough=0.3),
    ]),
    "inc_house_annex": M("F3: the big shed against the east wall: four posts, a lean-to roof of planks, a back of boards; a weathervane on the ridge.", [
        P("Post", "box", "inc_pine_bark", (4.6, 1.3, -2.8), (0.22, 2.6, 0.22), count=2, layout="row", spacing=2.6),
        P("Post Front", "box", "inc_pine_bark", (4.6, 1.1, 2.8), (0.22, 2.2, 0.22), count=2, layout="row", spacing=2.6),
        P("Roof", "box", "inc_wood", (4.6, 2.55, 0.0), (3.2, 0.1, 6.2), (-4, 0, 0)),
        P("Back Boards", "box", "inc_wood", (4.6, 1.2, -2.95), (3.0, 2.4, 0.1)),
        P("Floor", "box", "inc_wood", (4.22, 0.015, 0.0), (3.56, 0.03, 5.8)),   # a board floor of its own (the lead, 2026-12-22): walked over, no collider; from the house's east wall (x 2.44, its face 2.5) to the plot's edge (6.0, by the outer posts): no strip of meadow between them
        P("Vane Pole", "cylinder", "inc_pine_bark", (HB + 2.6, 4.3, 0.0), (0.05, 1.0, 0.05), sides=6),
        P("Vane Arrow", "box", "inc_pine_bark", (HB + 2.6, 5.2, 0.0), (0.7, 0.05, 0.12)),
    ]),
    "inc_house_cellar": M("F4: the dug cellar's hatch of boards in a stone kerb in front of the house, and the carpenter's bench under the shed.", [
        P("Kerb", "box", "inc_limestone", (HB - 2.6, 0.12, 4.3), (1.8, 0.24, 1.4)),
        P("Hatch", "box", "inc_wood", (HB - 2.6, 0.27, 4.3), (1.4, 0.06, 1.0), (-8, 0, 0)),
        P("Bench", "box", "inc_wood", (4.6, 0.85, -1.4), (2.2, 0.12, 0.8)),
        P("Bench Leg", "box", "inc_pine_bark", (4.6, 0.4, -1.4), (0.1, 0.8, 0.7), count=2, layout="row", spacing=1.9),
    ]),
    "inc_house_upper": M("F5: the first floor of whitewashed walls over the stone ones, a wooden balcony on the front with its rail.", [
        P("Upper Back", "box", "inc_lime", (HB, 3.9, -3.0), (8.0, 2.2, 0.4)),
        P("Upper Left", "box", "inc_lime", (HB - 3.75, 3.9, 0.0), (0.4, 2.2, 6.5)),
        P("Upper Right", "box", "inc_lime", (HB + 3.75, 3.9, 0.0), (0.4, 2.2, 6.5)),
        P("Upper Front", "box", "inc_lime", (HB, 3.9, 3.0), (8.0, 2.2, 0.4)),
        P("Balcony Door", "box", "inc_shutter", (HB + 0.85, 3.75, 3.22), (1.0, 1.9, 0.06)),
        P("Balcony", "box", "inc_wood", (HB + 0.85, 2.85, 3.75), (3.0, 0.12, 1.1)),
        P("Balcony Rail", "box", "inc_wood", (HB + 0.85, 3.4, 4.25), (3.0, 0.08, 0.08)),
        P("Balcony Post", "box", "inc_pine_bark", (HB + 0.85, 3.15, 4.25), (0.07, 0.55, 0.07), count=3, layout="row", spacing=1.45),
    ]),
    "inc_bed": M("the bed of the house: a frame of boards on short legs, a straw mattress under a lime sheet, a pillow. 1 x 2.1 m.", [
        P("Frame", "box", "inc_wood", (0, 0.22, 0), (1.0, 0.16, 2.1)),
        P("Leg", "box", "inc_pine_bark", (0, 0.07, 0.95), (0.9, 0.14, 0.08), count=1),
        P("Leg Back", "box", "inc_pine_bark", (0, 0.07, -0.95), (0.9, 0.14, 0.08)),
        P("Mattress", "box", "inc_dry_grass", (0, 0.36, 0.05), (0.9, 0.12, 1.9)),
        P("Sheet", "box", "inc_lime", (0, 0.43, 0.3), (0.94, 0.04, 1.3)),
        P("Pillow", "box", "inc_lime", (0, 0.47, -0.72), (0.7, 0.1, 0.35)),
        P("Head", "box", "inc_wood", (0, 0.55, -1.03), (1.0, 0.7, 0.06)),
    ]),
    "inc_bot_station": M("the automatons' station (v3 8): a limestone floor under a roof of tiles on four posts, three chargers (an iron post with a copper coil and a bench to stand on) and the workshop's sign. 6 x 4 m.", [
        P("Floor", "box", "inc_limestone", (0, 0.1, 0), (6.0, 0.2, 4.0)),
        P("Post", "box", "inc_pine_bark", (0, 1.3, -1.8), (0.2, 2.6, 0.2), count=2, layout="row", spacing=5.6),
        P("Post Front", "box", "inc_pine_bark", (0, 1.2, 1.8), (0.2, 2.4, 0.2), count=2, layout="row", spacing=5.6),
        P("Roof", "box", "inc_terracotta", (0, 2.6, 0), (6.4, 0.14, 4.4), (-5, 0, 0)),
        P("Charger", "cylinder", "inc_iron", (0, 0.2, -1.2), (0.16, 1.5, 0.16), sides=6, count=3, layout="row", spacing=1.8),
        P("Coil", "cylinder", "inc_copper", (0, 1.3, -1.2), (0.36, 0.3, 0.36), sides=8, count=3, layout="row", spacing=1.8),
        P("Stand", "box", "inc_wood", (0, 0.3, -0.5), (0.8, 0.2, 0.8), count=3, layout="row", spacing=1.8),
        P("Sign", "box", "inc_wood", (0, 2.1, 2.05), (1.6, 0.5, 0.08)),
    ]),
    "inc_bot_post": M("a small charger by a trade's work (Blender model; the director 2026-12-22; economy.json bots posts): a limestone plinth whose skirt runs under the ground, a slab floor, four log posts under a gable roof of barrel tiles, three chargers (an iron post, a copper coil) behind three low stands. 3.2 x 2 m.", [
        K("Post", "inc_bot_post", "inc_limestone"),
    ]),
    "inc_plank_hopper": M("the mouth of T2 (the plank chute): a hopper of boards on a frame with a short stack of planks waiting beside it.", [
        P("Frame", "box", "inc_pine_bark", (0, 0.45, 0), (1.6, 0.9, 1.2)),
        P("Hopper", "box", "inc_wood", (0, 1.05, 0.1), (1.8, 0.35, 1.4), (-10, 0, 0)),
        P("Planks", "box", "inc_wood", (-0.5, 1.28, 0.0), (1.4, 0.18, 0.3), count=2, layout="row", spacing=0.4),
    ]),
    "inc_stone_hopper": M("the mouth of T3 (the stone chute): a limestone hopper on a dry-stone base, a few stones in it.", [
        P("Base", "box", "inc_limestone", (0, 0.4, 0), (1.6, 0.8, 1.2)),
        P("Hopper", "box", "inc_stone_grey", (0, 1.0, 0.1), (1.8, 0.4, 1.4), (-10, 0, 0)),
        P("Stone", "blob", "inc_limestone", (0, 1.25, 0.0), (0.4, 0.3, 0.4), count=3, layout="scatter", radius=0.5, detail=1, rough=0.3),
    ]),
    "inc_ore_hopper_t4": M("the mouth of T4 (the mine's chute): an iron-bound hopper over a cart's rails, ore in it.", [
        P("Base", "box", "inc_pine_bark", (0, 0.45, 0), (1.6, 0.9, 1.2)),
        P("Hopper", "box", "inc_iron", (0, 1.05, 0.1), (1.8, 0.35, 1.4), (-10, 0, 0)),
        P("Ore", "blob", "inc_copper", (0, 1.28, 0.0), (0.5, 0.3, 0.5), count=2, layout="scatter", radius=0.4, detail=1, rough=0.3),
    ]),
    "inc_garden_bed": M("a raised garden bed of the vega (v3 7.2): a frame of boards round tilled earth in three furrows, bare (the crop growing on it is drawn apart: inc_crop_*). 2.4 x 1.2 m.", [
        P("Frame", "box", "inc_wood", (0, 0.15, 0), (2.4, 0.3, 1.2)),
        P("Earth", "box", "inc_tilled", (0, 0.3, 0), (2.2, 0.04, 1.0)),
        P("Furrow Back", "box", "inc_earth", (0, 0.33, -0.3), (2.1, 0.03, 0.16)),
        P("Furrow Mid", "box", "inc_earth", (0, 0.33, 0.0), (2.1, 0.03, 0.16)),
        P("Furrow Front", "box", "inc_earth", (0, 0.33, 0.3), (2.1, 0.03, 0.16)),
    ]),
}

# The garden's crops (hands.json garden; economia-progresion-v3.md 7.2): each crop's three looks on a bed (its own frame: the earth's top at
# 0.32 m, three furrows along X at z -0.3, 0 and 0.3, four plants each) and the piece harvested (carried, sold, eaten). Placeholders: art
# replaces them keeping the ids (inc_crop_<crop>_<sprout|bush|ripe>, inc_veg_<crop>).
def furrows(name, shape, material, y, size, **kw):
    return [P(f"{name} {k}", shape, material, (0, y, z), size, count=4, layout="row", spacing=0.5, **kw) for k, z in (("Back", -0.3), ("Mid", 0.0), ("Front", 0.3))]

SOFT = dict(detail=1, rough=0.2)
GARDEN_MODELS = {
    # the tomato (walk): sprouts, a staked bush, red fruit on it
    "inc_crop_tomato_sprout": M("tomato, sprouted: four small seedlings a furrow.", furrows("Seedling", "blob", "inc_olive", 0.38, (0.14, 0.12, 0.14), **SOFT)),
    "inc_crop_tomato_bush": M("tomato, the bush: a cane each plant and a leafy bush round it.",
                              furrows("Cane", "box", "inc_wood", 0.62, (0.03, 0.6, 0.03)) + furrows("Bush", "blob", "inc_pine_crown", 0.56, (0.2, 0.36, 0.18), **SOFT)),
    "inc_crop_tomato_ripe": M("tomato, ripe: the bush, grown over its cane, hung with red tomatoes.",
                              furrows("Bush", "blob", "inc_pine_crown", 0.58, (0.2, 0.38, 0.18), **SOFT) +
                              [P("Fruit " + k, "blob", "inc_tomato", (0.04, 0.5, z + 0.19), (0.11, 0.1, 0.11), count=4, layout="row", spacing=0.5, **SOFT) for k, z in (("Back", -0.3), ("Mid", 0.0), ("Front", 0.3))] +
                              [P("Fruit High " + k, "blob", "inc_tomato", (-0.12, 0.74, z - 0.16), (0.1, 0.09, 0.1), count=4, layout="row", spacing=0.5, **SOFT) for k, z in (("Back", -0.3), ("Mid", 0.0), ("Front", 0.3))]),
    # the potato (load): sprouts, a low wide plant, the plant yellowing and the potatoes dug out on the earth
    "inc_crop_potato_sprout": M("potato, sprouted: four low shoots a furrow.", furrows("Shoot", "blob", "inc_olive", 0.36, (0.16, 0.09, 0.16), **SOFT)),
    "inc_crop_potato_bush": M("potato, the plant: low, wide, dark green mounds along the furrows.", furrows("Plant", "blob", "inc_pine_crown", 0.42, (0.42, 0.22, 0.34), **SOFT)),
    "inc_crop_potato_ripe": M("potato, ripe: the plants gone yellow and the potatoes turned up on the earth.",
                              furrows("Plant", "blob", "inc_dry_grass", 0.4, (0.38, 0.17, 0.3), **SOFT) +
                              [P("Potato " + k, "blob", "inc_clay", (0.2, 0.37, z + 0.12), (0.13, 0.09, 0.1), count=4, layout="row", spacing=0.5, **SOFT) for k, z in (("Back", -0.3), ("Mid", 0.0), ("Front", 0.3))]),
    # the broad bean (damage): sprouts, tall upright plants, pale pods hanging off them
    "inc_crop_bean_sprout": M("broad bean, sprouted: four upright shoots a furrow.", furrows("Shoot", "blob", "inc_olive", 0.4, (0.1, 0.17, 0.1), **SOFT)),
    "inc_crop_bean_bush": M("broad bean, the plant: tall narrow upright stems in their leaves.", furrows("Plant", "blob", "inc_pine_crown", 0.66, (0.2, 0.66, 0.18), **SOFT)),
    "inc_crop_bean_ripe": M("broad bean, ripe: the tall plants hung with fat pale green pods.",
                            furrows("Plant", "blob", "inc_pine_crown", 0.66, (0.2, 0.66, 0.18), **SOFT) +
                            [P("Pod " + k, "blob", "inc_bean_pod", (0.11, 0.62, z + 0.09), (0.09, 0.26, 0.09), (0, 0, 22), count=4, layout="row", spacing=0.5, **SOFT) for k, z in (("Back", -0.3), ("Mid", 0.0), ("Front", 0.3))] +
                            [P("Pod Low " + k, "blob", "inc_bean_pod", (-0.1, 0.5, z - 0.08), (0.09, 0.24, 0.09), (0, 0, -20), count=4, layout="row", spacing=0.5, **SOFT) for k, z in (("Back", -0.3), ("Mid", 0.0), ("Front", 0.3))]),
    # the pieces harvested: what the hand holds, the HUD and the stock show
    "inc_veg_tomato": M("a tomato: a red round fruit with its green calyx.", [
        P("Fruit", "blob", "inc_tomato", (0, 0.06, 0), (0.12, 0.1, 0.12), **SOFT),
        P("Calyx", "blob", "inc_pine_crown", (0, 0.115, 0), (0.06, 0.02, 0.06), detail=1, rough=0.4),
    ]),
    "inc_veg_potato": M("a potato: a lumpy brown tuber.", [P("Tuber", "blob", "inc_clay", (0, 0.045, 0), (0.13, 0.09, 0.1), detail=1, rough=0.35)]),
    "inc_veg_bean": M("a broad bean pod: long, fat, pale green.", [P("Pod", "blob", "inc_bean_pod", (0, 0.035, 0), (0.2, 0.06, 0.07), **SOFT)]),
}
MODELS.update(GARDEN_MODELS)

SMOKE = {"type": "breathe", "axis": [0, 1, 0], "amplitude": 0.25, "period": 3.2}
HOUSE_F2 = [part("inc_house_walls_stone"), part("inc_house_roof_tiles"), part("inc_house_chimney"), part("inc_house_smoke", (HB - 3.2, 5.6, -1.0), motion=SMOKE)]
UP = (0, 2.3, 0)   # F5: the roof and the chimney go up a floor
ELEMENTS = {
    "house_f0": E("building", [12.0, 10.0], 2.8, [part("inc_house_ruin")], obstacle=3.5, big=True,
                  note="the player's house in ruins (economia-progresion-v3 7.1 F0), seen from the start: rebuilt in phases on the same plot"),
    "house_f1": E("building", [12.0, 10.0], 4.1, [part("inc_house_walls_patched"), part("inc_house_roof_planks")], obstacle=3.5, big=True, site=True,
                  note="F1 the roof: planks and loose tiles, a new door"),
    "house_f2": E("building", [12.0, 10.0], 5.6, HOUSE_F2, obstacle=3.5, big=True, site=True,
                  note="F2 walls and kitchen: stone walls, the chimney smoking"),
    "house_f3": E("building", [12.0, 10.0], 5.6, HOUSE_F2 + [part("inc_house_annex")], obstacle=3.5, big=True, site=True,
                  note="F3 the workshop: the big shed against it, a weathervane"),
    "house_f4": E("building", [12.0, 10.0], 5.6, HOUSE_F2 + [part("inc_house_annex"), part("inc_house_cellar")], obstacle=3.5, big=True, site=True,
                  note="F4 cellar and carpentry: the dug cellar, the carpenter's bench"),
    "house_f5": E("building", [12.0, 10.0], 7.9, [part("inc_house_walls_stone"), part("inc_house_upper"), part("inc_house_roof_tiles", UP), part("inc_house_chimney", UP),
                                                  part("inc_house_smoke", (HB - 3.2, 7.9, -1.0), motion=SMOKE), part("inc_house_annex"), part("inc_house_cellar")], obstacle=3.5, big=True, site=True,
                  note="F5 the first floor with its balcony"),
    "bed": E("prop", [1.0, 2.1], 0.6, [part("inc_bed")], site=True, note="the bed inside the house: sleeping closes the day (decisiones 2026-12-22 9)"),
    "bot_station": E("building", [6.0, 4.0], 2.7, [part("inc_bot_station")], obstacle=1.6, big=True, site=True,
                     note="the automatons' station in the middle of the island: they buy their trades and recharge only here (decisiones 2026-12-22 5)"),
    "bot_post": E("building", [3.2, 2.0], 2.4, [part("inc_bot_post")], obstacle=0.9, site=True,
                  note="a small charger by a trade's work, bought in the Automation tab (economy.json bots posts): the bots of its trades charge there"),
    "plank_chute": E("station", [2.0, 1.6], 1.4, [part("inc_plank_hopper")], obstacle=0.6, site=True,
                     note="T2's mouth at the sawmill: the planks go down to the dock and are sold there (v3 5)"),
    "stone_chute": E("station", [2.0, 1.6], 1.4, [part("inc_stone_hopper")], obstacle=0.6, site=True,
                     note="T3's mouth at the quarry: the stone goes down to the dock (v3 5)"),
    "mine_chute": E("station", [2.0, 1.6], 1.4, [part("inc_ore_hopper_t4")], obstacle=0.6, site=True,
                    note="T4's mouth at the mine yard: ore and ingots go down to the quarry, then by T3 to the dock (v3 5)"),
    "sawmill_stall": E("prop", [2.4, 2.0], 2.4, [part("inc_sale_stall")], obstacle=0.9, site=True,
                       note="the sawmill's own sale stall, opened with T2: the planks sold from up here (v3 5)"),
    "stone_bench": E("station", [2.6, 1.4], 1.6, [part("inc_workbench"), part("inc_block", (-0.1, 0.9, 0.0), (0, 8, 0)), part("inc_block", (1.5, 0.0, 0.1), (0, 82, 0)),
                     part("inc_block", (1.52, 0.5, 0.05), (0, 95, 0)), part("inc_block", (-1.45, 0.0, 0.3), (0, 20, 0))], obstacle=0.8, site=True,
                     note="the stone path's bench by the quarry: a block on the banker, the pick against it, the dressed blocks beside (hands.json recipes)"),
    "bot_workshop": E("station", [2.8, 2.0], 1.9, [part("inc_furn_carpenter"), part("inc_furn_tool_rack", (0.0, 0.0, -0.9))], obstacle=1.0, site=True,
                      note="the automatons' path: the bench where they are put together, its tools behind"),
    "garden_bed": E("prop", [2.4, 1.2], 0.45, [part("inc_garden_bed")], site=True, note="a garden bed of the vega (the house's F2 opens four, decisiones 2026-12-22 3)"),
}

# ---------------------------------------------------------------- the layout
def scatter(element, zone, center, radii, count, scale, seed, avoid=(), clear=3.0, spacing=2.6, inside=None):
    # a deterministic scatter inside an ellipse, away from the given points (the paths, the works) and from each other
    out, rng, tries = [], seed, 0
    while len(out) < count and tries < count * 80:
        tries += 1
        rng = (rng * 1103515245 + 12345) % (2 ** 31)
        a = (rng % 10000) / 10000.0 * 2 * math.pi
        rng = (rng * 1103515245 + 12345) % (2 ** 31)
        r = math.sqrt((rng % 10000) / 10000.0) * 0.9
        x, y = center[0] + radii[0] * r * math.cos(a), center[1] + radii[1] * r * math.sin(a)
        if inside and not inside(x, y):
            continue
        if any(math.hypot(x - ax, y - ay) < clear for ax, ay in avoid):
            continue
        if any(math.hypot(x - o[2], y - o[3]) < spacing for o in out):
            continue
        rng = (rng * 1103515245 + 12345) % (2 ** 31)
        s = scale[0] + (scale[1] - scale[0]) * ((rng % 1000) / 1000.0)
        out.append((element, zone, round(x, 1), round(y, 1), (rng % 360) - 180, round(s, 2)))
    return out


def along(points, step=1.0):
    out = []
    for (ax, ay), (bx, by) in zip(points, points[1:]):
        n = max(1, int(math.hypot(bx - ax, by - ay) / step))
        out += [(ax + (bx - ax) * k / n, ay + (by - ay) * k / n) for k in range(n + 1)]
    return out


def path_pts(id_):
    return [(p[0], p[1]) for p in next(p for p in PATHS if p["id"] == id_)["points"]]


ALL_PATHS = sum((along(path_pts(p["id"])) for p in PATHS), [])
STREAM_PTS = along(STREAM)

# T1: the log chute from the pines' south edge down to the log pile in the sawmill's east corner (one straight line)
T1_MOUTH = (10.0, 90.0)
LOG_PILE = (1.3, 79.4)
T1_FACING = facing_of(T1_MOUTH, LOG_PILE)

LAYOUT_V3 = [
    # 1 the cove: the dock in the middle of the bay, the sell box and its stall at its root, the boat on the sand, the beach's crates
    ("dock", "cala", 4.0, 3.0, 180, 1.0),
    ("sell_box", "cala", 0.0, 5.6, -90, 1.0),
    ("sale_stall", "cala", -2.0, 7.6, -90, 1.15),
    ("boat", "cala", -9.0, 3.2, 20, 1.0),
    ("crates", "cala", -3.6, 6.8, 30, 1.0), ("barrels", "cala", 9.0, 5.6, 0, 1.0), ("log_stack", "cala", -12.0, 9.6, 0, 1.0),  # off the west beach path (it stood on it: solid since 2026-12-22)
    ("rock", "cala", -26.0, 9.0, 20, 1.0), ("rock", "cala", 20.0, 3.5, 80, 0.8),
    # density pass (decisiones 2026-12-22 19): stone to strike by the box, along the path down from the quarry, the first minute's loop
    ("stone_rock", "cala", 13.0, 8.0, 30, 0.9), ("stone_rock", "cala", 21.0, 11.0, 0, 1.0), ("stone_rock", "cala", 27.0, 11.5, 60, 0.9),
    ("stone_rock", "cala", -7.5, 10.5, -30, 0.85),
    # 2 the house: the ruin on its plot at the back west of the terrace (its phases on the same spot), the bed inside, the yard of arrivals
    # by the east gate, room to grow on the west
    ("house_f0", "casa", -11.0, 35.0, -90, 1.0),
    ("house_f1", "casa", -11.0, 35.0, -90, 1.0), ("house_f2", "casa", -11.0, 35.0, -90, 1.0), ("house_f3", "casa", -11.0, 35.0, -90, 1.0),
    ("house_f4", "casa", -11.0, 35.0, -90, 1.0), ("house_f5", "casa", -11.0, 35.0, -90, 1.0),
    ("bed", "casa", -14.6, 37.2, 0, 1.0),
    ("dirt_patch", "casa", 1.0, 32.0, 0, 0.8),
    ("barrels", "casa", 4.4, 38.6, 0, 1.0), ("crates", "casa", -2.4, 40.4, 0, 1.0), ("wheelbarrow", "casa", 1.6, 27.4, 30, 1.0),
    ("log_stack", "casa", -19.4, 25.6, 90, 0.8),
    ("stone_rock", "casa", -8.0, 24.0, 10, 0.9),   # density pass: a boulder by the stairs to the cove (the house's next useful thing)
    ("stone_wall", "casa", 4.0, 24.5, 0, 1.0), ("stone_wall", "casa", -21.0, 30.0, 90, 1.0),   # (off the line from the sand to the ruin)
    # 3 the quarry (east): boulders, the shed, the paving, rails and a cart, the face of rocks on the north and east, the mouth of T3 by
    # its south wall
    ("stone_rock", "cantera", 44.0, 28.0, 20, 1.0), ("stone_rock", "cantera", 48.5, 24.0, 70, 1.1), ("stone_rock", "cantera", 35.5, 17.0, 0, 0.9),
    ("stone_rock", "cantera", 49.0, 29.5, 40, 1.0), ("stone_rock", "cantera", 43.0, 18.5, 0, 1.0),   # (density pass: two by the exit to the dock)
    ("rock_mound", "cantera", 51.0, 31.0, 30, 0.6), ("rock_mound", "cantera", 36.5, 31.2, -40, 0.55),
    ("cobbles", "cantera", 36.0, 20.0, 0, 0.9), ("work_shed", "cantera", 31.5, 25.0, 90, 0.8),
    ("rails", "cantera", 46.0, 15.6, 90, 0.7), ("mine_cart", "cantera", 48.0, 15.6, 90, 1.0), ("barrels", "cantera", 30.0, 29.6, 0, 1.0),
    ("stone_chute", "cantera", 31.0, 15.0, facing_of(T3_LINE[0], T3_LINE[1]), 1.0), ("stone_bench", "cantera", 30.5, 19.0, 0, 1.0),
    # 4 the sawmill (up west): the workbench and the saw bench under the big shed by the east edge, the planer under the small one, the log
    # pile at the end of T1, the plank pile, the mouth of T2 and the sawmill's stall by the west corner
    ("log_pile", "serreria", LOG_PILE[0], LOG_PILE[1], -90, 1.0, 0.0),
    ("work_shed", "serreria", 0.5, 71.5, -90, 1.2),
    ("workbench", "serreria", -0.8, 71.5, -90, 1.0),
    ("better_saw_bench", "serreria", 2.0, 71.5, -90, 1.0),
    ("work_shed", "serreria", -9.0, 79.5, 180, 0.85),
    ("planer", "serreria", -9.2, 79.5, 180, 1.0),
    ("plank_pile", "serreria", -4.0, 67.0, -90, 1.0, 0.0),
    ("plank_stack", "serreria", -11.5, 67.0, 90, 1.0), ("log_stack", "serreria", 4.6, 82.5, 0, 0.8), ("barrels", "serreria", -15.0, 82.0, 0, 1.0),
    ("plank_chute", "serreria", -18.6, 65.0, facing_of(T2_LINE[0], T2_LINE[1]), 1.0),
    ("sawmill_stall", "serreria", -14.0, 65.4, -90, 1.0),
    # 5 the pines: T1's mouth on their south edge
    ("log_chute", "pinar", T1_MOUTH[0], T1_MOUTH[1], T1_FACING, 1.0),
    # 6 the water saw on the stream's fall beside the sawmill
    ("water_saw", "salto", WATER_SAW[0], WATER_SAW[1], 0, 1.0),
    # 7 the automatons' station in the middle (its terrace's north half; the south half is the queue)
    ("bot_station", "estacion", 20.0, 63.0, -90, 1.0),  ("bot_workshop", "estacion", 15.5, 57.0, 0, 1.0),
    ("crates", "estacion", 28.0, 64.0, 0, 1.0), ("barrels", "estacion", 12.0, 55.0, 0, 1.0),
    # the small chargers by the works (the director 2026-12-22; economy.json bots posts): stakes until bought. In the quarry among its rocks,
    # on the pinar's east flat by the pines, in the forest by hito 1's pass (flat ground, 3 m clear of every other element)
    ("bot_post", "cantera", 44.0, 24.0, -90, 1.0), ("bot_post", "pinar", 24.5, 88.5, -90, 1.0), ("bot_post", "bosque", -9.5, 127.0, -90, 1.0),
    # 8 the forest: the log flume's mouth on the stream's east bank, its spout down the stream
    ("flume_mouth", "bosque", FLUME_MOUTH[0], FLUME_MOUTH[1], facing_of(FLUME_LINE[0], FLUME_LINE[1]), 1.0),
    # 9 the vega: the four garden beds by the stream, the clay on the bank, olives
    ("garden_bed", "vega", -46.0, 44.0, 0, 1.0), ("garden_bed", "vega", -46.0, 40.0, 0, 1.0),
    ("garden_bed", "vega", -46.0, 36.0, 0, 1.0), ("garden_bed", "vega", -46.0, 32.0, 0, 1.0),
    ("clay_pit", "vega", -43.5, 49.5, -20, 0.75),
    ("olive", "vega", -58.0, 48.0, 0, 1.0), ("olive", "vega", -60.0, 36.0, 0, 1.1), ("olive", "vega", -55.0, 30.0, 0, 0.9), ("olive", "vega", -55.0, 42.0, 0, 1.0),
    # 10 the mine yard: cobbles, rails out of the mouth, a cart, the mouth of T4 by its east edge
    ("cobbles", "mina", 42.0, 113.0, 0, 1.0), ("rails", "mina", 40.0, 116.5, 0, 0.7), ("mine_cart", "mina", 41.5, 112.0, 0, 1.0),
    ("mine_chute", "mina", 54.0, 108.0, facing_of((52, 106), (57, 84)), 1.0),
    ("rock_mound", "mina", 36.5, 120.5, 0, 0.6), ("rock_mound", "mina", 44.0, 121.2, 30, 0.5),
    # 11 the village: seven plots of fallen houses along its street, the square with the well and an old olive
    ("ruin_house", "pueblo", -22.0, 170.0, -90, 1.0), ("ruin_house", "pueblo", -15.0, 171.0, -90, 0.9), ("ruin_house", "pueblo", -7.0, 170.0, -90, 1.0),
    ("ruin_house", "pueblo", 6.0, 171.0, -90, 0.9), ("ruin_house", "pueblo", 11.5, 166.0, 180, 1.0),
    ("ruin_house", "pueblo", -20.0, 164.5, 90, 0.9), ("ruin_house", "pueblo", -12.5, 164.0, 90, 1.0),
    ("well", "pueblo", -1.0, 167.0, 0, 1.0), ("olive", "pueblo", 3.0, 164.0, 0, 1.2),
    # 12 the far coast: the natural pier
    ("pier", "costa", 15.0, 181.5, 90, 1.0),
    # 13 the lighthouse ruin on its rocks; the bench of the lookout on the monte's top, a cypress by it
    ("ruin_lighthouse", "faro", 60.0, 182.0, -70, 1.0),
    ("bench_top", "monte", 36.5, 147.0, 120, 1.0), ("cypress", "monte", 33.5, 148.5, 0, 1.0),
]

# the trees: the pines' 20 small and middling ones and 4 big ones on their north rim; the forest's big pines
_works = [(10, 90), (20, 84), (36, 100), LOG_PILE]
# density pass (decisiones 2026-12-22 19): the pines packed into the pinar's south half, by T1's mouth and the path down to the sawmill
# (every pine within 32 m, 10 s carrying, of the log pile or the bench), and pines on the slope beside the sawmill
LAYOUT_V3 += scatter("pine", "pinar", (19, 93.5), (14, 8), 20, (0.6, 0.9), 8, avoid=ALL_PATHS + _works + along([T1_MOUTH, LOG_PILE], 0.5), clear=2.4, spacing=2.4)
LAYOUT_V3 += [("pine_big", "pinar", 12.0, 99.0, 40, 1.3), ("pine_big", "pinar", 18.5, 100.0, -70, 1.35), ("pine_big", "pinar", 24.5, 99.5, 110, 1.3),
              ("pine_big", "pinar", 29.0, 96.5, -20, 1.3)]
LAYOUT_V3 += [("pine", "ladera", 9.5, 70.5, 0, 0.75), ("pine", "ladera", 3.0, 88.0, 0, 0.8), ("pine", "ladera", 17.0, 79.0, 0, 0.7),
              ("pine", "faldas", -15.0, 56.0, 0, 0.75)]   # (the last on the zigzag from the house: something to strike halfway up)
# density pass: most of the forest's big pines just inside hito 1's pass (their logs down the new shortcut to T1), the rest by the flume
LAYOUT_V3 += scatter("pine_big", "bosque", (-7, 121), (13, 7), 14, (1.25, 1.5), 11, avoid=ALL_PATHS + STREAM_PTS + [FLUME_MOUTH], clear=3.0, spacing=3.2)
LAYOUT_V3 += scatter("pine_big", "bosque", (-24, 128), (10, 9), 10, (1.25, 1.5), 13, avoid=ALL_PATHS + STREAM_PTS + [FLUME_MOUTH], clear=3.0, spacing=3.2)
# dressing: scrub and limestone on the shelves round the terraces, cypresses by the house, pines on the slopes
LAYOUT_V3 += [
    ("cypress", "faldas", -26.0, 42.0, 0, 1.0), ("cypress", "faldas", 12.0, 44.0, 0, 1.1), ("cypress", "faldas", 30.0, 40.0, 0, 0.9),
    ("shrub", "faldas", 20.0, 36.0, 0, 1.0), ("shrub", "faldas", -2.0, 47.0, 0, 0.9), ("shrub", "faldas", 26.0, 46.0, 0, 1.0),
    ("rock", "faldas", 16.0, 44.0, 30, 0.8), ("rock", "faldas", 36.0, 42.0, 0, 1.0),
    ("shrub", "ladera", 10.0, 66.0, 0, 1.0), ("shrub", "ladera", -16.0, 88.0, 0, 0.9), ("rock", "faldas", -12.0, 52.0, 0, 0.8),
    ("pine", "ladera", 30.0, 80.0, 0, 0.8), ("pine", "ladera", 20.5, 74.5, 0, 0.75), ("pine", "ladera", -36.0, 76.0, 0, 0.8),
    ("shrub", "oeste", -47.0, 80.0, 0, 1.0), ("rock", "oeste", -45.0, 88.0, 0, 1.2), ("cypress", "oeste", -48.0, 72.0, 0, 1.0),
    ("shrub", "repecho", -16.0, 100.0, 0, 1.0), ("rock", "repecho", -18.0, 96.0, 0, 1.0),
    ("shrub", "costa_este", 54.0, 66.0, 0, 1.0), ("rock", "costa_este", 53.0, 74.0, 0, 1.0), ("cypress", "costa_este", 53.0, 46.0, 0, 1.0),
    ("shrub", "norte", -20.0, 156.0, 0, 1.0), ("rock", "norte", 22.0, 160.0, 0, 1.0),
]

# the great pines that were only the look's scenery (the director 2026-12-26: every pine one can walk up to can be felled; the low ones,
# near the box, are common pines)
LAYOUT_V3 += [
    ("pine", "valle", -29.8, 24.8, 26, 0.85),
    ("pine", "valle", -27.5, 13.5, 138, 0.78),
    ("pine_big", "pinar", 36.6, 95.6, -60, 1.4),
    ("pine_big", "pinar", 3.4, 94.0, -10, 1.3),
    ("pine_big", "pinar", 9.5, 104.8, 110, 1.4),
    ("pine_big", "pinar", 20.8, 106.5, 60, 1.5),
    ("pine_big", "pinar", 30.5, 105.0, -150, 1.4),
    ("pine_big", "ladera", -5.0, 78.4, -80, 1.4),
    ("pine_big", "ladera", -19.4, 82.6, -50, 1.5),
    ("pine_big", "ladera", 5.6, 66.4, 30, 1.4),
    ("pine_big", "ladera", -2.0, 65.0, 160, 1.3),
    ("pine_big", "ladera", -15.6, 70.4, -140, 1.4),
    ("pine_big", "ladera", -13.6, 81.6, 110, 1.3),
    ("pine_big", "mina", 54.0, 124.7, -50, 1.5),
    ("pine_big", "mina", 36.0, 125.3, 30, 1.3),
    ("pine_big", "mina", 33.3, 117.6, -150, 1.1),
    ("pine", "costa_este", 55.9, 30.6, -60, 0.85),
    ("pine", "cantera", 55.4, 26.2, 110, 0.72),
    ("pine", "cantera", 28.0, 28.6, 50, 0.85),
    ("pine", "cantera", 49.5, 14.1, 160, 0.85),
    ("pine_big", "faldas", 16.6, 49.4, -70, 1.4),
    ("pine_big", "faldas", 9.8, 60.6, 50, 1.3),
    ("pine_big", "estacion", 30.0, 65.4, 160, 1.3),
    ("pine_big", "norte", 13.2, 161.9, -50, 1.5),
    ("pine_big", "norte", -24.6, 167.4, 110, 1.4),
    ("pine_big", "monte", 49.6, 147.2, 110, 1.3),
]


def _zone_check():
    # every placement within 6 m of its zone's outline (Content::Check), so a wrong zone shows here and not in the game
    import sys, os
    sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..'))
    import hmap
    zs = {z["id"]: hmap.Z(z) for z in ZONES}
    bad = [(r[0], r[1], r[2], r[3], round(zs[r[1]].outside((r[2], r[3])), 1)) for r in LAYOUT_V3 if zs[r[1]].outside((r[2], r[3])) > 6.0]
    assert not bad, "placements outside their zone: %s" % bad


_zone_check()
