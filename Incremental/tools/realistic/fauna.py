"""What lives and moves on the island: gulls (body and jointed wings), dolphins, sea bass, butterflies, wall lizards, the llaut (a fishing boat, under
its lateen sail or moored), net buoys, a washing line and a hanging lantern; and the pictures of the particles. Metres, y up, the nose toward +z.
The bass is Khronos' BarramundiFish sample (CC0 1.0), cut in body and tail; the rest is made here."""
import json
import math
import numpy as np
from gltfio import Mesh
from house import UP, box, lathe
from mine import lantern
from plants import tube, unit

FISH = "https://raw.githubusercontent.com/KhronosGroup/glTF-Sample-Assets/main/Models/BarramundiFish/glTF/BarramundiFish"
WRIST, HAND = 0.30, 0.44           # a gull's wing: shoulder to wrist, wrist to tip (LifeView.cpp has the wrist too)
DOLPHIN_TAIL, FISH_TAIL = -0.42, -0.07   # where their tails turn (the tail models have it at their origin)


def smooth(side, cells, rng):
    from PIL import Image
    return np.asarray(Image.fromarray(rng.uniform(0, 1, (cells, cells)).astype(np.float32)).resize((side, side), Image.BICUBIC))


# ---------------------------------------------------------------------------------------------- pictures
def gull_picture(path):
    """u: shoulder to tip, v: leading to trailing edge; the upper half of the picture is the wing from above, the lower one from below."""
    from PIL import Image, ImageDraw
    w, h, k = 1024, 512, 2
    sheet = Image.new("RGBA", (w * k, h * 2 * k), (0, 0, 0, 0))
    rng = np.random.default_rng(301)
    for half, (mantle, edge) in enumerate((((132, 140, 150), (240, 240, 238)), ((226, 228, 230), (246, 246, 244)))):
        d = ImageDraw.Draw(sheet)

        def feather(u0, v0, u1, v1, wide, tone, shaft):
            a, b = np.array([u0 * w, v0 * h]) * k, np.array([u1 * w, v1 * h]) * k
            a[1] += half * h * k; b[1] += half * h * k
            t = b - a
            n = np.array([-t[1], t[0]]) / max(np.linalg.norm(t), 1e-6) * wide * w * k / 2
            pts = [a - n * 0.8, a + t * 0.6 - n, a + t * 0.86 - n * 0.82, a + t * 0.97 - n * 0.4, b, a + t * 0.97 + n * 0.45, a + t * 0.86 + n * 0.86, a + t * 0.6 + n, a + n * 0.8]
            shade = rng.uniform(0.965, 1.03)
            c = tuple(int(np.clip(x * shade, 0, 255)) for x in tone)
            d.polygon([tuple(p) for p in pts], fill=c + (255,))
            d.line([tuple(p) for p in pts[3:8]], fill=tuple(int(x * 0.86) for x in c) + (255,), width=k)
            d.line([tuple(a), tuple(b)], fill=tuple(int(np.clip(x * shaft, 0, 255)) for x in c) + (255,), width=k)
        split = WRIST / (WRIST + HAND)
        # the flight feathers, from the tip in: the black fingers with their white mirrors, then grey with a white edge
        for i in range(10):
            t = i / 9
            u0, u1 = 0.99 - (0.99 - split - 0.03) * t, 0.998 - (0.965 - split) * t ** 1.08
            dark = t < 0.62
            tone = np.array((30, 30, 34)) if dark else np.array(mantle) * 0.96
            v1 = 0.5 + 0.47 * min(1, 0.25 + 1.25 * t)
            feather(u0 - 0.05, 0.1, u1, v1, 0.075, tone, 1.5 if dark else 0.86)
            if t < 0.3: feather(u1 - 0.028, v1 - 0.16, u1 - 0.006, v1 - 0.03, 0.05, (244, 244, 242), 0.95)
            elif not dark: feather(u1 - 0.006, v1 - 0.12, u1, v1, 0.06, edge, 0.97)
        for i in range(13):
            u = split + 0.05 - (split + 0.03) * i / 12
            feather(u, 0.25, u - 0.012, 0.97, 0.062, np.array(mantle) * 0.99, 0.9)
            feather(u - 0.01, 0.83, u - 0.012, 0.985, 0.06, edge, 0.97)
        # the coverts, row over row toward the leading edge, on a wing with no gap
        d.polygon([(0, (half + 0.05) * h * k), (0.9 * w * k, (half + 0.05) * h * k), (0.88 * w * k, (half + 0.45) * h * k), (0.66 * w * k, (half + 0.62) * h * k), (0, (half + 0.8) * h * k)], fill=tuple(int(x * 0.97) for x in mantle) + (255,))
        for row, v in enumerate((0.66, 0.52, 0.39, 0.27, 0.16)):
            n = 20 + 5 * row
            for i in range(n):
                u = 0.86 - 0.05 * row * 0.4 - (0.86) * i / (n - 1)
                if u < 0.0: continue
                feather(u, max(v - 0.2, 0), u - 0.008, v + rng.normal(0, 0.01), 0.055 - 0.005 * row, np.array(mantle) * (1.0 + 0.02 * row), 0.95)
        d.rectangle([0, half * h * k, int(0.9 * w * k), int((half * h + 0.07 * h) * k)], fill=tuple(int(0.5 * (a + b)) for a, b in zip(mantle, edge)) + (255,))
        d.polygon([(int(0.88 * w * k), half * h * k), (w * k, half * h * k), (w * k, int((half * h + 0.5 * h) * k)), (int(0.9 * w * k), int((half * h + 0.34 * h) * k))], fill=(34, 34, 38, 255))
    a = np.asarray(sheet.resize((w, h * 2), Image.LANCZOS)).astype(float)
    grain = 0.96 + 0.08 * smooth(1024, 200, rng)
    a[..., :3] *= grain[..., None]
    a[..., :3][a[..., 3] < 10] = 170
    Image.fromarray(np.clip(a, 0, 255).astype(np.uint8), "RGBA").save(path, optimize=True)


def plumage(path):
    """White down feathers, small and soft: only their edges show."""
    from PIL import Image, ImageDraw
    s, rng = 1024, np.random.default_rng(302)
    im = Image.new("L", (s, s), 236)
    d = ImageDraw.Draw(im)
    for row in range(33):
        for i in range(-1, 26):
            x, y = (i + 0.5 * (row % 2)) * s / 24, row * s / 31 - 20
            g = int(rng.uniform(232, 248))
            d.ellipse([x - 28, y - 44, x + 28, y + 26], fill=g)
            d.arc([x - 28, y - 44, x + 28, y + 26], 20, 160, fill=g - 24, width=3)
    a = np.asarray(im.resize((512, 512), Image.LANCZOS)).astype(float)
    Image.fromarray(np.clip(np.dstack([a, a * 0.995, a * 0.98]), 0, 255).astype(np.uint8)).save(path, quality=92)


def dolphin_picture(path):
    """u round the body from the belly (0) by the back (0.5), v nose to tail: slate back, a paler flank, a cream belly."""
    from PIL import Image
    s, rng = 512, np.random.default_rng(303)
    v, u = np.mgrid[0:s, 0:s] / s
    up = 0.5 - 0.5 * np.cos(2 * math.pi * u) + 0.10 * np.sin(5 * v + 0.6) + 0.05 * (smooth(s, 8, rng) - 0.5)
    back, flank, belly = np.array([52, 62, 74.0]), np.array([112, 122, 130.0]), np.array([206, 204, 196.0])
    a = np.clip((up - 0.60) / 0.12, 0, 1)[..., None]
    b = np.clip((up - 0.26) / 0.12, 0, 1)[..., None]
    c = belly * (1 - b) + flank * b
    c = c * (1 - a) + back * a
    c *= (0.95 + 0.1 * smooth(s, 40, rng))[..., None]
    Image.fromarray(np.clip(c, 0, 255).astype(np.uint8)).save(path, quality=93)


