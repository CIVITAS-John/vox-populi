"""Ticket 5601 (W358, follow-up C1 of 5518): route S's rider marks in a mounted fight whose attacker has no planned death
and whose defender is not killed (CombatParams::rider_marks_all_without_attacker_deaths, unit-combat-server.md 18.124),
on the install's art (trigger_scene.exe, built by build_trigger_scene.py). Before 5601 no trigger_scene runner held such
a fight (render/evidence/0042/5518/followup-coverage.txt), so the switch showed in no runner.

    python -I server/tests/effects/run_rider_marks_scenes.py --exe TRIGGER_SCENE.EXE --game INSTALL --db DB --work DIR
        [--exe-base BASE_TRIGGER_SCENE.EXE] [--seeds 1,2,3] [--cases rm_kn_sc,...] [--modes tool,product]
        [--expect-fail] [--csv OUT.csv]

Cases (the attacker next to the defender on trigger_scene's flat field, 5130's live facings: attacker turn 1, defender
turn 4, --type2-phase2; formation seed 0):
  rm_kn_sc   a Knight (0 -> 5: no planned death) on a full-strength Scout (0 -> 80: every figure but one a planned
             death): W348's kn-sc0-3 shape (18.124 (3): main 4 marks and 1 phase-4 death, stock 5 / 0). The new path.
  rm_kn_sp   a Knight (0 -> 5) on a full-strength Spearman (0 -> 50: about half its figures). The new path.
  rm_ctl     5130's wh_knight (Knight 0 -> 20: one attacker planned death; Spearman 0 -> 36): the switch is not read.
  rm_kill    a Knight (0 -> 5) kills a Warrior at 50 damage (50 -> 100: figures 0-5 of its 12 stand): 5518's switch
             is not read (a kill); 5600's (CombatParams::rider_marks_all_in_kill_without_attacker_deaths,
             unit-combat-server.md 18.126) is: the riders' corridors hold 4 of the 6, so the rule marks those 4 and
             leaves 2 spares, each struck in phase 4 by its own rider (W358e, 2026-12-16, seeds 1-3, tool and product:
             4 marks, phase-4 deaths figure 3 at 3.233 s and figure 2 at 3.333 s, End 4.333 s), where main's
             any-distance fill marks 5 and leaves figure 2 (End 4.333 s). The kill case. (Before W358e it was the Knight
             on a full-strength Scout, where the rule changes nothing in this geometry: GAP 2, gap2.txt.)
Each case runs per seed in two modes: `tool` (trigger_scene's library defaults with --type2-phase2) and `product`
(--product: the server's switch set, 5185). Per run, from the core's steps.csv and moves.csv (--dump-core): the attacker's
and the defender's deaths (figures with a `dying` step), the riders' first ride end (the latest over the riders of each
one's first 1120 leg and the legs that follow within one 1/30 s step: test_combat's firstRideEnd), the marks (defender
figures with a `defend` step of code 1280 up to the ride end plus one step), the phase-4 deaths (defender `dying` steps
after it), the last removal, the fight's end (`elapsed=`) and the end minus the last removal.
EXE passes a run when trigger_scene exits OK and:
  path cases (rm_kn_sc, rm_kn_sp): riders rode, the attacker lost no figure, the defender kept at least one, and every
  planned death was marked with no phase-4 death (marks == defender deaths, phase-4 deaths 0; 18.124 (2): the riders
  mark every open planned death; these shapes' corridors hold them all) and the end is under 12 s;
  controls (rm_ctl): trigger_scene OK (with --exe-base: equal to the base, below);
  the kill case (rm_kill, 5600): riders rode, the attacker lost no figure, every defender figure died, the marks were
  ride deaths, and every death but two was marked: two phase-4 deaths (the two spares outside every corridor, main
  leaves one) with marks + phase-4 deaths = the defender's deaths, and the end is under 12 s.
--expect-fail: the path cases' and the kill case's expectations are applied to EXE and the arm passes when EVERY such
run breaks them (a trigger_scene built before 5518 or 5600, or with the switch's default false: one planned death left
for phase 4); the controls keep theirs.
--exe-base BASE (a trigger_scene built before 5518 or 5600, or with the switch's default false): BASE runs too
(WORK/base/...); a control passes only when its four files (steps.csv, moves.csv, hits.csv, triggers.log) are
byte-equal to BASE's, a path case only when they differ, the kill case only when they differ and its end is not later
than BASE's (D211).
Prints one row per run and `RESULT PASS|FAIL n/m`; exit 0 on PASS, 1 on FAIL, 2 on usage. Names from the install go only
into WORK (triggers.log), never into git; the CSV holds numbers and case names only. Python standard library. Own code
(GPL-3.0-or-later).
"""
import argparse
import csv
import pathlib
import re
import subprocess
import sys

