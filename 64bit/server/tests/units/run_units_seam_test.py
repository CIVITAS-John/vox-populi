"""Tests of a route S fight across the seam of a wrapping map (server/src/units/srv_fight_seam.h; epic 0042, ticket 5978,
2026-12-23). Standalone build: the test, the fight's core and the placement of the unit library, no install, no device.
Pattern of run_units_fights_test.py.

    set C5_JOB_OWNER=5978
    python -I perf/quietlock/quietlock.py run --who impl-5978 --what "5978 seam tests" -- \
        python -I server/tests/units/run_units_seam_test.py --out DIR [--asan] [--jobs N]

1. clang-cl x64 (/std:c++14 /W3 /O1 /MD) builds test_units_seam.cpp with the sources into DIR and runs it: exit 0, " 0 failed".
2. Negative: with -DSEAM_TEST_NO_FIX (the call of SeamBringFight left out) it must exit 1, and the failing checks must be
   exactly the "seam equals near" ones of the kinds, both ways.
3. --asan: MSVC cl /fsanitize=address, a canary first, under shell/tools/memcap.py (2048 MB job cap).
Exit 0 when every part passes, 1 when one fails, 2 when a build fails. Python standard library.
"""
import argparse
import concurrent.futures
import importlib.util
import re
import shutil
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
REPO = HERE.parents[2]
spec = importlib.util.spec_from_file_location('fights', HERE / 'run_units_fights_test.py')
F = importlib.util.module_from_spec(spec)
spec.loader.exec_module(F)
R = REPO / 'render' / 'src'
LIB = [R / 'unitanim' / f for f in ('combat.cpp', 'combat_tables.cpp', 'motion.cpp', 'random.cpp', 'clock.cpp')] + \
      [R / 'units' / f for f in ('placement.cpp', 'formations.cpp', 'status.cpp')] + \
      [R / 'effects' / 'projectile.cpp', R / 'heightfield' / 'heightfield.cpp', R / 'common' / 'status.cpp',
       REPO / 'models' / 'src' / 'art_xml.cpp', REPO / 'models' / 'src' / 'art_files.cpp'] + sorted((R / 'gamefs').glob('*.cpp'))
TEST = HERE / 'test_units_seam.cpp'
INC = ['/I' + str(p) for p in (REPO / 'server' / 'src', REPO / 'render' / 'include', REPO / 'models' / 'include',
                               REPO / 'exebuild' / 'include')]
DEF = ['/DWIN32_LEAN_AND_MEAN', '/DNOMINMAX', '/DUNICODE', '/D_UNICODE', '/D_CRT_SECURE_NO_WARNINGS']
KINDS = ('foot', 'kill', 'riders', 'ranged', 'city', 'reform', 'stood')   # the last two: 5971


def build(cc, env, out, exe, extra, link, jobs):
    objs = []

    def one(src):
        obj = out / (exe + '-' + src.parent.name + '-' + src.stem + '.obj') if src == TEST else \
            out / (src.parent.name + '-' + src.stem + '.obj')
        if src != TEST and obj.exists():
            return obj, None   # built by the arm before in this run
        cp = F.run(cc + DEF + INC + (extra if src == TEST else []) + ['/c', f'/Fo{obj}', f'/Fd{obj}.pdb', str(src)], env=env, cwd=str(out))
        return obj, cp

    with concurrent.futures.ThreadPoolExecutor(max_workers=jobs) as ex:
        for obj, cp in ex.map(one, LIB + [TEST]):
            objs.append(obj)
            if cp is not None and cp.returncode:
                print(f'compile {obj.name}: rc={cp.returncode}\n' + (cp.stdout + cp.stderr)[-4000:])
                return False
    cp = F.run(link + [f'/Fe{out / exe}'] + [str(o) for o in objs] + ['/link', 'kernel32.lib', 'ole32.lib', 'shell32.lib', 'advapi32.lib'],
               env=env, cwd=str(out))
    print(f'link {exe}: rc={cp.returncode}')
    if cp.returncode:
        print((cp.stdout + cp.stderr)[-4000:])
    return cp.returncode == 0 and (out / exe).exists()