def butterfly_picture(path):
    """Two kinds side by side, a right wing each (fore and hind): the swallowtail and the clouded yellow. The body is along the left edge."""
    from PIL import Image, ImageDraw
    s, k = 512, 3
    im = Image.new("RGBA", (s * 2 * k, s * k), (0, 0, 0, 0))
    d = ImageDraw.Draw(im)

    def spline(pts, n=14):
        p = np.asarray(pts, float)
        out = []
        for i in range(len(p)):
            a, b, c, e = p[i - 1], p[i], p[(i + 1) % len(p)], p[(i + 2) % len(p)]
            for t in np.linspace(0, 1, n, endpoint=False): out.append(0.5 * (2 * b + (c - a) * t + (2 * a - 5 * b + 4 * c - e) * t * t + (3 * b - a - 3 * c + e) * t ** 3))
        return np.array(out)

    def poly(pts, x, fill): d.polygon([((q[0] + x) * s * k, q[1] * s * k) for q in pts], fill=tuple(fill) + (255,))
    fore = spline([(0.0, 0.42), (0.35, 0.16), (0.8, 0.04), (0.96, 0.10), (0.88, 0.34), (0.72, 0.52), (0.3, 0.54)])
    hind = spline([(0.0, 0.46), (0.3, 0.44), (0.62, 0.52), (0.68, 0.68), (0.56, 0.80), (0.30, 0.86), (0.08, 0.70)])
    tail = spline([(0.42, 0.76), (0.56, 0.76), (0.56, 0.86), (0.53, 0.98), (0.48, 0.97), (0.48, 0.86)])
    ink, cream = (26, 22, 18), (238, 214, 120)

    def shrink(p, f, about): return np.asarray(about) + (p - np.asarray(about)) * f
    # the swallowtail
    poly(tail, 0, ink); poly(hind, 0, ink); poly(shrink(hind, 0.70, (0.12, 0.56)), 0, cream)
    for t in np.linspace(0.12, 0.62, 6):
        q = shrink(hind, 0.86, (0.15, 0.58))[int((0.30 + 0.5 * t) * len(hind))]
        d.ellipse([(q[0] - 0.03) * s * k, (q[1] - 0.025) * s * k, (q[0] + 0.03) * s * k, (q[1] + 0.025) * s * k], fill=(92, 126, 176, 255))
    d.ellipse([0.29 * s * k, 0.74 * s * k, 0.38 * s * k, 0.82 * s * k], fill=(196, 62, 34, 255))
    poly(fore, 0, ink); poly(shrink(fore, 0.80, (0.10, 0.42)), 0, cream)
    for a, b, w in (((0.30, 0.20), (0.36, 0.40), 0.05), ((0.46, 0.14), (0.50, 0.34), 0.045), ((0.60, 0.10), (0.62, 0.24), 0.04)): d.line([(a[0] * s * k, a[1] * s * k), (b[0] * s * k, b[1] * s * k)], fill=ink + (255,), width=int(w * s * k))
    d.polygon([(0, 0.40 * s * k), (0.2 * s * k, 0.27 * s * k), (0.24 * s * k, 0.44 * s * k), (0, 0.5 * s * k)], fill=ink + (255,))
    for i in range(7): d.line([(0.1 * s * k, 0.42 * s * k), ((0.93 - 0.05 * i) * s * k, (0.12 + 0.065 * i) * s * k)], fill=ink + (255,), width=int(0.008 * s * k))
    for i in range(7):
        q = np.array([0.86 - 0.022 * i, 0.14 + 0.055 * i])
        d.ellipse([(q[0] - 0.016) * s * k, (q[1] - 0.02) * s * k, (q[0] + 0.016) * s * k, (q[1] + 0.02) * s * k], fill=cream + (255,))
    # the clouded yellow
    orange, rim = (240, 170, 52), (52, 36, 24)
    poly(hind, 1, rim); poly(shrink(hind, 0.87, (0.1, 0.58)), 1, (232, 178, 74))
    d.ellipse([1.32 * s * k, 0.60 * s * k, 1.39 * s * k, 0.67 * s * k], fill=(226, 104, 30, 255))
    poly(fore, 1, rim); poly(shrink(fore, 0.82, (0.02, 0.46)), 1, orange)
    d.ellipse([1.47 * s * k, 0.21 * s * k, 1.53 * s * k, 0.27 * s * k], fill=rim + (255,))
    a = np.asarray(im.resize((s * 2, s), Image.LANCZOS)).astype(float)
    a[..., :3][a[..., 3] < 8] = 90
    Image.fromarray(a.astype(np.uint8), "RGBA").save(path, optimize=True)


def lizard_picture(path):
    from PIL import Image
    s, rng = 256, np.random.default_rng(304)
    v, u = np.mgrid[0:s, 0:s] / s
    up = 0.5 - 0.5 * np.cos(2 * math.pi * u)
    dark = np.clip((smooth(s, 26, rng) - 0.55) / 0.1, 0, 1) * np.clip((up - 0.35) / 0.2, 0, 1)
    c = np.array([176, 164, 128.0]) * (1 - np.clip((up - 0.3) / 0.3, 0, 1))[..., None] + np.array([104, 108, 58.0]) * np.clip((up - 0.3) / 0.3, 0, 1)[..., None]
    c = c * (1 - 0.65 * dark)[..., None] * (0.88 + 0.24 * smooth(s, 90, rng))[..., None]
    Image.fromarray(np.clip(c, 0, 255).astype(np.uint8)).save(path, quality=93)


