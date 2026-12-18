# Writes visuals_incremental.json, elements.json and layout.json of La isla que se hace sola from the batches (wood, clay, ...): how the
# phase-1 placeholders are authored (sRGB palette to linear, row/ring helpers). Running it overwrites those three files: edit the batch, not the JSON.
#   python -I Incremental/tools/phase1_models/build.py assets/data/incremental wood[,clay,...]
import json, os, sys, importlib
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from palette import PALETTE, MATERIALS

out = sys.argv[1]
batches = sys.argv[2].split(',')
models, elements, layout = {}, {}, []
for b in batches:
    mod = importlib.import_module(b)
    models.update(mod.MODELS)
    elements.update(mod.ELEMENTS)
    layout += mod.LAYOUT

def dumps_line(o):
    return json.dumps(o, ensure_ascii=False, separators=(', ', ': '))

def write(path, text):
    with open(path, 'w', encoding='utf-8', newline='\n') as f:
        f.write(text)

# visuals
lines = ['{',
         '  "_doc": "Placeholder pieces of La isla que se hace sola (diseno-elementos.md), in the format of assets/data/visuals.json (loaded with LoadVisualsFile into a library of its own). Only primitives (box, cylinder, blob, blade), no vertex colour: every tint is a material of the palette (elements.json \\"palette\\"; colour = the hex as linear RGB, checked by the incremental_data test). Model ids start with inc_; a moving part is a model of its own built around its pivot (elements.json moves it).",',
         '  "visuals": {', '    "materials": {']
mats = list(MATERIALS.items())
for i, (k, v) in enumerate(mats):
    lines.append('      ' + json.dumps(k) + ': ' + dumps_line(v) + (',' if i < len(mats) - 1 else ''))
lines += ['    },', '    "models": {']
items = list(models.items())
for i, (k, m) in enumerate(items):
    lines.append('      ' + json.dumps(k) + ': {')
    lines.append('        "note": ' + json.dumps(m["note"], ensure_ascii=False) + ',')
    if "variants" in m:
        lines.append('        "variants": ' + str(m["variants"]) + ',')
    lines.append('        "parts": [')
    for j, p in enumerate(m["parts"]):
        lines.append('          ' + dumps_line(p) + (',' if j < len(m["parts"]) - 1 else ''))
    lines.append('        ]')
    lines.append('      }' + (',' if i < len(items) - 1 else ''))
lines += ['    }', '  }', '}', '']
write(out + '/visuals_incremental.json', '\n'.join(lines))

# elements
lines = ['{',
         '  "_doc": "The elements of the island (diseno-elementos.md 3), each one or more models of visuals_incremental.json. kind: node, station, machine, building, pile, tool, prop. footprint (m, x by z) and the origin at the centre of the base, front toward +Z, are fixed from phase 1 on (rule 5). obstacle: radius the player cannot walk through. big: a big machine or building (40 primitives instead of 24). A part with a motion moves at its pace about its own origin (Incremental/src/Elements.h: spin rpm, swing/hammer degrees, press/slide/shuttle metres, breathe/flicker scale, period seconds); every machine has one (rule 7).",',
         '  "palette": {']
pal = list(PALETTE.items())
for i, (k, v) in enumerate(pal):
    lines.append('    ' + json.dumps(k) + ': ' + json.dumps(v, ensure_ascii=False) + (',' if i < len(pal) - 1 else ''))
lines += ['  },', '  "elements": {']
items = list(elements.items())
for i, (k, e) in enumerate(items):
    head = {kk: vv for kk, vv in e.items() if kk != "parts"}
    lines.append('    ' + json.dumps(k) + ': ' + dumps_line(head)[:-1] + ', "parts": [')
    for j, p in enumerate(e["parts"]):
        lines.append('      ' + dumps_line(p) + (',' if j < len(e["parts"]) - 1 else ''))
    lines.append('    ]}' + (',' if i < len(items) - 1 else ''))
lines += ['  }', '}', '']
write(out + '/elements.json', '\n'.join(lines))

# layout
lines = ['{',
         '  "_doc": "Where the elements stand (x, z in metres from the islet centre; yaw degrees; scale; fill: a pile\'s height 0..1). ring: the ring it stands on; it shows once that ring has emerged (phase 1: --emerged=N shows the first N rings).",',
         '  "placements": [']
for i, t in enumerate(layout):
    d = {"element": t[0], "ring": t[1], "x": t[2], "z": t[3], "yaw": t[4], "scale": t[5]}
    if len(t) > 6: d["fill"] = t[6]
    lines.append('    ' + dumps_line(d) + (',' if i < len(layout) - 1 else ''))
lines += ['  ]', '}', '']
write(out + '/layout.json', '\n'.join(lines))
print(len(models), 'models', len(elements), 'elements', len(layout), 'placements')
