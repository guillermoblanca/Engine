"""inc_barrels: three barrels of the reference: bellied, of separate staves each its own shade, two dark iron hoops near each end, a lid
of boards; two standing, one lying in front. Replaces the primitive inc_barrels one for one (standing at x +-0.34, 0.85 m high; the
lying one at z 0.75 along x)."""
import math, pathlib, sys
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[1]))
import importlib, incmodel as I
importlib.reload(I)

NAME = "inc_barrels"
R = I.rng(43)


def barrel(m, r0=0.27, belly=0.04, h=0.85, staves=14, rows=6, lids=1):
    """A barrel standing on its base at the origin of m."""
    def rad(t): return r0 + belly * math.sin(math.pi * t)
    for s in range(staves):
        a0 = 2 * math.pi * s / staves + 0.01
        a1 = 2 * math.pi * (s + 1) / staves - 0.01
        bm = I.bmesh.new()
        grid = []
        for i in range(rows + 1):
            t = i / rows
            r = rad(t)
            grid.append([bm.verts.new((r * math.cos(a), h * t, r * math.sin(a))) for a in (a0, a1)])
        for i in range(rows):
            bm.faces.new((grid[i][0], grid[i + 1][0], grid[i + 1][1], grid[i][1]))
        I.bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
        # outward normals: flip if the first face points in
        f = bm.faces[0]; f.normal_update()
        if f.normal.dot(f.calc_center_median()) < 0 or True:
            c = f.calc_center_median(); c.y = 0
            if f.normal.dot(c) < 0: I.bmesh.ops.reverse_faces(bm, faces=bm.faces)
        I.add("Stave", bm, "inc_wood", R.uniform(0.82, 1.12), m)
    for t in (0.1, 0.27, 0.73, 0.9):
        I.add("Hoop", I.bm_ring(rad(t) + 0.008, 0.016, staves, width=0.045), "inc_iron", 1.0, m @ I.Matrix.Translation((0, h * t, 0)))
    for y in ((h - 0.03,) if lids == 1 else (0.03, h - 0.03)):
        I.add("Lid", I.bm_cyl(r0 - 0.005, r0 - 0.005, 0.02, staves), "inc_wood", 0.7, m @ I.Matrix.Translation((0, y - 0.01, 0)))
    I.add("Inside", I.bm_cyl(r0, r0, h * 0.96, staves), "inc_wood", 0.5, m @ I.Matrix.Translation((0, 0.01, 0)))


def build():
    I.start()
    barrel(I.engine_matrix((-0.34, 0, -0.05), (0, 10, 0)))
    barrel(I.engine_matrix((0.34, 0, 0.0), (0, 40, 0)), h=0.82)
    # the lying one: rolled onto its side along x, resting on the ground
    barrel(I.engine_matrix((-0.2, 0.29, 0.75), (0, 0, -90)), r0=0.25, h=0.78, lids=2)
    return I.finish(NAME, views=((1.0, -1.3, 0.6), (-1.0, 0.8, 0.4)))


if __name__ == "__main__":
    build()