def particles(path):
    """The particles' sheet, 4 x 4 of 256: splinters, bark, shards, leaves. In grey-white tones: the emitter gives each its colour."""
    from PIL import Image, ImageDraw
    s, k = 256, 4
    sheet = Image.new("RGBA", (4 * s, 4 * s), (0, 0, 0, 0))
    rng = np.random.default_rng(305)
    for row in range(4):
        for col in range(4):
            im = Image.new("RGBA", (s * k, s * k), (0, 0, 0, 0))
            d = ImageDraw.Draw(im)
            c = s * k / 2
            if row == 0:   # a long split splinter, its grain along it
                wide, long = rng.uniform(0.10, 0.2) * c, 0.92 * c
                xs = np.linspace(-1, 1, 24)
                top = [(c + x * long, c - wide * (1 - abs(x) ** rng.uniform(2, 5)) * rng.uniform(0.6, 1.1) + 0.1 * c * x * x) for x in xs]
                low = [(c + x * long, c + wide * (1 - abs(x) ** rng.uniform(2, 5)) * rng.uniform(0.6, 1.1) + 0.1 * c * x * x) for x in xs]
                d.polygon(top + low[::-1], fill=(224, 224, 224, 255))
                for i in range(12):
                    y = c + rng.uniform(-0.9, 0.9) * wide
                    a, b = sorted(rng.uniform(-0.8, 0.8, 2))
                    d.line([(c + a * long, y), (c + b * long, y + rng.normal(0, 4))], fill=(int(rng.uniform(140, 250)),) * 3 + (255,), width=6)
                d.line(low, fill=(120, 120, 120, 255), width=12)
            elif row < 3:   # a broken bit in facets, lit from above
                n = 9 if row == 1 else 7
                ang = np.sort(rng.uniform(0, 2 * math.pi, n))
                rad = rng.uniform(0.55, 0.95, n) * c * np.where(np.abs(np.sin(ang)) > 0.6, 0.62 if row == 1 else 0.85, 1)
                rim = [(c + r * math.cos(a), c + r * math.sin(a)) for r, a in zip(rad, ang)]
                mid = (c + rng.normal(0, 0.14) * c, c + rng.normal(0, 0.14) * c)
                for i in range(n):
                    a, b = rim[i], rim[(i + 1) % n]
                    g = int(np.clip(178 - 70 * ((a[1] + b[1]) / 2 - c) / c + rng.normal(0, 14), 80, 255))
                    d.polygon([mid, a, b], fill=(g, g, g, 255))
                for i in range(50 if row == 1 else 30):
                    p = np.array(mid) + rng.normal(0, 0.3, 2) * c
                    g = int(rng.uniform(100, 235))
                    if im.getpixel((int(np.clip(p[0], 0, s * k - 1)), int(np.clip(p[1], 0, s * k - 1))))[3]: d.line([tuple(p), tuple(p + rng.normal(0, 26, 2))], fill=(g, g, g, 255), width=7)
            else:   # a leaf, a lobed leaf, a blade, a pair of needles
                if col == 2: outline = [(0.06, 0.94), (0.13, 0.5), (0.10, 0.1), (0.0, -0.95), (-0.10, 0.1), (-0.13, 0.5)]
                elif col == 1: outline = [(0.04, 0.95), (0.3, 0.6), (0.24, 0.42), (0.5, 0.15), (0.3, -0.05), (0.42, -0.4), (0.2, -0.5), (0.0, -0.95), (-0.2, -0.5), (-0.42, -0.4), (-0.3, -0.05), (-0.5, 0.15), (-0.24, 0.42), (-0.3, 0.6)]
                else: outline = [(0.03, 0.95), (0.28, 0.55), (0.38, 0.1), (0.24, -0.45), (0.0, -0.95), (-0.24, -0.45), (-0.38, 0.1), (-0.28, 0.55)]
                if col == 3:
                    for x in (-0.55, 0.4): d.line([(c, 1.9 * c), (c + x * 0.5 * c, c), (c + x * c, 0.1 * c)], fill=(214, 214, 214, 255), width=36, joint="curve")
                else:
                    pts = [(c + x * c, c + y * c) for x, y in outline]
                    d.polygon(pts, fill=(222, 222, 222, 255))
                    d.polygon([p for p in pts if p[0] >= c] + [(c, 0.05 * c), (c, 1.95 * c)][::-1], fill=(188, 188, 188, 255))
                    d.line([(c, 0.1 * c), (c, 1.95 * c)], fill=(246, 246, 246, 255), width=14)
                    if col < 2:
                        for y in (0.5, 0.2, -0.1, -0.4):
                            for q in (-1, 1): d.line([(c, c + y * c), (c + q * 0.2 * c, c + (y - 0.18) * c)], fill=(240, 240, 240, 255), width=7)
            sheet.paste(im.resize((s, s), Image.LANCZOS), (col * s, row * s))
    a = np.asarray(sheet).astype(float)
    a[..., :3][a[..., 3] < 8] = 190
    Image.fromarray(a.astype(np.uint8), "RGBA").save(path, optimize=True)