def fresh(d):
    d.mkdir(parents=True, exist_ok=True)
    for o in d.glob('*.obj'):
        o.unlink()
    return d


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--out', type=Path, required=True)
    ap.add_argument('--asan', action='store_true')
    ap.add_argument('--jobs', type=int, default=4)
    a = ap.parse_args()
    sys.path.insert(0, str(REPO / 'perf' / 'quietlock'))
    try:
        import gate
        gate.require('the seam tests (server/tests/units/run_units_seam_test.py)', None)
    except ImportError:
        print('run_units_seam_test: warning: perf/quietlock/gate.py not found; going on', file=sys.stderr)
    out = fresh(a.out.resolve())
    x64build = F.load_x64build()
    env = x64build.load_vcvars_env(lambda m, echo=True: None, out / 'vcvars-env.json')
    clang = str(x64build.CLANG_CL)
    cc = [clang, '-m64', '/nologo', '/MD', '/EHsc', '/std:c++14', '/W3', '/O1']
    link = [clang, '-m64', '/nologo', '/MD', '-fuse-ld=lld']
    fails = 0
    for exe, extra in (('test_units_seam.exe', []), ('test_units_seam_nofix.exe', ['/DSEAM_TEST_NO_FIX'])):
        if not build(cc, env, out, exe, extra, link, a.jobs):
            print('run_units_seam_test: BUILD FAILED')
            return 2
        cp = F.run([str(out / exe)])
        print(cp.stdout.rstrip())
        if not extra:
            ok = cp.returncode == 0 and ' 0 failed' in cp.stdout and 'FAIL' not in cp.stdout
        else:
            red = sorted(re.findall(r'^FAIL (.*?): seam equals near', cp.stdout, re.M))
            want = sorted(k + w for k in KINDS for w in (' eastward', ' westward'))
            ok = cp.returncode == 1 and red == want and f' {len(want)} failed' in cp.stdout
        print(f'{exe}{" (negative)" if extra else ""}: exit {cp.returncode} -> {"PASS" if ok else "FAIL"}')
        fails += not ok
    if a.asan:
        aenv = F.vcvars_env()
        cl = aenv and shutil.which('cl', path=aenv.get('PATH', aenv.get('Path', '')))
        if not cl:
            print('run_units_seam_test: ASan: vcvarsall x64 or its cl.exe not found')
            return 2
        d = fresh(out / 'asan')
        (d / 'asan_canary.cpp').write_text(F.CANARY, encoding='ascii')
        cp = F.run([cl, '/nologo', '/Zi', '/Od', '/fsanitize=address', str(d / 'asan_canary.cpp'), f'/Fe{d / "asan_canary.exe"}',
                    f'/Fo{d}\\', f'/Fd{d / "canary.pdb"}'], env=aenv, cwd=str(d))
        base = [cl, '/nologo', '/MD', '/EHsc', '/std:c++14', '/W3', '/utf-8', '/Zi', '/Oy-', '/Od', '/fsanitize=address']
        if cp.returncode or not build(base, aenv, d, 'test_units_seam_asan.exe', [], [cl, '/nologo', '/MD', '/fsanitize=address', '/Zi'], a.jobs):
            print('run_units_seam_test: ASan: BUILD FAILED')
            return 2
        cap = [sys.executable, '-I', str(REPO / 'shell' / 'tools' / 'memcap.py'), '--mb', '2048', '--']
        c1 = F.run(cap + [str(d / 'asan_canary.exe')], env=aenv, cwd=str(d))
        c2 = F.run(cap + [str(d / 'test_units_seam_asan.exe')], env=aenv, cwd=str(d))
        t = c2.stdout + c2.stderr
        ok = c1.returncode != 0 and 'heap-buffer-overflow' in c1.stdout + c1.stderr and c2.returncode == 0 and ' 0 failed' in t and \
            'AddressSanitizer' not in t
        print(t.rstrip()[-1500:])
        print(f'asan: canary exit {c1.returncode}, tests exit {c2.returncode} -> {"PASS" if ok else "FAIL"}')
        fails += not ok
    print(f'run_units_seam_test: {"OK" if not fails else "FAILED"} ({fails} failing)')
    return 1 if fails else 0


if __name__ == '__main__':
    sys.exit(main())
