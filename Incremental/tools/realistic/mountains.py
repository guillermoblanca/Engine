"""The mountains across the water: eroded limestone massifs as one mesh each, with their colour and relief baked into a texture."""
import numpy as np
from PIL import Image

from gltfio import Mesh


def smooth(a, b, x):
    t = np.clip((x - a) / (b - a), 0, 1)
    return t * t * (3 - 2 * t)


def noise(x, y, seed):
    """Value noise at (x, y), 0..1, and quintic, so a ridge made of it has no grid in it."""
    table = np.random.default_rng(seed).random((256, 256)).astype(np.float32)
    ix, iy = np.floor(x).astype(int), np.floor(y).astype(int)
    fx, fy = x - ix, y - iy
    fx, fy = fx ** 3 * (fx * (fx * 6 - 15) + 10), fy ** 3 * (fy * (fy * 6 - 15) + 10)
    at = lambda i, j: table[(iy + j) & 255, (ix + i) & 255]
    return (at(0, 0) * (1 - fx) + at(1, 0) * fx) * (1 - fy) + (at(0, 1) * (1 - fx) + at(1, 1) * fx) * fy


def massif(width, depth, height, seed, w, h):
    """Heights (m) of a massif over a w x h grid: an outline with capes, spurs that branch, and cliffs in bands."""
    x, z = np.meshgrid(np.linspace(-0.5, 0.5, w) * width, np.linspace(-0.5, 0.5, h) * depth)
    wx = x + 60 * (noise(x / 170, z / 170, seed + 1) - 0.5) * 2 + 14 * (noise(x / 45, z / 45, seed + 2) - 0.5) * 2
    wz = z + 60 * (noise(x / 170 + 9, z / 170, seed + 3) - 0.5) * 2 + 14 * (noise(x / 45, z / 45 + 5, seed + 4) - 0.5) * 2
    out = np.sqrt((wx / (width * 0.42)) ** 2 + (wz / (depth * 0.40)) ** 2)
    body = np.clip(1.0 - out, -0.3, 1)
    ridge, amp, weight = np.zeros_like(x), 1.0, 1.0
    for k, cell in enumerate((210, 105, 52, 26, 13, 6.5)):
        r = (1 - np.abs(2 * noise(wx / cell + 3 * k, wz / cell + 7 * k, seed + 10 + k) - 1)) ** 2 * weight
        ridge, weight, amp = ridge + r * amp, np.clip(r * 1.8, 0, 1), amp * 0.48
    y = height * (np.clip(body, 0, 1) ** 0.85 * (0.30 + 0.66 * ridge) + 0.09 * smooth(0, 0.05, body) * (0.4 + noise(x / 38, z / 38, seed + 31)))
    band = 24.0 + 6 * noise(x / 120, z / 120, seed + 30)      # limestone: steps of cliff and ledge
    k = np.floor(y / band)
    f = y / band - k
    y = y * 0.62 + 0.38 * band * (k + smooth(0.30, 0.72, f)) + 3.0 * (noise(x / 9, z / 9, seed + 32) - 0.5) + 1.6 * (noise(x / 4, z / 4, seed + 33) - 0.5)
    # no needles: what stands more than a few metres over the ground around it is worn down
    size = (max(2, round(width / 34)), max(2, round(depth / 34)))
    around = np.asarray(Image.fromarray(y.astype(np.float32)).resize(size, Image.BOX).resize((w, h), Image.BICUBIC))
    y = np.where(y > around + 9, around + 9 + (y - around - 9) * 0.3, y)
    return x, z, np.where(body > -0.02, y, 0) - 3 - 25 * smooth(0, -0.12, body)


