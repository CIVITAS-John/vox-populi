"""Ticket 6041: a stack overflow in the server leaves the DLL's report as every other crash does (server/src/srv_stack_reserve.cpp).

    python -I server/tests/crashlog/test_stack_overflow.py --out DIR [--build ROOT [--ends 3]] [--old ROOT] [--asan] [-v]

  unit    srv_stack_reserve.cpp in a small program: the main thread, a std::thread, a thread of a DLL and one with 64 MB keep the
          reserve, one with 64 KB is left alone; without the file none keeps any (the plant). Prints the memory of 200 threads.
  server  (--build: a build_server.py output) the built server in remote mode with its DLL, exe_crash_standin.cpp as the EXE,
          inside CvGlobals::init, where the DLL's exception filter is in place. crash_dll.cpp sends a service thread, the main
          thread and a new thread into an overflow, --ends times each: crashes.log names it, the minidump's exception stream has
          the code and the thread is in it, server.log kept the last line written before. Once each: an access violation, a throw.
  old     (--old: the output of a build without the file) the overflows leave no report; the other crashes' crashes.log
          up to its stack scan is the same text as the new build's but for the numbers.
No game, no window (a hidden desktop). Own code (GPL-3.0-or-later).
"""
import argparse
import ctypes
import re
import shutil
import struct
import subprocess
import sys
import time
from pathlib import Path

HERE = Path(__file__).resolve().parent
REPO = HERE.parents[2]
sys.path[:0] = [str(REPO / 'proxy/tools'), str(REPO / 'server/tests/remote')]
import test_exe_crash_report as ecr  # noqa: E402

rt, check = ecr.rt, ecr.rt.check
OVERFLOW, LAST = 0xC00000FD, 'context registered'
UNIT = r'''
#define _WIN32_WINNT 0x0602
#include <windows.h>
#include <psapi.h>
#include <stdio.h>
#include <thread>
static ULONG Kept() { ULONG n = 0; SetThreadStackGuarantee(&n); return n; }
static DWORD WINAPI Say(void* sz) { printf("%s %lu\n", (const char*)sz, Kept()); return 0; }
static DWORD WINAPI Idle(void* h) { WaitForSingleObject((HANDLE)h, INFINITE); return 0; }
static void Run(const char* sz, size_t stack, DWORD flags)
{
	WaitForSingleObject(CreateThread(NULL, stack, Say, (void*)sz, flags, NULL), INFINITE);
}
static size_t Commit() { PROCESS_MEMORY_COUNTERS_EX m; GetProcessMemoryInfo(GetCurrentProcess(), (PROCESS_MEMORY_COUNTERS*)&m, sizeof(m)); return m.PrivateUsage; }
int main()
{
	Say((void*)"main");
	std::thread([] { Say((void*)"std"); }).join();
	Run("service", 64 << 20, STACK_SIZE_PARAM_IS_A_RESERVATION);
	Run("small", 64 << 10, STACK_SIZE_PARAM_IS_A_RESERVATION);
	const HANDLE h = CreateEventA(NULL, TRUE, FALSE, NULL);
	const size_t a = Commit();
	for(int i = 0; i < 200; ++i)
		CreateThread(NULL, 0, Idle, h, 0, NULL);
	Sleep(500);
	printf("commit %llu\n", (unsigned long long)(Commit() - a) / 200);
	fflush(stdout);
	TerminateProcess(GetCurrentProcess(), 0);
}
'''


