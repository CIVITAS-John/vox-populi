"""Ticket 5732: host test of the server's side of the options that count from the next load (SrvLiveOptions::OnMessage in
server/src/srv_options.cpp and LiveNextLoad in server/src/render/srv_live_handover.h), no game, no DLL (about 10 s). A twin of
server/tests/live_apply/run_live_apply_test.py.

  python -I perf/quietlock/quietlock.py run -- python -I server/tests/live_options/run_live_options_test.py [--asan] [--out DIR]

srv_options.cpp includes the server's common header, which needs the DLL's; a quoted include looks beside the including file
first, so the runner compiles a COPY of srv_options.cpp in the build folder with stub_srv_common.h beside it as srv_common.h.
  default   clang-cl x64, the server's toolchain (tools/x64-dll/build.py), /W3 /WX /O2
  --asan    in addition MSVC cl x64 with /fsanitize=address, after a canary that must be reported (COMMON rule 9)
  negative  the clang-cl build with -DLIVE_OPTIONS_TEST_INJECT_FAIL (one failing check) must exit 1 with a FAIL line, and a
            build whose copy of srv_options.cpp has OnMessage's lock taken out must fail the two-thread case.
Each binary runs under shell/tools/memcap.py (2048 MB). Exit 0 when every build passes every check; 1 when a check, a
negative test or the canary fails; 2 when a build fails. Default --out: a new temporary folder.
"""
import argparse
import importlib.util
import shutil
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
REPO = HERE.parents[2]
SRC = REPO / 'server' / 'src'
LOCK_LINE = '\tOrderHold order;   // ticket 5732\n'   # OnMessage's; NoteNetworkGame's has a longer comment


def load(name, path):
    spec = importlib.util.spec_from_file_location(name, path)
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod


