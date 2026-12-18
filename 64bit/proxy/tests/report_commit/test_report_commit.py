"""Ticket 5662 (from 5659, fork #99): the error report and the vp64helper bug report print the system's commit charge and
limit and the page file setting beside their physical memory line (shell/common/vp_commit.h). Offline; nothing is played,
no game and no helper is started.

    python -I proxy/tests/report_commit/test_report_commit.py --scratch <empty or new dir> [--no-asan] [-v]

1. source   proxy/src/proxy_report.cpp and proxy/helper/vp64helper.cpp include the header by path and add
            VpCommit::Line(ms) right after their "memory: physical" line, inside the same GlobalMemoryStatusEx success.
2. build    report_commit_unit.cpp in the proxy's toolchain (clang-cl -m32, VC9 headers, /MT, /W3: as proxy_report.cpp
            and vp64helper.cpp) and in the server's (clang-cl -m64, /W3 /WX); no warning in the header or the unit.
3. format   each build: the page file setting from PagingFiles' bytes (system managed, per drive, fixed, a range, two
            files, the 8-entry cap; only the drive letter, never a folder), the line's numbers (MB, rounded down, a
            charge never below 0), and the registry read with stubs (the key and value it asks for, read only, the key
            closed; the negatives: no advapi32, the key or the value missing, access denied, a DWORD, a value too long).
4. real     each build on this machine: the limit equals ctypes' GlobalMemoryStatusEx ullTotalPageFile (MB), the charge
            is total - avail of the same call, and the setting equals this script's own reading of the PagingFiles value
            (winreg); the line has no backslash (no path).
5. asan     the unit once more under MSVC /fsanitize=address (x64) with a canary that must be caught (COMMON rule 9).
Exit code 0 when every check passes. Outputs only under --scratch. Python 3 standard library only.
"""
import argparse
import ctypes
import os
import re
import shutil
import subprocess
import sys
import winreg
from pathlib import Path

HERE = Path(__file__).resolve().parent
REPO = HERE.parents[2]
sys.path.insert(0, str(REPO / 'proxy' / 'tools'))
import test_proxy_rt as rt  # noqa: E402  (toolchain, hidden desktops, OnDesktop, vcvarsall)

UNIT = HERE / 'report_commit_unit.cpp'
HEADER = REPO / 'shell' / 'common' / 'vp_commit.h'
CALLERS = {
    'proxy/src/proxy_report.cpp': '../../shell/common/vp_commit.h',
    'proxy/helper/vp64helper.cpp': '../../shell/common/vp_commit.h',
}
RESULTS = []
VERBOSE = False
DESKS = {}
NU = 'not understood'
PF_CASES = {
    'auto': 'system managed',
    'auto-lower': 'system managed',
    'sys-c': 'system managed on C:',
    'sys-c-00': 'system managed on C:',
    'fixed': 'fixed 16384 MB on C:',
    'range': '2048 to 8192 MB on D:',
    'two': 'fixed 16384 MB on F:, 2432 to 4096 MB on C:',
    'folder': NU,
    'deep': 'fixed 4096 MB on E:',
    'nt-prefix': 'fixed 1024 MB on C:',
    'tabs': 'fixed 512 MB on G:',
    'empty': 'none',
    'zero-bytes': 'none',
    'null': 'none',
    'no-terminator': 'fixed 300 MB on C:',
    'one-number': NU,
    'three-numbers': NU,
    'letters': NU,
    'no-colon': NU,
    'colon-first': NU,
    'bad-drive': NU,
    'auto-sized': NU,
    'too-big': NU,
    'many': ', '.join('fixed %d MB on %s:' % (n, chr(ord('A') + n - 1)) for n in range(1, 9)) + ' and 2 more',
}
MB = 1 << 20


def line(total, avail, pf):
    return 'commit: charge %d MB of limit %d MB (page file: %s)' % ((max(total - avail, 0)) >> 20, total >> 20, pf)


