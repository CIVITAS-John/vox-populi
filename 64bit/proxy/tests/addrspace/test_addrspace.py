"""Offline test of the address space left under Wine (ticket 5781, fork #114, K82): proxy/src/
proxy_addrspace.h and proxy_addrspace_rt.cpp, driven by addrspace_test.cpp with system calls that answer as Wine's i386
version does. No game is started, no Wine is used. Written after proxy/tests/miles_guard/test_miles_guard.py; every run of
the program is on a hidden desktop (COMMON rule 14).

    python -I proxy/tests/addrspace/test_addrspace.py --scratch <dir> [--no-asan] [-v]

1. source   no reservation anywhere, the crash filter counts nothing; the proxy starts the sampler once and stops it in the shutdown and the detach.
2. proxy    built with the proxy's toolchain (clang-cl -m32, VC9 headers, /MT, /W3, no warning in proxy_addrspace*), large
            address aware as the EXE; run, then with --today (VirtualQuery's free as the answer: exactly the checks of the
            real figure fail), then with --expect-fail (exit 1, one FAIL line, the summary one short).
3. asan     MSVC /fsanitize=address (x86), large address aware, with --no-fill (ASan needs the space the fill takes), with a canary that must be
            caught (COMMON rule 9); the same without the 4 GB flag: no figure is given ("not known").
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
import test_proxy_rt as rt  # noqa: E402  (toolchain, hidden desktops, OnDesktop, vcvarsall)

SRC = REPO / 'proxy' / 'src'
SOURCES = [HERE / 'addrspace_test.cpp', SRC / 'proxy_addrspace_rt.cpp']
EXE = 'addrspace_test.exe'
TODAY_FAILS = ['1c', '1d', '2a', '2b', '3a']   # the checks of the real figure
RESULTS = []
VERBOSE = False
DESKS = {}


def check(name, ok, detail=''):
    RESULTS.append((name, bool(ok)))
    print(('ok   ' if ok else 'FAIL ') + name + (('  [' + str(detail) + ']') if (detail and (VERBOSE or not ok)) else ''))
    return ok


def run(argv, out, cwd, env=None, timeout=180):
    desk = DESKS.setdefault('d', rt.desktops.HiddenDesktop('C5T5781'))
    p = rt.OnDesktop(desk.name, [str(a) for a in argv], dict(env) if env is not None else dict(os.environ), out, cwd=cwd)
    return p.wait(timeout), p.text()


def fails(text):
    return [ln.split()[1] for ln in text.splitlines() if ln.startswith('FAIL ')]


def summary(text):
    m = re.search(r'addrspace_test: (\d+)/(\d+) checks passed', text)
    return (int(m.group(1)), int(m.group(2))) if m else (0, -1)


def good_run(argv, label, cwd, out, env=None):
    rc, text = run(argv, out, cwd, env)
    for ln in text.splitlines():
        if VERBOSE or ln.startswith(('FAIL', 'measure:')):
            print('    ' + ln)
    a, b = summary(text)
    check('%s: %d/%d checks passed' % (label, a, b), rc == 0 and a == b and 'AddressSanitizer' not in text,
          'exit %s; %s' % (rc, text[-2000:]))


def test_source():
    filt = (SRC / 'proxy_crash_filter.cpp').read_text(encoding='utf-8')
    proxy_rt = (SRC / 'proxy_rt.cpp').read_text(encoding='utf-8')
    check('source: the crash filter prints the newest sample and counts nothing itself',
          'ProxyAddrSpace::AppendSample(o, ProxyAddrSpace::Newest()' in filt and
          not re.search(r'VirtualAlloc|ProxyAddrSpace::(Measure|Count|Test|Start|DetectWine|SystemApi)', filt))
    own = ''.join((SRC / n).read_text(encoding='utf-8') for n in ('proxy_addrspace.h', 'proxy_addrspace_rt.cpp'))
    check('source: the count reserves, allocates and writes nothing in the process',
          not re.search(r'(VirtualAlloc|VirtualProtect|HeapAlloc|malloc|WriteProcessMemory|\bnew)\s*\(', own))
    check('source: proxy_rt.cpp starts the sampler once, stops it in the shutdown and in the detach',
          [proxy_rt.count('ProxyAddrSpace::' + f) for f in ('Start(', 'StopOrderly(', 'OnUnload(')] == [1, 1, 1])


def test_proxy_toolchain(s):
    d = s / 'proxy'
    d.mkdir(parents=True, exist_ok=True)
    exe = d / EXE
    cp = rt.tc.run_in_env('x86', [rt.tc.CLANG, '-m32', '/MT', '/O2', '/EHsc', '/W3', '-fuse-ld=lld', '/D_CRT_SECURE_NO_WARNINGS',
                                  '/I' + str(SRC)] + [str(x) for x in SOURCES] +
                          ['/Fe' + str(exe), 'user32.lib', '/link', '/LARGEADDRESSAWARE'], cwd=str(d))
    out = cp.stdout + cp.stderr
    if not check('proxy toolchain: built (clang-cl -m32, VC9 headers, /MT, /W3)', cp.returncode == 0 and exe.exists(), out[-3000:]):
        return
    warn = [ln for ln in out.splitlines() if 'proxy_addrspace' in ln and 'warning' in ln]
    check('proxy toolchain: no warning in proxy_addrspace.h or proxy_addrspace_rt.cpp', not warn, '\n'.join(warn))
    good_run([exe], 'proxy toolchain', d, s / 'unit.out')
    rc, text = run([exe, '--today'], s / 'today.out', d)
    check('failing first (--today): exactly the checks of the real figure fail (%s)' % ', '.join(TODAY_FAILS),
          rc == 1 and fails(text) == TODAY_FAILS, 'exit %s; failed %s; %s' % (rc, fails(text), text[-1500:]))
    check('failing first: the old walk says free 22 MB', 'ok   1b ' in text, text[:600])
    rc, text = run([exe, '--expect-fail'], s / 'unit_fail.out', d)
    a, b = summary(text)
    check('negative (--expect-fail): exit 1, one FAIL line, the summary one short', rc == 1 and len(fails(text)) == 1 and b - a == 1,
          'exit %s; %s' % (rc, text[-1500:]))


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
    flags = ['/nologo', '/EHsc', '/W3', '/Zi', '/Oy-', '/fsanitize=address', '/D_CRT_SECURE_NO_WARNINGS', '/I' + str(SRC)]
    for exe, srcs, fl in (('canary.exe', [d / 'canary.cpp'], ['/nologo', '/Zi', '/Od', '/fsanitize=address']),
                          (EXE, SOURCES + ['user32.lib'], flags),
                          ('addrspace_2gb.exe', SOURCES + ['user32.lib'], flags)):
        cp = subprocess.run([cl] + fl + [str(x) for x in srcs] + ['/Fe' + str(d / exe), '/Fo' + str(d) + '\\',
                                                                  '/Fd' + str(d / (exe + '.pdb'))] +
                            (['/link', '/LARGEADDRESSAWARE'] if exe == EXE else []),
                            cwd=str(d), env=env, capture_output=True, text=True, errors='replace')
        if not check('asan: %s compiled with MSVC /fsanitize=address' % exe, cp.returncode == 0, (cp.stdout + cp.stderr)[-2000:]):
            return
    memcap = [sys.executable, '-I', str(REPO / 'shell' / 'tools' / 'memcap.py'), '--mb', '2048', '--']
    cp = subprocess.run(memcap + [str(d / 'canary.exe')], cwd=str(d), env=env, capture_output=True, text=True, errors='replace',
                        timeout=120)
    check('asan (negative): the canary\'s heap-buffer-overflow is reported (ASan active)',
          cp.returncode != 0 and 'heap-buffer-overflow' in cp.stdout + cp.stderr, (cp.stdout + cp.stderr)[-800:])
    good_run(memcap + [d / EXE, '--no-fill'], 'asan (--no-fill)', d, s / 'asan.out', env=env)
    rc, text = run(memcap + [d / 'addrspace_2gb.exe', '--no-fill'], s / 'asan_2gb.out', d, env)
    check('a process with 2 GB (not large address aware): under "Wine" no figure is given, "not known"',
          rc == 1 and {'1c', '1d'} <= set(fails(text)) and 'the address space left is not known' in text and
          'counted free 0 KB' in text and 'highest address 2047 MB' in text and 'AddressSanitizer' not in text,
          'exit %s; %s' % (rc, text[-1500:]))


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
        test_source()
        test_proxy_toolchain(s)
        if a.no_asan:
            print('note: the ASan run NOT made (--no-asan)')
        else:
            test_asan(s)
    finally:
        if 'd' in DESKS:
            DESKS['d'].close()
    bad = [n for n, ok in RESULTS if not ok]
    print('test_addrspace: %d/%d passed%s' % (len(RESULTS) - len(bad), len(RESULTS), ' (ASan NOT run)' if a.no_asan else ''))
    return 1 if bad else 0


if __name__ == '__main__':
    sys.exit(main())
