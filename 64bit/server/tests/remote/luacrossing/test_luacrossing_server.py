"""Ticket 5491 (a copy of server/tests/remote/libref/test_libref_server.py): offline test of
server/src/remote/srv_lua_callee.h: the callee of a kRt_LuaCall pushed from a per-state cache of kept closures (plain,
wrapped and aux shapes of the DLL's functions), and srv_lua.cpp LuaPCall's error handler kept per Lua universe.
callee_unit.cpp against stock Lua 5.1.4 built from source (tools/x64-dll/lua51/fetch.py: the verified tarball of
deps/third-party.lock, never committed), x64. Nothing is played; no game is started.

The owner fixture also exercises a ConnectionService handoff, callback decoding and teardown.
Ticket 5501 adds srv_remote_lua.cpp's kRt_LuaCall table compiled from the product's own text (copied under --scratch):
LuaStatAdd without interlocked adds on a channel's own rows, exact under five threads; LuaStatRead.

    python -I server/tests/remote/luacrossing/test_luacrossing_server.py --scratch <empty or new dir> [--no-asan] [-v]

1. today    built with -DLUACALLEE_TODAY (as before 5491 and 5501: a new closure per call for the callee and for the
            handler, interlocked adds): the failing-first arm. Passes only when the
            program FAILS exactly the checks marked [5491] and [5501] and passes the others (the results, error texts and
            stack are the same in both arms).
2. server   5491's code, clang-cl x64 (the server's compiler): every check passes.
3. asan     the same sources under MSVC /fsanitize=address (x64), with a canary that must be caught (COMMON rule 9), run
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
REPO = HERE.parents[3]
sys.path.insert(0, str(REPO / 'proxy' / 'gen'))
sys.path.insert(0, str(REPO / 'tools' / 'x64-dll' / 'lua51'))
import toolchain as tc  # noqa: E402
import fetch  # noqa: E402

INCS = [REPO / 'server' / 'src', REPO / 'proxy' / 'src', REPO / 'proxy' / 'include', REPO / 'ipc' / 'include']
VCVARSALL = Path(r"C:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvarsall.bat")
LUA_SKIP = {'lua.c', 'luac.c', 'print.c'}
RESULTS = []
VERBOSE = False


def check(name, ok, detail=''):
    RESULTS.append((name, bool(ok)))
    print(('ok   ' if ok else 'FAIL ') + name + (('  [' + detail + ']') if (detail and (VERBOSE or not ok)) else ''))
    return ok


def sources(lua_src):
    return [HERE / 'callee_unit.cpp'] + \
        sorted(p for p in lua_src.glob('*.c') if p.name not in LUA_SKIP)


def parse(out):
    m = re.search(r'callee_unit: (\d+)/(\d+) checks passed', out)
    fails = [ln[5:].split('  -- ')[0] for ln in out.splitlines() if ln.startswith('FAIL ')]
    return m, fails


def show(out):
    for ln in out.splitlines():
        if ln.startswith('FAIL') or ln.startswith('info') or VERBOSE:
            print('    ' + ln)


def function_end(src, i):
    """The index just past the closing brace of the first body that opens at or after i."""
    k = src.index('{', i)
    depth = 0
    while True:
        c = src[k]
        if c == '{':
            depth += 1
        elif c == '}':
            depth -= 1
            if depth == 0:
                return k + 1
        k += 1


def write_inls(s):
    """Ticket 5501: luastat_unit.inl under s, from the product's source."""
    head = '// copied by test_luacrossing_server.py from server/src/%s (ticket 5501); do not edit\n'
    rem = (REPO / 'server' / 'src' / 'remote' / 'srv_remote_lua.cpp').read_text(encoding='utf-8')
    b = rem.index('const uint32_t kLuaStatIds')
    e = function_end(rem, rem.index('LuaStat LuaStatRead('))
    (s / 'luastat_unit.inl').write_text(head % 'remote/srv_remote_lua.cpp' + rem[rem.rfind('\n', 0, b) + 1:e] + '\n',
                                        encoding='utf-8')

    # Exercise the actual load hook and ownership code with a stand-in for the engine IPC wait.
    parts = [rem[rem.index('const uint32_t kConnectionOwner'):rem.index('// ---- encoding ----')]]
    # Run desktop and standalone table setup against the same deterministic SQL fixture.
    lua = (REPO / 'server' / 'src' / 'srv_lua.cpp').read_text(encoding='utf-8')
    start = lua.index('const char* kEngineTablesLua')
    parts.append(lua[start:lua.index(')LUA";', start) + len(')LUA";')])
    for name in ('ScratchThread* FindThread(', 'int HookLoadString('):
        start = rem.index(name)
        parts.append(rem[start:function_end(rem, start)])
    # Decode a real engine-function argument. Only the input reader and outbound RPC are stand-ins.
    start = rem.index('case vpw::kLERef:', rem.index('void DecodeValue('))
    parts.append('void DecodeValue(lua_State* L, vpipc::Reader& r, LuaCtx*, uint32_t engineThread, uint32_t) ' +
                 rem[rem.index('{', start):function_end(rem, start)])
    start = rem.index('void DecodeCallArgs(')
    parts.append(rem[start:function_end(rem, start)])
    (s / 'owner_unit.inl').write_text('\n'.join(parts), encoding='utf-8')


