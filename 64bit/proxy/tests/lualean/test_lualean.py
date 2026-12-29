"""Ticket 5605 (a copy of proxy/tests/mapanswer/test_mapanswer.py's frame): offline test of the lean crossing of a DLL Lua
call: the record proxy/include/vp_lualean.h (request and reply, every tag and kind, the refusals) and the proxy's
encoder proxy/src/proxy_lualean.h with the token store's lean type (proxy/src/proxy_luacrossing.h), lualean_test.cpp
against stock Lua 5.1.4 built from source (tools/x64-dll/lua51/fetch.py: the verified tarball of deps/third-party.lock,
never committed). Nothing is played; no game is started.

    python -I proxy/tests/lualean/test_lualean.py --scratch <empty or new dir> [--no-asan] [--timing] [-v]

1. proxy    the proxy's toolchain (clang-cl -m32 in the VS 2008 environment, VC9 headers, /MT): every check passes;
            with --timing the encoder's ns per call against a model of the general codec (offline, indicative only).
2. x64      the same sources with clang-cl -m64 (the server reads the same record): every check passes.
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
MIN_CHECKS = 60


def check(name, ok, detail=''):
    RESULTS.append((name, bool(ok)))
    print(('ok   ' if ok else 'FAIL ') + name + (('  [' + detail + ']') if (detail and (VERBOSE or not ok)) else ''))
    return ok


def sources(lua_src):
    return [HERE / 'lualean_test.cpp', REPO / 'ipc' / 'src' / 'marshal.cpp'] + \
        sorted(p for p in lua_src.glob('*.c') if p.name not in LUA_SKIP)


def parse(out):
    m = re.search(r'lualean_test: (\d+)/(\d+) checks passed', out)
    fails = [ln[5:].split('  -- ')[0] for ln in out.splitlines() if ln.startswith('FAIL ')]
    return m, fails


def show(out):
    for ln in out.splitlines():
        if ln.startswith('FAIL') or ln.startswith('info') or VERBOSE:
            print('    ' + ln)


def build_clang(d, lua_src, arch):
    d.mkdir(parents=True, exist_ok=True)
    exe = d / 'lualean_test.exe'
    cp = tc.run_in_env(arch, [tc.CLANG, '-m32' if arch == 'x86' else '-m64', '/MT', '/O2', '/EHsc', '-Wno-everything',
                              '-fuse-ld=lld'] + ['/I' + str(i) for i in INCS] + ['/I' + str(lua_src)] +
                       [str(x) for x in sources(lua_src)] + ['/Fe' + str(exe)], cwd=str(d))
    ok = cp.returncode == 0 and exe.exists()
    return exe if ok else None, (cp.stdout + cp.stderr)[-3000:]


def run(exe, args=(), env=None, memcap=False):
    argv = [str(exe)] + (['-v'] if VERBOSE else []) + list(args)
    if memcap:
        argv = [sys.executable, '-I', str(REPO / 'shell' / 'tools' / 'memcap.py'), '--mb', '2048', '--'] + argv
    cp = subprocess.run(argv, capture_output=True, text=True, errors='replace', cwd=str(Path(exe).parent), env=env,
                        timeout=600)
    return cp.returncode, cp.stdout + cp.stderr


def test_clang(s, lua_src, arch, timing):
    label = 'proxy toolchain' if arch == 'x86' else 'x64'
    exe, log = build_clang(s / ('proxy' if arch == 'x86' else 'x64'), lua_src, arch)
    if not check('%s: built (clang-cl %s)' % (label, '-m32, VC9 headers' if arch == 'x86' else '-m64'), exe is not None,
                 log):
        return
    rc, out = run(exe, ['-t'] if timing else [])
    show(out)
    m, fails = parse(out)
    check('%s: %s' % (label, m.group(0) if m else 'no summary line (exit %d)' % rc),
          rc == 0 and m is not None and m.group(1) == m.group(2) and int(m.group(2)) >= MIN_CHECKS, '; '.join(fails))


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
                          ('lualean_test.exe', sources(lua_src), flags)):
        cp = subprocess.run([cl] + fl + [str(x) for x in srcs] + ['/Fe' + str(d / exe), '/Fo' + str(d) + '\\',
                                                                  '/Fd' + str(d / (exe + '.pdb'))],
                            cwd=str(d), env=env, capture_output=True, text=True, errors='replace')
        if not check('asan: %s compiled with MSVC /fsanitize=address' % exe, cp.returncode == 0,
                     (cp.stdout + cp.stderr)[-2000:]):
            return
    rc, out = run(d / 'canary.exe', env=env, memcap=True)
    check('asan (negative): the canary\'s heap-buffer-overflow is reported (ASan active)',
          rc != 0 and 'heap-buffer-overflow' in out, out[-800:])
    rc, out = run(d / 'lualean_test.exe', env=env, memcap=True)
    show(out)
    m, fails = parse(out)
    check('asan: %s' % (m.group(0) if m else 'no summary line (exit %d)' % rc),
          rc == 0 and m is not None and m.group(1) == m.group(2) and 'AddressSanitizer' not in out, out[-2000:])


def main():
    global VERBOSE
    ap = argparse.ArgumentParser(description=__doc__.split('\n\n')[0])
    ap.add_argument('--scratch', required=True, type=Path)
    ap.add_argument('--no-asan', action='store_true', help='leave out the ASan part (the run then FAILS: skipped counts as failed)')
    ap.add_argument('--timing', action='store_true', help='print the offline encoder timing (indicative only)')
    ap.add_argument('--lua-tarball', default=None, help='an explicit Lua 5.1.4 tarball (else fetch.py finds it)')
    ap.add_argument('-v', action='store_true')
    a = ap.parse_args()
    VERBOSE = a.v
    s = a.scratch.resolve()
    s.mkdir(parents=True, exist_ok=True)
    lua_src = Path(fetch.ensure_lua(s / 'lua', tarball=a.lua_tarball))
    check('lua 5.1.4 source unpacked (%s)' % lua_src, (lua_src / 'lapi.c').exists())
    test_clang(s, lua_src, 'x86', a.timing)
    test_clang(s, lua_src, 'x64', False)
    if a.no_asan:
        check('asan: skipped by --no-asan (a skipped part fails the run)', False)
    else:
        test_asan(s, lua_src)
    bad = [n for n, ok in RESULTS if not ok]
    print('test_lualean: %d/%d passed' % (len(RESULTS) - len(bad), len(RESULTS)))
    return 1 if bad else 0


if __name__ == '__main__':
    sys.exit(main())
