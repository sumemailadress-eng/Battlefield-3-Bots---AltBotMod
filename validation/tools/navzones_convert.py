#!/usr/bin/env python3
"""AltBotMod V34 (Release 1.3: also mesh version 3, a section of the level's shared mesh): the objective walking meshes (navzones/<Level>_<Mode>.json) -> the plain
text files BotModCore.dll reads (BotMod_traces/navzones/<Level>_<Mode>.zon). Format: see files/BotMod/src/zone_nav.h.

usage: navzones_convert.py <navzones folder> <output folder>
Only the infantry mesh is taken (the vehicle mesh is not used by AltBotMod). Every index is checked; a file that does not
check out is skipped with a message (never a half file)."""
import json, os, sys, math

KINDS = {'capturepoint': 1, 'mcom': 2, 'base': 3}
AREA = 4   # Release 1.3: an open mesh's whole area (the arena of an open Rush / Conquest / CTF mesh), no points listed

def fnum(v):
    v = float(v)
    if not math.isfinite(v): raise ValueError('not finite')
    return ('%.2f' % v).rstrip('0').rstrip('.') if '.' in ('%.2f' % v) else '%.2f' % v

def runs(r):
    """The indices of the runs { start, count, start, count... } (mesh version 3)."""
    r = r or []
    for k in range(0, len(r) - 1, 2):
        s = int(r[k])
        yield from range(s, s + int(r[k + 1]))

def expand(base, sec):
    """Release 1.3: a version-3 mode file holds only its section of the mesh all modes of the level share
    (navzones/shared/<Level>.json): which shared points it has, which shared connections it leaves out, the connections
    only it has, and its zones with their points as runs. The whole mesh of the mode, as a version-2 file has it."""
    if base.get('id') != sec.get('id'): raise ValueError('the shared mesh %s is of another version' % sec.get('base'))
    local, pts = {}, []
    for i in runs(sec.get('points')):
        q = base['points'][i]; local[i] = len(pts); pts.append(list(q[:6]) + [0] * (6 - len(q[:6])))
    without = set(runs(sec.get('without')))
    edges = []
    for k, e in enumerate(base['edges']):
        a, b = local.get(int(e[0])), local.get(int(e[1]))
        if a is None or b is None or k in without: continue
        edges.append([a, b, e[2], e[3] if len(e) > 3 else []])
    for e in sec.get('edges') or []:
        a, b = local.get(int(e[0])), local.get(int(e[1]))
        if a is None or b is None: continue
        edges.append([a, b] + list(e[2:]))
    zones = []
    for z in sec.get('zones') or []:
        z = dict(z); inside = [local[i] for i in runs(z.get('inside')) if i in local]
        for i in inside: pts[i][5] = int(pts[i][5]) | 1   # in a zone: a matter of the mode
        z['inside'] = inside; zones.append(z)
    return {'points': pts, 'edges': edges, 'zones': zones, 'areas': sec.get('areas') or []}

MCOM_FLOOR, MCOM_DETOUR_FACTOR, MCOM_DETOUR_MIN, MCOM_PART_MARGIN, MIN_PART = 3.0, 2.0, 20.0, 5.0, 10

def trim_mcom_zones(d):
    """Release 1.3 (as the reference dev bots' 3.7 do when they load a mesh): an M-COM's zone is a circle, so it also takes
    points that lead to the M-COM only the long way round - a floor 10 m above it, a dead end between crates at its edge,
    stairs behind a closed door. Bots sent to guard there blocked each other on the way back out. Kept: the biggest
    connected piece of the zone with a point about as close to the M-COM (on its floor) as the closest, and of it the
    points the mesh leads to the M-COM within twice their distance (20 m at least). Returns the points left out."""
    import heapq
    pts, nb = d['points'], {}
    for e in d['edges']:
        a, b, length = int(e[0]), int(e[1]), float(e[2])
        nb.setdefault(a, []).append((b, length)); nb.setdefault(b, []).append((a, length))
    part, size = {}, []
    for s0 in range(len(pts)):
        if s0 in part: continue
        stack, n = [s0], 0; part[s0] = len(size)
        while stack:
            c = stack.pop(); n += 1
            for o, _ in nb.get(c, ()):
                if o not in part: part[o] = len(size); stack.append(o)
        size.append(n)
    dropped = 0
    for z in d['zones']:
        if z.get('kind') != 'mcom' or not z.get('inside'): continue
        cx, cy, cz = (float(v) for v in z['center'])
        inside = set(z['inside']); known, pieces = set(), []
        for st in z['inside']:
            if st in known or size[part[st]] < MIN_PART: continue
            piece, todo, dist = set(), [st], math.inf; known.add(st)
            while todo:
                c = todo.pop(); piece.add(c); p = pts[c]
                if abs(p[1] - cy) <= MCOM_FLOOR: dist = min(dist, math.hypot(p[0] - cx, p[2] - cz))
                for o, _ in nb.get(c, ()):
                    if o in inside and o not in known: known.add(o); todo.append(o)
            pieces.append((piece, dist))
        if not pieces: continue
        lo = min(dd for _, dd in pieces)
        best = None
        for piece, dd in pieces:
            if dd < math.inf and dd <= lo + MCOM_PART_MARGIN and (best is None or len(piece) > len(best)): best = piece
        if not best: continue
        cost, heap = {}, []
        for q in z['inside']:
            if q in best and abs(pts[q][1] - cy) <= MCOM_FLOOR: cost[q] = 0.0; heap.append((0.0, q))
        if not heap: continue
        heapq.heapify(heap); limit = max(MCOM_DETOUR_MIN, MCOM_DETOUR_FACTOR * float(z.get('radius', 30))); closed = set()
        while heap:
            c0, c = heapq.heappop(heap)
            if c in closed: continue
            closed.add(c)
            for o, length in nb.get(c, ()):
                n = c0 + length
                if n <= limit and n < cost.get(o, math.inf): cost[o] = n; heapq.heappush(heap, (n, o))
        keep = [q for q in z['inside'] if q in best and cost.get(q, math.inf) <= max(MCOM_DETOUR_MIN, MCOM_DETOUR_FACTOR * math.hypot(pts[q][0] - cx, pts[q][2] - cz))]
        dropped += len(z['inside']) - len(keep); z['inside'] = keep
    return dropped