def build(out, tex, tex_uri):
    """Rows and texels follow the ground's own length along z, not its plan: a cliff gets as many of both as the slope its height is worth."""
    counts = {}
    for name, width, depth, height, seed in (("mountain_0", 900, 460, 215, 5), ("mountain_1", 700, 380, 150, 23)):
        fine_n, fine_m = 1024, 2048
        _, z, y = massif(width, depth, height, seed, fine_n, fine_m)
        z = z[:, 0]
        run = np.concatenate([np.zeros((1, fine_n)), np.cumsum(np.hypot(np.diff(y, axis=0), np.diff(z)[:, None]), 0)])
        run /= run[-1]
        for _ in range(60): run[:, 1:-1] = (run[:, :-2] + 2 * run[:, 1:-1] + run[:, 2:]) / 4      # (neighbours alike, or the rows would shear)
        run = 0.75 * run + 0.25 * np.linspace(0, 1, fine_m)[:, None]

        def sample(w, h):
            """x, y, z over u (w columns) and v (h rows)."""
            v = np.linspace(0, 1, h)
            zs = np.stack([np.interp(v, run[:, i], z) for i in range(fine_n)], 1)
            ys = np.stack([np.interp(zs[:, i], z, y[:, i]) for i in range(fine_n)], 1)
            u = np.linspace(0, fine_n - 1, w)
            a = np.minimum(u.astype(int), fine_n - 2)
            f = (u - a)[None]
            return np.broadcast_to(np.linspace(-0.5, 0.5, w) * width, (h, w)), ys[:, a] * (1 - f) + ys[:, a + 1] * f, zs[:, a] * (1 - f) + zs[:, a + 1] * f

        def frame(X, Y, Z):
            """The steps along u and v, and the normal."""
            du = np.stack([np.gradient(q, axis=1) for q in (X, Y, Z)], -1)
            dv = np.stack([np.gradient(q, axis=0) for q in (X, Y, Z)], -1)
            normal = np.cross(dv, du)
            return du, dv, normal / np.maximum(np.linalg.norm(normal, axis=-1, keepdims=True), 1e-6)
        n, m = 340, 300
        x3, y3, z3 = sample(n, m)
        normal = frame(x3, y3, z3)[2]
        u, v = np.meshgrid(np.linspace(0, 1, n), np.linspace(0, 1, m))
        i = (np.arange(m - 1)[:, None] * n + np.arange(n - 1)[None]).ravel()
        quads = np.stack([i, i + n, i + 1, i + 1, i + n, i + n + 1], -1)
        keep = y3.ravel()[quads].max(1) > -4
        mesh = Mesh()
        mesh.add("mountain", np.stack([x3, y3, z3], -1).reshape(-1, 3), normal.reshape(-1, 3), np.stack([u, v], -1).reshape(-1, 2), quads[keep].reshape(-1))
        side = (2048, 2048)
        X, Y, Z = sample(*side)
        du, dv, N = frame(X, Y, Z)
        steep = np.sqrt(np.maximum(1 / np.maximum(N[..., 1], 0.05) ** 2 - 1, 0))
        for _ in range(3): steep = (steep + np.roll(steep, 2, 0) + np.roll(steep, -2, 0) + np.roll(steep, 2, 1) + np.roll(steep, -2, 1)) / 5
        A = X * 0.8 + Z * 0.6      # (along a wall, whichever way it faces)
        patch = 0.6 * noise(X / 23, Z / 23, seed + 40) + 0.4 * noise(X / 7, Z / 7, seed + 41)
        fine = 0.5 * noise(A / 1.6, (Y + Z) / 1.6, seed + 42) + 0.5 * noise(A / 3.4 + 7, (Y - Z) / 3.4, seed + 46)
        # the beds of the limestone, dipping a little: hard ones stand out pale, soft ones lie back in the dark; joints cut them down
        level = Y + 0.045 * X + 3.2 * noise(X / 55, Z / 55, seed + 47)
        beds = 0.6 * noise(level / 3.1, A / 90, seed + 43) + 0.4 * noise(level / 1.15, A / 40, seed + 48)
        joints = np.abs(2 * noise(A / 6.5 + 0.8 * noise(level / 8, A / 30, seed + 50), level / 26, seed + 49) - 1)
        crack = 1 - smooth(0.02, 0.16, joints)
        rock = np.array([186, 166, 138]) * (0.60 + 0.50 * beds + 0.14 * fine - 0.17 * crack)[..., None]
        rust = smooth(0.52, 0.8, noise(A / 34, level / 13, seed + 44))[..., None]
        rock = rock * (1 - rust * np.array([0.05, 0.17, 0.32]))
        grey = smooth(0.55, 0.85, noise(A / 12, level / 40, seed + 51))[..., None]      # (where the rain runs down)
        rock = rock * (1 - grey * np.array([0.26, 0.22, 0.17]))
        green = np.array([62, 72, 38]) * (0.62 + 0.75 * fine)[..., None]
        straw = np.array([142, 124, 78]) * (0.8 + 0.35 * fine)[..., None]
        ground = straw + (green - straw) * smooth(0.22, 0.42, patch)[..., None]
        ledge = smooth(0.62, 0.75, beds) * smooth(0.45, 0.65, patch)      # (bushes hold on the ledges)
        bare = (smooth(1.05, 1.75, steep + 1.3 * (patch - 0.5) + 0.30 * smooth(height * 0.55, height * 0.95, Y)) * (1 - 0.75 * ledge * (steep < 4)))[..., None]
        color = ground + (rock - ground) * bare
        hollow = Y - (np.roll(Y, 9, 0) + np.roll(Y, -9, 0) + np.roll(Y, 9, 1) + np.roll(Y, -9, 1)) / 4
        color = color * np.clip(1 + hollow * 0.06, 0.62, 1.15)[..., None]
        wet = (1 - smooth(1.0, 4.5, Y + 2.0 * fine))[..., None]
        color = color * (1 - 0.5 * wet)      # (the tide's dark band)
        Image.fromarray(color.clip(0, 255).astype(np.uint8)).save(tex / f"{name}_albedo.jpg", quality=88)
        # the relief finer than the mesh, for the light: metres out of the surface, by metres along u and v (the texture's up is -v)
        relief = bare[..., 0] * (1.5 * beds + 0.7 * fine - 0.6 * crack) + (1 - bare[..., 0]) * 1.3 * fine
        lu = np.gradient(relief, axis=1) / np.maximum(np.linalg.norm(du, axis=-1), 0.2)
        lv = np.gradient(relief, axis=0) / np.maximum(np.linalg.norm(dv, axis=-1), 0.12)
        bump = np.stack([-lu, lv, np.full_like(lu, 1.1)], -1)
        bump /= np.linalg.norm(bump, axis=-1, keepdims=True)
        Image.fromarray(((bump * 0.5 + 0.5) * 255).astype(np.uint8)).save(tex / f"{name}_normal.jpg", quality=88)
        counts[name] = int(keep.sum() * 2)
        mesh.save(out / f"{name}.gltf", {"mountain": {"albedo": f"{tex_uri}/{name}_albedo.jpg", "normal": f"{tex_uri}/{name}_normal.jpg"}})
    return counts