STEP = 1.0 / 30.0
LIMIT = 12.0
# label: (kind, attacker, defender); kind 'path' takes 5518's path, 'kill' 5600's, 'control' neither
CASES = {
    'rm_kn_sc': ('path', '0:6001:UNIT_KNIGHT:10:10:0:5:100', '63:6002:UNIT_SCOUT:11:10:0:80:100'),
    'rm_kn_sp': ('path', '0:6003:UNIT_KNIGHT:10:10:0:5:100', '63:6004:UNIT_SPEARMAN:11:10:0:50:100'),
    'rm_ctl': ('control', '0:6005:UNIT_KNIGHT:10:10:0:20:100', '63:6006:UNIT_SPEARMAN:11:10:0:36:100'),
    'rm_kill': ('kill', '0:6007:UNIT_KNIGHT:10:10:0:5:100', '63:6008:UNIT_WARRIOR:11:10:50:100:100'),   # 5600
}
MODES = {'tool': ['--type2-phase2'], 'product': ['--product']}
FILES = ('steps.csv', 'moves.csv', 'hits.csv', 'triggers.log')


def rows(p):
    try:
        with open(p, newline='', encoding='utf-8') as f:
            return list(csv.DictReader(f))
    except (OSError, ValueError):
        return []


def ride_end(moves):
    """the latest over the riders of each one's first 1120 leg and the legs within one step after it (firstRideEnd)"""
    per = {}
    for m in moves:
        if m['player'] == '0' and m['code'] == '1120' and m.get('turn', '0') in ('0', ''):
            per.setdefault(m['figure'], []).append((float(m['t0']), float(m['t1'])))
    end = -1.0
    for legs in per.values():
        legs.sort()
        t = legs[0][1]
        for t0, t1 in legs[1:]:
            if t0 > t + STEP + 1e-6:
                break
            t = max(t, t1)
        end = max(end, t)
    return end, len(per)


def run_one(a, exe, out, att, dfn, seed, mode):
    out = pathlib.Path(out)
    out.mkdir(parents=True, exist_ok=True)
    cmd = [exe, '--game', a.game, '--db', a.db, '--out', str(out), '--attacker', att, '--defender', dfn,
           '--seed', seed, '--dump-core', '--attacker-turn', '1', '--defender-turn', '4'] + MODES[mode]
    p = subprocess.run(cmd, capture_output=True, text=True, errors='replace')
    text = (p.stdout + p.stderr).strip()
    (out / 'stdout.txt').write_text(text + '\n', encoding='utf-8')
    d = {'ok': p.returncode == 0 and any(l.startswith('trigger_scene: OK') for l in text.splitlines()),
         'text': text, 'out': out}
    m = re.search(r'^trigger_scene: \S+ end=(\S+) elapsed=([0-9.]+)', text, re.M)
    d['end_reason'] = m.group(1) if m else '?'
    d['end'] = float(m.group(2)) if m else -1.0
    steps, moves = rows(out / 'steps.csv'), rows(out / 'moves.csv')
    ride, riders = ride_end(moves)
    figs = {'0': set(), '63': set()}
    dead = {'0': set(), '63': set()}
    marks, p4 = set(), set()
    last_removal = -1.0
    for s in steps:
        pl, st, t = s['player'], s['state'].lower(), float(s['time'])
        if pl in figs:
            figs[pl].add(s['figure'])
        if st == 'dying' and pl in dead:
            dead[pl].add(s['figure'])
            if pl == '63' and ride >= 0 and t > ride + STEP + 1e-9:
                p4.add(s['figure'])
        if pl == '63' and st == 'defend' and s['code'] == '1280' and ride >= 0 and t <= ride + STEP + 1e-9:
            marks.add(s['figure'])
        if st == 'removed':
            last_removal = max(last_removal, t)
    d.update({'riders': riders, 'ride': ride, 'att_figs': len(figs['0']), 'att_dead': len(dead['0']),
              'def_figs': len(figs['63']), 'def_dead': len(dead['63']), 'marks': len(marks & dead['63']),
              'marks_all': len(marks), 'p4': len(p4), 'last_removal': last_removal,
              'tail': round(d['end'] - last_removal, 3) if last_removal >= 0 and d['end'] >= 0 else -1.0})
    return d


def meets_path(r):
    """18.124 (2): every planned death marked, none left for phase 4, the fight ends before the limit"""
    return (r['ok'] and r['riders'] > 0 and r['att_dead'] == 0 and 0 < r['def_dead'] < r['def_figs'] and
            r['marks'] == r['def_dead'] and r['marks_all'] == r['def_dead'] and r['p4'] == 0 and
            0 <= r['end'] < LIMIT - 1e-6)


