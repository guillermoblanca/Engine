"""The hand tools of La isla que se hace sola, as shapes for the first-person tool models (inc_axe, inc_pick, inc_hand_saw, inc_crosscut_saw)
and for what the automatons carry. Runs inside Blender with incmodel.

The tool's own frame (the first-person hand's contract, IncrementalApp AddHand): the handle along +Y from the origin (its bottom end), the
point y = 0.22 in the fist; the working edge (the axe's bit, the pick's point, the saws' teeth) toward -X and the flat faces toward +-Z,
so that in the hand the camera sees the tool's profile and the edge leads the chop (the swing rolls the head toward -X onto the
crosshair). Every function takes M, the matrix from the tool's frame to the model's (engine axes), and `k`, a scale.
"""
import math
import bmesh
import incmodel as I
from mathutils import Matrix, Vector


# the iron of the heads: a warm grey that is not metallic. inc_iron (metallic 0.3) mirrors the sky and reads navy blue in first person,
# the director's "caja azul" (2026-12-22); inc_stone_grey at 0.8 still went blue in the shade under the sky's light (the lead, 2026-12-22),
# so the heads are inc_steel, the palette's "Acero mate": a warmer steel grey, matte
HEAD_MID, HEAD_SHADE = "inc_steel", 1.0
# the honed edges, the points and the saws' blades: a pale warm grey (inc_limestone, the palette's "Caliza sucia"); inc_tin (metallic 0.4,
# bluish) mirrored the sky and read blue-white like the heads did
EDGE_MID = "inc_limestone"


def frame(origin, ydir, xhint):
    """The matrix whose +Y is ydir and +X is xhint made square to it, at origin (engine axes)."""
    y = Vector(ydir).normalized()
    x = Vector(xhint)
    x = (x - y * x.dot(y)).normalized()
    z = x.cross(y)
    m = Matrix((x, y, z)).transposed().to_4x4()
    m.translation = Vector(origin)
    return m


def prism(profile, thick):
    """A flat piece: the polygon `profile` ((x, y) in order) given a thickness along z, thick(x, y) at each point (a wedge thins to its
    edge). Triangulated (the profile may be concave: the saw's teeth)."""
    bm = bmesh.new()
    front = [bm.verts.new((x, y, thick(x, y) / 2)) for x, y in profile]
    back = [bm.verts.new((x, y, -thick(x, y) / 2)) for x, y in profile]
    n = len(profile)
    bm.faces.new(front)
    bm.faces.new(list(reversed(back)))
    for i in range(n):
        j = (i + 1) % n
        bm.faces.new((front[j], front[i], back[i], back[j]))
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    bmesh.ops.triangulate(bm, faces=[f for f in bm.faces if len(f.verts) > 4])
    return bm


def _scale(k):
    return Matrix.Diagonal((k, k, k, 1.0))


def handle(M, k, length, r=0.026, mid="inc_wood", shade=1.06, curve=0.014, knob=True, sides=7, name="Handle"):
    """A wooden handle along +Y with a gentle S curve and a swelling knob at its bottom end (it does not slip from the fist)."""
    ys = [0.0, 0.04, 0.25 * length, 0.55 * length, 0.8 * length, length]
    xs = [0.0, 0.0, curve, 0.0, -curve, 0.0]
    rs = [r * 1.55, r * 1.05, r, r * 0.92, r * 0.95, r * 1.0]
    if not knob: rs[0] = rs[1] = r
    pts = [(x, y, 0) for x, y in zip(xs, ys)]
    I.add(name, I.bm_tube(pts, rs, sides=sides, wobble=0.0), mid, shade, M @ _scale(k))


