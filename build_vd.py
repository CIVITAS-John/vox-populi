"""Build the Vox Deorum x64 DLL and standalone or desktop server. Deployment is opt-in."""

import argparse
import hashlib
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
from types import SimpleNamespace
import zipfile

SRC = Path(__file__).resolve().parent
VP = SRC / '64bit'
OUT = Path(os.environ.get('VD_BUILD_DIR', SRC.parent / 'temp/vp64')).resolve()
VERSION = '0.1b10'
CACHE = OUT / 'cache' / VERSION
RELEASE = f'https://github.com/VoxPopuliTeam/VP64/releases/download/{VERSION}'
DLL = 'CvGameCore_Expansion2.dll'
SERVER = 'VP64Server.exe'
COMPOSITE = 'shell_composite.dll'
BUNDLE = 'VD64-desktop.zip'


def sha(path):
    """Hash an entire release asset or game binary."""
    with path.open('rb') as stream:
        return hashlib.file_digest(stream, 'sha256').hexdigest()


def cached(url, digest):
    """Download once and verify on every use, including cache hits."""
    CACHE.mkdir(parents=True, exist_ok=True)
    path = CACHE / url.rsplit('/', 1)[1]
    if not path.exists():
        print(f'Downloading {url}', flush=True)
        with tempfile.TemporaryDirectory(dir=CACHE) as tmp:
            incoming = Path(tmp) / path.name
            subprocess.run(['curl.exe', '-fsSL', '--retry', '2', '--max-time', '180',
                            '--output', incoming, url], check=True)
            if sha(incoming) != digest:
                sys.exit(f'SHA-256 mismatch: {url}')
            incoming.replace(path)
    if sha(path) != digest:
        sys.exit(f'SHA-256 mismatch: remove {path} and retry')
    return path


def profile():
    """Use the same profile name and digest as the native DLL build."""
    sys.path.insert(0, str(VP / 'tools/x64-dll'))
    from build import lock_profile
    pin = lock_profile()
    if not pin:
        sys.exit('Missing PGO profile in 64bit/deps/dll.lock')
    return cached(f"{RELEASE}/{pin['name']}", pin['sha256'])


def build(args, package, *, bundle_commit=None):
    """Build the DLL once and share its libraries with each requested server."""
    config = 'release' if args.release else 'debug'
    out = OUT / config
    deps = out / 'deps'
    common = ['--src', SRC, '--unlocked', '--jobs', str(min(os.cpu_count() or 4, 8))]
    if not args.server:
        cmd = [sys.executable, '-B', VP / 'tools/x64-dll/build_all.py', *common, '--out', deps]
        cmd += ['--config', 'release-pgo', '--profile', profile()] if args.release else ['--config', config]
        if not os.environ.get('C5_RELEASE_TEST_DB'):
            print('C5_RELEASE_TEST_DB unset: skipping gameplay smoke test', flush=True)
            cmd.append('--skip-smoke')
        subprocess.run(cmd, check=True)
    server = [sys.executable, '-B', VP / 'server/build_server.py', *common, '--config', config, '--deps', deps]
    if not args.dll and not args.desktop:
        subprocess.run([*server, '--standalone-only', '--out', out], check=True)
    if package:
        # Read the pinned Steam tables as build data. Never ship the stock server.
        stock = package / 'VP64' / SERVER
        desktop = out / 'desktop'
        shell = desktop / 'composite'
        env = dict(os.environ, VD_DESKTOP_TABLES=str(stock), C5_SHELL_BUILD=str(shell))
        if bundle_commit:
            server.extend(['--repo-commit', bundle_commit])
        if not bundle_commit or os.environ.get('VD_X86_CACHE_HIT') == 'true':
            server.append('--no-proxy')
        subprocess.run([*server, '--out', desktop], check=True, env=env)
        subprocess.run([VP / 'shell/build.cmd', 'composite'], check=True, env=env)
        shutil.copyfile(shell / 'bin' / COMPOSITE, desktop / 'bin' / COMPOSITE)
        if bundle_commit:
            desktop_bundle(desktop, package, bundle_commit)
    return out


