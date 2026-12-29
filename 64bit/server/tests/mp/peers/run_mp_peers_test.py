"""Ticket 6046 (epic 5393): host test of the multiplayer peer check's rule, no game, no DLL (about 10 s).

  C5_JOB_OWNER=<you> python -I perf/quietlock/quietlock.py run -- python -I -X utf8 server/tests/mp/peers/run_mp_peers_test.py [--asan] [--out DIR]

Compiles server/tests/mp/peers/mp_peers_test.cpp with server/src/remote/srv_mp_peers.cpp and /DSRV_MP_PEERS_OFFLINE (the
class Peers without the DLL's headers or the runtime) and ipc's marshal.cpp:
  default  clang-cl x64, the server's toolchain, /W3 /WX /O2, run, and run with --expect-fail (exit 1, one FAIL line)
  --asan   in addition MSVC cl x64 with /fsanitize=address, after a canary that must be reported; COMMON rule 9.
What it checks: equal builds arm; a missing or another build does not and R2 stops only on that player's own check; every
order of delivery between two players and 2000 random ones between three and four (an armed player's check is always served); a lost announcement; a late joiner with
and without the switch; a load, a reconnect, the AI taking over; the 22- and the 43-civilization build; no endless answers.
Exit 0 when every build passes; 1 when a check or the canary fails; 2 when a build fails. Pattern: mp/sync_recv (5439).
"""
import argparse
import importlib.util
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
REPO = HERE.parents[3]
INCLUDES = [REPO / 'server' / 'src' / 'remote', REPO / 'ipc' / 'include']
SOURCES = [HERE / 'mp_peers_test.cpp', REPO / 'server' / 'src' / 'remote' / 'srv_mp_peers.cpp',
           REPO / 'ipc' / 'src' / 'marshal.cpp']
DEFINES = ['/DSRV_MP_PEERS_OFFLINE', '/D_CRT_SECURE_NO_WARNINGS', '/DWIN32_LEAN_AND_MEAN', '/DNOMINMAX']


def load(name, path):
    spec = importlib.util.spec_from_file_location(name, path)
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod


def run_both(bt, exe, env, out, name, results):
    """The run (every check passes) and the --expect-fail run (exit 1, exactly one failure)."""
    rc, text = bt.run(exe, env, out)
    print(text.rstrip())
    results.append((name, rc == 0 and ' 0 failed' in text and 'AddressSanitizer' not in text))
    cp = subprocess.run([str(exe), '--expect-fail'], capture_output=True, text=True, errors='replace', cwd=str(out),
                        env=env, timeout=600)
    t2 = cp.stdout + cp.stderr
    ok2 = cp.returncode == 1 and ' 1 failed' in t2 and t2.count('FAIL line') == 1
    print('%s --expect-fail: exit %d, %s' % (name, cp.returncode, 'one FAIL line' if ok2 else t2[-600:]))
    results.append((name + ' (negative, --expect-fail)', ok2))


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--asan', action='store_true', help='also an MSVC /fsanitize=address build (x64)')
    ap.add_argument('--out', type=Path, help='build folder (default: a new temporary folder)')
    a = ap.parse_args()
    sys.path.insert(0, str(REPO / 'perf' / 'quietlock'))
    try:
        import gate
        gate.require('the peer check host test (server/tests/mp/peers/run_mp_peers_test.py)', None)
    except ImportError:
        print('run_mp_peers_test: warning: perf/quietlock/gate.py not found; going on', file=sys.stderr)
    bt = load('run_budget_test', REPO / 'server' / 'tests' / 'budget' / 'run_budget_test.py')
    out = (a.out or Path(tempfile.mkdtemp(prefix='mp-peers-test-'))).resolve()
    out.mkdir(parents=True, exist_ok=True)
    inc = [f'/I{p}' for p in INCLUDES]
    srcs = [str(s) for s in SOURCES]
    results = []

    x64build = bt.load_x64build()
    env = x64build.load_vcvars_env(lambda m, echo=True: print(m, flush=True), out / 'vcvars-env.json')
    exe = out / 'mp_peers_test_clang_x64.exe'
    cmd = [str(x64build.CLANG_CL), '-m64', '/nologo', '/MD', '/EHsc', '/std:c++14', '/W3', '/WX', '/O2', '/Zi',
           '-fuse-ld=lld'] + DEFINES + inc + [f'/Fe{exe}', f'/Fo{out}\\'] + srcs + ['/link', 'kernel32.lib']
    if not bt.compile_(cmd, env, out, 'clang-cl x64'):
        return 2
    run_both(bt, exe, env, out, 'clang-cl x64', results)

    if a.asan:
        (out / 'asan_canary.cpp').write_text(bt.CANARY, encoding='ascii')
        venv = bt.vcvars_env('x64')
        cl = shutil.which('cl', path=venv.get('PATH', venv.get('Path', '')))
        if not cl:
            print('run_mp_peers_test: cl.exe not found in the vcvarsall x64 PATH')
            return 2
        canary = out / 'asan_canary_x64.exe'
        if not bt.compile_([cl, '/nologo', '/Zi', '/Od', '/fsanitize=address', str(out / 'asan_canary.cpp'),
                            f'/Fe{canary}', f'/Fo{out}\\', f'/Fd{canary}.pdb'], venv, out, 'canary x64'):
            return 2
        crc, ctext = bt.run(canary, venv, out)
        if crc == 0 or 'heap-buffer-overflow' not in ctext:
            print(ctext[-2000:])
            print(f'run_mp_peers_test: FAIL: ASan not active on x64 (canary exit {crc})')
            return 1
        print(f'run_mp_peers_test: x64 canary caught (exit {crc}, heap-buffer-overflow reported)')
        exe = out / 'mp_peers_test_asan_x64.exe'
        cmd = [cl, '/nologo', '/EHsc', '/W4', '/WX', '/wd4127', '/Zi', '/Oy-', '/fsanitize=address'] + DEFINES + inc + \
            srcs + [f'/Fe{exe}', f'/Fo{out}\\', f'/Fd{exe}.pdb', '/link', 'kernel32.lib']
        if not bt.compile_(cmd, venv, out, 'MSVC ASan x64'):
            return 2
        run_both(bt, exe, venv, out, 'MSVC ASan x64', results)

    for name, ok in results:
        print(f'run_mp_peers_test: {name}: {"PASS" if ok else "FAIL"}')
    return 0 if all(ok for _, ok in results) else 1


if __name__ == '__main__':
    sys.exit(main())
