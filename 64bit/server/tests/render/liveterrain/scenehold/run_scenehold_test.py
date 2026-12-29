"""Ticket 5895 (research/03-dll-engine-boundary/server-host.md 22.7): the scene's hold of a new load snapshot until its field.
Own code, 2026-12-20, impl-5895 (GPL-3.0-or-later). Model: server/tests/feed/run_feed_test.py.

    python -I perf/quietlock/quietlock.py run --who impl-5895 --what "5895 scene hold test" -- \
        python -I server/tests/render/liveterrain/scenehold/run_scenehold_test.py --out DIR [--asan]

1. clang-cl x64 (the server's toolchain, tools/x64-dll/build.py: /std:c++14 /W4 /WX /O2 /MD) builds test_scenehold.cpp
   (server/src/render/srv_liveterrain_scene.h, header only) with server/src/feed/srv_feed.cpp into DIR/test_scenehold.exe
   and runs it: every check must pass (exit 0, "0 failed").
2. Failing-first arms: the same build with -DLIVE_HOLD_TODAY (the scene never holds) and with -DFEED_LOADGEN_TODAY (the
   feed records no load snapshot), each the code before the ticket in one place: each must exit 1 with FAIL lines, all
   of them in checks named [5895]. Ticket 5898 (2026-12-21, impl-5898): -DLIVE_HOLD_UNBOUNDED (the hold without its
   bound, the code before 5898) must exit 1 with FAIL lines, all of them in checks named [5898].
3. --asan: MSVC cl (vcvarsall x64) /fsanitize=address builds the same into DIR/test_scenehold_asan.exe: it must pass with
   no AddressSanitizer report.
Exit 0 when every part passes, 1 when one fails, 2 when a build fails. Python standard library. CPU only, no game.
"""
import argparse
import importlib.util
import shutil
import subprocess
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
REPO = HERE.parents[4]
SRC = [REPO / 'server' / 'src' / 'feed' / 'srv_feed.cpp', HERE / 'test_scenehold.cpp']
NOWIN = 0x08000000  # CREATE_NO_WINDOW


def load_x64build():
    spec = importlib.util.spec_from_file_location('x64build', REPO / 'tools' / 'x64-dll' / 'build.py')
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod


def run(cmd, **kw):
    return subprocess.run([str(c) for c in cmd], capture_output=True, text=True, errors='replace', creationflags=NOWIN, **kw)


def clang_build(x64build, env, out, exe, extra):
    odir = out / ('obj-' + exe.replace('.exe', ''))
    odir.mkdir(parents=True, exist_ok=True)
    cmd = [x64build.CLANG_CL, '-m64', '/nologo', '/MD', '/EHsc', '/std:c++14', '/W4', '/WX', '/O2', '/Zi', '-fuse-ld=lld',
           '/D_CRT_SECURE_NO_WARNINGS'] + extra + [f'/Fe{out / exe}', f'/Fo{odir}\\'] + SRC + ['/link', 'kernel32.lib']
    cp = run(cmd, env=env, cwd=str(odir))
    print(f'compile {exe}: rc={cp.returncode}')
    if (cp.stdout + cp.stderr).strip():
        print((cp.stdout + cp.stderr).rstrip()[-4000:])
    return cp.returncode == 0 and (out / exe).exists()


def asan(env, out):
    cl = shutil.which('cl', path=env.get('PATH', env.get('Path', '')))
    if not cl:
        print('run_scenehold_test: ASan: cl.exe not found in the vcvarsall x64 PATH')
        return 2
    odir = out / 'obj-asan'
    odir.mkdir(parents=True, exist_ok=True)
    exe = out / 'test_scenehold_asan.exe'
    cmd = [cl, '/nologo', '/EHsc', '/W4', '/utf-8', '/Zi', '/Oy-', '/Od', '/MD', '/std:c++14', '/fsanitize=address',
           '/D_CRT_SECURE_NO_WARNINGS'] + SRC + ['/Fe' + str(exe), '/Fo' + str(odir) + '\\', '/Fd' + str(odir / 'vc.pdb')]
    cp = run(cmd, cwd=str(odir), env=env)
    print(f'asan compile test_scenehold_asan.exe: rc={cp.returncode}')
    if cp.returncode:
        print((cp.stdout + cp.stderr)[-4000:])
        return 2
    for name in ('clang_rt.asan_dynamic-x86_64.dll',):
        src = Path(cl).parent / name
        if src.exists():
            shutil.copy2(src, out / name)
    cp = run([exe], cwd=str(out), env=env)
    text = cp.stdout + cp.stderr
    print(text.rstrip()[-3000:])
    ok = cp.returncode == 0 and 'AddressSanitizer' not in text and ' 0 failed' in text
    print(f'test_scenehold_asan.exe: exit {cp.returncode} -> {"PASS" if ok else "FAIL"}')
    return 0 if ok else 1


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--out', type=Path, required=True)
    ap.add_argument('--asan', action='store_true')
    a = ap.parse_args()
    sys.path.insert(0, str(REPO / 'perf' / 'quietlock'))
    try:
        import gate
        gate.require('the scene hold test (server/tests/render/liveterrain/scenehold/run_scenehold_test.py)', None)
    except ImportError:
        print('run_scenehold_test: warning: perf/quietlock/gate.py not found; going on', file=sys.stderr)
    out = a.out.resolve()
    out.mkdir(parents=True, exist_ok=True)
    x64build = load_x64build()
    env = x64build.load_vcvars_env(lambda m, echo=True: None, out / 'vcvars-env.json')
    fails = 0
    if not clang_build(x64build, env, out, 'test_scenehold.exe', []):
        print('run_scenehold_test: BUILD FAILED')
        return 2
    cp = run([out / 'test_scenehold.exe'])
    print(cp.stdout.rstrip())
    ok = cp.returncode == 0 and ' 0 failed' in cp.stdout and 'FAIL' not in cp.stdout
    print(f'test_scenehold.exe: exit {cp.returncode} -> {"PASS" if ok else "FAIL"}')
    fails += not ok
    for macro, tag in (('LIVE_HOLD_TODAY', '[5895]'), ('FEED_LOADGEN_TODAY', '[5895]'), ('LIVE_HOLD_UNBOUNDED', '[5898]')):
        exe = f'test_scenehold_{macro.lower()}.exe'
        if not clang_build(x64build, env, out, exe, [f'/D{macro}']):
            print(f'run_scenehold_test: BUILD FAILED ({macro})')
            return 2
        cp = run([out / exe])
        flines = [ln for ln in cp.stdout.splitlines() if ln.startswith('FAIL ')]
        neg = cp.returncode == 1 and len(flines) > 0 and all(tag in ln for ln in flines)
        print(f'{exe} ({macro}, failing-first): exit {cp.returncode}, {len(flines)} FAIL lines, '
              f'{sum(tag not in ln for ln in flines)} outside {tag} -> {"PASS" if neg else "FAIL"}')
        for ln in flines:
            print('  ' + ln)
        fails += not neg
    if a.asan:
        r = asan(env, out)
        if r == 2:
            return 2
        fails += r != 0
    print(f'run_scenehold_test: {"OK" if not fails else "FAILED"} ({fails} failing)')
    return 1 if fails else 0


if __name__ == '__main__':
    sys.exit(main())