def spray(path):
    """A burst of sea water, 2 x 2: lace of drops and threads, denser at its heart."""
    from PIL import Image, ImageDraw, ImageFilter
    s, k, rng = 256, 3, np.random.default_rng(306)
    out = np.zeros((2 * s, 2 * s, 4), np.uint8)
    out[..., :3] = 255
    yy, xx = np.mgrid[0:s, 0:s] / s * 2 - 1
    for q in range(4):
        im = Image.new("L", (s * k, s * k), 0)
        d = ImageDraw.Draw(im)
        # ragged heaps of drops, each heap leaning its own way
        for _ in range(26):
            c, lean, wide = rng.normal(0, 0.30, 2), rng.uniform(0, math.pi), rng.uniform(0.05, 0.2)
            for _ in range(70):
                a = rng.normal(0, wide, 2) * [1.7, 0.6]
                p = c + [a[0] * math.cos(lean) - a[1] * math.sin(lean), a[0] * math.sin(lean) + a[1] * math.cos(lean)]
                if np.hypot(*p) > 0.93: continue
                p, w = (p + 1) * s * k / 2, rng.exponential(1.7) + 1.0
                d.ellipse([p[0] - w, p[1] - w * rng.uniform(0.7, 1.6), p[0] + w, p[1] + w], fill=int(rng.uniform(90, 240)))
        drops = np.asarray(im.resize((s, s), Image.LANCZOS)).astype(float)
        soft = np.asarray(im.filter(ImageFilter.GaussianBlur(16)).resize((s, s), Image.LANCZOS)).astype(float)
        cloud = 0.35 * smooth(s, 6, rng) + 0.35 * smooth(s, 15, rng) + 0.3 * smooth(s, 40, rng)
        a = (drops * 0.75 + soft * 1.3 * np.clip((cloud - 0.25) / 0.4, 0, 1)) * np.clip((0.96 - np.hypot(xx, yy)) / 0.3, 0, 1)
        y, x = (q // 2) * s, (q % 2) * s
        out[y:y + s, x:x + s, 3] = np.clip(a, 0, 255)
    Image.fromarray(out, "RGBA").save(path, optimize=True)


def canvas(path):
    """Sailcloth: its weave, the seams of its strips and the weather."""
    from PIL import Image
    s, rng = 1024, np.random.default_rng(307)
    y, x = np.mgrid[0:s, 0:s]
    weave = 0.03 * np.sin(x * math.pi / 2) * np.sin(y * math.pi / 2) + 0.03 * (rng.uniform(0, 1, (s, s)) - 0.5)
    seam = np.exp(-((x % 256 - 128) / 2.5) ** 2) * 0.22 + np.exp(-((x % 256 - 140) / 1.6) ** 2) * 0.10
    worn = 0.12 * (smooth(s, 5, rng) - 0.5) + 0.08 * (smooth(s, 22, rng) - 0.5)
    g = 0.86 + weave - seam + worn
    Image.fromarray(np.clip(np.dstack([g * 246, g * 236, g * 214]), 0, 255).astype(np.uint8)).save(path, quality=90)


def cards(out):
    gull_picture(out / "gull_wing.png")
    plumage(out / "plumage.jpg")
    dolphin_picture(out / "dolphin.jpg")
    butterfly_picture(out / "butterflies.png")
    lizard_picture(out / "lizard.jpg")
    particles(out / "bits.png")
    spray(out / "spray.png")
    canvas(out / "canvas.jpg")


# ------------------------------------------------------------------------------------------------ bodies
def loft(mesh, material, rows, sides=20, v0=0.0, v1=1.0, bend=None):
    """A body along z from rows (z, y, half width, half height), its ends closed; u from the belly round, v along it."""
    r = np.asarray(rows, float)
    t = np.linspace(0, 1, len(r))
    fine = np.linspace(0, 1, 4 * len(r))
    q = np.stack([np.interp(fine, t, r[:, i]) for i in range(4)], 1)
    for i in range(1, 4):   # (soft between the rows)
        for _ in range(2): q[1:-1, i] = 0.25 * q[:-2, i] + 0.5 * q[1:-1, i] + 0.25 * q[2:, i]
    a = np.linspace(0, 2 * math.pi, sides + 1)
    p = np.zeros((len(q), sides + 1, 3))
    for i, (z, y, w, h) in enumerate(q): p[i] = np.stack([-np.sin(a) * w + (bend(z) if bend else 0), y - np.cos(a) * h, np.full(len(a), z)], 1)
    along, around = np.gradient(p, axis=0), np.gradient(p, axis=1)
    around[:, 0] = around[:, -1] = p[:, 1] - p[:, -2]
    n = np.cross(around, along)
    centre = np.stack([np.zeros(len(q)) if not bend else np.array([bend(z) for z in q[:, 0]]), q[:, 1], q[:, 0]], 1)[:, None]
    n *= np.sign((n * (p - centre)).sum(-1, keepdims=True) + 1e-12)
    uv = np.stack(np.broadcast_arrays(np.linspace(0, 1, sides + 1)[None], (v0 + (v1 - v0) * fine)[:, None]), -1)
    idx, m = [], sides + 1
    for i in range(len(q) - 1):
        for k in range(sides): idx += [i * m + k, i * m + k + 1, (i + 1) * m + k, i * m + k + 1, (i + 1) * m + k + 1, (i + 1) * m + k]
    outward(mesh, material, p.reshape(-1, 3), n.reshape(-1, 3), uv.reshape(-1, 2), idx)


def outward(mesh, material, p, n, uv, idx):
    """Adds the triangles wound the way their normals look."""
    p, n, i = np.asarray(p, float), np.asarray(n, float), np.asarray(idx).reshape(-1, 3)
    face = np.cross(p[i[:, 1]] - p[i[:, 0]], p[i[:, 2]] - p[i[:, 0]])
    back = (face * n[i].mean(1)).sum(1) < 0
    i[back] = i[back][:, ::-1]
    mesh.add(material, p, n, uv, i.reshape(-1))


def fin(mesh, material, root, tip, chord, end, thick=0.02, up=UP, uv=(0.5, 0.4), sweep=0.0):
    """A fin: a thin blade from root to tip, `chord` long along z at the root and `end` at the tip, swept back."""
    root, tip = np.asarray(root, float), np.asarray(tip, float)
    n = unit(np.cross(tip - root, [0, 0, 1.0]))
    p, m, idx = [], [], []
    for f in (1, -1):
        base = len(p)
        for i in range(7):
            t = i / 6
            c = root + (tip - root) * t + np.array([0, 0, -sweep * t * t])
            long = chord + (end - chord) * t ** 0.8
            for j in range(5):
                s = j / 4 - 0.5
                p.append(c + np.array([0, 0, s * long]) + n * f * thick * (1 - (2 * s) ** 2) * (1 - 0.8 * t)); m.append(n * f + np.array([0, 0, s * 0.8]))
        for i in range(6):
            for j in range(4):
                a = base + i * 5 + j
                idx += [a, a + 1, a + 5, a + 1, a + 6, a + 5]
    outward(mesh, material, p, m, [uv] * len(p), idx)


# ------------------------------------------------------------------------------------------------ the gull
def gull_wing(part, side):
    """`part`: "in" (shoulder at the origin, out to +x * side) or "out" (its wrist at the origin)."""
    mesh = Mesh()
    whole = WRIST + HAND
    s0, s1 = (0.0, WRIST + 0.012) if part == "in" else (WRIST - 0.012, whole)
    ns, nc = 12, 7
    for f in (1, -1):
        p, n, uv = [], [], []
        for i in range(ns + 1):
            s = s0 + (s1 - s0) * i / ns
            lead = 0.045 + 0.05 * math.sin(math.pi * min(s / WRIST, 1.0) * 0.5) - (0.17 * max(0.0, (s - WRIST) / HAND) ** 1.5)
            chord = np.interp(s, [0, 0.1, WRIST, WRIST + 0.2, whole], [0.165, 0.18, 0.165, 0.125, 0.05])
            for j in range(nc + 1):
                c = j / nc
                camber = 0.018 * math.sin(math.pi * min(c * 1.15, 1.0)) * (1 - 0.5 * s / whole)
                skin = 0.011 * math.sqrt(max(0.0, c)) * (1 - c) * 2.4 * (1 - 0.7 * s / whole)
                p.append([side * (s if part == "in" else s - WRIST), camber + f * skin, lead - chord * c])
                n.append([0, f, 0.35 * (0.5 - c) * 2])
                uv.append([s / whole, (0.5 * c * 0.985 + 0.004) + (0.0 if f > 0 else 0.5)])
        idx, m = [], nc + 1
        for i in range(ns):
            for j in range(nc): idx += [i * m + j, i * m + j + 1, (i + 1) * m + j, i * m + j + 1, (i + 1) * m + j + 1, (i + 1) * m + j]
        outward(mesh, "wing", p, n, uv, idx)
    return mesh


def gull(perched):
    """A yellow-legged gull, 0.58 m long. Flying: its middle at the origin. Perched: its feet there."""
    mesh = Mesh()
    lift, tilt = (0.215, 0.20) if perched else (0.0, 0.0)
    rows = [(-0.215, 0.006, 0.012, 0.008), (-0.17, 0.004, 0.034, 0.02), (-0.10, 0.0, 0.056, 0.044), (-0.02, -0.004, 0.072, 0.066), (0.06, -0.002, 0.074, 0.070), (0.12, 0.008, 0.060, 0.058), (0.165, 0.022, 0.044, 0.044)]
    head = [(0.205, 0.034, 0.039, 0.041), (0.238, 0.038, 0.038, 0.040), (0.266, 0.034, 0.028, 0.029), (0.283, 0.029, 0.014, 0.017), (0.288, 0.028, 0.004, 0.006)]
    if perched:   # the neck goes up and the head looks ahead
        rows = rows[:-1] + [(0.158, 0.045, 0.049, 0.052), (0.178, 0.09, 0.039, 0.045)]
        head = [(0.187, 0.122, 0.038, 0.043), (0.208, 0.14, 0.038, 0.042), (0.232, 0.142, 0.029, 0.031), (0.250, 0.138, 0.015, 0.019), (0.255, 0.137, 0.004, 0.006)]
    loft(mesh, "white", rows + head, 22, 0, 2.2)
    beak = np.array([0, head[-1][1] - 0.004, head[-1][0] - 0.012])
    loft(mesh, "bill", [(beak[2], beak[1], 0.010, 0.0125), (beak[2] + 0.03, beak[1] - 0.001, 0.0075, 0.0105), (beak[2] + 0.045, beak[1] - 0.004, 0.006, 0.0105), (beak[2] + 0.058, beak[1] - 0.010, 0.002, 0.004)], 12)
    lathe(mesh, "red", beak + [0, -0.0125, 0.042], [(0, -0.002), (0.0045, 0.0015), (0.003, 0.004), (0, 0.005)], 8)
    eye = np.array([0, head[2][1] + 0.011, head[2][0] - 0.012])
    for x in (-1, 1):
        for name, r, off in (("iris", 0.0062, 0.0300), ("black", 0.0036, 0.0335)):
            c = eye + [x * off, 0, 0]
            a = np.linspace(0, 2 * math.pi, 13)[:-1]
            ring = np.stack([np.full(12, c[0] - x * 0.001), c[1] + r * np.sin(a), c[2] + r * np.cos(a)], 1)
            outward(mesh, name, np.vstack([[c + [x * 0.0012, 0, 0]], ring]), [[x, 0, 0]] * 13, [(0, 0)] * 13, [q for k in range(12) for q in (0, 1 + k, 1 + (k + 1) % 12)])
    for k in range(9):   # the tail, a fan
        a = 0.075 * (k - 4)
        root, tip = np.array([0.008 * (k - 4), 0.006, -0.17]), np.array([0.008 * (k - 4) + 0.15 * math.sin(a), 0.002, -0.17 - 0.15 * math.cos(a)])
        s = unit(np.cross(tip - root, UP)) * 0.017
        for f in (1, -1): outward(mesh, "white", np.array([root - s * 0.7, root + s * 0.7, tip * 0.93 + root * 0.07 + s, tip, tip * 0.93 + root * 0.07 - s]) + UP * (0.0012 * f + 0.0004 * k), [[0, f, 0]] * 5, [(0.1, 0.1), (0.13, 0.1), (0.13, 0.3), (0.115, 0.32), (0.1, 0.3)], [0, 1, 2, 0, 2, 4, 4, 2, 3])
    if perched:
        for x in (-1, 1):   # the folded wing lies over the flank, its black tip past the tail
            p, n, uv = [], [], []
            for i in range(15):
                t = i / 14
                z = 0.125 - 0.43 * t
                body = np.interp(z, [-0.215, -0.17, -0.10, -0.02, 0.06, 0.12], [0.016, 0.036, 0.058, 0.074, 0.076, 0.062])
                tall = 0.088 * math.sin(math.pi * min(0.12 + 0.62 * t, 1.0)) ** 0.7 * (1 - 0.72 * max(0, t - 0.55) / 0.45)
                for j in range(7):
                    a = 1.42 - 1.35 * j / 6 * min(1.0, tall / 0.07)
                    out = max(body, 0.02 * (1.2 - t)) + 0.006
                    p.append([x * (out * math.cos(a) + 0.002), 0.004 + 0.010 * t + (out * 0.95) * math.sin(a) + 0.002, z]); n.append([x * math.cos(a), math.sin(a), 0])
                    uv.append([0.12 + 0.86 * t ** 1.4, 0.46 - 0.4 * j / 6 if t < 0.7 else 0.22 - 0.1 * j / 6])
            idx = []
            for i in range(14):
                for j in range(6): idx += [i * 7 + j, i * 7 + j + 1, i * 7 + 7 + j, i * 7 + j + 1, i * 7 + 8 + j, i * 7 + 7 + j]
            outward(mesh, "wing", p, n, uv, idx)
        c, s = math.cos(tilt), math.sin(tilt)
        for part in mesh.parts.values():   # breast up, then onto its legs
            part[0] = [np.stack([q[:, 0], lift + q[:, 1] * c + q[:, 2] * s, q[:, 2] * c - q[:, 1] * s], 1).astype(np.float32) for q in part[0]]
            part[1] = [np.stack([q[:, 0], q[:, 1] * c + q[:, 2] * s, q[:, 2] * c - q[:, 1] * s], 1).astype(np.float32) for q in part[1]]
        for x in (-1, 1):
            foot = np.array([0.03 * x, 0.004, 0.02])
            tube(mesh, "legs", [foot + [0, 0.165, -0.012], foot + [0, 0.085, -0.02], foot + UP * 0.004], [0.010, 0.0048, 0.0045], 8, 0.3, 1)
            toes = [foot + np.array([0.05 * math.sin(a), 0, 0.055 * math.cos(a)]) for a in (-0.5, 0.0, 0.5)]
            outward(mesh, "legs", [foot, *toes], [UP] * 4, [(0, 0)] * 4, [0, 1, 2, 0, 2, 3])
            for q in toes: tube(mesh, "legs", [foot, q], [0.0036, 0.0024], 5, 0.3, 1)
    return mesh


# ------------------------------------------------------------------------------------- the dolphin and the bass
def dolphin(tail):
    """2.1 m, its middle at the origin; `tail`: what lies behind DOLPHIN_TAIL, turning there."""
    mesh = Mesh()
    rows = [(1.05, -0.055, 0.012, 0.012), (1.02, -0.055, 0.032, 0.024), (0.90, -0.045, 0.042, 0.034), (0.85, -0.02, 0.075, 0.075), (0.76, 0.015, 0.115, 0.125), (0.60, 0.012, 0.15, 0.165), (0.35, 0.0, 0.18, 0.20),
        (0.05, 0.0, 0.185, 0.205), (-0.22, 0.0, 0.155, 0.18), (DOLPHIN_TAIL, 0.004, 0.115, 0.145), (-0.66, 0.008, 0.062, 0.092), (-0.86, 0.01, 0.030, 0.050), (-0.97, 0.01, 0.016, 0.022)]
    z = lambda q: (1.05 - q) / 2.02
    if not tail:
        cut = [r for r in rows if r[0] >= DOLPHIN_TAIL] + [(DOLPHIN_TAIL - 0.05, 0.004, 0.098, 0.128)]
        loft(mesh, "skin", cut, 28, 0, z(DOLPHIN_TAIL))
        fin(mesh, "fin", (0, 0.17, -0.10), (0, 0.41, -0.30), 0.34, 0.05, 0.022, sweep=0.06)
        for x in (-1, 1):
            fin(mesh, "fin", (0.13 * x, -0.12, 0.42), (0.36 * x, -0.27, 0.20), 0.17, 0.04, 0.014, sweep=0.05)
            lathe(mesh, "black", (0.112 * x, 0.0, 0.735), [(0, -0.012), (0.012, 0), (0, 0.012)], 8)
    else:
        cut = [(DOLPHIN_TAIL + 0.05, 0.004, 0.108, 0.138)] + [r for r in rows if r[0] <= DOLPHIN_TAIL]
        loft(mesh, "skin", cut, 28, z(DOLPHIN_TAIL), 1)
        for x in (-1, 1): fin(mesh, "fin", (0.0, 0.01, -0.90), (0.29 * x, 0.01, -1.04), 0.17, 0.03, 0.014, sweep=0.05)
        for part in mesh.parts.values(): part[0] = [q - np.array([0, 0, DOLPHIN_TAIL], np.float32) for q in part[0]]
    return mesh


def bass(cache, tail):
    """Khronos' fish at 0.36 m, its middle at the origin; what lies behind FISH_TAIL turns there."""
    doc, blob = json.loads((cache / "BarramundiFish.gltf").read_text()), (cache / "BarramundiFish.bin").read_bytes()

    def array(i, kind, width):
        a = doc["accessors"][i]; v = doc["bufferViews"][a["bufferView"]]
        return np.frombuffer(blob, kind, a["count"] * width, v.get("byteOffset", 0) + a.get("byteOffset", 0)).reshape(-1, width)
    prim = doc["meshes"][0]["primitives"][0]
    at = prim["attributes"]
    p, n, uv, idx = array(at["POSITION"], np.float32, 3), array(at["NORMAL"], np.float32, 3), array(at["TEXCOORD_0"], np.float32, 2), array(prim["indices"], np.uint16, 1).reshape(-1, 3)
    k = 0.56
    wide = [np.ptp(p[(p[:, 2] > lo) & (p[:, 2] < lo + 0.12), 0]) for lo in (-0.31, 0.19)]
    flip = np.array([-1, 1, -1]) if wide[0] > wide[1] else np.array([1, 1, 1])   # (the thick end is the head: toward +z)
    p, n = (p - [0, 0.143, 0]) * flip * k, n * flip
    z = p[idx].mean(1)[:, 2]
    keep = idx[z < FISH_TAIL + 0.006] if tail else idx[z > FISH_TAIL - 0.006]
    used, new = np.unique(keep, return_inverse=True)
    mesh = Mesh()
    mesh.add("fish", p[used] - ([0, 0, FISH_TAIL] if tail else [0, 0, 0]), n[used], uv[used], new.reshape(-1))
    return mesh


# ------------------------------------------------------------------------------------ butterflies and lizards
def butterfly_wing(kind, side):
    """A wing 1 long (the view gives its size), its hinge at the origin, flat, out to +x * side."""
    mesh = Mesh()
    p, uv = [], []
    for i in range(5):
        for j in range(5):
            u, v = i / 4, j / 4
            p.append([side * u, 0.05 * math.sin(math.pi * u), 0.46 - v]); uv.append([(kind + 0.005 + 0.99 * u) / 2, v])
    idx = [q for i in range(4) for j in range(4) for a in [i * 5 + j] for q in (a, a + 1, a + 5, a + 1, a + 6, a + 5)]
    outward(mesh, "wing", p, [UP] * 25, uv, idx)
    if side > 0:
        loft(mesh, "body", [(0.24, 0, 0.012, 0.012), (0.18, 0, 0.032, 0.034), (0.08, 0, 0.042, 0.05), (-0.04, 0, 0.032, 0.036), (-0.3, -0.02, 0.014, 0.016), (-0.34, -0.02, 0.004, 0.004)], 8)
        for x in (-1, 1): tube(mesh, "body", [(0.01 * x, 0.01, 0.22), (0.09 * x, 0.06, 0.36), (0.13 * x, 0.08, 0.46)], [0.005, 0.004, 0.008], 4, 0.3, 1)
    return mesh


def lizard():
    """A wall lizard of 0.21 m, flat on the ground at the origin, its tail in a bend."""
    mesh = Mesh()

    def bend(z): return 0.010 * math.sin(z * 34) if z > -0.02 else 0.010 * math.sin(-0.02 * 34) + 0.022 * math.sin((z + 0.02) * 30)
    loft(mesh, "skin", [(0.088, 0.0135, 0.003, 0.0025), (0.080, 0.0145, 0.0075, 0.005), (0.066, 0.016, 0.0105, 0.0075), (0.054, 0.0145, 0.0082, 0.0068), (0.036, 0.0125, 0.0115, 0.0088), (0.012, 0.0115, 0.0135, 0.0092), (-0.012, 0.0105, 0.0098, 0.0078), (-0.04, 0.0075, 0.0062, 0.0056), (-0.085, 0.0045, 0.0034, 0.0032), (-0.128, 0.0025, 0.0011, 0.0011)], 14, 0, 1.6, bend)
    for z, reach, way in ((0.040, 0.024, 0.55), (-0.008, 0.028, -0.6)):
        for x in (-1, 1):
            root = np.array([bend(z) + 0.008 * x, 0.0115, z])
            knee = root + [reach * 0.62 * x, 0.004, reach * 0.35 * way]
            foot = np.array([knee[0] + 0.007 * x, 0.002, knee[2] + reach * 0.75 * way])
            tube(mesh, "skin", [root, knee, foot], [0.0042, 0.0030, 0.0019], 7, 0.05, 1)
            for a in (-0.6, -0.2, 0.2, 0.6): tube(mesh, "skin", [foot, foot + np.array([0.010 * math.sin(a + 0.6 * x), -0.0008, 0.010 * math.cos(a) * (1 if way > 0 else 0.6)])], [0.0011, 0.0006], 4, 0.05, 1)
    for x in (-1, 1): lathe(mesh, "black", (bend(0.07) + 0.0088 * x, 0.0185, 0.0705), [(0, -0.0018), (0.0019, 0), (0, 0.0018)], 6)
    return mesh


# ------------------------------------------------------------------------------------------------ the boats
def spar(mesh, material, pts, radii, sides=8, tile=0.8, seed=0):
    """A tube of wood with its grain along it."""
    one = Mesh()
    tube(one, material, pts, radii, sides, tile, seed)
    p, n, uv, idx, _ = one.parts[material]
    mesh.add(material, p[0], n[0], uv[0][:, ::-1] * [0.7, 0.25], idx[0])


def gangway():
    """The way up from the sand to the dock: worn planks on two beams, its head (z = 0, 0.80 m up) at the dock's landward edge and its foot 2.3 m inland (-z)."""
    mesh, rng = Mesh(), np.random.default_rng(97)
    def top(z): return 0.80 + (0.06 - 0.80) * z / 2.3
    for x in (-0.55, 0.55): spar(mesh, "wood", [(x, top(z) - 0.11, -z) for z in (0.0, 1.2, 2.42)], [0.06, 0.065, 0.055], 8, 0.8, 1)
    slope = math.hypot(0.74, 2.3)
    up = np.array([0.0, 2.3, -0.74]) / slope
    axes = np.array([[1.0, 0.0, 0.0], up, np.cross([1.0, 0.0, 0.0], up)])
    z = 0.06
    while z < 2.36:
        w = rng.uniform(0.15, 0.21)
        box(mesh, "wood", np.array([rng.uniform(-0.03, 0.03), top(z + w / 2), -(z + w / 2)]) - up * 0.022, (rng.uniform(1.42, 1.6), 0.042, w - 0.012), axes, rng=rng)
        z += w
    for x in (-0.62, 0.62): spar(mesh, "wood", [(x, -0.35, -0.9), (x, top(0.9) - 0.05, -0.9)], [0.06, 0.05], 8, 0.8, 1)
    return mesh


def llaut(sail):
    """A llaut of 6.4 m: a full double-ended hull, white with a blue strake, decked fore and aft, its mast and yard; under sail, or the sail furled on
    the yard. The water is at y = 0."""
    mesh, rng = Mesh(), np.random.default_rng(311)
    half, ns, nj = 3.2, 40, 14
    zs = np.linspace(-1, 1, ns + 1)

    def beam(t): return 1.12 * max(0.0, 1 - abs(t) ** 2.5) ** 0.75 + 0.035
    def sheer(t): return 0.62 + 0.42 * abs(t) ** 2.2 + 0.08 * max(t, 0) ** 2
    def keel(t): return -0.42 + 0.30 * abs(t) ** 5

    def shell(name, j0, j1, inset, f):
        p, uv = [], []
        for t in zs:
            for j in np.linspace(j0, j1, nj + 1):
                w = beam(t) * math.sin(0.5 * math.pi * min(1, j ** 0.62)) * (0.93 + 0.07 * j)
                y = keel(t) + (sheer(t) - keel(t)) * j ** 1.25
                p.append([0, 0, 0]); p[-1] = [max(w - inset, 0.004), y + (inset * 0.6 if j < 0.3 else 0), t * half * (1 - 0.02 * (1 - j))]; uv.append([t * half * 0.8, j * 1.3])
        q = np.array(p).reshape(ns + 1, nj + 1, 3)
        n = np.cross(np.gradient(q, axis=0), np.gradient(q, axis=1))
        n *= np.sign(n[..., :1] + 1e-9) * f
        idx = [k for i in range(ns) for j in range(nj) for a in [i * (nj + 1) + j] for k in (a, a + 1, a + nj + 1, a + 1, a + nj + 2, a + nj + 1)]
        for x in (1, -1): outward(mesh, name, q.reshape(-1, 3) * [x, 1, 1], n.reshape(-1, 3) * [x, 1, 1], uv, idx)
    shell("white", 0.0, 0.80, 0.0, 1); shell("blue", 0.80, 0.93, -0.012, 1); shell("white", 0.93, 1.0, -0.004, 1); shell("wood", 0.12, 1.0, 0.045, -1)
    for x in (-1, 1): spar(mesh, "wood", [(x * (beam(t) - 0.015), sheer(t) + 0.02, t * half) for t in zs], [0.045] * (ns + 1), 7, 0.8, 1)
    # floor, decks at both ends, thwarts
    def deck(t0, t1, y, name="wood"):
        for t in np.arange(t0, t1, 0.035):
            w = beam(t) * (0.92 if y(t) > 0.3 else 0.72)
            box(mesh, name, (0, y(t), t * half), (2 * w - 0.06, 0.03, 0.104), rng=rng)
    deck(-0.62, 0.52, lambda t: 0.02); deck(0.52, 0.97, lambda t: sheer(t) - 0.07); deck(-0.96, -0.62, lambda t: sheer(t) - 0.10)
    for t in (-0.38, 0.02, 0.34): box(mesh, "wood", (0, 0.42, t * half), (2 * beam(t) - 0.08, 0.045, 0.24), rng=rng)
    spar(mesh, "wood", [(0, -0.1, 3.18), (0, 0.7, 3.22), (0, 1.42, 3.27)], [0.07, 0.075, 0.06], 8, 0.8, 1)   # the stem head
    box(mesh, "blue", (0, 0.35, -3.27), (0.045, 1.25, 0.3), rng=rng)   # the rudder and its tiller
    spar(mesh, "wood", [(0, 1.0, -3.2), (0, 1.08, -2.2)], [0.03, 0.022], 7, 0.6, 1)
    # engine box, crates, a net and its floats
    box(mesh, "white", (0, 0.32, -1.15), (0.72, 0.56, 0.82), rng=rng); box(mesh, "wood", (0, 0.615, -1.15), (0.8, 0.04, 0.9), rng=rng)
    box(mesh, "wood", (0.42, 0.16, 0.62), (0.5, 0.24, 0.36), rng=rng)
    for k in range(60):
        a, r = rng.uniform(0, 2 * math.pi), rng.uniform(0.05, 0.36)
        c = np.array([-0.35 + r * math.cos(a), 0.07 + 0.20 * (1 - r / 0.4) + rng.uniform(0, 0.03), 0.62 + r * math.sin(a)])
        b = c + np.array([-math.sin(a), 0, math.cos(a)]) * 0.22
        tube(mesh, "net", [c, (b + c) / 2 + UP * 0.03, b], [0.016, 0.02, 0.014], 5, 0.3, k)
        if k % 9 == 0: lathe(mesh, "float", c + UP * 0.05, [(0, -0.05), (0.04, -0.03), (0.045, 0), (0.04, 0.03), (0, 0.05)], 10)
    top = np.array([0, 4.3, 0.95])
    spar(mesh, "pole", [(0, 0.0, 0.62), (0, 2.2, 0.80), top], [0.075, 0.066, 0.045], 10, 0.8, 1)
    low, high = (np.array([0.10, 1.05, 2.75]), np.array([0.10, 6.4, -1.55])) if sail else (np.array([0.12, 1.75, 2.35]), np.array([0.12, 1.75, -2.3]))
    yard = [low + (high - low) * t + UP * (0.10 * math.sin(math.pi * t)) for t in np.linspace(0, 1, 9)]
    if sail: spar(mesh, "pole", yard, np.interp(np.linspace(0, 1, 9), [0, 0.4, 1], [0.04, 0.055, 0.022]), 8, 0.8, 1)
    else:
        lathe(mesh, "wood", (0.12, 0.1, -2.25), [(0.03, 0), (0.03, 1.68), (0, 1.7)], 8)   # its crutch
        spar(mesh, "pole", yard, np.interp(np.linspace(0, 1, 9), [0, 0.4, 1], [0.04, 0.055, 0.03]), 8, 0.8, 1)
        t = np.linspace(0.05, 0.93, 34)
        roll = [low + (high - low) * q + np.array([0.015 * math.sin(23 * q), -0.075 - 0.02 * math.sin(41 * q), 0]) for q in t]
        tube(mesh, "canvas", roll, [0.075 + 0.030 * math.sin(math.pi * q) + (-0.022 if i % 5 == 0 else 0.008 * math.sin(9 * i)) for i, q in enumerate(t)], 12, 0.7, 5)
        for i in range(0, 34, 5): tube(mesh, "rope", [roll[i] + np.array([0.09 * math.cos(a), 0.035 + 0.115 * math.sin(a), 0]) for a in np.linspace(0, 2 * math.pi, 9)], [0.009] * 9, 5, 0.3, 1)
    if sail:
        clew = np.array([-0.75, 1.25, -2.75])
        p, uv, m = [], [], 22
        for i in range(m + 1):
            for j in range(m + 1):
                s, t = i / m, j / m
                head = low + (high - low) * (0.03 + 0.95 * s) + UP * (0.10 * math.sin(math.pi * s) - 0.05)
                q = head + (clew - head) * t * (1 if s > 0 else 0.999)
                full = 0.62 * math.sin(math.pi * min(s * 1.05, 1.0)) ** 0.8 * math.sin(math.pi * t ** 0.8)
                p.append(q + np.array([-full, 0, 0.04 * math.sin(9 * s) * t])); uv.append([s * 2.6, t * 2.0 * (0.4 + s)])
        q = np.array(p).reshape(m + 1, m + 1, 3)
        n = np.cross(np.gradient(q, axis=0), np.gradient(q, axis=1))
        n /= np.maximum(np.linalg.norm(n, axis=-1, keepdims=True), 1e-9)
        idx = [k for i in range(m) for j in range(m) for a in [i * (m + 1) + j] for k in (a, a + 1, a + m + 1, a + 1, a + m + 2, a + m + 1)]
        for f in (1, -1): outward(mesh, "canvas", (q + n * 0.004 * f).reshape(-1, 3), (n * f).reshape(-1, 3), uv, idx)
        for a, b in ((clew, (-0.9, 0.95, -2.95)), (low, (0.0, 1.0, 3.1))): tube(mesh, "rope", [a, b], [0.012, 0.012], 5, 0.3, 1)
    for a, b in ((top - UP * 0.1, (1.02, 0.75, 0.0)), (top - UP * 0.1, (-1.02, 0.75, 0.0)), (top - UP * 0.05, (0, 1.1, 3.1))): tube(mesh, "rope", [np.asarray(a, float), np.asarray(b, float)], [0.010, 0.010], 5, 0.3, 1)
    return mesh


def buoy(tone):
    """A net buoy with its eye, half in the water, and weed at its waist."""
    mesh = Mesh()
    lathe(mesh, tone, (0, -0.17, 0), [(0, 0), (0.09, 0.015), (0.165, 0.08), (0.2, 0.17), (0.19, 0.26), (0.13, 0.345), (0.055, 0.385), (0.05, 0.42), (0, 0.425)], 22)
    tube(mesh, "rope", [(0.045 * math.cos(a), 0.29 + 0.05 * math.sin(a), 0) for a in np.linspace(-0.3, math.pi + 0.3, 10)], [0.012] * 10, 6, 0.3, 1)
    lathe(mesh, "weed", (0, -0.17, 0), [(0.0, -0.004), (0.094, 0.011), (0.170, 0.078), (0.190, 0.120), (0.203, 0.165), (0.202, 0.178)], 22)
    return mesh


# ------------------------------------------------------------------------------------------- the washing line
LINE = 4.6


def washing_posts():
    mesh = Mesh()
    for x in (-LINE / 2, LINE / 2):
        spar(mesh, "pole", [(x, -0.3, 0), (x * 1.004, 0.9, 0.01), (x * 1.012, 1.98, 0)], [0.055, 0.048, 0.042], 9, 0.8, int(x + 9))
        spar(mesh, "pole", [(x * 1.012, 1.88, -0.30), (x * 1.012, 1.90, 0.30)], [0.026, 0.026], 7, 0.8, 1)
        tube(mesh, "rope", [(x * 1.012, 1.9, 0), (x * 1.3, -0.02, 0)], [0.008, 0.008], 5, 0.3, 1)
    tube(mesh, "rope", [(x, 1.9 - sag(x), 0) for x in np.linspace(-LINE / 2, LINE / 2, 21)], [0.008] * 21, 5, 0.3, 1)
    return mesh


def sag(x): return 0.10 * (1 - (2 * x / LINE) ** 2)


def cloth(wide, tall, material, seed, stripes=False):
    """A cloth hung from its upper edge (at the origin), a fold over the line, its pegs, blown a little toward +z."""
    mesh, rng = Mesh(), np.random.default_rng(seed)
    a, b = rng.uniform(0, 6, 2)
    m, k = 18, 14
    p, uv = [], []
    for i in range(m + 1):
        for j in range(k + 1):
            u, v = i / m - 0.5, j / k
            fold = 0.035 * math.sin(u * 15 + a + 1.2 * v) * (0.35 + v) + 0.02 * math.sin(u * 31 + b) * v
            p.append([u * wide * (1 - 0.05 * v), -tall * v + 0.02 * math.sin(u * 9 + b) * v, 0.09 * v ** 1.4 + fold]); uv.append([u * wide * 0.8, v * tall * 0.8])
    q = np.array(p).reshape(m + 1, k + 1, 3)
    n = np.cross(np.gradient(q, axis=1), np.gradient(q, axis=0))
    n /= np.linalg.norm(n, axis=-1, keepdims=True)
    for j in range(k):
        name = material if not stripes or j % 4 != 3 else "stripe"
        idx = [z for i in range(m) for c in [i * (k + 1) + j] for z in (c, c + 1, c + k + 1, c + 1, c + k + 2, c + k + 1)]
        for f in (1, -1): outward(mesh, name, (q + n * 0.003 * f).reshape(-1, 3), (n * f).reshape(-1, 3), uv, idx)
    for x in (-0.42, 0.0, 0.42) if wide > 0.8 else (-0.38, 0.38): box(mesh, "wood", (x * wide, 0.005, 0), (0.014, 0.085, 0.026))
    return mesh


def hanging_lantern():
    """An oil lantern on its chain, the hook at the origin."""
    mesh, glass = Mesh(), Mesh()
    lantern(mesh, glass, (0, -0.72, 0), 1.0, 0.30)
    return mesh, glass


# ---------------------------------------------------------------------------------------------------- build
def download(cache):
    import urllib.request
    for end in (".gltf", ".bin", "_baseColor.png", "_normal.png"):
        to = cache / f"BarramundiFish{end}"
        if not to.exists(): to.write_bytes(urllib.request.urlopen(FISH + end, timeout=60).read())


def build(out, tex_dir, cache, tex):
    from PIL import Image
    download(cache)
    for end, name in (("baseColor", "bass_albedo.jpg"), ("normal", "bass_normal.jpg")): Image.open(cache / f"BarramundiFish_{end}.png").convert("RGB").resize((1024, 1024), Image.LANCZOS).save(tex_dir / name, quality=91)

    def maps(name, color=(1, 1, 1)): return {**{k: f"{tex}/{name}_{k}.jpg" for k in ("albedo", "normal", "arm")}, "color": list(color)}
    mats = {
        "wing": {"albedo": f"{tex}/gull_wing.png", "cutout": True, "roughness": 0.85}, "white": {"albedo": f"{tex}/plumage.jpg", "roughness": 0.9}, "bill": {"color": [0.80, 0.46, 0.05], "roughness": 0.45}, "legs": {"color": [0.72, 0.45, 0.10], "roughness": 0.6},
        "red": {"color": [0.6, 0.04, 0.02], "roughness": 0.45}, "iris": {"color": [0.72, 0.56, 0.16], "roughness": 0.25}, "black": {"color": [0.012, 0.012, 0.014], "roughness": 0.2}}
    sea = {"skin": {"albedo": f"{tex}/dolphin.jpg", "roughness": 0.28}, "fin": {"color": [0.04, 0.052, 0.068], "roughness": 0.3}, "black": mats["black"], "fish": {"albedo": f"{tex}/bass_albedo.jpg", "normal": f"{tex}/bass_normal.jpg", "color": [0.55, 0.58, 0.6], "roughness": 0.6}}
    fly = {"wing": {"albedo": f"{tex}/butterflies.png", "cutout": True, "roughness": 0.8}, "body": {"color": [0.03, 0.024, 0.016], "roughness": 0.9}}
    boat = {"white": maps("plaster", (0.92, 0.92, 0.88)), "blue": maps("paint", (0.16, 0.42, 0.80)), "wood": maps("wood", (0.95, 0.80, 0.62)), "pole": maps("wood", (1.0, 0.78, 0.52)), "rope": maps("wood", (1.0, 0.86, 0.62)), "net": maps("wood", (0.34, 0.52, 0.44)),
        "float": {"color": [0.72, 0.20, 0.04], "roughness": 0.6}, "canvas": {"albedo": f"{tex}/canvas.jpg", "roughness": 0.95}, "weed": maps("moss", (0.6, 0.62, 0.4)), "orange": maps("plaster", (0.90, 0.24, 0.04)), "pale": maps("plaster", (0.95, 0.90, 0.78)),
        "linen": {"albedo": f"{tex}/canvas.jpg", "color": [1.0, 1.0, 1.0], "roughness": 0.95}, "indigo": {"albedo": f"{tex}/canvas.jpg", "color": [0.14, 0.24, 0.44], "roughness": 0.95}, "ochre": {"albedo": f"{tex}/canvas.jpg", "color": [0.80, 0.42, 0.14], "roughness": 0.95},
        "stripe": {"albedo": f"{tex}/canvas.jpg", "color": [0.52, 0.10, 0.06], "roughness": 0.95}, "iron": maps("brass", (0.28, 0.25, 0.22))}
    count = {}

    def save(name, mesh, materials):
        mesh.save(out / f"{name}.gltf", materials)
        count[name] = mesh.triangles()
    save("gull", gull(True), mats); save("gull_body", gull(False), mats)
    for part in ("in", "out"):
        for side, name in ((1, ""), (-1, "_left")): save(f"gull_wing_{part}{name}", gull_wing(part, side), mats)
    for tail in (False, True):
        save("dolphin" + ("_tail" if tail else ""), dolphin(tail), sea)
        save("bass" + ("_tail" if tail else ""), bass(cache, tail), sea)
    for kind in (0, 1):
        for side, name in ((1, ""), (-1, "_left")): save(f"butterfly_{kind}{name}", butterfly_wing(kind, side), fly)
    save("lizard", lizard(), {"skin": {"albedo": f"{tex}/lizard.jpg", "roughness": 0.7}, "black": mats["black"]})
    save("llaut", llaut(False), boat); save("llaut_sail", llaut(True), boat)
    save("gangway", gangway(), boat)
    save("buoy_0", buoy("orange"), boat); save("buoy_1", buoy("pale"), boat)
    save("washing_posts", washing_posts(), boat)
    save("cloth_0", cloth(1.25, 1.15, "linen", 1), boat); save("cloth_1", cloth(0.62, 0.8, "indigo", 2), boat); save("cloth_2", cloth(0.85, 0.7, "linen", 3, True), boat); save("cloth_3", cloth(0.5, 0.62, "ochre", 4), boat)
    mesh, glass = hanging_lantern()
    save("lantern_hung", mesh, boat); save("lantern_hung_glass", glass, {"glass": {"color": [0.8, 0.42, 0.12], "roughness": 0.4, "emissive": [2.2, 0.95, 0.25]}})
    return count
