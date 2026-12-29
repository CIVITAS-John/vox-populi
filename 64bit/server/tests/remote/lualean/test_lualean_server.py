"""Ticket 5605 (fork #90): offline test of the server's half of the lean crossing kRt_LuaCallLean
(server/src/remote/srv_lua_lean.h, proxy/include/vp_lualean.h; research/03-dll-engine-boundary/ipc-design-and-measurements.md
8.7). lean_unit.cpp + server/src/remote/srv_lua_result.cpp + ipc/src/marshal.cpp against stock Lua 5.1.4 built from
source (tools/x64-dll/lua51/fetch.py: the verified tarball of deps/third-party.lock, never committed), x64. Nothing is
played; no game is started.

    python -I -X utf8 server/tests/remote/lualean/test_lualean_server.py --scratch <empty or new dir> [--no-asan] [-v]

What lean_unit checks (each pair is one fake DLL function called with one argument set, once as kRt_LuaCall carries it
and once as kRt_LuaCallLean does, through the product's PushSlots and CallAndReply with a stand-in host):
  type names   SrvLuaLean::TypeName: one std::string per listed type for the process; index 0 / past the list empty
  refusals     vpll::GetRequest: every size, reserved bit, count, phase, tag, type and pointer fault refused (negative)
  pairs        13 functions x 12 argument sets: the same arguments seen both ways (count with trailing nils, types,
               value bits, instance identity); the lean reply is the scalar kind of kRt_LuaCall's RETURN or kRpGeneral
               followed by that RETURN byte for byte; the design's kind per function; stack, flush, error, refusal and
               stale-check counts the same
  specific     the error text (negative), numbers (-0's sign), a stale instance first or last (negative: not called, one
               nil), a result over 5469's bound (negative: a named Lua error, the same bytes)
  push         no allocation per call for an instance slot; the name is the process's string
What stays covered only by the live checks: srv_remote_lua.cpp HandleLuaCallLean's own lines (the callee through
PushCalleeFid, LuaCallScope, LuaStatAdd's lean column, DispatchFail on a refused request) and srv_rt.cpp OnCall's
dispatch; the real DecodeMaster / PushInstance, StaleArgs, GameFolderPCall, LuaPCall, FlushReleases and EncodeValue.

1. server   clang-cl x64 (the server's compiler): every check passes.
2. asan     the same sources under MSVC /fsanitize=address (x64), with a canary that must be caught (COMMON rule 9), run
            under shell/tools/memcap.py.
Exit code 0 when every check passes (a skipped part is a failure). Outputs only under --scratch. Python 3 standard
library only. Start it through perf/quietlock/quietlock.py run. Own code, w2-5605, 2026-12-15 (GPL-3.0-or-later).
"""
import argparse
import os
import re
import shutil
import subprocess
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
REPO = HERE.parents[3]
sys.path.insert(0, str(REPO / 'proxy' / 'gen'))
sys.path.insert(0, str(REPO / 'tools' / 'x64-dll' / 'lua51'))
import toolchain as tc  # noqa: E402
import fetch  # noqa: E402

INCS = [REPO / 'server' / 'src' / 'remote', REPO / 'proxy' / 'include', REPO / 'ipc' / 'include']
VCVARSALL = Path(r"C:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvarsall.bat")
LUA_SKIP = {'lua.c', 'luac.c', 'print.c'}
MIN_CHECKS = 40
RESULTS = []
VERBOSE = False


def check(name, ok, detail=''):
    RESULTS.append((name, bool(ok)))
    print(('ok   ' if ok else 'FAIL ') + name + (('  [' + detail + ']') if (detail and (VERBOSE or not ok)) else ''))
    return ok


def sources(lua_src):
    return [HERE / 'lean_unit.cpp', REPO / 'server' / 'src' / 'remote' / 'srv_lua_result.cpp',
            REPO / 'ipc' / 'src' / 'marshal.cpp'] + sorted(p for p in lua_src.glob('*.c') if p.name not in LUA_SKIP)


def parse(out):
    return re.search(r'lean_unit: (\d+)/(\d+) checks passed', out)


def show(out):
    for ln in out.splitlines():
        if ln.startswith('FAIL') or VERBOSE:
            print('    ' + ln)


