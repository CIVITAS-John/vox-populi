"""Offline test of the label text setter guard (ticket 5467, fork #77, K72 fix B): proxy/src/proxy_label_guard.cpp,
driven by label_guard_test.cpp on a fake EXE image laid from the build table (the guard's two patterns at each build's
VAs; the setter and the allocator then run as laid, with stand-ins for what they call). No game is started and nothing
of the EXE is read. Written after proxy/tests/miles_guard/test_miles_guard.py; every run of the program is on a hidden
desktop (COMMON rule 14).

    python -I proxy/tests/label_guard/test_label_guard.py --scratch <dir> [--no-asan] [-v]

Needs the local build tables of this checkout's catalogue (setting exe_tables / C5_EXE_TABLES; tools/exebuild/
gen_table.py for both builds): the emitted vp_exe_tables.gen.h goes to <scratch>/gen-exebuild.

1. proxy    built with the proxy's toolchain (clang-cl -m32, VC9 headers, /MT, /W3, no warning in proxy_label_guard.*),
            run in full (the fail-first faults included), then with --expect-fail (the program's own failure path: exit
            1, one FAIL line, the summary one short).
2. asan     the same under MSVC /fsanitize=address (x86) with --no-fault (a fault caught by SEH leaves an ASan frame
            poisoned), with a canary that must be caught (COMMON rule 9).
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
sys.path.insert(0, str(REPO / 'proxy' / 'tools'))
import test_proxy_rt as rt  # noqa: E402  (toolchain, hidden desktops, OnDesktop, vcvarsall, exebuild_flags)

SRC = REPO / 'proxy' / 'src'
SOURCES = [HERE / 'label_guard_test.cpp', SRC / 'proxy_label_guard.cpp']
EXE = 'label_guard_test.exe'
RESULTS = []
VERBOSE = False
DESKS = {}


def check(name, ok, detail=''):
    RESULTS.append((name, bool(ok)))
    print(('ok   ' if ok else 'FAIL ') + name + (('  [' + str(detail) + ']') if (detail and (VERBOSE or not ok)) else ''))
    return ok


def desk():
    return DESKS.setdefault('d', rt.desktops.HiddenDesktop('C5T5467'))


def run(argv, out, cwd, env=None, timeout=300):
    e = dict(env) if env is not None else dict(os.environ)
    p = rt.OnDesktop(desk().name, [str(a) for a in argv], e, out, cwd=cwd)
    rc = p.wait(timeout)
    return rc, p.text()


def run_unit(argv, label, cwd, out, env=None, expect_fail=False, faults=True):
    rc, text = run(list(argv) + (['--expect-fail'] if expect_fail else []) + (['-v'] if VERBOSE else []), out, cwd, env)
    m = re.search(r'label_guard_test: (\d+)/(\d+) checks passed', text)
    if expect_fail:
        return check('%s (negative, --expect-fail): exit code 1, one FAIL line, the summary one short' % label,
                     rc == 1 and m and int(m.group(2)) - int(m.group(1)) == 1 and text.count('FAIL line') == 1,
                     'exit %s; %s' % (rc, text[-1500:]))
    for ln in text.splitlines():
        if ln.startswith('FAIL') or ln.startswith('measure:') or ln.startswith('note:') or VERBOSE:
            print('    ' + ln)
    ok = check('%s: %s' % (label, m.group(0) if m else 'no summary line (exit %s)' % rc),
               rc == 0 and m and m.group(1) == m.group(2) and 'AddressSanitizer' not in text, text[-2000:])
    if faults:
        check('%s: the fail-first faults ran (no --no-fault note)' % label, 'NOT run (--no-fault)' not in text, text[-800:])
    return ok


def test_proxy_toolchain(s):
    d = s / 'proxy'
    d.mkdir(parents=True, exist_ok=True)
    exe = d / EXE
    cp = rt.tc.run_in_env('x86', [rt.tc.CLANG, '-m32', '/MT', '/O2', '/EHsc', '/W3', '-fuse-ld=lld', '/D_CRT_SECURE_NO_WARNINGS'] +
                          ['/I' + str(SRC)] + rt.exebuild_flags(s) + [str(x) for x in SOURCES] + ['/Fe' + str(exe)],
                          cwd=str(d))
    out = cp.stdout + cp.stderr
    if not check('proxy toolchain: built (clang-cl -m32, VC9 headers, /MT, /W3)', cp.returncode == 0 and exe.exists(), out[-3000:]):
        return
    warn = [ln for ln in out.splitlines() if 'proxy_label_guard' in ln and 'warning' in ln]
    check('proxy toolchain: no warning in proxy_label_guard.cpp or .h', not warn, '\n'.join(warn))
    run_unit([exe], 'proxy toolchain', d, s / 'unit.out')
    run_unit([exe], 'proxy toolchain', d, s / 'unit_fail.out', expect_fail=True)


def test_asan(s):
    env = rt.vcvars_env('x86')
    if not check('asan: vcvarsall x86', env is not None):
        return
    cl = shutil.which('cl', path=env.get('PATH', env.get('Path', '')))
    if not check('asan: cl.exe found', cl is not None):
        return
    d = s / 'asan'
    d.mkdir(parents=True, exist_ok=True)
    (d / 'canary.cpp').write_text('#include <stdio.h>\n#include <stdlib.h>\nint main() { char* volatile p = (char*)malloc(16);'
                                  ' p[16] = 1; printf("canary NOT caught\\n"); free(p); return 0; }\n', encoding='ascii')
    flags = ['/nologo', '/EHsc', '/W3', '/Zi', '/Oy-', '/fsanitize=address', '/D_CRT_SECURE_NO_WARNINGS',
             '/I' + str(SRC)] + rt.exebuild_flags(s)
    for exe, srcs, fl in (('canary.exe', [d / 'canary.cpp'], ['/nologo', '/Zi', '/Od', '/fsanitize=address']),
                          (EXE, SOURCES, flags)):
        cp = subprocess.run([cl] + fl + [str(x) for x in srcs] + ['/Fe' + str(d / exe), '/Fo' + str(d) + '\\',
                                                                  '/Fd' + str(d / (exe + '.pdb'))],
                            cwd=str(d), env=env, capture_output=True, text=True, errors='replace')
        if not check('asan: %s compiled with MSVC /fsanitize=address' % exe, cp.returncode == 0, (cp.stdout + cp.stderr)[-2000:]):
            return
    memcap = [sys.executable, '-I', str(REPO / 'shell' / 'tools' / 'memcap.py'), '--mb', '2048', '--']
    cp = subprocess.run(memcap + [str(d / 'canary.exe')], cwd=str(d), env=env, capture_output=True, text=True, errors='replace',
                        timeout=120)
    check('asan (negative): the canary\'s heap-buffer-overflow is reported (ASan active)',
          cp.returncode != 0 and 'heap-buffer-overflow' in cp.stdout + cp.stderr, (cp.stdout + cp.stderr)[-800:])
    run_unit(memcap + [d / EXE, '--no-fault'], 'asan (--no-fault)', d, s / 'asan.out', env=env, faults=False)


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
    try:
        test_proxy_toolchain(s)
        if not a.no_asan:
            test_asan(s)
        else:
            print('note: the ASan run NOT made (--no-asan)')
    finally:
        if 'd' in DESKS:
            DESKS['d'].close()
    bad = [n for n, ok in RESULTS if not ok]
    print('test_label_guard: %d/%d passed%s' % (len(RESULTS) - len(bad), len(RESULTS), ' (ASan NOT run)' if a.no_asan else ''))
    return 1 if bad else 0


if __name__ == '__main__':
    sys.exit(main())