LINE_CASES = {
    'fork99-like': line(30000 * MB, 50 * MB, 'system managed'),
    'exact': line(41234567890, 1234567890, 'fixed 16384 MB on F:, 2432 to 4096 MB on C:'),
    'round-down': line(3 * MB + 999999, 0, 'none'),
    'avail-over-total': line(1 << 30, 2 << 30, 'system managed on C:'),
    'zero': line(0, 0, 'not readable (error 2)'),
}
READ_CASES = {  # name: (text, key, value, closed)
    'no-advapi32': ('not readable (advapi32 not available)', 'none', 'none', 0),
    'open-fails': ('not readable (error 2)', 'ok', 'none', 0),
    'access-denied': ('not readable (error 5)', 'ok', 'none', 0),
    'no-value': ('not readable (error 2)', 'ok', 'ok', 1),
    'dword': ('not readable (type 4)', 'ok', 'ok', 1),
    'multi': ('fixed 8192 MB on C:', 'ok', 'ok', 1),
    'sz': ('system managed', 'ok', 'ok', 1),
    'empty-value': ('none', 'ok', 'ok', 1),
    'too-long': ('not readable (error 234)', 'ok', 'ok', 1),
}


def check(name, ok, detail=''):
    RESULTS.append((name, bool(ok)))
    print(('ok   ' if ok else 'FAIL ') + name + (('  [' + str(detail) + ']') if (detail and (VERBOSE or not ok)) else ''))
    return ok


def desk():
    return DESKS.setdefault('d', rt.desktops.HiddenDesktop('C5T5662'))


def text(p):
    try:
        return Path(p).read_bytes().decode('utf-8', errors='replace').replace('\r\n', '\n')
    except OSError:
        return ''


def run(exe, out, env=None, timeout=60):
    p = rt.OnDesktop(desk().name, [str(exe)], dict(env if env is not None else os.environ), out, cwd=Path(exe).parent)
    rc = p.wait(timeout)
    return rc, p.text()


def py_entry(e):
    """An independent reading of one PagingFiles entry (the header's table, written again)."""
    m = re.match(r'^(?:\\\?\?\\)?([A-Za-z?]):\S*((?:[ \t]+\S+)*)$', e)
    if not m:
        return NU
    drive, nums = m.group(1).upper(), m.group(2).split()
    if not all(n.isdigit() and int(n) <= 0xFFFFFFFF for n in nums) or len(nums) not in (0, 2):
        return NU
    a, b = (int(nums[0]), int(nums[1])) if nums else (0, 0)
    if drive == '?':
        return 'system managed' if a == 0 and b == 0 else NU
    if a == 0 and b == 0:
        return 'system managed on %s:' % drive
    return ('fixed %d MB on %s:' % (a, drive)) if a == b else ('%d to %d MB on %s:' % (a, b, drive))


def py_page_file():
    try:
        with winreg.OpenKey(winreg.HKEY_LOCAL_MACHINE, r'SYSTEM\CurrentControlSet\Control\Session Manager\Memory Management',
                            0, winreg.KEY_QUERY_VALUE) as k:
            v, _t = winreg.QueryValueEx(k, 'PagingFiles')
    except OSError as e:
        return 'not readable (error %d)' % (e.winerror or 0)
    entries = [x.strip() for x in (v if isinstance(v, list) else [v]) if x and x.strip()]
    if not entries:
        return 'none'
    out = ', '.join(py_entry(x) for x in entries[:8])
    return out + (' and %d more' % (len(entries) - 8) if len(entries) > 8 else '')


def py_memory():
    class MS(ctypes.Structure):
        _fields_ = [('dwLength', ctypes.c_ulong), ('dwMemoryLoad', ctypes.c_ulong), ('ullTotalPhys', ctypes.c_ulonglong),
                    ('ullAvailPhys', ctypes.c_ulonglong), ('ullTotalPageFile', ctypes.c_ulonglong),
                    ('ullAvailPageFile', ctypes.c_ulonglong), ('ullTotalVirtual', ctypes.c_ulonglong),
                    ('ullAvailVirtual', ctypes.c_ulonglong), ('ullAvailExtendedVirtual', ctypes.c_ulonglong)]
    m = MS()
    m.dwLength = ctypes.sizeof(MS)
    return m if ctypes.windll.kernel32.GlobalMemoryStatusEx(ctypes.byref(m)) else None