def run(exe, env=None, memcap=False):
    argv = [str(exe)] + (['-v'] if VERBOSE else [])
    if memcap:
        argv = [sys.executable, '-I', str(REPO / 'shell' / 'tools' / 'memcap.py'), '--mb', '2048', '--'] + argv
    cp = subprocess.run(argv, capture_output=True, text=True, errors='replace', cwd=str(Path(exe).parent), env=env,
                        timeout=600)
    return cp.returncode, cp.stdout + cp.stderr


def summary_ok(rc, out):
    m = parse(out)
    return m, rc == 0 and m is not None and m.group(1) == m.group(2) and int(m.group(2)) >= MIN_CHECKS


def test_server(s, lua_src):
    d = s / 'server'
    d.mkdir(parents=True, exist_ok=True)
    exe = d / 'lean_unit.exe'
    cp = tc.run_in_env('x64', [tc.CLANG, '-m64', '/MD', '/O2', '/EHsc', '/std:c++14', '-Wno-everything', '-fuse-ld=lld',
                               '/D_CRT_SECURE_NO_WARNINGS'] + ['/I' + str(i) for i in INCS] + ['/I' + str(lua_src)] +
                       [str(x) for x in sources(lua_src)] + ['/Fe' + str(exe)], cwd=str(d))
    if not check('server compiler: built (clang-cl x64, /std:c++14)', cp.returncode == 0 and exe.exists(),
                 (cp.stdout + cp.stderr)[-3000:]):
        return
    rc, out = run(exe)
    show(out)
    m, ok = summary_ok(rc, out)
    check('server compiler: %s' % (m.group(0) if m else 'no summary line (exit %d)' % rc), ok, out[-1500:])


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
    env = vcvars_env('x64')
    if not check('asan: vcvarsall x64', env is not None):
        return
    cl = shutil.which('cl', path=env.get('PATH', env.get('Path', '')))
    if not check('asan: cl.exe found', cl is not None):
        return
    d = s / 'asan'
    d.mkdir(parents=True, exist_ok=True)
    (d / 'canary.cpp').write_text('#include <stdio.h>\n#include <stdlib.h>\nint main() { char* volatile p = (char*)malloc(16);'
                                  ' p[16] = 1; printf("canary NOT caught\\n"); free(p); return 0; }\n', encoding='ascii')
    flags = ['/nologo', '/EHsc', '/W3', '/Zi', '/std:c++14', '/fsanitize=address', '/D_CRT_SECURE_NO_WARNINGS'] + \
        ['/I' + str(i) for i in INCS] + ['/I' + str(lua_src)]
    for exe, srcs, fl in (('canary.exe', [d / 'canary.cpp'], ['/nologo', '/Zi', '/Od', '/fsanitize=address']),
                          ('lean_unit.exe', sources(lua_src), flags)):
        cp = subprocess.run([cl] + fl + [str(x) for x in srcs] + ['/Fe' + str(d / exe), '/Fo' + str(d) + '\\',
                                                                  '/Fd' + str(d / (exe + '.pdb'))],
                            cwd=str(d), env=env, capture_output=True, text=True, errors='replace')
        if not check('asan: %s compiled with MSVC /fsanitize=address' % exe, cp.returncode == 0,
                     (cp.stdout + cp.stderr)[-2000:]):
            return
    rc, out = run(d / 'canary.exe', env=env, memcap=True)
    check('asan (negative): the canary\'s heap-buffer-overflow is reported (ASan active)',
          rc != 0 and 'heap-buffer-overflow' in out, out[-800:])
    rc, out = run(d / 'lean_unit.exe', env=env, memcap=True)
    show(out)
    m, ok = summary_ok(rc, out)
    check('asan: %s' % (m.group(0) if m else 'no summary line (exit %d)' % rc), ok and 'AddressSanitizer' not in out,
          out[-2000:])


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
    test_server(s, lua_src)
    if a.no_asan:
        check('asan: skipped by --no-asan (a skipped part fails the run)', False)
    else:
        test_asan(s, lua_src)
    bad = [n for n, ok in RESULTS if not ok]
    print('test_lualean_server: %d/%d passed' % (len(RESULTS) - len(bad), len(RESULTS)))
    return 1 if bad else 0


if __name__ == '__main__':
    sys.exit(main())
