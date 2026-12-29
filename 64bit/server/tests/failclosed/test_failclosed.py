"""Ticket 6016: the window guard's last line, which says why the server ends, is in server.log when the process is gone.

    python -I server/tests/failclosed/test_failclosed.py --out DIR [--bin BIN] [--ends N] [--no-plants] [--count] [-v]

failclosed_unit.cpp ends itself through the real srv_guard.cpp FailClosed, with the real log writer, SrvLog and GuardLogSink:
N times as a thread makes a window (the line must be there each time), then once from every place an end can come from: an
exception filter, before and after the crash path took the log over; the loader's lock held; the guard's own watchdog; two threads
at once; no writer. Where the line cannot be written (the writer hangs, is dead, is the failing thread itself, or needs a lock of
the failing thread) the process must still end, with the guard's code and in time: the wait is 2 s at most. Then
the mend is broken in copies (no wait; a wait without a bound; the wait before the line; no exception for the writer's own thread):
each must be noticed.
--bin BIN: the built server too (BIN/VP64Server.exe): N ends headless and N in remote mode, by a library that makes a window
while it is loaded, and one run without the fault. --count: only counts how often the line is there, no verdict (main's rate).
No game, no graphics card, hidden desktop. Exit 0 only when every check passed.
"""
import argparse
import importlib.util
import re
import shutil
import sys
import time
from pathlib import Path

HERE = Path(__file__).resolve().parent
REPO = HERE.parents[2]
spec = importlib.util.spec_from_file_location('test_exe_crash_report', REPO / 'server/tests/remote/test_exe_crash_report.py')
ecr = importlib.util.module_from_spec(spec)
spec.loader.exec_module(ecr)
rt, check = ecr.rt, ecr.rt.check
MAIN, GUARD, WRITER = (REPO / 'server/src' / p for p in ('srv_main.cpp', 'srv_guard.cpp', 'render/srv_render_common.cpp'))
VETO = 0xC5F00033
LINE = 'server: FAILED: window guard: the WH_CBT activation veto could not be installed on thread '
SRVLOG = re.compile(r'^void SrvLog\(const char\* szFormat, \.\.\.\)\n.*?^\}\n', re.S | re.M)
SINK = re.compile(r'^static void GuardLogSink\(const char\* szLine\).*?\n(?=\n)', re.S | re.M)
WAIT = 'srvrender::LogSync(2000);'
OWN = 's_mode != kModeWriter || GetCurrentThreadId() == GetThreadId(s_thread)'
BOUND_S = 4.0       # the wait's 2 s and room for a loaded machine
KEPT = ('busy', 'seh', 'crash', 'loader', 'watchdog', 'two', 'nowriter')
LOST = ('held', 'dead', 'stdout')   # the end waits its 2 s, then goes on without the line


def cut(sink=None):
    """The two functions' text as srv_main.cpp has them (sink: another GuardLogSink), or None."""
    t = MAIN.read_text('utf-8')
    a, b = SRVLOG.findall(t), SINK.findall(t)
    return a[0] + '\n' + (sink or b[0]) if len(a) == 1 and len(b) == 1 else None


def build(d, text, writer=WRITER):
    d.mkdir(parents=True)
    (d / 'srvlog.gen.h').write_text(text, 'utf-8')
    return ecr.build_clang(d / 'failclosed_unit.exe', [HERE / 'failclosed_unit.cpp', GUARD, writer],
                           ['/I' + str(d), '/I' + str(REPO / 'server/src/render'), '/I' + str(REPO / 'shell/common'),
                            '/D_WIN32_WINNT=0x0A00'])


def env(d, fail=True):
    e = {k: v for k, v in ecr.safe_env({}).items() if k.upper() not in ('TMP', 'TEMP', 'C5_CHILD_GUARD', 'C5_GUARD_TEST_FAIL')}
    e.update(TMP=str(d), TEMP=str(d), VP64_OPTIONS=str(d / 'none.ini'), C5_DOCUMENTS=str(d), CIVBG_GUARD='1')
    if fail:
        e['C5_GUARD_TEST_FAIL'] = 'veto-late'
    return e


def one(exe, d, case, n=0):
    """(exit code, the line is in server.log, seconds from the window to the end, what it printed)"""
    d = d / ('%s-%d' % (case, n))
    d.mkdir(parents=True)
    rc, out = ecr.run_on_desk(exe, [case, d / 'server.log'], d / 'out.txt', env(d), cwd=d, timeout=8)
    end = time.time()
    m = re.search(r'^T0 (\d+)', out, re.M)
    log = (d / 'server.log').read_text('utf-8', 'replace') if (d / 'server.log').exists() else ''
    return rc, log.count(LINE), end - int(m.group(1)) / 1000 if m else -1, out[-400:]


def cases(exe, d, ends):
    """[(name, ok, detail)]"""
    got = [one(exe, d, 'plain', i) for i in range(ends)]
    bad = [g for g in got if g[0] != VETO or g[1] != 1]
    res = [('%d ends, a thread makes a window: the line is there each time' % ends, not bad and ends > 0,
            '%d without it; %s' % (sum(g[1] == 0 for g in got), bad[:1]))]
    for c in KEPT:
        g = one(exe, d, c)
        res.append((c + ': the line is there, the guard\'s code, in time', g[0] == VETO and g[1] == 1 and 0 <= g[2] < BOUND_S, str(g)))
    for c in LOST:
        g = one(exe, d, c)
        res.append((c + ': ends with the guard\'s code after the wait, not later', g[0] == VETO and 1.9 <= g[2] < BOUND_S, str(g)))
    g = one(exe, d, 'own')
    res.append(('own: the writer\'s own thread ends at once', g[0] == VETO and 0 <= g[2] < 1.5, str(g)))
    return res


