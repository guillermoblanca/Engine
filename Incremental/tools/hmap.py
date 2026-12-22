# La isla que se hace sola: a Python port of IslandShape.cpp PlanHeight (no bumps, no coast wander; keep it in step with the C++), to look at the
# relief from above in seconds: colour by height, a dark line every metre, a 10 m grid (white: x = 0, y = 0), the zones' names.
#     python -I hmap.py <island.json> <out.png> [x0 x1 y0 y1 px_per_m] [--ground <file>]
import json, math, sys
from PIL import Image, ImageDraw

def smooth(e0, e1, x):
    if e1 == e0: return 0.0 if x < e0 else 1.0
    t = min(max((x - e0) / (e1 - e0), 0.0), 1.0)
    return t * t * (3 - 2 * t)

class Z:
    def __init__(s, j):
        s.id = j['id']; s.rect = j.get('shape') == 'rect'
        s.c = j['center']; s.r = j['half'] if s.rect else j['radii']
        s.rot = j.get('rot', 0.0); s.h = j.get('height', 0.0); s.sloped = 'height2' in j; s.h2 = j.get('height2', s.h)
        s.axis = j.get('axis', 90.0); s.edge = j.get('edge', 2.0); s.beach = j.get('beach', False); s.island = j.get('island', False)
        s.corner = j.get('corner', 0.0)
    def local(s, p):
        a = math.radians(s.rot); c, si = math.cos(a), math.sin(a)
        dx, dy = p[0] - s.c[0], p[1] - s.c[1]
        return dx * c + dy * si, -dx * si + dy * c
    def inside(s, p):
        lx, ly = s.local(p)
        if s.rect:
            r = min(s.corner, s.r[0], s.r[1])
            qx, qy = abs(lx) - (s.r[0] - r), abs(ly) - (s.r[1] - r)
            out = math.hypot(max(qx, 0), max(qy, 0)) + min(max(qx, qy), 0) - r
            return -out
        e = math.sqrt(lx * lx / s.r[0] ** 2 + ly * ly / s.r[1] ** 2)
        if e <= 1: return (1 - e) * min(s.r)
        return -(e - 1) * math.hypot(lx, ly) / e
    def outside(s, p): return max(-s.inside(p), 0.0)
    def height(s, p):
        if not s.sloped: return s.h
        a = math.radians(s.axis); ax = (math.cos(a), math.sin(a))
        r = math.radians(s.rot); c, si = math.cos(r), math.sin(r)
        la = (ax[0] * c + ax[1] * si, -ax[0] * si + ax[1] * c)
        ext = abs(la[0]) * s.r[0] + abs(la[1]) * s.r[1] if s.rect else 1 / math.sqrt(la[0] ** 2 / s.r[0] ** 2 + la[1] ** 2 / s.r[1] ** 2)
        t = min(max(0.5 + 0.5 * ((p[0] - s.c[0]) * ax[0] + (p[1] - s.c[1]) * ax[1]) / ext, 0), 1)
        return s.h + (s.h2 - s.h) * t

def segdist(p, a, b):
    abx, aby = b[0] - a[0], b[1] - a[1]; l2 = abx * abx + aby * aby
    t = min(max(((p[0] - a[0]) * abx + (p[1] - a[1]) * aby) / l2, 0), 1) if l2 > 0 else 0
    return math.hypot(p[0] - a[0] - abx * t, p[1] - a[1] - aby * t), t

