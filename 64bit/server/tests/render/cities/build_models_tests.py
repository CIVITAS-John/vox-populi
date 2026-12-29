"""Build the test program of the server's side of the model tap (ticket 4875, epic 0561), by the pattern of
server/tests/render/decal/build_decal_tests.py.

    python -I perf/quietlock/quietlock.py run --who 0561-4875 --what "4875 models tests build" -- \
        python -I server/tests/render/cities/build_models_tests.py --out DIR [--asan] [--c5render DIR]

models_test.exe = server/src/render/landmarks/srv_model_tap.cpp, srv_models_scene.cpp, server/src/render/cities/
srv_models_mode.cpp, srv_render_common.cpp, server/src/feed/srv_feed.cpp (the sources server.exe compiles) +
server/tests/render/cities/models_test.cpp + c5render.lib and c5r_models.lib (ticket 5857: the case
scene_bad_draw_no_hold runs the real resolvers; --c5render names a folder holding the library of the same variant, else it is
built into DIR/c5render[-asan]). No D3D device: the module runs with the test's stand-in layer (the c5r adapter,
srv_model_layer_c5r.cpp, is not linked here).
Normal: clang-cl x64 /std:c++14 /W3 /WX /O2 /MD (the server's toolchain, tools/x64-dll/build.py). --asan: MSVC cl
/fsanitize=address (as build_render_tests.py) into DIR/bin-asan with the ASan runtime copied beside it.
Outputs DIR/bin[-asan]/models_test.exe. Exit 0 built, 1 a step failed (last line `build_models_tests: FAILED: <why>`),
3 the launch gate refused.
"""
import argparse
import importlib.util
import shutil
import subprocess
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
REPO = HERE.parents[3]
NOWIN = 0x08000000
RSRC = REPO / 'server' / 'src' / 'render'
SRC = [RSRC / 'landmarks' / 'srv_model_tap.cpp', RSRC / 'landmarks' / 'srv_models_scene.cpp',
       RSRC / 'landmarks' / 'srv_model_geom.cpp',   # ticket 4879
       RSRC / 'cities' / 'srv_models_mode.cpp', RSRC / 'srv_render_common.cpp',
       RSRC / 'srv_frame_jobs.cpp',   # ticket 5708: the poll's job (srv_models_poll_job.h)
       REPO / 'server' / 'src' / 'feed' / 'srv_feed.cpp',
       HERE / 'models_test.cpp']
SRC += [REPO / 'options' / 'src' / 'vp64_options.cpp']   # ticket 5728: srv_live_handover.h (models_live_cases.h)
INCLUDES = [RSRC, REPO / 'server' / 'src', REPO / 'shell' / 'common', REPO / 'render' / 'include']
INCLUDES += [REPO / 'options' / 'include']
INCLUDES += [REPO / 'models' / 'include']   # ticket 5857: c5render's library.h
ASAN_RUNTIME = ['clang_rt.asan_dynamic-x86_64.dll', 'clang_rt.asan_dynamic-x86_64.pdb']


def fail(msg):
    print(f'build_models_tests: FAILED: {msg}', flush=True)
    sys.exit(1)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--out', type=Path, required=True)
    ap.add_argument('--asan', action='store_true')
    ap.add_argument('--c5render', type=Path, help='a folder holding c5render.lib of the same variant (else built)')
    a = ap.parse_args()
    sys.path.insert(0, str(REPO / 'perf' / 'quietlock'))
    try:
        import gate
        gate.require('models test build (server/tests/render/cities/build_models_tests.py)')
    except ImportError:
        print('launch gate: warning: perf/quietlock/gate.py not found; launch goes on', file=sys.stderr)
    spec = importlib.util.spec_from_file_location('x64build', REPO / 'tools' / 'x64-dll' / 'build.py')
    x64build = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(x64build)
    out = a.out.resolve()
    out.mkdir(parents=True, exist_ok=True)
    env = x64build.load_vcvars_env(lambda m, echo=True: print(m), out / 'vcvars-env.json')
    env = dict(env, VSCMD_SKIP_SENDTELEMETRY='1')
    bdir = out / ('bin-asan' if a.asan else 'bin')
    odir = out / ('obj-asan' if a.asan else 'obj')
    bdir.mkdir(parents=True, exist_ok=True)
    odir.mkdir(parents=True, exist_ok=True)
    rdir = a.c5render.resolve() if a.c5render else out / ('c5render-asan' if a.asan else 'c5render')
    if not a.c5render and subprocess.run([sys.executable, '-I', str(REPO / 'render' / 'build.py'), '--build-dir', str(rdir), '--target', 'c5render']
                                         + (['--asan'] if a.asan else []), creationflags=NOWIN, cwd=str(REPO)).returncode != 0:
        fail('render/build.py --target c5render')
    lib = rdir / 'c5render.lib'
    mlib = rdir / 'src' / 'units' / 'c5r_models.lib'   # beside it, as build_scenebundle_tests.py's models_lib
    if not lib.exists() or not mlib.exists():
        fail(f'{lib} or {mlib} missing')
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
    exe = bdir / 'models_test.exe'
    cmd = cc + [f'/I{p}' for p in INCLUDES] + [f'/Fe{exe}', f'/Fo{odir}\\', f'/Fd{odir / "vc.pdb"}'] + [str(s) for s in SRC] + \
        ['/link', '/DEBUG', str(lib), str(mlib), 'kernel32.lib', 'user32.lib', 'd3d11.lib', 'dxgi.lib', 'dxguid.lib', 'd3dcompiler.lib',
         'windowscodecs.lib', 'ole32.lib', 'advapi32.lib', 'shell32.lib', 'psapi.lib']
    print('+ ' + ' '.join(str(c) for c in cmd)[:600], flush=True)
    cp = subprocess.run([str(c) for c in cmd], capture_output=True, text=True, errors='replace', creationflags=NOWIN,
                        env=env, cwd=str(odir))
    if (cp.stdout + cp.stderr).strip():
        print((cp.stdout + cp.stderr).rstrip()[-6000:], flush=True)
    if cp.returncode != 0 or not exe.exists():
        fail('models_test.exe')
    if a.asan:
        for name in ASAN_RUNTIME:
            src = Path(cl).parent / name
            if src.exists():
                shutil.copy2(src, bdir / name)
            elif name.endswith('.dll'):
                fail(f'{src} missing')
    print(f'build_models_tests: OK: {bdir}', flush=True)


if __name__ == '__main__':
    main()
