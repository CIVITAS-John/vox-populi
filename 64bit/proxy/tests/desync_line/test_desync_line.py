"""Ticket 6047: offline test of proxy/src/proxy_desync_line.cpp: exactly Vox Populi's out-of-sync chat sentence gets VP64's
words, every other chat text of the DLL passes byte for byte. No game is started, nothing of the EXE is read.

    python -I proxy/tests/desync_line/test_desync_line.py --scratch <new dir> [--gen <gen_runtime.py --out of this tree>] [-v]

1. today    desync_line_unit.cpp with -DDESYNC_LINE_TODAY (nothing rewritten): every [6047] check fails, no other does.
2. proxy    the proxy's toolchain (clang-cl -m32, VC9 headers): every check passes.
3. faults   three planted faults in a copy of the source, each must be caught: the length not compared (a prefix is
            enough), the target and player swapped, the page of Vox Populi left in the words.
4. asan     the same under MSVC /fsanitize=address (x86), with a canary that must be caught, under shell/tools/memcap.py.
5. gen      (with --gen) the generated dispatch calls the hook and keeps the forwarder.
Exit code 0 when every check passes. Outputs only under --scratch. Python 3 standard library only. GPL-3.0-or-later.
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
sys.path.insert(0, str(REPO / 'proxy' / 'gen'))
import toolchain as tc  # noqa: E402

UNIT, SRC, MARSHAL = HERE / 'desync_line_unit.cpp', REPO / 'proxy/src/proxy_desync_line.cpp', REPO / 'ipc/src/marshal.cpp'
INC = '/I' + str(REPO / 'ipc' / 'include')
VCVARSALL = Path(r"C:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvarsall.bat")
FAULTS = {
    'length': ('len == strlen(kVpLines[i]) && memcmp(s, kVpLines[i], len) == 0',
               'len >= strlen(kVpLines[i]) && memcmp(s, kVpLines[i], strlen(kVpLines[i])) == 0'),
    'swapped': ('out.i32(target);\n\tout.i32(player);', 'out.i32(player);\n\tout.i32(target);'),
    'page': ('VoxPopuliTeam/VP64/issues', 'VoxPopuliTeam/Vox-Populi/issues'),
}
RESULTS = []
VERBOSE = False


def check(name, ok, detail=''):
    RESULTS.append(bool(ok))
    print(('ok   ' if ok else 'FAIL ') + name + (('  [' + detail + ']') if detail and (VERBOSE or not ok) else ''))
    return ok


def clang(d, unit, defines=()):
    d.mkdir(parents=True, exist_ok=True)
    exe = d / 'desync_line_unit.exe'
    cp = tc.run_in_env('x86', [tc.CLANG, '-m32', '/MT', '/O2', '/EHsc', '-Wno-everything', '-fuse-ld=lld', INC] +
                       ['/D' + x for x in defines] + [str(unit), str(MARSHAL), '/Fe' + str(exe)], cwd=str(d))
    return cp.returncode == 0 and exe.exists(), exe, (cp.stdout + cp.stderr)[-3000:]


def run(argv, env=None):
    cp = subprocess.run([str(x) for x in argv], capture_output=True, text=True, errors='replace', env=env, timeout=120)
    out = cp.stdout + cp.stderr
    fails = [ln[5:] for ln in out.splitlines() if ln.startswith('FAIL ')]
    m = re.search(r'desync_line_unit: (\d+)/(\d+) checks passed', out)
    return cp.returncode, out, fails, m


def green(label, res):
    rc, out, fails, m = res
    check('%s: %s' % (label, m.group(0) if m else 'no summary line (exit %d)' % rc),
          rc == 0 and m and m.group(1) == m.group(2) and int(m.group(2)) >= 25 and 'AddressSanitizer' not in out,
          '; '.join(fails) or out[-1500:])


def vcvars():
    out = subprocess.run('call "%s" x86 >nul && set' % VCVARSALL, shell=True, capture_output=True, text=True,
                         env=dict(os.environ, VSCMD_SKIP_SENDTELEMETRY='1'))
    return dict(ln.split('=', 1) for ln in out.stdout.splitlines() if ln[:1] not in ('', '=') and '=' in ln)


def asan(d):
    d.mkdir(parents=True, exist_ok=True)
    env = vcvars()
    cl = shutil.which('cl', path=env.get('PATH', env.get('Path', '')))
    if not check('asan: cl.exe found', cl):
        return
    (d / 'canary.cpp').write_text('#include <stdlib.h>\nint main() { char* volatile p = (char*)malloc(16); p[16] = 1; '
                                  'free(p); return 0; }\n', encoding='ascii')
    cap = [sys.executable, '-I', REPO / 'shell' / 'tools' / 'memcap.py', '--mb', '2048', '--']
    for name, srcs in (('canary', [d / 'canary.cpp']), ('desync_line_unit', [UNIT, MARSHAL])):
        cp = subprocess.run([cl, '/nologo', '/EHsc', '/W3', '/Zi', '/Od', '/fsanitize=address', INC] + [str(x) for x in srcs] +
                            ['/Fe' + str(d / (name + '.exe')), '/Fo' + str(d) + '\\', '/Fd' + str(d / (name + '.pdb'))],
                            cwd=str(d), env=env, capture_output=True, text=True, errors='replace')
        if not check('asan: %s compiled' % name, cp.returncode == 0, (cp.stdout + cp.stderr)[-2000:]):
            return
    rc, out, _, _ = run(cap + [d / 'canary.exe'], env)
    check('asan (negative): the canary is reported', rc != 0 and 'heap-buffer-overflow' in out, out[-800:])
    green('asan', run(cap + [d / 'desync_line_unit.exe'], env))


def main():
    global VERBOSE
    ap = argparse.ArgumentParser(description=__doc__.split('\n\n')[0])
    ap.add_argument('--scratch', required=True, type=Path)
    ap.add_argument('--gen', type=Path)
    ap.add_argument('-v', action='store_true')
    a = ap.parse_args()
    VERBOSE = a.v
    s = a.scratch.resolve()
    ok, exe, log = clang(s / 'today', UNIT, ['DESYNC_LINE_TODAY'])
    if check('today: built', ok, log):
        rc, _, fails, m = run([exe])
        check('today (failing first): the five [6047] checks fail and no other',
              rc == 1 and m and len(fails) == 5 and all(f.startswith('[6047]') for f in fails), '; '.join(fails))
    ok, exe, log = clang(s / 'proxy', UNIT)
    if check('proxy toolchain: built', ok, log):
        green('proxy toolchain', run([exe]))
    src = SRC.read_text(encoding='utf-8')
    for name, (old, new) in FAULTS.items():
        d = s / ('fault-' + name)
        d.mkdir(parents=True, exist_ok=True)
        n = src.count(old)
        (d / 'proxy_desync_line.cpp').write_text(src.replace(old, new), encoding='utf-8')
        (d / 'unit.cpp').write_text(UNIT.read_text(encoding='utf-8').replace('../../src/proxy_desync_line.cpp',
                                                                             'proxy_desync_line.cpp'), encoding='utf-8')
        ok, exe, log = clang(d, d / 'unit.cpp')
        rc, _, fails, m = run([exe]) if ok else (0, '', [], None)
        check('fault "%s" is caught' % name, n == 1 and ok and rc == 1 and m and fails, '%d places; %s' % (n, log or fails))
        if VERBOSE:
            print('     ' + '; '.join(fails))
    asan(s / 'asan')
    if a.gen:
        t = ''.join(p.read_text(encoding='utf-8') for p in sorted((a.gen / 'proxy').glob('*.cpp')))
        m = re.search(r'case kM_ICvEngineUtility4_sendChat:.*?\n    case ', t, re.S)
        check('gen: the dispatch of sendChat calls the hook', m and 'EngHook_ICvEngineUtility4_sendChat(' in m.group(0))
        check('gen: the forwarder makes the EXE call', re.search(
            r'bool EngFwd_ICvEngineUtility4_sendChat\([^{]*\{.*?->sendChat\(a_szChatString, a_eTargetType, a_toWho\)', t, re.S))
    print('test_desync_line: %d/%d passed' % (sum(RESULTS), len(RESULTS)))
    return 0 if all(RESULTS) else 1


if __name__ == '__main__':
    sys.exit(main())
