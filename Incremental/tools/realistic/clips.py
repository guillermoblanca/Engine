"""The work of the people of the island that packs/full has no clip for: the axe, the pick, the saw, the sickle, the rod, the hammer, the lantern lit, stooping, sitting and
hanging from the line. Each is a few keys (where the hips are, how the back bends, where the fist is and how the tool lies in it) solved for the arms and the legs of
person_1's skeleton and added to people_clips.gltf, which the test makes from the pack's clips:

    python people.py;  GBRenderTests incremental_people bake packs/full assets/realistic/models;  python clips.py
"""
import json
import math
from pathlib import Path
import numpy as np

MODELS = Path(__file__).resolve().parents[3] / "assets" / "realistic" / "models"
P = "mixamorig:"
FPS = 30


def unit(a): return np.asarray(a, float) / max(np.linalg.norm(a), 1e-9)


def frame(a, b):
    a = unit(a)
    b = np.asarray(b, float)
    b = unit(b - a * (b @ a))
    return np.stack([a, b, np.cross(a, b)], 1)


def turn(axis, degrees):
    x, y, z = unit(axis)
    c, s = math.cos(math.radians(degrees)), math.sin(math.radians(degrees))
    k = np.array([[0, -z, y], [z, 0, -x], [-y, x, 0]])
    return np.eye(3) + s * k + (1 - c) * k @ k


def quaternion(m):
    t = np.trace(m)
    if t > 0: w = math.sqrt(1 + t) / 2; q = [(m[2, 1] - m[1, 2]) / (4 * w), (m[0, 2] - m[2, 0]) / (4 * w), (m[1, 0] - m[0, 1]) / (4 * w), w]
    else:
        i = int(np.argmax(np.diag(m)))
        j, k = (i + 1) % 3, (i + 2) % 3
        s = math.sqrt(max(1 + m[i, i] - m[j, j] - m[k, k], 1e-12)) * 2
        q = [0, 0, 0, (m[k, j] - m[j, k]) / s]
        q[i], q[j], q[k] = s / 4, (m[j, i] + m[i, j]) / s, (m[k, i] + m[i, k]) / s
    return unit(q)


class Body:
    def __init__(self, doc):
        self.doc = doc
        nodes = [n for n in doc["nodes"]]
        self.index = {n["name"]: i for i, n in enumerate(nodes)}
        self.parent = {nodes[c]["name"]: n["name"] for n in nodes for c in n.get("children", [])}
        self.order = [n["name"] for n in nodes if n["name"].startswith(P)]
        self.offset = {n["name"]: np.array(n["translation"], float) for n in nodes}
        self.rest = {}
        for n in self.order: self.rest[n] = self.offset[n] + (self.rest[self.parent[n]] if n in self.parent else 0)

    def at(self, bone): return self.rest[P + bone]


# What a pose is made of; a key gives what changes from the one before. Metres and degrees; x to the person's left, y up, z ahead.
#   hips: moved by (x, y, z); face: the hips turned; bend, twist, lean: the back forward, to the left, to the left side; look: the head down
#   grip: where the right palm is; haft: which way the handle goes from the thumb; edge: which way the knuckles (and the blade) look
#   left: "haft" (on the same handle, `apart` below), or where the left palm is, with haftL and edgeL; feet: how wide, and how far ahead the left one is
#   right_free / left_free: the arm as it hangs
STILL = dict(hips=(0, -0.03, 0), face=0.0, bend=4.0, twist=0.0, lean=0.0, look=8.0, grip=(-0.24, 0.92, 0.14), haft=(0.1, 0.25, 1.0), edge=(0.05, -1.0, 0.2), elbow=(-0.6, -0.5, -0.7), left=(0.25, 0.86, 0.08), apart=0.17,
    haftL=(0.0, 0.0, 1.0), edgeL=(0.0, -1.0, 0.1), elbowL=(0.7, -0.4, -0.7), width=0.17, ahead=0.12, fistL=0.35, fist=1.0, rise=0.0, knees=0.0)