CP = '(1) Community Patch'
POPULI = '(2) Vox Populi'
EUI = '(3a) VP - EUI Compatibility Files'


def install_dirs():
    '''Read VP64's last successful installation, allowing explicit test or custom paths.'''
    settings = Path(os.environ['LOCALAPPDATA']) / 'Vox Populi 64-bit patch/installer-folders.txt'
    folders = {}
    if settings.is_file():
        for line in settings.read_text(encoding='utf-8-sig').splitlines()[1:]:
            key, _, value = line.partition('\t')
            folders[key] = value
    home = os.environ.get('CIV5_MY_GAMES') or folders.get('mygames')
    game = os.environ.get('CIV5_GAME_DIR') or folders.get('gamedir')
    return Path(home) if home else None, Path(game) if game else None


def require_desktop_game():
    '''Allow desktop deployment only over the DX11 executable the VD server supports.'''
    sys.path.insert(0, str(VP / 'tools/exebuild'))
    from builds import PRODUCT_READY, of_file
    _, game = install_dirs()
    exe = game / 'CivilizationV_DX11.exe' if game else None
    found = of_file(exe) if exe else None
    if not found or found.steam_build not in PRODUCT_READY:
        seen = found.label if found else 'missing, unreadable or unrecognized'
        sys.exit(f"Vox Deorum desktop deployment needs Civilization V Steam build {' or '.join(PRODUCT_READY)}. "
                 f'{exe or "CivilizationV_DX11.exe"} is {seen}. Set CIV5_GAME_DIR to a folder with '
                 'the supported build. The installation was not changed.')


def extract_live(stage):
    '''Unpack the standard 22-civ release without executing its installer.'''
    sums = cached(f'{RELEASE}/SHA256SUMS.txt', '8922c26c82be0830e96037ea8136697cce4c4cef6c06ef26eaca80c9080e75df')
    hashes = {name: digest for digest, name in map(str.split, sums.read_text().splitlines())}
    name = f'VP64-Patch-{VERSION}-for-VP5.5.1.exe'
    installer = cached(f'{RELEASE}/{name}', hashes[name])
    archive = cached('https://github.com/dscharrer/innoextract/releases/download/1.9/innoextract-1.9-windows.zip',
                     '6989342c9b026a00a72a38f23b62a8e6a22cc5de69805cf47d68ac2fec993065')
    with zipfile.ZipFile(archive) as tools:
        tool = tools.extract('innoextract.exe', stage)
    subprocess.run([tool, '-s', '-d', stage, installer], check=True)
    return stage / 'tmp/payload/std'


