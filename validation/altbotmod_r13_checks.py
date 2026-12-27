#!/usr/bin/env python3
"""AltBotMod Release 1.3 - the reference dev bots' 3.7 meshes and Rush defenders, adapted (offline checks).

1. Version-3 meshes: a mode's file is a section of the level's shared mesh (navzones/shared/<Level>.json); the converter
   expands it (which shared points, which shared connections left out, the mode's own connections, zone points as runs) -
   on synthetic data, and every shipped .zon loads.
2. M-COM zones lose the points that lead to the M-COM only the long way round (another floor, a dead end at the edge).
3. Open meshes: the whole area they cover is in the .zon (zone kind 4); zn_zone_near never takes it for an objective,
   zn_area_at finds it. The planner walks the mesh from further out only after the saved routes found no way.
4. On the shipped files: the four Capture the Flag meshes are one piece over the whole area and hold every route piece
   end the walking maps did not reach; Kiasar Railroad Squad Rush M-COM 1 is joined to the spawns beside it.
5. Rush: one M-COM of the stage destroyed - half of the defenders hold the ground there; an armed M-COM calls them back.
"""
from pathlib import Path
import argparse, json, os, subprocess, sys, tempfile
ROOT = Path(__file__).resolve().parents[1]; SRC = ROOT / 'files/BotMod/src'; ZON = ROOT / 'files/server/BotMod_traces/navzones'
VAL = Path(__file__).resolve().parent
sys.path.insert(0, str(VAL / 'tools')); sys.path.insert(0, str(ROOT / 'tools'))
import navzones_convert as N

def run(cmd): return subprocess.run(cmd, check=True, capture_output=True, text=True).stdout

def check_expand():
    base = {'id': 'x1', 'points': [[0, 0, 0, 1, 0, 2], [5, 0, 0, 1, 0, 0], [10, 0, 0, 1, 0, 4], [15, 0, 0, 1, 0, 0], [99, 0, 99, 1, 0, 0]],
            'edges': [[0, 1, 5.0, []], [1, 2, 5.0, [[7, 0, 1]]], [2, 3, 5.0, []], [3, 4, 9.0, []]]}
    sec = {'base': 'L', 'id': 'x1', 'points': [0, 4], 'without': [2, 1], 'edges': [[0, 3, 15.0, [], 1, [], -1]],
           'zones': [{'name': 'mcom 1', 'kind': 'mcom', 'center': [0, 0, 0], 'radius': 30, 'inside': [1, 2]}]}
    d = N.expand(base, sec)
    assert [p[:3] for p in d['points']] == [[0, 0, 0], [5, 0, 0], [10, 0, 0], [15, 0, 0]]
    assert [e[:2] for e in d['edges']] == [[0, 1], [1, 2], [0, 3]] and d['edges'][1][3] == [[7, 0, 1]] and d['edges'][2][6] == -1
    assert d['zones'][0]['inside'] == [1, 2] and d['points'][1][5] & 1 and d['points'][2][5] == 5 and not d['points'][3][5] & 1
    try: N.expand(base, dict(sec, id='other')); raise AssertionError('another version taken')
    except ValueError: pass
    print('PASS: a version-3 mode file expands from the level\'s shared mesh (runs of points, connections left out, its own one-way connection, zone points); another version is refused')

