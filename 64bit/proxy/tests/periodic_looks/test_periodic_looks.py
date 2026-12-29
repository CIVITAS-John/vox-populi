"""Offline test of ticket 5954: the periodic file looks of the game-core thread (the options file's stamp, luaexec.enabled)
made by the log's writer thread. No game is started; nothing of the EXE is read.

    python -I proxy/tests/periodic_looks/test_periodic_looks.py --scratch <empty or new dir> [--no-asan] [--only a,b]
                                                                [--bench] [--folder DIR] [-v]

Builds periodic_looks_test.cpp with the proxy's toolchain and with MSVC /fsanitize=address (x86); each case is a process:
  late     a look of 1.5 s: without the writer thread the poll and the luaexec check wait 1.5 s (the old way, kept for the case
           of no writer); with it neither they nor the menu's read wait; hand edits and luaexec.enabled are still taken
  menu     the menu's change while an older look is under way: that look undoes nothing
  missing  the options file goes and comes back
  torn     2,000,000 published looks beside a reader: none half-written
  stop     the shutdown with a look that stands, shorter and longer than the bound
  detach   the same under the loader lock's rules
  ring     a full log ring while a look stands: no caller waits, LOUD lines all written
  idle     5 s without an event: nothing written, no heap block left, the looks counted, the thread's cycles
--bench: the cost of the looks in --folder (default: the scratch folder); numbers, no check.
Exit code 0 when every check passes. Outputs only under --scratch (and --folder). Python 3 standard library only.
"""
import argparse
import shutil
import subprocess
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
REPO = HERE.parents[2]
sys.path[:0] = [str(REPO / 'proxy' / 'gen'), str(REPO / 'proxy' / 'tools'), str(REPO / 'tools' / 'x64-dll' / 'lua51')]
import toolchain as tc  # noqa: E402
import fetch  # noqa: E402
import test_proxy_rt as rt  # noqa: E402  (vcvars_env)

CASES = ['late', 'menu', 'missing', 'torn', 'stop', 'detach', 'ring', 'idle']
NO_ASAN = ('detach', 'idle')   # a thread left suspended may hold the runtime's lock; the heap is the runtime's own
RESULTS = []


def check(name, ok, detail=''):
    RESULTS.append(bool(ok))
    print(('ok   ' if ok else 'FAIL ') + name + (('  [' + str(detail) + ']') if detail and not ok else ''), flush=True)
    return ok


def run(exe, case, folder, env=None, show=False):
    folder.mkdir(parents=True, exist_ok=True)
    try:
        cp = subprocess.run([str(exe), case, str(folder) + '\\'], capture_output=True, text=True, errors='replace', env=env,
                            timeout=180)
        out, rc = cp.stdout + cp.stderr, cp.returncode
    except subprocess.TimeoutExpired as e:
        out, rc = 'TIMEOUT ' + str(e.stdout)[-1500:], -1
    if show or rc:
        print(''.join('    ' + ln + '\n' for ln in out.splitlines()), end='')
    return check(case, rc == 0 and 'PASS ' + case in out and 'AddressSanitizer' not in out, 'exit %d' % rc)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--scratch', type=Path, required=True)
    ap.add_argument('--no-asan', action='store_true')
    ap.add_argument('--only', default='')
    ap.add_argument('--bench', action='store_true')
    ap.add_argument('--folder', type=Path)
    ap.add_argument('-v', action='store_true')
    a = ap.parse_args()
    s = a.scratch.resolve()
    s.mkdir(parents=True, exist_ok=True)
    lua = Path(fetch.ensure_lua(s / 'lua', tarball=None))
    src = [HERE / n for n in ('periodic_looks_test.cpp', 'writer_hooked.cpp', 'luaexec_hooked.cpp')]
    src += [REPO / 'options/src/vp64_options.cpp']
    src += sorted(p for p in lua.glob('*.c') if p.name not in ('lua.c', 'luac.c', 'print.c'))
    inc = ['/I' + str(x) for x in (HERE, REPO / 'proxy/src', REPO / 'options/include', lua)]
    cases = [c for c in a.only.split(',') if c] or CASES
    exe = s / 'periodic_looks_test.exe'
    cp = tc.run_in_env('x86', [tc.CLANG, '-m32', '/MT', '/O2', '/EHsc', '-Wno-everything', '-fuse-ld=lld'] + inc +
                       [str(x) for x in src] + ['/Fe' + str(exe)], cwd=str(s))
    if not check('built with the proxy toolchain', cp.returncode == 0, (cp.stdout + cp.stderr)[-3000:]):
        return 1
    if a.bench:
        return 0 if run(exe, 'bench', (a.folder or s / 'bench').resolve(), show=True) else 1
    for c in cases:
        run(exe, c, s / 'run' / c, show=a.v)
    if not a.no_asan:
        d = s / 'asan'
        d.mkdir(exist_ok=True)
        env = rt.vcvars_env('x86')
        cl = env and shutil.which('cl', path=env.get('PATH', env.get('Path', '')))
        if check('asan: cl.exe found', cl):
            flags = [cl, '/nologo', '/EHsc', '/Zi', '/Oy-', '/fsanitize=address', '/D_CRT_SECURE_NO_WARNINGS', '/w', '/DLOOKS_ASAN']
            (d / 'canary.cpp').write_text('#include <stdlib.h>\nint main() { char* volatile p = (char*)malloc(16); p[16] = 1; '
                                          'free(p); return 0; }\n', encoding='ascii')
            subprocess.run(flags + [str(d / 'canary.cpp'), '/Fe' + str(d / 'canary.exe')], cwd=str(d), env=env, capture_output=True)
            cn = subprocess.run([str(d / 'canary.exe')], env=env, capture_output=True, text=True, errors='replace')
            check('asan: the canary is caught', 'heap-buffer-overflow' in cn.stdout + cn.stderr)
            aexe = d / 'periodic_looks_test.exe'
            cp = subprocess.run(flags + inc + [str(x) for x in src] + ['/Fe' + str(aexe)], cwd=str(d), env=env,
                                capture_output=True, text=True, errors='replace')
            if check('asan: built', cp.returncode == 0, (cp.stdout + cp.stderr)[-3000:]):
                for c in cases:
                    if c not in NO_ASAN:
                        run(aexe, c, d / 'run' / c, env=env, show=a.v)
    print('test_periodic_looks: %d/%d passed%s' % (sum(RESULTS), len(RESULTS), ' (asan NOT run)' if a.no_asan else ''))
    return 0 if all(RESULTS) else 1


if __name__ == '__main__':
    sys.exit(main())
