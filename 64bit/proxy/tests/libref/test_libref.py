"""Ticket 5482: offline test of proxy/src/proxy_libref.h: a library table that RegisterScriptLibraries recorded (Map,
Game, Players, ...) crosses to the server as vp_wire.h kLLib(name), not by value; type tables, instance tables and
plain tables go as before. libref_test.cpp against stock Lua 5.1.4 built from source (tools/x64-dll/lua51/fetch.py: the
verified tarball of deps/third-party.lock, never committed). Nothing is played; no game is started.

    python -I proxy/tests/libref/test_libref.py --scratch <empty or new dir> [--no-asan] [-v]

1. today    built with -DLIBREF_TODAY (the encoder as before 5482, no ProxyLibRef::Encode step): the failing-first arm.
            Passes only when the program FAILS exactly the checks marked [5482] (the colon call's Map goes by value)
            and passes every other check.
2. proxy    5482's encoder, the proxy's toolchain (clang-cl -m32 in the VS 2008 environment, VC9 headers, /MT): every
            check passes.
3. asan     the same sources under MSVC /fsanitize=address (x86), with a canary that must be caught (COMMON rule 9), run
            under shell/tools/memcap.py.
Exit code 0 when every check passes (a skipped part is a failure). Outputs only under --scratch. Python 3 standard
library only. Start it through perf/quietlock/quietlock.py run.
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

INCS = [REPO / 'proxy' / 'src', REPO / 'proxy' / 'include', REPO / 'ipc' / 'include']
VCVARSALL = Path(r"C:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvarsall.bat")
LUA_SKIP = {'lua.c', 'luac.c', 'print.c'}
RESULTS = []
VERBOSE = False


def check(name, ok, detail=''):
    RESULTS.append((name, bool(ok)))
    print(('ok   ' if ok else 'FAIL ') + name + (('  [' + detail + ']') if (detail and (VERBOSE or not ok)) else ''))
    return ok


def sources(lua_src):
    return [HERE / 'libref_test.cpp', REPO / 'ipc' / 'src' / 'marshal.cpp'] + \
        sorted(p for p in lua_src.glob('*.c') if p.name not in LUA_SKIP)


def parse(out):
    m = re.search(r'libref_test: (\d+)/(\d+) checks passed', out)
    fails = [ln[5:].split('  -- ')[0] for ln in out.splitlines() if ln.startswith('FAIL ')]
    return m, fails


def show(out):
    for ln in out.splitlines():
        if ln.startswith('FAIL') or ln.startswith('info') or VERBOSE:
            print('    ' + ln)


def build_clang(d, lua_src, defines):
    d.mkdir(parents=True, exist_ok=True)
    exe = d / 'libref_test.exe'
    cp = tc.run_in_env('x86', [tc.CLANG, '-m32', '/MT', '/O2', '/EHsc', '-Wno-everything', '-fuse-ld=lld'] +
                       ['/D' + x for x in defines] + ['/I' + str(i) for i in INCS] + ['/I' + str(lua_src)] +
                       [str(x) for x in sources(lua_src)] + ['/Fe' + str(exe)], cwd=str(d))
    ok = cp.returncode == 0 and exe.exists()
    return exe if ok else None, (cp.stdout + cp.stderr)[-3000:]


def run(exe, env=None, memcap=False):
    argv = [str(exe)] + (['-v'] if VERBOSE else [])
    if memcap:
        argv = [sys.executable, '-I', str(REPO / 'shell' / 'tools' / 'memcap.py'), '--mb', '2048', '--'] + argv
    cp = subprocess.run(argv, capture_output=True, text=True, errors='replace', cwd=str(Path(exe).parent), env=env,
                        timeout=300)
    return cp.returncode, cp.stdout + cp.stderr


def test_today(s, lua_src):
    exe, log = build_clang(s / 'today', lua_src, ['LIBREF_TODAY'])
    if not check('today: built (clang-cl -m32, -DLIBREF_TODAY)', exe is not None, log):
        return
    rc, out = run(exe)
    show(out)
    m, fails = parse(out)
    marked = [f for f in fails if f.startswith('[5482]')]
    other = [f for f in fails if not f.startswith('[5482]')]
    check('today (failing first): the program fails (exit 1) with a summary line', rc == 1 and m is not None,
          'exit %d' % rc)
    check('today (failing first): every [5482] check fails (%d of them): the colon call\'s Map goes by value' %
          len(marked), len(marked) >= 6 and 'kLTable' not in ''.join(other), '; '.join(fails))
    check('today (failing first): no other check fails', not other, '; '.join(other))
    mm = re.search(r'info \[today[^\]]*\] Map:IsWrapX\(\) arguments: (\d+) bytes, first tag (\d+)', out)
    check('today (failing first): Map:IsWrapX()\'s arguments are a kLTable of more than 1 KB (%s bytes)' %
          (mm.group(1) if mm else '?'), mm is not None and int(mm.group(2)) == 5 and int(mm.group(1)) > 1024)


def test_proxy(s, lua_src):
    exe, log = build_clang(s / 'proxy', lua_src, [])
    if not check('proxy toolchain: built (clang-cl -m32, VC9 headers)', exe is not None, log):
        return
    rc, out = run(exe)
    show(out)
    m, fails = parse(out)
    check('proxy toolchain: %s' % (m.group(0) if m else 'no summary line (exit %d)' % rc),
          rc == 0 and m is not None and m.group(1) == m.group(2) and int(m.group(2)) >= 30, '; '.join(fails))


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
                          ('libref_test.exe', sources(lua_src), flags)):
        cp = subprocess.run([cl] + fl + [str(x) for x in srcs] + ['/Fe' + str(d / exe), '/Fo' + str(d) + '\\',
                                                                  '/Fd' + str(d / (exe + '.pdb'))],
                            cwd=str(d), env=env, capture_output=True, text=True, errors='replace')
        if not check('asan: %s compiled with MSVC /fsanitize=address' % exe, cp.returncode == 0,
                     (cp.stdout + cp.stderr)[-2000:]):
            return
    rc, out = run(d / 'canary.exe', env=env, memcap=True)
    check('asan (negative): the canary\'s heap-buffer-overflow is reported (ASan active)',
          rc != 0 and 'heap-buffer-overflow' in out, out[-800:])
    rc, out = run(d / 'libref_test.exe', env=env, memcap=True)
    show(out)
    m, fails = parse(out)
    check('asan: %s' % (m.group(0) if m else 'no summary line (exit %d)' % rc),
          rc == 0 and m is not None and m.group(1) == m.group(2) and 'AddressSanitizer' not in out, out[-2000:])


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
    print('test_libref: %d/%d passed' % (len(RESULTS) - len(bad), len(RESULTS)))
    return 1 if bad else 0


if __name__ == '__main__':
    sys.exit(main())
