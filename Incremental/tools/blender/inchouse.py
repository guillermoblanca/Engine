"""Shapes for the player's house walls (models/inc_house_walls_patched.py F1, inc_house_walls_stone.py F2-F5). Runs inside Blender with
incmodel.

The house's body (isla_v3.py HB): 8 x 6.5 m centred at x = HB, walls 0.5 thick, so the outer faces are x = HB -+ 4 and z = -+3.25. The
wall boxes are the primitives' exactly (colliders.json copies them); everything here is dressing laid on their faces, a few centimetres
proud at most, and the footings that run down under the ground (so a dip of the terrain at a corner does not show a gap).
"""
import math
import incmodel as I

HB = -1.5
HX, HZ, T = 4.0, 3.25, 0.5

# the outer faces: name -> (along axis, fixed axis value, outward normal (nx, nz), along range (u0, u1))
FACES = {
    "back":  ("x", -HZ, (0, -1), (HB - HX, HB + HX)),
    "front": ("x", HZ, (0, 1), (HB - HX, HB + HX)),
    "left":  ("z", HB - HX, (-1, 0), (-HZ, HZ)),
    "right": ("z", HB + HX, (1, 0), (-HZ, HZ)),
}


def on_face(face, u, y, proud, along, high, mid, shade, bevel=0.0, depth=None, name="Dress", rot_z=0.0):
    """A block on an outer face: centred at `u` along the face and at height y, `along` x `high`, standing `proud` out of the face
    (its back sunk 1 cm into the wall, so no seam shows); depth overrides the thickness."""
    axis, fixed, (nx, nz), _ = FACES[face]
    d = depth if depth is not None else proud + 0.01
    c = proud - d / 2
    if axis == "x":
        pos, size = (u, y, fixed + nz * c), (along, high, d)
    else:
        pos, size = (fixed + nx * c, y, u), (d, high, along)
    return I.add(name, I.bm_box(size[0], size[1], size[2], bevel), mid, shade, I.engine_matrix(pos, (0, 0, rot_z) if axis == "x" else (rot_z, 0, 0)))


def courses(face, u0, u1, y0, y1, ch, R, mid, shades, proud=(0.015, 0.035), gaps=(), bevel=0.02, name="Block", lime=None, width=(0.3, 0.7)):
    """Blocks laid in courses on a face between u0..u1 and y0..y1 (each course ch high, joints staggered), skipping the gaps (u0, u1, y0, y1);
    lime: (mid, chance) for blocks of old whitewash left on the stones."""
    y = y0
    row = 0
    while y < y1 - 0.02:
        h = min(ch * R.uniform(0.85, 1.1), y1 - y)
        u = u0 - (R.uniform(0.1, 0.25) if row % 2 else 0.0)
        while u < u1 - 0.02:
            w = R.uniform(*width)
            a, b = max(u, u0), min(u + w, u1)
            cu, cy = (a + b) / 2, y + h / 2
            if b - a > 0.08 and not any(g0 < cu < g1 and gy0 < cy < gy1 for g0, g1, gy0, gy1 in gaps):
                m, s = mid, R.uniform(*shades)
                if lime and R.random() < lime[1]: m, s = lime[0], R.uniform(0.86, 1.0)
                on_face(face, cu, cy, R.uniform(*proud), b - a - 0.025, h - 0.025, m, s, bevel, name=name)
            u += w
        y += h
        row += 1


def quoins(R, y0, y1, mid="inc_limestone", shades=(0.84, 1.0), ch=0.32, long=0.55, short=0.32, proud=0.03, corners=None):
    """Dressed corner stones up the four outer corners, long and short in turn on each face (the toothing of a cortijo's corner)."""
    corners = corners or [("front", "left"), ("front", "right"), ("back", "left"), ("back", "right")]
    for fa, fb in corners:
        y, k = y0, 0
        while y < y1 - 0.05:
            h = min(ch, y1 - y)
            s = R.uniform(*shades)
            for face, other, length in ((fa, fb, long if k % 2 == 0 else short), (fb, fa, short if k % 2 == 0 else long)):
                lo, hi = FACES[face][3]
                # the end of this face where the other face is
                o = FACES[other][1]
                end = o
                sign = 1 if end > (lo + hi) / 2 else -1
                u = end - sign * (length / 2) + sign * proud / 2
                on_face(face, u, y + h / 2, proud, length + proud, h - 0.03, mid, s, 0.02, name="Quoin")
            y += h
            k += 1


