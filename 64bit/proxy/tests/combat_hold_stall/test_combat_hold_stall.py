"""Offline test of the combat hold's stalled-queue bound (ticket 5257, fork #49's 88 s hold): two programs against a fake
queue B, nothing played, no game started, nothing of the EXE read.

    python -I proxy/tests/combat_hold_stall/test_combat_hold_stall.py --scratch <empty or new dir> [--no-asan]
        [--src DIR [--old-api] [--before-5778] [--before-5783] [--before-5794] [--before-5798]
         [--before-5806] [--before-5819]] [-v]

1. hold     combat_hold_stall_test.cpp + proxy/src/proxy_combat_hold.cpp, built with VP_COMBAT_HOLD_OFFLINE (as
            proxy/tests/combat_hold/test_combat_hold.py's core).
2. route_s  proxy/tests/route_s_stall/route_s_stall_test.cpp + proxy_route_s.cpp, proxy_combat_hold.cpp,
            proxy_sound_exec.cpp, proxy_effect_player.cpp with their OFFLINE defines (as proxy/tests/route_s/test_route_s.py).
Each on the proxy's toolchain (clang-cl -m32 in the VS 2008 environment, VC9 headers, /MT), run, then run with
--expect-fail (exit 1, one FAIL line, the summary one short); then under MSVC /fsanitize=address (x86), with a canary that
must be caught (COMMON rule 9), under shell/tools/memcap.py.
--src builds against other proxy sources (an exported copy of an older commit's proxy/src); --old-api defines
VP5257_OLD_API there (the checks naming 5257's new functions left out): the failing-first run; --before-5778 the same for
ticket 5778 (VP5778_OLD_API: a standstill of the game's main thread); --before-5783 for ticket 5783 (VP5783_OLD_API: one lost
fight is let go alone). An older one implies the newer ones.
Exit code 0 when every check passes. Outputs only under --scratch. Python 3 standard library only.
Hand-written 2026-12-05 for this repository (GPL-3.0-or-later), after test_combat_hold.py and test_route_s.py.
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

COMMON = REPO / 'shell' / 'common'
EXEBUILD_INCLUDE = REPO / 'exebuild' / 'include'
VCVARSALL = Path(r"C:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvarsall.bat")
RESULTS = []
VERBOSE = False


def units(src, old_api, before_5778=False, before_5783=False, before_5794=False, before_5798=False, before_5806=False,
          before_5819=False, common=COMMON):
    extra = (['VP5257_OLD_API'] if old_api else []) + (['VP5778_OLD_API'] if old_api or before_5778 else []) + \
        (['VP5783_OLD_API'] if old_api or before_5778 or before_5783 else []) + \
        (['VP5794_OLD_API'] if old_api or before_5778 or before_5783 or before_5794 else []) + \
        (['VP5798_OLD_API'] if old_api or before_5778 or before_5783 or before_5794 or before_5798 else []) + \
        (['VP5806_OLD_API'] if old_api or before_5778 or before_5783 or before_5794 or before_5798 or before_5806 else []) + \
        (['VP5819_OLD_API'] if old_api or before_5778 or before_5783 or before_5794 or before_5798 or before_5806 or before_5819 else [])
    return [
        ('hold', 'combat_hold_stall_test', [HERE / 'combat_hold_stall_test.cpp', src / 'proxy_combat_hold.cpp'],
         ['VP_COMBAT_HOLD_OFFLINE'] + extra, [src, common, EXEBUILD_INCLUDE]),
        ('route_s', 'route_s_stall_test',
         [REPO / 'proxy' / 'tests' / 'route_s_stall' / 'route_s_stall_test.cpp', src / 'proxy_route_s.cpp',
          src / 'proxy_combat_hold.cpp', src / 'proxy_sound_exec.cpp', src / 'proxy_effect_player.cpp'],
         ['VP_ROUTE_S_OFFLINE', 'VP_COMBAT_HOLD_OFFLINE', 'VP_SOUND_EXEC_OFFLINE', 'VP_EFFECT_PLAYER_OFFLINE'] + extra,
         [src, common, EXEBUILD_INCLUDE]),
    ]


def check(name, ok, detail=''):
    RESULTS.append((name, bool(ok)))
    print(('ok   ' if ok else 'FAIL ') + name + (('  [' + detail + ']') if (detail and (VERBOSE or not ok)) else ''))
    return ok


def run_unit(argv, prog, label, cwd, env=None, expect_fail=False):
    cp = subprocess.run([str(a) for a in argv] + (['--expect-fail'] if expect_fail else []) + (['-v'] if VERBOSE else []),
                        capture_output=True, text=True, errors='replace', cwd=str(cwd), env=env, timeout=600)
    out = cp.stdout + cp.stderr
    m = re.search(prog + r': (\d+)/(\d+) checks passed', out)
    if expect_fail:
        return check('%s (negative, --expect-fail): exit code 1, one FAIL line, the summary one short' % label,
                     cp.returncode == 1 and m and int(m.group(2)) - int(m.group(1)) == 1 and out.count('FAIL line') == 1,
                     'exit %d; %s' % (cp.returncode, out[-1500:]))
    for ln in out.splitlines():
        if ln.startswith('FAIL') or ln.startswith('    ') and VERBOSE:
            print('    ' + ln)
    return check('%s: %s' % (label, m.group(0) if m else 'no summary line (exit %d)' % cp.returncode),
                 cp.returncode == 0 and m and m.group(1) == m.group(2) and 'AddressSanitizer' not in out, out[-2000:])


def test_proxy_toolchain(s, us):
    for label, prog, sources, defs, incs in us:
        d = s / ('proxy-' + label)
        d.mkdir(parents=True, exist_ok=True)
        exe = d / (prog + '.exe')
        cp = tc.run_in_env('x86', [tc.CLANG, '-m32', '/MT', '/O2', '/EHsc', '-Wno-everything', '-fuse-ld=lld'] +
                           ['/D' + x for x in defs] + ['/I' + str(i) for i in incs] + [str(x) for x in sources] +
                           ['/Fe' + str(exe)], cwd=str(d))
        if not check('%s, proxy toolchain: built (clang-cl -m32, VC9 headers)' % label, cp.returncode == 0 and exe.exists(),
                     (cp.stdout + cp.stderr)[-3000:]):
            continue
        run_unit([exe], prog, '%s, proxy toolchain' % label, d)
        run_unit([exe], prog, '%s, proxy toolchain' % label, d, expect_fail=True)


def vcvars_env(arch):
    out = subprocess.run('call "%s" %s >nul && set' % (VCVARSALL, arch), shell=True, capture_output=True, text=True,
                         env=dict(os.environ, VSCMD_SKIP_SENDTELEMETRY='1'))
    if out.returncode:
        return None
    env = {}
    for line in out.stdout.splitlines():
        k, sep, v = line.partition('=')
        if sep and k:
            env[k] = v
    return env


def test_asan(s, us):
    env = vcvars_env('x86')
    if not check('asan: vcvarsall x86', env is not None):
        return
    cl = shutil.which('cl', path=env.get('PATH', env.get('Path', '')))
    if not check('asan: cl.exe found', cl is not None):
        return
    d = s / 'asan'
    d.mkdir(parents=True, exist_ok=True)
    (d / 'canary.cpp').write_text('#include <stdio.h>\n#include <stdlib.h>\nint main() { char* volatile p = (char*)malloc(16);'
                                  ' p[16] = 1; printf("canary NOT caught\\n"); free(p); return 0; }\n', encoding='ascii')
    cp = subprocess.run([cl, '/nologo', '/Zi', '/Od', '/fsanitize=address', str(d / 'canary.cpp'), '/Fe' + str(d / 'canary.exe'),
                         '/Fo' + str(d) + '\\', '/Fd' + str(d / 'canary.pdb')], cwd=str(d), env=env, capture_output=True,
                        text=True, errors='replace')
    if not check('asan: canary.exe compiled with MSVC /fsanitize=address', cp.returncode == 0, (cp.stdout + cp.stderr)[-2000:]):
        return
    memcap = [sys.executable, '-I', str(REPO / 'shell' / 'tools' / 'memcap.py'), '--mb', '2048', '--']
    cp = subprocess.run(memcap + [str(d / 'canary.exe')], cwd=str(d), env=env, capture_output=True, text=True,
                        errors='replace')
    check('asan (negative): the canary\'s heap-buffer-overflow is reported (ASan active)',
          cp.returncode != 0 and 'heap-buffer-overflow' in cp.stdout + cp.stderr, (cp.stdout + cp.stderr)[-800:])
    for label, prog, sources, defs, incs in us:
        o = d / label
        o.mkdir(parents=True, exist_ok=True)
        exe = o / (prog + '.exe')
        flags = ['/nologo', '/EHsc', '/W3', '/Zi', '/Oy-', '/fsanitize=address', '/D_CRT_SECURE_NO_WARNINGS'] + \
            ['/D' + x for x in defs] + ['/I' + str(i) for i in incs]
        cp = subprocess.run([cl] + flags + [str(x) for x in sources] + ['/Fe' + str(exe), '/Fo' + str(o) + '\\',
                                                                         '/Fd' + str(o / (prog + '.pdb'))],
                            cwd=str(o), env=env, capture_output=True, text=True, errors='replace')
        if not check('%s, asan: compiled with MSVC /fsanitize=address' % label, cp.returncode == 0,
                     (cp.stdout + cp.stderr)[-2000:]):
            continue
        run_unit(memcap + [exe], prog, '%s, asan' % label, o, env=env)


def main():
    global VERBOSE
    ap = argparse.ArgumentParser(description=__doc__.split('\n\n')[0])
    ap.add_argument('--scratch', required=True, type=Path)
    ap.add_argument('--no-asan', action='store_true')
    ap.add_argument('--src', type=Path, help='the proxy sources to test (default: proxy/src)')
    ap.add_argument('--old-api', action='store_true', help='define VP5257_OLD_API (sources before 5257)')
    ap.add_argument('--before-5778', action='store_true', help='define VP5778_OLD_API (sources before 5778)')
    ap.add_argument('--before-5783', action='store_true', help='define VP5783_OLD_API (sources before 5783)')
    ap.add_argument('--before-5794', action='store_true', help='define VP5794_OLD_API (sources before 5794)')
    ap.add_argument('--before-5798', action='store_true', help='define VP5798_OLD_API (sources before 5798)')
    ap.add_argument('--before-5806', action='store_true', help='define VP5806_OLD_API (sources before 5806)')
    ap.add_argument('--before-5819', action='store_true', help='define VP5819_OLD_API (sources before 5819)')
    ap.add_argument('--common', help='another shell/common (a mutated copy; 5806)')
    ap.add_argument('-v', action='store_true')
    a = ap.parse_args()
    VERBOSE = a.v
    src = a.src.resolve() if a.src else REPO / 'proxy' / 'src'
    us = units(src, a.old_api, a.before_5778, a.before_5783, a.before_5794, a.before_5798, a.before_5806, a.before_5819,
               Path(a.common).resolve() if a.common else COMMON)
    s = a.scratch.resolve()
    s.mkdir(parents=True, exist_ok=True)
    # no absolute path of the repository in the output (it names the user folder; result files are committed)
    try:
        shown = '<repo>\\' + str(src.relative_to(REPO))
    except ValueError:
        shown = '<a copy>\\' + src.name
    print('sources: %s%s' % (shown, ' (VP5257_OLD_API)' if a.old_api else ' (VP5778_OLD_API)' if a.before_5778 else
                              ' (VP5783_OLD_API)' if a.before_5783 else ''))
    test_proxy_toolchain(s, us)
    if not a.no_asan:
        test_asan(s, us)
    bad = [n for n, ok in RESULTS if not ok]
    print('test_combat_hold_stall: %d/%d passed' % (len(RESULTS) - len(bad), len(RESULTS)))
    return 1 if bad else 0


if __name__ == '__main__':
    sys.exit(main())
