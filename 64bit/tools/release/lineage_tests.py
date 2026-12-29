"""A release line cut from an earlier cut takes main's corrected tests, and its installer suites run on the cut (5577).

    python -I tools/release/lineage_tests.py check  --cut DIR [--main REV]
    python -I tools/release/lineage_tests.py carry  --cut DIR [--main REV] [--commit]
    python -I tools/release/lineage_tests.py suites --cut DIR --vp-clone CLONE [--out DIR] [--skip-table]
                                                    [--no-quietlock] [--who NAME]

Run from a checkout of main (this file's repository); DIR is the cut's own checkout. Paths are given explicitly.

Why. The VP 5.4.8 hotfix line is cut from the last release's 5.4.8 cut, never from main: 0.1b8's cut was main
351f7757f plus the pin move; 0.1b8h1's c1cf3e6f5 and 0.1b8h2's 9253de7e4 each = the cut before + a pin move + code
parts (release-builds.md 8.7, 24, 25). So nothing on main after 351f7757f reaches the line unless a part carries it.
5384 (49700d6d0, before 351f7757f) added Release-5.5.1's rows to tools/installer/vp_own_fixes.py; main corrected the two
tests that count those rows under 5415 (8233ef9d8, after the cut). The line kept the old tests, which fail on its own
code: test_vp_own_fixes 2 != 1, test_vp_own_fixes_eui three releases where two are expected.

check   compares each file of CARRY in the cut with main's blob at REV (default HEAD): SAME / DIFFERENT / MISSING per
        file; exit 0 when every file is the same, 1 when one differs or is missing in the cut (carry it), 2 when a file
        is not on main at REV or DIR is not a git checkout.
carry   writes main's blob of every DIFFERENT or MISSING file into the cut's working tree and stages it (git add);
        with --commit commits them as one test-only part. Refuses (exit 2) when the cut's tree is not clean or a file
        is not on main. Only the files of CARRY are written; they are tests, so the installer the cut builds is
        unchanged. Exit 0 also when nothing was to carry.
suites  runs the installer suites on the cut (the set impl-5567's instsuites.sh ran on the 5.5.1 cut): the table check
        (vp_lua_fixes.py --fork CLONE --check, left out by --skip-table: the 5.4.8 line's table is not that clone's
        5.5.1 table), the own-fix tests under plain python (lupa is in the user site), the other installer tests under
        python -I. A test file the cut lacks is SKIPPED with a line (5.4.8's cut has no _highlight or _techpanel). Each
        suite runs from DIR through main's perf/quietlock/quietlock.py run (not with --no-quietlock: tests only), with
        C5_VP_CLONE=CLONE. Logs and suites.json in --out. Exit 0 when every suite that ran passed, 1 when one failed,
        2 on a usage error (no CLONE, no DIR).

Written 2026-12-13 for this repository (GPL-3.0-or-later).
"""
from __future__ import annotations

import argparse
import json
import os
import subprocess
import sys
import time
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]

# The test files a cut-on-cut line takes from main, and why. Only tests: carrying one never changes what is shipped.
CARRY = {
    'tools/installer/tests/test_vp_own_fixes.py':
        "5384's Release-5.5.1 copy of unitpanel-sort: the row count filters by release (5415, MC #39099)",
    'tools/installer/tests/test_vp_own_fixes_eui.py':
        "5384's Release-5.5.1 copy of eui-traits-query: three releases have a row (5415, MC #38941)",
}

# (name, test file or None, plain python) in instsuites.sh's order; plain = not -I (lupa in the user site)
OWN_FIX_TESTS = ('test_vp_own_fixes_highlight', 'test_vp_own_fixes_techpanel', 'test_vp_own_fixes',
                 'test_vp_own_fixes_actions', 'test_vp_own_fixes_eui', 'test_vp_own_fixes_seat',
                 'test_vp_own_fixes_courthouse')
OTHER_TESTS = ('test_vpfix_build', 'test_vp551', 'test_vp55', 'test_vpfix', 'test_vpfix_courthouse', 'test_vpui')
TESTS = '/'.join(('tools', 'installer', 'tests'))


def git(cwd: Path, *args, check=True, binary=False):
    r = subprocess.run(['git', '-C', str(cwd), *args], capture_output=True, text=not binary)
    if check and r.returncode != 0:
        raise RuntimeError(f'git {" ".join(args)} in {cwd}: exit {r.returncode}: '
                           f'{(r.stderr if not binary else r.stderr.decode("utf-8", "replace")).strip()[:300]}')
    return r