def axe(M, k=1.0, length=0.8, head=1.0, edge_mid=EDGE_MID, head_mid=HEAD_MID, handle_mid="inc_wood", head_shade=HEAD_SHADE):
    """A felling axe: the curved handle and a broad iron head near its top, its bit flaring to a bright curved edge toward -X, the poll
    (the back) a squared block toward +X. head_shade: the head's shade (HEAD_MID)."""
    handle(M, k, length, mid=handle_mid)
    hy = length - 0.09
    s = head
    # the head's profile (x, y) round the handle: poll on +X, the cheek, the bit flaring down (a little beard) to the edge on -X
    edge_x = -0.2 * s
    prof = [(0.06 * s, 0.045 * s), (0.0, 0.05 * s), (-0.09 * s, 0.06 * s), (edge_x, 0.1 * s),
            (edge_x - 0.012 * s, 0.04 * s), (edge_x - 0.014 * s, -0.03 * s), (edge_x, -0.12 * s),
            (-0.1 * s, -0.07 * s), (0.0, -0.05 * s), (0.06 * s, -0.045 * s)]
    thick = lambda x, y: max(0.012 * s, 0.06 * s * (1.0 - max(0.0, -x) / (0.24 * s)) + 0.012 * s * (x > 0))
    I.add("Head", prism(prof, thick), head_mid, head_shade, M @ _scale(k) @ Matrix.Translation((0, hy, 0)))
    if edge_mid:
        # the honed edge: a bright strip along the bit, just proud of the iron
        e = [(edge_x + 0.032 * s, 0.085 * s), (edge_x, 0.1 * s), (edge_x - 0.012 * s, 0.04 * s), (edge_x - 0.014 * s, -0.03 * s),
             (edge_x, -0.12 * s), (edge_x + 0.034 * s, -0.1 * s), (edge_x + 0.02 * s, -0.03 * s), (edge_x + 0.02 * s, 0.04 * s)]
        I.add("Edge", prism(e, lambda x, y: 0.02 * s), edge_mid, 1.0, M @ _scale(k) @ Matrix.Translation((0, hy, 0)))
    # the wedge's top over the eye
    I.add("Handle Top", I.bm_cyl(0.022, 0.02, 0.03, 6), handle_mid, 0.8, M @ _scale(k) @ Matrix.Translation((0, length, 0)))


def sledge(M, k=1.0, length=0.75, head_mid=HEAD_MID, handle_mid="inc_wood", head_shade=HEAD_SHADE):
    """A stonemason's sledge: a straight handle and a squared iron head across it, its faces bevelled."""
    handle(M, k, length, curve=0.0, mid=handle_mid)
    I.add("Head", I.bm_box(0.3, 0.12, 0.12, 0.025), head_mid, head_shade, M @ _scale(k) @ Matrix.Translation((0, length - 0.04, 0)))
    for s in (-1, 1):
        I.add("Head Face", I.bm_cyl(0.05, 0.05, 0.02, 8, axis="x"), head_mid, head_shade * 1.15,
              M @ _scale(k) @ Matrix.Translation((s * 0.15 - (0.02 if s < 0 else 0), length - 0.04, 0)))


def pick(M, k=1.0, length=0.85, head_mid=HEAD_MID, handle_mid="inc_wood", tip_mid=EDGE_MID, head_shade=HEAD_SHADE):
    """A miner's pick: the handle and a curved iron head across it, a long point toward -X and a flat chisel toward +X, both curving down."""
    handle(M, k, length, curve=0.01, mid=handle_mid)
    hy = length - 0.06
    pts = [(-0.34, hy - 0.08, 0), (-0.2, hy - 0.005, 0), (0.0, hy + 0.03, 0), (0.18, hy, 0), (0.3, hy - 0.06, 0)]
    rs = [0.006, 0.026, 0.038, 0.03, 0.022]
    I.add("Head", I.bm_tube(pts, rs, sides=6, wobble=0.0, cap_bottom=False), head_mid, head_shade, M @ _scale(k))
    # the bright point and the chisel's edge
    I.add("Point", I.bm_cyl(0.012, 0.0, 0.05, 6), tip_mid, 1.0, M @ _scale(k) @ frame((-0.33, hy - 0.075, 0), (-0.9, -0.45, 0), (0, 1, 0)))
    I.add("Chisel", I.bm_box(0.04, 0.012, 0.07, 0.0), tip_mid, 1.0, M @ _scale(k) @ I.engine_matrix((0.31, hy - 0.07, 0), (0, 0, 30)))
    I.add("Collar", I.bm_cyl(0.045, 0.045, 0.1, 8), head_mid, head_shade * 0.85, M @ _scale(k) @ Matrix.Translation((0, hy - 0.05, 0)))


def _teeth(x_edge, y0, y1, n, depth, belly=0.0, x_top=None):
    """Points down a saw's toothed edge on its -X side, from y1 to y0: n teeth `depth` deep, the edge at x_edge (at y0) slanting to x_top
    (at y1, default the same) and bowed out by `belly` at its middle."""
    x_top = x_edge if x_top is None else x_top
    pts = []
    for i in range(2 * n + 1):
        t = 1.0 - i / (2 * n)
        y = y0 + (y1 - y0) * t
        bow = belly * math.sin(math.pi * t)
        x = x_edge + (x_top - x_edge) * t - bow - (depth if i % 2 == 1 else 0.0)
        pts.append((x, y))
    return pts


