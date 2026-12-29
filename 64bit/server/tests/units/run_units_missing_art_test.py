"""Runner of test_units_missing_art.exe (ticket 5080, fork #23; 2026-12-01). Own code, Python standard library.

    python -I perf/quietlock/quietlock.py run --who <t> --what "unit scene build" -- \
        python -I server/tests/units/build_units_tests.py --out DIR [--asan] [--c5render DIR]
    set C5R_GAME_DIR=<install copy>  &  set C5R_EXE=<install copy>/CivilizationV_DX11.exe
    python -I server/tests/units/run_units_missing_art_test.py --bin DIR/bin      (or DIR/bin-asan)

A unit type whose database has no art (NoArtRow, NoMembers) does not end the game at load (LOUD, listed, not drawn); a
row the database has that fails (ModelNotFound) is left out with one LOUD line since ticket 5859 (2026-12-20, D377), and
keeps D125's route only for at least 8 such rows that are more than half of the rows with art, or every row with art
(research/06-tooling-and-workflows/fork23-crash-at-game-start.md sections 8 and 9). Checks:
1. every case passes (exit 0, "N of N cases passed", N >= 9, no FAIL);
2. negative: an unknown case name exits 2 ("no case matches");
3. negative: without C5R_GAME_DIR / C5R_EXE the program exits 99 (never a skip).
Exit 0 every check passed, 1 a check failed, 2 usage (no binary, no install named).
"""
import argparse
import os
import re
import subprocess
import sys
from pathlib import Path

NOWIN = 0x08000000  # CREATE_NO_WINDOW


def run(exe, args, env):
    return subprocess.run([str(exe)] + args, capture_output=True, text=True, errors='replace', env=env, timeout=900,
                          creationflags=NOWIN)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--bin', type=Path, required=True, help="build_units_tests.py's bin (or bin-asan) folder")
    a = ap.parse_args()
    exe = a.bin / 'test_units_missing_art.exe'
    if not exe.exists():
        print(f'run_units_missing_art_test: {exe} missing (build_units_tests.py builds it)')
        return 2
    if not os.environ.get('C5R_GAME_DIR') or not os.environ.get('C5R_EXE'):
        print('run_units_missing_art_test: C5R_GAME_DIR and C5R_EXE must name an install copy and its CivilizationV_DX11.exe')
        return 2
    env = dict(os.environ)
    fails = 0

    def check(name, ok, out):
        nonlocal fails
        print(f'CHECK {name} {"PASS" if ok else "FAIL"}', flush=True)
        if not ok:
            fails += 1
            print(out[-6000:], flush=True)

    cp = run(exe, [], env)
    out = cp.stdout + cp.stderr
    m = re.search(r'^test_units_missing_art: (\d+) of (\d+) cases passed$', cp.stdout, re.M)
    ok = cp.returncode == 0 and m is not None and m.group(1) == m.group(2) and int(m.group(2)) >= 9 and 'FAIL' not in cp.stdout
    ok = ok and len(re.findall(r'^CASE \S+ PASS$', cp.stdout, re.M)) == int(m.group(2))
    check('every_case_passes', ok, out)
    if ok:
        print(m.group(0), flush=True)

    cp = run(exe, ['no_such_case'], env)
    check('unknown_case_exit_2', cp.returncode == 2 and 'no case matches' in cp.stdout, cp.stdout + cp.stderr)

    bare = {k: v for k, v in env.items() if k not in ('C5R_GAME_DIR', 'C5R_EXE')}
    cp = run(exe, ['missing_row_continues'], bare)
    check('no_install_exit_99', cp.returncode == 99 and 'C5R_GAME_DIR and C5R_EXE must name' in cp.stdout,
          cp.stdout + cp.stderr)

    print(f'run_units_missing_art_test: {"PASS" if not fails else "FAIL"} ({3 - fails} of 3 checks)', flush=True)
    return 0 if not fails else 1


if __name__ == '__main__':
    sys.exit(main())