def main_blob(rev: str, path: str) -> bytes | None:
    r = git(REPO, 'show', f'{rev}:{path}', check=False, binary=True)
    return r.stdout if r.returncode == 0 else None


def is_checkout(d: Path) -> bool:
    return d.is_dir() and git(d, 'rev-parse', '--is-inside-work-tree', check=False).returncode == 0


def compare(cut: Path, rev: str):
    """[(path, state, main bytes)] with state SAME / DIFFERENT / MISSING / NOT-ON-MAIN."""
    out = []
    for p in CARRY:
        want = main_blob(rev, p)
        f = cut / p
        if want is None:
            out.append((p, 'NOT-ON-MAIN', None))
        elif not f.is_file():
            out.append((p, 'MISSING', want))
        else:
            # compare as git would store it: the cut's checkout may have CRLF line ends (core.autocrlf)
            have = f.read_bytes().replace(b'\r\n', b'\n')
            out.append((p, 'SAME' if have == want.replace(b'\r\n', b'\n') else 'DIFFERENT', want))
    return out


def cmd_check(a) -> int:
    cut = Path(a.cut)
    if not is_checkout(cut):
        print(f'ERROR: {cut} is not a git checkout'); return 2
    rev = git(REPO, 'rev-parse', '--short=9', a.main).stdout.strip()
    rows = compare(cut, rev)
    head = git(cut, 'rev-parse', '--short=9', 'HEAD').stdout.strip()
    print(f'cut {cut} at {head}; main {rev}')
    for p, st, _ in rows:
        print(f'{st:<11} {p}: {CARRY[p]}')
    if any(st == 'NOT-ON-MAIN' for _, st, _ in rows):
        return 2
    n = sum(st != 'SAME' for _, st, _ in rows)
    print(f'RESULT {"SAME" if n == 0 else f"CARRY {n}"}')
    return 0 if n == 0 else 1


def cmd_carry(a) -> int:
    cut = Path(a.cut)
    if not is_checkout(cut):
        print(f'ERROR: {cut} is not a git checkout'); return 2
    if git(cut, 'status', '--porcelain').stdout.strip():
        print(f'ERROR: {cut}: the tree is not clean; carry only onto a clean cut'); return 2
    rev = git(REPO, 'rev-parse', '--short=9', a.main).stdout.strip()
    rows = compare(cut, rev)
    bad = [p for p, st, _ in rows if st == 'NOT-ON-MAIN']
    if bad:
        print(f'ERROR: not on main {rev}: {", ".join(bad)}'); return 2
    todo = [(p, b) for p, st, b in rows if st != 'SAME']
    if not todo:
        print(f'RESULT NOTHING TO CARRY (main {rev})'); return 0
    for p, b in todo:
        f = cut / p
        f.parent.mkdir(parents=True, exist_ok=True)
        f.write_bytes(b)
        git(cut, 'add', '--', p)
        print(f'CARRIED {p} from main {rev}')
    if a.commit:
        msg = (f"Tests from main {rev} ({', '.join(Path(p).name for p, _ in todo)}): the line's own code with "
               "main's corrected tests (ticket 5577; tests only, the installer is unchanged)")
        git(cut, 'commit', '-q', '-m', msg, '-m', 'Co-Authored-By: Claude Opus 5.5 <noreply@anthropic.com>')
        print(f'COMMITTED {git(cut, "rev-parse", "--short=9", "HEAD").stdout.strip()}')
    else:
        print('STAGED (commit them as one test-only part)')
    print(f'RESULT CARRIED {len(todo)}')
    return 0


def suite_list(cut: Path, clone: str, skip_table: bool):
    """[(name, argv or None, why)]: argv None = SKIPPED with why."""
    out = []
    if skip_table:
        out.append(('table_check', None, '--skip-table'))
    else:
        out.append(('table_check', [sys.executable, '-I', 'tools/installer/vp_lua_fixes.py', '--fork', clone,
                                    '--check'], ''))
    for t, plain in [(t, True) for t in OWN_FIX_TESTS] + [(t, False) for t in OTHER_TESTS]:
        rel = f'{TESTS}/{t}.py'
        if not (cut / rel).is_file():
            out.append((t, None, f'no {rel} in this checkout'))
        else:
            # plain: sys.executable without -I has the user site (lupa); this tool itself runs under -I
            out.append((t, [sys.executable] + ([] if plain else ['-I']) + ['-X', 'utf8', rel, '-v'], ''))
    return out


