#!/usr/bin/env python3
"""AltBotMod V35.4 - the rest of the reference's November work, adapted (offline checks).

1. One-way drops: a drop recorded on the way down (a ledge, a wall, a fall and the chute glide) is walked down only;
   a steep piece recorded going up (a ladder) stays two-way (v354_trace_drop_tests.c on synthetic data; on the shipped
   files: Damavand Peak's Rush jump - path 38 of MP_013_RushLarge0 - joins the summit to the valley).
2. Route connectors: the reference's Squad Rush (12 levels) and Capture the Flag (End Game) pieces, in
   tools/route_connectors, are in the companions of those modes, joined to the network at their ends.
3. Bot-against-bot sight is shared: a bot an enemy bot sees looks back on its next tick with no ray of its own.
"""
from pathlib import Path
import argparse, os, re, subprocess, sys, tempfile
ROOT = Path(__file__).resolve().parents[1]; SRC = ROOT / 'files/BotMod/src'; TRACES = ROOT / 'files/server/BotMod_traces'
VAL = Path(__file__).resolve().parent

def run(cmd): return subprocess.run(cmd, check=True, capture_output=True, text=True).stdout

def check_drops(cc, san):
    with tempfile.TemporaryDirectory() as td:
        exe = Path(td) / 'dt'
        run([cc, *san, '-std=gnu11', '-O1', '-Wall', '-I', str(SRC), str(VAL / 'v354_trace_drop_tests.c'), str(SRC / 'trace_nav.c'), '-lm', '-o', str(exe)])
        print(run([str(exe)]).strip())
        # the shipped Damavand Rush file: the jump is now a way down
        probe = Path(td) / 'p.c'
        probe.write_text(r'''
#include "trace_nav.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
int main(int c, char **v) { TraceNet t; memset(&t, 0, sizeof t); assert(tn_load(&t, v[1]));
  float valley[3] = {16.5f, 215.0f, 43.7f}, summit[3] = {12.7f, 626.5f, -198.0f}; int k[4];
  assert(tn_field(&t, 0, valley, 3.0f)); int down = tn_candidates(&t, 0, summit, 3.0f, 3.0f, k, 4);
  assert(tn_field(&t, 1, summit, 3.0f)); int up = tn_candidates(&t, 1, valley, 3.0f, 3.0f, k, 4);
  printf("%d %d %d\n", t.oneWayDrops, down > 0, up > 0); return 0; }
''')
        run([cc, '-O1', '-w', '-I', str(SRC), str(probe), str(SRC / 'trace_nav.c'), '-lm', '-o', str(Path(td) / 'p')])
        drops, down, up = map(int, run([str(Path(td) / 'p'), str(TRACES / 'MP_013_RushLarge0.map')]).split())
    assert drops >= 30 and down == 1 and up == 0, (drops, down, up)
    print('PASS: Damavand Peak - the recorded jump off the summit is a way down to the valley (%d one-way drops in the file), never back up' % drops)

def check_connectors():
    sys.path.insert(0, str(ROOT / 'tools')); import build_route_companions as b
    src = sorted((ROOT / 'tools/route_connectors').glob('*.map'))
    assert len(src) == 16, len(src)   # 12 Squad Rush + 4 Capture the Flag
    joined = 0
    for f in src:
        comp = TRACES / 'companions' / f.name
        if not comp.exists(): continue
        cp, _ = b.parse(str(comp)); cn, cveh = b.parse(str(f))
        have = {(round(x, 1), round(y, 1), round(z, 1)) for v in cp.values() for (_, x, y, z, _, _) in v}
        for k, pts in cn.items():
            if k in cveh: continue
            if all((round(x, 1), round(y, 1), round(z, 1)) in have for (_, x, y, z, _, _) in pts): joined += 1
    assert joined >= 20, joined
    tool = (ROOT / 'tools/build_route_companions.py').read_text()
    assert "CONNECT_H, CONNECT_V = 8.0, 3.0" in tool and "added['connectors'] += len(pts)" in tool
    print('PASS: %d of the reference\'s Squad Rush / Capture the Flag pieces are in the companions, joined at their ends (8 m)' % joined)

def check_sight():
    core = (SRC / 'core.c').read_text()
    assert 'int lookBackOnly = backAt && (H->frame + i * 2) % 15 != 0;' in core
    assert 'if (j >= 0 && j != i && !bestVeh && !player_vehicle(pl) && !g_seenBackAt[j]) { g_seenBack[j] = pl; g_seenBackAt[j] = H->frame ? H->frame : 1; }' in core
    assert '(g_seenBackAt[i] && H->frame != g_seenBackAt[i])) detect_tick(i);' in core and 'FORGET(g_seenBack);FORGET(g_seenBackAt);' in core
    print('PASS: bot-against-bot sight shared - the bot seen looks back next tick without a ray (combat_mobility_checks runs it)')

if __name__ == '__main__':
    ap = argparse.ArgumentParser(); ap.add_argument('--cc', default=os.environ.get('CC', 'gcc')); ap.add_argument('--sanitize', action='store_true'); a = ap.parse_args()
    san = ['-g', '-fsanitize=address,undefined', '-fno-sanitize-recover=all'] if a.sanitize else []
    check_drops(a.cc, san); check_connectors(); check_sight()