def source_checks():
    for rel, inc in CALLERS.items():
        src = text(REPO / rel)
        at = src.find('"memory: physical ')
        block = src[max(0, src.rfind('if (GlobalMemoryStatusEx(&ms))', 0, at)):at + 400] if at >= 0 else ''
        tail = src[at:at + 400] if at >= 0 else ''
        check('source %s: includes %s; VpCommit::Line(ms) right after its "memory: physical" line, inside the same '
              'GlobalMemoryStatusEx success' % (rel, inc),
              ('#include "%s"' % inc) in src and src.count('"memory: physical ') == 1 and
              block.startswith('if (GlobalMemoryStatusEx(&ms))\n\t{') and
              re.search(r'\\n",[^;]*;\s*s \+= VpCommit::Line\(ms\);', tail) is not None and
              src.count('VpCommit::Line(') == 1, tail[:300])


def build(s, arch):
    d = s / arch
    d.mkdir(parents=True, exist_ok=True)
    exe = d / 'report_commit_unit.exe'
    if arch == 'x86':   # the proxy's and the helper's toolchain
        cmd = [rt.tc.CLANG, '-m32', '/MT', '/O2', '/EHsc', '/W3', '-fuse-ld=lld', '/D_CRT_SECURE_NO_WARNINGS']
    else:               # the server's (test_exe_crash_report.py build_clang)
        cmd = [rt.tc.CLANG, '-m64', '/MD', '/O2', '/EHsc', '/std:c++14', '/W3', '/WX', '/DWIN32_LEAN_AND_MEAN',
               '/DNOMINMAX', '/D_CRT_SECURE_NO_WARNINGS', '-fuse-ld=lld']
    cp = rt.tc.run_in_env(arch, cmd + [str(UNIT), '/Fe' + str(exe)], cwd=str(d))
    out = (cp.stdout + cp.stderr)[-3000:]
    ok = check('build %s: report_commit_unit.cpp with vp_commit.h (%s)' % (
        arch, 'clang-cl -m32, VC9 headers, /MT, /W3' if arch == 'x86' else 'clang-cl -m64, /W3 /WX'),
        cp.returncode == 0 and exe.exists(), out)
    warn = [ln for ln in out.splitlines() if 'warning' in ln and ('vp_commit' in ln or 'report_commit' in ln)]
    check('build %s: no warning in the header or the unit' % arch, not warn, '\n'.join(warn))
    return exe if ok else None


