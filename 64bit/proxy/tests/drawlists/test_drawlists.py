"""Offline test of the freeing of the EXE's left-behind draw lists (tickets 5791 and 5824, K85): proxy/src/proxy_drawlists.cpp, driven by
drawlists_test.cpp on a fake EXE image laid from the build table and a small model of the renderer's lists and pools. No
game is started and nothing of the EXE is read. Written 2026-12-18 after proxy/tests/label_guard/test_label_guard.py;
every run of the program is on a hidden desktop (COMMON rule 14).

    python -I proxy/tests/drawlists/test_drawlists.py --scratch <dir> [--no-asan] [--no-mutants] [--old DIR] [-v]

Needs the local build tables of this checkout's catalogue (setting exe_tables / C5_EXE_TABLES; tools/exebuild/
gen_table.py for both builds): the emitted vp_exe_tables.gen.h goes to <scratch>/gen-exebuild.

1. proxy    built with the proxy's toolchain (clang-cl -m32, VC9 headers, /MT, /W3, no warning in proxy_drawlists.*),
            run in full, then with --expect-fail (the program's own failure path: exit 1, one FAIL line, one short).
2. mutants  proxy_drawlists.cpp with one rule taken out, in <scratch> only; the program must fail in the named case:
            age      a chain counts as dead although its lists are reachable: the window sees them change, nothing goes back
            alone    a single unused list counts as a chain: City's lists go
            double   a list two others lead to is not noticed
            into     a chain that leads into a list in use is not noticed
            unjudged a pool without any live list is judged
            window   no wait for submitted frames
            frame    the last frame's lists are not looked at
            same     the entries are not compared with the window's first look
            swaps    frames are counted by the swap of a live list's halves (the first version, MC-B #49051)
            blocks   the owner of a memory block is not looked up
            city     City's chain is not marked as in use (the crash of 5824's first live run)
            part     the look at the start takes a part of a set
            newest   the rule before 5824 that the highest number is always in use
            holders  a second holder is not noticed
            answer   the release's answer is not looked at
            order    a chain is given back from its end
            ended    nobody looks whether the EXE ended the lists
            reused   a number that is out again counts as the list given back
            exists   the entry says what exists, not the count
            start    no look at the proxy's start
            never    the look at the start takes sets that were drawn with
            idle     no look after the sweep when the next number stands still
   With --old DIR (proxy_drawlists.cpp and .h from before 5824): that code must fail the cases of 5824.
3. asan     the same as 1 under MSVC /fsanitize=address (x86), with a canary that must be caught (COMMON rule 9).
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
sys.path.insert(0, str(REPO / 'proxy' / 'tools'))
import test_proxy_rt as rt  # noqa: E402  (toolchain, hidden desktops, OnDesktop, vcvarsall, exebuild_flags)

SRC = REPO / 'proxy' / 'src'
SOURCES = [HERE / 'drawlists_test.cpp', SRC / 'proxy_drawlists.cpp']
EXE = 'drawlists_test.exe'
OBSERVED = ['--observed', str(REPO / 'server' / 'evidence' / '5791' / 'observed-game3.txt')]
RESULTS = []
VERBOSE = False
DESKS = {}


def check(name, ok, detail=''):
    RESULTS.append((name, bool(ok)))
    print(('ok   ' if ok else 'FAIL ') + name + (('  [' + str(detail) + ']') if (detail and (VERBOSE or not ok)) else ''))
    return ok


def desk():
    return DESKS.setdefault('d', rt.desktops.HiddenDesktop('C5T5791'))


def run(argv, out, cwd, env=None, timeout=300):
    e = dict(env) if env is not None else dict(os.environ)
    p = rt.OnDesktop(desk().name, [str(a) for a in argv], e, out, cwd=cwd)
    rc = p.wait(timeout)
    return rc, p.text()


def run_unit(argv, label, cwd, out, env=None, expect_fail=False):
    rc, text = run(list(argv) + OBSERVED + (['--expect-fail'] if expect_fail else []) + (['-v'] if VERBOSE else []), out, cwd, env)
    m = re.search(r'drawlists_test: (\d+)/(\d+) checks passed', text)
    if expect_fail:
        return check('%s (negative, --expect-fail): exit code 1, one FAIL line, the summary one short' % label,
                     rc == 1 and m and int(m.group(2)) - int(m.group(1)) == 1 and text.count('FAIL line') == 1,
                     'exit %s; %s' % (rc, text[-1500:]))
    for ln in text.splitlines():
        if ln.startswith('FAIL') or ln.startswith('measure:') or ln.startswith('note:') or VERBOSE:
            print('    ' + ln)
    ok = check('%s: %s' % (label, m.group(0) if m else 'no summary line (exit %s)' % rc),
               rc == 0 and m and m.group(1) == m.group(2) and 'AddressSanitizer' not in text, text[-2000:])
    return ok


def test_proxy_toolchain(s):
    d = s / 'proxy'
    d.mkdir(parents=True, exist_ok=True)
    exe = d / EXE
    cp = rt.tc.run_in_env('x86', [rt.tc.CLANG, '-m32', '/MT', '/O2', '/EHsc', '/W3', '-fuse-ld=lld', '/D_CRT_SECURE_NO_WARNINGS'] +
                          ['/I' + str(SRC)] + rt.exebuild_flags(s) + [str(x) for x in SOURCES] + ['/Fe' + str(exe)],
                          cwd=str(d))
    out = cp.stdout + cp.stderr
    if not check('proxy toolchain: built (clang-cl -m32, VC9 headers, /MT, /W3)', cp.returncode == 0 and exe.exists(), out[-3000:]):
        return
    warn = [ln for ln in out.splitlines() if 'proxy_drawlists' in ln and 'warning' in ln]
    check('proxy toolchain: no warning in proxy_drawlists.cpp or .h', not warn, '\n'.join(warn))
    run_unit([exe], 'proxy toolchain', d, s / 'unit.out')
    run_unit([exe], 'proxy toolchain', d, s / 'unit_fail.out', expect_fail=True)


# (name, the text taken out, what stands in its place, a piece of a FAIL line or None: the program may also fault)
MUTANTS = (
    ('age', ' || g_look.isLive[head] || leads[head] != 0', ' || leads[head] != 0', 'frees 0 sets'),
    ('alone', ' || g_now[head].link == 0) continue;', ') continue;', 'City'),
    ('double', 'if (leads[to] != 1) return', 'if (leads[to] == 77) return', 'two lists lead to one'),
    ('into', 'if (g_look.isLive[to])', 'if (leads[to] == 78)', 'a chain into a list in use'),
    ('unjudged', 'if (!g_look.running[s] || g_look.live[s] == 0) continue;', 'if (!g_look.running[s]) continue;', 'pools without a live list'),
    ('window', 'if (g_windowFrames < kWindowFrames) return;', '', 'first game'),
    ('swaps', 'const bool any = now != g_frameSeen;',
     'bool any = false; static DWORD half[kEntries]; for (int i = 1; i < kEntries; ++i) { if (g_look.isLive[i] && half[i] && '
     'g_now[i].itemsNow != half[i]) any = true; half[i] = g_look.isLive[i] ? g_now[i].itemsNow : 0; }', 'server draws'),
    ('frame', 'if (at >= 0 && mine[at])', 'if (at == -7)', 'a dead list in the last frame'),
    ('same', 'if (memcmp(&g_now[i], &g_then[i], sizeof(Entry)) != 0)', 'if (d.n == 0)', 'a dead list written'),
    ('blocks', 'if (j != i && g_now[j].itemCap != 0 &&', 'if (j == kEntries &&', None),   # faults: City draws into the block that went
    ('city', 'for (int s = 0; s < kSystems; ++s)', 'for (int s = 0; s < kJudged; ++s)', "City's unused lists"),
    ('part', 'n == kSystem[d.system].perThread * *g_threads && ', '', 'a part of a set'),
    ('newest', 'Chain& d = g_look.dead[g_look.count++];', 'DWORD hi = 0; for (DWORD i = 1; i < kEntries; ++i) if (g_look.isLive[i] && OfSystem(g_now[i], s)) '
     'hi = i; if (head >= hi) { g_look.odd = true; return NULL; } Chain& d = g_look.dead[g_look.count++];', 'the highest numbers unused'),
    ('holders', 'if (g_holders[number[k]] != 1)', 'if (g_holders[number[k]] == 77)', 'a second holder'),
    ('answer', 'if (left != 0)', 'if (left == 77)', 'a hold in the middle'),
    ('order', 'const DWORD i = number[k];\n\t\tconst DWORD bytes', 'const DWORD i = number[n - 1 - k];\n\t\tconst DWORD bytes', 'a hold in the middle'),
    ('ended', 'if (g_givenCount && g_givenFrames >= kWindowFrames)', 'if (g_givenCount == 5000)', 'never ended'),
    ('reused', 'if (g_count[i] != 0 || (', 'if ((', 'a number given out again'),
    ('exists', 'if (g_count[i] == 0) memset(', 'if (g_count[i] == 77) memset(', 'first game'),
    ('start', 'for (int c = 0; c < g_look.count; ++c)', 'for (int c = 0; c < 0; ++c)', 'changes in the menus'),
    ('never', 'if (!never) continue;', '', 'left at the start'),
    ('idle', 'if (++g_idleFrames < kIdleLook) return;', 'return;', 'a look now and then'),
)
OLD_FAILS = ("City's unused lists in its own chain", 'many trips (T 8)', 'changes in the menus')   # what the code before 5824 cannot do


def test_old(s, old):
    d = s / 'old'
    d.mkdir(parents=True, exist_ok=True)
    exe = d / EXE
    cp = rt.tc.run_in_env('x86', [rt.tc.CLANG, '-m32', '/MT', '/O2', '/EHsc', '-Wno-everything', '-fuse-ld=lld', '/D_CRT_SECURE_NO_WARNINGS',
                                  '/DDRAWLISTS_5791', '/I' + str(old), '/I' + str(SRC)] + rt.exebuild_flags(s) +
                          [str(SOURCES[0]), str(old / 'proxy_drawlists.cpp'), '/Fe' + str(exe)], cwd=str(d))
    if not check('before 5824: built', cp.returncode == 0 and exe.exists(), (cp.stdout + cp.stderr)[-2000:]):
        return
    rc, text = run([exe] + OBSERVED, s / 'old.out', d)
    fails = [ln for ln in text.splitlines() if ln.startswith('FAIL')]
    for case in OLD_FAILS:
        mine = [ln for ln in fails if case in ln]
        check('before 5824: fails "%s" (%s)' % (case, mine[0][:190] if mine else 'no such line, exit %s' % rc), bool(mine), text[-1500:])


def test_mutants(s):
    src = SOURCES[1].read_text(encoding='utf-8')
    for name, old, new, case in MUTANTS:
        if not check('mutant %s: its line is in the source once' % name, src.count(old) == 1, src.count(old)):
            continue
        d = s / 'mutants' / name
        d.mkdir(parents=True, exist_ok=True)
        cpp = d / 'proxy_drawlists.cpp'
        cpp.write_text(src.replace(old, new), encoding='utf-8', newline='\n')
        exe = d / EXE
        cp = rt.tc.run_in_env('x86', [rt.tc.CLANG, '-m32', '/MT', '/O2', '/EHsc', '-Wno-everything', '-fuse-ld=lld',
                                      '/D_CRT_SECURE_NO_WARNINGS', '/I' + str(SRC)] + rt.exebuild_flags(s) +
                              [str(SOURCES[0]), str(cpp), '/Fe' + str(exe)], cwd=str(d))
        if not check('mutant %s: built' % name, cp.returncode == 0 and exe.exists(), (cp.stdout + cp.stderr)[-2000:]):
            continue
        rc, text = run([exe] + OBSERVED, s / ('mutant_%s.out' % name), d)
        fails = [ln for ln in text.splitlines() if ln.startswith('FAIL')]
        ok = rc != 0 and (case is None or any(case in ln for ln in fails))
        check('mutant %s: the program goes red (exit %s; %s)' % (name, rc, fails[0][:150] if fails else 'it faulted' if rc else 'it passed'), ok,
              text[-1500:])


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
    flags = ['/nologo', '/EHsc', '/W3', '/Zi', '/Oy-', '/fsanitize=address', '/D_CRT_SECURE_NO_WARNINGS',
             '/I' + str(SRC)] + rt.exebuild_flags(s)
    for exe, srcs, fl in (('canary.exe', [d / 'canary.cpp'], ['/nologo', '/Zi', '/Od', '/fsanitize=address']),
                          (EXE, SOURCES, flags)):
        cp = subprocess.run([cl] + fl + [str(x) for x in srcs] + ['/Fe' + str(d / exe), '/Fo' + str(d) + '\\',
                                                                  '/Fd' + str(d / (exe + '.pdb'))],
                            cwd=str(d), env=env, capture_output=True, text=True, errors='replace')
        if not check('asan: %s compiled with MSVC /fsanitize=address' % exe, cp.returncode == 0, (cp.stdout + cp.stderr)[-2000:]):
            return
    memcap = [sys.executable, '-I', str(REPO / 'shell' / 'tools' / 'memcap.py'), '--mb', '2048', '--']
    cp = subprocess.run(memcap + [str(d / 'canary.exe')], cwd=str(d), env=env, capture_output=True, text=True, errors='replace',
                        timeout=120)
    check('asan (negative): the canary\'s heap-buffer-overflow is reported (ASan active)',
          cp.returncode != 0 and 'heap-buffer-overflow' in cp.stdout + cp.stderr, (cp.stdout + cp.stderr)[-800:])
    run_unit(memcap + [d / EXE], 'asan', d, s / 'asan.out', env=env)


def main():
    global VERBOSE
    ap = argparse.ArgumentParser(description=__doc__.split('\n\n')[0])
    ap.add_argument('--scratch', required=True, type=Path)
    ap.add_argument('--no-asan', action='store_true')
    ap.add_argument('--no-mutants', action='store_true')
    ap.add_argument('--old', type=Path, help='a folder with proxy_drawlists.cpp and .h from before 5824')
    ap.add_argument('-v', action='store_true')
    a = ap.parse_args()
    VERBOSE = a.v
    s = a.scratch.resolve()
    s.mkdir(parents=True, exist_ok=True)
    try:
        test_proxy_toolchain(s)
        if a.old:
            test_old(s, a.old.resolve())
        if not a.no_mutants:
            test_mutants(s)
        else:
            print('note: the mutants NOT run (--no-mutants)')
        if not a.no_asan:
            test_asan(s)
        else:
            print('note: the ASan run NOT made (--no-asan)')
    finally:
        if 'd' in DESKS:
            DESKS['d'].close()
    bad = [n for n, ok in RESULTS if not ok]
    print('test_drawlists: %d/%d passed%s' % (len(RESULTS) - len(bad), len(RESULTS), ' (ASan NOT run)' if a.no_asan else ''))
    return 1 if bad else 0


if __name__ == '__main__':
    sys.exit(main())