def hand_saw(M, k=1.0, grip_mid="inc_wood", blade_mid=EDGE_MID, rivet_mid="inc_copper"):
    """A panel hand saw: a closed wooden grip round the fist (y 0.1-0.34), the blade from it up to 0.95 m tapering, teeth on -X."""
    T = M @ _scale(k)
    # the grip: the bar in the fist, the frame behind it, the horn on top
    I.add("Grip", I.bm_box(0.045, 0.24, 0.04, 0.012), grip_mid, 1.0, T @ Matrix.Translation((0, 0.22, 0)))
    I.add("Grip Back", I.bm_box(0.04, 0.3, 0.04, 0.012), grip_mid, 0.9, T @ Matrix.Translation((0.08, 0.22, 0)))
    I.add("Grip Top", I.bm_box(0.13, 0.05, 0.04, 0.012), grip_mid, 0.9, T @ Matrix.Translation((0.04, 0.36, 0)))
    I.add("Grip Foot", I.bm_box(0.13, 0.04, 0.04, 0.012), grip_mid, 0.9, T @ Matrix.Translation((0.04, 0.09, 0)))
    for y in (0.33, 0.37):
        I.add("Rivet", I.bm_cyl(0.012, 0.012, 0.05, 6, axis="z"), rivet_mid, 1.0, T @ Matrix.Translation((0.02, y, -0.025)))
    # the blade: wide at the grip, narrow at the tip, its back straight on +X, the teeth on -X slanting in toward the tip
    prof = [(0.09, 0.33), (0.06, 0.95), (0.0, 0.95)] + _teeth(-0.1, 0.36, 0.93, 14, 0.018, x_top=-0.005) + [(-0.1, 0.33)]
    I.add("Blade", prism(prof, lambda x, y: 0.008), blade_mid, 1.0, T)


def crosscut_saw(M, k=1.0, grip_mid="inc_wood", blade_mid=EDGE_MID, tooth_mid=HEAD_MID):
    """The big two-man crosscut saw (tronzadera): a long blade bellied toward its big teeth on -X, a wooden grip along its axis at the
    bottom (the one in the fist) and a cross handle at the far end for the other sawyer."""
    T = M @ _scale(k)
    L0, L1 = 0.34, 1.2
    I.add("Grip", I.bm_tube([(0, 0.0, 0), (0, 0.05, 0), (0, 0.3, 0), (0, 0.36, 0)], [0.036, 0.03, 0.03, 0.034], sides=7, wobble=0.0), grip_mid, 1.05, T)
    I.add("Ferrule", I.bm_cyl(0.036, 0.036, 0.04, 8), tooth_mid, 1.0, T @ Matrix.Translation((0, 0.33, 0)))
    back = [(0.03, L0 + 0.02), (0.035, (L0 + L1) / 2), (0.03, L1 - 0.02)]
    teeth = _teeth(-0.035, L0 + 0.02, L1 - 0.02, 9, 0.045, belly=0.08)
    prof = back + [(0.0, L1)] + teeth + [(0.0, L0)]
    I.add("Blade", prism(prof, lambda x, y: 0.007), blade_mid, 1.0, T)
    # the far end's cross handle: a wooden bar along X through a socket
    I.add("Far Socket", I.bm_cyl(0.03, 0.03, 0.06, 8), tooth_mid, 1.0, T @ Matrix.Translation((0, L1 - 0.03, 0)))
    I.add("Far Handle", I.bm_cyl(0.028, 0.028, 0.26, 7, axis="x"), grip_mid, 1.0, T @ Matrix.Translation((-0.13, L1 + 0.035, 0)))


def frame_saw(M, k=1.0, wood_mid="inc_wood", blade_mid=HEAD_MID, cord_mid="inc_pine_bark"):
    """A frame saw (the sawyer's): two upright stiles joined by a stretcher, the toothed blade across their bottoms, the twisted cord across
    their tops. Built in the tool's frame: the stile in the fist along +Y at the origin, the saw spreading toward -X."""
    T = M @ _scale(k)
    W, H = 0.5, 0.56
    for x in (0.0, -W):
        I.add("Stile", I.bm_box(0.04, H, 0.035, 0.01), wood_mid, 1.0, T @ Matrix.Translation((x, H / 2, 0)))
    I.add("Stretcher", I.bm_box(W, 0.035, 0.03, 0.008), wood_mid, 0.9, T @ Matrix.Translation((-W / 2, H * 0.55, 0)))
    I.add("Cord", I.bm_box(W, 0.02, 0.02, 0.0), cord_mid, 1.0, T @ Matrix.Translation((-W / 2, H - 0.04, 0)))
    I.add("Toggle", I.bm_box(0.025, 0.2, 0.02, 0.0), wood_mid, 0.8, T @ I.engine_matrix((-W / 2, H - 0.07, 0.02), (0, 0, 12)))
    # the blade along X near the bottom, teeth downward
    pts = [(0.0, 0.13), (-W, 0.13)]
    n = 16
    for i in range(2 * n + 1):
        x = -W + W * i / (2 * n)
        pts.append((x, 0.08 - (0.022 if i % 2 == 1 else 0.0)))
    I.add("Blade", prism(pts, lambda x, y: 0.008), blade_mid, 1.0, T)