def desktop_bundle(desktop, package, commit):
    """Stage a fresh standard patch from this build, retaining the pinned VP defaults."""
    sys.path.insert(0, str(VP / 'tools/installer'))
    import build_installer as installer

    pack = installer.release_pack()
    defaults = json.loads((package / 'VP64/manifest.json').read_text(encoding='utf-8'))
    fallback, _ = pack.x86_from_file(SRC / CP / DLL)
    if fallback not in {entry['sha256'] for entry in defaults['x86_dlls']}:
        sys.exit('The stock Community Patch DLL does not match the pinned standard patch')
    proxy = desktop / 'proxy/bin'
    for path in (proxy / DLL, proxy / installer.HELPER):
        if pack.pe_machine(pack.head(path)) != 0x14c:
            sys.exit(f'Expected a 32-bit image: {path}')
    source = dict(repo='https://github.com/CIVITAS-John/vox-populi', branch='vox-deorum-vp64', commit=commit)
    notice = installer.notices.notice(
        release_name=f'{VERSION} (Vox Deorum {commit[:12]})', vp_version=defaults['release'].removeprefix('Release-'),
        tools_commit=commit, fork_commit=commit, source=source, shell_config='i3', inno_licence=None,
        report_url='https://github.com/vox-deorum/vox-deorum/issues/new')
    with tempfile.TemporaryDirectory(dir=desktop) as tmp:
        stage = Path(tmp)
        live = stage / 'VP64'
        # Keep VD's empty purity list: stock audit results do not cover this gamecore.
        data = pack.make_pack(desktop, live, defaults['x86_dlls'], defaults['release'],
                              fork_commit=commit, tools_commit=commit, shell_config='i3',
                              options=defaults['options'], offers=defaults.get('option_offers'))
        data['built']['origin'] = f'local: Vox Deorum {commit[:12]}'
        manifest = live / 'manifest.json'
        manifest.write_text(json.dumps(data, indent=1) + '\n', encoding='utf-8', newline='\n')
        work = SimpleNamespace(proxy=proxy / DLL, helper=proxy / installer.HELPER, pack=live,
                               manifest_bytes=manifest.read_bytes(), config='i3', options=data['options'],
                               composite=desktop / 'composite/bin' / COMPOSITE,
                               composite_ini=VP / 'shell/composite' / installer.COMPOSITE_INI)
        patch = stage / 'patch'
        installer.stage_variant(work, patch, notice)
        installer.fix_times(patch)
        archive = stage / BUNDLE
        with zipfile.ZipFile(archive, 'w', zipfile.ZIP_DEFLATED) as output:
            for path in sorted(patch.rglob('*')):
                if path.is_file():
                    output.write(path, path.relative_to(patch))
        archive.replace(desktop / 'bin' / BUNDLE)
    print(f'{BUNDLE} SHA-256: {sha(desktop / "bin" / BUNDLE)}')


def live_pack(package, out, fallback):
    '''Install the desktop binaries and refresh both the proxy and server manifests.'''
    sys.path.insert(0, str(VP / 'proxy/tools'))
    import shell_manifest
    pack = package / 'VP64'
    manifest = pack / 'manifest.json'
    data = json.loads(manifest.read_text())
    if sha(fallback) not in {entry['sha256'] for entry in data['x86_dlls']}:
        sys.exit(f'{fallback} does not match standard VP 5.5.1')
    gamecore = pack / data['x64_dll']['file']
    desktop = out / 'desktop/bin'
    shutil.copyfile(desktop / COMPOSITE, package / COMPOSITE)
    shell_manifest.write(package / DLL, package / COMPOSITE)
    shutil.copyfile(desktop / SERVER, pack / SERVER)
    data['files'][SERVER] = sha(pack / SERVER)
    shutil.copyfile(desktop / DLL, gamecore)
    digest = sha(gamecore)
    data['x64_dll']['sha256'] = digest
    label = f'Vox Deorum {digest[:12]}'
    purity = pack / data['purity']['file']
    purity.write_text(f'# vp64-purity 1\ndll_sha256\t{digest}\nderived_from\t-\t{label}\n',
                      encoding='utf-8', newline='\n')
    data['purity']['sha256'] = sha(purity)
    data['built']['origin'] = f'local: {label}'
    manifest.write_text(json.dumps(data, indent=1) + '\n', encoding='utf-8')