def unit(s, asan):
    src = s / 'unit.cpp'
    src.write_text(UNIT)
    env = rt.vcvars_env('x64') if asan else ecr.safe_env()
    cost = {}
    for name, more in (('with', [REPO / 'server/src/srv_stack_reserve.cpp']), ('without', [])):
        exe = s / ('unit_%s.exe' % name)
        if asan:   # MSVC's, as test_exe_crash_report.py's
            cp = subprocess.run([shutil.which('cl', path=env.get('PATH', env.get('Path', ''))) or 'cl', '/nologo', '/MD', '/EHsc', '/Zi',
                                 '/fsanitize=address', str(src)] + [str(x) for x in more] + ['/Fe' + str(exe)], cwd=s, env=env,
                                capture_output=True, text=True, errors='replace')
            ok, txt = cp.returncode == 0, cp.stdout + cp.stderr
        else:
            ok, txt = ecr.build_clang(exe, [src] + more)
        if not check('unit, %s the file: builds' % name, ok, txt[-1500:]):
            return
        run = subprocess.run([str(exe)], capture_output=True, text=True, timeout=60, env=env)
        got = dict(x.split() for x in run.stdout.splitlines())
        cost[name] = int(got.pop('commit', 0))
        want = '131072' if more else '0'
        check('unit, %s the file: what each thread keeps' % name,
              got == {'main': want, 'std': want, 'service': want, 'small': '0'} and 'AddressSanitizer' not in run.stderr, str(got) + run.stderr[-500:])
    print('   memory of one thread (commit charge): %(with)d bytes, without the file %(without)d' % cost)


def dump_exception(p):
    """(code, the thread is in the thread list) of a minidump: streams 6 and 3."""
    b = p.read_bytes()
    sig, _, n, rva = struct.unpack_from('<4sIII', b)
    st = {t: (size, at) for t, size, at in (struct.unpack_from('<III', b, rva + 12 * i) for i in range(n))}
    tid, _, code = struct.unpack_from('<III', b, st[6][1])
    k = struct.unpack_from('<I', b, st[3][1])[0]
    return code, sig == b'MDMP' and tid in [struct.unpack_from('<I', b, st[3][1] + 4 + 48 * i)[0] for i in range(k)]


def crash(d, root, standin, lib, who, what):
    """One crash: (the server's exit code, crashes.log, [(dump, code, thread there)], server.log)"""
    d.mkdir(parents=True)
    bins = root / 'bin'
    cfg = dict(run_dir=d, game_dir=d, dll=bins / 'CvGameCore_Expansion2.dll', lua_dll=lib, db_dll=bins / 'CvGameDatabase_x64.dll',
               loc_dll=bins / 'CvLocalization_x64.dll', loc_db='', dll_logs=0, fail_on_unexpected=0, connect_timeout_ms=20000,
               exe_crash_report=0)
    (d / 'server.cfg').write_text(''.join('%s=%s\n' % x for x in cfg.items()))
    (d / 'go').write_text('go')
    env = ecr.safe_env({'C5T_FILE': str(d / 'crash'), 'C5T_WHO': who, 'C5T_WHAT': what})
    p = rt.OnDesktop(ecr.desk().name, [str(standin), str(bins / 'VP64Server.exe'), str(d / 'server.cfg'), '0', str(d / 'go'), 'stay'],
                     env, d / 'standin.txt', cwd=d)
    end = time.time() + 20
    while 'staying in it' not in p.text() and time.time() < end:
        time.sleep(.05)
    code, m = None, re.search(r'SERVER pid (\d+)', p.text())
    h = ecr._k32.OpenProcess(0x101000, False, int(m.group(1))) if m else None
    (d / 'crash').write_text('')
    if h:
        c = ctypes.c_ulong()
        if ecr._k32.WaitForSingleObject(h, 20000) == 0 and ecr._k32.GetExitCodeProcess(h, ctypes.byref(c)):
            code = c.value
        ecr._k32.CloseHandle(h)
    (d / 'go').unlink()
    p.wait(40)
    logs = d / 'crashlogs'
    dumps = [(x.name, *dump_exception(x)) for x in logs.glob('*.dmp')]
    size = sum(x.stat().st_size for x in logs.glob('*.dmp'))
    for x in logs.glob('*.dmp'):   # 67 MB for a service thread: its whole stack is in it
        x.unlink()
    print('   %s: exit %s, %s, %d dump(s) of %.1f MB' % (d.name, code and hex(code), 'crashes.log' if (logs / 'crashes.log').exists() else
                                                       'NO crashes.log', len(dumps), size / 1e6))
    return code, rt.text(logs / 'crashes.log'), dumps, rt.text(d / 'server.log')


