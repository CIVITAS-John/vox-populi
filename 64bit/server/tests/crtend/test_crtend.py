"""Ticket 6034: server.log's queued lines are written when the C runtime itself ends the server (abort, a pure virtual call,
std::terminate, an invalid parameter), and a last line says so.

    python -I server/tests/crtend/test_crtend.py --out DIR [--bin BIN] [--ends N] [--no-plants] [--count] [-v]

crtend_unit.cpp ends itself through the real runtime with the real log writer, SrvLog and the handlers of srv_main.cpp: each kind
of end N times with the writer running and N times with the writer held up for half a second (all 100 lines and the last one are
there, the runtime's own exit code); two threads at once; the loader's lock held, also while the writer starts; a stall at the last
line; no writer. Where nothing can be written (the writer hangs, is itself the failing thread, or the failing thread holds the queue's lock) the process ends all the same, with the
runtime's code and after 2 s at most. Then the mend is broken in copies: each must be noticed.
--bin BIN: the built server too, in remote mode's start: a library (loaded_dll.cpp) ends it while it is loaded, N times each;
the wait for the log writer in each of these starts is 50 ms at most.
--count: only counts, no verdict; works without the handlers. No game, hidden desktop. Exit 0 only when every check passed.
"""
import argparse
import re
import shutil
import sys
import time
from pathlib import Path

HERE = Path(__file__).resolve().parent
REPO = HERE.parents[2]
sys.path[:0] = [str(HERE.parent / 'failclosed'), str(HERE.parent / 'remote')]
import test_failclosed as fc  # noqa: E402

ecr, rt, check = fc.ecr, fc.rt, fc.check
HANDLERS = re.compile(r'^static void CrtEndFlush\(.*?^static void CrtEndInstall\(\)\n\{.*?^\}\n', re.S | re.M)
CODES = {'abort': 3, 'pure': 3, 'terminate': 3, 'invalid': 0xC0000409}
WHY = {'abort': 'abort (called', 'pure': 'abort (called', 'terminate': 'abort (called', 'invalid': 'an invalid parameter'}
WAITED = re.compile(r'waited (\d+\.\d) ms for the log writer')
LAST = 'server: FAILED: the C runtime ends the process: '
LOCK = 'while(!TryAcquireSRWLockExclusive(&s_qLock))\n\t{\n\t\tif(GetTickCount64() >= end)\n\t\t\treturn false;\n\t\tSleep(1);\n\t}'


def build(d, handlers, writer=None):
    d.mkdir(parents=True)
    code = fc.SRVLOG.findall(fc.MAIN.read_text('utf-8'))[0]
    if handlers:
        code += '#undef CRT_HANDLERS\n#define CRT_HANDLERS 1\n' + handlers
    (d / 'srvlog.gen.h').write_text(code, 'utf-8')
    if writer:
        (d / 'srv_render_common.cpp').write_text(writer, 'utf-8')
    return ecr.build_clang(d / 'crtend_unit.exe', [HERE / 'crtend_unit.cpp'],
                           ['/I' + str(d), '/I' + str(REPO / 'server/src/render'), '/I' + str(REPO / 'shell/common'), '/D_WIN32_WINNT=0x0A00'])


def one(d, end, writer, n=0):
    """(exit code, queued lines in server.log, last lines that name the end, seconds from the end's start, what it printed,
    seconds of them in the handler or -1)"""

    r = d / ('%s-%s-%d' % (end, writer, n))
    r.mkdir()
    rc, out = ecr.run_on_desk(d / 'crtend_unit.exe', [end, writer, r / 'server.log'], r / 'out.txt', fc.env(r, False), cwd=r, timeout=8)
    t = time.time()
    m, h = re.search(r'T0 (\d{13})', out), re.search(r'T1 (\d{13})', out)
    log = ecr.text(r / 'server.log')
    return rc, log.count('queued line'), log.count(LAST + WHY[end]), round(t - int(m.group(1)) / 1000, 2) if m else -1, out[-200:], \
        round((int(h.group(1)) - int(m.group(1))) / 1000, 3) if m and h else -1


