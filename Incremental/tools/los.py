# La isla que se hace sola: the line of sight from the spawn (eye 1.7 m) to a cave (by default the first one; map v3: the mine's mouth) over
# the ground (port of incremental_data's inSight, without bumps):  python -I los.py <island.json> [cave id]
import json, math, os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from hmap import Island
j = json.load(open(sys.argv[1], encoding='utf-8'))
isl = Island(j)
sp = (j['spawn']['x'], j['spawn']['y'])
cave = [c for c in j['caves'] if len(sys.argv) < 3 or c['id'] == sys.argv[2]][0]['at']
eye = isl.h(sp) + 1.7
tgt = isl.h(tuple(cave)) + 1.2
print('spawn ground %.2f eye %.2f cave ground %.2f target %.2f' % (eye - 1.7, eye, tgt - 1.2, tgt))
L = math.hypot(cave[0] - sp[0], cave[1] - sp[1]); n = int(L / 0.5)
worst = -1e9
for k in range(1, n):
    t = k / n
    p = (sp[0] + (cave[0] - sp[0]) * t, sp[1] + (cave[1] - sp[1]) * t)
    g = isl.h(p); line = eye + (tgt - eye) * t
    if g - line > worst: worst, wp = g - line, (p, g, line)
print('worst ground over line: %.2f at (%.1f, %.1f) ground %.2f line %.2f' % (worst, wp[0][0], wp[0][1], wp[1], wp[2]))
