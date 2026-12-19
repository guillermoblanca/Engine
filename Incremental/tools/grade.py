# La isla que se hace sola: the grade of a walked path every half metre over the ground (port of incremental_data's check, without bumps):
#     python -I grade.py <island.json> <path id> [metres to print]
import json, math, os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from hmap import Island
j = json.load(open(sys.argv[1], encoding='utf-8')); isl = Island(j)
pid = sys.argv[2]; upto = float(sys.argv[3]) if len(sys.argv) > 3 else 1e9
pts = [p for p in j['paths'] if p['id'] == pid][0]['points']
walked = 0; prev = pts[0][:2]; ph = isl.h(tuple(prev))
for a, b in zip(pts, pts[1:]):
    n = max(1, int(math.hypot(b[0]-a[0], b[1]-a[1]) / 0.5))
    for k in range(1, n + 1):
        q = (a[0] + (b[0]-a[0])*k/n, a[1] + (b[1]-a[1])*k/n); h = isl.h(q); r = math.hypot(q[0]-prev[0], q[1]-prev[1]); walked += r
        if walked <= upto: print('%5.1f (%5.1f,%6.1f) h %.2f grade %4.1f%%' % (walked, q[0], q[1], h, 100*abs(h-ph)/r))
        prev, ph = q, h
