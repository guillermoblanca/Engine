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


def order_board():
    """The slate of the boat's order, on an easel of driftwood, facing +z: chalk strokes of a tally; an empty crate beside it for what goes aboard."""
    mesh, rng = Mesh(), np.random.default_rng(83)
    lean = 0.16   # (its top goes back)
    up, out = np.array([0, np.cos(lean), -np.sin(lean)]), np.array([0, np.sin(lean), np.cos(lean)])
    axes = np.array([[1.0, 0, 0], up, out])
    for s in (-1, 1): pole(mesh, (0.36 * s, -0.3, 0.19), (0.29 * s, 1.32, -0.09), 0.026, 84 + s, 0.2, 8)
    pole(mesh, (0, -0.3, -0.42), (0.01, 1.26, -0.12), 0.024, 88, 0.2, 8)
    pole(mesh, (-0.4, 0.5, 0.09), (0.4, 0.51, 0.09), 0.022, 89, 0.15, 7)
    c = np.array([0, 0.90, 0.035])
    box(mesh, "slate", c, (0.62, 0.7, 0.02), axes)
    for s in (-1, 1):
        box(mesh, "bar", c + [0.325 * s, 0, 0] + out * 0.004, (0.045, 0.78, 0.036), axes)
        box(mesh, "bar", c + up * 0.365 * s + out * 0.004, (0.62, 0.045, 0.036), axes)

    def chalk(x0, y0, x1, y1, w=0.011):
        a, b = c + [x0, 0, 0] + up * y0 + out * 0.0108, c + [x1, 0, 0] + up * y1 + out * 0.0108
        d = b - a
        n = np.linalg.norm(d)
        d = d / n
        box(mesh, "chalk", (a + b) / 2, (n, w, 0.0016), np.array([d, np.cross(out, d), out]))
    # a little boat, a line, and a tally of fives
    for q in ((-0.2, 0.2, -0.13, 0.13), (-0.13, 0.13, 0.06, 0.13), (0.06, 0.13, 0.13, 0.2), (-0.2, 0.2, 0.13, 0.2), (-0.03, 0.2, -0.03, 0.31), (-0.03, 0.31, 0.06, 0.22), (0.06, 0.22, -0.03, 0.22)): chalk(*q)
    chalk(-0.24, 0.05, 0.24, 0.055, 0.008)
    for row in range(2):
        for g in range(3 - row):
            x, y = -0.22 + 0.16 * g, -0.06 - 0.15 * row
            for k in range(4): chalk(x + 0.026 * k, y - 0.05 + rng.uniform(-0.006, 0.006), x + 0.026 * k + rng.uniform(-0.006, 0.006), y + 0.045)
            chalk(x - 0.015, y - 0.035, x + 0.095, y + 0.03)
    # the crate
    o = np.array([0.78, 0.0, 0.0])
    for i in range(3): box(mesh, "bar2", o + [(i - 1) * 0.165, 0.03, 0], (0.155, 0.025, 0.38), rng=rng)
    for y in (0.10, 0.23, 0.36):
        for s in (-1, 1):
            box(mesh, "bar2", o + [0, y, 0.2 * s], (0.52, 0.105, 0.02), rng=rng)
            box(mesh, "bar2", o + [0.25 * s, y, 0], (0.02, 0.105, 0.38), rng=rng)
    for a in (-1, 1):
        for s in (-1, 1): box(mesh, "bar2", o + [0.22 * a, 0.12, 0.175 * s], (0.04, 0.60, 0.035), rng=rng)
    return mesh


def build(out, tex):
    def maps(name, color=(1, 1, 1)): return {**{k: f"{tex}/{name}_{k}.jpg" for k in ("albedo", "normal", "arm")}, "color": list(color)}
    mats = {"bark": maps("wood", (0.72, 0.60, 0.48)), "iron": maps("brass", (0.28, 0.25, 0.22)), "stone": maps("stone", (0.95, 0.9, 0.82)), "bar": maps("paint", (0.16, 0.36, 0.62))}
    count = {}

    def save(name, mesh, materials):
        mesh.save(out / f"{name}.gltf", materials)
        count[name] = mesh.triangles()
    mesh, glass = post()
    save("lantern_post", mesh, mats); save("lantern_post_glass", glass, {"glass": {"color": [0.8, 0.42, 0.12], "roughness": 0.4, "emissive": [2.2, 0.95, 0.25]}})
    save("order_board", order_board(), {**mats, "bar": maps("wood", (0.9, 0.78, 0.62)), "bar2": maps("wood", (1.0, 0.92, 0.8)), "slate": {**maps("sawn", (0.10, 0.115, 0.12))}, "chalk": {"color": [0.72, 0.72, 0.68], "roughness": 0.95}})
    mesh, glass = window()
    save("window", mesh, mats)
    save("window_glass", glass, {n: {"color": [0.05, 0.06, 0.07], "roughness": 0.4, "emissive": [e, 0.40 * e, 0.085 * e]} for n, e in (("low", 0.66), ("mid", 0.5), ("high", 0.28))})
    return count
