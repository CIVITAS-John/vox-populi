"""Ticket 5938: the server's own reports (exe-crash, dll-fatal) say whether Vox Populi's files are the release's, in the very line
the proxy's reports have (ticket 5494). Hermetic: made-up installs, stand-ins for the EXE and the DLL, a fake helper; no game.

    python -I -X utf8 server/tests/report_vpdata/test_report_vpdata.py --out DIR [--asan] [-v]

Each case is one install <case>/MODS with (1) Community Patch (the proxy's folder: vpproxy.ini, VP64/<server>), (2) Vox Populi and
(3a) an EUI folder, each with one .modinfo. Three programs write a report for it: 0418's unit (stage exe-crash), 0422's unit
(stage dll-fatal), both with the server's srv_exe_crash.cpp, and vpdata_proxy.cpp with the proxy's proxy_report.cpp. Checked:
the first line under [mods] is the proxy's, byte for byte, and the wanted form; the "(not read: ...)" text follows unchanged and
the line is there once; no full path in it, nothing unscrubbed. Cases:
  release      both files are the release's (one hash in upper case, one hash of the list no file has)
  development  (2)'s .modinfo changed: named with its folder
  extra        a copy with an upper-case suffix in (1), and (2)'s changed: both named
  no-keys      vpproxy.ini of an older install: not checked
  dash         vp_modinfo=-: not checked
  bad-list     vp_modinfo= is no list of hashes: not checked, never development data
  no-files     no .modinfo file: not checked
  locked       (2)'s .modinfo open elsewhere without sharing: not checked, never development data
  user-name    a (2) folder that holds the player's user name: scrubbed in the line
--asan: the server's two units once more under MSVC x64 /fsanitize=address. Every program runs on a hidden desktop (COMMON rule 14).
Exit 0 when every check passes. Outputs only under --out. Start it through perf/quietlock/quietlock.py run.
"""
import argparse
import ctypes
import hashlib
import importlib.util
import os
import re
import shutil
import subprocess
import sys
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

HERE = Path(__file__).resolve().parent
REPO = HERE.parents[2]
_spec = importlib.util.spec_from_file_location('test_dll_fatal_report', REPO / 'server' / 'tests' / 'remote' / 'test_dll_fatal_report.py')
dfr = importlib.util.module_from_spec(_spec)
_spec.loader.exec_module(dfr)  # 0422's stand-in and runs; its ecr = 0418's layouts, builds, hidden desktop and checks
ecr, rt = dfr.ecr, dfr.rt
check, text = rt.check, ecr.text

PSRC = REPO / 'proxy' / 'src'
PROXY_SRCS = [HERE / 'vpdata_proxy.cpp'] + [PSRC / n for n in ('proxy_report.cpp', 'proxy_session.cpp', 'proxy_pack.cpp',
                                                              'proxy_rt_logic.cpp')]
NOT_READ = {
    'exe-crash': '(not read: the server writes this report after the EXE ended; Lua.log among the attachments names the mods the '
                 'game loaded)',
    'dll-fatal': '(not read: the server writes this report; Lua.log among the attachments names the mods the game loaded)',
}
CP, VP, EUI = '(1) Community Patch', '(2) Vox Populi', '(3a) VP - EUI Compatibility Files'
CP_MI, VP_MI = CP + ' (v 152).modinfo', VP + ' (v 17).modinfo'
REL = {CP_MI: b'<Mod id="cp">fixture: the release</Mod>\n', VP_MI: b'<Mod id="vp">fixture: the release</Mod>\n'}
NOT_CHECKED = 'Vox Populi data: not checked ('
DEV = 'Vox Populi data: development data, not a release: %d of %d .modinfo files are not those of the Vox Populi 5.5.1 release: '


def sha(b):
    return hashlib.sha256(b).hexdigest()


def reference():
    return 'vp_release=Release-5.5.1\r\nvp_modinfo=%s,%s,%s\r\n' % (sha(REL[VP_MI]), 'c' * 64, sha(REL[CP_MI]).upper())


