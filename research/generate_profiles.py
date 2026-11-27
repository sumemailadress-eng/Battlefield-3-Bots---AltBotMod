"""Mode profiles (play area, patrol points, Rush sectors and M-COMs) from saved route files.

AltBotMod V15 rebuilt this generator; it reproduces the shipped RushLarge0 records field for field from
the traces (the play-area bounds of 12 levels differ by a few metres, because the shipped files are a
later the reference release than the one the 139 original records were made from).

    low/high   bounds of every waypoint
    patrol     32 waypoints evenly spread over the infantry paths (paths without a "Vehicles" entry)
    bases      bases[sector][team] = first waypoint of the first path labelled "base us N" / "base ru N"
    mcom       the waypoint of the last "mcom" action on the "mcom N interact" path, with its yaw and pitch
               RushLarge0: M-COM N is slot N (two a sector). SquadRush0: one M-COM a sector, M-COM N is slot
               2N-1 (the first of the sector's pair), so the native code's sector arithmetic stays the same.

Usage: python3 research/generate_profiles.py --mode SquadRush0 --write
"""
import argparse, collections, json, re, sys
from pathlib import Path
ROOT = Path(__file__).resolve().parents[1]
TRACES = ROOT / 'files/server/BotMod_traces'
INC = ROOT / 'files/BotMod/src/mode_profiles.inc'
CLOSE_QUARTERS = {'XP2_Palace', 'XP2_Office', 'XP2_Factory', 'XP2_Skybar'}

def load(path):
    paths = collections.OrderedDict()
    for line in path.read_text(encoding='utf-8', errors='replace').splitlines()[1:]:
        parts = line.split(';', 6)
        if len(parts) < 6: continue
        data = json.loads(parts[6]) if len(parts) > 6 and parts[6].strip() else {}
        paths.setdefault(int(parts[0]), []).append(dict(p=tuple(map(float, parts[2:5])), d=data))
    return paths

def objectives(path): return path[0]['d'].get('Objectives', [])

def profile(path, mode):
    P = load(path)
    allp = [q['p'] for pa in P.values() for q in pa]
    low = [min(p[a] for p in allp) for a in range(3)]; high = [max(p[a] for p in allp) for a in range(3)]
    pts = [q['p'] for pa in P.values() if not pa[0]['d'].get('Vehicles') for q in pa]
    patrol = [pts[round(i * (len(pts) - 1) / 31)] for i in range(32)] if pts else [(0.0, 0.0, 0.0)] * 32
    bases = [[(0.0, 0.0, 0.0)] * 3 for _ in range(9)]; mask = [0] * 9
    mcom = [dict(pos=(0.0, 0.0, 0.0), yaw=0.0, pitch=0.0, present=0) for _ in range(17)]; stages = 0
    for pa in P.values():
        for o in objectives(pa):
            m = re.fullmatch(r'base (us|ru) (\d+)', o)
            if m:
                s, t = int(m.group(2)), 1 if m.group(1) == 'us' else 2
                if 1 <= s <= 8 and not mask[s] & (1 << t): mask[s] |= 1 << t; bases[s][t] = pa[0]['p']
            m = re.fullmatch(r'mcom (\d+) interact', o)
            if m:
                n = int(m.group(1)); acts = [q for q in pa if 'Action' in q['d']]
                slot = n if mode == 'RushLarge0' else (n - 1) * 2 + 1
                if acts and 1 <= slot <= 16:
                    a = acts[-1]['d']['Action']
                    mcom[slot] = dict(pos=acts[-1]['p'], yaw=a['yaw'], pitch=a['pitch'], present=1)
                    stages = max(stages, (n + 1) // 2 if mode == 'RushLarge0' else n)
    return dict(low=low, high=high, patrol=patrol, stages=stages, baseMask=mask, bases=bases, mcom=mcom)

def f(x): return '%.6ff' % x
def v(p): return '{' + ','.join(f(x) for x in p) + '}'
def record(level, mode, r):
    return ('{"%s","%s",%s,%s,{%s},%d,{%s},{%s},{%s}}' % (level, mode, v(r['low']), v(r['high']),
            ','.join(v(p) for p in r['patrol']), r['stages'], ','.join('%du' % m for m in r['baseMask']),
            ','.join('{' + ','.join(v(p) for p in s) + '}' for s in r['bases']),
            ','.join('{%s,%s,%s,%d}' % (v(m['pos']), f(m['yaw']), f(m['pitch']), m['present']) for m in r['mcom'])))

def complete(r):
    return r['stages'] >= 1 and all(r['baseMask'][s] == 6 for s in range(1, r['stages'] + 1)) and \
        all(r['mcom'][(s - 1) * 2 + 1]['present'] for s in range(1, r['stages'] + 1))

if __name__ == '__main__':
    ap = argparse.ArgumentParser(); ap.add_argument('--mode', default='SquadRush0'); ap.add_argument('--write', action='store_true')
    a = ap.parse_args()
    out = []
    for path in sorted(TRACES.glob('*_%s.map' % a.mode)):
        level = path.name[:-len('_%s.map' % a.mode)]
        if a.mode == 'SquadRush0' and level in CLOSE_QUARTERS: continue   # the server runs no Squad Rush there
        r = profile(path, a.mode)
        if not complete(r): print('skip', level, '(incomplete sectors)'); continue
        out.append(record(level, a.mode, r))
    print(len(out), a.mode, 'profiles')
    if a.write:
        src = INC.read_text()
        src = re.sub(r'\n\{"[^"]+","%s",[^\n]*' % a.mode, '', src)   # replace earlier ones
        body, tail = src.rsplit('\n};', 1)
        body = body.rstrip(',')
        INC.write_text(body + ',\n' + ',\n'.join(out) + '\n};' + tail)
