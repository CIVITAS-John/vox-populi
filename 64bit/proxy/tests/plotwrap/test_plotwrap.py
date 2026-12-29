"""Ticket 5873: offline test of proxy/src/proxy_plotwrap.h, the plot block's wrapper ledger (proxy_local.cpp): a plot
wrapper is given back when its plot generation has ended and nobody holds it, a thread pool's plot wrappers likewise, and
the ended generations' plot handles leave the canonical set. plotwrap_test.cpp simulates ten loads of a session; no game.

    python -I proxy/tests/plotwrap/test_plotwrap.py --scratch <empty or new dir> [--no-asan] [-v]

0. source   proxy_local.cpp uses the ledger where 5873 put it (PlotClearLocked, the release, the attach and the thread
            pool), and nothing of the old never-freed table is left.
1. today    built with -DPLOTWRAP_TODAY (the behaviour before 5873: nothing given back): the failing-first arm. Passes only
            when the program FAILS exactly the checks marked [5873] and passes the others.
            today 5913: built with -DPLOTWRAP_5913_TODAY (the ledger's own copy of the generation, before ticket 5913):
            the same rule for the checks marked [5913].
2. proxy    the product's header, the proxy's toolchain (clang-cl -m32 in the VS 2008 environment, VC9 headers, /MT):
            every check passes.
3. asan     the same source under MSVC /fsanitize=address (x86), with a canary that must be caught (COMMON rule 9), run
            under shell/tools/memcap.py.
Exit code 0 when every check passes (a skipped part is a failure). Outputs only under --scratch. Python 3 standard
library only. Start it through perf/quietlock/quietlock.py run. Own code (GPL-3.0-or-later), impl-5873, 2026-12-21,
after proxy/tests/luacrossing/test_luacrossing.py.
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

INCS = [REPO / 'proxy' / 'src']
VCVARSALL = Path(r"C:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvarsall.bat")
SRC = HERE / 'plotwrap_test.cpp'
MARK = '[5873]'
RESULTS = []
VERBOSE = False


def check(name, ok, detail=''):
    RESULTS.append((name, bool(ok)))
    print(('ok   ' if ok else 'FAIL ') + name + (('  [' + detail + ']') if (detail and (VERBOSE or not ok)) else ''))
    return ok


def parse(out):
    m = re.search(r'plotwrap_test: (\d+)/(\d+) checks passed', out)
    fails = [ln[5:].split('  -- ')[0] for ln in out.splitlines() if ln.startswith('FAIL ')]
    return m, fails


def show(out):
    for ln in out.splitlines():
        if ln.startswith('FAIL') or VERBOSE:
            print('    ' + ln)


def test_source():
    """The product's use of the ledger, read from proxy_local.cpp's text (the glue the unit program cannot run)."""
    s = (REPO / 'proxy' / 'src' / 'proxy_local.cpp').read_text(encoding='utf-8')
    for what, needle in (('includes proxy_plotwrap.h', '#include "proxy_plotwrap.h"'),
                         ('PlotClearLocked ends the generation in the ledger', 'g_plotLedger.TakeEnded(g_plotGen, freeMe, forget)'),
                         ('PlotClearLocked takes the ended handles out of g_canonHandles', 'g_canonHandles.erase(forget[i])'),
                         ('the release goes through the ledger', 'return g_plotLedger.Release(p, g_plotGen, freeMe);'),
                         ('a late release deletes after the lock', 'if (plotFree) FreePlotWrapper(plotFree);'),
                         ('the attach path records the generation of its handle', 'g_plotLedger.Make(p, hGen)'),
                         ('PlotFill notes each new canonical plot handle', 'g_plotLedger.NoteHandle(a[i].h.type, a[i].h.id)'),
                         ('the thread pool gives back its plot wrappers', 'ProxyPlotWrap::TakeThreadFree(tl.freeByHandle, IsPlotType(), freeMe)'),
                         ('a freed wrapper leaves ProxyRt\'s table', 'ProxyRt::ForgetWrapper(i);'),
                         ('5906: Answer sweeps the canonical pool once a generation',
                          'ProxyPlotWrap::CanonPoolDue(t_canonPoolGen, g_canonGen)'),
                         ('5906: the sweep takes the non-plot free wrappers with their types',
                          'ProxyPlotWrap::TakeThreadFreeTyped(tl.freeByHandle, IsNotPlotType(), freeMe)'),
                         ('5906: each is deleted by its own kind', 'VpProxyDeleteWrapper(freeMe[i].first, freeMe[i].second)'),
                         ('5913: the attach refuses a wrapper of an ended generation',
                          'ProxyPlotWrap::MayAttach(hGen, g_plotGen)'),
                         ('both generation calls delete after the lock', None)):
        if needle is None:
            ok = len(re.findall(r'\}\s*FreePlotWrappers\(freeMe\);\s*PlotEndLine\("(?:before|after)"', s)) == 2
        else:
            ok = needle in s
        check('source: proxy_local.cpp ' + what, ok)
    check('source: the never-freed table g_plotWraps is gone', 'g_plotWraps' not in s)


def build_clang(d, defines):
    d.mkdir(parents=True, exist_ok=True)
    exe = d / 'plotwrap_test.exe'
    cp = tc.run_in_env('x86', [tc.CLANG, '-m32', '/MT', '/O2', '/EHsc', '-Wno-everything', '-fuse-ld=lld'] +
                       ['/D' + x for x in defines] + ['/I' + str(i) for i in INCS] +
                       [str(SRC), '/Fe' + str(exe)], cwd=str(d))
    ok = cp.returncode == 0 and exe.exists()
    return exe if ok else None, (cp.stdout + cp.stderr)[-3000:]


def run(exe, env=None, memcap=False):
    argv = [str(exe)] + (['-v'] if VERBOSE else [])
    if memcap:
        argv = [sys.executable, '-I', str(REPO / 'shell' / 'tools' / 'memcap.py'), '--mb', '2048', '--'] + argv
    cp = subprocess.run(argv, capture_output=True, text=True, errors='replace', cwd=str(Path(exe).parent), env=env,
                        timeout=300)
    return cp.returncode, cp.stdout + cp.stderr


def test_today(s):
    exe, log = build_clang(s / 'today', ['PLOTWRAP_TODAY'])
    if not check('today: built (clang-cl -m32, -DPLOTWRAP_TODAY)', exe is not None, log):
        return
    rc, out = run(exe)
    show(out)
    m, fails = parse(out)
    marked = [f for f in fails if f.startswith(MARK)]
    other = [f for f in fails if not f.startswith(MARK)]
    n_marked = len(set(re.findall(r'Check\("(\[5873\][^"]*)"', SRC.read_text(encoding='utf-8'))))  # unique names
    check('today (failing first): the program fails (exit 1) with a summary line', rc == 1 and m is not None, 'exit %d' % rc)
    check('today (failing first): every %s check fails (%d of %d): nothing given back' % (MARK, len(marked), n_marked),
          len(marked) == n_marked and n_marked >= 9, '; '.join(fails))
    check('today (failing first): no other check fails', not other, '; '.join(other))


def test_today_canon(s):
    """Ticket 5906: the canonical objects' thread pool before the ticket (-DCANONPOOL_TODAY: nothing given back)."""
    exe, log = build_clang(s / 'today-canon', ['CANONPOOL_TODAY'])
    if not check('today 5906: built (clang-cl -m32, -DCANONPOOL_TODAY)', exe is not None, log):
        return
    rc, out = run(exe)
    show(out)
    m, fails = parse(out)
    marked = [f for f in fails if f.startswith('[5906]')]
    other = [f for f in fails if not f.startswith('[5906]')]
    n_marked = len(set(re.findall(r'Check\("(\[5906\][^"]*)"', SRC.read_text(encoding='utf-8'))))
    check('today 5906 (failing first): the program fails (exit 1) with a summary line', rc == 1 and m is not None, 'exit %d' % rc)
    check('today 5906 (failing first): every [5906] check fails (%d of %d): the canonical pool kept for good' % (len(marked), n_marked),
          len(marked) == n_marked and n_marked >= 2, '; '.join(fails))
    check('today 5906 (failing first): no other check fails', not other, '; '.join(other))


