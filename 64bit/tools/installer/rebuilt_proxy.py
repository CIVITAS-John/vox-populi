"""One release file whose proxy was built again after the release journeys (ticket 6054): build_installer.py --rebuilt-proxy.

The check of D162 is not touched and not waived: the installer tool first stages the build the journeys were played on and that check
must pass on it, as for every release. Only then the proxy is exchanged, and only for the one pair of hashes a file of its own names:

    --rebuilt-proxy BINDING.json DECISION   --rebuilt-proxy-dll std NEW.dll   --rebuilt-proxy-dll m43 NEW.dll

BINDING.json (format 1):
    release    the release name it is for; another --release-name is refused
    decision   the decision that allows it; DECISION on the command line must be the same
    record     what the build record says (it names the decision)
    notice     the sentences the shipped VP64-NOTICE.txt says (they name no decision)
    proxy      {variant: {"played": SHA-256, "rebuilt": SHA-256}}; any other pair is refused, so the next release finds the check as it was
    files      {payload path: SHA-256} of every staged file of the played release file but the three below
After the exchange every staged file but the proxy, shell_composite.sha256 (it names the proxy's hash) and VP64-NOTICE.txt must be the
file named there, no more and no fewer files. Every refusal is exit 4. Python standard library only."""
from __future__ import annotations

import hashlib
import json
import re
import shutil
from pathlib import Path

PROXY, SUMS, NOTICE = 'CvGameCore_Expansion2.dll', 'shell_composite.sha256', 'VP64-NOTICE.txt'
KEYS = {'format', 'release', 'decision', 'record', 'notice', 'proxy', 'files'}
DECISION = re.compile(r'D\d{2,4}')
SHA = re.compile(r'[0-9a-f]{64}')


class Refused(Exception):
    pass


def sha256_file(p) -> str:
    return hashlib.sha256(Path(p).read_bytes()).hexdigest()


def read(option, dlls, release, works, test_build):
    """None without --rebuilt-proxy, else {'binding', 'file', 'dlls': {variant: Path}}, every condition checked that can be before staging.
    option: [BINDING, DECISION]; dlls: [[variant, path], ...]; works: {variant: its proxy's path}."""
    if not option:
        if dlls:
            raise Refused('--rebuilt-proxy-dll without --rebuilt-proxy')
        return None
    path, decision = Path(option[0]), option[1]
    if test_build:
        raise Refused('--rebuilt-proxy with --test-build: a test build has no D162 check to stand on')
    if not DECISION.fullmatch(decision):
        raise Refused(f'--rebuilt-proxy: the second word must be the number of the decision that allows it (D<number>), not {decision!r}')
    try:
        b = json.loads(path.read_text(encoding='utf-8'))
    except (OSError, ValueError) as e:
        raise Refused(f'--rebuilt-proxy {path}: {e}')
    if not isinstance(b, dict) or set(b) != KEYS or b['format'] != 1:
        raise Refused(f'--rebuilt-proxy {path}: not a format 1 file with the keys {sorted(KEYS)}')
    if b['decision'] != decision:
        raise Refused(f'--rebuilt-proxy {path}: it stands on {b["decision"]}, not on {decision}')
    if b['release'] != release:
        raise Refused(f'--rebuilt-proxy {path}: it is for the release {b["release"]}, not for {release}')
    if not re.search(rf'\b{decision}\b', b['record']) or not b['notice'].strip() or re.search(r'\bD\d{2,4}\b', b['notice']) or not b['notice'].isascii():
        raise Refused(f'--rebuilt-proxy {path}: "record" must name {decision}, "notice" must say it in plain ASCII without a decision number')
    given = {}
    for v, p in dlls or []:
        if v in given:
            raise Refused(f'--rebuilt-proxy-dll {v} given twice')
        given[v] = Path(p)
    if not set(works) == set(given) == set(b['proxy']):
        raise Refused(f'--rebuilt-proxy: this build has {sorted(works)}, the file binds {sorted(b["proxy"])}, --rebuilt-proxy-dll gives {sorted(given)}: '
                      'every variant or none')
    for v in works:
        pair = b['proxy'][v]
        if not SHA.fullmatch(pair['played']) or not SHA.fullmatch(pair['rebuilt']) or pair['played'] == pair['rebuilt']:
            raise Refused(f'--rebuilt-proxy {path}: {v}: not two different SHA-256')
        for what, p in (('played', works[v]), ('rebuilt', given[v])):
            got = sha256_file(p) if Path(p).is_file() else 'missing'
            if got != pair[what]:
                raise Refused(f'--rebuilt-proxy: the {what} proxy of {v} ({p}) is {got}, the file binds {pair[what]}')
    return {'binding': b, 'file': path, 'dlls': given}


def exchange(rp, payload: Path, manifest_text) -> dict:
    """Puts the rebuilt proxies into the staged payload the D162 check has just passed on, then holds every other staged file against the
    binding. manifest_text(proxy sha, compositor sha): shell_manifest.py's. Returns what the build record says."""
    b, payload = rp['binding'], Path(payload)
    for v, dll in rp['dlls'].items():
        d = payload / v
        if sha256_file(d / PROXY) != b['proxy'][v]['played']:
            raise Refused(f'--rebuilt-proxy: the staged proxy of {v} is not the played one')
        shutil.copyfile(dll, d / PROXY)
        if sha256_file(d / PROXY) != b['proxy'][v]['rebuilt']:
            raise Refused(f'--rebuilt-proxy: the staged proxy of {v} is not the bound one after the copy')
        (d / SUMS).write_text(manifest_text(sha256_file(d / PROXY), sha256_file(d / 'shell_composite.dll')), encoding='ascii', newline='\n')
    left = {f'{v}/{n}' for v in rp['dlls'] for n in (PROXY, SUMS, NOTICE)}
    seen = {p.relative_to(payload).as_posix(): sha256_file(p) for p in payload.rglob('*') if p.is_file()}
    seen = {k: h for k, h in seen.items() if k not in left}
    bad = sorted(k for k in set(seen) | set(b['files']) if seen.get(k) != b['files'].get(k))
    if bad:
        raise Refused(f'--rebuilt-proxy: {len(bad)} staged files are not the played release file\'s: {", ".join(bad[:6])}')
    return {'says': b['record'], 'decision': b['decision'], 'file': rp['file'].name, 'file_sha256': sha256_file(rp['file']), 'proxy': b['proxy'],
            'other_files_equal': len(seen)}
