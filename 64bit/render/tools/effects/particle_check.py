"""particle_check.py - ticket 4789 (E4, epic 0042; W269, 2026-12-06; own code, GPL-3.0-or-later): the statistical check
of the Fork particle simulation (render/src/effects/particles.cpp) against 4788's recorded quads and beside 5265's fit
(research/05-graphics-composition/effects-server.md 5.11 and 5.12).

An OFFLINE check only (MC #33852, lead-0042 #33866): it reads 5265's fit table and 4788's .ptz records from their paths
outside git, and the install's .psb and effect files at run time; it writes only into --out, which must be outside the
repository. Nothing of it is committed: per-class aggregates go into effects-server.md 5.12 in our words.

For each fitted row of the table with one emitter (assign texture, shader or only_emitter; lasting runs), the emitter's
block is found by its digest in the order's .psb files, simulated by c5r_effects_particles at each run's own frame times
(4 seeds, placed by the order's VisEffect and the record's scale), and 5265's five-term population distance
(fit_core.pop_distance: count, mean position, spread, mean size, mean alpha) is taken against each run of the start,
as 5265 measured its fitted model (5.11.3). err = the mean over the runs; ratio = err / max(stock's spread, 0.03).

    python -I -X utf8 render/tools/effects/particle_check.py --tool <render build>/tools/effects/c5r_effects_particles.exe
        --out C:/c5-64bit-work/4789/check/<run> [--table C:/c5-64bit-work/5265/table/fit_table.jsonl]
        [--sweep DIR ...] [--census C:/c5-64bit-work/4788/census] [--orders 1-50] [--jobs 8]
        [--gravity X,Y,Z] [--burst count|cap] [--motion-delay N] [--curve-lag 0|1] [--burst-update 0|1]
        [--game INSTALL]

Exit codes: 0 done (the summary printed and written); 2 usage (--out inside the repository); 3 an input absent: the
table ("SKIP = FAIL: fit table absent"), the records, the census, the tool or the install (each named; a skipped check
is a failed check); 4 no row could be checked; 1 an unexpected error.
"""
import argparse
import collections
import csv
import json
import math
import os
import subprocess
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

sys.dont_write_bytecode = True
HERE = Path(__file__).resolve().parent
REPO = HERE.parents[2]
DEF_TABLE = 'C:/c5-64bit-work/5265/table/fit_table.jsonl'
DEF_CENSUS = 'C:/c5-64bit-work/4788/census'
DEF_SWEEP_GLOB = 'C:/c5-64bit-work/4788/sweep'
ASSIGN_OK = ('texture', 'shader', 'only_emitter')


def fail(code, msg):
    print('particle_check: ' + msg, file=sys.stderr)
    return code


def parse_orders(s):
    out = set()
    for part in (s or '').split(','):
        if '-' in part:
            a, b = part.split('-')
            out.update(range(int(a), int(b) + 1))
        elif part:
            out.add(int(part))
    return out


def quart(xs):
    xs = sorted(x for x in xs if x is not None and math.isfinite(x))
    if not xs:
        return None
    q = lambda f: xs[min(len(xs) - 1, int(round(f * (len(xs) - 1))))]  # noqa: E731
    return [round(q(0.25), 3), round(q(0.5), 3), round(q(0.75), 3)]