def check_trim():
    # an M-COM on the ground at (0,0,0); a floor 10 m up inside the circle, reached only 70 m round; a dead-end piece
    pts = [[x, 0, 0, 1, 0, 0] for x in range(0, 25, 5)] + [[5, 10, 5, 1, 0, 0], [10, 10, 5, 1, 0, 0]] + [[x, 0, 60, 1, 0, 0] for x in range(0, 60, 5)] + [[20, 0, 20, 1, 0, 0]]
    e = [[k, k + 1, 5.0, []] for k in range(4)] + [[5, 6, 5.0, []], [4, 7, 60.0, []], [7, 6, 70.0, []]] + [[k, k + 1, 5.0, []] for k in range(7, 18)]
    d = {'points': pts, 'edges': e, 'zones': [{'kind': 'mcom', 'center': [0, 0, 0], 'radius': 30, 'inside': [0, 1, 2, 3, 4, 5, 6, 19]}]}
    dropped = N.trim_mcom_zones(d)
    assert d['zones'][0]['inside'] == [0, 1, 2, 3, 4] and dropped == 3, d['zones'][0]['inside']
    print('PASS: an M-COM zone keeps the ground that leads to it; the floor above (70 m round) and a lone dead end are left out')

def check_c(cc, san):
    with tempfile.TemporaryDirectory() as td:
        t = Path(td) / 't.c'
        t.write_text(r'''
#include "zone_nav.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
int main(int c, char **v) {
  ZoneNet z; const char *txt = "AltBotMod navzones 1 T\nP 3\n0 0 0 1\n5 0 0 0\n300 0 0 0\nE 2\n0 1 5 0 0 0\n1 2 295 0 0 0\nZ 2\n2 30 0 0 0 1 mcom_1\n0\n4 400 150 0 0 0 arena\n\n";
  assert(zn_load_text(&z, txt) && z.nz == 2 && z.zones[1].kind == ZN_KIND_AREA && !z.zones[1].ninside);
  float far[3] = {140, 0, 0}, out[3] = {600, 0, 0}, near0[3] = {1, 0, 0};
  assert(zn_zone_near(&z, far, 0, 400) == 0);              /* the area is never an objective */
  assert(zn_zone_near(&z, near0, ZN_KIND_AREA, 400) == 1);
  assert(zn_area_at(&z, far) == 1 && zn_area_at(&z, out) == -1);
  zn_free(&z);
  int bad = 0, n = 0, open = 0;
  for (int k = 1; k < c; k++) { if (!zn_load(&z, v[k])) { printf("FAIL %s\n", v[k]); bad++; continue; } n++; for (int q = 0; q < z.nz; q++) if (z.zones[q].kind == ZN_KIND_AREA) { open++; break; } zn_free(&z); }
  printf("%d %d %d\n", n, bad, open); return bad; }
''')
        exe = Path(td) / 't'
        run([cc, *san, '-std=gnu11', '-O1', '-Wall', '-I', str(SRC), str(t), str(SRC / 'zone_nav.c'), '-lm', '-o', str(exe)])
        files = sorted(str(p) for p in ZON.glob('*.zon'))
        n, bad, open_ = map(int, run([str(exe), *files]).split()[-3:])
    assert n == len(files) >= 110 and not bad and open_ >= 25, (n, bad, open_)
    print('PASS: zone kind 4 (an open mesh\'s area) - never taken for an objective, found by zn_area_at; all %d shipped meshes load, %d of them open' % (n, open_))

