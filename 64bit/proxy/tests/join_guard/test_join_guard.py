"""test_join_guard.py - ticket 5836: the joiner of a multiplayer game whose host runs the base game is told so. Offline: no
game, no EXE, no window (hidden desktop, a helper that only records how it was started).

1. static   the two sentences for the player: the same text in the proxy and in the helper, one sentence each, no ticket,
            decision or queue id, and the words the proxy finds its own open popup by are their beginning.
2. core     join_guard_unit.cpp + proxy/src/proxy_join_guard.cpp (VP_JOIN_GUARD_OFFLINE) with the proxy's toolchain, and a
            negative run.
3. standin  (--build) join_guard_standin.cpp: the BUILT proxy, the real 64-bit server and the real DLL; the DLL's own
            settings (a host on the same patch) and a base-game host's made out of them, through Read as the EXE
            calls it (not Commit: it needs the game's database; its hook is in core and in the live runs).
              same    a host on the same patch, in the room and at the start: no report, no helper, no line
              room    a base-game host: Read answers false, ONE report and ONE popup (verb popup) and the game goes on; the
                      same at once: no second popup; another room 5.5 s later: the popup again; then a right host: nothing
              start   the game has started: the report, the popup (verb failed) and the end, exit code 3
            --expect silent: the failing-first form against a build whose DLL has only the guard of 5705 (Read answers
            true): `room` must run to its end with no report and no helper. (A proxy of before 5836 gives the same.)

    python -I -X utf8 proxy/tests/join_guard/test_join_guard.py --scratch <dir> [--build <server/build_server.py --out>]
           [--lua-dir <folder with lua51_Win32.dll>] [--expect told|silent] [-v]

Hand-written. SPDX-License-Identifier: GPL-3.0-or-later
"""
import argparse
import os
import re
import shutil
import subprocess
import sys
import time
from pathlib import Path

HERE = Path(__file__).resolve().parent
REPO = HERE.parents[2]
sys.path[:0] = [str(REPO / 'proxy' / 'tools'), str(REPO / 'proxy' / 'tests' / 'sync')]
import test_proxy_rt as rt  # noqa: E402
import test_sync_recv as sr  # noqa: E402  (make_pack)

SRC = REPO / 'proxy' / 'src'
text = rt.text


def check(name, ok, detail=''):
    return rt.check(name, ok, str(detail))


IDS = re.compile(r'\b(ticket|issue|D\d{2,3}|K\d{2}|MP\d+)\b|#\d+|\b5\d{3}\b')
SLOTS = [('ICvGameContext1', 'SetDLLIFace(ICvEngineUtility1 *)'), ('ICvGameContext1', 'CreateNetInitInfo()'),
         ('ICvGameContext1', 'GetNetInitInfo(unsigned int)'), ('ICvGameContext1', 'DestroyNetInitInfo(unsigned int)'),
         ('ICvGameContext1', 'GetPreGame()'), ('ICvNetInitInfo1', 'Read(FDataStream &)'),
         ('ICvNetInitInfo1', 'Write(FDataStream &)'), ('ICvPreGame1', 'setGameStarted(bool)')]


def literal(src, name):
    m = re.search(re.escape(name) + r'(?:\[\])?\s*=\s*((?:\s*L?"(?:[^"\\]|\\.)*")+)\s*;', src)
    return ''.join(re.findall(r'L?"((?:[^"\\]|\\.)*)"', m.group(1))) if m else None


def test_static():
    prox, helper = text(SRC / 'proxy_rt.cpp'), text(REPO / 'proxy' / 'helper' / 'vp64helper.cpp')
    head = literal(text(SRC / 'proxy_join_guard.cpp'), 'kHead')
    for a, b in (('kJoinHostRoomWords', 'kJoinHostRoomHead'), ('kJoinHostStartWords', 'kJoinHostStartHead')):
        x, y = literal(prox, a), literal(helper, b)
        check('static: %s (proxy) = %s (helper)' % (a, b), x is not None and x == y, (x, y))
        check('static: %s: one sentence, no internal id, begins with the words the open popup is found by' % a,
              x and x.count('.') == 1 and x.endswith('.') and not IDS.search(x) and head and x.startswith(head), (x, head))


