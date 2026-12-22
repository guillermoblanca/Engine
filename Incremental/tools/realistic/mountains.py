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
    counts = {}
    for name, width, depth, height, seed in (("mountain_0", 900, 460, 215, 5), ("mountain_1", 700, 380, 150, 23)):
        n, m = 320, 164
        x, z, y = massif(width, depth, height, seed, n, m)
        gz, gx = np.gradient(y, depth / (m - 1), width / (n - 1))
        normal = np.stack([-gx, np.ones_like(y), -gz], -1)
        normal /= np.linalg.norm(normal, axis=-1, keepdims=True)
        u, v = np.meshgrid(np.linspace(0, 1, n), np.linspace(0, 1, m))
        i = (np.arange(m - 1)[:, None] * n + np.arange(n - 1)[None]).ravel()
        quads = np.stack([i, i + n, i + 1, i + 1, i + n, i + n + 1], -1)
        keep = y.ravel()[quads].max(1) > -4
        mesh = Mesh()
        mesh.add("mountain", np.stack([x, y, z], -1).reshape(-1, 3), normal.reshape(-1, 3), np.stack([u, v], -1).reshape(-1, 2), quads[keep].reshape(-1))
        side = (2048, 1024)
        X, Z, Y = massif(width, depth, height, seed, *side)
        dz, dx = np.gradient(Y, depth / (side[1] - 1), width / (side[0] - 1))
        steep = np.hypot(dx, dz)
        patch = 0.6 * noise(X / 23, Z / 23, seed + 40) + 0.4 * noise(X / 7, Z / 7, seed + 41)
        fine = noise(X / 1.6, Z / 1.6, seed + 42)
        rock = np.array([178, 158, 130]) * (0.74 + 0.34 * noise(X / 5, Y / 2.2, seed + 43) + 0.14 * fine)[..., None]
        rock = rock * (1 - 0.22 * smooth(0.5, 0.8, noise(X / 60, Y / 9, seed + 44)))[..., None]
        green = np.array([62, 72, 38]) * (0.62 + 0.75 * fine)[..., None]
        straw = np.array([142, 124, 78]) * (0.8 + 0.35 * fine)[..., None]
        ground = straw + (green - straw) * smooth(0.22, 0.42, patch)[..., None]
        bare = smooth(1.05, 1.75, steep + 1.3 * (patch - 0.5) + 0.30 * smooth(height * 0.55, height * 0.95, Y))[..., None]
        color = ground + (rock - ground) * bare
        hollow = Y - (np.roll(Y, 9, 0) + np.roll(Y, -9, 0) + np.roll(Y, 9, 1) + np.roll(Y, -9, 1)) / 4
        color = color * np.clip(1 + hollow * 0.06, 0.62, 1.15)[..., None]
        Image.fromarray(color.clip(0, 255).astype(np.uint8)).save(tex / f"{name}_albedo.jpg", quality=90)
        # the relief finer than the mesh, for the light (the tangent is +x, the texture's up is -z)
        soft = np.asarray(Image.fromarray(Y.astype(np.float32)).resize((n, m), Image.BILINEAR).resize(side, Image.BICUBIC))
        lz, lx = np.gradient(Y - soft + 1.1 * (fine - 0.5) + 2.2 * (noise(X / 4.5, Y / 3, seed + 45) - 0.5), depth / (side[1] - 1), width / (side[0] - 1))
        bump = np.stack([-lx, lz, np.ones_like(lx) * 1.2], -1)
        bump /= np.linalg.norm(bump, axis=-1, keepdims=True)
        Image.fromarray(((bump * 0.5 + 0.5) * 255).astype(np.uint8)).save(tex / f"{name}_normal.jpg", quality=90)
        counts[name] = int(keep.sum() * 2)
        mesh.save(out / f"{name}.gltf", {"mountain": {"albedo": f"{tex_uri}/{name}_albedo.jpg", "normal": f"{tex_uri}/{name}_normal.jpg"}})
    return counts
