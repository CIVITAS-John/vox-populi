"""Offline test of vpproxy.log's queue and writer thread (ticket 5785): proxy/src/proxy_log_queue.h with a stand-in for
the disk. No game is started; nothing of the EXE is read.

    python -I proxy/tests/log_queue/test_log_queue.py --scratch <empty or new dir> [--no-asan] [--only a,b] [--bench] [-v]

Builds log_queue_test.cpp with the proxy's toolchain (clang-cl -m32, VC9 headers, /MD, /W3) as the program and as the DLL
of the case exit, and with MSVC /fsanitize=address (x86); each case is a process of its own:
  block       a write of 5 s: the LogRaw of before this ticket holds its caller 5 s; now no caller waits, no line is lost
  order       8 threads, 16,000 lines, direct, then queued, then direct again: each once, each thread's in order
  overflow    a full queue: ordinary lines dropped and counted in one line at their place; LOUD lines never dropped
  crash-none, crash-half, crash-all  the crash filter's path with a full queue, the lock held by a frozen thread and the
              writer suspended in a write of which nothing, half or all is in the file: bounded, each line once, then the
              filter's own; the writer that comes back changes nothing
  crash-self  the writer thread itself faults inside its write
  dead        the process's end: the writer and a thread inside the copy were killed
  crash-stuck the disk does not answer: the filter gives up after its bound, so that the process can end
  exit        the same for real: ExitProcess with the writer inside a write, DLL_PROCESS_DETACH writes the rest
  exit-loud   ExitProcess straight after a LOUD line (as after an error box)
  fault       the same with the real proxy_crash_filter.cpp and an access violation
  thaw        a holder frozen before its write, resumed when the ring has gone round: it writes nothing
  nofile      a log that cannot be opened
  failed      a write that fails (a full disk) loses its line and leaves no hole
  stop        20 starts and stops on a real file, direct lines between them, a text longer than a piece
  late-stop   the disk does not answer before the stop's bound
  nested      a line logged from inside a write
  same        5,000 texts by the old way and by the queue: the same bytes
--bench: only the cost of one line on this machine's disk, old and new (numbers, no check).
Exit code 0 when every check passes. Outputs only under --scratch. Python 3 standard library only.
"""
import argparse
import re
import shutil
import subprocess
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
REPO = HERE.parents[2]
sys.path.insert(0, str(REPO / 'proxy' / 'gen'))
sys.path.insert(0, str(REPO / 'proxy' / 'tools'))
import toolchain as tc  # noqa: E402
from repo_path import inside_repo  # noqa: E402
import test_proxy_rt as rt  # noqa: E402  (vcvars_env)

SRC = REPO / 'proxy' / 'src'
CPP = HERE / 'log_queue_test.cpp'
FILTER = SRC / 'proxy_crash_filter.cpp'
CASES = ['block', 'order', 'overflow', 'crash-none', 'crash-half', 'crash-all', 'crash-self', 'crash-stuck', 'dead', 'exit',
         'exit-loud', 'fault', 'thaw', 'nofile', 'failed', 'stop', 'late-stop', 'nested', 'same']
# ASan: not "fault" (its runtime has the unhandled filter's place) and not "exit" (a DLL with a runtime of its own)
NO_ASAN = ('fault', 'exit', 'exit-loud')
RESULTS = []


def check(name, ok, detail=''):
    RESULTS.append((name, bool(ok)))
    print(('ok   ' if ok else 'FAIL ') + name + (('  [' + str(detail) + ']') if detail and not ok else ''), flush=True)
    return ok


def build(d):
    common = [tc.CLANG, '-m32', '/MD', '/O2', '/EHsc', '/W3', '-fuse-ld=lld', '/D_CRT_SECURE_NO_WARNINGS', '/I' + str(SRC)]
    a = tc.run_in_env('x86', common + ['/DLQ_DLL', '/LD', str(CPP), '/Fe' + str(d / 'log_queue_test.dll'),
                                       '/Fo' + str(d / 'dll.obj')], cwd=str(d))
    b = tc.run_in_env('x86', common + [str(CPP), str(FILTER), '/Fe' + str(d / 'log_queue_test.exe'), 'user32.lib'],
                      cwd=str(d))
    out = a.stdout + a.stderr + b.stdout + b.stderr
    ok = check('built with the proxy toolchain', a.returncode == 0 and b.returncode == 0, out[-3000:])
    warn = [ln for ln in out.splitlines() if 'warning' in ln and 'log_queue' in ln]
    check('no warning in proxy_log_queue.h or the test', not warn, '\n'.join(warn))
    return d / 'log_queue_test.exe' if ok else None