def meets_kill(r):
    """5600 (rm_kill, W358e): a kill whose marks are ride deaths and whose two spares die in phase 4 (main: one), every
    death either, before the limit"""
    return (r['ok'] and r['riders'] > 0 and r['att_dead'] == 0 and 0 < r['def_dead'] == r['def_figs'] and
            r['marks'] == r['marks_all'] and r['p4'] == 2 and r['marks'] + r['p4'] == r['def_dead'] and
            0 <= r['end'] < LIMIT - 1e-6)


def same_files(x, y):
    for f in FILES:
        px, py = pathlib.Path(x) / f, pathlib.Path(y) / f
        if not px.exists() or not py.exists() or px.read_bytes() != py.read_bytes():
            return False
    return True


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--exe', required=True)
    ap.add_argument('--exe-base', default=None)
    ap.add_argument('--game', required=True)
    ap.add_argument('--db', required=True)
    ap.add_argument('--work', required=True)
    ap.add_argument('--seeds', default='1,2,3')
    ap.add_argument('--cases', default=','.join(CASES))
    ap.add_argument('--modes', default=','.join(MODES))
    ap.add_argument('--expect-fail', action='store_true')
    ap.add_argument('--csv', default=None)
    a = ap.parse_args()
    for e in [a.exe] + ([a.exe_base] if a.exe_base else []):
        if not pathlib.Path(e).is_file():
            print('missing ' + e)
            return 2
    labels = [c for c in a.cases.split(',') if c]
    modes = [m for m in a.modes.split(',') if m]
    bad = [c for c in labels if c not in CASES] + [m for m in modes if m not in MODES]
    if bad:
        print('%s: not a case (%s) or mode (%s)' % (','.join(bad), ','.join(CASES), ','.join(MODES)))
        return 2
    work = pathlib.Path(a.work)
    out_rows, passed, total = [], 0, 0
    for label in labels:
        kind, att, dfn = CASES[label]
        for mode in modes:
            for seed in [s for s in a.seeds.split(',') if s]:
                name = '%s-%s-s%s' % (label, mode, seed)
                r = run_one(a, a.exe, work / name, att, dfn, seed, mode)
                b = run_one(a, a.exe_base, work / 'base' / name, att, dfn, seed, mode) if a.exe_base else None
                checks = []
                if kind == 'path':
                    checks.append(('breaks' if a.expect_fail else 'marks', r['ok'] and meets_path(r) != a.expect_fail))
                elif kind == 'kill':   # 5600
                    checks.append(('breaks' if a.expect_fail else 'marks', r['ok'] and meets_kill(r) != a.expect_fail))
                else:
                    checks.append(('ok', r['ok']))
                if b is not None:
                    eq = b['ok'] and r['ok'] and same_files(r['out'], b['out'])
                    checks.append(('differs', not eq) if kind in ('path', 'kill') else ('same', eq))
                    if kind == 'kill':   # 5600, D211: no later end than the base
                        checks.append(('not_later', b['ok'] and r['ok'] and r['end'] <= b['end'] + 1e-9))
                ok = all(c[1] for c in checks)
                total += 1
                passed += ok
                row = {'case': name, 'kind': kind, 'result': 'pass' if ok else 'FAIL',
                       'checks': ' '.join('%s=%s' % (k, 'ok' if v else 'NO') for k, v in checks)}
                for k in ('riders', 'att_figs', 'att_dead', 'def_figs', 'def_dead', 'marks', 'marks_all', 'p4', 'ride',
                          'last_removal', 'end', 'tail', 'end_reason'):
                    row[k] = r[k]
                    if b is not None:
                        row['base_' + k] = b[k]
                out_rows.append(row)
                print('%-22s %-4s att %d/%d dead, def %d/%d dead, marks %d (all %d), p4 %d, ride %.3f, lastRemoval %.3f, '
                      'end %.3f (%s), end-lastRemoval %.3f%s  %s' % (
                          name, row['result'], r['att_dead'], r['att_figs'], r['def_dead'], r['def_figs'], r['marks'],
                          r['marks_all'], r['p4'], r['ride'], r['last_removal'], r['end'], r['end_reason'], r['tail'],
                          (' | base: marks %d (all %d), p4 %d, end %.3f' % (b['marks'], b['marks_all'], b['p4'], b['end'])
                           if b else ''), row['checks']), flush=True)
                for d in (r, b):
                    if d is not None and not d['ok']:
                        print('      ' + d['text'].replace('\n', '\n      ')[-1500:])
    if a.csv:
        with open(a.csv, 'w', newline='', encoding='utf-8') as f:
            w = csv.DictWriter(f, fieldnames=sorted(set(k for r in out_rows for k in r)), extrasaction='ignore')
            w.writeheader()
            w.writerows(out_rows)
    print('RESULT %s %d/%d' % ('PASS' if passed == total else 'FAIL', passed, total))
    return 0 if passed == total else 1


if __name__ == '__main__':
    sys.exit(main())
