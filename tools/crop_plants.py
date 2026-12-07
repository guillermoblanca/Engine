"""Pepper and tomato plots of the fields built as plants: a stem, two tiers of branches, leaves (each two blades meeting at their widest),
flowers and fruit hanging under the branches. Standard library only; rewrites their models (and leaf/flower materials) in visuals.json.
    python -I tools/crop_plants.py [path of visuals.json]
plot_sprout_<crop>: the plot's growth (0..1, TribeVisuals) picks the stage by `show`: seedling (..0.25], young plant (..0.5], flowering
(..0.75], green fruit (..1]; plot_grown_<crop>: ripe. Four plants a plot (2 m), a row of two (`row`, 1 m) per half; jitter 0 so the parts of
a plant stay together (the field already turns, tilts and scales each plot). About 4k triangles a plot."""
import json, math, os, re, sys

def _sub(a, b): return [a[0] - b[0], a[1] - b[1], a[2] - b[2]]
def _add(a, b): return [a[0] + b[0], a[1] + b[1], a[2] + b[2]]
def _mul(a, s): return [a[0] * s, a[1] * s, a[2] * s]
def _dot(a, b): return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]
def _cross(a, b): return [a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]]
def _unit(a):
    n = math.sqrt(_dot(a, a))
    return _mul(a, 1.0 / n) if n > 1e-9 else a

def euler(R):
    """R = Ry(yaw) Rx(pitch) Rz(roll) (VisualDefs Rotation), R[row][col]: the part's rot in degrees [pitch, yaw, roll]."""
    b = math.asin(max(-1.0, min(1.0, -R[1][2])))
    a = math.atan2(R[0][2], R[2][2])
    c = math.atan2(R[1][0], R[1][1])
    return [round(math.degrees(b), 1), round(math.degrees(a), 1), round(math.degrees(c), 1)]

def frame(d, heading):
    """A blade's rotation: its length (local Y) along d, its width (local X) level and across `heading`."""
    d = _unit(d)
    w = _cross([0, 1, 0], heading)
    w = _unit(w) if _dot(w, w) > 1e-12 else [1.0, 0, 0]
    w = _unit(_sub(w, _mul(d, _dot(w, d))))
    z = _cross(w, d)
    return [[w[i], d[i], z[i]] for i in range(3)]

def _dir(heading_deg, tilt):
    h = [math.cos(math.radians(heading_deg)), 0.0, -math.sin(math.radians(heading_deg))]
    return h, _add(_mul(h, math.sin(math.radians(tilt))), [0, math.cos(math.radians(tilt)), 0])

def r3(v): return [round(float(x), 3) for x in v]

class Plant:
    """Elements relative to the plant's foot (0, base, 0)."""
    def __init__(self): self.els = []
    def add(self, **p): self.els.append(p)
    def stem(self, name, mat, h, d, show, at=(0, 0, 0), lean=(0, 0)):
        p = dict(name=name, shape='cylinder', pos=r3(at), size=[d, h, d * 0.55], material=mat, sides=5, show=show)
        if lean[0]: p['rot'] = [0, lean[1], -lean[0]]
        self.add(**p)
    def leaf(self, name, mat, at, heading_deg, tilt, L, W, show):
        h, d = _dir(heading_deg, tilt)
        mid = _add(list(at), _mul(d, L * 0.4))
        R = frame(d, h)
        self.add(name=name, shape='blade', pos=r3(mid), size=[W, L * 0.6, 0], rot=euler(R), material=mat, show=show)
        R2 = frame(_mul(d, -1.0), h)
        self.add(name=name + ' b', shape='blade', pos=r3(mid), size=[W, L * 0.4, 0], rot=euler(R2), material=mat, show=show)

def branch_tip(at, heading, tilt, L):
    return _add(list(at), _mul(_dir(heading, tilt)[1], L))

def bush(P, prefix, leafm, stemm, H, show_full, branches=4, bl=0.24, bt=38, leafL=0.14, leafW=0.08, base_heading=20):
    """A bushy plant: main stem H, three tiers of `branches` branches (the low ones spreading wider and longer), five leaves per branch
    (one at the tip, two pairs along it, drooping more the lower they are), a crown. Returns the branches as (start, heading, tilt, length)."""
    P.stem(prefix + 'Stem', stemm, H, 0.024, show_full)
    out = []
    tiers = ((0.28, bt + 18, 1.15, 0.0), (0.62, bt - 2, 0.85, 180.0 / branches))
    for tier, (yf, tilt, lf, off) in enumerate(tiers):
        for i in range(branches):
            hd = base_heading + off + i * 360.0 / branches + (13 * ((i * 7 + tier * 3) % 5) - 26)
            y0 = H * yf
            L = bl * lf
            P.stem(prefix + 'Branch %d %d' % (tier, i), stemm, L, 0.015, show_full, at=(0, y0, 0), lean=(tilt, hd))
            tip = branch_tip((0, y0, 0), hd, tilt, L)
            out.append(((0, y0, 0), hd, tilt, L))
            droop = 10 * (1 - tier)
            P.leaf(prefix + 'Leaf tip %d %d' % (tier, i), leafm, tip, hd, 72 + droop, leafL * lf, leafW * lf, show_full)
            for k, (f, side, sc) in enumerate(((0.55, 62, 0.95),)):
                at = branch_tip((0, y0, 0), hd, tilt, L * f)
                P.leaf(prefix + 'Leaf %d %d %d' % (tier, i, k), leafm, at, hd + side, 80 + droop, leafL * sc * lf, leafW * sc * lf, show_full)
                P.leaf(prefix + 'Leaf %d %d %d o' % (tier, i, k), leafm, at, hd - side * 0.9, 78 + droop, leafL * sc * lf * 0.9, leafW * sc * lf * 0.9, show_full)
    for i in range(3):
        P.leaf(prefix + 'Crown %d' % i, leafm, (0, H, 0), base_heading + 45 + i * 120, 38, leafL * 0.8, leafW * 0.8, show_full)
    return out