def test_today_5913(s):
    """Ticket 5913: the ledger's own copy of the generation (-DPLOTWRAP_5913_TODAY)."""
    exe, log = build_clang(s / 'today5913', ['PLOTWRAP_5913_TODAY'])
    if not check('today 5913: built (clang-cl -m32, -DPLOTWRAP_5913_TODAY)', exe is not None, log):
        return
    rc, out = run(exe)
    show(out)
    m, fails = parse(out)
    names = set(re.findall(r'"(\[5913\][^"]*)"', SRC.read_text(encoding='utf-8')))
    check('today 5913 (failing first): exit 1 with a summary line; exactly the [5913] checks fail (%d of %d)' % (len(fails), len(names)),
          rc == 1 and m is not None and set(fails) == names and len(names) >= 3, 'exit %d; %s' % (rc, '; '.join(fails)))


def test_proxy(s):
    exe, log = build_clang(s / 'proxy', [])
    if not check('proxy toolchain: built (clang-cl -m32, VC9 headers)', exe is not None, log):
        return
    rc, out = run(exe)
    show(out)
    m, fails = parse(out)
    check('proxy toolchain: %s' % (m.group(0) if m else 'no summary line (exit %d)' % rc),
          rc == 0 and m is not None and m.group(1) == m.group(2) and int(m.group(2)) >= 16, '; '.join(fails))