class Install(ecr.Case):
    """0418's layout with the proxy's folder at <case>/MODS/(1) Community Patch and its sibling mod folders."""

    def __init__(self, root, name, unit_exe, fake, keys):
        super().__init__(root, name, unit_exe, fake)
        mods = self.d / 'MODS'
        mods.mkdir()
        new = mods / CP
        shutil.move(str(self.proxy), str(new))
        self.exe = new / 'VP64' / self.exe.name
        self.proxy = new
        self.cfg['dll'] = str(new / 'VP64' / 'none.dll')
        self.vp, eui = mods / VP, mods / EUI
        self.vp.mkdir()
        eui.mkdir()
        (new / CP_MI).write_bytes(REL[CP_MI])
        (self.vp / VP_MI).write_bytes(REL[VP_MI])
        (eui / (EUI + ' (v 1).modinfo')).write_bytes(b'never checked\n')
        (new / 'vpproxy.ini').write_bytes(('mode=on\r\npack=1\r\n' + keys).encode('ascii'))


def mods_lines(folder):
    r = text(Path(folder) / 'report.txt').replace('\r\n', '\n')
    m = re.search(r'\n\[mods\][^\n]*\n(.*?)\n\n\[system\]', r, re.S)
    return (m.group(1).split('\n') if m else []), r


def one_dir(root):
    d = sorted(p for p in Path(root).iterdir() if p.is_dir()) if Path(root).is_dir() else []
    return d[0] if len(d) == 1 else None


def lock(path):
    """path opened without any sharing; returns the function that closes it."""
    k = ctypes.WinDLL('kernel32', use_last_error=True)
    k.CreateFileW.restype = ctypes.c_void_p
    k.CreateFileW.argtypes = [ctypes.c_wchar_p, ctypes.c_uint32, ctypes.c_uint32, ctypes.c_void_p, ctypes.c_uint32,
                              ctypes.c_uint32, ctypes.c_void_p]
    k.CloseHandle.argtypes = [ctypes.c_void_p]
    h = k.CreateFileW(str(path), 0x80000000, 0, None, 3, 0, None)
    assert h not in (None, ctypes.c_void_p(-1).value), 'cannot lock %s' % path
    return lambda: k.CloseHandle(h)