def hang(P, name, mat, branches, picks, size, show, drop=0.045, shape='blob'):
    """Fruit (or flowers) hanging under the branches: picks = [(branch index, fraction along it)]; one material per element."""
    for n, (b, f) in enumerate(picks):
        start, hd, tilt, L = branches[b % len(branches)]
        at = _sub(branch_tip(start, hd, tilt, L * f), [0, drop, 0])
        p = dict(name='%s %d' % (name, n), shape=shape, pos=r3(at), size=size, material=mat, show=show)
        if shape == 'blob': p.update(detail=0, rough=0.1)
        P.add(**p)

def young(P, prefix, leafm, stemm, h, show, n=3, L=0.11, W=0.065):
    P.stem(prefix + 'Stem', stemm, h, 0.016, show)
    for k in range(n):
        y = h * (0.35 + 0.65 * k / max(1, n - 1))
        for s in (0, 180):
            P.leaf(prefix + 'Leaf %d %d' % (k, s), leafm, (0, y, 0), k * 90 + s + 15, 55 if k == n - 1 else 68, L * (0.8 + 0.2 * (k < n - 1)), W, show)

def seedling(P, prefix, leafm, stemm, show):
    P.stem(prefix + 'Stem', stemm, 0.07, 0.01, show)
    P.leaf(prefix + 'Coty a', leafm, (0, 0.07, 0), 0, 70, 0.045, 0.028, show)
    P.leaf(prefix + 'Coty b', leafm, (0, 0.07, 0), 180, 70, 0.045, 0.028, show)

ROWS = [-0.5, 0.5]
SOIL = {"name": "Soil", "shape": "box", "pos": [0, 0.03, 0], "size": [1.7, 0.08, 1.7], "material": "soil"}
BASE = 0.05

def lay(P):
    """Each element twice (a row of two plants along X) per row of the plot."""
    out = []
    for z in ROWS:
        for e in P.els:
            p = dict(e)
            p['name'] = e['name'] + (' N' if z < 0 else ' S')
            p['pos'] = [e.get('pos', [0, 0, 0])[0], round(e.get('pos', [0, 0, 0])[1] + BASE, 3), round(e.get('pos', [0, 0, 0])[2] + z, 3)]
            p['count'] = 2; p['layout'] = 'row'; p['spacing'] = 1.0
            if p.get('show') == [-1, 1]: del p['show']
            out.append(p)
    return out

ALL = [-1, 1]
def pepper():
    S = Plant()
    seedling(S, 'Seedling ', 'pepper_leaf', 'plant_stem', [-1, 0.25])
    young(S, 'Young ', 'pepper_leaf', 'plant_stem', 0.26, [0.25, 0.5], L=0.15, W=0.1)
    br = bush(S, '', 'pepper_leaf', 'plant_stem', 0.45, [0.5, 1], bl=0.24, leafL=0.17, leafW=0.11)
    hang(S, 'Flower', 'pepper_flower', br, [(i, 0.6) for i in range(8)], [0.02, 0.014, 0.02], [0.5, 0.75], drop=0.015)
    hang(S, 'Green Pod', 'pepper_green', br, [(i, 0.55) for i in range(1, 8, 2)] + [(i, 0.8) for i in (0, 4)], [0.036, 0.05, 0.036], [0.75, 1])
    G = Plant()
    br = bush(G, '', 'pepper_leaf', 'plant_stem', 0.55, ALL, bl=0.28, leafL=0.19, leafW=0.12)
    mats = ['pepper_red', 'pepper_yellow', 'pepper_red', 'pepper_green', 'pepper_red', 'pepper_yellow', 'pepper_green', 'pepper_red', 'pepper_yellow', 'pepper_red']
    for n, b in enumerate((0, 1, 2, 3, 4, 5, 6, 7, 9, 11)):   # (index modulo the eight branches)
        hang(G, 'Pod %s' % mats[n].split('_')[1], mats[n], br, [(b, 0.5 + 0.2 * (n % 2))], [0.045, 0.06, 0.045], ALL, drop=0.055)
    return [SOIL] + lay(S), [SOIL] + lay(G)

