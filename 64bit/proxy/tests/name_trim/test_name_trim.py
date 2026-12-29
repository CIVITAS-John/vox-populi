"""Ticket 5860: offline test of proxy/src/proxy_name_trim.cpp: a World Congress or religion name over 127 bytes is cut on a
whole character before the game's send sees it (known-crash-causes.md K88). name_trim_test.cpp against stock Lua 5.1.4 built
from source (tools/x64-dll/lua51/fetch.py: the verified tarball of deps/third-party.lock, never committed), with a stand-in
for the game's Lua VM and its sends. Nothing is played; no game is started.

    python -I proxy/tests/name_trim/test_name_trim.py --scratch <empty or new dir> [--no-asan] [-v]

1. today    built with -DNAME_TRIM_TODAY (nothing installed, the game as it is): the failing-first arm. Passes only when
            every check marked [5860] FAILS there and every other check passes.
2. proxy    the trim, the proxy's toolchain (clang-cl -m32 in the VS 2008 environment, VC9 headers, /MT): every check passes.
3. asan     the same sources under MSVC /fsanitize=address (x86), with a canary that must be caught (COMMON rule 9), run
            under shell/tools/memcap.py.
Exit code 0 when every check passes (a skipped part is a failure). Outputs only under --scratch. Python 3 standard library
only. Start it through perf/quietlock/quietlock.py run.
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
sys.path.insert(0, str(REPO / 'tools' / 'x64-dll' / 'lua51'))
import toolchain as tc  # noqa: E402
import fetch  # noqa: E402

INCS = [REPO / 'proxy' / 'src']
VCVARSALL = Path(r"C:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvarsall.bat")
LUA_SKIP = {'lua.c', 'luac.c', 'print.c'}
RESULTS = []
VERBOSE = False


def check(name, ok, detail=''):
    RESULTS.append((name, bool(ok)))
    print(('ok   ' if ok else 'FAIL ') + name + (('  [' + detail + ']') if (detail and (VERBOSE or not ok)) else ''))
    return ok


def sources(lua_src):
    return [HERE / 'name_trim_test.cpp', REPO / 'proxy' / 'src' / 'proxy_name_trim.cpp'] + \
        sorted(p for p in lua_src.glob('*.c') if p.name not in LUA_SKIP)


def names(out, word):
    return [ln[5:].split('  -- ')[0] for ln in out.splitlines() if ln.startswith(word)]


def show(out):
    for ln in out.splitlines():
        if ln.startswith('FAIL') or ln.startswith('info') or VERBOSE:
            print('    ' + ln)


def build_clang(d, lua_src, defines):
    d.mkdir(parents=True, exist_ok=True)
    exe = d / 'name_trim_test.exe'
    cp = tc.run_in_env('x86', [tc.CLANG, '-m32', '/MT', '/O2', '/EHsc', '-Wno-everything', '-fuse-ld=lld'] +
                       ['/D' + x for x in defines] + ['/I' + str(i) for i in INCS] + ['/I' + str(lua_src)] +
                       [str(x) for x in sources(lua_src)] + ['/Fe' + str(exe)], cwd=str(d))
    ok = cp.returncode == 0 and exe.exists()
    return exe if ok else None, (cp.stdout + cp.stderr)[-3000:]


def run(exe, env=None, memcap=False):
    argv = [str(exe), '-v']
    if memcap:
        argv = [sys.executable, '-I', str(REPO / 'shell' / 'tools' / 'memcap.py'), '--mb', '2048', '--'] + argv
    cp = subprocess.run(argv, capture_output=True, text=True, errors='replace', cwd=str(Path(exe).parent), env=env,
                        timeout=300)
    out = cp.stdout + cp.stderr
    return cp.returncode, out, re.search(r'name_trim_test: (\d+)/(\d+) checks passed', out)


def test_today(s, lua_src):
    exe, log = build_clang(s / 'today', lua_src, ['NAME_TRIM_TODAY'])
    if not check('today: built (clang-cl -m32, -DNAME_TRIM_TODAY)', exe is not None, log):
        return
    rc, out, m = run(exe)
    fails, oks = names(out, 'FAIL '), names(out, 'ok   ')
    check('today (failing first): the program fails (exit 1) with a summary line', rc == 1 and m is not None, 'exit %d' % rc)
    marked = [f for f in fails if f.startswith('[5860]')]
    passed = [f for f in oks if f.startswith('[5860]')]
    check('today (failing first): every [5860] check fails (%d of them): the long name reaches the send' % len(marked),
          len(marked) >= 30 and not passed, 'passed: ' + '; '.join(passed))
    other = [f for f in fails if not f.startswith('[5860]')]
    check('today (failing first): no other check fails (%d pass)' % len(oks), not other and len(oks) >= 20, '; '.join(other))


def full(label, rc, out, m):
    show(out)
    check('%s: %s' % (label, m.group(0) if m else 'no summary line (exit %d)' % rc),
          rc == 0 and m is not None and m.group(1) == m.group(2) and int(m.group(2)) >= 80 and 'AddressSanitizer' not in out,
          '; '.join(names(out, 'FAIL ')) or out[-2000:])


def test_proxy(s, lua_src):
    exe, log = build_clang(s / 'proxy', lua_src, [])
    if check('proxy toolchain: built (clang-cl -m32, VC9 headers)', exe is not None, log):
        full('proxy toolchain', *run(exe))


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


def test_asan(s, lua_src):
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
        ['/I' + str(i) for i in INCS] + ['/I' + str(lua_src)]
    for exe, srcs, fl in (('canary.exe', [d / 'canary.cpp'], ['/nologo', '/Zi', '/Od', '/fsanitize=address']),
                          ('name_trim_test.exe', sources(lua_src), flags)):
        cp = subprocess.run([cl] + fl + [str(x) for x in srcs] + ['/Fe' + str(d / exe), '/Fo' + str(d) + '\\',
                                                                  '/Fd' + str(d / (exe + '.pdb'))],
                            cwd=str(d), env=env, capture_output=True, text=True, errors='replace')
        if not check('asan: %s compiled with MSVC /fsanitize=address' % exe, cp.returncode == 0,
                     (cp.stdout + cp.stderr)[-2000:]):
            return
    rc, out, _ = run(d / 'canary.exe', env=env, memcap=True)
    check('asan (negative): the canary\'s heap-buffer-overflow is reported (ASan active)',
          rc != 0 and 'heap-buffer-overflow' in out, out[-800:])
    full('asan', *run(d / 'name_trim_test.exe', env=env, memcap=True))


def main():
    global VERBOSE
    ap = argparse.ArgumentParser(description=__doc__.split('\n\n')[0])
    ap.add_argument('--scratch', required=True, type=Path)
    ap.add_argument('--no-asan', action='store_true', help='leave out the ASan part (the run then FAILS: skipped counts as failed)')
    ap.add_argument('--lua-tarball', default=None, help='an explicit Lua 5.1.4 tarball (else fetch.py finds it)')
    ap.add_argument('-v', action='store_true')
    a = ap.parse_args()
    VERBOSE = a.v
    s = a.scratch.resolve()
    s.mkdir(parents=True, exist_ok=True)
    lua_src = Path(fetch.ensure_lua(s / 'lua', tarball=a.lua_tarball))
    check('lua 5.1.4 source unpacked (%s)' % lua_src, (lua_src / 'lapi.c').exists())
    test_today(s, lua_src)
    test_proxy(s, lua_src)
    if a.no_asan:
        check('asan: skipped by --no-asan (a skipped part fails the run)', False)
    else:
        test_asan(s, lua_src)
    bad = [n for n, ok in RESULTS if not ok]
    print('test_name_trim: %d/%d passed' % (len(RESULTS) - len(bad), len(RESULTS)))
    return 1 if bad else 0


if __name__ == '__main__':
    sys.exit(main())