def cases(s, tag, crash_unit, fatal_unit, standin, proxy_exe, fake, env_base=None):
    root = s / tag
    root.mkdir(parents=True, exist_ok=True)
    env = ecr.safe_env(None, env_base)
    user = os.environ.get('USERNAME', '')
    changed = b'<Mod id="vp">fixture: one data file more</Mod>\n'

    def change_vp(c):
        (c.vp / VP_MI).write_bytes(changed)

    def extra(c):
        change_vp(c)
        (c.proxy / 'copy.MODINFO').write_bytes(b'a copy\n')

    def no_files(c):
        (c.proxy / CP_MI).unlink()
        (c.vp / VP_MI).unlink()

    def user_folder(c):
        d = c.vp.parent / ('(2) of ' + user)
        d.mkdir()
        (d / 'mine.modinfo').write_bytes(b'mine\n')

    table = [
        ('release', reference(), None, 'Vox Populi data: the files of the Vox Populi 5.5.1 release (2 .modinfo files checked)'),
        ('development', reference(), change_vp, DEV % (1, 2) + VP + '\\' + VP_MI),
        ('extra', reference(), extra, DEV % (2, 3) + CP + '\\copy.MODINFO; ' + VP + '\\' + VP_MI),
        ('no-keys', '', None, NOT_CHECKED + 'vpproxy.ini names no Vox Populi release to compare with'),
        ('dash', 'vp_release=Release-5.5.1\r\nvp_modinfo=-\r\n', change_vp,
         NOT_CHECKED + "the patch's version table has no .modinfo hashes for the Vox Populi 5.5.1 release)"),
        ('bad-list', 'vp_release=Release-5.5.1\r\nvp_modinfo=abc,def\r\n', change_vp, NOT_CHECKED + 'vpproxy.ini names no'),
        ('no-files', reference(), no_files, NOT_CHECKED + 'no .modinfo file found beside the DLL)'),
        ('locked', reference(), lambda c: lock(c.vp / VP_MI), NOT_CHECKED + VP + '\\' + VP_MI + ' could not be read)'),
        ('user-name', reference(), user_folder, DEV % (1, 3) + '(2) of <user>\\mine.modinfo'),
    ]
    # every install first, then the 27 programs, four at a time (each spends its second or two on Windows' adapter and system
    # queries, not on this test's work), then the checks in order
    installs, undo, jobs = {}, [], {}
    try:
        for name, keys, prepare, _want in table:
            for stage, unit in (('exe-crash', crash_unit), ('dll-fatal', fatal_unit)):
                c = installs[name, stage] = Install(root, '%s-%s' % (name, stage), unit, fake, keys)
                done = prepare(c) if prepare else None
                if done:
                    undo.append(done)
        ecr.desk()
        with ThreadPoolExecutor(4) as pool:
            for (name, stage), c in installs.items():
                if stage == 'exe-crash':
                    c.cfg['unit_child_code'] = 'C0000005'
                    jobs[name, stage] = pool.submit(ecr.peer, c, [], env)
                    jobs[name, 'proxy'] = pool.submit(ecr.run_on_desk, proxy_exe, [c.proxy, c.d / 'proxy-reports'],
                                                      c.d / 'proxy.txt', ecr.safe_env())
                else:
                    jobs[name, stage] = pool.submit(dfr.run, c, 'check', standin, env)
    finally:
        for done in undo:
            done()
    for name, _keys, _prepare, want in table:
        got = {}
        prc, pout = jobs[name, 'proxy'].result()
        pfolder = one_dir(installs[name, 'exe-crash'].d / 'proxy-reports')
        for stage, ended in (('exe-crash', 3), ('dll-fatal', dfr.CODE_UD2)):
            rc, out = jobs[name, stage].result()
            folder = one_dir(installs[name, stage].reports)
            if not check('%s %s %s: the server and the proxy each wrote one report' % (tag, name, stage),
                         rc == ended and prc == 0 and folder and pfolder, '%s %s %s %s' % (rc, prc, out[-600:], pout[-600:])):
                continue
            ours, r = mods_lines(folder)
            theirs, _ = mods_lines(pfolder)
            line = ours[0] if ours else ''
            got[stage] = line
            check('%s %s %s: [mods] starts with the line the proxy writes for this install, byte for byte' % (tag, name, stage),
                  line.startswith('Vox Populi data: ') and theirs[:1] == [line], '%r / %r' % (line, theirs[:1]))
            check('%s %s %s: it is the wanted form' % (tag, name, stage), line.startswith(want), line)
            check('%s %s %s: then the text the section had before, and nothing else; the line is there once' % (tag, name, stage),
                  ours[1:] == [NOT_READ[stage]] and r.count('Vox Populi data:') == 1, str(ours))
            check('%s %s %s: no full path in the line, nothing unscrubbed in the report' % (tag, name, stage),
                  line != '' and ':\\' not in line and 'MODS' not in line and not ecr.unscrubbed(folder), '%s %s' % (line, ecr.unscrubbed(folder)))
        check('%s %s: both stages have the same line' % (tag, name), len(got) == 2 and len(set(got.values())) == 1 and
              '' not in got.values(), str(got))


