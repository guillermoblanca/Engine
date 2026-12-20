"""Modelling library of La isla que se hace sola: runs INSIDE Blender (5.x), also headless:
    blender -b --factory-startup --python Incremental/tools/blender/models/<model>.py --python-exit-code 1 -- [--preview OUT.png]

Every model is written in the ENGINE's axes (x right, y up, z towards the front, the primitive parts' axes of visuals_incremental.json),
so a Blender model replaces its primitive version one for one: same origin (the ground under its centre), same footprint and height.
The library turns them into Blender's (Z up; the glTF exporter gives Blender's -Y as glTF +Z).

Materials are named by the engine's ids (inc_wood...; a shade is "inc_wood.001", which KitMaterialId reads as inc_wood, so the visuals
material lends it roughness and wind, A11) and coloured from visuals_incremental.json (linear RGB), times a shade near 1 so that boards,
tiles and stones are not all one flat colour. The objects are joined per material before the export (one draw per material).
Everything random comes from rng(seed): running a script again gives the same model.
"""
import json, math, pathlib, random, sys

import bpy
import bmesh
from mathutils import Matrix, Vector

ROOT = pathlib.Path(__file__).resolve().parents[3]                    # the worktree
VISUALS = ROOT / "assets/data/incremental/visuals_incremental.json"
OUT = ROOT / "assets/models/incremental"

# engine -> Blender: (x, y, z) -> (x, -z, y)
C = Matrix(((1, 0, 0, 0), (0, 0, -1, 0), (0, 1, 0, 0), (0, 0, 0, 1)))
CI = C.inverted()

_mats = None
_objects = []


def rng(seed):
    return random.Random(seed)


def args():
    a = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
    d = {}
    for i, k in enumerate(a):
        if k.startswith("--"): d[k[2:]] = a[i + 1] if i + 1 < len(a) and not a[i + 1].startswith("--") else True
    return d


def start():
    global _mats, _objects
    bpy.ops.wm.read_factory_settings(use_empty=True)
    _mats = json.loads(VISUALS.read_text(encoding="utf-8"))["visuals"]["materials"]
    _objects = []


def mat(mid, shade=1.0):
    """The material `mid` (an inc_ id of visuals_incremental.json) times `shade` (rounded to 0.08: a few shades per material)."""
    if mid not in _mats: raise ValueError(f"'{mid}' is not a material of visuals_incremental.json")
    shade = 1.0 + round((shade - 1.0) / 0.08) * 0.08
    key = mid if abs(shade - 1.0) < 1e-3 else f"{mid}.{int(round(shade * 100)):03d}"
    m = bpy.data.materials.get(key)
    if m: return m
    eng = _mats[mid]
    m = bpy.data.materials.new(key)
    m.use_nodes = True
    bsdf = next(n for n in m.node_tree.nodes if n.type == "BSDF_PRINCIPLED")
    col = [min(1.0, c * shade) for c in eng.get("color", [1, 1, 1])]
    bsdf.inputs["Base Color"].default_value = col + [1.0]
    bsdf.inputs["Roughness"].default_value = eng.get("roughness", 0.9)
    bsdf.inputs["Metallic"].default_value = eng.get("metallic", 0.0)
    m.diffuse_color = col + [1.0]
    return m


def engine_matrix(pos=(0, 0, 0), rot=(0, 0, 0), scale=(1, 1, 1)):
    """A transform in the engine's axes: scale, then pitch (x), roll (z), then yaw (y), then the position."""
    rx, ry, rz = (math.radians(a) for a in rot)
    r = Matrix.Rotation(ry, 4, "Y") @ Matrix.Rotation(rx, 4, "X") @ Matrix.Rotation(rz, 4, "Z")
    s = Matrix.Diagonal((scale[0], scale[1], scale[2], 1.0))
    return Matrix.Translation(Vector(pos)) @ r @ s