def solve(body, k):
    world, local = {}, {}
    def put(bone, r): world[P + bone] = r
    hips = body.at("Hips") + np.array(k["hips"])
    pelvis = turn((0, 1, 0), k["face"]) @ turn((1, 0, 0), 0.25 * k["bend"])
    put("Hips", pelvis)
    for i, bone in enumerate(("Spine", "Spine1", "Spine2")):
        s = (i + 1) / 3
        put(bone, turn((0, 1, 0), k["face"] + s * k["twist"]) @ turn((0, 0, 1), -s * k["lean"]) @ turn((1, 0, 0), (0.25 + 0.75 * s) * k["bend"]))
    nape = turn((0, 1, 0), k["face"] + 0.45 * k["twist"]) @ turn((1, 0, 0), 0.5 * k["bend"] + 0.5 * k["look"])
    put("Neck", nape)
    put("Head", turn((0, 1, 0), k["face"] + 0.15 * k["twist"]) @ turn((1, 0, 0), k["look"]))
    where = {P + "Hips": hips}

    def place(bone):   # (its joint, from the turns above it)
        n = P + bone
        if n not in where: where[n] = place(body.parent[n][len(P):]) + world[body.parent[n]] @ body.offset[n]
        return where[n]

    def reach(root, mid, end, target, pole, hinge0=None):
        a, b, c = body.at(root), body.at(mid), body.at(end)
        l1, l2 = np.linalg.norm(b - a), np.linalg.norm(c - b)
        start = place(root)
        d = target - start
        far = np.clip(np.linalg.norm(d), abs(l1 - l2) + 0.02, l1 + l2 - 0.004)
        d = unit(d)
        side = unit(np.asarray(pole) - d * (np.asarray(pole) @ d))
        x = (l1 * l1 - l2 * l2 + far * far) / (2 * far)
        joint = start + d * x + side * math.sqrt(max(l1 * l1 - x * x, 0))
        tip = start + d * far
        u, f = joint - start, tip - joint
        if hinge0 is None:
            h0, h = np.cross(b - a, c - b), np.cross(u, f)
            put(root, frame(u, h) @ frame(b - a, h0).T)
            put(mid, frame(f, h) @ frame(c - b, h0).T)
        else:
            put(root, frame(u, side) @ frame(b - a, hinge0).T)
            put(mid, frame(f, side) @ frame(c - b, hinge0).T)
        where[P + mid], where[P + end] = joint, tip
        return f

    for side, sign in (("Right", -1), ("Left", 1)):
        # the feet stay where they are, a little open; the knees go ahead
        foot = np.array([sign * k["width"] / 2 + sign * 0.02, body.at(side + "Foot")[1] + (k["rise"] if side == "Right" else 0), body.at(side + "Foot")[2] + (0.5 if side == "Left" else -0.5) * k["ahead"]])
        if k["knees"] > 0:   # (sitting: the feet out in front, on what one sits in)
            foot = (1 - k["knees"]) * foot + k["knees"] * np.array([sign * 0.13, hips[1] - 0.40, hips[2] + 0.46])
        reach(side + "UpLeg", side + "Leg", side + "Foot", foot, unit([sign * 0.22, 0.15 + 0.6 * k["knees"], 1.0]), np.array([0, 0, 1.0]))
        flat = turn((0, 1, 0), sign * 12)
        lift = place(side + "Foot")[1] - foot[1]
        put(side + "Foot", flat @ turn((1, 0, 0), 12 if lift > 0.01 else 0))
        put(side + "ToeBase", flat)

    palms = {}
    for side, sign in (("Right", -1), ("Left", 1)):
        put(side + "Shoulder", world[P + "Spine2"])
        if side == "Right": palm, haft, edge, pole = np.array(k["grip"], float), unit(k["haft"]), np.array(k["edge"], float), k["elbow"]
        elif isinstance(k["left"], str): palm, haft, edge, pole = palms["Right"] - unit(k["haft"]) * k["apart"], unit(k["haft"]), None, k["elbowL"]
        else: palm, haft, edge, pole = np.array(k["left"], float), unit(k["haftL"]), np.array(k["edgeL"], float), k["elbowL"]
        palms[side] = palm
        index, little, middle, wrist = (body.at(side + b) for b in ("HandIndex1", "HandPinky1", "HandMiddle1", "Hand"))
        y0 = unit(index - little)
        z0 = unit((middle - wrist) - y0 * ((middle - wrist) @ y0))
        bind = np.stack([np.cross(y0, z0), y0, z0], 1)
        palm0 = wrist + 0.85 * (middle - wrist) + bind[:, 0] * 0.028 * (1 if side == "Right" else -1)   # (as Person::Hand)
        start = place(side + "Arm")
        if edge is None: edge = palm - start   # (the lower hand on the haft: the wrist as the arm comes)
        for _ in range(3):
            z = unit(edge - haft * (edge @ haft))
            hand = np.stack([np.cross(haft, z), haft, z], 1) @ bind.T
            target = palm - hand @ (palm0 - wrist)
            fore = reach(side + "Arm", side + "ForeArm", side + "Hand", target, unit(pole))
            if side == "Left" and isinstance(k["left"], str): edge = fore
            else: break
        # half of the wrist's roll is the forearm's
        f = unit(fore)
        plain = world[P + side + "ForeArm"]
        a, b = plain @ bind[:, 1], hand @ bind[:, 1]
        a, b = unit(a - f * (a @ f)), unit(b - f * (b @ f))
        roll = math.degrees(math.atan2(np.cross(a, b) @ f, a @ b))
        put(side + "ForeArm", turn(f, np.clip(0.5 * roll, -70, 70)) @ plain)
        put(side + "Hand", hand)
        # the fist: each finger rolls over the handle
        close = k["fist"] if side == "Right" else (1.0 if isinstance(k["left"], str) else k["fistL"])
        inward = 1 if side == "Right" else -1   # (toward the palm)
        for name in ("Index", "Middle", "Ring", "Pinky"):
            above = hand
            for j, angle in ((1, 72), (2, 88), (3, 50)):
                above = above @ turn(bind[:, 1], inward * angle * close)
                put(f"{side}Hand{name}{j}", above)
        above = hand @ turn(bind[:, 1], inward * 34 * close) @ turn(bind[:, 2], inward * -22 * close)
        put(side + "HandThumb1", above)
        above = above @ turn(bind[:, 1], inward * 24 * close)
        put(side + "HandThumb2", above)
        put(side + "HandThumb3", above @ turn(bind[:, 1], inward * 26 * close))
    for n in body.order:
        above = world[body.parent[n]] if n in body.parent else np.eye(3)
        local[n] = quaternion(above.T @ world[n])
    return local, hips - body.at("Hips") + body.offset[P + "Hips"]