def server(s, bins, ends, count):
    exe = bins / ecr.server_exe_name(bins)
    ok, txt = ecr.build_clang(s / 'window.dll', [HERE / 'window_dll.cpp'], ['/LD'])
    if not check('server: the library builds', ok and exe.is_file(), '%s %s' % (exe, txt[-1500:])):
        return
    (s / 'game/Assets').mkdir(parents=True)
    for route in ('headless', 'remote'):
        def run(i, fail=True):
            d = s / ('%s-%s' % (route, i))
            d.mkdir()
            (d / 'server.cfg').write_text('run_dir=%s\ngame_dir=%s\nlua_dll=%s\ndb_dll=%s\nconnect_timeout_ms=1000\nturns=0\n' % (
                d, s / 'game', s / 'window.dll', s / 'none.dll'), 'utf-8')
            args = ['--config', d / 'server.cfg'] + (['--remote', '--section', 'C5T6016'] if route == 'remote' else [])
            rc, out = ecr.run_on_desk(exe, args, d / 'out.txt', env(d, fail), cwd=d, timeout=30)
            return rc, ecr.text(d / 'server.log')
        got = [run(i) for i in range(ends)]
        have = sum(t.count(LINE) == 1 for _, t in got)
        print('   server, %s: the line is there in %d of %d ends, codes %s' % (route, have, ends, sorted({'%s' % (hex(r) if r else r) for r, _ in got})))
        if not count:
            check('server, %s: %d ends by the guard, the line is there each time' % (route, ends),
                  have == ends and all(r == VETO for r, _ in got), next((str((r, t[-600:])) for r, t in got if r != VETO or LINE not in t), ''))
        r, t = run('control', False)
        check('server, %s: without the fault the guard ends nothing' % route, r not in (None, VETO) and LINE not in t and 'window.dll' in t,
              '%s %s' % (r, t[-800:]))


def main():
    ap = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    ap.add_argument('--out', type=Path, required=True)
    ap.add_argument('--bin', type=Path)
    ap.add_argument('--ends', type=int, default=20)
    ap.add_argument('--no-plants', action='store_true')
    ap.add_argument('--count', action='store_true')
    ap.add_argument('-v', action='store_true')
    a = ap.parse_args()
    rt.VERBOSE = a.v
    s = a.out.resolve()
    if s.exists() and not (s / 'failclosed.tag').exists():
        ap.error('%s is there and not from this test' % s)
    shutil.rmtree(s, ignore_errors=True)
    s.mkdir(parents=True)
    (s / 'failclosed.tag').write_text('6016\n')
    text = cut()
    try:
        if check('SrvLog and GuardLogSink are in srv_main.cpp, once each', text):
            ok, txt = build(s / 'real', text)
            exe = s / 'real/failclosed_unit.exe'
            if check('build', ok, txt[-2500:]) and a.count:
                got = [one(exe, s / 'real', c, i) for c in ('plain', 'busy') for i in range(a.ends)]
                for c, g in (('plain', got[:a.ends]), ('busy', got[a.ends:])):
                    print('   unit, %s: the line is there in %d of %d ends, codes %s' % (c, sum(x[1] for x in g), a.ends, sorted({hex(x[0] or 0) for x in g})))
            elif ok:
                t = time.time()
                for r in cases(exe, s / 'real', a.ends):
                    check(*r)
                print('   cases: %.1f s' % (time.time() - t))
        if text and not a.count and not a.no_plants:
            sink = SINK.findall(MAIN.read_text('utf-8'))[0]
            code = WRITER.read_text('utf-8')
            check('plants: the wait is there once, and the writer\'s own thread', sink.count(WAIT) == 1 and code.count(OWN) == 1, sink)
            (s / 'own').mkdir()
            (s / 'own/writer.cpp').write_text(code.replace(OWN, 's_mode != kModeWriter'), 'utf-8')
            log = 'SrvLog("%s", szLine);'
            for i, (name, new, writer, must) in enumerate((
                    ('no wait', sink.replace(WAIT, ''), WRITER, ('10 ends', 'busy')),
                    ('no bound', sink.replace('2000', '60000'), WRITER, LOST),
                    ('the wait before the line', sink.replace(WAIT, '').replace(log, WAIT + ' ' + log), WRITER, ('10 ends',)),
                    ('the writer\'s own thread waits', sink, s / 'own/writer.cpp', ('own',)))):
                ok, txt = build(s / ('plant%d' % i), cut(new), writer)
                if check('plant "%s": builds' % name, ok and (new != sink or writer != WRITER), txt[-1500:]):
                    red = [r[0] for r in cases(s / ('plant%d' % i) / 'failclosed_unit.exe', s / ('plant%d' % i), 10) if not r[1]]
                    print('   plant "%s" noticed by: %s' % (name, '; '.join(red) or 'NOTHING'))
                    check('plant "%s": noticed where it must be' % name, all(any(r.startswith(m) for r in red) for m in must), str(red))
        if a.bin:
            (s / 'server').mkdir()
            server(s / 'server', a.bin.resolve(), a.ends, a.count)
    finally:
        for dk in ecr.DESKS.values():
            dk.close()
    bad = [n for n, ok in rt.RESULTS if not ok]
    print('test_failclosed: %d/%d checks passed' % (len(rt.RESULTS) - len(bad), len(rt.RESULTS)))
    return 1 if bad else 0


if __name__ == '__main__':
    sys.exit(main())
