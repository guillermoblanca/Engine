"""The scanned rocks made light with Blender's decimation (the bpy module): their normal maps keep the detail."""
import numpy as np
from PIL import Image
from gltfio import Mesh
from textures import toward

# asset: (triangles kept, mean colour of its texture; None keeps its own)
KEEP = {"namaqualand_boulder_03": (2200, (188, 162, 124)), "namaqualand_boulder_05": (1600, (192, 170, 134)), "namaqualand_boulder_06": (2200, (184, 158, 122)),
    "rock_face_02": (4500, (190, 162, 120)), "namaqualand_cliff_02": (6000, (188, 158, 118)), "coast_rocks_05": (6000, (176, 156, 124))}


def build(sources, models, tex_dir, tex):
    import bpy
    count = {}
    for asset, path in sources.items():
        bpy.ops.wm.read_factory_settings(use_empty=True)
        bpy.ops.import_scene.gltf(filepath=str(path))
        meshes = [o for o in bpy.context.scene.objects if o.type == "MESH"]
        bpy.ops.object.select_all(action="DESELECT")
        for o in meshes: o.select_set(True)
        bpy.context.view_layer.objects.active = meshes[0]
        if len(meshes) > 1: bpy.ops.object.join()
        o = bpy.context.view_layer.objects.active
        bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)
        # (weld what the file's seams split, or the decimation opens cracks along them)
        bpy.ops.object.mode_set(mode="EDIT")
        bpy.ops.mesh.select_all(action="SELECT")
        bpy.ops.mesh.remove_doubles(threshold=1e-5)
        bpy.ops.object.mode_set(mode="OBJECT")
        keep, mean = KEEP[asset]
        images = {}
        for kind, tag in (("albedo", "_diff_"), ("normal", "_nor_gl_"), ("arm", "_arm_")):
            source = next(f for f in (path.parent / "textures").iterdir() if tag in f.name)
            im = np.asarray(Image.open(source).convert("RGB"))
            if kind == "arm":   # (a scan's foot was never lit: its baked occlusion is 0 there, a black patch wherever that side shows)
                im = im.copy()
                im[..., 0] = np.maximum(im[..., 0], 140)
            name = f"{asset}_{kind}.jpg"
            Image.fromarray(toward(im, mean) if kind == "albedo" else im).save(tex_dir / name, quality=92)
            images[kind] = f"{tex}/{name}"
        for name, share in (("", 1.0), ("_far", 0.09)):
            m = o.modifiers.new("less", "DECIMATE")
            m.ratio = min(1.0, share * keep / max(len(o.data.polygons), 1))
            bpy.ops.object.modifier_apply(modifier="less")
            me = o.data
            for p in me.polygons: p.use_smooth = True
            me.calc_loop_triangles()
            loops = np.array([t.loops for t in me.loop_triangles]).reshape(-1)
            verts = np.array([l.vertex_index for l in me.loops])[loops]
            co = np.array([v.co for v in me.vertices])[verts]
            no = np.array([c.vector for c in me.corner_normals])[loops]
            uv = np.array([d.uv for d in me.uv_layers.active.data])[loops]
            p, n = co[:, [0, 2, 1]] * [1, 1, -1], no[:, [0, 2, 1]] * [1, 1, -1]
            if not name: lo, hi = p.min(0), p.max(0)   # (the light version stands where the full one does)
            scale = 1.0 / max(hi[0] - lo[0], hi[2] - lo[2])   # one metre wide, its foot on the ground
            p = (p - [(lo[0] + hi[0]) / 2, lo[1], (lo[2] + hi[2]) / 2]) * scale
            mesh = Mesh()
            vertices, index = np.unique(np.round(np.hstack([p, n, np.stack([uv[:, 0], 1 - uv[:, 1]], 1)]), 5), axis=0, return_inverse=True)
            mesh.add("scan", vertices[:, :3], vertices[:, 3:6], vertices[:, 6:], index.reshape(-1))
            mesh.save(models / f"{asset}{name}.gltf", {"scan": images})
            count[asset + name] = (mesh.triangles(), [round(float(x), 2) for x in np.ptp(p, axis=0)])
    return count
