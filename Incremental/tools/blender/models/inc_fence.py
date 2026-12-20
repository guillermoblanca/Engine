"""inc_fence: a rustic fence section of the reference, 2.4 m along x: two irregular pine posts, leaning a hair, with chamfered tops,
and two split rails nailed on their face, each a little crooked and sagging. Replaces the primitive inc_fence one for one (posts at
x +-1.15, rails at 0.42 and 0.78 m, 0.95 m high); sections are laid end to end along the paths."""
import math, pathlib, sys
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[1]))
import importlib, incmodel as I
importlib.reload(I)

NAME = "inc_fence"


def build():
    I.start()
    R = I.rng(23)
    for k, x in enumerate((-1.15, 1.15)):
        lean = (R.uniform(-0.03, 0.03), 0, R.uniform(-0.025, 0.025))
        top = (x + lean[0], 0.95, lean[2])
        pts = [(x, -0.08, 0.0), (x + lean[0] * 0.5 + R.uniform(-0.01, 0.01), 0.45, lean[2] * 0.5), (top[0], 0.88, top[2])]
        I.add("Post", I.bm_tube(pts, (0.07, 0.062, 0.058), sides=6, seed=23 + k, wobble=0.14, cap_top=False), "inc_pine_bark", R.uniform(0.9, 1.1))
        # the chamfered top: a short cone
        I.add("Post", I.bm_cyl(0.058, 0.025, 0.08, 6), "inc_pine_bark", 1.05, I.engine_matrix((top[0], 0.88, top[2])))
    for k, y in enumerate((0.42, 0.78)):
        # a split rail: a flattened log, crooked, a little sag, its ends past the posts
        pts = I.bend_points((-1.24, y + R.uniform(-0.02, 0.02), 0.075), (1.24, y + R.uniform(-0.02, 0.02), 0.075), 4, bow=(0, -0.025, 0.012), jitter=0.0, seed=k)
        bm = I.bm_tube(pts, (0.045, 0.05, 0.048, 0.05, 0.044), sides=5, seed=40 + k, wobble=0.12)
        I.bmesh.ops.scale(bm, vec=(1.0, 1.0, 0.6), verts=bm.verts, space=I.Matrix.Translation((0, 0, -0.075)))
        I.add("Rail", bm, "inc_wood", R.uniform(0.85, 1.0))
    # the nails' heads read as dark dots at 64 px: skip; a lashing knot of dry grass would add a material
    return I.finish(NAME, views=((0.6, -1.3, 0.5), (-0.8, 1.0, 0.4)))


if __name__ == "__main__":
    build()