def check_shipped(cc):
    with tempfile.TemporaryDirectory() as td:
        t = Path(td) / 'q.c'
        t.write_text(r'''
#include "zone_nav.h"
#include <stdio.h>
#include <stdlib.h>
static float o[8192 * 3]; static unsigned char f[8192];
int main(int c, char **v) { ZoneNet z; if (!zn_load(&z, v[1])) return 2;
  for (int k = 2; k + 5 < c; k += 6) { float a[3] = {atof(v[k]), atof(v[k+1]), atof(v[k+2])}, b[3] = {atof(v[k+3]), atof(v[k+4]), atof(v[k+5])};
    int p = zn_closest(&z, a, 9, 2.5f), q = zn_closest(&z, b, 10, 3.5f), part = 0; float L = 0;
    int n = p >= 0 && q >= 0 && z.pts[p].part == z.pts[q].part ? zn_route(&z, p, q, o, f, 8192, &part, &L) : 0;
    printf("%d %d %d\n", n > 0, zn_area_at(&z, a) >= 0, zn_area_at(&z, b) >= 0); }
  return 0; }
''')
        exe = Path(td) / 'q'
        run([cc, '-O1', '-w', '-I', str(SRC), str(t), str(SRC / 'zone_nav.c'), '-lm', '-o', str(exe)])
        from build_route_companions import parse
        bases = {'XP5_001': ((361.7, 107.2, -6.8), (-45.9, 108.3, 52.0)), 'XP5_002': ((-2025.4, 59.3, -230.6), (-1885.5, 50.2, 180.2)),
                 'XP5_003': ((448.6, 155.0, -828.1), (-212.7, 155.0, -875.9)), 'XP5_004': ((-903.6, 151.4, -1093.6), (-853.2, 148.3, -710.2))}
        ends = 0
        for lv, (us, ru) in bases.items():
            args = [*map(str, us), *map(str, ru)]
            p, veh = parse(str(ROOT / 'tools/route_connectors' / ('%s_CaptureTheFlag0.map' % lv)))
            for k, w in p.items():
                if k in veh: continue
                for e in (w[0], w[-1]): args += [*map(str, e[1:4]), *map(str, us)]; ends += 1
            rows = [r.split() for r in run([str(exe), str(ZON / ('%s_CaptureTheFlag0.zon' % lv)), *args]).strip().split('\n')]
            assert all(r == ['1', '1', '1'] for r in rows), (lv, rows)
        # Kiasar Railroad Squad Rush: M-COM 1 (one lone point in the old mesh) and the US spawn beside it
        r = run([str(exe), str(ZON / 'XP5_003_SquadRush0.zon'), '490', '155', '-769', '513.33', '155.79', '-791.6']).split()
        assert r[0] == '1', r
    print('PASS: Capture the Flag on all four End Game maps - one open mesh between both stands, holding all %d route piece ends; Kiasar Railroad Squad Rush M-COM 1 joined to the spawn beside it' % ends)

def check_planner():
    zn = (SRC / 'zone_native.inc').read_text(); core = (SRC / 'core.c').read_text(); modes = (SRC / 'modes_native.inc').read_text()
    a, b, c = core.index('int zr = zone_plan(i, soldier, tx, ty, tz, 0);'), core.index('int traced = trace_plan(i, soldier, tx, ty, tz);'), core.index('int zr = zone_plan(i, soldier, tx, ty, tz, 1);')
    assert a < b < c < core.index('return direct_path(i, soldier, to);', c)
    assert 'int ar = wide ? zn_area_at(&g_zone, to) : -1;' in zn and 'dist2(pos, to) > ZONE_OPEN_REACH * ZONE_OPEN_REACH' in zn and 'botExtra = wide ? ZONE_FAR_EXTRA : ZONE_BOT_EXTRA' in zn
    assert "if(team!=2 || (i&1) || target<1 || target>16 || g_rush.objective[target].status==BM_RUSH_ARMED)return NULL;" in modes
    assert '{const float *hold=rush_fallen_hold(i,team,target);if(hold)goal=hold;}' in modes
    assert "}else if(team==2 && g_rush.objective[target].status==BM_RUSH_ARMED && g_modeBot[i].goalReady && dist2(g_modeBot[i].goal,goal)>45*45){" in modes
    print('PASS: the mesh from further out only after the saved routes (then the grid); Rush - every other defender holds the fallen M-COM\'s ground, an armed one calls them back')

if __name__ == '__main__':
    ap = argparse.ArgumentParser(); ap.add_argument('--cc', default=os.environ.get('CC', 'gcc')); ap.add_argument('--sanitize', action='store_true'); a = ap.parse_args()
    san = ['-g', '-fsanitize=address,undefined', '-fno-sanitize-recover=all'] if a.sanitize else []
    check_expand(); check_trim(); check_c(a.cc, san); check_shipped(a.cc); check_planner()
