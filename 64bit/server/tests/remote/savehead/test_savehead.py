"""Ticket 5997: a save that the DLL refuses (upstream #13690) is named by the server before the DLL ends the process.

    python -I server/tests/remote/savehead/test_savehead.py --out DIR [--no-plants] [--base REV] [-v]

Synthetic save heads through savehead_unit.cpp (a stand-in for CvGame::Read's head) and the server's real
srv_remote_savemods.cpp and srv_exe_crash.cpp. Then every guard of the new code is removed in a copy, one at a time: the
cases must notice each. --base: the same old-DLL runs with srv_remote_savemods.cpp of that commit must print the same.
That a DLL source still holds the words the server looks for is the pin's gate (ticket 5996). No game, no server. Exit 0
only when every check passed.
"""
import argparse
import importlib.util
import re
import shutil
import struct
import subprocess
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
REPO = HERE.parents[3]
spec = importlib.util.spec_from_file_location('test_exe_crash_report', HERE.parent / 'test_exe_crash_report.py')
ecr = importlib.util.module_from_spec(spec)
spec.loader.exec_module(ecr)
rt, check = ecr.rt, ecr.rt.check
REL = 'server/src/remote/srv_remote_savemods.cpp'
CRASH = REPO / 'server/src/remote/srv_exe_crash.cpp'
OLDER = ('save-refused', 'Load a save made with the installed version. To go on with this game, install the older VP64 '
                         'version that made it.')
OTHER = ('save-refused-count', 'Load a save made with the installed version, or install the version that made this save.')
TAG = 0x4D434300


def head(field=None, version=b'Release-5.5-217-g90095357a7+vp64-0.1b9 Copy', tail=b'\x05\x00\x00\x00' * 64):
    b = struct.pack('<I', 3) + bytes(range(16)) + struct.pack('<I', len(version)) + version
    return b + (struct.pack('<I', field) if field is not None else b'') + tail


GOOD = head(TAG | 22)
AT = len(head(tail=b''))
HEADS = {'right': GOOD, 'other': head(TAG | 43), 'odd': head(TAG | 30), 'absent': head(), 'othertag': head(0x4D434400 | 22),
         'cut-field': GOOD[:AT + 2], 'cut-string': GOOD[:30], 'cut-header': GOOD[:10], 'empty': b'',
         'garbage': bytes((i * 167 + 13) & 255 for i in range(400)), 'garbage-field': head(0xDEADBEEF)}


def record(run):
    p = run / 'server-fatal.txt'
    return dict(ln.split(': ', 1) for ln in p.read_text('utf-8').splitlines() if ': ' in ln) if p.exists() else {}


def one(exe, d, what, dll, route, name, second=None):
    d = d / ('%s-%s-%s-%s' % (what, dll, route, name))
    (d / 'run').mkdir(parents=True)
    f = d / 'head.bin'
    f.write_bytes(HEADS[name])
    args = [what, dll, route, d / 'run', f]
    if second:
        (d / 'second.bin').write_bytes(HEADS[second])
        args.append(d / 'second.bin')
    rc, out = ecr.run_on_desk(exe, args, d / 'out.txt', ecr.safe_env({'C5_DOCUMENTS': str(d)}), cwd=d, timeout=30)
    return rc, out, record(d / 'run')


def louds(text):
    return text.count('LOUD: save-refused')


def cases(exe, d):
    """[(name, ok, detail)]"""
    res = []

    def add(name, ok, got):
        res.append((name, bool(ok), '%s | %s | %s' % (got[0], got[2], got[1][-700:])))

    def refused(name, got, want):
        add(name, got[0] == 6 and (got[2].get('code'), got[2].get('summary')) == want and
            got[2].get('reason', '').startswith(want[0] + ": the game's DLL refuses the save (save 'test.Civ5Save'") and
            'DLL ENDS' not in got[1] and louds(got[1]) == 1, got)

    def loads(name, got, at):
        add(name, got[0] == 0 and 'LOADED at %d\n' % at in got[1].replace('\r', '') and not got[2] and 'LOUD' not in got[1], got)
    loads('new DLL, right count: loads', one(exe, d, 'load', 'new', 'remote', 'right'), AT + 4)
    for n, w in (('absent', OLDER), ('othertag', OLDER), ('garbage-field', OLDER), ('other', OTHER), ('odd', OTHER)):
        refused('new DLL, %s: refused by name' % n, one(exe, d, 'load', 'new', 'remote', n), w)
    refused('the refusal in other case and spacing', one(exe, d, 'shouted', 'new', 'remote', 'absent'), OLDER)
    for n in ('cut-field', 'cut-string', 'cut-header', 'empty', 'garbage'):
        for dll in ('new', 'old') if n != 'cut-field' else ('new',):
            g = one(exe, d, 'load', dll, 'remote', n)
            add('%s DLL, %s: the read fails as before, not called refused' % (dll, n),
                g[0] == 2 and g[2].get('code') == 'server-exception', g)
    for n in ('right', 'other', 'absent', 'garbage-field'):
        loads('old DLL (today), %s: loads' % n, one(exe, d, 'load', 'old', 'remote', n), AT)
    refused('a game data mismatch on the same load: the refusal wins', one(exe, d, 'mods', 'new', 'remote', 'absent'), OLDER)
    g = one(exe, d, 'load', 'new', 'direct', 'absent')
    add('direct mode: one LOUD line, then the DLL ends the process',
        g[0] == 1 and 'DLL ENDS' in g[1] and louds(g[1]) == 1 and not g[2], g)
    g = one(exe, d, 'early', 'new', 'remote', 'right')
    add('the text before any load: nothing', g[0] == 0 and 'LOUD' not in g[1] and not g[2], g)
    g = one(exe, d, 'alike', 'new', 'remote', 'right')
    add('a line that ends nothing: nothing', g[0] == 0 and 'LOUD' not in g[1] and not g[2], g)
    g = one(exe, d, 'repeat', 'new', 'direct', 'absent')
    add('the text twice: said once', g[0] == 0 and louds(g[1]) == 1, g)
    g = one(exe, d, 'twice', 'new', 'direct', 'absent', 'right')
    add('a later good load: its end keeps its own code', g[0] == 5 and g[2].get('code') == 'render-ice', g)
    return res