def load(src):
    d = json.load(open(src))
    if d.get('base'):
        shared = os.path.join(os.path.dirname(src), 'shared', '%s.json' % d['base'])
        d = expand(json.load(open(shared)), d)
        d['trimmed'] = trim_mcom_zones(d)
    return d

def convert(src, dst):
    d = load(src)
    name = os.path.splitext(os.path.basename(src))[0]
    if not any(z.get('kind') in KINDS for z in d.get('zones', [])): raise ValueError('no objective zones (deathmatch arena)')
    pts = d['points']; np = len(pts)
    if not np: raise ValueError('no points')
    out = ['AltBotMod navzones 1 %s' % name, 'P %d' % np]
    for p in pts:
        flags = int(p[5]) if len(p) > 5 else 0
        out.append('%s %s %s %d' % (fnum(p[0]), fnum(p[1]), fnum(p[2]), flags & 7))
    edges = []
    for e in d['edges']:
        a, b, length = int(e[0]), int(e[1]), float(e[2])
        if not (0 <= a < np and 0 <= b < np) or a == b: continue
        corners = e[3] if len(e) > 3 and e[3] else []
        jumps = e[5] if len(e) > 5 and e[5] else []
        oneway = int(e[6]) if len(e) > 6 and e[6] else 0
        if oneway not in (-1, 0, 1) or len(corners) > 32: continue
        mask = 0
        for j in jumps:
            j = int(j)
            if 0 <= j < min(32, len(corners)): mask |= 1 << j
        line = '%d %d %s %d %d %d' % (a, b, fnum(length), oneway, len(corners), mask)
        if corners: line += ' ' + ' '.join('%s %s %s' % (fnum(c[0]), fnum(c[1]), fnum(c[2])) for c in corners)
        edges.append(line)
    out.append('E %d' % len(edges)); out += edges
    zones = [z for z in d['zones'] if z.get('kind') in KINDS]
    # an open mesh (it covers the ground between the objectives, not only round them): its area, once
    areas = [a for a in d.get('areas', []) if a.get('kind') == 'spawn' and float(a.get('radius', 0)) > 100 and a.get('center')][:1]
    out.append('Z %d' % (len(zones) + len(areas)))
    for z in zones:
        inside = [int(i) for i in z.get('inside', []) if 0 <= int(i) < np]
        c = z['center']
        zname = str(z['name']).replace(' ', '_')[:23] or 'zone'
        out.append('%d %s %s %s %s %d %s' % (KINDS[z['kind']], fnum(z.get('radius', 20)), fnum(c[0]), fnum(c[1]), fnum(c[2]), len(inside), zname))
        out.append(' '.join(str(i) for i in inside))
    for a in areas:
        c = a['center']
        out.append('%d %s %s %s %s 0 %s' % (AREA, fnum(a.get('radius', 0)), fnum(c[0]), fnum(c[1]), fnum(c[2]), (str(a.get('name') or 'area').replace(' ', '_')[:23])))
        out.append('')
    tmp = dst + '.tmp'
    with open(tmp, 'w', newline='\n') as f: f.write('\n'.join(out) + '\n')
    os.replace(tmp, dst)
    return np, len(edges), len(zones)

def main():
    src, dst = sys.argv[1], sys.argv[2]
    os.makedirs(dst, exist_ok=True)
    ok = bad = 0
    for fn in sorted(os.listdir(src)):
        if not fn.endswith('.json'): continue
        try:
            n = convert(os.path.join(src, fn), os.path.join(dst, fn[:-5] + '.zon')); ok += 1
        except Exception as ex:
            print('skipped %s: %s' % (fn, ex)); bad += 1
    print('converted %d mesh file(s), skipped %d' % (ok, bad))
    return 0 if ok else 1

if __name__ == '__main__': sys.exit(main())
