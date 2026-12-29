"""Build (and run) test_wonder_cut.exe, the tests of the moved wonder's tree clearing (ticket 5887,
server/src/render/landmarks/srv_wonder_cut.h, StencilTrianglesOf in srv_wonder_ground.cpp, CutOverlay::setWonders in
server/src/render/srv_cut_tap.cpp; by the pattern of build_wonder_ground.py beside it).

    C5_JOB_OWNER=<who> python -I perf/quietlock/quietlock.py run --who <who> --what "5887 wonder cut tests" -- \
        python -I server/tests/render/wonderplace/build_wonder_cut.py --out DIR [--asan] [--c5render DIR] [--run] [--before]

test_wonder_cut.exe = srv_wonder_ground.cpp + srv_cut_tap.cpp + srv_render_common.cpp + server/tests/render/wonderplace/
test_wonder_cut.cpp, linked with c5render (--c5render DIR holding c5render.lib and src/units/c5r_models.lib of the same
variant, else render/build.py --target c5render into DIR/c5render[-asan]). No device, no install, no section. Normal: clang-cl
x64 /std:c++14 /W3 /WX /O2 /MD (the server's toolchain). --asan: MSVC cl /fsanitize=address into DIR/bin-asan with the ASan
runtime copied beside it. --run runs the program after the build and exits with its code (failed cases); --before runs it
with C5_WC_TEST_BEFORE=1 (no masks, no wonder sources: the failing-first cases must fail) and exits 0 only when exactly the
failing-first cases failed. Exit 0 built (and passed), 1 a step failed (last line `build_wonder_cut: FAILED: <why>`), 3 the
launch gate refused.
"""
import argparse
import importlib.util
import os
import re
import shutil
import subprocess
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
REPO = HERE.parents[3]
NOWIN = 0x08000000
RSRC = REPO / 'server' / 'src' / 'render'
SRC = [RSRC / 'landmarks' / 'srv_wonder_ground.cpp', RSRC / 'srv_cut_tap.cpp', RSRC / 'srv_render_common.cpp',
       HERE / 'test_wonder_cut.cpp']
INCLUDES = [RSRC, RSRC / 'landmarks', REPO / 'server' / 'src', REPO / 'shell' / 'common', REPO / 'render' / 'include',
            REPO / 'models' / 'include']
LIBS = ['d3d11.lib', 'dxgi.lib', 'dxguid.lib', 'd3dcompiler.lib', 'windowscodecs.lib', 'ole32.lib', 'psapi.lib', 'user32.lib',
        'advapi32.lib', 'kernel32.lib']
ASAN_RUNTIME = ['clang_rt.asan_dynamic-x86_64.dll', 'clang_rt.asan_dynamic-x86_64.pdb']
# the cases that must fail with C5_WC_TEST_BEFORE=1 (no masks, no wonder sources), and only they
FAILING_FIRST = {'clear_grown', 'plot_rule', 'add_moved', 'wrap', 'hash', 'overlay'}


