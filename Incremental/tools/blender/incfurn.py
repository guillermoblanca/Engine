"""Shapes shared by the furniture of the house (models/inc_furn_*.py, propuesta-casa-y-dormir.md 4.1). Runs inside Blender with incmodel.

The furniture's contract (the house's slots, IncrementalApp ElementMatrix): engine axes, metres, real size; the origin on the floor under
the piece's centre (y = 0 its base), its front (the side the player uses) toward +Z. A wall piece (shutters, the island board, the tool
rack) stands on the floor too: its back at its footprint's -Z edge, which goes against the wall; its height is from the floor.
"""
import math
import bmesh
import incmodel as I
from mathutils import Matrix, Vector


def lathe(profile, sides=10, cap_bottom=True, cap_top=False):
    """A body of revolution about +Y: profile is [(radius, y), ...] from the bottom up (a jar, a vase, a bowl)."""
    bm = bmesh.new()
    rings = []
    for r, y in profile:
        rings.append([bm.verts.new((r * math.cos(2 * math.pi * s / sides), y, r * math.sin(2 * math.pi * s / sides))) for s in range(sides)])
    for a, b in zip(rings, rings[1:]):
        for s in range(sides):
            bm.faces.new((a[s], b[s], b[(s + 1) % sides], a[(s + 1) % sides]))
    if cap_bottom: bm.faces.new(list(reversed(rings[0])))
    if cap_top: bm.faces.new(rings[-1])
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    return bm


def legs(name, mid, w, d, h, t, shade=1.0, splay=0.0, R=None):
    """Four squared legs under a top of w x d at height h, `t` thick, inset a little; splay leans their feet out."""
    for sx in (-1, 1):
        for sz in (-1, 1):
            x, z = sx * (w / 2 - t * 0.9), sz * (d / 2 - t * 0.9)
            s = shade * (R.uniform(0.92, 1.06) if R else 1.0)
            I.beam(name, mid, (x + sx * splay, 0.0, z + sz * splay), (x, h, z), t, shade=s, bevel=0.0)


def straw_tufts(name, R, centre, half, y, n, mid="inc_dry_grass", length=0.12):
    """Wisps of straw poking out of a mattress's edge: thin flat blades (two triangles each... as tiny boxes)."""
    cx, cz = centre
    for i in range(n):
        side = R.choice((-1, 1))
        if R.random() < 0.5:
            x, z = cx + side * half[0], cz + R.uniform(-half[1], half[1])
            yaw = 90 + R.uniform(-40, 40)
        else:
            x, z = cx + R.uniform(-half[0], half[0]), cz + side * half[1]
            yaw = R.uniform(-40, 40)
        I.add(name, I.bm_box(0.012, 0.006, length), mid, R.uniform(0.92, 1.0),
              I.engine_matrix((x, y + R.uniform(-0.03, 0.02), z), (R.uniform(-20, 20), yaw, 0)))


def pillow(name, mid, centre, size, shade=1.0, rot=(0, 0, 0)):
    """A soft cushion: a box rounded by a generous bevel."""
    return I.add(name, I.bm_box(size[0], size[1], size[2], min(size) * 0.42), mid, shade, I.engine_matrix(centre, rot))


def barrel(R, m, r0=0.3, belly=0.05, h=0.8, staves=12, mid="inc_wood", hoop_mid="inc_steel", lid=True):
    """A barrel standing on its base at the origin of the engine matrix m: staves in alternating shades (as quads of a lathe), two hoops near
    each end, a lid of boards."""
    rows = 4
    for s in range(staves):
        a0, a1 = 2 * math.pi * s / staves, 2 * math.pi * (s + 1) / staves
        bm = bmesh.new()
        grid = []
        for k in range(rows + 1):
            t = k / rows
            r = r0 + belly * math.sin(math.pi * t)
            grid.append((bm.verts.new((r * math.cos(a0), h * t, r * math.sin(a0))), bm.verts.new((r * math.cos(a1), h * t, r * math.sin(a1)))))
        for k in range(rows):
            bm.faces.new((grid[k][0], grid[k + 1][0], grid[k + 1][1], grid[k][1]))
        bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
        I.add("Stave", bm, mid, (0.84, 0.92, 1.0)[s % 3] * R.uniform(0.97, 1.0), m)
    for t in (0.1, 0.9):
        r = r0 + belly * math.sin(math.pi * t) + 0.008
        I.add("Hoop", I.bm_ring(r, 0.016, staves, "y", 0.045), hoop_mid, 0.56, m @ Matrix.Translation((0, h * t, 0)))
    if lid:
        I.add("Lid", I.bm_cyl(r0 - 0.01, r0 - 0.01, 0.02, staves), mid, 0.78, m @ Matrix.Translation((0, h - 0.035, 0)))