def load_inputs(a):
    """The imports that need the 4788 and 5265 evidence folders (records reader, distance, census)."""
    sys.path.insert(0, str(REPO / 'render' / 'evidence' / '0042' / '5265'))
    sys.path.insert(0, str(REPO / 'render' / 'evidence' / '0042' / '4788'))
    import census  # noqa: E402
    import fit_core  # noqa: E402
    import fit_records  # noqa: E402
    import make_table  # noqa: E402
    return census, fit_core, fit_records, make_table


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.split('\n\n')[0])
    ap.add_argument('--tool', required=True)
    ap.add_argument('--out', required=True)
    ap.add_argument('--table', default=DEF_TABLE)
    ap.add_argument('--sweep', nargs='*')
    ap.add_argument('--census', default=DEF_CENSUS)
    ap.add_argument('--game')
    ap.add_argument('--orders')
    ap.add_argument('--jobs', type=int, default=8)
    ap.add_argument('--seeds', type=int, default=4)
    ap.add_argument('--gravity')
    ap.add_argument('--burst', default='count', choices=('count', 'cap'))
    ap.add_argument('--motion-delay', type=int, default=0)
    # 5422 (effects-server.md 5.30): the tool's --curve-lag and --burst-update (SimOptions::curveBeforeStep,
    # burstBirthUpdate; default 0, the options' defaults)
    ap.add_argument('--curve-lag', type=int, default=0, choices=(0, 1))
    ap.add_argument('--burst-update', type=int, default=0, choices=(0, 1))
    a = ap.parse_args(argv)

    out = Path(a.out).resolve()
    try:
        out.relative_to(REPO.resolve())
        return fail(2, 'usage: --out must be outside the repository (the check\'s outputs are not committed)')
    except ValueError:
        pass
    if not Path(a.table).is_file():
        return fail(3, 'SKIP = FAIL: fit table absent: %s' % a.table)
    if not Path(a.tool).is_file():
        return fail(3, 'SKIP = FAIL: tool absent: %s' % a.tool)
    if not (Path(a.census) / 'cover_set.tsv').is_file():
        return fail(3, 'SKIP = FAIL: census absent: %s' % a.census)
    sweep = a.sweep or sorted(str(p) for p in Path(DEF_SWEEP_GLOB).glob('*/out/sweep'))
    if not sweep or not all(Path(d).is_dir() for d in sweep):
        return fail(3, 'SKIP = FAIL: records absent: %s' % (sweep or DEF_SWEEP_GLOB))
    census, FC, FR, MT = load_inputs(a)
    game = a.game or census.settings.get('render_game_dir') or ''
    if not game or not Path(game).is_dir():
        return fail(3, 'SKIP = FAIL: install absent (render_game_dir)')
    out.mkdir(parents=True, exist_ok=True)

    rows = [json.loads(l) for l in open(a.table, encoding='utf-8')]
    orders = parse_orders(a.orders)
    sel = [r for r in rows if r['status'] == 'fitted' and r['assign'] in ASSIGN_OK and len(r['emitter']) == 1
           and r['kind'] == 'lasting' and (not orders or r['order'] in orders)]
    # the emitters by digest: the order's .psb files (cover set) and the order's VisEffect
    with open(Path(a.census) / 'cover_set.tsv', encoding='utf-8', newline='') as f:
        cover = {int(r['order']): r for r in csv.DictReader(f, delimiter='\t')}
    prov = census.Provider(Path(game))
    where = {}
    for o in sorted(set(r['order'] for r in sel)):
        for p in [x.split(':')[0] for x in cover[o]['psb_files'].split(',') if x]:
            _orig, blob = prov.read(p)
            if blob is None:
                continue
            dec = census.decode_psb(blob).get('emitters') or []
            for i, raw in MT.blocks(blob):
                refs = [census.basename_lower(x) for x in (dec[i]['refs'] if i < len(dec) else [])]
                shader = next((x for x in refs if x.endswith('.txt')), None)
                where.setdefault(MT.h16(raw), (p, i, shader))
    by_order = FR.files_by_order(sweep)
    tmp = Path(tempfile.mkdtemp(prefix='pc-', dir=str(out)))

    def groups_of(cache, path):
        if path not in cache:
            cache[path] = FR.read_groups(path)
        return cache[path]

    def simulate(row, run_path, frames, t_stop, idx):
        p, i, _sh = where[row['emitter'][0]]
        tf = tmp / ('t%d_%s.txt' % (idx, os.path.basename(run_path)))
        tf.write_text('\n'.join('%.6f' % t for t, _P in frames) + '\n', encoding='ascii')
        of = tmp / ('s%d_%s.csv' % (idx, os.path.basename(run_path)))
        stop = (t_stop + row['t_on']) if math.isfinite(t_stop) else 1e9
        cmd = [a.tool, '--game', game, '--psb', p, '--emitter', str(i), '--times', str(tf), '--out', str(of),
               '--effect', cover[row['order']]['viseffect'], '--rec-scale', str(row.get('scale') or 1.0),
               '--start', '%.4f' % row['t_on'], '--stop', '%.4f' % stop, '--seeds', str(a.seeds),
               '--burst', a.burst, '--motion-delay', str(a.motion_delay), '--curve-lag', str(a.curve_lag),
               '--burst-update', str(a.burst_update)]
        if row.get('prewarm'):
            mean_life = (row.get('life') or {}).get('mean') or 0
            cmd += ['--preroll', '%.4f' % max(0.0, mean_life)]
        if a.gravity:
            cmd += ['--gravity', a.gravity]
        cp = subprocess.run(cmd, capture_output=True, text=True, timeout=600)
        if cp.returncode != 0:
            raise RuntimeError('tool exit %d: %s' % (cp.returncode, (cp.stderr or cp.stdout).strip()[:300]))
        import numpy as np
        per = collections.defaultdict(list)
        with open(of, encoding='ascii') as f:
            for rec in csv.DictReader(f):
                vals = [float(rec['t']), float(rec['count'])] + [
                    float(rec[k]) if rec[k] != '' else float('nan')
                    for k in ('mx', 'my', 'mz', 'spread', 'size', 'alpha')]
                per[int(rec['seed'])].append(vals)
        sims = [np.array(v, dtype=float) for _s, v in sorted(per.items())]
        mean = np.nanmean(np.stack(sims), axis=0) if len(sims) > 1 else sims[0]
        mean[:, 1] = np.mean([s[:, 1] for s in sims], axis=0)
        return mean, cp.stdout.splitlines()[0] if cp.stdout else ''

    def check(idx_row, cache):
        idx, row = idx_row
        res = {'order': row['order'], 'file': row['file'], 'group': row['group'], 'emitter': row['emitter'][0],
               'fit_err': (row.get('eval') or {}).get('err'), 'spread': (row.get('eval') or {}).get('spread'),
               'fit_ratio': (row.get('eval') or {}).get('ratio'), 'burst': row.get('burst'),
               'prewarm': row.get('prewarm'), 'kill_t': row.get('kill_t'), 'max_count': row.get('max_count')}
        if row['emitter'][0] not in where:
            res['skip'] = 'emitter digest not found in the order\'s .psb files'
            return res
        p, i, sh = where[row['emitter'][0]]
        res['fakevolume'] = sh == 'fakevolume.txt'
        paths = [x for x in by_order.get(row['order'], [])
                 if FR.NAME_RE.match(os.path.basename(x)).group(3) == (row.get('suffix') or None)]
        own = [x for x in paths if os.path.basename(x) == row['file']]
        if not own:
            res['skip'] = 'record file not found'
            return res
        hdr, groups, t_stop = groups_of(cache, own[0])
        want = row['group']
        keys = [k for k in groups if '|'.join(k.split('#')[0].split('|')[2:]) + (
            '#' + k.split('#')[1] if '#' in k else '') == want]
        if len(keys) > 1 and row.get('t0'):
            # the row's group omits the texture keys; groups of one material, pass and blend differ in their texture
            # (the row's t0: size, format, mips), so that tells them apart (W272, 2026-12-06)
            keys = [k for k in keys if list(groups[k].get('t0') or []) == list(row['t0'])]
        if len(keys) != 1:
            res['skip'] = 'group key %s' % ('not found' if not keys else 'ambiguous')
            return res
        key = keys[0]
        errs, lines, sim_max = [], [], 0
        for rp in paths:
            h2, g2, ts2 = groups_of(cache, rp)
            if key not in g2:
                continue
            frames = g2[key]['frames']
            mean, line = simulate(row, rp, frames, ts2, idx)
            lines.append(line)
            sim_max = max(sim_max, float(np.nanmax(mean[:, 1])) if len(mean) else 0)
            errs.append(FC.pop_distance(mean, FC.population(frames), with_terms=True))
        if not errs:
            res['skip'] = 'no run with the group'
            return res
        res['err'] = float(np.nanmean([e for e, _t in errs]))
        res['err_terms'] = dict(zip(FC.TERMS, np.nanmean(np.array([t for _e, t in errs]), axis=0).round(4).tolist()))
        res['runs'] = len(errs)
        res['ratio'] = res['err'] / max(res['spread'] or 0.0, FC.SPREAD_FLOOR)
        res['sim_max_count'] = round(sim_max, 2)
        res['tool'] = lines[0] if lines else ''
        return res

    import numpy as np  # noqa: E402  (after the evidence imports, as they use it)
    results = []
    per_order = collections.defaultdict(list)
    for ir in enumerate(sel):
        per_order[ir[1]['order']].append(ir)

    def one_order(items):   # the records of one order are read once and dropped after it
        cache = {}
        return [_guard(check, ir, cache) for ir in items]

    with ThreadPoolExecutor(max_workers=max(1, a.jobs)) as ex:
        for part in ex.map(one_order, [per_order[o] for o in sorted(per_order)]):
            results.extend(part)
    with open(out / 'sim_check.jsonl', 'w', encoding='utf-8', newline='\n') as fh:
        for r in results:
            fh.write(json.dumps(r, sort_keys=True) + '\n')
    done = [r for r in results if 'ratio' in r]
    if not done:
        return fail(4, 'no row could be checked (%d rows, %d skipped)' % (len(results), len(results)))

    def cls(r):
        kind = 'persistent' if r.get('kill_t') is not None else 'prewarm' if r.get('prewarm') else \
            'burst' if (r.get('burst') or 0) > 0 else 'steady'
        return ('fakevolume' if r.get('fakevolume') else 'other') + '/' + kind

    summary = {'rows_selected': len(sel), 'rows_checked': len(done),
               'skipped': dict(collections.Counter(r.get('skip') for r in results if 'skip' in r)),
               'errors': sum(1 for r in results if 'error' in r),
               'options': {'gravity': a.gravity, 'burst': a.burst, 'motion_delay': a.motion_delay, 'seeds': a.seeds,
                           'curve_lag': a.curve_lag, 'burst_update': a.burst_update},
               'all': {'n': len(done), 'ratio_q': quart([r['ratio'] for r in done]),
                       'fit_ratio_q': quart([r['fit_ratio'] for r in done]),
                       'within_2': sum(1 for r in done if r['ratio'] <= 2.0),
                       'terms_median': {t: quart([r['err_terms'][t] for r in done])[1] for t in FC.TERMS}},
               'by_class': {}}
    for c in sorted(set(cls(r) for r in done)):
        g = [r for r in done if cls(r) == c]
        summary['by_class'][c] = {'n': len(g), 'ratio_q': quart([r['ratio'] for r in g]),
                                  'fit_ratio_q': quart([r['fit_ratio'] for r in g]),
                                  'within_2': sum(1 for r in g if r['ratio'] <= 2.0)}
    with open(out / 'summary.json', 'w', encoding='utf-8', newline='\n') as fh:
        json.dump(summary, fh, indent=1, sort_keys=True)
    print(json.dumps(summary, indent=1, sort_keys=True))
    return 0


def _guard(fn, arg, cache):
    try:
        return fn(arg, cache)
    except Exception as e:  # noqa: BLE001  (one row's failure is recorded, the others go on)
        return {'order': arg[1].get('order'), 'file': arg[1].get('file'), 'group': arg[1].get('group'),
                'error': '%s: %s' % (type(e).__name__, e)}


if __name__ == '__main__':
    sys.exit(main())