def play(keys, seconds, loop):
    """Keys (second, how it is reached: "in" faster and faster, "out" slowing, "" both, what changes) -> a pose each frame."""
    full, k = [], dict(STILL)
    for t, ease, change in keys:
        k = {**k, **change}
        full.append((t, ease, k))
    frames = int(round(seconds * FPS)) + 1
    out = []
    for i in range(frames):
        t = i / FPS
        b = next((j for j, key in enumerate(full) if key[0] >= t - 1e-6), len(full) - 1)
        a = max(b - 1, 0)
        span = full[b][0] - full[a][0]
        x = np.clip((t - full[a][0]) / span, 0, 1) if span > 0 else 1.0
        x = {"in": x * x, "out": 1 - (1 - x) ** 2, "even": x}.get(full[b][1], x * x * (3 - 2 * x))
        mix = {}
        for name, v in full[b][2].items():
            w = full[a][2][name]
            mix[name] = v if isinstance(v, str) or isinstance(w, str) else (1 - x) * np.asarray(w, float) + x * np.asarray(v, float)
        out.append(mix)
    if loop: out[-1] = out[0]
    return out


HAFT = dict(left="haft", elbowL=(0.8, -0.5, -0.3))
CLIPS = {
    # the axe on a standing tree: over the right shoulder, and across and down into the trunk
    "chop": (1.0, False, [
        (0.00, "", dict(HAFT, grip=(-0.12, 1.02, 0.34), haft=(-0.15, 0.55, 0.8), edge=(0.6, -0.4, 0.5), bend=8, twist=-8, width=0.36, ahead=0.22, hips=(0, -0.06, 0), look=10)),
        (0.36, "out", dict(grip=(-0.36, 1.40, 0.06), haft=(-0.55, 0.62, -0.55), edge=(0.35, 0.75, 0.6), twist=-42, bend=2, hips=(-0.05, -0.04, -0.05), look=6, elbow=(-0.8, -0.5, -0.4))),
        (0.50, "in", dict(grip=(0.02, 1.04, 0.52), haft=(0.12, 0.02, 1.0), edge=(0.85, -0.5, 0.0), twist=24, bend=20, hips=(0.04, -0.12, 0.08), look=16, elbow=(-0.8, -0.5, -0.2))),
        (0.62, "", dict(grip=(0.03, 1.03, 0.50), twist=26)),
        (1.00, "", dict(grip=(-0.12, 1.02, 0.34), haft=(-0.15, 0.55, 0.8), edge=(0.6, -0.4, 0.5), bend=8, twist=-8, hips=(0, -0.06, 0), look=10, elbow=(-0.6, -0.5, -0.7)))]),
    # the pick on the rock: straight over the head and down
    "mine": (1.1, False, [
        (0.00, "", dict(HAFT, grip=(-0.08, 1.00, 0.36), haft=(-0.05, 0.5, 0.85), edge=(0.1, -0.8, 0.5), bend=12, twist=-6, width=0.40, ahead=0.26, hips=(0, -0.08, 0), look=18)),
        (0.42, "out", dict(grip=(-0.14, 1.66, 0.12), haft=(-0.12, 0.62, -0.75), edge=(0.05, 0.75, 0.65), bend=-8, twist=-14, hips=(-0.02, -0.03, -0.05), look=4, elbow=(-0.8, 0.2, 0.5), elbowL=(0.8, 0.1, 0.6))),
        (0.58, "in", dict(grip=(-0.02, 0.86, 0.56), haft=(0.0, -0.25, 1.0), edge=(0.0, -1.0, -0.2), bend=40, twist=6, hips=(0.0, -0.16, -0.02), look=34, elbow=(-0.8, -0.4, -0.3), elbowL=(0.8, -0.5, -0.3))),
        (0.70, "", dict(grip=(-0.02, 0.88, 0.55), bend=39)),
        (1.10, "", dict(grip=(-0.08, 1.00, 0.36), haft=(-0.05, 0.5, 0.85), edge=(0.1, -0.8, 0.5), bend=12, twist=-6, hips=(0, -0.08, 0), look=18, elbow=(-0.6, -0.5, -0.7)))]),
    # the saw on the lying trunk: bent over it, the left hand holding it down
    "saw": (0.8, True, [
        (0.00, "", dict(grip=(-0.12, 0.62, 0.30), haft=(0.0, 0.45, 1.0), edge=(0.0, -1.0, 0.45), left=(0.20, 0.50, 0.62), haftL=(-0.9, 0.0, 0.3), edgeL=(0.2, -0.5, 0.8), fistL=0.25, bend=46, twist=-10, hips=(0, -0.20, -0.10), width=0.34, ahead=0.40, look=44)),
        (0.36, "", dict(grip=(-0.10, 0.54, 0.62), bend=50, twist=8, hips=(0.01, -0.21, -0.04))),
        (0.80, "", dict(grip=(-0.12, 0.62, 0.30), bend=46, twist=-10, hips=(0, -0.20, -0.10)))]),
    # the sickle: a handful held by the left hand, cut low from right to left
    "reap": (0.95, False, [
        (0.00, "", dict(grip=(-0.30, 0.62, 0.34), haft=(-0.35, 0.1, 0.9), edge=(0.9, 0.0, 0.35), left=(0.16, 0.46, 0.58), haftL=(0.0, 1.0, 0.1), edgeL=(-0.3, 0.0, 1.0), fistL=0.5, bend=52, twist=-16, hips=(0, -0.28, -0.12), width=0.36, ahead=0.36, look=46)),
        (0.30, "out", dict(grip=(-0.50, 0.62, 0.30), haft=(-0.8, 0.1, 0.6), edge=(0.6, 0.0, 0.8), twist=-30, fistL=0.95)),
        (0.48, "in", dict(grip=(0.04, 0.40, 0.56), haft=(0.35, -0.05, 0.95), edge=(1.0, 0.0, -0.35), twist=16, bend=56)),
        (0.95, "", dict(grip=(-0.30, 0.62, 0.34), haft=(-0.35, 0.1, 0.9), edge=(0.9, 0.0, 0.35), twist=-16, bend=52, fistL=0.5))]),
    # building, mending, at the bench: the hammer (or the wrench) at the height of the hands
    "work": (0.75, True, [
        (0.00, "", dict(grip=(-0.16, 1.02, 0.42), haft=(0.15, 0.35, 0.9), edge=(0.1, -1.0, 0.3), left=(0.14, 0.92, 0.46), haftL=(-0.6, 0.0, 0.8), edgeL=(-0.4, -0.6, 0.7), fistL=0.6, bend=20, twist=-4, hips=(0, -0.06, -0.04), width=0.26, ahead=0.2, look=34)),
        (0.30, "out", dict(grip=(-0.22, 1.22, 0.32), haft=(0.05, 0.95, 0.25), edge=(0.1, -0.2, 1.0), twist=-10, bend=16)),
        (0.42, "in", dict(grip=(-0.10, 0.96, 0.46), haft=(0.2, 0.1, 1.0), edge=(0.1, -1.0, 0.1), twist=2, bend=23)),
        (0.75, "", dict(grip=(-0.16, 1.02, 0.42), haft=(0.15, 0.35, 0.9), edge=(0.1, -1.0, 0.3), twist=-4, bend=20))]),
    # something taken from the ground, or left on it
    "stoop": (1.1, False, [
        (0.00, "", dict(grip=(-0.22, 0.92, 0.22), haft=(0.4, 0, 0.9), edge=(0.0, -1.0, 0.3), fist=0.3, left=(0.22, 0.92, 0.22), haftL=(-0.4, 0, 0.9), edgeL=(0.0, -1.0, 0.3), fistL=0.3, width=0.30, ahead=0.24)),
        (0.45, "", dict(grip=(-0.17, 0.26, 0.46), left=(0.17, 0.26, 0.46), bend=62, hips=(0, -0.36, -0.16), look=50, fist=0.4, fistL=0.4)),
        (0.60, "", dict(grip=(-0.15, 0.27, 0.45), left=(0.15, 0.27, 0.45), fist=0.7, fistL=0.7)),
        (1.10, "", dict(grip=(-0.18, 1.06, 0.34), left=(0.18, 1.06, 0.34), bend=2, hips=(0, -0.04, 0), look=8))]),
    # the rod: cast over the right shoulder, waited on, and pulled
    "cast": (1.0, False, [
        (0.00, "", dict(grip=(-0.16, 1.06, 0.34), haft=(0.05, 0.5, 0.85), edge=(0.0, -0.9, 0.5), width=0.26, ahead=0.26, look=6, **HAFT)),
        (0.36, "out", dict(grip=(-0.26, 1.42, 0.10), haft=(-0.12, 0.85, -0.5), edge=(0.0, 0.5, 0.85), twist=-20, bend=-4, hips=(0, -0.03, -0.06), elbow=(-0.8, -0.4, 0.1))),
        (0.54, "in", dict(grip=(-0.12, 1.22, 0.50), haft=(0.05, 0.25, 1.0), edge=(0.0, -1.0, 0.25), twist=6, bend=12, hips=(0, -0.05, 0.05))),
        (1.00, "", dict(grip=(-0.16, 1.06, 0.34), haft=(0.05, 0.5, 0.85), edge=(0.0, -0.9, 0.5), twist=0, bend=4, hips=(0, -0.03, 0), elbow=(-0.6, -0.5, -0.7)))]),
    "fish": (4.0, True, [
        (0.00, "", dict(grip=(-0.16, 1.06, 0.34), haft=(0.05, 0.5, 0.85), edge=(0.0, -0.9, 0.5), width=0.26, ahead=0.26, look=10, **HAFT)),
        (2.00, "", dict(grip=(-0.155, 1.075, 0.345), haft=(0.07, 0.53, 0.85), twist=3, look=13, hips=(0.012, -0.032, 0))),
        (4.00, "", dict(grip=(-0.16, 1.06, 0.34), haft=(0.05, 0.5, 0.85), twist=0, look=10, hips=(0, -0.03, 0)))]),
    "haul": (0.9, True, [
        (0.00, "", dict(grip=(-0.12, 1.12, 0.34), haft=(0.05, 0.8, 0.6), edge=(0.0, -0.6, 0.8), width=0.34, ahead=0.34, bend=-8, hips=(0, -0.10, -0.10), look=8, **HAFT)),
        (0.45, "", dict(grip=(-0.12, 1.20, 0.26), haft=(0.1, 0.92, 0.4), bend=-14, twist=-8, hips=(0, -0.11, -0.14))),
        (0.90, "", dict(grip=(-0.12, 1.12, 0.34), haft=(0.05, 0.8, 0.6), bend=-8, twist=0, hips=(0, -0.10, -0.10)))]),
    # a lantern by the path: the arm up to it
    "light": (1.4, False, [
        (0.00, "", dict(grip=(-0.22, 1.0, 0.26), haft=(0.0, 0.9, 0.4), edge=(0, -0.4, 1))),
        (0.50, "", dict(grip=(-0.12, 1.78, 0.44), haft=(0.1, 1.0, 0.1), edge=(0, 0.1, 1), bend=-6, look=-24, twist=10, fist=0.75)),
        (0.95, "", dict(grip=(-0.11, 1.80, 0.45))),
        (1.40, "", dict(grip=(-0.22, 1.0, 0.26), haft=(0.0, 0.9, 0.4), edge=(0, -0.4, 1), bend=4, look=8, twist=0))]),
    # on the boat, the trunk of the flume and in the wagon; and from the line
    "sit": (4.0, True, [
        (0.00, "", dict(grip=(-0.19, 0.62, 0.42), haft=(0.5, 0.1, 0.9), edge=(0.1, -0.5, 0.9), left=(0.19, 0.62, 0.42), haftL=(-0.5, 0.1, 0.9), edgeL=(-0.1, -0.5, 0.9), fist=0.25, fistL=0.25, hips=(0, -0.48, 0), knees=1.0, bend=8, look=4)),
        (2.00, "", dict(bend=10, look=6, twist=4)),
        (4.00, "", dict(bend=8, look=4, twist=0))]),
    "hang": (1.6, True, [
        (0.00, "", dict(grip=(-0.20, 1.98, 0.10), haft=(1, 0, 0), edge=(0, 1, 0.1), elbow=(-1, -0.2, 0.1), left=(0.20, 1.98, 0.10), haftL=(-1, 0, 0), edgeL=(0, 1, 0.1), elbowL=(1, -0.2, 0.1), fistL=1.0, hips=(0, 0.06, -0.02), knees=0.35, bend=4, look=6)),
        (0.80, "", dict(hips=(0, 0.06, 0.03), knees=0.42)),
        (1.60, "", dict(hips=(0, 0.06, -0.02), knees=0.35))]),
    # what is carried: across the forearms, before the chest (the legs do what they do)
    "load": (3.0, True, [
        (0.00, "", dict(grip=(-0.19, 1.05, 0.36), haft=(-1, 0.1, 0.15), edge=(0.25, 0.2, 1), elbow=(-0.5, -1, -0.5), left=(0.19, 1.05, 0.36), haftL=(1, 0.1, 0.15), edgeL=(-0.25, 0.2, 1), elbowL=(0.5, -1, -0.5), fist=0.32, fistL=0.32, bend=-5, look=6)),
        (1.50, "", dict(grip=(-0.19, 1.06, 0.36), left=(0.19, 1.06, 0.36), bend=-4)),
        (3.00, "", dict(grip=(-0.19, 1.05, 0.36), left=(0.19, 1.05, 0.36), bend=-5))]),
    # only its hands are used: the fists of whoever carries a tool
    "grip": (0.1, True, [(0.0, "", dict(fistL=1.0))]),
}