def copy_assets(home, game, eui):
    '''Overlay VPSetupData.iss gameplay and UI files without touching code or player settings.'''
    mods = home / 'MODS'
    dlc = game / 'Assets/DLC'
    exclude = shutil.ignore_patterns('*.dll', '*.exe', '*.pdb', '*.lib', '*.civ5*proj', '*.civ5sln',
                                     '*.civ5suo', 'MANUAL INSTALL.txt', 'INSTRUCTIONS.txt', 'Promotion Icons for VP.txt')

    def ignore(folder, names):
        '''EUI replaces only the top-level Lua folders of Community Patch and VP.'''
        skipped = exclude(folder, names)
        if eui and Path(folder) in (SRC / CP, SRC / POPULI):
            skipped.update(name for name in names if name.lower() == 'lua')
        return skipped

    folders = [(CP, mods), (POPULI, mods), ('(4a) Squads for VP', mods), ('VPUI', dlc)]
    if eui:
        folders.extend([(EUI, mods), ('UI_bc1', dlc)])
    for name, parent in folders:
        source, target = SRC / name, parent / name
        shutil.copytree(source, target, ignore=ignore, dirs_exist_ok=True)
        # Old mod versions and loose DLC scripts can still load after a rename.
        candidates = target.glob('*.modinfo') if parent == mods else target.rglob('*')
        for path in candidates:
            if parent == dlc and path.suffix.lower() not in ('.lua', '.xml', '.civ5pkg'):
                continue
            if path.is_file() and not (source / path.relative_to(target)).exists():
                path.unlink()
    (home / 'Text').mkdir(exist_ok=True)
    shutil.copy2(SRC / 'VPUI Text/VPUI_tips_en_us.xml', home / 'Text')
    shutil.copy2(SRC / 'Expansion2_VoxPopuli.Civ5Pkg', dlc / 'Expansion2/Expansion2.Civ5Pkg')
    shutil.copy2(SRC / 'MinorCivSounds_VoxPopuli.xml', dlc / 'Expansion2/Sounds/XML')
    mod = SRC.parent / 'civ5-mod'
    if mod.is_dir():
        target = mods / '(5) Vox Deorum'
        shutil.copytree(mod, target, dirs_exist_ok=True,
                        ignore=shutil.ignore_patterns('docs', '*.md', '*.py', '*.bat', '__pycache__', '*.dll', '*.exe', '*.pdb'))
        subprocess.run([sys.executable, mod / 'update_md5.py', '--mod-root', target], check=True)


def inference_inputs(scorer, runtime, model):
    """Check requested files before starting a build or touching an installation."""
    manifest = model / 'manifest.json'
    for path in (scorer, runtime / 'onnxruntime.dll', runtime / 'DirectML.dll', manifest):
        if not path.is_file():
            sys.exit(f'Missing inference file: {path}')
    try:
        graphs = json.loads(manifest.read_text(encoding='utf-8'))['graphs']
        files = [graph['file'] for graph in graphs]
        if not files or not all(isinstance(name, str) and Path(name).name == name for name in files):
            raise ValueError('expected graph filenames')
    except (KeyError, TypeError, ValueError) as error:
        sys.exit(f'Invalid inference manifest {manifest}: {error}')
    for name in files:
        if not (model / name).is_file():
            sys.exit(f'Missing inference graph: {model / name}')
    return scorer, list(runtime.glob('*.dll')), model


def stage_inference(folder, inputs):
    """Prepare a fresh package beside the gamecore so old graphs never carry over."""
    scorer, libraries, model = inputs
    target = folder / 'inference'
    with tempfile.TemporaryDirectory(dir=folder) as tmp:
        # Use shutil.move for its copy fallback when Windows refuses a directory rename.
        previous = Path(tmp) / 'previous'
        if target.exists():
            shutil.move(target, previous)
        created = False
        try:
            target.mkdir()
            created = True
            shutil.copytree(model, target / 'model')
            for library in libraries:
                shutil.copy2(library, target)
            shutil.copy2(scorer, target / 'vox_scorer.dll')
        except OSError:
            if created:
                shutil.rmtree(target)
            if previous.exists():
                shutil.move(previous, target)
            raise
    print(f'Staged tactical inference in {target}')