def tomato():
    S = Plant()
    seedling(S, 'Seedling ', 'tomato_leaf', 'plant_stem', [-1, 0.25])
    young(S, 'Young ', 'tomato_leaf', 'plant_stem', 0.32, [0.25, 0.5], n=3, L=0.18, W=0.11)
    S.stem('Stake', 'stake_pole', 1.05, 0.03, [0.25, 1], at=(-0.1, -0.05, 0))
    br = bush(S, '', 'tomato_leaf', 'plant_stem', 0.62, [0.5, 1], branches=4, bl=0.27, bt=36, leafL=0.2, leafW=0.12)
    hang(S, 'Flower', 'tomato_flower', br, [(i, f) for i in range(8) for f in (0.5,)], [0.022, 0.014, 0.022], [0.5, 0.75], drop=0.02)
    hang(S, 'Green', 'tomato_green', br, [(i, f) for i in range(0, 8, 2) for f in (0.45, 0.7)], [0.042, 0.038, 0.042], [0.75, 1])
    G = Plant()
    G.stem('Stake', 'stake_pole', 1.15, 0.032, ALL, at=(-0.1, -0.05, 0))
    br = bush(G, '', 'tomato_leaf', 'plant_stem', 0.8, ALL, branches=4, bl=0.3, bt=36, leafL=0.22, leafW=0.13)
    hang(G, 'Red', 'tomato_red', br, [(i, f) for i in range(8) for f in (0.4, 0.7) if (i + int(f * 10)) % 3], [0.052, 0.046, 0.052], ALL, drop=0.05)
    hang(G, 'Green', 'tomato_green', br, [(i, 0.55) for i in (2, 5, 9)], [0.042, 0.038, 0.042], ALL, drop=0.05)
    return [SOIL] + lay(S), [SOIL] + lay(G)


# visuals.json keeps one part per line: a model block is rewritten whole, a material line in place (a new one goes before "eye")
def _model_block(name, m):
    h = json.dumps({k: v for k, v in m.items() if k != 'parts'}, ensure_ascii=False)[1:-1]
    parts = ',\n'.join('          ' + json.dumps(p, ensure_ascii=False) for p in m['parts'])
    return '      "%s": {\n        %s,\n        "parts": [\n%s\n        ]\n      }' % (name, h, parts)

def set_models(path, models):
    s = open(path, encoding='utf-8').read()
    for name, m in models.items():
        start = s.index('      "%s": {\n' % name)
        end = s.index('\n      }', start) + len('\n      }')
        s = s[:start] + _model_block(name, m) + s[end:]
    open(path, 'w', encoding='utf-8').write(s)

def set_materials(path, mats):
    s = open(path, encoding='utf-8').read()
    for name, m in mats.items():
        line = '      "%s": %s,' % (name, json.dumps(m))
        pat = re.compile(r'      "%s": *\{[^\n]*\},\n' % re.escape(name))
        if pat.search(s): s = pat.sub(lambda _: line + '\n', s, count=1)
        else:
            i = s.index('      "eye":')
            s = s[:i] + line + '\n' + s[i:]
    open(path, 'w', encoding='utf-8').write(s)

if __name__ == '__main__':
    path = sys.argv[1] if len(sys.argv) > 1 else os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'assets', 'data', 'visuals.json')
    set_materials(path, {
        "pepper_leaf": {"color": [0.12, 0.26, 0.05], "texture": "grass", "uvScale": 2.0, "roughness": 0.45, "wind": 0.25, "windHeight": 0.6, "doubleSided": True},
        "tomato_leaf": {"color": [0.15, 0.3, 0.07], "texture": "grass", "uvScale": 2.0, "roughness": 0.8, "wind": 0.25, "windHeight": 0.9, "doubleSided": True},
        "pepper_flower": {"color": [0.97, 0.96, 0.88], "roughness": 0.6},
        "tomato_flower": {"color": [0.98, 0.85, 0.15], "roughness": 0.6},
    })
    ps, pg = pepper(); ts, tg = tomato()
    set_models(path, {
        "plot_sprout_pepper": {"variants": 2, "note": "pepper plants by stage (the plot's growth): seedling, young plant, flowering (white flowers), green peppers", "parts": ps},
        "plot_grown_pepper": {"variants": 2, "note": "ripe pepper bushes: branched, leafy, with red, yellow and green peppers hanging", "parts": pg},
        "plot_sprout_tomato": {"variants": 2, "note": "tomato plants by stage: seedling, young plant tied to its stake, flowering (yellow flowers), green tomatoes", "parts": ts},
        "plot_grown_tomato": {"variants": 2, "note": "ripe staked tomato plants with red and a few green tomatoes", "parts": tg},
    })
    print('parts: pepper %d / %d, tomato %d / %d' % (len(ps), len(pg), len(ts), len(tg)))
