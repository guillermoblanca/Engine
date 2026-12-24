"""What shines at night: the lantern on its post beside a path and the lit window of the house. Metres, y up."""
import numpy as np
from gltfio import Mesh
from house import box, lathe, pole, UP
from mine import lantern
from plants import tube
from props import cube_sphere

ARM = 0.42   # from the post to the lantern, along +x; its flame at 1.78 m (look_real.json `lights`)


def post():
    """A rough pole wedged with stones, its arm and brace out over the path (+x), an oil lantern on a chain at its end."""
    mesh, glass, rng = Mesh(), Mesh(), np.random.default_rng(71)
    pole(mesh, (0, -0.45, 0), (0.02, 2.32, 0.01), 0.055, 71, 0.25, 9)
    pole(mesh, (-0.10, 2.17, 0.0), (ARM + 0.09, 2.20, 0), 0.028, 72, 0.2, 7)
    pole(mesh, (0.03, 1.86, 0.0), (0.27, 2.17, 0), 0.018, 73, 0.2, 6)
    tube(mesh, "iron", [np.array((ARM, y, 0)) for y in (2.23, 2.13)], [0.007] * 2, 5, 0.3, 1)
    lantern(mesh, glass, (ARM, 1.62, 0), 1.0, 0.10)
    for k in range(5):
        a = 2 * np.pi * k / 5 + rng.uniform(-0.3, 0.3)
        v, idx = cube_sphere(6)
        v = v / np.linalg.norm(v, axis=1, keepdims=True)
        r = np.array([rng.uniform(0.07, 0.11), rng.uniform(0.06, 0.09), rng.uniform(0.07, 0.11)])
        p = v * r * (1 + 0.12 * np.sin(5 * v[:, :1] + k)) + np.array([0.13 * np.cos(a), 0.0, 0.13 * np.sin(a)])
        mesh.add("stone", p, v / r / np.linalg.norm(v / r, axis=1, keepdims=True), np.stack([p[:, 0] + p[:, 1], p[:, 2] + p[:, 1]], 1), idx)
    return mesh, glass


def window(wide=0.9, high=1.0):
    """The panes of a window, its foot in the middle at the origin, facing +z: glass with the lamp of the room behind it, brighter low down, and the bars."""
    mesh, glass = Mesh(), Mesh()
    for i, name in enumerate(("low", "mid", "high")):
        y0, y1 = high * i / 3, high * (i + 1) / 3
        p = np.array([(-wide / 2, y0, 0), (wide / 2, y0, 0), (wide / 2, y1, 0), (-wide / 2, y1, 0)], float)
        glass.add(name, p, np.tile([0.0, 0, 1], (4, 1)), p[:, :2], np.array([0, 1, 2, 0, 2, 3]))
    for x in (-wide / 2 + 0.02, 0, wide / 2 - 0.02): box(mesh, "bar", (x, high / 2, 0.012), (0.045, high, 0.03))
    for y in (0.02, 0.36 * high, 0.68 * high, high - 0.02): box(mesh, "bar", (0, y, 0.012), (wide, 0.04, 0.028))
    return mesh, glass


def build(out, tex):
    def maps(name, color=(1, 1, 1)): return {**{k: f"{tex}/{name}_{k}.jpg" for k in ("albedo", "normal", "arm")}, "color": list(color)}
    mats = {"bark": maps("wood", (0.72, 0.60, 0.48)), "iron": maps("brass", (0.28, 0.25, 0.22)), "stone": maps("stone", (0.95, 0.9, 0.82)), "bar": maps("paint", (0.16, 0.36, 0.62))}
    count = {}

    def save(name, mesh, materials):
        mesh.save(out / f"{name}.gltf", materials)
        count[name] = mesh.triangles()
    mesh, glass = post()
    save("lantern_post", mesh, mats); save("lantern_post_glass", glass, {"glass": {"color": [0.8, 0.42, 0.12], "roughness": 0.4, "emissive": [2.2, 0.95, 0.25]}})
    mesh, glass = window()
    save("window", mesh, mats)
    save("window_glass", glass, {n: {"color": [0.05, 0.06, 0.07], "roughness": 0.4, "emissive": [e, 0.40 * e, 0.085 * e]} for n, e in (("low", 0.66), ("mid", 0.5), ("high", 0.28))})
    return count