def build(models):
    path = models / "people_clips.gltf"
    doc = json.loads(path.read_text())
    blob = bytearray((models / "people_clips.bin").read_bytes())
    body = Body(doc)
    if any(a["name"] in CLIPS for a in doc["animations"]): raise ValueError("people_clips.gltf: bake it again first (these clips are already in it)")

    def accessor(a, kind, component, **more):
        while len(blob) % 4: blob.append(0)
        doc["bufferViews"].append({"buffer": 0, "byteOffset": len(blob), "byteLength": a.nbytes})
        blob.extend(a.tobytes())
        doc["accessors"].append({"bufferView": len(doc["bufferViews"]) - 1, "componentType": component, "count": len(a), "type": kind, **more})
        return len(doc["accessors"]) - 1

    for name, (seconds, loop, keys) in CLIPS.items():
        poses = [solve(body, k) for k in play(keys, seconds, loop)]
        times = np.arange(len(poses), dtype=np.float32) / FPS
        at = accessor(times, "SCALAR", 5126, min=[0.0], max=[float(times[-1])])
        samplers, channels = [], []
        for n in body.order:
            q = np.array([p[0][n] for p in poses])
            for i in range(1, len(q)):
                if q[i] @ q[i - 1] < 0: q[i] = -q[i]
            samplers.append({"input": at, "output": accessor(np.round(np.clip(q, -1, 1) * 32767).astype(np.int16), "VEC4", 5122, normalized=True)})
            channels.append({"sampler": len(samplers) - 1, "target": {"node": body.index[n], "path": "rotation"}})
        samplers.append({"input": at, "output": accessor(np.array([p[1] for p in poses], np.float32), "VEC3", 5126)})
        channels.append({"sampler": len(samplers) - 1, "target": {"node": body.index[P + "Hips"], "path": "translation"}})
        doc["animations"].append({"name": name, "samplers": samplers, "channels": channels})
    doc["buffers"][0]["byteLength"] = len(blob)
    path.write_text(json.dumps(doc))
    (models / "people_clips.bin").write_bytes(blob)
    return len(doc["animations"])


if __name__ == "__main__": print("clips:", build(MODELS))