def same_text(t):
    """crashes.log up to the stack scan (raw words of the stack), without the numbers and the server's own folder"""
    t = re.sub(r'(?m)^Installation directory.*$', '', t.split('\nStack (')[0])
    return re.sub(r'0x[0-9a-fA-F]+|\d[\d:/_.]*', '#', t)


def server(s, new, old, ends):
    lib = s / 'crash.dll'
    ok, txt = ecr.build_clang(lib, [HERE / 'crash_dll.cpp'], ['/LD', '-Wno-infinite-recursion'])
    if not check('crash_dll.cpp builds', ok, txt[-1500:]):
        return
    seen = {}
    for name, root in (('new', new), ('old', old)):
        if not root:
            continue
        standin, txt = ecr.build_standin(root)
        if not check('%s: the stand-in builds' % name, standin, txt[-1500:]):
            continue
        for who in ('service', 'main', 'worker'):
            good = 0
            for i in range(ends):
                code, log, dumps, slog = crash(s / ('%s-%s-%d' % (name, who, i)), root, standin, lib, who, 'overflow')
                if name == 'new':
                    good += (code == OVERFLOW and log.count('Exception: 0xc00000fd (Stack Overflow)') == 1 and
                             [x[1:] for x in dumps] == [(OVERFLOW, True)] and LAST in slog)
                else:
                    good += code in (OVERFLOW, 0xC0000005) and not log and not dumps and LAST in slog
            check('%s: %d stack overflows on a %s thread: %s' % (name, ends, who, 'each leaves crashes.log, a dump and server.log\'s last line'
                  if name == 'new' else 'none leaves a report'), good == ends, '%d of %d' % (good, ends))
        for who, what, want in (('service', 'av', 0xC0000005), ('service', 'throw', 0xE06D7363)):
            code, log, dumps, slog = crash(s / ('%s-%s-%s' % (name, who, what)), root, standin, lib, who, what)
            check('%s: %s: the report is there' % (name, what), code == want and '0x%08x' % want in log and
                  [x[1:] for x in dumps] == [(want, True)] and LAST in slog, '%s %s %s' % (code, dumps, log[:300]))
            seen[name, what] = code, same_text(log)
    for what in ('av', 'throw'):
        if ('old', what) in seen and ('new', what) in seen:
            check('%s: crashes.log is the same text in both builds' % what, seen['old', what] == seen['new', what],
                  '%s | %s' % (seen['old', what], seen['new', what]))


def main():
    ap = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    ap.add_argument('--out', type=Path, required=True)
    ap.add_argument('--build', type=Path)
    ap.add_argument('--old', type=Path)
    ap.add_argument('--ends', type=int, default=3)
    ap.add_argument('--asan', action='store_true')
    ap.add_argument('-v', action='store_true')
    a = ap.parse_args()
    rt.VERBOSE = a.v
    s = a.out.resolve()
    if s.exists() and not (s / 'overflow.tag').exists():
        ap.error('%s is there and not from this test' % s)
    shutil.rmtree(s, ignore_errors=True)
    s.mkdir(parents=True)
    (s / 'overflow.tag').write_text('6041\n')
    try:
        unit(s, a.asan)
        if a.build:
            server(s, a.build.resolve(), a.old and a.old.resolve(), a.ends)
    finally:
        for dk in ecr.DESKS.values():
            dk.close()
    bad = [n for n, ok in rt.RESULTS if not ok]
    print('test_stack_overflow: %d/%d checks passed' % (len(rt.RESULTS) - len(bad), len(rt.RESULTS)))
    return 1 if bad else 0


if __name__ == '__main__':
    sys.exit(main())