def build_asan(d):
    env = rt.vcvars_env('x86')
    cl = env and shutil.which('cl', path=env.get('PATH', env.get('Path', '')))
    if not check('asan: cl.exe found', cl):
        return None, None
    (d / 'canary.cpp').write_text('#include <stdio.h>\n#include <stdlib.h>\nint main() { char* volatile p = (char*)malloc(16);'
                                  ' p[16] = 1; printf("canary NOT caught\\n"); free(p); return 0; }\n', encoding='ascii')
    for exe, srcs in (('canary.exe', ['canary.cpp']), ('log_queue_test.exe', [CPP, FILTER, 'user32.lib'])):
        cp = subprocess.run([cl, '/nologo', '/EHsc', '/W3', '/Zi', '/Od', '/Oy-', '/fsanitize=address', '/D_CRT_SECURE_NO_WARNINGS',
                             '/I' + str(SRC)] + [str(x) for x in srcs] + ['/Fe' + str(d / exe)], cwd=str(d), env=env,
                            capture_output=True, text=True, errors='replace')
        if not check('asan: %s built' % exe, cp.returncode == 0, (cp.stdout + cp.stderr)[-2000:]):
            return None, None
    out = run([d / 'canary.exe'], d, env)[1]
    check('asan (negative): the canary is caught', 'heap-buffer-overflow' in out, out[-500:])
    return d / 'log_queue_test.exe', env


def run(cmd, d, env=None, timeout=150):
    try:
        cp = subprocess.run([str(c) for c in cmd], capture_output=True, text=True, errors='replace', cwd=str(d), env=env,
                            timeout=timeout)
        return cp.returncode & 0xFFFFFFFF, cp.stdout + cp.stderr
    except subprocess.TimeoutExpired:
        return -1, '(timed out after %d s: a hang)' % timeout


def numbers(text, key):
    return [int(x) for x in re.findall(r'\] (?:LOUD: )?%s (\d+)$' % key, text, re.M)]


def case(tag, exe, c, d, env, verbose):
    log = d / (c + '.log')
    code, out = run([exe, c, log], d, env)
    for ln in out.splitlines():
        if verbose or ln.startswith(('info', 'FAIL')):
            print('    ' + ln)
    name = '%scase %s' % (tag, c)
    if c in ('exit', 'exit-loud'):
        t = log.read_text(encoding='utf-8') if log.exists() else ''
        check(name + ': every queued line is in the file after ExitProcess',
              code == 7 and numbers(t, 'queued') == list(range(1, 101)) and t.startswith('[') and t.endswith('\n'),
              'exit %d; %s; %s' % (code, out[-500:], t[-300:]))
        return
    if c == 'fault':
        t = log.read_text(encoding='utf-8') if log.exists() else ''
        rec = Path(str(log) + '.exe-crash.txt')
        last = t.splitlines()[-1] if t else ''
        check(name + ': the queued lines once and in order, then the filter\'s LOUD line; the record is there',
              code == 0xC0000005 and numbers(t, 'line') == list(range(1, 61)) and len(t.splitlines()) == 61 and
              'LOUD: exe-crash: an unhandled exception' in last and rec.exists() and
              'EXCEPTION_ACCESS_VIOLATION' in rec.read_text(errors='replace'), 'exit 0x%X; %s; %s' % (code, out[-500:], t[-600:]))
        return
    check(name, code == 0 and ('log_queue_test: PASS ' + c) in out and 'AddressSanitizer' not in out,
          'exit %d; %s' % (code, out[-1500:]))


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--scratch', type=Path, required=True)
    ap.add_argument('--no-asan', action='store_true')
    ap.add_argument('--only', default='')
    ap.add_argument('--bench', action='store_true')
    ap.add_argument('-v', action='store_true')
    a = ap.parse_args()
    d = a.scratch.resolve()
    if inside_repo(d):
        print('test_log_queue: --scratch must be outside the repository')
        return 2
    d.mkdir(parents=True, exist_ok=True)
    only = [x for x in a.only.split(',') if x] or CASES
    exe = build(d)
    if exe and a.bench:
        print(run([exe, 'bench', d / 'bench.log'], d)[1])
    elif exe:
        for c in only:
            case('', exe, c, d, None, a.v)
        if not a.no_asan:
            (d / 'asan').mkdir(exist_ok=True)
            exe, env = build_asan(d / 'asan')
            for c in only if exe else []:
                if c not in NO_ASAN:
                    case('asan: ', exe, c, d / 'asan', env, a.v)
    passed = sum(1 for _, ok in RESULTS if ok)
    print('test_log_queue: %d/%d passed' % (passed, len(RESULTS)))
    return 0 if RESULTS and passed == len(RESULTS) else 1


if __name__ == '__main__':
    sys.exit(main())