class Island:
    def __init__(s, j, ground=None):
        # ground: the game's own heights, dumped by `GBRenderTests incremental_data --ground <file>` (raw floats, resolution^2, row by row
        # from the map's min corner); h() then samples them as the game does (bilinear) instead of this port, which lacks the bumps
        s.grid = None
        if ground:
            import array
            g = array.array('f'); g.frombytes(open(ground, 'rb').read())
            s.res = j['resolution']; s.spacing = j['size'] / (s.res - 1)
            s.minx = j['center'][0] - j['size'] * 0.5; s.minz = -j['center'][1] - j['size'] * 0.5
            assert len(g) == s.res * s.res, "the ground file does not match island.json's resolution"
            s.grid = g
        s.j = j; s.zones = [Z(z) for z in j['zones']]
        s.ell = sorted([z for z in s.zones if not z.rect], key=lambda z: max(z.h, z.h2))
        s.rects = sorted([z for z in s.zones if z.rect], key=lambda z: max(z.h, z.h2))
        s.coast = j['coast']; s.paths = j['paths']; s.passes = j['passes']; s.stream = j['stream']
    def path(s, p):
        # each path its own width (map v3); the nearest path's edge claims the point; the heights of the paths whose edges lie within a
        # metre of it are blended (IslandShape.cpp PathInfluence)
        sh = s.j['pathShoulder']
        for ps in s.passes: sh = min(sh, s.j['pathShoulder'] * smooth(3, 9, math.hypot(p[0] - ps['at'][0], p[1] - ps['at'][1])))
        sh = max(sh, 0.25)
        per = []
        for pa in s.paths:
            pts = pa['points']; half = pa.get('width', s.j['pathWidth']) * 0.5
            d, h = 1e9, 0.0
            for i in range(1, len(pts)):
                di, t = segdist(p, pts[i - 1], pts[i])
                di -= half
                if di >= d: continue
                d = di; h = pts[i - 1][2] + (pts[i][2] - pts[i - 1][2]) * t
            per.append((d, h))
        bd, bh = min(per)
        if bd >= sh + 1.0: return 0.0, bh
        ws = [(1.0 if d <= bd else smooth(bd + 1.0, bd, d), h) for d, h in per]
        sw = sum(w for w, _ in ws)
        return (1.0 if bd <= 0 else smooth(sh, 0, bd)), sum(w * h for w, h in ws) / sw

    def coastd(s, p):
        c = s.coast; d = 1e9; inside = False; j = len(c) - 1
        for i in range(len(c)):
            d = min(d, segdist(p, c[j], c[i])[0])
            if (c[i][1] > p[1]) != (c[j][1] > p[1]) and p[0] < (c[j][0] - c[i][0]) * (p[1] - c[i][1]) / (c[j][1] - c[i][1]) + c[i][0]: inside = not inside
            j = i
        sd = d if inside else -d
        for z in s.zones:
            if z.island: sd = max(sd, z.inside(p) + z.edge)
        return sd
    def real(s, p):
        fx = min(max((p[0] - s.minx) / s.spacing, 0), s.res - 1); fz = min(max((-p[1] - s.minz) / s.spacing, 0), s.res - 1)
        i, k = min(int(fx), s.res - 2), min(int(fz), s.res - 2); tx, tz = fx - i, fz - k
        g = s.grid; n = s.res
        a = g[k * n + i] + (g[k * n + i + 1] - g[k * n + i]) * tx
        b = g[(k + 1) * n + i] + (g[(k + 1) * n + i + 1] - g[(k + 1) * n + i]) * tx
        return a + (b - a) * tz
    def h(s, p, want_zone=False):
        if s.grid is not None and not want_zone: return s.real(p)
        first = second = None; d1 = d2 = -1e9
        for z in s.ell:
            d = z.inside(p)
            if d > d1: second, d2, first, d1 = first, d1, z, d
            elif d > d2: second, d2 = z, d
        h = first.height(p)
        if second:
            e = 0.25
            gap = lambda q: first.inside(q) - second.inside(q)
            gx = (gap((p[0] + e, p[1])) - gap((p[0] - e, p[1]))) / (2 * e); gy = (gap((p[0], p[1] + e)) - gap((p[0], p[1] - e))) / (2 * e)
            across = (d1 - d2) / max(math.hypot(gx, gy), 0.25)
            edge = min(first.edge, second.edge)
            t = 0.5 + 0.5 * smooth(0, edge * 0.5, across)
            h = second.height(p) + (h - second.height(p)) * t
        zone = first.id
        for z in s.rects:
            w = smooth(z.edge, 0, -z.inside(p))
            if w > 0:
                h += (z.height(p) - h) * w
                if w > 0.5: zone = z.id
        pi, ph = s.path(p)
        h += (ph - h) * pi
        st = s.stream['points']
        d = min(segdist(p, st[i - 1], st[i])[0] for i in range(1, len(st)))
        half = s.stream['width'] * 0.5
        h -= s.stream['depth'] * smooth(half + 0.9, half * 0.4, d) * (1.0 - pi)   # a ford where a path crosses
        beach = 0.0
        for z in s.zones:
            if z.beach: beach = max(beach, smooth(s.j['beachWidth'] * 1.5, 0, z.outside(p)))
        dc = s.coastd(p)
        if dc >= 0:
            width = s.j['cliff'] + (s.j['beachWidth'] - s.j['cliff']) * beach
            h = 0.04 + max(h, 0) * smooth(0, width, dc)
        else:
            h = -1.0
        return (h, zone) if want_zone else h

