"""Offline test of ticket 5792 (fork #116): the server's wait note (proxy/include/vp_wait_note.h) and the lines the error
report makes of it (proxy/src/proxy_server_state.cpp). No game, no server.

    python -I proxy/tests/wait_note/test_wait_note.py --scratch <empty or new dir> [--no-asan] [-v]

1. reader   built with the proxy's toolchain (clang-cl -m32, VC9 headers, /O2): the unit checks (an older server, another
            server, torn and half-written words, values out of range, nested raises, the report's lines and the player's
            words), and once with --expect-fail (exit 1, one FAIL line).
2. writer   built with the server's flags (clang-cl -m64, C++14, /O2): the unit checks without the lines, then the pair: this
            x64 process writes without a pause while the x86 one reads (3 s): every reading whole or "unknown", never a mix.
3. cost     nanoseconds per raise in the x64 build, printed as information; above 50 ns the check fails (MC-B, 2026-12-18).
4. asan     the reader's program under MSVC /fsanitize=address (x86), with a canary that must be caught.
Exit code 0 when every check passes. Outputs only under --scratch. Python 3 standard library only.
"""
import argparse
import os
import re
import shutil
import subprocess
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
REPO = HERE.parents[2]
sys.path.insert(0, str(REPO / 'proxy' / 'gen'))
import toolchain as tc  # noqa: E402

SRC = REPO / 'proxy' / 'src'
INC = REPO / 'proxy' / 'include'
UNIT = HERE / 'wait_note_test.cpp'
LINES = SRC / 'proxy_server_state.cpp'
VCVARSALL = Path(r"C:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvarsall.bat")
RESULTS = []
VERBOSE = False


def check(name, ok, detail=''):
    RESULTS.append((name, bool(ok)))
    print(('ok   ' if ok else 'FAIL ') + name + (('  [' + detail + ']') if (detail and (VERBOSE or not ok)) else ''))
    return ok


def run(argv, cwd, env=None):
    cp = subprocess.run([str(a) for a in argv], capture_output=True, text=True, errors='replace', cwd=str(cwd), env=env,
                        timeout=300)
    return cp.returncode, cp.stdout + cp.stderr


def unit(argv, label, cwd, env=None):
    rc, out = run(argv, cwd, env)
    m = re.search(r'wait_note_test: (\d+)/(\d+) checks passed', out)
    return check('%s: %s' % (label, m.group(0) if m else 'no summary line (exit %d)' % rc),
                 rc == 0 and m and m.group(1) == m.group(2) and 'AddressSanitizer' not in out, out[-3000:])


def vcvars_env(arch):
    out = subprocess.run('call "%s" %s >nul && set' % (VCVARSALL, arch), shell=True, capture_output=True, text=True,
                         env=dict(os.environ, VSCMD_SKIP_SENDTELEMETRY='1'))
    return None if out.returncode else dict(ln.split('=', 1) for ln in out.stdout.splitlines() if '=' in ln[1:])


def test_asan(s):
    env = vcvars_env('x86')
    cl = shutil.which('cl', path=env.get('PATH', env.get('Path', ''))) if env else None
    if not check('asan: cl.exe found', cl is not None):
        return
    d = s / 'asan'
    d.mkdir(parents=True, exist_ok=True)
    (d / 'canary.cpp').write_text('#include <stdio.h>\n#include <stdlib.h>\nint main() { char* volatile p = (char*)malloc(16);'
                                  ' p[16] = 1; printf("canary NOT caught\\n"); free(p); return 0; }\n', encoding='ascii')
    base = [cl, '/nologo', '/EHsc', '/Zi', '/Od', '/Oy-', '/fsanitize=address', '/D_CRT_SECURE_NO_WARNINGS', '/DWAIT_NOTE_LINES',
            '/I' + str(SRC), '/I' + str(INC), '/Fo' + str(d) + '\\', '/Fd' + str(d / 'vc.pdb')]
    memcap = [sys.executable, '-I', str(REPO / 'shell' / 'tools' / 'memcap.py'), '--mb', '2048', '--']
    for exe, srcs in (('canary.exe', [d / 'canary.cpp']), ('wait_note_test.exe', [UNIT, LINES])):
        rc, out = run(base + srcs + ['/Fe' + str(d / exe)], d, env)
        if not check('asan: %s compiled with MSVC /fsanitize=address' % exe, rc == 0, out[-2000:]):
            return
    rc, out = run(memcap + [d / 'canary.exe'], d, env)
    check('asan (negative): the canary\'s heap-buffer-overflow is reported', rc != 0 and 'heap-buffer-overflow' in out, out[-800:])
    unit(memcap + [d / 'wait_note_test.exe', 'unit'], 'asan', d, env)