PLANTS = [   # (the guard, the code, without it)
    ('the refusal is recognised', '	return t.find("olderversion")', '	return kNotRefused;\n	return t.find("olderversion")'),
    ('the sign is the end, not the save', 'squeeze(kRefusalText)', '"thissavewasmadewith"'),
    ('case and spacing do not matter', 'if(t.find(squeeze(kRefusalText))', 'if(text.find(kRefusalText)'),
    ('older and other told apart', '? kRefusedOlder : kRefusedOther', '? kRefusedOther : kRefusedOlder'),
    ('only while a load runs', 'first = s_tLoad >= 0 && s_refused', 'first = s_refused'),
    ('once', 's_tLoad >= 0 && s_refused == kNotRefused', 's_tLoad >= 0'),
    ('the server ends first', '		if(end)\n			end(kMismatchExitCode, why.c_str());\n		return;\n	}\n	if(strstr',
     '		(void)end;\n		return;\n	}\n	if(strstr'),
    ('the refusal goes before the mods', 'if(refused != kNotRefused && pToken', 'if(false && pToken'),
    ('a new load begins unrefused', '	s_nSentinel = 0;\n	s_refused = kNotRefused;', '	s_nSentinel = 0;'),
]


def build(d, src):
    ok, txt = ecr.build_clang(d / 'savehead_unit.exe', [HERE / 'savehead_unit.cpp', src, CRASH],
                              ['/I' + str(REPO / 'server/src/remote')])
    return ok, txt[-2500:]


HEARD = '	bool Heard() const { return m_pFile || m_bWatch; }'


def log_file(s, cls):
    """[(name, ok, detail)]: class SrvLogFile's text on its own, with a Logs folder and without one"""
    s.mkdir()
    (s / 'logfile.gen.h').write_text(cls, 'utf-8')
    ok, txt = ecr.build_clang(s / 'logfile_unit.exe', [HERE / 'logfile_unit.cpp'], ['/I' + str(s)])
    res = [('log file: builds', ok, txt[-1500:])]
    heard = 'HEARD custommods.log: refused 1\nSYNC 2000\nHEARD custommods.log: error two\nDONE\n'
    for has in (True, False) if ok else ():
        run = s / ('run-%d' % has)
        (run / 'Logs' if has else run).mkdir(parents=True)
        rc, out = ecr.run_on_desk(s / 'logfile_unit.exe', [run], s / 'out.txt', ecr.safe_env({}), cwd=s, timeout=30)
        res.append(('log file %s: both CustomMods.log lines are heard, no other, the log written after a refusal' % ('open' if has else 'that cannot be opened'),
                    rc == 0 and out.replace('\r', '') == heard, '%s %r' % (rc, out)))
        f = run / 'Logs/custommods.log'
        if has:
            res.append(('log file open: the file holds the same lines as ever',
                        f.read_bytes() == b'refused 1\r\n[error] error two\r\n' and
                        (run / 'Logs/xml.log').read_bytes() == b'not watched\r\n', f.read_bytes()))
    return res


OWN = 's_mode != kModeWriter || GetCurrentThreadId() == GetThreadId(s_thread)'


def log_sync(s, src):
    """[(name, ok, detail)]: the wait after a refusal, with the log writer's source src"""
    s.mkdir(exist_ok=True)
    ok, txt = ecr.build_clang(s / 'logsync_unit.exe', [HERE / 'logsync_unit.cpp', src],
                              ['/I' + str(REPO / 'server/src/render'), '/I' + str(REPO / 'shell/common'), '/D_WIN32_WINNT=0x0A00'])
    res = [('log wait: builds', ok, txt[-1500:])]
    if ok:
        rc, out = ecr.run_on_desk(s / 'logsync_unit.exe', [s], s / 'out.txt', ecr.safe_env({}), cwd=s, timeout=60)
        got = {ln.split()[0]: (ln.split()[1], int(ln.split()[2])) for ln in out.splitlines() if len(ln.split()) == 3}
        for name, case, want, lo, hi in (('no writer runs: no wait', 'no-writer', '1', 0, 200),
                                         ('the line is written before it returns', 'written', '1', 0, 1900),
                                         ('a writer that hangs: given up after 2 s', 'held', '0', 1900, 4000),
                                         ('on the writer\'s own thread: no wait', 'own-thread', '1', 0, 200)):
            g = got.get(case, ('', -1))
            res.append(('log wait, ' + name, rc == 0 and g[0] == want and lo <= g[1] <= hi, '%s %r' % (rc, out)))
    return res