def test_core(s):
    d = s / 'core'
    d.mkdir(parents=True, exist_ok=True)
    exe = d / 'join_guard_unit.exe'
    if not check('core: built with the proxy\'s toolchain', rt.build(
            exe, [HERE / 'join_guard_unit.cpp', SRC / 'proxy_join_guard.cpp'], ['/DVP_JOIN_GUARD_OFFLINE'])):
        return
    for neg in (False, True):
        cp = subprocess.run([str(exe)] + (['--expect-fail'] if neg else []), capture_output=True, text=True, cwd=str(d),
                            timeout=60)
        m = re.search(r'join_guard_unit: (\d+)/(\d+) checks passed', cp.stdout)
        if neg:
            ok = cp.returncode == 1 and m and int(m.group(2)) - int(m.group(1)) == 1 and cp.stdout.count('FAIL line') == 1
        else:
            ok = cp.returncode == 0 and m and m.group(1) == m.group(2)
        check('core%s: %s' % (' (negative)' if neg else '', m.group(0) if m else 'no summary'), ok, cp.stdout[-1500:])


def engine_slot(name):
    for ln in text(REPO / 'proxy' / 'model' / 'policy-table.tsv').splitlines():
        c = ln.split('\t')
        if len(c) > 5 and c[0] == 'dll_to_engine' and c[1].startswith('ICvEngineUtility') and c[2] == name:
            return int(c[4])
    return None


def run_case(s, desk, build_dir, exe, lua_dir, pack, helper, case, slots):
    proxy = build_dir / 'proxy' / 'bin' / 'CvGameCore_Expansion2.dll'
    d = rt.layout(s, 'case-' + case, proxy, build_dir, ini='mode=on\npack=1\n', vp64=False)
    shutil.copytree(pack[0], d / 'VP64')
    shutil.copy2(pack[1], d / 'CvGameCore_Expansion2_x86.dll')
    shutil.copy2(helper, d / 'vp64helper.exe')     # records its command line, shows nothing
    cfg = rt.test_config(s, 'jg-' + case)
    env = {k: v for k, v in os.environ.items() if k != 'VPPROXY_INI'}
    env['VP64_OPTIONS'] = str(s / 'VP64Options.ini')    # never the real Documents\My Games
    env['VPPROXY_TEST_CONFIG_INI'] = str(cfg)            # the reports root under --scratch
    p = rt.OnDesktop(desk.name, [exe, d / 'CvGameCore_Expansion2.dll', lua_dir, case] + slots, env,
                     s / ('standin-%s.txt' % case), cwd=exe.parent, detached=True)
    rc = p.wait(180)
    out = p.text()
    if rt.VERBOSE:
        print('    ' + out.replace('\n', '\n    '))
    log = rt.newest_log(d / 'VP64' / 'run')
    lt = text(log)
    time.sleep(1.0)   # the helper's own process
    calls = text(d / 'helper-calls.txt').splitlines() if (d / 'helper-calls.txt').exists() else []
    reps = sorted(q for q in (cfg.parent / 'VP64' / 'reports').glob('*') if q.is_dir())
    return rc, out, lt, calls, reps