def main():
    global VERBOSE
    ap = argparse.ArgumentParser(description=__doc__.split('\n\n')[0])
    ap.add_argument('--scratch', required=True, type=Path)
    ap.add_argument('--no-asan', action='store_true')
    ap.add_argument('-v', action='store_true')
    a = ap.parse_args()
    VERBOSE = a.v
    s = a.scratch.resolve()
    s.mkdir(parents=True, exist_ok=True)
    (s / 'r').mkdir(exist_ok=True)   # the object files go to the compiler's folder
    (s / 'w').mkdir(exist_ok=True)
    rd, wr = s / 'reader.exe', s / 'writer.exe'
    cp = tc.run_in_env('x86', [tc.CLANG, '-m32', '/MT', '/O2', '/EHsc', '-Wno-everything', '-fuse-ld=lld', '/DWAIT_NOTE_LINES',
                               '/I' + str(SRC), '/I' + str(INC), str(UNIT), str(LINES), '/Fe' + str(rd)], cwd=str(s / 'r'))
    r_ok = check('reader: built (clang-cl -m32, VC9 headers)', cp.returncode == 0 and rd.exists(), (cp.stdout + cp.stderr)[-3000:])
    cp = tc.run_in_env('x64', [tc.CLANG, '-m64', '-msse3', '/MD', '/GS', '/EHsc', '/O2', '/std:c++14', '/W3', '/WX',
                               '/D_CRT_SECURE_NO_WARNINGS', '-fuse-ld=lld', '/I' + str(INC), str(UNIT),
                               '/Fe' + str(wr)], cwd=str(s / 'w'))
    w_ok = check('writer: built (clang-cl -m64, the server\'s flags)', cp.returncode == 0 and wr.exists(),
                 (cp.stdout + cp.stderr)[-3000:])
    if r_ok:
        unit([rd, 'unit'], 'reader', s)
        rc, out = run([rd, 'unit', '--expect-fail'], s)
        check('reader (negative, --expect-fail): exit 1, one FAIL line', rc == 1 and out.count('FAIL line') == 1, out[-800:])
    if w_ok:
        unit([wr, 'unit'], 'writer', s)
        rc, out = run([wr, 'cost'], s)
        m = re.search(r'cost: ([0-9.]+) ns', out)
        check('cost (information): %s' % out.strip(), rc == 0 and m and float(m.group(1)) <= 50.0, out)
    if r_ok and w_ok:
        rc, out = run([rd, 'pair', '3000', wr], s)
        check('pair: an x64 writer without a pause, an x86 reader beside it: %s' % ' / '.join(out.split('\n')[:2]).strip(), rc == 0, out)
    if not a.no_asan:
        test_asan(s)
    else:
        print('note: the ASan run NOT made (--no-asan)')
    bad = [n for n, ok in RESULTS if not ok]
    print('test_wait_note: %d/%d passed%s' % (len(RESULTS) - len(bad), len(RESULTS), ' (ASan NOT run)' if a.no_asan else ''))
    return 1 if bad else 0


if __name__ == '__main__':
    sys.exit(main())