def unit_checks(exe, tag, s, env=None):
    rc, out = run(exe, s / ('unit-%s.txt' % tag), env)
    check('%s: exit 0%s' % (tag, ', no AddressSanitizer report' if env is not None else ''),
          rc == 0 and 'AddressSanitizer' not in out, '%s %s' % (rc, out[-500:]))
    pf = {m.group(1): m.group(2) for m in re.finditer(r'(?m)^PF ([^|]+)\|(.*?)\r?$', out)}
    for name, want in PF_CASES.items():
        check('%s page file %s: "%s"' % (tag, name, want), pf.get(name) == want, pf.get(name))
    check('%s page file: no case prints a backslash (no folder)' % tag, pf and not any('\\' in v for v in pf.values()))
    ln = {m.group(1): (m.group(2), m.group(3)) for m in re.finditer(r'(?m)^LINE ([^|]+)\|(.*?)\|nl=(\d)\r?$', out)}
    for name, want in LINE_CASES.items():
        check('%s line %s: "%s", one newline' % (tag, name, want), ln.get(name) == (want, '1'), ln.get(name))
    rd = {m.group(1): (m.group(2), m.group(3), m.group(4), int(m.group(5)))
          for m in re.finditer(r'(?m)^READ ([^|]+)\|(.*?)\|key=(\w+)\|value=(\w+)\|closed=(\d+)\r?$', out)}
    for name, want in READ_CASES.items():
        check('%s read %s: "%s"; key %s, value %s, closed %d' % ((tag, name) + want), rd.get(name) == want, rd.get(name))
    m = re.search(r'(?m)^REAL total=(\d+)\|avail=(\d+)\|(.*?)\r?$', out)
    if not check('%s real: the REAL line' % tag, m is not None, out[-500:]):
        return
    total, avail, got = int(m.group(1)), int(m.group(2)), m.group(3)
    pm = py_memory()
    want_pf = py_page_file()
    check('%s real: the limit is GlobalMemoryStatusEx ullTotalPageFile as Python reads it (%s MB)' % (
        tag, pm.ullTotalPageFile >> 20 if pm else '?'),
        pm is not None and abs(total - (pm.ullTotalPageFile >> 20)) <= 64, '%d vs %s' % (total, pm and pm.ullTotalPageFile >> 20))
    want = 'commit: charge %d MB of limit %d MB (page file: %s)' % (
        ((total << 20) - (avail << 20)) >> 20 if total >= avail else 0, total, want_pf)
    # the unit's line rounds from bytes, the REAL numbers are already in MB: the charge may differ by one
    mm = re.match(r'^commit: charge (\d+) MB of limit (\d+) MB \(page file: (.*)\)$', got)
    check('%s real: "%s" (charge = total - avail of the same call, within 1 MB; the setting as winreg reads it)' % (tag, want),
          mm is not None and int(mm.group(2)) == total and abs(int(mm.group(1)) - (total - avail)) <= 1 and
          mm.group(3) == want_pf, got)
    check('%s real: no backslash in the line (no path)' % tag, '\\' not in got, got)


def asan(s):
    env = rt.vcvars_env('x64')
    if not check('asan: vcvarsall x64', env is not None):
        return
    cl = shutil.which('cl', path=env.get('PATH', env.get('Path', '')))
    if not check('asan: cl.exe found', cl is not None):
        return
    d = s / 'asan'
    d.mkdir(parents=True, exist_ok=True)
    (d / 'canary.cpp').write_text('#include <stdio.h>\n#include <stdlib.h>\nint main() { char* volatile p = (char*)malloc(16);'
                                  ' p[16] = 1; printf("canary NOT caught\\n"); free(p); return 0; }\n', encoding='ascii')
    for exe, src, fl in (('canary.exe', d / 'canary.cpp', ['/nologo', '/Zi', '/Od', '/fsanitize=address']),
                         ('report_commit_unit.exe', UNIT, ['/nologo', '/EHsc', '/W3', '/Zi', '/Oy-', '/fsanitize=address',
                                                           '/D_CRT_SECURE_NO_WARNINGS'])):
        cp = subprocess.run([cl] + fl + [str(src), '/Fe' + str(d / exe), '/Fo' + str(d) + '\\',
                                         '/Fd' + str(d / (exe + '.pdb'))], cwd=str(d), env=env, capture_output=True,
                            text=True, errors='replace')
        if not check('asan: %s compiled with MSVC /fsanitize=address (x64)' % exe, cp.returncode == 0,
                     (cp.stdout + cp.stderr)[-2000:]):
            return
    rc, out = run(d / 'canary.exe', d / 'canary.txt', env)
    check('asan (negative): the canary\'s heap-buffer-overflow is reported (ASan active)',
          rc != 0 and 'heap-buffer-overflow' in out, out[-600:])
    unit_checks(d / 'report_commit_unit.exe', 'x64-asan', d, env)   # vcvars' PATH: the ASan runtime DLL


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
        check('header exists: %s' % HEADER.relative_to(REPO), HEADER.is_file())
        source_checks()
        for arch in ('x86', 'x64'):
            exe = build(s, arch)
            if exe:
                unit_checks(exe, arch, s)
        if not a.no_asan:
            asan(s)
    finally:
        for dk in DESKS.values():
            dk.close()
    bad = [nm for nm, ok in RESULTS if not ok]
    print('test_report_commit: %d/%d checks passed' % (len(RESULTS) - len(bad), len(RESULTS)))
    return 1 if bad else 0


if __name__ == '__main__':
    sys.exit(main())