def window(face, u, sill, w, h, R, recess_mid="inc_pine_bark", frame_mid="inc_limestone", inside=True, recess_shade=0.44):
    """A window on a face: a dark recess (the opening, painted on the box in dark pine: the shadow inside), a limestone sill standing out, a lintel and thin jambs; the same
    recess on the inner face if `inside`."""
    on_face(face, u, sill + h / 2, 0.006, w, h, recess_mid, recess_shade, name="Window")
    on_face(face, u, sill - 0.04, 0.07, w + 0.22, 0.08, frame_mid, R.uniform(0.9, 1.0), 0.012, name="Sill")
    on_face(face, u, sill + h + 0.07, 0.03, w + 0.2, 0.14, frame_mid, R.uniform(0.86, 0.96), 0.01, name="Window Lintel")
    for s in (-1, 1):
        on_face(face, u + s * (w / 2 + 0.04), sill + h / 2, 0.018, 0.08, h, frame_mid, 0.92, 0.0, name="Window Jamb")
    if inside:
        axis, fixed, (nx, nz), _ = FACES[face]
        # the inner face is T inward: the same recess painted on it, lighter (the light coming in)
        if axis == "x":
            pos = (u, sill + h / 2, fixed - nz * (T + 0.008))
            I.add("Window In", I.bm_box(w, h, 0.004), recess_mid, 0.6, I.engine_matrix(pos))
        else:
            pos = (fixed - nx * (T + 0.008), sill + h / 2, u)
            I.add("Window In", I.bm_box(0.004, h, w), recess_mid, 0.6, I.engine_matrix(pos))


def board_leaf(name, mid, hinge, width, height, y0, open_deg, R, boards=3, toward=1, thick=0.04, batten_shade=0.76):
    """A door or shutter leaf of vertical boards with two battens, hinged at `hinge` (x, z), closed along +x*toward, turned open_deg about
    the hinge (positive opens toward -z, into the house for a front door)."""
    M = I.engine_matrix((hinge[0], 0, hinge[1]), (0, open_deg * toward, 0))
    bw = width / boards
    for k in range(boards):
        I.add(name, I.bm_box(bw - 0.008, height, thick, 0.006), mid, R.uniform(0.86, 1.0), M @ I.engine_matrix((toward * bw * (k + 0.5), y0 + height / 2, 0)))
    for y in (y0 + 0.25, y0 + height - 0.25):
        I.add(name + " Batten", I.bm_box(width - 0.06, 0.1, 0.03), mid, batten_shade, M @ I.engine_matrix((toward * width / 2, y, -thick / 2 - 0.012)))


def gable(name, x, y0, apex, thick, mid, shade, half=HZ):
    """A gable wall's triangle on the side wall at x: from its top y0 across z = -half..half up to `apex` at z = 0, `thick` across x (it
    closes the triangle under the roof's two slopes, which the primitive roof left open)."""
    bm = I.bmesh.new()
    pts = [(-half, y0), (half, y0), (0.0, apex)]
    a = [bm.verts.new((x - thick / 2, y, z)) for z, y in pts]
    b = [bm.verts.new((x + thick / 2, y, z)) for z, y in pts]
    bm.faces.new(a); bm.faces.new(list(reversed(b)))
    for i in range(3):
        j = (i + 1) % 3
        bm.faces.new((a[i], a[j], b[j], b[i]))
    I.bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    return I.add(name, bm, mid, shade, None)


def inner(face, u0, u1, y0, y1, mid, shade, proud=0.004, name="Lining", thick=T):
    """A lining on the inner face of a wall (`thick` in from the outer face): whitewash or a painted band, u0..u1 along it, y0..y1."""
    axis, fixed, (nx, nz), _ = FACES[face]
    d = proud + 0.01
    c = thick + proud - d / 2        # inward from the outer face to the lining's centre
    if axis == "x":
        pos, size = ((u0 + u1) / 2, (y0 + y1) / 2, fixed - nz * c), (u1 - u0, y1 - y0, d)
    else:
        pos, size = (fixed - nx * c, (y0 + y1) / 2, (u0 + u1) / 2), (d, y1 - y0, u1 - u0)
    return I.add(name, I.bm_box(size[0], size[1], size[2]), mid, shade, I.engine_matrix(pos))


# the inside of the walls (the lead, 2026-12-22): warm whitewash over an almagre (red ochre) zocalo, as a cortijo's rooms; the inside is lit
# by the sky's light alone, so plain lime reads grey and cold there
ZOC_IN = 0.75
INNER_U = {"back": (HB - HX + T, HB + HX - T), "front": (HB - HX + T, HB + HX - T), "left": (-HZ + T, HZ - T), "right": (-HZ + T, HZ - T)}


def inner_room(top, gaps=(), faces=("back", "front", "left", "right"), lime_shade=1.0, zoc_mid="inc_terracotta", zoc_shade=0.92, thick=None):
    """The inner whitewash to `top` and the almagre zocalo with a dark line over it, on each inner face, skipping the doorway gaps
    ((face, u0, u1) pieces left bare)."""
    for face in faces:
        u0, u1 = INNER_U[face]
        spans = [(u0, u1)]
        for gf, g0, g1 in gaps:
            if gf != face: continue
            spans = [s for a, b in spans for s in ((a, min(b, g0)), (max(a, g1), b)) if s[1] - s[0] > 0.02]
        for a, b in spans:
            k = (thick or {}).get(face, T)
            inner(face, a, b, ZOC_IN, top, "inc_lime", lime_shade, 0.004, "Lining", k)
            inner(face, a, b, 0.0, ZOC_IN, zoc_mid, zoc_shade, 0.006, "Zocalo In", k)
            inner(face, a, b, ZOC_IN - 0.02, ZOC_IN + 0.02, zoc_mid, zoc_shade * 0.62, 0.008, "Zocalo Line", k)