def cmd_suites(a) -> int:
    cut = Path(a.cut)
    if not is_checkout(cut):
        print(f'ERROR: {cut} is not a git checkout'); return 2
    if not a.vp_clone or not Path(a.vp_clone).is_dir():
        print(f'ERROR: --vp-clone {a.vp_clone!r} is not a folder (a Vox Populi clone with the Release tags)'); return 2
    out = Path(a.out) if a.out else cut.parent / f'instsuites-{cut.name}'
    out.mkdir(parents=True, exist_ok=True)
    env = dict(os.environ, C5_VP_CLONE=str(a.vp_clone), PYTEST_DISABLE_PLUGIN_AUTOLOAD='1')
    env.setdefault('C5_JOB_OWNER', a.who)
    head = git(cut, 'rev-parse', '--short=9', 'HEAD').stdout.strip()
    print(f'installer suites on {cut} at {head}; C5_VP_CLONE {a.vp_clone}; logs {out}')
    results, rc_all = [], 0
    for name, argv, why in suite_list(cut, str(a.vp_clone), a.skip_table):
        if argv is None:
            print(f'SUITE {name} SKIPPED ({why})')
            results.append(dict(name=name, status='skipped', why=why)); continue
        if not a.no_quietlock:
            argv = [sys.executable, '-I', str(REPO / 'perf' / 'quietlock' / 'quietlock.py'), 'run', '--who', a.who,
                    '--what', f'{a.who} installer suite {name} on {head}', '--'] + argv
        s = time.time()
        log = out / f'{name}.log'
        with open(log, 'wb') as fh:
            rc = subprocess.run(argv, cwd=str(cut), env=env, stdout=fh, stderr=subprocess.STDOUT).returncode
        text = log.read_text(encoding='utf-8', errors='replace')
        keys = ('Ran ', 'OK', 'FAILED') + (('vp_lua_fixes',) if name == 'table_check' else ())
        summ = ' '.join(ln.strip() for ln in text.splitlines() if ln.startswith(keys))
        print(f'SUITE {name} rc {rc} ({time.time() - s:.0f} s): {summ}')
        results.append(dict(name=name, status='passed' if rc == 0 else 'failed', rc=rc, log=str(log), summary=summ))
        if rc != 0:
            rc_all = 1
    (out / 'suites.json').write_text(json.dumps(dict(cut=str(cut), head=head, suites=results), indent=1),
                                     encoding='utf-8')
    print(f'INSTSUITES {"PASS" if rc_all == 0 else "FAIL"} on {head}')
    return rc_all


def main(argv=None) -> int:
    ap = argparse.ArgumentParser(description=__doc__.split('\n\n')[0])
    sub = ap.add_subparsers(dest='cmd', required=True)
    for n in ('check', 'carry', 'suites'):
        p = sub.add_parser(n)
        p.add_argument('--cut', required=True, help="the cut's own checkout")
        if n != 'suites':
            p.add_argument('--main', default='HEAD', help="main's commit in this repository (default HEAD)")
        if n == 'carry':
            p.add_argument('--commit', action='store_true', help='commit the carried tests as one part')
        if n == 'suites':
            p.add_argument('--vp-clone', required=True, help='a Vox Populi clone with the Release tags (C5_VP_CLONE)')
            p.add_argument('--out', help='logs and suites.json (default: instsuites-<cut folder> beside the cut)')
            p.add_argument('--skip-table', action='store_true', help="leave out vp_lua_fixes.py --check")
            p.add_argument('--no-quietlock', action='store_true', help='run the suites directly (tests of this tool)')
            p.add_argument('--who', default=os.environ.get('C5_QUIETLOCK_WHO') or 'lineage-tests')
    a = ap.parse_args(argv)
    try:
        return {'check': cmd_check, 'carry': cmd_carry, 'suites': cmd_suites}[a.cmd](a)
    except RuntimeError as e:
        print(f'ERROR: {e}')
        return 2


if __name__ == '__main__':
    sys.exit(main())