def copies(folder, without_lock=False):
    """The copy of srv_options.cpp with the stub beside it; returns its path."""
    folder.mkdir(parents=True, exist_ok=True)
    shutil.copyfile(HERE / 'stub_srv_common.h', folder / 'srv_common.h')
    text = (SRC / 'srv_options.cpp').read_text(encoding='utf-8')
    if without_lock:
        if text.count(LOCK_LINE) != 1:
            sys.exit("run_live_options_test: OnMessage's lock line was not found in srv_options.cpp: the negative test needs it")
        text = text.replace(LOCK_LINE, '')
    out = folder / 'srv_options.cpp'
    out.write_text(text, encoding='utf-8')
    return out


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--asan', action='store_true', help='also an MSVC /fsanitize=address build (x64)')
    ap.add_argument('--out', type=Path, help='build folder (default: a new temporary folder)')
    a = ap.parse_args()
    sys.path.insert(0, str(REPO / 'perf' / 'quietlock'))
    try:
        import gate
        gate.require('the live-options host test (server/tests/live_options/run_live_options_test.py)', None)
    except ImportError:
        print('run_live_options_test: warning: perf/quietlock/gate.py not found; going on', file=sys.stderr)
    bt = load('run_budget_test', REPO / 'server' / 'tests' / 'budget' / 'run_budget_test.py')
    out = (a.out or Path(tempfile.mkdtemp(prefix='live-options-test-'))).resolve()
    good, nolock = copies(out / 'src'), copies(out / 'src-nolock', without_lock=True)
    common = [str(HERE / 'test_live_options.cpp'), str(SRC / 'srv_live_apply.cpp'),
              str(REPO / 'options' / 'src' / 'vp64_options.cpp'), str(REPO / 'options' / 'src' / 'vp64_ini_writer.cpp')]
    libs = ['kernel32.lib', 'user32.lib', 'shell32.lib', 'ole32.lib']
    results = []

    x64build = bt.load_x64build()
    env = x64build.load_vcvars_env(lambda m, echo=True: print(m, flush=True), out / 'vcvars-env.json')

    def clang(tag, options_cpp, extra=()):
        obj = out / tag
        obj.mkdir(exist_ok=True)
        exe = out / f'test_live_options_{tag}_x64.exe'
        cmd = [str(x64build.CLANG_CL), '-m64', '/nologo', '/MD', '/EHsc', '/std:c++14', '/W3', '/WX', '/O2', '/Zi',
               '-fuse-ld=lld', '/D_CRT_SECURE_NO_WARNINGS', '/DWIN32_LEAN_AND_MEAN', '/DNOMINMAX', *extra,
               f'/I{options_cpp.parent}', f'/I{SRC}', f'/I{REPO / "options" / "include"}',
               f'/Fe{exe}', f'/Fo{obj}\\', str(options_cpp), *common, '/link', *libs]
        if not bt.compile_(cmd, env, out, f'clang-cl x64 ({tag})'):
            return None
        rc, text = bt.run(exe, env, out)
        print(text.rstrip())
        return rc, text

    r = clang('clang', good)
    if r is None:
        return 2
    results.append(('clang-cl x64', r[0] == 0 and ' 0 failed' in r[1]))
    r = clang('inject_fail', good, ['/DLIVE_OPTIONS_TEST_INJECT_FAIL'])
    if r is None:
        return 2
    results.append(('negative (an injected failure fails the binary)', r[0] == 1 and 'FAIL ' in r[1] and ' 1 failed' in r[1]))
    r = clang('nolock', nolock)
    if r is None:
        return 2
    results.append(("negative (without OnMessage's lock the two-thread case fails)", r[0] != 0 and 'g_most == 1' in r[1]))

    if a.asan:
        (out / 'asan_canary.cpp').write_text(bt.CANARY.replace('#include <stdio.h>', '#include <stdio.h>\n#include <stdlib.h>'),
                                             encoding='ascii')
        venv = bt.vcvars_env('x64')
        cl = shutil.which('cl', path=venv.get('PATH', venv.get('Path', '')))
        if not cl:
            print('run_live_options_test: cl.exe not found in the vcvarsall x64 PATH')
            return 2
        canary = out / 'asan_canary_x64.exe'
        if not bt.compile_([cl, '/nologo', '/Zi', '/Od', '/fsanitize=address', str(out / 'asan_canary.cpp'),
                            f'/Fe{canary}', f'/Fo{out}\\', f'/Fd{canary}.pdb'], venv, out, 'canary x64'):
            return 2
        crc, ctext = bt.run(canary, venv, out)
        if crc == 0 or 'heap-buffer-overflow' not in ctext:
            print(ctext[-2000:])
            print(f'run_live_options_test: FAIL: ASan not active on x64 (canary exit {crc})')
            return 1
        print(f'run_live_options_test: x64 canary caught (exit {crc}, heap-buffer-overflow reported)')
        obj = out / 'asan'
        obj.mkdir(exist_ok=True)
        exe = out / 'test_live_options_asan_x64.exe'
        cmd = [cl, '/nologo', '/MD', '/EHsc', '/W3', '/WX', '/Zi', '/Oy-', '/fsanitize=address', '/DWIN32_LEAN_AND_MEAN',
               '/DNOMINMAX', '/D_CRT_SECURE_NO_WARNINGS', f'/I{good.parent}', f'/I{SRC}', f'/I{REPO / "options" / "include"}',
               str(good), *common, f'/Fe{exe}', f'/Fo{obj}\\', f'/Fd{exe}.pdb', '/link', *libs]
        if not bt.compile_(cmd, venv, out, 'MSVC ASan x64'):
            return 2
        rc, text = bt.run(exe, venv, out)
        print(text.rstrip())
        results.append(('MSVC ASan x64', rc == 0 and ' 0 failed' in text and 'AddressSanitizer' not in text))

    for name, ok in results:
        print(f'run_live_options_test: {name}: {"PASS" if ok else "FAIL"}')
    return 0 if all(ok for _, ok in results) else 1


if __name__ == '__main__':
    sys.exit(main())
