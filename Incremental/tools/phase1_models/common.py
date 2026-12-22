def P(name, shape, material, pos=(0, 0, 0), size=(1, 1, 1), rot=(0, 0, 0), **kw):
    d = {"name": name, "shape": shape}
    if any(pos): d["pos"] = [round(v, 3) for v in pos]
    if any(rot): d["rot"] = [round(v, 3) for v in rot]
    d["size"] = [round(v, 3) for v in size]
    d["material"] = material
    d.update(kw)
    return d

def K(name, model, material, pos=(0, 0, 0), rot=(0, 0, 0), **kw):
    """A Blender model (Incremental/tools/blender/models/<model>.py, exported to assets/models/incremental/<model>.glb): one part, drawn
    as the file is; `material` only lends its layers (the colours are the file's materials, named by inc_ ids). **kw goes to the part as
    for the primitives (count, layout, spacing, columns, show, progressive...): a pile repeats one modelled piece."""
    return P(name, "model", material, pos, (1, 1, 1), rot, model=f"models/incremental/{model}.glb", **kw)

def M(note, parts, variants=None):
    m = {"note": note, "parts": parts}
    if variants is not None: m["variants"] = variants
    return m

def part(model, pos=(0, 0, 0), rot=(0, 0, 0), motion=None, fill=None):
    d = {"model": model}
    if any(pos): d["pos"] = [round(v, 3) for v in pos]
    if any(rot): d["rot"] = [round(v, 3) for v in rot]
    if fill is not None: d["fill"] = fill
    if motion: d["motion"] = motion
    return d

def E(kind, footprint, height, parts, obstacle=0.0, big=False, note="", sits_low=False, site=False):
    d = {"kind": kind, "footprint": footprint, "height": height}
    # a work of the map v3 whose goal is not in economy.json yet: the game draws only its stakes until a goal builds it (Elements.h Site)
    if site: d["site"] = True
    if obstacle: d["obstacle"] = obstacle
    if big: d["big"] = True
    # rocks and heaps: the game stands them on the lowest ground under the footprint, sunk into a slope (Elements.h StandHeight)
    if sits_low: d["sitsLow"] = True
    if note: d["note"] = note
    d["parts"] = parts
    return d

# ring copies turn so their local X points out from the centre (rim: Z along the rim; spokes and paddles: X out)
# a wheel built lying flat (its axle along Y, centred at the origin): the element stands it up with the part's rot, and spins it about Y
def wheel_parts(prefix, radius, width, material, rim=10, spokes=5, paddles=0, paddle_material=None, hub_material="inc_iron"):
    import math
    seg = 2 * math.pi * radius / rim * 1.05
    parts = [
        P(prefix + " Rim", "box", material, (0, 0, 0), (0.08, width, seg), count=rim, layout="ring", radius=radius),
        P(prefix + " Spoke", "box", material, (0, 0, 0), (radius, 0.06, 0.07), count=spokes, layout="ring", radius=radius / 2),
        P(prefix + " Hub", "cylinder", hub_material, (0, -width / 2 - 0.05, 0), (0.22, width + 0.1, 0.22), sides=8),
    ]
    if paddles:
        parts.append(P(prefix + " Paddle", "box", paddle_material or material, (0, 0, 0), (0.34, width, 0.05), count=paddles, layout="ring", radius=radius + 0.1))
    return parts