def build_clang(d, lua_src, defines):
    d.mkdir(parents=True, exist_ok=True)
    exe = d / 'callee_unit.exe'
    cp = tc.run_in_env('x64', [tc.CLANG, '-m64', '/MD', '/O2', '/EHsc', '-Wno-everything', '-fuse-ld=lld',
                               '/D_CRT_SECURE_NO_WARNINGS'] +
                       ['/D' + x for x in defines] + ['/I' + str(i) for i in INCS + [d.parent]] + ['/I' + str(lua_src)] +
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
    exe, log = build_clang(s / 'today', lua_src, ['LUACALLEE_TODAY'])
    if not check('today: built (clang-cl x64, -DLUACALLEE_TODAY)', exe is not None, log):
        return
    rc, out = run(exe)
    show(out)
    m, fails = parse(out)
    marked = [f for f in fails if f.startswith('[5491]')]
    marked01 = [f for f in fails if f.startswith('[5501]')]
    other = [f for f in fails if not f.startswith('[5491]') and not f.startswith('[5501]')]
    check('today (failing first): the program fails (exit 1) with a summary line', rc == 1 and m is not None,
          'exit %d' % rc)
    check('today (failing first): every [5491] check fails (%d of 10): a new callee closure, a new handler and a heap copy per call' %
          len(marked), len(marked) == 10, '; '.join(fails))
    check('today (failing first): every [5501] check fails (%d of 1): interlocked adds on a channel\'s own rows' %
          len(marked01), len(marked01) == 1, '; '.join(fails))
    check('today (failing first): no other check fails', not other, '; '.join(other))


def test_server(s, lua_src):
    exe, log = build_clang(s / 'server', lua_src, [])
    if not check('server compiler: built (clang-cl x64)', exe is not None, log):
        return
    rc, out = run(exe)
    show(out)
    m, fails = parse(out)
    check('server compiler: %s' % (m.group(0) if m else 'no summary line (exit %d)' % rc),
          rc == 0 and m is not None and m.group(1) == m.group(2) and int(m.group(2)) >= 39, '; '.join(fails))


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
    flags = ['/nologo', '/EHsc', '/W3', '/Zi', '/fsanitize=address', '/D_CRT_SECURE_NO_WARNINGS'] + \
        ['/I' + str(i) for i in INCS + [s]] + ['/I' + str(lua_src)]
    for exe, srcs, fl in (('canary.exe', [d / 'canary.cpp'], ['/nologo', '/Zi', '/Od', '/fsanitize=address']),
                          ('callee_unit.exe', sources(lua_src), flags)):
        cp = subprocess.run([cl] + fl + [str(x) for x in srcs] + ['/Fe' + str(d / exe), '/Fo' + str(d) + '\\',
                                                                  '/Fd' + str(d / (exe + '.pdb'))],
                            cwd=str(d), env=env, capture_output=True, text=True, errors='replace')
        if not check('asan: %s compiled with MSVC /fsanitize=address' % exe, cp.returncode == 0,
                     (cp.stdout + cp.stderr)[-2000:]):
            return
    rc, out = run(d / 'canary.exe', env=env, memcap=True)
    check('asan (negative): the canary\'s heap-buffer-overflow is reported (ASan active)',
          rc != 0 and 'heap-buffer-overflow' in out, out[-800:])
    rc, out = run(d / 'callee_unit.exe', env=env, memcap=True)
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
    try:
        write_inls(s)
        copied = True
    except (OSError, ValueError) as e:
        copied = False
        print('    ' + str(e))
    if not check('srv_remote_lua.cpp\'s kRt_LuaCall table copied (ticket 5501)', copied):
        return 1
    test_today(s, lua_src)
    test_server(s, lua_src)
    if a.no_asan:
        check('asan: skipped by --no-asan (a skipped part fails the run)', False)
    else:
        test_asan(s, lua_src)
    bad = [n for n, ok in RESULTS if not ok]
    print('test_luacrossing_server: %d/%d passed' % (len(RESULTS) - len(bad), len(RESULTS)))
    return 1 if bad else 0


if __name__ == '__main__':
    sys.exit(main())