def cases(d, ends):
    """[(name, ok, detail)]"""
    res = []
    for end, code in CODES.items():
        for w in ('plain', 'stall'):
            got = [one(d, end, w, i) for i in range(ends)]
            bad = [g for g in got if g[:3] != (code, 100, 1) or g[3] > fc.BOUND_S]
            res.append(('%s, %s: %d ends, every line and the last one, exit %#x' % (end, w, ends, code), not bad and ends > 0,
                        '%d bad: %s' % (len(bad), bad[:2])))
        for w in ('held', 'qlock'):
            g = one(d, end, w)
            res.append(('%s, %s: ends with its code after the wait, not later' % (end, w), g[0] == code and 1.9 <= g[3] < fc.BOUND_S, str(g)))
        g = one(d, end, 'own')
        print('   %s, own: %.2f s from the call to the end, %.3f s of them in our handler' % (end, g[3], g[5]))
        res.append(('%s, own: the writer\'s own thread ends at once' % end, g[0] == code and 0 <= g[3] < 1.5, str(g)))
        g = one(d, end, 'loader')
        res.append(('%s, loader: every line, the loader\'s lock held' % end, g[:3] == (code, 100, 1) and g[3] < fc.BOUND_S, str(g)))
        g = one(d, end, 'two')
        res.append(('%s, two: two threads at once, every line' % end, g[0] == code and g[1] == 100 and 1 <= g[2] <= 2 and g[3] < fc.BOUND_S, str(g)))
        g = one(d, end, 'none')
        ms = WAITED.search(ecr.text(d / (end + '-none-0') / 'server.log'))
        res.append(('%s, none: no writer, every line, no wait at the start' % end, g[:3] == (code, 100, 1) and ms and float(ms.group(1)) < 100, str(g)))
    for end in ('abort', 'invalid'):
        g = one(d, end, 'late')
        res.append(('%s, late: the writer stalls at the last line, it is there' % end, g[:3] == (CODES[end], 100, 1) and 0.4 <= g[3] < fc.BOUND_S, str(g)))
        g = one(d, end, 'early')
        res.append(('%s, early: the loader\'s lock held while the writer starts, every line' % end,
                    g[:3] == (CODES[end], 100, 1) and g[3] < fc.BOUND_S and 'READY 1' in ecr.text(d / (end + '-early-0') / 'out.txt'), str(g)))
    g = one(d, 'invalid', 'again')
    res.append(('again: a failure inside the handler ends the process at once', g[0] == 3 and 0 <= g[3] < 1.5, str(g)))
    return res


def server(s, bins, ends, count):
    exe = bins / ecr.server_exe_name(bins)
    ok, txt = ecr.build_clang(s / 'crash.dll', [HERE / 'loaded_dll.cpp'], ['/LD'])
    if not check('server: the library builds', ok and exe.is_file(), '%s %s' % (exe, txt[-1500:])):
        return
    (s / 'game/Assets').mkdir(parents=True)
    waits = []
    for end, code in CODES.items():
        if end == 'terminate':
            continue
        got = []
        for i in range(ends):
            d = s / ('%s-%d' % (end, i))
            d.mkdir()
            (d / 'server.cfg').write_text('run_dir=%s\ngame_dir=%s\nlua_dll=%s\ndb_dll=%s\nconnect_timeout_ms=1000\nturns=0\n' % (
                d, s / 'game', s / 'crash.dll', s / 'none.dll'), 'utf-8')
            e = fc.env(d, False)
            e['C5T_LOADED'] = end
            rc, _ = ecr.run_on_desk(exe, ['--config', d / 'server.cfg', '--remote', '--section', 'C5T6034'], d / 'out.txt', e, cwd=d, timeout=30)
            log = ecr.text(d / 'server.log')
            got.append((rc, log.count(LAST + WHY[end])))
            waits += [float(x) for x in WAITED.findall(log)]
        print('   server, %s: the last line is there in %d of %d ends, codes %s' % (end, sum(n == 1 for _, n in got), ends, sorted({'%#x' % (r or 0) for r, _ in got})))
        if not count:
            check('server, %s: %d ends, the last line is there each time, exit %#x' % (end, ends, code), got == [(code, 1)] * ends, str(got))
    print('   server: the wait for the log writer in %d starts, ms: %s' % (len(waits), sorted(waits)))
    if not count:
        check('server: each start waited for the log writer, 50 ms at most', len(waits) == 3 * ends and max(waits) <= 50, str(waits))


