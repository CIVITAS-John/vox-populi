"""Offline test of the proxy's orderly thread stop (ticket 0812): proxy/src/proxy_thread_stop.h in a DLL that a host
loads and frees with FreeLibrary, as the EXE does the proxy. No game is started; nothing of the EXE is read.

    python -I proxy/tests/thread_stop/test_thread_stop.py --scratch <empty or new dir> [--no-asan] [--unloads N]
        [--old-header DIR] [-v]

Builds thread_stop_test.cpp twice with the proxy's toolchain (clang-cl -m32 in the VS 2008 environment, VC9 headers,
/MD as the proxy DLL): the DLL (TS_DLL) and the host; then runs each case of the host in its own process:
  orderly  Stop before the loader lock joins the thread; the detach finds nothing
  detach   Stop under the loader lock: the thread leaves by ExitThread, seen out of the image; the host lives on
  race     300 load/unload cycles of a worker with no wait between ticks, stopped under the loader lock: no crash
  parked   a thread held inside its work, under the loader lock: left suspended after the bound, one LOUD line
  pinned   the same before the loader lock: the image pinned, one LOUD line; FreeLibrary keeps it mapped and a second
           LoadLibrary returns it without an attach
  returns  negative control: a thread that ends by returning (the old form) is never called out of the image
  begun    (5951) the loader lock held while Start is called: Start returns only when the thread is in its procedure
  unload   (5951) --unloads times: FreeLibrary at once after Start: no thread is suspended before it began, no hang
  late     (5951) the thread cannot begin for 1.6 s: Start waits 1 s, no later Start waits, one line tells it
Then the last three, detach and race again under MSVC /fsanitize=address (x86), with a canary that must be caught.
--old-header DIR: the red run: only begun and unload, with the proxy_thread_stop.h of that folder (before 5951).
Exit code 0 when every check passes. Outputs only under --scratch. Python 3 standard library only.
"""
import argparse
import os
import shutil
import subprocess
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
REPO = HERE.parents[2]
sys.path.insert(0, str(REPO / 'proxy' / 'gen'))
import toolchain as tc  # noqa: E402
from repo_path import inside_repo  # noqa: E402  proxy/gen/repo_path.py (ticket 0830)

SRC = REPO / 'proxy' / 'src'
CASES = ['orderly', 'detach', 'race', 'parked', 'pinned', 'returns', 'begun', 'unload', 'late']
ASAN_CASES = ['detach', 'race', 'begun', 'unload', 'late']
RED_CASES = ['begun', 'unload']
VCVARSALL = Path(r"C:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvarsall.bat")
RESULTS = []


def check(name, ok, detail=''):
    RESULTS.append((name, bool(ok)))
    print(('ok   ' if ok else 'FAIL ') + name + (('  [' + detail + ']') if detail and not ok else ''))
    return ok


def built(what, cps, dll, exe):
    ok = check('%s: the DLL and the host built' % what, all(c.returncode == 0 for c in cps) and dll.exists() and exe.exists(),
               ''.join(c.stdout + c.stderr for c in cps)[-3000:])
    return (dll, exe) if ok else (None, None)


def build(d, inc):
    common = [tc.CLANG, '-m32', '/MD', '/O2', '/EHsc', '-Wno-everything', '-fuse-ld=lld'] + inc
    src = str(HERE / 'thread_stop_test.cpp')
    dll = d / 'thread_stop_test.dll'
    exe = d / 'thread_stop_host.exe'
    a = tc.run_in_env('x86', common + ['/DTS_DLL', '/LD', src, '/Fe' + str(dll), '/Fo' + str(d / 'ts_dll.obj')], cwd=str(d))
    b = tc.run_in_env('x86', common + [src, '/Fe' + str(exe), '/Fo' + str(d / 'ts_host.obj')], cwd=str(d))
    return built('proxy toolchain (clang-cl -m32, VC9 headers, /MD)', [a, b], dll, exe)


def vcvars_env():
    out = subprocess.run('call "%s" x86 >nul && set' % VCVARSALL, shell=True, capture_output=True, text=True,
                         env=dict(os.environ, VSCMD_SKIP_SENDTELEMETRY='1'))
    env = dict(ln.split('=', 1) for ln in out.stdout.splitlines() if '=' in ln[1:])
    return env if out.returncode == 0 else None