def asan_build(s):
    env = rt.vcvars_env('x64')
    cl = shutil.which('cl', path=env.get('PATH', env.get('Path', ''))) if env else None
    if not check('asan: cl.exe (x64) found', cl is not None):
        return None
    d = s / 'asan-build'
    d.mkdir(parents=True)
    (d / 'canary.cpp').write_text('#include <stdio.h>\n#include <stdlib.h>\nint main() { char* volatile p = (char*)malloc(16);'
                                  ' p[16] = 1; printf("canary NOT caught\\n"); free(p); return 0; }\n', encoding='ascii')
    flags = ['/nologo', '/EHsc', '/W3', '/Zi', '/Oy-', '/fsanitize=address', '/DWIN32_LEAN_AND_MEAN', '/DNOMINMAX',
             '/D_CRT_SECURE_NO_WARNINGS', '/I' + str(REPO / 'server' / 'src')]
    for name, srcs in (('canary', [d / 'canary.cpp']), ('exe_crash_unit', ecr.SRCS), ('dll_fatal_unit', dfr.SRCS)):
        cp = subprocess.run([cl] + flags + [str(x) for x in srcs] + ['/Fe' + str(d / (name + '.exe')), '/Fo' + str(d) + '\\',
                                                                     '/Fd' + str(d / (name + '.pdb'))] + ecr.LIBS,
                            cwd=str(d), env=env, capture_output=True, text=True, errors='replace')
        if not check('asan: %s compiled with MSVC /fsanitize=address (x64)' % name, cp.returncode == 0,
                     (cp.stdout + cp.stderr)[-2000:]):
            return None
    rc, out = ecr.run_on_desk(d / 'canary.exe', [], d / 'canary.txt', env)
    check('asan (negative): the canary\'s heap-buffer-overflow is reported (ASan active)', rc != 0 and 'heap-buffer-overflow' in out,
          out[-600:])
    return d, env


def main():
    ap = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    ap.add_argument('--out', type=Path, required=True)
    ap.add_argument('--asan', action='store_true')
    ap.add_argument('-v', action='store_true')
    a = ap.parse_args()
    rt.VERBOSE = a.v
    s = a.out.resolve()
    shutil.rmtree(s, ignore_errors=True)
    s.mkdir(parents=True)
    try:
        fake, standin = s / 'fake' / 'vp64helper.exe', s / 'standin' / 'dll_fatal_standin.dll'
        crash, fatal = s / 'clang' / 'exe_crash_unit.exe', s / 'clang2' / 'dll_fatal_unit.exe'
        proxy = s / 'proxy' / 'vpdata_proxy.exe'
        proxy.parent.mkdir()
        ok = all([check('build: %s (clang-cl x64, /W3 /WX)' % out.name, *ecr.build_clang(out, srcs, defines=defs))
                  for out, srcs, defs in ((fake, [ecr.FAKE_HELPER], ()), (standin, [dfr.STANDIN], ['/LD']),
                                          (crash, ecr.SRCS, ()), (fatal, dfr.SRCS, ()))])
        if check('build: vpdata_proxy.exe (clang-cl -m32, VC9 headers)', rt.build(proxy, PROXY_SRCS, [])) and ok:
            cases(s, 'clang', crash, fatal, standin, proxy, fake)
            built = asan_build(s) if a.asan else None
            if built:
                d, env = built
                cases(s, 'asan', d / 'exe_crash_unit.exe', d / 'dll_fatal_unit.exe', standin, proxy, fake, env_base=env)
                kinds = r'heap-buffer-overflow|use-after|stack-buffer-overflow|global-buffer-overflow|double-free|attempting free'
                bad = [p for p in (s / 'asan').rglob('*.txt') if re.search(kinds, text(p))]
                check('asan: no memory-error report in any run', not bad, ', '.join(str(p) for p in bad[:5]))
    finally:
        for dk in ecr.DESKS.values():
            dk.close()
    bad = [nm for nm, ok in rt.RESULTS if not ok]
    print('test_report_vpdata: %d/%d checks passed' % (len(rt.RESULTS) - len(bad), len(rt.RESULTS)))
    return 1 if bad else 0


if __name__ == '__main__':
    sys.exit(main())
