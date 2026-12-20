"""inc_boat: the cove's rowing boat of the reference: a curved clinker hull lofted from sections (a round bilge, the keel rising and the
sheer sweeping up to a pointed bow at +z, a transom at the stern), three strakes a side in blue (inc_shutter) each lapped over the one
below, a wooden gunwale, the inside in wood with two thwarts and an oar. Built on its waterline (y 0) as the primitive inc_boat: 1.05 x
3.6 m, the keel 0.17 m under, the bow 0.45 m up. The dock and the beach move it as a whole (its own model, pivot unchanged)."""
import math, pathlib, sys
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[1]))
import importlib, incmodel as I
importlib.reload(I)

NAME = "inc_boat"
R = I.rng(59)
Z0, Z1 = -1.55, 1.95


def beam_at(z):
    if z >= 0: return 0.52 * math.sqrt(max(0.0, 1 - (z / Z1) ** 2)) + 0.004
    return 0.52 * (1 - 0.32 * (z / Z0) ** 2)


def keel(z): return -0.17 + 0.14 * (max(0.0, z) / Z1) ** 2
def sheer(z): return 0.33 + 0.13 * (max(0.0, z) / Z1) ** 2 + 0.05 * (max(0.0, -z) / -Z0) ** 2


def point(z, u, side, inset=0.0, out=0.0):
    b = beam_at(z) * (1 - inset) + out
    k, s = keel(z) + inset * 0.6 * 0.08, sheer(z) - inset * 0.3
    return (side * b * math.sin(u * math.pi / 2), k + (s - k) * (1 - math.cos(u * math.pi / 2)), z)


def surface(u0, u1, side, inset=0.0, out=0.0, steps_z=14, steps_u=3, inward=False):
    bm = I.bmesh.new()
    grid = []
    for i in range(steps_z + 1):
        t = i / steps_z
        z = Z0 + (Z1 - Z0) * (t ** 1.0)
        grid.append([bm.verts.new(point(z, u0 + (u1 - u0) * j / steps_u, side, inset, out)) for j in range(steps_u + 1)])
    for i in range(steps_z):
        for j in range(steps_u):
            q = (grid[i][j], grid[i][j + 1], grid[i + 1][j + 1], grid[i + 1][j])
            if (side > 0) == inward: q = tuple(reversed(q))
            try: bm.faces.new(q)
            except ValueError: pass
    I.bmesh.ops.remove_doubles(bm, verts=bm.verts, dist=0.002)
    return bm


def build():
    I.start()
    bands = ((0.0, 0.42), (0.38, 0.72), (0.68, 1.0))
    for side in (-1, 1):
        for k, (u0, u1) in enumerate(bands):
            I.add("Strake", surface(u0, u1, side, out=0.012 * k), "inc_shutter" if k else "inc_wood", R.uniform(0.9, 1.08) if k else 0.7)
        I.add("Inside", surface(0.0, 1.0, side, inset=0.06, inward=True, steps_u=4), "inc_wood", 0.72)
        # the gunwale: a rail along the sheer
        pts = [point(Z0 + (Z1 - Z0) * i / 8, 1.0, side, out=0.02) for i in range(9)]
        pts = [(p[0], p[1] + 0.02, p[2]) for p in pts]
        I.add("Gunwale", I.bm_tube(pts, [0.03] * 9, sides=4, seed=side + 3), "inc_wood", 0.9)
    # the transom: a board across the stern
    tb = I.bmesh.new()
    vs = [tb.verts.new(point(Z0 - 0.01, u, s)) for s, us in ((-1, (1.0, 0.75, 0.5, 0.25)), (1, (0.0, 0.25, 0.5, 0.75, 1.0))) for u in us]
    tb.faces.new(vs)
    I.bmesh.ops.recalc_face_normals(tb, faces=tb.faces)
    f = tb.faces[0]; f.normal_update()
    if f.normal.z > 0: I.bmesh.ops.reverse_faces(tb, faces=tb.faces)
    I.add("Transom", tb, "inc_wood", 0.8)
    I.add("Transom", I.bm_box(beam_at(Z0) * 2 * 0.95, sheer(Z0) - keel(Z0) - 0.05, 0.04), "inc_wood", 0.78,
          I.engine_matrix((0, (sheer(Z0) + keel(Z0)) / 2 + 0.02, Z0 + 0.03)))
    # thwarts, a floor board, an oar
    for z in (-0.6, 0.5):
        I.plank("Thwart", "inc_wood", (0, 0.2, z), (beam_at(z) * 2 * 0.9, 0.04, 0.24), shade=1.05)
    I.plank("Floor", "inc_wood", (0, -0.05, -0.1), (0.36, 0.03, 2.2), shade=0.85)
    I.add("Oar", I.bm_cyl(0.022, 0.022, 1.7, 6, axis="z"), "inc_wood", 1.1, I.engine_matrix((0.08, 0.25, -1.25), (0, 3, 0)))
    I.plank("Oar Blade", "inc_wood", (0.08 + math.sin(math.radians(3)) * 1.75, 0.25, -1.25 + math.cos(math.radians(3)) * 1.75), (0.13, 0.025, 0.42), (0, 3, 0), shade=1.1)
    return I.finish(NAME, views=((1.0, -0.9, 0.7), (-0.9, 1.1, 0.5)))


if __name__ == "__main__":
    build()