def main():
    args = [a for a in sys.argv[1:]]
    ground = None
    if '--ground' in args:
        k = args.index('--ground'); ground = args[k + 1]; del args[k:k + 2]
    j = json.load(open(args[0], encoding='utf-8'))
    isl = Island(j, ground)
    sys.argv = [sys.argv[0]] + args
    x0, x1, y0, y1, ppm = (float(v) for v in sys.argv[3:8]) if len(sys.argv) > 7 else (-40, 40, -42, 30, 8)
    W, H = int((x1 - x0) * ppm), int((y1 - y0) * ppm)
    img = Image.new('RGB', (W, H))
    px = img.load()
    step = 1.0 / ppm
    hs = {}
    for jy in range(H):
        y = y1 - jy * step
        for ix in range(W):
            hs[(ix, jy)] = isl.h((x0 + ix * step, y))
    pal = [(0, (230, 214, 160)), (1.1, (200, 220, 120)), (3, (120, 190, 90)), (5, (60, 150, 120)), (7, (70, 110, 170)), (9, (150, 90, 170)), (12, (220, 120, 90)),
           (15, (240, 190, 80)), (19, (250, 240, 200)), (25, (255, 255, 255))]
    def colour(h):
        if h < 0: return (30, 70, 140)
        for (a, ca), (b, cb) in zip(pal, pal[1:]):
            if h <= b:
                t = (h - a) / (b - a)
                return tuple(int(ca[k] + (cb[k] - ca[k]) * t) for k in range(3))
        return pal[-1][1]
    for jy in range(H):
        for ix in range(W):
            h = hs[(ix, jy)]
            c = colour(h)
            if h >= 0 and ix > 0 and jy > 0:
                if math.floor(h) != math.floor(hs[(ix - 1, jy)]) or math.floor(h) != math.floor(hs[(ix, jy - 1)]): c = (30, 30, 30)
            px[ix, jy] = c
    d = ImageDraw.Draw(img)
    for gx in range(int(x0) // 10 * 10, int(x1) + 1, 10):
        X = (gx - x0) * ppm; d.line([(X, 0), (X, H)], fill=(255, 255, 255) if gx == 0 else (120, 120, 120))
    for gy in range(int(y0) // 10 * 10, int(y1) + 1, 10):
        Y = (y1 - gy) * ppm; d.line([(0, Y), (W, Y)], fill=(255, 255, 255) if gy == 0 else (120, 120, 120))
    for z in isl.zones:
        X, Y = (z.c[0] - x0) * ppm, (y1 - z.c[1]) * ppm
        if 0 <= X < W and 0 <= Y < H: d.text((X - 10, Y - 5), z.id, fill=(255, 0, 0))
    img.save(sys.argv[2])
    print('saved', sys.argv[2], W, H)

if __name__ == '__main__':
    main()