def fail(msg):
    print(f'build_wonder_cut: FAILED: {msg}', flush=True)
    sys.exit(1)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--out', type=Path, required=True)
    ap.add_argument('--asan', action='store_true')
    ap.add_argument('--c5render', type=Path, help='a folder holding c5render.lib of the same variant (else built)')
    ap.add_argument('--run', action='store_true')
    ap.add_argument('--before', action='store_true', help='run with C5_WC_TEST_BEFORE=1 (failing-first)')
    a = ap.parse_args()
    sys.path.insert(0, str(REPO / 'perf' / 'quietlock'))
    try:
        import gate
        gate.require('wonder cut tests build (server/tests/render/wonderplace/build_wonder_cut.py)')
    except ImportError:
        print('launch gate: warning: perf/quietlock/gate.py not found; launch goes on', file=sys.stderr)
    spec = importlib.util.spec_from_file_location('x64build', REPO / 'tools' / 'x64-dll' / 'build.py')
    x64build = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(x64build)
    out = a.out.resolve()
    out.mkdir(parents=True, exist_ok=True)
    rdir = a.c5render.resolve() if a.c5render else out / ('c5render-asan' if a.asan else 'c5render')
    if not a.c5render:
        cmd = [sys.executable, '-I', str(REPO / 'render' / 'build.py'), '--build-dir', str(rdir), '--target', 'c5render']
        if a.asan:
            cmd.append('--asan')
        if subprocess.run(cmd, cwd=str(REPO), creationflags=NOWIN).returncode != 0:
            fail('render/build.py --target c5render')
    lib = rdir / 'c5render.lib'
    if not lib.exists():
        fail(f'{lib} missing')
    mlib = rdir / 'src' / 'units' / 'c5r_models.lib'
    if not mlib.exists():
        fail(f'{mlib} missing')
    env = x64build.load_vcvars_env(lambda m, echo=True: print(m), out / 'vcvars-env.json')
    env = dict(env, VSCMD_SKIP_SENDTELEMETRY='1')
    bdir = out / ('bin-asan' if a.asan else 'bin')
    odir = out / ('obj-asan' if a.asan else 'obj')
    bdir.mkdir(parents=True, exist_ok=True)
    odir.mkdir(parents=True, exist_ok=True)
    cl = None
    if a.asan:
        cl = shutil.which('cl.exe', path=env.get('PATH') or env.get('Path'))
        if not cl:
            fail('cl.exe not on the vcvarsall PATH')
        cc = [cl, '/nologo', '/MD', '/EHsc', '/std:c++14', '/W3', '/WX', '/Zi', '/Oy-', '/O2', '/fsanitize=address',
              '/D_CRT_SECURE_NO_WARNINGS']
    else:
        cc = [str(x64build.CLANG_CL), '-m64', '/nologo', '/MD', '/EHsc', '/std:c++14', '/W3', '/WX', '/O2', '/Zi',
              '-fuse-ld=lld', '/D_CRT_SECURE_NO_WARNINGS']
    exe = bdir / 'test_wonder_cut.exe'
    cmd = cc + [f'/I{p}' for p in INCLUDES] + [f'/Fe{exe}', f'/Fo{odir}\\', f'/Fd{odir / "vc.pdb"}'] + [str(s) for s in SRC] + \
        ['/link', '/DEBUG', str(lib), str(mlib)] + LIBS
    print('+ ' + ' '.join(str(c) for c in cmd)[:600], flush=True)
    cp = subprocess.run([str(c) for c in cmd], capture_output=True, text=True, errors='replace', creationflags=NOWIN,
                        env=env, cwd=str(odir))
    if (cp.stdout + cp.stderr).strip():
        print((cp.stdout + cp.stderr).rstrip()[-6000:], flush=True)
    if cp.returncode != 0 or not exe.exists():
        fail('test_wonder_cut.exe')
    if a.asan:
        for name in ASAN_RUNTIME:
            src = Path(cl).parent / name
            if src.exists():
                shutil.copy2(src, bdir / name)
            elif name.endswith('.dll'):
                fail(f'{src} missing')
    print(f'build_wonder_cut: built {exe}', flush=True)
    if a.run or a.before:
        renv = dict(os.environ)
        if a.before:
            renv['C5_WC_TEST_BEFORE'] = '1'
        rp = subprocess.run([str(exe)], capture_output=True, text=True, errors='replace', creationflags=NOWIN, cwd=str(bdir),
                            timeout=600, env=renv)
        text = (rp.stdout + rp.stderr).rstrip()
        print(text[-8000:], flush=True)
        print(f'build_wonder_cut: test_wonder_cut exit {rp.returncode}', flush=True)
        if not a.before:
            sys.exit(rp.returncode)
        failed = set(re.findall(r'^CASE (\S+) FAIL', text, re.M))
        passed = set(re.findall(r'^CASE (\S+) PASS', text, re.M))
        if failed != FAILING_FIRST:
            print(f'build_wonder_cut: failing-first: expected exactly {sorted(FAILING_FIRST)} to fail, failed {sorted(failed)}',
                  flush=True)
            sys.exit(1)
        print(f'build_wonder_cut: failing-first as expected: {len(failed)} failed, {len(passed)} passed', flush=True)
        sys.exit(0)
    sys.exit(0)


if __name__ == '__main__':
    main()
