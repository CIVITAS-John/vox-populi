"""Ticket 5414 (0487's leftover): one shared ProxyReport::ReportNonFatal (proxy/src/proxy_report.h/.cpp) for the proxy's
non-fatal reports (D118, D119). Offline; nothing is played, no game and no helper is started.

    python -I proxy/tests/report_nonfatal/test_report_nonfatal.py --scratch <empty or new dir> [--no-asan] [-v]

1. source   proxy_report.h declares ReportNonFatal and its NonFatalSink; every caller (CALLERS: proxy_ui_bridge_rt.cpp's
            WriteUiDrawReport and, since ticket 5510, the ReportThread of the combat hold, the sound executor, the effect
            player and route S) calls it with its own sink and no longer writes the report, starts the helper, logs the
            report's lines or flushes itself; only route S sets noBox; the stale "replaces it after epic 0437 merges" note
            is gone.
2. build    report_nonfatal_unit.cpp + proxy_report.cpp, proxy_session.cpp, proxy_pack.cpp in the proxy's toolchain
            (clang-cl -m32, VC9 headers, /MT: test_proxy_rt.build, as test_proxy_session.py's unit).
            Ticket 5869: the two other callers whose report names the part that stopped (route S's report thread, the
            pacing options' GlueReport) and WriteUiDrawReport set stoppedPart, each behind a look at the running server.
            Ticket 5928: route S's report thread opens no popup once the server has ended (OwnBox, Input::noBox).
3. unit     on a hidden desktop (COMMON rule 14): the cases of report_nonfatal_unit.cpp (written, failed, noroot, scrub,
            default (negative: the product's StartHelper on a folder without vp64helper.exe), forced, and legacy-*: the
            same log lines, flushes and helper arguments as the inline tail each caller had before 5414).
4. asan     the unit once more under MSVC x86 /fsanitize=address, with a canary that must be caught (COMMON rule 9).
Exit code 0 when every check passes. Outputs only under --scratch. Python 3 standard library only.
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
SRC = REPO / 'proxy' / 'src'
sys.path.insert(0, str(REPO / 'proxy' / 'tools'))
import test_proxy_rt as rt  # noqa: E402  (toolchain, hidden desktops, OnDesktop, vcvarsall, exebuild flags)

UNIT = HERE / 'report_nonfatal_unit.cpp'
SRCS = [UNIT, SRC / 'proxy_report.cpp', SRC / 'proxy_session.cpp', SRC / 'proxy_pack.cpp']
# Every caller of the shared tail (5414, 5510): file, function, its sink as written there. Prefix, failure text and flush are
# those of the unit's legacy table, which compares the shared tail with the unit's own copy of the old inline one.
FLUSHED = '{"%s", "the popup FAILED to start: ", ReportLog, ProxyRtInt::LogFlush, NULL}'
CALLERS = (
    ('proxy_ui_bridge_rt.cpp', 'void WriteUiDrawReport()', '{"uidraw", "FAILED: ", LogLine, NULL, NULL}'),
    ('proxy_combat_hold.cpp', 'DWORD WINAPI ReportThread(', FLUSHED % 'combat hold'),
    ('proxy_sound_exec.cpp', 'DWORD WINAPI ReportThread(', FLUSHED % 'sound exec'),
    ('proxy_effect_player.cpp', 'DWORD WINAPI ReportThread(', FLUSHED % 'effect player'),
    ('proxy_route_s.cpp', 'DWORD WINAPI ReportThread(', FLUSHED[:-1] % 'route S' + ', NO_BOX_LINE}'),
)
NO_BOX_LINE = ('"no box of its own: the 64-bit server does not run at this writing; the box of its end follows, or the game closes '
               'on purpose (ticket 5928)"')   # route S's alone, in one piece here; the unit's kNoBoxLine
RESULTS = []
VERBOSE = False
DESKS = {}


def check(name, ok, detail=''):
    RESULTS.append((name, bool(ok)))
    print(('ok   ' if ok else 'FAIL ') + name + (('  [' + str(detail) + ']') if (detail and (VERBOSE or not ok)) else ''))
    return ok


def desk():
    return DESKS.setdefault('d', rt.desktops.HiddenDesktop('C5T5414'))


def text(p):
    try:
        return Path(p).read_bytes().decode('utf-8', errors='replace').replace('\r\n', '\n')
    except OSError:
        return ''


def function_body(src, head):
    """The text of the function whose definition line starts with head, to its closing brace at column 0."""
    at = src.find('\n' + head)
    if at < 0:
        return ''
    end = src.find('\n}\n', at)
    return src[at:end + 3] if end > 0 else src[at:]


def one_line(s):
    """s with every run of blanks and line ends as one blank and adjacent string literals joined."""
    return re.sub(r'(?<!\\)" "', '', re.sub(r'\s+', ' ', s))


def source_checks():
    hdr = text(SRC / 'proxy_report.h')
    check('source proxy_report.h: declares NonFatalSink and ReportNonFatal',
          'struct NonFatalSink' in hdr and re.search(r'bool ReportNonFatal\(', hdr) is not None)
    cpp = text(SRC / 'proxy_report.cpp')
    check('source proxy_report.cpp: defines ReportNonFatal', re.search(r'\nbool ReportNonFatal\(', cpp) is not None)
    br = text(SRC / 'proxy_ui_bridge_rt.cpp')
    for f, head, sink in CALLERS:
        src = text(SRC / f)
        body = function_body(src, head)
        flat = one_line(body)
        name = 'source %s: %s' % (f, head.split('(')[0].split()[-1])
        check(name + ' found', bool(body))
        check(name + ' calls ProxyReport::ReportNonFatal once, with its own prefix, failure text and flush',
              body.count('ProxyReport::ReportNonFatal(') == 1 and
              'const ProxyReport::NonFatalSink sink = %s;' % sink.replace('NO_BOX_LINE', NO_BOX_LINE) in flat and
              'ProxyReport::ReportNonFatal(in, s.proxyDir, s.iniFound ? s.iniPath : std::string(), sink);' in body, body[-800:])
        left = [w for w in ('ProxyReport::Write(', 'ProxyReport::Root(', 'ProxySession::StartHelper(', 'ProxyRtInt::Log(',
                            'ProxyRtInt::LogFlush(') if w in body]
        check(name + ' no longer writes, starts the helper, logs or flushes by itself', not left, ', '.join(left))
        check('source %s: its sink logs the whole line as one' % f,
              re.search(r'\nvoid %s\(const char\* line\)\s*\{\s*ProxyRtInt::Log\("%%s", line\);\s*\}' % sink.split(', ')[2],
                        src) is not None)
        if f != 'proxy_route_s.cpp':
            check('source %s: never sets noBox: its report always asks for its popup (5510)' % f, 'noBox' not in src)
    check('source proxy_ui_bridge_rt.cpp: the "replaces it after epic 0437 merges" note is gone',
          'replaces it after epic 0437 merges' not in br)
    for f, head, want in (
            ('proxy_ui_bridge_rt.cpp', 'void WriteUiDrawReport()', 'if (ProxyRtInt::ServerAnswers()) in.stoppedPart = "'),
            ('proxy_pacing.cpp', 'void GlueReport(', 'if (ProxyRtInt::ServerAnswers()) in.stoppedPart = "'),
            ('proxy_route_s.cpp', 'DWORD WINAPI ReportThread(', 'in.stoppedPart = StoppedPart(g_reportCheck, ServerRuns());')):
        check('source %s: the report names the part that stopped only while the server runs (5869)' % f,
              function_body(text(SRC / f), head).count('stoppedPart') == 1 and want in function_body(text(SRC / f), head))
    # 5928: route S's report thread asks OwnBox after the stopped-part look and marks the report noBox before the shared tail,
    # which then opens no popup (the unit's legacy route-s cases; the folder of the box that follows gets the report: "carry")
    rt_body = function_body(text(SRC / 'proxy_route_s.cpp'), 'DWORD WINAPI ReportThread(')
    look, mark = rt_body.find('const bool box = OwnBox(g_reportCheck, ServerAtNow());'), rt_body.find('in.noBox = !box;')
    check('source proxy_route_s.cpp: ReportThread looks at the server again after the stopped part, marks the report noBox '
          'before the shared tail (5928)',
          0 <= rt_body.find('StoppedPart(g_reportCheck, ServerRuns())') < look < mark < rt_body.find('ReportNonFatal(') and
          rt_body.count('noBox') == 1, rt_body[-1200:])


def unit_summary(out):
    return re.search(r'report_nonfatal_unit: (\d+)/(\d+) checks passed', out)


def run_unit(exe, work, out_txt, env=None, memcap=None):
    shutil.rmtree(work, ignore_errors=True)
    argv = (memcap or []) + [exe, work]
    p = rt.OnDesktop(desk().name, argv, env, out_txt, cwd=Path(exe).parent)
    rc = p.wait(300)
    return rc, p.text()


def report_unit(tag, rc, out, asan=False):
    for ln in out.splitlines():
        if ln.startswith('FAIL') or VERBOSE:
            print('    ' + ln)
    m = unit_summary(out)
    check('%s: %s%s' % (tag, m.group(0) if m else 'no summary (exit %s)' % rc,
                        ', no AddressSanitizer report' if asan else ''),
          rc == 0 and m is not None and m.group(1) == m.group(2) and (not asan or 'AddressSanitizer' not in out),
          out[-2000:])


def test_unit(s):
    exe = s / 'unit' / 'report_nonfatal_unit.exe'
    exe.parent.mkdir(parents=True, exist_ok=True)
    if not check('build: report_nonfatal_unit.cpp + proxy_report/session/pack.cpp (clang-cl -m32, VC9 headers, /MT)',
                 rt.build(exe, SRCS, [])):
        return
    rc, out = run_unit(exe, s / 'unit' / 'work', s / 'unit' / 'out.txt', dict(os.environ))
    report_unit('unit x86', rc, out)


def test_asan(s):
    env = rt.vcvars_env('x86')
    if not check('asan: vcvarsall x86', env is not None):
        return
    cl = shutil.which('cl', path=env.get('PATH', env.get('Path', '')))
    if not check('asan: cl.exe found', cl is not None):
        return
    d = s / 'asan'
    d.mkdir(parents=True, exist_ok=True)
    (d / 'canary.cpp').write_text('#include <stdio.h>\n#include <stdlib.h>\nint main() { char* volatile p = (char*)malloc(16);'
                                  ' p[16] = 1; printf("canary NOT caught\\n"); free(p); return 0; }\n', encoding='ascii')
    flags = ['/nologo', '/EHsc', '/W3', '/Zi', '/Oy-', '/fsanitize=address', '/D_CRT_SECURE_NO_WARNINGS', '/I' + str(SRC)] + \
        rt.exebuild_flags(s)
    for exe, srcs, fl in (('canary.exe', [d / 'canary.cpp'], ['/nologo', '/Zi', '/Od', '/fsanitize=address']),
                          ('report_nonfatal_unit.exe', SRCS, flags)):
        cp = subprocess.run([cl] + fl + [str(x) for x in srcs] + ['/Fe' + str(d / exe), '/Fo' + str(d) + '\\',
                                                                  '/Fd' + str(d / (exe + '.pdb'))],
                            cwd=str(d), env=env, capture_output=True, text=True, errors='replace')
        if not check('asan: %s compiled with MSVC /fsanitize=address (x86)' % exe, cp.returncode == 0,
                     (cp.stdout + cp.stderr)[-2000:]):
            return
    memcap = [sys.executable, '-I', str(REPO / 'shell' / 'tools' / 'memcap.py'), '--mb', '2048', '--']
    p = rt.OnDesktop(desk().name, memcap + [d / 'canary.exe'], env, d / 'canary-out.txt', cwd=d)
    rc = p.wait(120)
    out = p.text()
    check('asan (negative): the canary\'s heap-buffer-overflow is reported (ASan active)',
          rc != 0 and 'heap-buffer-overflow' in out, out[-800:])
    rc, out = run_unit(d / 'report_nonfatal_unit.exe', d / 'work', d / 'unit-out.txt', env, memcap)
    report_unit('asan unit x86', rc, out, asan=True)


def main():
    global VERBOSE
    ap = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    ap.add_argument('--scratch', type=Path, required=True)
    ap.add_argument('--no-asan', action='store_true')
    ap.add_argument('-v', action='store_true')
    a = ap.parse_args()
    VERBOSE = a.v
    rt.VERBOSE = a.v
    s = a.scratch.resolve()
    shutil.rmtree(s, ignore_errors=True)
    s.mkdir(parents=True)
    try:
        source_checks()
        test_unit(s)
        if not a.no_asan:
            test_asan(s)
    finally:
        for dk in DESKS.values():
            dk.close()
    bad = [nm for nm, ok in RESULTS if not ok]
    print('test_report_nonfatal: %d/%d checks passed' % (len(RESULTS) - len(bad), len(RESULTS)))
    return 1 if bad else 0


if __name__ == '__main__':
    sys.exit(main())