def build_asan(d, inc):
    env = vcvars_env()
    cl = shutil.which('cl', path=env.get('PATH', env.get('Path', ''))) if env else None
    if not check('asan: vcvarsall x86 and cl.exe', cl is not None):
        return None, None, None
    d.mkdir(parents=True, exist_ok=True)
    (d / 'canary.cpp').write_text('#include <stdio.h>\n#include <stdlib.h>\nint main() { char* volatile p = (char*)malloc(16);'
                                  ' p[16] = 1; printf("canary NOT caught\\n"); free(p); return 0; }\n', encoding='ascii')

    def compile_(srcfile, out, extra):
        return subprocess.run([cl, '/nologo', '/EHsc', '/Zi', '/Oy-', '/fsanitize=address', '/D_CRT_SECURE_NO_WARNINGS'] + extra +
                              [str(srcfile), '/Fe' + str(out), '/Fo' + str(out.with_suffix('.obj')),
                               '/Fd' + str(out.with_suffix('.pdb'))], cwd=str(d), env=env, capture_output=True, text=True,
                              errors='replace')
    canary = d / 'canary.exe'
    cp = compile_(d / 'canary.cpp', canary, [])
    if cp.returncode == 0:
        cp = subprocess.run([str(canary)], cwd=str(d), env=env, capture_output=True, text=True, errors='replace', timeout=60)
    check("asan (negative): the canary's heap-buffer-overflow is reported", 'heap-buffer-overflow' in cp.stdout + cp.stderr,
          (cp.stdout + cp.stderr)[-800:])
    dll, exe = d / 'thread_stop_test.dll', d / 'thread_stop_host.exe'
    src = HERE / 'thread_stop_test.cpp'
    return built('asan (MSVC)', [compile_(src, dll, inc + ['/DTS_DLL', '/LD']), compile_(src, exe, inc)], dll, exe) + (env,)


def run_cases(label, cases, dll, exe, args, env=None):
    for c in cases:
        try:
            cp = subprocess.run([str(exe), c, str(dll)] + ([str(args.unloads)] if c == 'unload' else []), capture_output=True,
                                text=True, errors='replace', cwd=str(exe.parent), env=env, timeout=args.limit)
            out, code = cp.stdout + cp.stderr, cp.returncode
        except subprocess.TimeoutExpired as e:   # its own output so far; run() has ended the process
            out, code = (e.stdout or b'').decode(errors='replace') + '(timed out after %d s: a hang)' % args.limit, -1
        if args.v or code != 0 or c == 'unload':
            for ln in out.splitlines():
                print('    ' + ln)
        check('%scase %s: exit 0 and PASS' % (label, c), code == 0 and ('thread_stop_host: PASS ' + c) in out and
              'AddressSanitizer' not in out, 'exit %d; %s' % (code, out[-1500:]))


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--scratch', type=Path, required=True)
    ap.add_argument('--no-asan', action='store_true')
    ap.add_argument('--unloads', type=int, default=300)
    ap.add_argument('--limit', type=int, default=120, help='seconds for one case; more is a hang')
    ap.add_argument('--old-header', type=Path)
    ap.add_argument('-v', action='store_true')
    args = ap.parse_args()
    d = args.scratch.resolve()
    if inside_repo(d):   # tickets 0829, 0830: resolved paths, a parent test, not a prefix
        print('test_thread_stop: --scratch must be outside the repository')
        return 2
    d.mkdir(parents=True, exist_ok=True)
    old = args.old_header
    inc = ['/I' + str(old.resolve()), '/DTS_OLD_HEADER'] if old else ['/I' + str(SRC)]
    dll, exe = build(d, inc)
    if dll:
        run_cases('', RED_CASES if old else CASES, dll, exe, args)
    if args.no_asan:
        print('note: the ASan run NOT made (--no-asan)')
    else:
        dll, exe, env = (build_asan(d / 'asan', inc) + (None,))[:3]
        if dll:
            run_cases('asan: ', RED_CASES if old else ASAN_CASES, dll, exe, args, env)
    passed = sum(1 for _, ok in RESULTS if ok)
    print('test_thread_stop: %d/%d passed%s' % (passed, len(RESULTS), ' (ASan NOT run)' if args.no_asan else ''))
    return 0 if passed == len(RESULTS) else 1


if __name__ == '__main__':
    sys.exit(main())