def main():
    ap = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    ap.add_argument('--out', type=Path, required=True)
    ap.add_argument('--bin', type=Path)
    ap.add_argument('--ends', type=int, default=9)
    ap.add_argument('--no-plants', action='store_true')
    ap.add_argument('--count', action='store_true')
    ap.add_argument('-v', action='store_true')
    a = ap.parse_args()
    rt.VERBOSE = a.v
    s = a.out.resolve()
    if s.exists() and not (s / 'crtend.tag').exists():
        ap.error('%s is there and not from this test' % s)
    shutil.rmtree(s, ignore_errors=True)
    s.mkdir(parents=True)
    (s / 'crtend.tag').write_text('6034\n')
    found = HANDLERS.findall(fc.MAIN.read_text('utf-8'))
    code = found[0] if len(found) == 1 else ''
    try:
        if a.count:
            ok, txt = build(s / 'real', '')
            if check('build without the handlers', ok, txt[-2500:]):
                for end in CODES:
                    for w in ('plain', 'stall'):
                        print('   unit without the handlers, %s, %s: lines kept of 100: %s' % (end, w, [one(s / 'real', end, w, i)[1] for i in range(a.ends)]))
        elif check('the handlers are in srv_main.cpp, once', code):
            ok, txt = build(s / 'real', code)
            if check('build', ok, txt[-2500:]):
                for r in cases(s / 'real', a.ends):
                    check(*r)
            writer = fc.WRITER.read_text('utf-8')
            watson = '\t_invoke_watson(expr, func, file, line, r);'
            own = '\tSrvLog("server: FAILED'
            for i, (name, new, wr, must) in enumerate(() if a.no_plants else (
                    ('no handlers', '', None, ('abort, stall', 'pure, stall', 'terminate, stall', 'invalid, stall')),
                    ('the handler is not set again', code.replace('\tsignal(SIGABRT, OnCrtAbort);\t//', '\t//'), None, ('abort, two',)),
                    ('the invalid parameter\'s handler returns', code.replace(watson, '\t//'), None, ('invalid, plain', 'invalid, held')),
                    ('no guard against itself', code.replace('t_in = true;', ''), None, ('again',)),
                    ('no wait after the last line', code.replace('\tsrvrender::LogSync(now < end', '\t(void)(now < end'), None, ('abort, late', 'invalid, late')),
                    ('no wait for the writer\'s start', code.replace('bRan = srvrender::LogSync(2000)', 'bRan = true'), None, ('abort, early', 'invalid, early')),
                    ('the lock without a limit', code, writer.replace(LOCK, 'AcquireSRWLockExclusive(&s_qLock);'), ('abort, qlock', 'invalid, qlock')))):
                ok, txt = build(s / ('plant%d' % i), new, wr)
                if check('plant "%s": builds' % name, ok and (new != code or (wr and wr != writer)) and own in code, txt[-1500:]):
                    red = [r[0] for r in cases(s / ('plant%d' % i), 3) if not r[1]]
                    print('   plant "%s" noticed by: %s' % (name, '; '.join(red) or 'NOTHING'))
                    check('plant "%s": noticed where it must be' % name, all(any(r.startswith(m) for r in red) for m in must), str(red))
        if a.bin:
            (s / 'server').mkdir()
            server(s / 'server', a.bin.resolve(), a.ends, a.count)
    finally:
        for dk in ecr.DESKS.values():
            dk.close()
    bad = [n for n, ok in rt.RESULTS if not ok]
    print('test_crtend: %d/%d checks passed' % (len(rt.RESULTS) - len(bad), len(rt.RESULTS)))
    return 1 if bad else 0


if __name__ == '__main__':
    sys.exit(main())
