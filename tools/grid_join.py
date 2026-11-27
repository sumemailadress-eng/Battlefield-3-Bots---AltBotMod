#!/usr/bin/env python3
"""AltBotMod Release 1.2: join a point to a level's saved route network over a path the server's own walking map
(BotMod_nav_<Level>_<Mode>.bin, written while that map is played) shows can be walked.

Used to finish route connectors whose ends stop short of the network (more than CONNECT_H away), and to give an
objective with no saved route nearby (a Squad Rush M-COM) a short route piece. Nothing is guessed: a join is kept only
when the walking map has a path from the point to a network waypoint, the path starts and ends on those points, and it is
not a long detour.

  <joinc> is tools/grid_join_walk.c built natively against files/BotMod/src/nav.c (Linux: gcc -O2 -I<a windows.h stub>
  -Ifiles/BotMod/src tools/grid_join_walk.c files/BotMod/src/nav.c -lm -o joinc).
  grid_join.py <joinc> <grid.bin> <network.map>[,<more.map>...] x y z [x y z ...]
prints one JSON object per point: {"point": [...], "path": [[x,y,z], ...] (point first, network waypoint last) or null, "why": ...}
"""
import json, math, subprocess, sys, os
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from build_route_companions import parse

SEARCH_H, SEARCH_V = 150.0, 25.0  # network waypoints this close are tried
TRIES = 8                         # the nearest this many
END_GAP = 3.5                     # the walking-map path must start / end this close to the two points
DETOUR = 1.8                      # and be no longer than this times the straight distance (+10 m)

def network(maps):
    pts = []
    for m in maps:
        paths, veh = parse(m)
        for k, v in paths.items():
            if k in veh: continue
            pts += [(x, y, z) for (_, x, y, z, _, _) in v]
    return pts

def walk(joinc, grid, a, b):
    out = subprocess.run([joinc, grid, *map(str, a), *map(str, b)], capture_output=True, text=True, check=True).stdout.split('\n')
    head = out[0].split()
    if head[0] != 'PATH': raise SystemExit(out[0])
    n = int(head[1])
    if not n: return None, 0, 0, 0
    pts = [tuple(map(float, l.split())) for l in out[1:1 + n]]
    return pts, float(head[2]), float(head[3]), float(head[4])

def join(joinc, grid, net, p):
    cand = sorted((math.hypot(q[0] - p[0], q[2] - p[2]), q) for q in net if abs(q[1] - p[1]) <= SEARCH_V)
    cand = [c for c in cand if c[0] <= SEARCH_H]
    best = None; why = 'no network waypoint within %.0f m' % SEARCH_H if not cand else 'the walking map has no path'
    seen = []
    for d, q in cand:
        if len(seen) >= TRIES: break
        if any(math.dist(q, s) < 4.0 for s in seen): continue
        seen.append(q)
        pts, length, g0, g1 = walk(joinc, grid, p, q)
        if not pts: continue
        if g0 > END_GAP or g1 > END_GAP: why = 'the walking map does not reach the point (%.1f / %.1f m short)' % (g0, g1); continue
        if length > DETOUR * d + 10: why = 'only a long detour (%.0f m for %.0f m)' % (length, d); continue
        if best is None or length < best[0]: best = (length, [list(p)] + [list(x) for x in pts[1:-1]] + [list(q)], d)
    if best: return {'point': list(p), 'path': [[round(c, 2) for c in x] for x in best[1]], 'length': round(best[0], 1), 'straight': round(best[2], 1)}
    return {'point': list(p), 'path': None, 'why': why}

if __name__ == '__main__':
    joinc, grid, maps = sys.argv[1], sys.argv[2], sys.argv[3].split(',')
    net = network(maps); v = list(map(float, sys.argv[4:]))
    for i in range(0, len(v) - 2, 3): print(json.dumps(join(joinc, grid, net, tuple(v[i:i + 3]))))
