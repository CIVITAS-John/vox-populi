"""Build the Vox Deorum x64 DLL and standalone server. Deployment is opt-in."""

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
    """Build the DLL once and share its libraries with the standalone server."""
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
    if not args.dll:
        subprocess.run([sys.executable, '-B', VP / 'server/build_server.py', *common, '--config', config,
                        '--standalone-only', '--out', out, '--deps', deps], check=True)
    return deps / 'dll' / DLL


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
    if not home:
        sys.exit('Install VP64 first or set CIV5_MY_GAMES to the installed Civilization 5 user folder')
    return Path(home), Path(game) if game else None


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


def live_pack(stage, dll, fallback):
    '''Substitute only the x64 gamecore, invalidating the release's audited purity list.'''
    package = extract_live(stage)
    pack = package / 'VP64'
    manifest = pack / 'manifest.json'
    data = json.loads(manifest.read_text())
    if sha(fallback) not in {entry['sha256'] for entry in data['x86_dlls']}:
        sys.exit(f'{fallback} does not match standard VP 5.5.1')
    gamecore = pack / data['x64_dll']['file']
    shutil.copyfile(dll, gamecore)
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


def deploy(dll, assets):
    '''Refresh an existing live VP64 installation with the official server and local DLL.'''
    home, game = install_dirs()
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
    with tempfile.TemporaryDirectory(dir=OUT) as stage:
        package = live_pack(Path(stage), dll, cp / 'CvGameCore_Expansion2_x86.dll')
        if (cp / 'vpproxy.ini').is_file():
            (package / 'vpproxy.ini').unlink()  # Keep the mode selected by vp64helper.
        # TEMP: Remove this block when the VP64 package includes the compositor fix.
        for name in ('shell_composite.dll', 'shell_composite.sha256', 'shell_composite.ini'):
            if (cp / name).is_file():
                (package / name).unlink(missing_ok=True)
        shutil.copytree(package, cp, dirs_exist_ok=True)
    if assets:
        copy_assets(home, game, (mods / EUI).is_dir())
    print(f'Deployed to {cp}. Check vpproxy.log for DLL build local after loading the game.')


def main():
    """Parse the shared command line and deploy only on request."""
    parser = argparse.ArgumentParser(description=__doc__, allow_abbrev=False)
    targets = parser.add_mutually_exclusive_group()
    targets.add_argument('--dll', action='store_true', help='build only the gamecore')
    targets.add_argument('--server', action='store_true', help='reuse the matching DLL build')
    parser.add_argument('--release', action='store_true', help='use Release and the pinned DLL profile')
    parser.add_argument('--deploy', action='store_true', help='refresh installed VP64 code')
    parser.add_argument('--assets', action='store_true', help='also refresh gameplay and UI files')
    args = parser.parse_args()
    if args.assets and not args.deploy:
        parser.error('--assets requires --deploy')
    if args.server and args.deploy:
        parser.error('the standalone server cannot be deployed to the live game')
    dll = build(args)
    if args.deploy:
        deploy(dll, args.assets)


if __name__ == '__main__':
    try:
        main()
    except subprocess.CalledProcessError as error:
        sys.exit(error.returncode)
    except OSError as error:
        sys.exit(str(error))