def add(name, bm, mid, shade=1.0, m=None, smooth=False):
    """A mesh built in the engine's axes (bm, in local engine coordinates), placed with the engine matrix m."""
    if m is not None: bmesh.ops.transform(bm, matrix=m, verts=bm.verts)
    bmesh.ops.transform(bm, matrix=C, verts=bm.verts)
    me = bpy.data.meshes.new(name)
    bm.normal_update(); bm.to_mesh(me); bm.free()
    for p in me.polygons: p.use_smooth = smooth
    me.materials.append(mat(mid, shade))
    ob = bpy.data.objects.new(name, me)
    bpy.context.scene.collection.objects.link(ob)
    _objects.append(ob)
    return ob


# ----------------------------------------------------------------------------------------- shapes (engine axes, local)
def bm_box(sx, sy, sz, bevel=0.0):
    bm = bmesh.new()
    bmesh.ops.create_cube(bm, size=1.0)
    bmesh.ops.scale(bm, vec=(sx, sy, sz), verts=bm.verts)
    if bevel > 0:
        bmesh.ops.bevel(bm, geom=list(bm.edges), offset=min(bevel, 0.45 * min(sx, sy, sz)), segments=1, affect="EDGES")
    return bm


def bm_cyl(r0, r1, h, sides=8, axis="y", cap=True):
    """A cylinder (cone with r1 0) from 0 to h along `axis`, centred on the other two."""
    bm = bmesh.new()
    bmesh.ops.create_cone(bm, cap_ends=cap, segments=sides, radius1=r0, radius2=r1, depth=h)
    # create_cone is along Blender-local Z centred at 0: move it to 0..h along Z, then turn Z into the axis
    bmesh.ops.translate(bm, vec=(0, 0, h / 2), verts=bm.verts)
    if axis == "y": bmesh.ops.rotate(bm, matrix=Matrix.Rotation(-math.pi / 2, 3, "X"), verts=bm.verts, cent=(0, 0, 0))
    elif axis == "x": bmesh.ops.rotate(bm, matrix=Matrix.Rotation(math.pi / 2, 3, "Y"), verts=bm.verts, cent=(0, 0, 0))
    return bm


def bm_half_pipe(r, length, sides=5, taper=1.0):
    """A barrel tile: half a pipe of radius r lying along -z (from z=0 down to z=-length), the round side up; taper widens the far end."""
    bm = bmesh.new()
    rings = []
    for end, z, rr in ((0, 0.0, r), (1, -length, r * taper)):
        ring = []
        for i in range(sides + 1):
            a = math.pi * i / sides
            ring.append(bm.verts.new((rr * math.cos(a), rr * math.sin(a) * 0.8, z)))
        rings.append(ring)
    for i in range(sides):
        bm.faces.new((rings[0][i], rings[0][i + 1], rings[1][i + 1], rings[1][i]))
    return bm


def bm_blob(radii, subdiv=2, noise=0.15, seed=1, flat=None):
    """A lumpy ellipsoid (rocks, crowns); flat: clip y below this (local) to sit it on the ground."""
    bm = bmesh.new()
    bmesh.ops.create_icosphere(bm, subdivisions=subdiv, radius=1.0)
    rr = rng(seed)
    for v in bm.verts:
        k = 1.0 + rr.uniform(-noise, noise)
        v.co = Vector((v.co.x * radii[0] * k, v.co.z * radii[1] * k, v.co.y * radii[2] * k))
        if flat is not None and v.co.y < flat: v.co.y = flat
    return bm


def beam(name, mid, p0, p1, w, h=None, shade=1.0, bevel=0.012):
    """A squared timber from p0 to p1 (engine), w wide and h deep."""
    p0, p1 = Vector(p0), Vector(p1)
    d = p1 - p0
    L = d.length
    bm = bm_box(w, h or w, L, bevel)
    # the box lies along z: turn z onto d
    q = Vector((0, 0, 1)).rotation_difference(d.normalized())
    m = Matrix.Translation((p0 + p1) / 2) @ q.to_matrix().to_4x4()
    return add(name, bm, mid, shade, m)


def pole(name, mid, p0, p1, r, sides=7, shade=1.0):
    p0, p1 = Vector(p0), Vector(p1)
    d = p1 - p0
    bm = bm_cyl(r, r * 0.92, d.length, sides, axis="y")
    q = Vector((0, 1, 0)).rotation_difference(d.normalized())
    return add(name, bm, mid, shade, Matrix.Translation(p0) @ q.to_matrix().to_4x4())


