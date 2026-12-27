#!/usr/bin/env python3
"""AltBotMod V35.3 - Rush playability checks (offline, the shipped data, production trace_nav.c / zone_nav.c).

1. Every Rush and Squad Rush M-COM (all levels, all stages): its arming spot (recorded, or the M-COM itself where the bot
   sweeps its aim) and, from each team's base of that stage, a saved route to within 3 m of it - attackers to arm,
   defenders to defuse. Report: research/rush-mcom-audit.txt.
2. The bases with no saved route are known ones only: attackers' vehicle starts at sea / on carriers and airfields
   (MP_012, MP_017, MP_018, Death Valley, Alborz) that the navigation grid walks (live grids checked) or vehicles leave,
   A new gap fails the check. (V35.4: Damavand Peak Squad Rush stage 2 walks the recorded cliff jump down - one-way drops.)
3. A Rush bot with no route at all three times in 20 s goes over the side and swims (water on the way) or walks off the
   edge with its parachute (the M-COM 60+ m below, within 700 m): wired into the Rush planner (escape_consider_at).
4. Version.
"""
from pathlib import Path
import argparse, os, re, subprocess, tempfile
ROOT = Path(__file__).resolve().parents[1]; SRC = ROOT / 'files/BotMod/src'; TRACES = ROOT / 'files/server/BotMod_traces'
SC = ROOT / 'files/ServerControl'
KNOWN = {
    ('MP_012', 'RushLarge0', 1, 1),
    ('MP_012', 'RushLarge0', 2, 1),
    ('MP_017', 'RushLarge0', 1, 1),
    ('MP_017', 'RushLarge0', 2, 1),
    ('MP_018', 'RushLarge0', 1, 1),
    ('MP_018', 'RushLarge0', 2, 1),
    ('MP_018', 'RushLarge0', 3, 2),
    ('MP_018', 'RushLarge0', 4, 2),
    ('MP_018', 'RushLarge0', 5, 1),
    ('MP_018', 'RushLarge0', 6, 1),
    ('XP3_Alborz', 'RushLarge0', 1, 1),
    ('XP3_Alborz', 'RushLarge0', 2, 1),
    ('XP3_Alborz', 'RushLarge0', 3, 1),
    ('XP3_Alborz', 'RushLarge0', 4, 1),
    ('XP3_Alborz', 'RushLarge0', 5, 1),
    ('XP3_Alborz', 'RushLarge0', 6, 1),
    ('XP3_Valley', 'RushLarge0', 1, 1),
    ('XP3_Valley', 'RushLarge0', 2, 1),
    ('XP3_Valley', 'RushLarge0', 3, 2),
    ('XP3_Valley', 'RushLarge0', 4, 2),
}

def audit(cc):
    with tempfile.TemporaryDirectory() as td:
        exe = Path(td) / 'audit'
        subprocess.run([cc, '-O2', '-w', '-I', str(SRC), str(Path(__file__).parent / 'v353_rush_mcom_audit.c'), str(SRC / 'trace_nav.c'),
                        str(SRC / 'zone_nav.c'), '-lm', '-o', str(exe)], check=True)
        out = subprocess.run([str(exe), str(TRACES)], capture_output=True, text=True, check=True).stdout
    (ROOT / 'research').mkdir(exist_ok=True); (ROOT / 'research/rush-mcom-audit.txt').write_text(out)
    m = re.search(r'(\d+) M-COMs: (\d+) ok, (\d+) weak, (\d+) fail', out); total, ok = int(m[1]), int(m[2])
    assert total >= 240, total
    gaps = set()
    for line in out.splitlines():
        r = re.match(r'  (\S+) (\S+) M-COM (\d+) ', line)
        if not r: continue
        for team in re.findall(r'team(\d) NO route from base', line): gaps.add((r[1], r[2], int(r[3]), int(team)))
        assert 'team1 route' in line or 'team2 route' in line or 'NO waypoint within 15 m' in line, line   # one side at least walks the saved routes (or mesh only)
    assert gaps <= KNOWN, sorted(gaps - KNOWN)
    assert ok >= 222, ok   # (V35.4: + Damavand's jump and the Alborz Squad Rush connector)
    print('PASS: %d Rush / Squad Rush M-COMs - %d reached by saved routes to within 3 m from both teams\' bases; the other %d base(s) are the known vehicle starts / Damavand summit (no new gap)' % (total, ok, len(gaps)))

def check_escape():
    core = (SRC / 'core.c').read_text(); modes = (SRC / 'modes_native.inc').read_text()
    assert 'static int escape_consider_at(int i, char *soldier, const float *goal, const char *what, int drops)' in core
    assert 'int jump = drops && w < 0 && drop >= ESCAPE_DROP_MIN && across <= ESCAPE_DROP_REACH;' in core
    assert '#define ESCAPE_DROP_MIN   60.0f' in core and '#define ESCAPE_DROP_REACH 700.0f' in core
    assert 'escape_consider_at(i, soldier, flag_pos(f), what, 0);' in core   # Conquest: water only
    a = modes.index('if(escape_consider_at(i,soldier,goal,what,1))'); b = modes.index('}else if(g_lastPlanDeferred){')
    assert b < a < modes.index('static void mode_reassign_idle')
    print('PASS: a Rush bot with no route 3 times in 20 s swims (water on the way) or walks off the edge with its chute (the M-COM 60+ m below); Conquest keeps water only')

def check_version():
    assert '#define BM_ENHANCED_VERSION "AltBotMod V35.5 - Open Ground"' in (SRC / 'enhanced.h').read_text()
    assert 'New-BmBanner "AltBotMod V35.5"' in (SC / 'AltBotMod-ServerControl.ps1').read_text()
    assert 'build=V35.5 - Open Ground' in (SC / 'AltBotMod-Release.txt').read_text()
    print('PASS: version V35.5 (Release 1.3)')

if __name__ == '__main__':
    ap = argparse.ArgumentParser(); ap.add_argument('--cc', default=os.environ.get('CC', 'gcc')); ap.add_argument('--sanitize', action='store_true'); args = ap.parse_args()
    audit(args.cc); check_escape(); check_version()