def deploy(package, out, assets, inference):
    '''Refresh an existing live VP64 installation with the local server and gamecore.'''
    home, game = install_dirs()
    if not home:
        sys.exit('Install VP64 first or set CIV5_MY_GAMES to the installed Civilization 5 user folder')
    mods = home / 'MODS'
    cp = mods / CP
    if not (cp / 'VP64/manifest.json').is_file():
        sys.exit(f'Install VP64 in {cp} before deploying')
    # manifest.release identifies VP (5.5.1), not the VP64 patch (0.1b10).
    record = home / 'VP64/install/record.txt'
    if not record.is_file() or f'release\t{VERSION}' not in record.read_text(encoding='utf-8-sig').splitlines():
        sys.exit(f'Install VP64 {VERSION} before deploying: check {record}')
    if assets and (not game or not (game / 'Assets/DLC/Expansion2/Sounds/XML').is_dir()):
        sys.exit('Set CIV5_GAME_DIR to the game installation containing Assets/DLC')
    require_desktop_game()
    live_pack(package, out, cp / 'CvGameCore_Expansion2_x86.dll')
    if (cp / 'vpproxy.ini').is_file():
        (package / 'vpproxy.ini').unlink()  # Keep the mode selected by vp64helper.
    shutil.copytree(package, cp, dirs_exist_ok=True)
    if inference:
        stage_inference(cp / 'VP64', inference)
    if assets:
        copy_assets(home, game, (mods / EUI).is_dir())
    print(f'Deployed to {cp}. Check vpproxy.log for DLL build local after loading the game.')


def main():
    """Parse the shared command line and deploy only on request."""
    parser = argparse.ArgumentParser(description=__doc__, allow_abbrev=False)
    targets = parser.add_mutually_exclusive_group()
    targets.add_argument('--dll', action='store_true', help='skip the standalone server; deployment still builds the desktop server')
    targets.add_argument('--server', action='store_true', help='reuse the matching DLL build')
    parser.add_argument('--desktop', action='store_true', help='build the desktop server and compositor instead of standalone')
    parser.add_argument('--bundle', action='store_true', help='build the complete desktop patch ZIP, including the x86 proxy and helper')
    parser.add_argument('--release', action='store_true', help='use Release and the pinned DLL profile')
    parser.add_argument('--deploy', action='store_true', help='refresh installed VP64 code')
    parser.add_argument('--assets', action='store_true', help='also refresh gameplay and UI files')
    parser.add_argument('--inference', nargs=3, type=Path, metavar=('SCORER', 'RUNTIME_DIR', 'MODEL_DIR'),
                        help='stage the scorer DLL, DirectML runtime DLLs and exported model')
    args = parser.parse_args()
    bundle_commit = None
    if args.bundle:
        if not args.release or args.deploy or args.inference or args.dll:
            parser.error('--bundle requires --release and cannot be combined with --deploy, --inference or --dll')
        if subprocess.check_output(['git', '-C', SRC, 'status', '--porcelain']):
            sys.exit('--bundle requires a clean source checkout')
        bundle_commit = subprocess.check_output(['git', '-C', SRC, 'rev-parse', 'HEAD'], text=True).strip()
        args.desktop = True
    if args.assets and not args.deploy:
        parser.error('--assets requires --deploy')
    if args.desktop and args.dll:
        parser.error('--desktop and --dll select different build targets')
    if args.server and args.deploy:
        parser.error('--deploy requires a fresh DLL build; omit --server')
    if args.inference and args.dll and not args.deploy:
        parser.error('--inference needs a server build or --deploy')
    inference = inference_inputs(*args.inference) if args.inference else None
    if args.deploy:
        require_desktop_game()
    with tempfile.TemporaryDirectory() as stage:
        package = extract_live(Path(stage)) if args.desktop or args.deploy else None
        out = build(args, package, bundle_commit=bundle_commit)
        if inference and not args.dll:
            stage_inference(out / ('desktop/bin' if args.desktop else 'bin'), inference)
        if args.deploy:
            deploy(package, out, args.assets, inference)


if __name__ == '__main__':
    try:
        main()
    except subprocess.CalledProcessError as error:
        sys.exit(error.returncode)
    except OSError as error:
        sys.exit(str(error))
