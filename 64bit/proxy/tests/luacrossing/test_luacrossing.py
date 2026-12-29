"""Ticket 5491: offline test of proxy/src/proxy_luacrossing.h, two pieces of the proxy's per-crossing bookkeeping of a
Lua call: the reply buffer (no heap string for a reply of up to 256 bytes) and the per-channel release queue (an empty
queue is seen without the Lua lock). luacrossing_unit.cpp; no Lua, no game.
Ticket 5501 adds PhaseWord (proxy_lua.cpp) with the ProxyLocal functions it calls (proxy_local.cpp IsCanonHandle,
EngineCalls, MirrorBegin, StillValid), compiled from the product's own text (copied into phaseword_*.inl under
--scratch): with nothing impure in flight PhaseWord takes no lock and counts no mirror miss; the word is unchanged.

    python -I proxy/tests/luacrossing/test_luacrossing.py --scratch <empty or new dir> [--no-asan] [-v]

Ticket 5906 adds the token index (TokenIndex, dropped at a map generation's end): -DTOKENINDEX_TODAY keeps it (as before).
1. today    built with -DLUACROSSING_TODAY -DTOKENINDEX_TODAY (as before 5491 and 5501: every reply a std::string, every flush under the
            lock, PhaseWord's null handle looked up under the lock): the failing-first arm. Passes only when the program
            FAILS exactly the checks marked [5491] and [5501] and passes the others.
2. proxy    5491's code, the proxy's toolchain (clang-cl -m32 in the VS 2008 environment, VC9 headers, /MT): every check
            passes.
3. asan     the same source under MSVC /fsanitize=address (x86), with a canary that must be caught (COMMON rule 9), run
            under shell/tools/memcap.py.
Exit code 0 when every check passes (a skipped part is a failure). Outputs only under --scratch. Python 3 standard
library only. Start it through perf/quietlock/quietlock.py run. Written 2026-12-11 (GPL-3.0-or-later).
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

INCS = [REPO / 'proxy' / 'src', REPO / 'proxy' / 'include', REPO / 'ipc' / 'include']
VCVARSALL = Path(r"C:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvarsall.bat")
SRC = HERE / 'luacrossing_unit.cpp'
RESULTS = []
VERBOSE = False


def check(name, ok, detail=''):
    RESULTS.append((name, bool(ok)))
    print(('ok   ' if ok else 'FAIL ') + name + (('  [' + detail + ']') if (detail and (VERBOSE or not ok)) else ''))
    return ok


def parse(out):
    m = re.search(r'luacrossing_unit: (\d+)/(\d+) checks passed', out)
    fails = [ln[5:].split('  -- ')[0] for ln in out.splitlines() if ln.startswith('FAIL ')]
    return m, fails


def show(out):
    for ln in out.splitlines():
        if ln.startswith('FAIL') or ln.startswith('info') or VERBOSE:
            print('    ' + ln)


def function_text(src, signature):
    """The product's text of one function: from the start of the line holding signature to its body's closing brace."""
    i = src.index(signature)
    if src.find(signature, i + 1) >= 0:
        raise ValueError('signature found twice: ' + signature)
    i = src.rfind('\n', 0, i) + 1
    k = src.index('{', i)
    depth = 0
    while True:
        c = src[k]
        if c == '{':
            depth += 1
        elif c == '}':
            depth -= 1
            if depth == 0:
                return src[i:k + 1] + '\n'
        k += 1


def write_inls(s):
    """Ticket 5501: phaseword_local.inl and phaseword_lua.inl under s, from proxy_local.cpp and proxy_lua.cpp."""
    local = (REPO / 'proxy' / 'src' / 'proxy_local.cpp').read_text(encoding='utf-8')
    lua = (REPO / 'proxy' / 'src' / 'proxy_lua.cpp').read_text(encoding='utf-8')
    parts = [function_text(local, sig) for sig in ('bool IsCanonHandle(vpipc::Handle h)', 'static LONG EngineCalls()',
                                                   'Token MirrorBegin(vpipc::Handle h)', 'bool StillValid(const Token& t)')]
    head = '// copied by test_luacrossing.py from proxy/src/%s (ticket 5501); do not edit\n'
    (s / 'phaseword_local.inl').write_text(head % 'proxy_local.cpp' + '\n'.join(parts), encoding='utf-8')
    (s / 'phaseword_lua.inl').write_text(head % 'proxy_lua.cpp' + function_text(lua, 'uint32_t PhaseWord()'),
                                         encoding='utf-8')


def build_clang(d, defines):
    d.mkdir(parents=True, exist_ok=True)
    exe = d / 'luacrossing_unit.exe'
    cp = tc.run_in_env('x86', [tc.CLANG, '-m32', '/MT', '/O2', '/EHsc', '-Wno-everything', '-fuse-ld=lld'] +
                       ['/D' + x for x in defines] + ['/I' + str(i) for i in INCS + [d.parent]] +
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
    exe, log = build_clang(s / 'today', ['LUACROSSING_TODAY', 'TOKENINDEX_TODAY'])
    if not check('today: built (clang-cl -m32, -DLUACROSSING_TODAY)', exe is not None, log):
        return
    rc, out = run(exe)
    show(out)
    m, fails = parse(out)
    marked = [f for f in fails if f.startswith('[5491]')]
    marked01 = [f for f in fails if f.startswith('[5501]')]
    marked06 = [f for f in fails if f.startswith('[5906]')]
    other = [f for f in fails if not f[:6] in ('[5491]', '[5501]', '[5906]')]
    check('today (failing first): the program fails (exit 1) with a summary line', rc == 1 and m is not None,
          'exit %d' % rc)
    check('today (failing first): every [5491] check fails (%d of 5): replies on the heap, empty flushes and token lookups under the lock' %
          len(marked), len(marked) == 5, '; '.join(fails))
    check('today (failing first): every [5501] check fails (%d of 3): PhaseWord locks and counts a miss for the null handle' %
          len(marked01), len(marked01) == 3, '; '.join(fails))
    check('today (failing first): every [5906] check fails (%d of 3): the token index keeps every ended generation' %
          len(marked06), len(marked06) == 3, '; '.join(fails))
    check('today (failing first): no other check fails', not other, '; '.join(other))


def test_proxy(s):
    exe, log = build_clang(s / 'proxy', [])
    if not check('proxy toolchain: built (clang-cl -m32, VC9 headers)', exe is not None, log):
        return
    rc, out = run(exe)
    show(out)
    m, fails = parse(out)
    check('proxy toolchain: %s' % (m.group(0) if m else 'no summary line (exit %d)' % rc),
          rc == 0 and m is not None and m.group(1) == m.group(2) and int(m.group(2)) >= 12, '; '.join(fails))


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
        ['/I' + str(i) for i in INCS + [s]]
    for exe, srcs, fl in (('canary.exe', [d / 'canary.cpp'], ['/nologo', '/Zi', '/Od', '/fsanitize=address']),
                          ('luacrossing_unit.exe', [SRC], flags)):
        cp = subprocess.run([cl] + fl + [str(x) for x in srcs] + ['/Fe' + str(d / exe), '/Fo' + str(d) + '\\',
                                                                  '/Fd' + str(d / (exe + '.pdb'))],
                            cwd=str(d), env=env, capture_output=True, text=True, errors='replace')
        if not check('asan: %s compiled with MSVC /fsanitize=address' % exe, cp.returncode == 0,
                     (cp.stdout + cp.stderr)[-2000:]):
            return
    rc, out = run(d / 'canary.exe', env=env, memcap=True)
    check('asan (negative): the canary\'s heap-buffer-overflow is reported (ASan active)',
          rc != 0 and 'heap-buffer-overflow' in out, out[-800:])
    rc, out = run(d / 'luacrossing_unit.exe', env=env, memcap=True)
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
    try:
        write_inls(s)
        copied = True
    except (OSError, ValueError) as e:
        copied = False
        print('    ' + str(e))
    if not check('PhaseWord and its ProxyLocal functions copied from proxy_lua.cpp and proxy_local.cpp (ticket 5501)', copied):
        return 1
    test_today(s)
    test_proxy(s)
    if a.no_asan:
        check('asan: skipped by --no-asan (a skipped part fails the run)', False)
    else:
        test_asan(s)
    bad = [n for n, ok in RESULTS if not ok]
    print('test_luacrossing: %d/%d passed' % (len(RESULTS) - len(bad), len(RESULTS)))
    return 1 if bad else 0


if __name__ == '__main__':
    sys.exit(main())
