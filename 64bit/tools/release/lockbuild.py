"""Ticket 5838: the build lines of deps/dll.lock (`tools`, `epoch`, `verified`, `release`) describe a build of the lock's
own pin, laid out where `release` says. Every pin move writes them anew (runbook "The patch side of a pin move"); this
check fails when they lag behind the `commit` line.

    python -I -X utf8 tools/release/lockbuild.py [deps/dll.lock] [--folder]

Prints one line per problem and exits 1, or prints `lockbuild: OK ...` and exits 0. `--folder` also checks that the
folder `release` names exists on this machine (the `pins_dir` setting resolves `<pins_dir>`) and that its files have the
SHA-256 values the line names. The offline part runs in tools/release/tests/test_lockbuild.py.

Why the lines lagged (found 2026-12-19): from 2026-11-25 (a2627c8ac) to 2026-12-19 (e90b3913f) eleven re-pins moved
`commit` and `profile` but not these four lines, and the folder `release` named was never laid out; tools/d10/run_d10.py,
tools/drift/run_pair.py, server/tests/db/run_db_write_test.py and perf/speedkit/defineoff.py took their default build
from that folder. The rules (each a problem when broken):
  - each of the four keys once, at the start of a line;
  - `release`: its first folder is `<pins_dir>/dlls/x64-<commit[:8]>-p<tools[:7]>[-pgo]` and the line names
    `bin/CvGameCore_Expansion2.dll SHA-256 <64 hex>` (tools/d10/tests/test_pin_defaults.py checks the same for i0.lock);
  - `tools`: `c5-64bit-patch <commit of this repository>` (7 to 40 hex), the same commit as the folder's `-p` part;
  - `verified`: names the pin's first 9 hex digits and a date (YYYY-MM-DD) not before the date of the last
    `Re-pinned ... <date>` comment above the keys;
  - `epoch`: `SOURCE_DATE_EPOCH unset = the commit time of `tools`` or `SOURCE_DATE_EPOCH = <seconds>`.
Own code (GPL-3.0-or-later), impl-5838, 2026-12-19."""
from __future__ import annotations

import hashlib
import re
import sys
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
LOCK = REPO / 'deps' / 'dll.lock'
KEYS = ('tools', 'epoch', 'verified', 'release')
KEY_RE = re.compile(r'^([a-z][a-z0-9-]*)\s*=\s?(.*)$')
FOLDER_RE = re.compile(r'<pins_dir>/dlls/(x64-([0-9a-f]{8})-p([0-9a-f]{7})(?:-pgo)?)(?=[\s(),]|$)')
DLL_SHA_RE = re.compile(r'bin/CvGameCore_Expansion2\.dll SHA-256 ([0-9A-Fa-f]{64})')
FILE_SHA_RE = re.compile(r'((?:bin|proxy/bin)/[A-Za-z0-9_.]+) (?:SHA-256 )?([0-9A-Fa-f]{64})')
DATE_RE = re.compile(r'\b(20\d\d-\d\d-\d\d)\b')
REPIN_RE = re.compile(r'^#.*\bRe-pinned\b.*?\b(20\d\d-\d\d-\d\d)\b', re.M)


def entries(text: str) -> tuple[dict, dict]:
    """(key -> value with continuation lines joined by one space, key -> how many times it starts a line)."""
    out, count, key = {}, {}, None
    for line in text.replace('\r\n', '\n').splitlines():
        if not line.strip() or line.lstrip().startswith('#'):
            key = None
            continue
        m = KEY_RE.match(line)
        if m and not line[0].isspace():
            key = m.group(1)
            count[key] = count.get(key, 0) + 1
            if count[key] == 1:
                out[key] = m.group(2).strip()
            else:
                key = None
        elif key and line[0].isspace():
            out[key] += ' ' + line.strip()
    return out, count


