"""Locate, verify and (only if needed) download the third-party archives listed in deps/third-party.lock (epic 1400).

Lookup order for an entry NAME (`lua`, `sqlite`, `zlib`):
  1. an explicit path (the build script's `--lua-tarball` / `--sqlite-zip` / `--zlib-tarball`);
  2. the cache root, file name from the lock: $CV64_DEPS_CACHE if set, else the default (outside the repository and
     never under %TEMP%, ticket 5907): C:/c5-64bit-work/cv64-deps where the folder C:/c5-64bit-work exists (the
     workstation; inside its Defender exclusion), else %LOCALAPPDATA%/c5-64bit-patch/cv64-deps;
  2b. only when $CV64_DEPS_CACHE is not set and the default lacks the file: the old default
     %LOCALAPPDATA%/Temp/claude/cv64-deps (before 5907). A copy there that matches the lock is copied into the default
     and used, with no download; one that does not match is ignored;
  3. a download from the lock's URL into the cache root (Windows curl.exe, then urllib; certificates checked),
     unless `offline=True` or $CV64_OFFLINE=1.
The SHA-256 from the lock is checked in every case. Any failure raises ThirdPartyError with one line that names the
URL, the expected hash and where to put the file; build scripts turn it into a non-zero exit.

As a script:  python thirdparty.py [NAME ...] [--offline]   verifies (and fetches) and prints the paths; the first
line, on stderr, names the cache root in use and why.
"""
import argparse
import hashlib
import os
import shutil
import subprocess
import sys
import time
import urllib.request
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
LOCK = REPO / 'deps' / 'third-party.lock'
# Ticket 5907 (2026-12-21): the default left %TEMP%. Windows Storage Sense cleared the old default
# %LOCALAPPDATA%\Temp\claude\cv64-deps on 2026-12-21 (research/06-tooling-and-workflows/runbook.md section 0).
# On the workstation the default is in its work folder; on a machine without that folder it is a durable folder under
# %LOCALAPPDATA% (not Temp). cache_root() decides at each call; DEFAULT_CACHE is the value at import.
WORK_ROOT = Path('C:/c5-64bit-work')


def _local_appdata():
    return Path(os.environ.get('LOCALAPPDATA') or Path.home() / 'AppData' / 'Local')


def default_cache():
    if WORK_ROOT.is_dir():
        return WORK_ROOT / 'cv64-deps'
    return _local_appdata() / 'c5-64bit-patch' / 'cv64-deps'


def old_cache():
    """The default before ticket 5907 (ticket 4711 wrote it from the environment); read as a fallback only."""
    return _local_appdata() / 'Temp' / 'claude' / 'cv64-deps'


DEFAULT_CACHE = default_cache()
CURL = Path(os.environ.get('SystemRoot', r'C:\Windows')) / 'System32' / 'curl.exe'
# The build-script option that names each archive explicitly (only used in error messages).
OPTION = {'lua': '--lua-tarball (build_stubs.py, build_all.py)', 'sqlite': '--sqlite-zip (build_db.py, build_all.py)',
          'zlib': '--zlib-tarball (server/build_server.py)',
          'zlib-helper': 'no option (proxy/build_proxy.py step 5b, ticket 5456): put it in the cache'}


class ThirdPartyError(Exception):
    pass


def read_lock(path=None):
    path = path or LOCK
    entries, cur, key = {}, None, None
    for raw in path.read_text(encoding='utf-8').splitlines():
        line = raw.rstrip()
        if not line or line.lstrip().startswith('#'):
            continue
        if line.startswith('[') and line.endswith(']'):
            cur = entries.setdefault(line[1:-1], {})
            continue
        if raw[:1].isspace() and cur is not None and key:  # continuation line
            cur[key] += ' ' + line.strip()
            continue
        k, sep, v = line.partition('=')
        if sep and cur is not None:
            key = k.strip()
            cur[key] = v.strip()
    return entries


def cache_root():
    return Path(os.environ.get('CV64_DEPS_CACHE') or default_cache())


def cache_root_reason():
    """One line: the cache root in use and why (ticket 5907: the tool states the folder it uses)."""
    if os.environ.get('CV64_DEPS_CACHE'):
        return f'cache root {cache_root()} (from $CV64_DEPS_CACHE)'
    if WORK_ROOT.is_dir():
        return f'cache root {cache_root()} (default: {WORK_ROOT} exists on this machine)'
    return (f'cache root {cache_root()} (default: no {WORK_ROOT} on this machine; '
            f'set $CV64_DEPS_CACHE to use another folder, never one under %TEMP%)')