def vcvars_env(arch):
    out = subprocess.run('call "%s" %s >nul && set' % (VCVARSALL, arch), shell=True, capture_output=True, text=True,
                         env=dict(os.environ, VSCMD_SKIP_SENDTELEMETRY='1'))
    if out.returncode:
        return None
    env = {}
    for line in out.stdout.splitlines():
        k, sep, v = line.partition('=')
        if sep and k:
            env[k] = v
    return env


def test_asan(s):
    env = vcvars_env('x86')
    if not check('asan: vcvarsall x86', env is not None):
        return
    cl = shutil.which('cl', path=env.get('PATH', env.get('Path', '')))
    if not check('asan: cl.exe found', cl is not None):
        return
    d = s / 'asan'
    d.mkdir(parents=True, exist_ok=True)
    (d / 'canary.cpp').write_text('#include <stdio.h>\n#include <stdlib.h>\nint main() { char* volatile p = (char*)malloc(16);'
                                  ' p[16] = 1; printf("canary NOT caught\\n"); free(p); return 0; }\n', encoding='ascii')
    flags = ['/nologo', '/EHsc', '/W3', '/Zi', '/Oy-', '/fsanitize=address', '/D_CRT_SECURE_NO_WARNINGS'] + \
        ['/I' + str(i) for i in INCS]
    for exe, srcs, fl in (('canary.exe', [d / 'canary.cpp'], ['/nologo', '/Zi', '/Od', '/fsanitize=address']),
                          ('plotwrap_test.exe', [SRC], flags)):
        cp = subprocess.run([cl] + fl + [str(x) for x in srcs] + ['/Fe' + str(d / exe), '/Fo' + str(d) + '\\',
                                                                  '/Fd' + str(d / (exe + '.pdb'))],
                            cwd=str(d), env=env, capture_output=True, text=True, errors='replace')
        if not check('asan: %s compiled with MSVC /fsanitize=address' % exe, cp.returncode == 0,
                     (cp.stdout + cp.stderr)[-2000:]):
            return
    rc, out = run(d / 'canary.exe', env=env, memcap=True)
    check('asan (negative): the canary\'s heap-buffer-overflow is reported (ASan active)',
          rc != 0 and 'heap-buffer-overflow' in out, out[-800:])
    rc, out = run(d / 'plotwrap_test.exe', env=env, memcap=True)
    show(out)
    m, fails = parse(out)
    check('asan: %s' % (m.group(0) if m else 'no summary line (exit %d)' % rc),
          rc == 0 and m is not None and m.group(1) == m.group(2) and 'AddressSanitizer' not in out, out[-2000:])


def main():
    global VERBOSE
    ap = argparse.ArgumentParser(description=__doc__.split('\n\n')[0])
    ap.add_argument('--scratch', required=True, type=Path)
    ap.add_argument('--no-asan', action='store_true', help='leave out the ASan part (the run then FAILS: skipped counts as failed)')
    ap.add_argument('-v', action='store_true')
    a = ap.parse_args()
    VERBOSE = a.v
    s = a.scratch.resolve()
    s.mkdir(parents=True, exist_ok=True)
    test_source()
    test_today(s)
    test_today_canon(s)
    test_today_5913(s)
    test_proxy(s)
    if a.no_asan:
        check('asan: left out by --no-asan (a skipped part fails the run)', False)
    else:
        test_asan(s)
    bad = [n for n, ok in RESULTS if not ok]
    print('test_plotwrap: %d/%d passed' % (len(RESULTS) - len(bad), len(RESULTS)))
    return 1 if bad else 0


if __name__ == '__main__':
    sys.exit(main())