def main():
    ap = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    ap.add_argument('--out', type=Path, required=True)
    ap.add_argument('--no-plants', action='store_true')
    ap.add_argument('--base')
    ap.add_argument('-v', action='store_true')
    a = ap.parse_args()
    rt.VERBOSE = a.v
    s = a.out.resolve()
    shutil.rmtree(s, ignore_errors=True)
    s.mkdir(parents=True)
    code = (REPO / REL).read_text('utf-8')
    try:
        ok, txt = build(s / 'real', REPO / REL)
        if check('build', ok, txt):
            for r in cases(s / 'real/savehead_unit.exe', s / 'real'):
                check(*r)
        m = re.search(r'^class SrvLogFile : .*?^};$', (REPO / 'server/src/srv_ifaces.cpp').read_text('utf-8'), re.S | re.M)
        if check('log file: class SrvLogFile is in srv_ifaces.cpp', m and m.group(0).count(HEARD) == 1):
            for r in log_file(s / 'logfile', m.group(0)):
                check(*r)
            red = [r for r in log_file(s / 'logfile-plant', m.group(0).replace(
                HEARD, '	bool Heard() const { return m_pFile != NULL; }')) if not r[1]]
            bad = [r[0] for r in red]
            check('plant "lines without a file": noticed, and by that case alone',
                  bad == ['log file that cannot be opened: both CustomMods.log lines are heard, no other, the log written after a refusal'], str(red))
        src = REPO / 'server/src/render/srv_render_common.cpp'
        for r in log_sync(s / 'logsync', src):
            check(*r)
        (s / 'logsync-plant').mkdir()
        txt = src.read_text('utf-8')
        check('plant "no wait on the writer\'s own thread": its code is there once', txt.count(OWN) == 1, str(txt.count(OWN)))
        (s / 'logsync-plant/common.cpp').write_text(txt.replace(OWN, 's_mode != kModeWriter'), 'utf-8')
        red = [r for r in log_sync(s / 'logsync-plant', s / 'logsync-plant/common.cpp') if not r[1]]
        check('plant "no wait on the writer\'s own thread": noticed, and by that case alone',
              [r[0] for r in red] == ['log wait, on the writer\'s own thread: no wait'], str(red))
        for i, (name, old, new) in enumerate(PLANTS if ok and not a.no_plants else []):
            d = s / ('plant%d' % i)
            d.mkdir()
            if not check('plant "%s": its code is there once' % name, code.count(old) == 1, str(code.count(old))):
                continue
            (d / 'srv_remote_savemods.cpp').write_text(code.replace(old, new), 'utf-8')
            built, txt = build(d, d / 'srv_remote_savemods.cpp')
            if check('plant "%s": builds' % name, built, txt):
                bad = [r[0] for r in cases(d / 'savehead_unit.exe', d) if not r[1]]
                print('   plant "%s" noticed by: %s' % (name, '; '.join(bad) or 'NOTHING'))
                check('plant "%s": noticed' % name, bad, 'by no case')
        if ok and a.base:
            d = s / 'base'
            d.mkdir()
            (d / 'srv_remote_savemods.cpp').write_bytes(subprocess.run(['git', '-C', str(REPO), 'show', a.base + ':' + REL],
                                                                       capture_output=True, check=True).stdout)
            built, txt = build(d, d / 'srv_remote_savemods.cpp')
            if check('base: builds', built, txt):
                for what in ('load', 'mods'):
                    for n in HEADS:
                        x = one(s / 'real/savehead_unit.exe', s / 'cmp-new', what, 'old', 'remote', n)
                        y = one(d / 'savehead_unit.exe', s / 'cmp-base', what, 'old', 'remote', n)
                        for z in (x, y):
                            z[2].pop('pid', None)
                        cut = [x[1].replace('cmp-new', 'cmp'), y[1].replace('cmp-base', 'cmp')]
                        check('old DLL, %s %s: the same as %s' % (what, n, a.base),
                              x[0] == y[0] and cut[0] == cut[1] and x[2] == y[2], '\n'.join(cut))
    finally:
        for dk in ecr.DESKS.values():
            dk.close()
    bad = [n for n, ok in rt.RESULTS if not ok]
    print('test_savehead: %d/%d checks passed' % (len(rt.RESULTS) - len(bad), len(rt.RESULTS)))
    return 1 if bad else 0


if __name__ == '__main__':
    sys.exit(main())