def test_standin(s, build_dir, lua_dir, expect):
    slots = [rt.slot_of(build_dir, '%s::%s' % x) for x in SLOTS]
    slots.append(engine_slot('netMessageDebugLog'))
    if not check('standin: the slots found', None not in slots, slots):
        return
    exe = s / 'standin' / 'join_guard_standin.exe'
    helper = s / 'helper' / 'vp64helper.exe'
    exe.parent.mkdir(parents=True, exist_ok=True)
    helper.parent.mkdir(parents=True, exist_ok=True)
    if not check('standin: built (the proxy\'s toolchain and STL setting)',
                 rt.build(exe, [HERE / 'join_guard_standin.cpp'], sr.STL)) or \
            not check('standin: the recording helper built', rt.build(helper, [rt.RT / 'fake_helper.cpp'], [])):
        return
    pack = sr.make_pack(s, build_dir)
    if not check('standin: the DLL pack made', bool(pack)):
        return
    desk = rt.desktops.HiddenDesktop('C5T5836')
    try:
        def go(case):
            r = run_case(s, desk, build_dir, exe, lua_dir, pack, helper, case, slots)
            check('%s: the DLL wrote its own settings; no unexpected engine call' % case,
                  re.search(r'own settings: Write -> 1, \d+ bytes', r[1]) and "engine utility's slot" not in r[1],
                  r[1][-900:])
            return r
        end = 'exit code %s'
        if expect == 'silent':
            rc, out, lt, calls, reps = go('room')
            check('room (failing first): Read answers 1 for the base-game host, no popup, no report, the game goes on (%s)'
                  % (end % rc), rc == 0 and out.count('Read -> 1') == 4 and not calls and not reps, out[-1200:])
            return
        rc, out, lt, calls, reps = go('same')
        check('same: both Reads answer 1 to the end of the data, %s' % (end % rc),
              rc == 0 and out.count('Read -> 1') == 2 and 'Read -> 0' not in out, out[-1200:])
        check('same: no helper, no report, no word of the join guard in the log',
              not calls and not reps and 'does not run this DLL' not in lt, (calls, reps))

        rc, out, lt, calls, reps = go('room')
        check('room: three base-game hosts refused, the right host answered 1, the game went on, %s' % (end % rc),
              rc == 0 and out.count('Read -> 0') == 3 and out.count('Read -> 1') == 1 and 'standin: done' in out, out[-1500:])
        check('room: two popups (the hit at once after the first raises none), each verb popup on its own report',
              len(calls) == 2 and len(reps) == 2 and all(' popup --report "' in c for c in calls) and
              all(any(str(r) in c for c in calls) for r in reps) and 'no second one' in lt, (calls, reps))
        rep = text(reps[0] / 'report.txt') if reps else ''
        summ = text(reps[0] / 'popup-summary.txt') if reps else ''
        check('room: the report names the stage and says it in plain words, nothing to send in',
              'multiplayer-host' in rep and 'base-game-host' in rep and 'Please leave that game' in rep and
              'send this folder' not in rep, rep[:1800])
        check('room: the summary is the room sentence', 'please leave this game' in summ and not IDS.search(summ), summ)
        check('room: the log says the game goes on', 'the game goes on (ticket 5836)' in lt and 'FATAL' not in lt, lt[-1200:])

        for case, n in (('start', 1),):
            rc, out, lt, calls, reps = go(case)
            check('%s: the game ended, %s, before the call returned' % (case, end % rc),
                  rc == 3 and 'standin: FAIL' not in out, out[-1200:])
            check('%s: %d report(s); the last helper start is "failed --pid"; FATAL names the host' % (case, n),
                  len(reps) == n and len(calls) == n and re.search(r' failed --pid \d+ .*--report "', calls[-1]) and
                  'FATAL: the host of this multiplayer game' in lt, (calls, reps, lt[-900:]))
            rep = text(reps[-1] / 'report.txt') if reps else ''
            check('%s: the report says the game was ended when the host started it' % case,
                  'The game was ended when the host' in rep and 'multiplayer-host' in rep, rep[:1500])
            m = re.search(r'server pid (\d+)', lt)
            check('%s: the server is gone' % case, m is not None and sr.sa.gone(int(m.group(1)), 15), '')
    finally:
        desk.close()


def main():
    ap = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    ap.add_argument('--scratch', type=Path, required=True)
    ap.add_argument('--build', type=Path, default=None)
    ap.add_argument('--lua-dir', default=rt.DEFAULT_LUA_DIR)
    ap.add_argument('--expect', choices=('told', 'silent'), default='told')
    ap.add_argument('-v', action='store_true')
    a = ap.parse_args()
    rt.VERBOSE = a.v
    s = a.scratch.resolve()
    s.mkdir(parents=True, exist_ok=True)
    t0 = time.perf_counter()
    try:
        if a.expect == 'told':
            test_static()
            test_core(s)
        if a.build:
            test_standin(s, a.build.resolve(), a.lua_dir, a.expect)
    finally:
        for dk in sr.DESKS.values():
            dk.close()
    res = rt.RESULTS + sr.RESULTS
    bad = [n for n, ok in res if not ok]
    print('test_join_guard: %d/%d checks passed%s (%.0f s)' % (len(res) - len(bad), len(res),
                                                             '' if a.build else ', standin skipped (no --build)',
                                                             time.perf_counter() - t0))
    return 1 if bad else 0


if __name__ == '__main__':
    sys.exit(main())