def _from_old_cache(e, want, dest):
    """Ticket 5907: look in the old default only when the new default lacks the file. A copy that matches the lock is
    copied into the default and that copy is returned (no download); if the copy cannot be written the old file is
    returned as it is. A copy that does not match the lock is ignored. Returns None when nothing usable is there."""
    old = old_cache() / e['file']
    try:
        if old.resolve() == dest.resolve() or not old.is_file():
            return None
    except OSError:
        return None
    if sha256(old) != want:
        print(f'thirdparty: ignored {old} (old default cache): its sha256 does not match the lock', file=sys.stderr)
        return None
    tmp = dest.with_name(dest.name + '.part')
    try:
        dest.parent.mkdir(parents=True, exist_ok=True)
        shutil.copyfile(old, tmp)
        if sha256(tmp) != want:
            raise OSError('the copy does not match the lock')
        tmp.replace(dest)
    except OSError as err:
        try:
            tmp.unlink()
        except OSError:
            pass
        print(f'thirdparty: using {old} (old default cache); copying it to {dest} failed: {err}', file=sys.stderr)
        return old
    print(f'thirdparty: copied {old} (old default cache) to {dest}', file=sys.stderr)
    return dest


def sha256(path):
    h = hashlib.sha256()
    with open(path, 'rb') as f:
        for block in iter(lambda: f.read(1 << 16), b''):
            h.update(block)
    return h.hexdigest()


def _download(url, dest, attempts=4):
    tmp = dest.with_name(dest.name + '.part')
    last = None
    for i in range(attempts):
        try:
            if CURL.exists() and i % 2 == 0:
                r = subprocess.run([str(CURL), '-sS', '-f', '-L', '--connect-timeout', '20', '--max-time', '180',
                                    '-o', str(tmp), url], capture_output=True, text=True)
                if r.returncode != 0:
                    raise OSError(f'curl exit {r.returncode}: {r.stderr.strip()}')
            else:
                with urllib.request.urlopen(url, timeout=60) as resp, open(tmp, 'wb') as f:
                    f.write(resp.read())
            tmp.replace(dest)
            return
        except Exception as e:  # noqa: BLE001 - report the last one
            last = e
            time.sleep(2 * (i + 1))
    raise ThirdPartyError(f'download failed: {last}')


def ensure(name, explicit=None, offline=None):
    """Return the verified path of archive NAME. Raises ThirdPartyError."""
    entries = read_lock(LOCK)
    if name not in entries:
        raise ThirdPartyError(f'{name}: no [{name}] entry in {LOCK}')
    e = entries[name]
    want = e['sha256'].lower()
    opt = OPTION.get(name, "the build script's option")
    hint = (f'{name} {e["version"]}: get {e["url"]} (sha256 {want}) and pass it with {opt}, '
            f'or put it at {cache_root() / e["file"]} ({cache_root_reason()})')
    if explicit:
        p = Path(explicit)
        if not p.is_file():
            raise ThirdPartyError(f'{p} does not exist. {hint}')
        got = sha256(p)
        if got != want:
            raise ThirdPartyError(f'{p}: sha256 {got} != locked {want}. {hint}')
        return p
    p = cache_root() / e['file']
    if p.is_file():
        got = sha256(p)
        if got == want:
            return p
        raise ThirdPartyError(f'{p}: sha256 {got} != locked {want} (delete it to re-download). {hint}')
    if not os.environ.get('CV64_DEPS_CACHE'):
        q = _from_old_cache(e, want, p)
        if q is not None:
            return q
    if offline is None:
        offline = os.environ.get('CV64_OFFLINE') == '1'
    if offline:
        raise ThirdPartyError(f'{p} missing and offline. {hint}')
    p.parent.mkdir(parents=True, exist_ok=True)
    try:
        _download(e['url'], p)
    except ThirdPartyError as err:
        raise ThirdPartyError(f'{err}. {hint}') from None
    got = sha256(p)
    if got != want:
        p.unlink()
        raise ThirdPartyError(f'downloaded {e["url"]}: sha256 {got} != locked {want}. {hint}')
    return p


def main():
    # argparse (issue 1508): --help and unknown options exit before anything is looked up or downloaded.
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('names', nargs='*', metavar='NAME', help='lock entries (default: all of deps/third-party.lock)')
    ap.add_argument('--offline', action='store_true', help='never download (also $CV64_OFFLINE=1)')
    a = ap.parse_args()
    names = a.names or sorted(read_lock())
    print(cache_root_reason(), file=sys.stderr, flush=True)
    rc = 0
    for n in names:
        try:
            print(f'{n}: {ensure(n, offline=True if a.offline else None)}')
        except ThirdPartyError as err:
            print(f'error: {err}', file=sys.stderr)
            rc = 1
    sys.exit(rc)


if __name__ == '__main__':
    main()