# ----------------------------------------------------------------------------------------- output
def join_by_material():
    by = {}
    for ob in _objects:
        by.setdefault(ob.data.materials[0].name, []).append(ob)
    joined = []
    for key, obs in by.items():
        if len(obs) > 1:
            with bpy.context.temp_override(active_object=obs[0], selected_editable_objects=obs, selected_objects=obs):
                bpy.ops.object.join()
        obs[0].name = key.replace(".", "_")
        joined.append(obs[0])
    return joined


def triangles():
    n = 0
    for ob in bpy.context.scene.objects:
        if ob.type == "MESH": n += sum(len(p.vertices) - 2 for p in ob.data.polygons)
    return n


def export(name):
    OUT.mkdir(parents=True, exist_ok=True)
    join_by_material()
    glb = OUT / f"{name}.glb"
    bpy.ops.export_scene.gltf(filepath=str(glb), export_format="GLB", export_apply=True, export_yup=True, export_cameras=False,
                              export_lights=False, export_extras=False, export_materials="EXPORT")
    lo = Vector((1e9,) * 3); hi = Vector((-1e9,) * 3)
    for ob in bpy.context.scene.objects:
        if ob.type != "MESH": continue
        for v in ob.data.vertices:
            w = ob.matrix_world @ v.co
            lo = Vector(map(min, lo, w)); hi = Vector(map(max, hi, w))
    # report in the engine's axes
    print(json.dumps({"model": name, "glb": str(glb), "triangles": triangles(), "materials": sorted(m.name for m in bpy.data.materials if m.users),
                      "size_xyz": [round(hi.x - lo.x, 2), round(hi.z - lo.z, 2), round(hi.y - lo.y, 2)], "min_y": round(lo.z, 3)}))
    return glb


def preview(path, views=((1.0, -1.3, 0.75),), size=700):
    """A quick Cycles still from a three-quarter view (Blender directions), for checking without the engine."""
    sc = bpy.context.scene
    try: sc.render.engine = "CYCLES"
    except TypeError: pass
    sc.cycles.samples = 24
    sc.cycles.use_denoising = True
    sc.render.resolution_x = sc.render.resolution_y = size
    world = bpy.data.worlds.new("w"); sc.world = world
    world.use_nodes = True
    bg = next(n for n in world.node_tree.nodes if n.type == "BACKGROUND")
    bg.inputs[0].default_value = (0.55, 0.7, 0.9, 1); bg.inputs[1].default_value = 0.8
    sun = bpy.data.objects.new("sun", bpy.data.lights.new("sun", "SUN")); sc.collection.objects.link(sun)
    sun.data.energy = 3.5; sun.rotation_euler = (math.radians(50), 0, math.radians(30))
    # ground
    bpy.ops.mesh.primitive_plane_add(size=40); g = bpy.context.active_object
    gm = bpy.data.materials.new("ground"); gm.use_nodes = True
    next(n for n in gm.node_tree.nodes if n.type == "BSDF_PRINCIPLED").inputs["Base Color"].default_value = (0.2, 0.25, 0.08, 1)
    g.data.materials.append(gm)
    lo = Vector((1e9,) * 3); hi = Vector((-1e9,) * 3)
    for ob in sc.objects:
        if ob.type == "MESH" and ob is not g:
            for v in ob.data.vertices:
                w = ob.matrix_world @ v.co; lo = Vector(map(min, lo, w)); hi = Vector(map(max, hi, w))
    centre, radius = (lo + hi) / 2, (hi - lo).length / 2
    cam = bpy.data.objects.new("cam", bpy.data.cameras.new("cam")); sc.collection.objects.link(cam); sc.camera = cam
    cam.data.lens = 40
    for i, d in enumerate(views):
        d = Vector(d).normalized()
        cam.location = centre + d * radius * 2.6
        cam.rotation_euler = (-d).to_track_quat("-Z", "Y").to_euler()
        sc.render.filepath = str(path) if len(views) == 1 else str(path).replace(".png", f"_{i}.png")
        bpy.ops.render.render(write_still=True)
    bpy.data.objects.remove(g)