def problems(text: str) -> list[str]:
    """What is wrong with the build lines of a deps/dll.lock text (empty: they describe a build of its pin)."""
    e, count = entries(text)
    pin = e.get('commit', '')
    if not re.fullmatch(r'[0-9a-f]{40}', pin):
        return ['no 40-digit `commit` line']
    out = []
    for k in KEYS:
        if count.get(k, 0) != 1:
            out.append(f'`{k}` starts {count.get(k, 0)} lines (one wanted)')
    if out:
        return out
    tools = re.match(r'c5-64bit-patch ([0-9a-f]{7,40})\b', e['tools'])
    if not tools:
        out.append(f'`tools` names no c5-64bit-patch commit: {e["tools"][:80]!r}')
    rel = e['release']
    f = FOLDER_RE.search(rel)
    if not f:
        out.append(f'`release` names no folder <pins_dir>/dlls/x64-<pin8>-p<tools7>[-pgo]: {rel[:100]!r}')
    else:
        if f.group(2) != pin[:8]:
            out.append(f'`release` folder {f.group(1)} is not of the pin {pin[:9]} (lags behind `commit`)')
        if tools and not tools.group(1).startswith(f.group(3)):
            out.append(f'`release` folder {f.group(1)} was not built at `tools` {tools.group(1)[:9]}')
    if not DLL_SHA_RE.search(rel):
        out.append('`release` names no `bin/CvGameCore_Expansion2.dll SHA-256 <64 hex>`')
    ver = e['verified']
    if pin[:9] not in ver:
        out.append(f'`verified` does not name the pin {pin[:9]} (lags behind `commit`)')
    dates = DATE_RE.findall(ver)
    repins = REPIN_RE.findall(text.split('\nrepository', 1)[0]) if '\nrepository' in text else REPIN_RE.findall(text)
    if not dates:
        out.append('`verified` names no date')
    elif repins and dates[0] < max(repins):
        out.append(f'`verified` is dated {dates[0]}, before the last re-pin ({max(repins)})')
    if not (re.match(r'SOURCE_DATE_EPOCH unset = the commit time of `tools`', e['epoch'])
            or re.match(r'SOURCE_DATE_EPOCH = \d{9,11}\b', e['epoch'])):
        out.append(f'`epoch` is neither "SOURCE_DATE_EPOCH unset = the commit time of `tools`" nor '
                   f'"SOURCE_DATE_EPOCH = <seconds>": {e["epoch"][:80]!r}')
    return out


def folder(text: str, pins_dir: str | None) -> tuple[Path | None, dict]:
    """(the folder `release` names, resolved with pins_dir; {relative file: SHA-256 upper} the line names)."""
    e, _ = entries(text)
    rel = e.get('release', '')
    f = FOLDER_RE.search(rel)
    if not f or not pins_dir:
        return None, {}
    return (Path(str(pins_dir).replace('\\', '/').rstrip('/')) / 'dlls' / f.group(1),
            {m.group(1): m.group(2).upper() for m in FILE_SHA_RE.finditer(rel)})


def folder_problems(text: str, pins_dir: str | None) -> list[str]:
    d, want = folder(text, pins_dir)
    if d is None:
        return ['`release` names no folder, or the pins_dir setting is not set']
    if not d.is_dir():
        return [f'{d}: not laid out']
    out = []
    for rel, sha in sorted(want.items()):
        p = d / rel
        if not p.is_file():
            out.append(f'{p}: missing')
        elif hashlib.sha256(p.read_bytes()).hexdigest().upper() != sha:
            out.append(f'{p}: SHA-256 is not the line\'s {sha[:16]}...')
    return out


def main(argv=None) -> int:
    argv = list(sys.argv[1:] if argv is None else argv)
    check_folder = '--folder' in argv
    args = [a for a in argv if a != '--folder']
    lock = Path(args[0]) if args else LOCK
    text = lock.read_text(encoding='utf-8')
    out = problems(text)
    if check_folder and not out:
        sys.path.insert(0, str(REPO / 'tools' / 'release'))
        import settings  # tools/release/settings.py
        out = folder_problems(text, settings.get('pins_dir'))
    for p in out:
        print(f'lockbuild: {lock}: {p}')
    if out:
        return 1
    e, _ = entries(text)
    print(f'lockbuild: OK {lock}: the build lines describe the pin {e["commit"][:9]}'
          + (' and its folder has the named files' if check_folder else ''))
    return 0


if __name__ == '__main__':
    sys.exit(main())
