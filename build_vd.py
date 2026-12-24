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
import zipfile

SRC = Path(__file__).resolve().parent
VP = SRC / '64bit'
OUT = Path(os.environ.get('VD_BUILD_DIR', SRC.parent / 'temp/vp64')).resolve()
VERSION = '0.1b9'
CACHE = OUT / 'cache' / VERSION
RELEASE = f'https://github.com/VoxPopuliTeam/VP64/releases/download/{VERSION}'
DLL = 'CvGameCore_Expansion2.dll'
SERVER = 'VP64Server.exe'
# The one Steam build the desktop server has an address table for (TEMP, see build_desktop).
DESKTOP_BUILD = '4390913'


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


def build(args):
    """Build the DLL once and share its libraries with each requested server."""
    if args.deploy:
        require_desktop_game()  # Explain an unsupported game before spending a build on it.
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
    if args.desktop or args.deploy:
        build_desktop(server, out / 'desktop')
    return out


def build_desktop(server, out):
    """Build the live server against the local DX11 game, keeping the official x86 proxy."""
    _, game = install_dirs()
    if not game or not (game / 'CivilizationV_DX11.exe').is_file():
        sys.exit('Set CIV5_GAME_DIR to the Steam 4390913 folder containing CivilizationV_DX11.exe')
    # TEMP: upstream needs both EXEs and private review data for the newer build.
    # Generate only the verified local table and share it with the server and renderer.
    tables = out / 'exe-tables'
    subprocess.run([sys.executable, '-I', VP / 'tools/exebuild/gen_table.py', '--identity',
                    '--old', game / 'CivilizationV_DX11.exe', '--tables', tables], check=True)
    subprocess.run([*server, '--no-proxy', '--out', out], check=True,
                   env=dict(os.environ, VD_DESKTOP_TABLES=str(tables)))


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
    from builds import of_file
    _, game = install_dirs()
    exe = game / 'CivilizationV_DX11.exe' if game else None
    found = of_file(exe) if exe else None
    if not found or found.steam_build != DESKTOP_BUILD:
        seen = found.label if found else 'missing, unreadable or unrecognized'
        sys.exit(f'Vox Deorum desktop deployment needs Civilization V Steam build {DESKTOP_BUILD}. '
                 f'{exe or "CivilizationV_DX11.exe"} is {seen}. Set CIV5_GAME_DIR to a folder with '
                 'the supported build. The installation was not changed.')


def extract_live(stage):
    '''Unpack the standard 22-civ release without executing its installer.'''
    sums = cached(f'{RELEASE}/SHA256SUMS.txt', '7d3014bcfcbe1de132f21b29178065623e11eac63f734beae6c39e0fbbaae587')
    hashes = {name: digest for digest, name in map(str.split, sums.read_text().splitlines())}
    name = f'VP64-Patch-{VERSION}-for-VP5.5.1.exe'
    installer = cached(f'{RELEASE}/{name}', hashes[name])
    archive = cached('https://github.com/dscharrer/innoextract/releases/download/1.9/innoextract-1.9-windows.zip',
                     '6989342c9b026a00a72a38f23b62a8e6a22cc5de69805cf47d68ac2fec993065')
    with zipfile.ZipFile(archive) as tools:
        tool = tools.extract('innoextract.exe', stage)
    subprocess.run([tool, '-s', '-d', stage, installer], check=True)
    return stage / 'tmp/payload/std'


def live_pack(stage, out, fallback):
    '''Pair the desktop server with its gamecore and invalidate the release's audited purity list.'''
    package = extract_live(stage)
    pack = package / 'VP64'
    manifest = pack / 'manifest.json'
    data = json.loads(manifest.read_text())
    if sha(fallback) not in {entry['sha256'] for entry in data['x86_dlls']}:
        sys.exit(f'{fallback} does not match standard VP 5.5.1')
    gamecore = pack / data['x64_dll']['file']
    desktop = out / 'desktop/bin'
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
    return package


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


def deploy(out, assets, inference):
    '''Refresh an existing live VP64 installation with the local server and gamecore.'''
    home, game = install_dirs()
    if not home:
        sys.exit('Install VP64 first or set CIV5_MY_GAMES to the installed Civilization 5 user folder')
    mods = home / 'MODS'
    cp = mods / CP
    if not (cp / 'VP64/manifest.json').is_file():
        sys.exit(f'Install VP64 in {cp} before deploying')
    # manifest.release identifies VP (5.5.1), not the VP64 patch (0.1b9).
    record = home / 'VP64/install/record.txt'
    if not record.is_file() or f'release\t{VERSION}' not in record.read_text(encoding='utf-8-sig').splitlines():
        sys.exit(f'Install VP64 {VERSION} before deploying: check {record}')
    if assets and (not game or not (game / 'Assets/DLC/Expansion2/Sounds/XML').is_dir()):
        sys.exit('Set CIV5_GAME_DIR to the game installation containing Assets/DLC')
    require_desktop_game()
    OUT.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=OUT) as stage:
        package = live_pack(Path(stage), out, cp / 'CvGameCore_Expansion2_x86.dll')
        if (cp / 'vpproxy.ini').is_file():
            (package / 'vpproxy.ini').unlink()  # Keep the mode selected by vp64helper.
        # TEMP: Remove this block when the VP64 package includes the compositor fix.
        for name in ('shell_composite.dll', 'shell_composite.sha256', 'shell_composite.ini'):
            if (cp / name).is_file():
                (package / name).unlink(missing_ok=True)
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
    parser.add_argument('--desktop', action='store_true', help='build the desktop server instead of standalone')
    parser.add_argument('--release', action='store_true', help='use Release and the pinned DLL profile')
    parser.add_argument('--deploy', action='store_true', help='refresh installed VP64 code')
    parser.add_argument('--assets', action='store_true', help='also refresh gameplay and UI files')
    parser.add_argument('--inference', nargs=3, type=Path, metavar=('SCORER', 'RUNTIME_DIR', 'MODEL_DIR'),
                        help='stage the scorer DLL, DirectML runtime DLLs and exported model')
    args = parser.parse_args()
    if args.assets and not args.deploy:
        parser.error('--assets requires --deploy')
    if args.desktop and args.dll:
        parser.error('--desktop and --dll select different build targets')
    if args.server and args.deploy:
        parser.error('--deploy requires a fresh DLL build; omit --server')
    if args.inference and args.dll and not args.deploy:
        parser.error('--inference needs a server build or --deploy')
    inference = inference_inputs(*args.inference) if args.inference else None
    out = build(args)
    if inference and not args.dll:
        stage_inference(out / ('desktop/bin' if args.desktop else 'bin'), inference)
    if args.deploy:
        deploy(out, args.assets, inference)


if __name__ == '__main__':
    try:
        main()
    except subprocess.CalledProcessError as error:
        sys.exit(error.returncode)
    except OSError as error:
        sys.exit(str(error))
