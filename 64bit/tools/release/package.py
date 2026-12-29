"""Write vp64-package.json and the two package zips from an installer's --out folder (ticket 5721, epic 5672, D426).

    python -I tools/release/package.py --out <build_installer.py --out folder> [--label L] [--tools-tree DIR]

The format is research/06-tooling-and-workflows/release-builds.md section 37 (format 1); this file follows it, and a
change of the format is made there first. Inputs, all from the --out folder of a finished build_installer.py run
(the .exe, its SHA256SUMS.txt line and build-record.json already written):

    build-record.json               release, VP version and link, configuration, source, test_build, minimum VC++
                                    runtime, the payload's file list with SHA-256 and size, the .exe, the own fixes' ids
    payload/<variant>/              std and m43: the files of the cpdir (every file must be in the record, by SHA-256)
    payload/<variant>/VP64/manifest.json        x86_dlls (the 32-bit DLLs the package accepts), option_offers
    payload/<variant>/VP64/release-options.txt  the shipped values (i3)
    payload/<variant>/vpproxy.ini   fallback_dll= (what VP's DLL is kept as)
    payload/vpfix/vpfix.tsv         Vox Populi's files changed by the patch, and the fixed files beside it
    options/<variant>/options-schema.tsv, VP64Options.default.ini   the staged server.exe's own option table (9081),
                                    read through tools/installer/options_schema.py (imported, never edited: 5549)
    options/<variant>/options-live.tsv          ticket 5722: server.exe --write-options-live (build_installer.py), the
                                    options' "live" and "multiplayer"; absent (an older server.exe): no such fields, LOUD
    payload/vpfix/vpfix.tsv's dll lines        ticket 5722 (5723's P1): the top-level "file_changes_dlls"
    vp64-<pin>.profdata             optional: the release's PGO profile, when it lies in the folder (D338)
and, from this repository at the record's tools commit (git show; a --test-build record whose commit this clone does
not hold falls back to the working tree with a LOUD line, a release refuses):
    exebuild/include/vp_exe_build.h     requires.exe_builds: the builds VpExeBuildProductReady names (B rows)
    proxy/src/proxy_session_keys.h      switch.config_ini: VP64_D33_KEYS_A2 (on) and VP64_STOCK_OFF_KEYS
    proxy/helper/proxy_cfgini.cpp       switch.config_ini: VP64_FORMER_KEYS (former)
(--tools-tree DIR reads the three from DIR instead: the hermetic tests.)

Output in the --out folder: vp64-package.json (UTF-8 without BOM, LF, keys sorted, two-space indent),
VP64-Package-<label>-for-VP<x.y.z>-<variant>.zip per variant (entries sorted, 1980-01-01 00:00, deflate level 9, no
extra fields), and three lines added to SHA256SUMS.txt after the lines already there (the .exe's line stays first and
unchanged; 5721 (a): the launcher's parser looks lines up by name, so extra lines and .zip assets are ignored). A second
run on the same folder writes the same bytes.

Exit codes: 0 written; 1 failed (a file could not be read or written); 2 usage; 4 refused (the inputs are not what the
format can be made from; the reason is printed). Python standard library only.
"""
from __future__ import annotations

import argparse
import hashlib
import importlib.util
import json
import os
import re
import subprocess
import sys
import zipfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
REPO = HERE.parent.parent
INSTALLER_DIR = REPO / 'tools' / 'installer'

FORMAT = 1
NEEDS_READER = 1
MANIFEST = 'vp64-package.json'
SUMS = 'SHA256SUMS.txt'
RECORD = 'build-record.json'
VARIANTS = ('std', 'm43')               # "std" first (37.2)
VPFIX = 'vpfix'
VPFIX_TABLE = 'vpfix.tsv'
REPLACES = 'CvGameCore_Expansion2.dll'  # the file of the cpdir the proxy goes over (build_installer.PROXY)
SCHEMA_FILE = 'options-schema.tsv'
DEFAULT_FILE = 'VP64Options.default.ini'
OPTION_SET = 'VP64/release-options.txt'
PACK_MANIFEST = 'VP64/manifest.json'
LIVE_FILE = 'options-live.tsv'          # ticket 5722: server.exe --write-options-live, beside the schema
LIVE_LETTERS = ('A', 'B', 'C', 'D', 'E')                         # Vp64Opt::LiveGroupLetter
MULTIPLAYER_NAMES = ('must match', 'picture only', 'unknown')    # Vp64Opt::MultiplayerName
VPPROXY = 'vpproxy.ini'
ZIP_TIME = (1980, 1, 1, 0, 0, 0)
DEFAULT_FORK = 'https://github.com/VoxPopuliTeam/VP64'   # D378/VP64 (the record's source.repo wins when it has one)
EXE_BUILD_H = 'exebuild/include/vp_exe_build.h'
SESSION_KEYS_H = 'proxy/src/proxy_session_keys.h'
CFGINI_CPP = 'proxy/helper/proxy_cfgini.cpp'
TOOLS_FILES = (EXE_BUILD_H, SESSION_KEYS_H, CFGINI_CPP)
HEX64_RE = re.compile(r'^[0-9a-f]{64}$')
NAME_RE = re.compile(r'^[A-Za-z0-9][A-Za-z0-9._-]*$')
PROFDATA_RE = re.compile(r'^vp64-([0-9a-f]{7,40})\.profdata$')
# install.iss's rules for the vpfix rows outside the mods folder (P64VpFix, tickets 5158, 5295, 5476): the game folder's
# Assets\DLC takes exactly these files, the player's My Games\Text exactly this one; install.iss leaves any other row of
# those folders, so the format has no such row (a reader would place what the .exe does not)
GAME_DLC_FILES = {'vpui\\frontend\\loadmenu.lua': 'add',          # added where none is (sha256_before null)
                  'ui_bc1\\gamesetup\\populateuniques.lua': 'replace',
                  'ui_bc1\\options\\optionsmenu.lua': 'replace'}
MYGAMES_TEXT_PREFIX = 'VPUI Text\\'
MYGAMES_TEXT_FILES = {'vpui text\\vpui_tips_en_us.xml'}
MOD_FOLDER_RE = re.compile(r'^\(\d+[a-z]?\) [^\\]+$')   # "(1) Community Patch", "(3a) VP - EUI Compatibility Files"
WIN_BAD_CHARS = set('<>:"/|?*')
WIN_RESERVED = {'con', 'prn', 'aux', 'nul'} | {f'com{i}' for i in range(1, 10)} | {f'lpt{i}' for i in range(1, 10)}


class Refused(Exception):
    """The inputs are not what the format can be made from (exit 4)."""


class Failed(Exception):
    """A file could not be read or written (exit 1)."""


def loud(msg: str):
    print(f'package: LOUD: {msg}', flush=True)


def sha256_bytes(b: bytes) -> str:
    return hashlib.sha256(b).hexdigest()


def sha256_file(p) -> str:
    h = hashlib.sha256()
    with open(p, 'rb') as f:
        for chunk in iter(lambda: f.read(1 << 20), b''):
            h.update(chunk)
    return h.hexdigest()


def _module(name: str, path: Path):
    """A module of tools/installer, loaded once by its own name (registered in sys.modules: options_schema's
    dataclasses look their module up there, and build_installer.py has it loaded already under that name)."""
    if name in sys.modules:
        return sys.modules[name]
    spec = importlib.util.spec_from_file_location(name, path)
    mod = importlib.util.module_from_spec(spec)
    sys.modules[name] = mod
    try:
        spec.loader.exec_module(mod)
    except BaseException:
        sys.modules.pop(name, None)
        raise
    return mod


def options_schema():
    return _module('options_schema', INSTALLER_DIR / 'options_schema.py')


def vp_own_fixes():
    return _module('vp_own_fixes', INSTALLER_DIR / 'vp_own_fixes.py')


# ------------------------------------------------------------------------------------------------- paths

def check_win_path(path: str, what: str) -> str:
    """path (backslashes) if it is a valid relative Windows path (37.2), else Refused."""
    if not path or path.startswith('\\') or '/' in path or re.match(r'^[A-Za-z]:', path):
        raise Refused(f'{what}: the path {path!r} is not relative with backslashes')
    for part in path.split('\\'):
        if part in ('', '.', '..') or part != part.rstrip(' .') or any(c in WIN_BAD_CHARS or ord(c) < 0x20 for c in part) \
                or part.split('.')[0].lower() in WIN_RESERVED:
            raise Refused(f'{what}: the path {path!r} has the part {part!r}, which Windows refuses or which leaves its root')
    return path


# ------------------------------------------------------------------------------------------------- the record

def read_json(p: Path, what: str):
    try:
        return json.loads(p.read_bytes().decode('utf-8'))
    except FileNotFoundError:
        raise Refused(f'{p} is missing ({what})')
    except (UnicodeDecodeError, ValueError) as e:
        raise Refused(f'{p} is not JSON ({what}): {e}')


def check_exe(out: Path, rec: dict) -> dict:
    """The record's .exe: the file is there with its SHA-256 and size, and SHA256SUMS.txt's FIRST line names it."""
    exe = rec.get('exe')
    if not isinstance(exe, dict) or not exe.get('file'):
        raise Refused(f'{out / RECORD} names no .exe (a --stage-only build): the package is made after the installer')
    p = out / exe['file']
    if not p.is_file():
        raise Refused(f'{p} is missing (the record names it)')
    got = sha256_file(p)
    if got != exe.get('sha256') or p.stat().st_size != exe.get('size'):
        raise Refused(f'{p}: SHA-256 {got}, {p.stat().st_size} bytes; the record says {exe.get("sha256")}, '
                      f'{exe.get("size")} bytes')
    sums = out / SUMS
    if not sums.is_file():
        raise Refused(f'{sums} is missing')
    first = sums.read_bytes().decode('ascii', 'replace').split('\n', 1)[0]
    if first != f'{got}  {p.name}':
        raise Refused(f'{sums}: its first line is {first!r}, not the .exe\'s "{got}  {p.name}"')
    return {'asset': p.name, 'sha256': got, 'size': p.stat().st_size}


def payload_inventory(out: Path, rec: dict) -> dict:
    """{variant: {relative path with backslashes: (sha256, size)}} of out/payload, checked file for file against the
    record's "payload" both ways (a file not in the record, a row without its file, another SHA-256 or size: Refused)."""
    root = out / 'payload'
    if not root.is_dir():
        raise Refused(f'{root} is missing')
    want = {}
    for row in rec.get('payload') or []:
        want[(row['variant'], row['path'])] = (row['sha256'].lower(), row['size'])
    inv = {}
    for vdir in sorted(p for p in root.iterdir() if p.is_dir()):
        files = {}
        for p in sorted(vdir.rglob('*'), key=lambda q: q.relative_to(vdir).as_posix()):
            if p.is_symlink() or (p.is_dir() and os.path.islink(p)):
                raise Refused(f'{p} is a link (a reparse point is invalid in the format)')
            if not p.is_file():
                continue
            rel = str(p.relative_to(vdir)).replace('/', '\\')
            got = (sha256_file(p), p.stat().st_size)
            key = (vdir.name, rel)
            if key not in want:
                raise Refused(f'{p} is not in the record\'s payload ({out / RECORD}): the folder is not the build\'s')
            if want[key] != got:
                raise Refused(f'{p}: SHA-256 {got[0]}, {got[1]} bytes; the record says {want[key][0]}, {want[key][1]} '
                              'bytes')
            files[rel] = got
        inv[vdir.name] = files
    for (v, rel) in want:
        if rel not in inv.get(v, {}):
            raise Refused(f'the record\'s payload names {v}\\{rel}, which is not in {root}')
    for v in inv:
        if v not in VARIANTS and v != VPFIX:
            raise Refused(f'{root / v}: a payload folder of no known variant ({", ".join(VARIANTS)}, {VPFIX})')
    return inv


# ------------------------------------------------------------------------------------------------- sources at the commit

def tools_sources(rec: dict, tools_tree: Path | None) -> tuple:
    """({repository path: text} of TOOLS_FILES, where they were read): from --tools-tree, else git show at the record's
    tools commit; a --test-build record whose commit this clone lacks falls back to the working tree (LOUD)."""
    if tools_tree is not None:
        try:
            return {f: (tools_tree / f).read_bytes().decode('utf-8') for f in TOOLS_FILES}, f'tree {tools_tree}'
        except (OSError, UnicodeDecodeError) as e:
            raise Refused(f'--tools-tree {tools_tree}: {e}')
    commit = ((rec.get('works') or {}).get('std') or {}).get('tools_commit') or ''
    texts, why = {}, None
    if re.match(r'^[0-9a-f]{7,40}$', commit):
        for f in TOOLS_FILES:
            r = subprocess.run(['git', '-C', str(REPO), 'show', f'{commit}:{f}'], capture_output=True)
            if r.returncode != 0:
                why = f'git show {commit}:{f}: {r.stderr.decode("utf-8", "replace").strip()}'
                break
            texts[f] = r.stdout.decode('utf-8')
        else:
            return texts, f'commit {commit}'
    else:
        why = f'the record\'s tools commit {commit!r} is not a commit id'
    if not rec.get('test_build'):
        raise Refused(f'the build table and the helper\'s key table are read at the build\'s tools commit: {why}')
    loud(f'{why}: a test build, so the working tree\'s {", ".join(TOOLS_FILES)} are read instead')
    try:
        return {f: (REPO / f).read_bytes().decode('utf-8') for f in TOOLS_FILES}, 'working tree'
    except (OSError, UnicodeDecodeError) as e:
        raise Failed(f'the working tree\'s tools files: {e}')


def exe_builds(header: str) -> list:
    """The B(id, "steam build", stamp, size, label) rows of vp_exe_build.h that VpExeBuildProductReady names."""
    m = re.search(r'VpExeBuildProductReady\s*\([^)]*\)\s*\{([^}]*)\}', header)
    if not m:
        raise Refused(f'{EXE_BUILD_H}: no VpExeBuildProductReady body')
    ready = set(re.findall(r'kVpExeBuild(\d+)', m.group(1)))
    out = []
    for b in re.finditer(r'\bB\(\s*(\d+)\s*,\s*"(\d+)"\s*,\s*0x([0-9A-Fa-f]{1,8})u?\s*,\s*0x([0-9A-Fa-f]{1,8})u?\s*,',
                         header):
        if b.group(2) in ready:
            out.append({'steam_build': b.group(2), 'time_date_stamp': int(b.group(3), 16),
                        'size_of_image': int(b.group(4), 16)})
    if not out or {e['steam_build'] for e in out} != ready:
        raise Refused(f'{EXE_BUILD_H}: the ready builds {sorted(ready)} are not all B rows ({len(out)} found)')
    return out


def c_define_list(text: str, name: str, where: str) -> list:
    """The string list of '#define NAME "a", "b" ...' (continuation lines joined; CRLF or LF)."""
    text = text.replace('\r\n', '\n')
    m = re.search(r'#define\s+' + re.escape(name) + r'\b((?:[^\n]*\\\n)*[^\n]*)', text)
    if not m:
        raise Refused(f'{where}: no #define {name}')
    vals = re.findall(r'"([A-Za-z][A-Za-z0-9_]*)"', m.group(1).replace('\\\n', ' '))
    if not vals:
        raise Refused(f'{where}: #define {name} lists no key')
    return vals


def switch_of(texts: dict, payload_std: Path) -> dict:
    """37.2 "switch", from the helper's own key table and the shipped vpproxy.ini (nothing listed by hand here)."""
    on = c_define_list(texts[SESSION_KEYS_H], 'VP64_D33_KEYS_A2', SESSION_KEYS_H)
    stock = c_define_list(texts[SESSION_KEYS_H], 'VP64_STOCK_OFF_KEYS', SESSION_KEYS_H)
    former = c_define_list(texts[CFGINI_CPP], 'VP64_FORMER_KEYS', CFGINI_CPP)
    if not set(stock) <= set(on) or set(on) & set(former):
        raise Refused(f'the helper\'s key lists do not agree: on {on}, stock off {stock}, former {former}')
    lines = vpproxy_lines(payload_std)
    if lines.get('mode') != 'on':
        raise Refused(f'{payload_std / VPPROXY}: no line mode=on (the installer lays it with mode=on)')
    hs, hk = options_schema().HELPER_OWNED
    return {'config_ini': {'section': 'DisableSystems', 'on': {k: '1' for k in on}, 'former': former,
                           'stock_off': stock},
            'vpproxy_ini': {'on': ['mode=on'], 'off': ['mode=off']},
            'vp64options_ini': {'section': hs, 'on': {hk: 1}, 'off': 'the value before on (the helper\'s side file)'}}


def vpproxy_lines(vdir: Path) -> dict:
    try:
        text = (vdir / VPPROXY).read_bytes().decode('ascii')
    except FileNotFoundError:
        raise Refused(f'{vdir / VPPROXY} is missing')
    except UnicodeDecodeError as e:
        raise Refused(f'{vdir / VPPROXY}: {e}')
    out = {}
    for ln in text.replace('\r\n', '\n').split('\n'):
        t = ln.strip()
        if t and not t.startswith('#') and '=' in t:
            k, v = t.split('=', 1)
            out[k.strip().lower()] = v.strip()
    return out


# ------------------------------------------------------------------------------------------------- options

def option_rows(out: Path, variants: list, config: str) -> list:
    """37.2 "options": one row per option of the first variant's schema; the variants' schemas, default files and
    option sets must be equal (Refused otherwise); the shipped value is release-options.txt's, else the default."""
    osch = options_schema()
    texts = {}
    for v in variants:
        d = out / 'options' / v
        try:
            texts[v] = tuple((d / f).read_bytes().decode('utf-8') for f in (SCHEMA_FILE, DEFAULT_FILE))
        except FileNotFoundError as e:
            raise Refused(f'the {v} variant\'s options file is missing ({e.filename}): the package\'s options come '
                          'from the staged server.exe\'s own table')
        except UnicodeDecodeError as e:
            raise Refused(f'{d}: not UTF-8 ({e})')
    first = variants[0]
    for v in variants[1:]:
        if texts[v] != texts[first]:
            raise Refused(f'the {v} variant\'s options schema or default file differs from the {first} variant\'s '
                          f'({out / "options"}): the manifest has one option list')
    sets, offers = {}, {}
    for v in variants:
        p = out / 'payload' / v / OPTION_SET
        try:
            sets[v] = osch.parse_option_set(p.read_text(encoding='utf-8')) if p.is_file() else {}
        except osch.SchemaError as e:
            raise Refused(f'{p}: {e}')
        man = read_json(out / 'payload' / v / PACK_MANIFEST, 'the pack manifest')
        offers[v] = {(s.lower(), k.lower()): int(x) for s, keys in (man.get('option_offers') or {}).items()
                     for k, x in keys.items()}
    for v in variants[1:]:
        if sets[v] != sets[first] or offers[v] != offers[first]:
            raise Refused(f'the {v} variant ships other option values or offers than the {first} variant: the manifest '
                          'has one shipped value per option')
    schema, ini = texts[first]
    try:
        page = osch.build_page(schema, ini, sets[first], config, offers[first])
    except osch.SchemaError as e:
        raise Refused(f'the options cannot be read from {out / "options" / first}: {e}')
    live = live_rows(out, variants, [(f't{o.id}' if o.text is not None else str(o.id), o.key) for o in page.opts])
    rows = []
    for o in page.opts:
        text = o.text is not None
        shipped = sets[first].get((o.section.lower(), o.key.lower()))
        rows.append({
            'id': f't{o.id}' if text else o.id,
            'section': o.section, 'key': o.key, 'title': o.title, 'help': o.help,
            'kind': 'text' if text else 'bool' if o.binary else 'int',
            'default': o.text if text else o.default,
            'min': None if text else o.min, 'max': None if text else o.max,
            'category': o.category, 'needs': o.needs, 'parent': o.parent,
            'main_switch': o.category == osch.CAT_SWITCH,
            'values': [[lo, hi, cap] for lo, hi, cap, _t in o.values],
            'offer': o.offer,
            'shipped': (o.text if text else o.default) if shipped is None else shipped,
            **(live[len(rows)] if live is not None else {}),   # ticket 5722: "live", "multiplayer"
        })
    return rows


def live_rows(out: Path, variants: list, ids: list):
    """Ticket 5722: [{"live": letter, "multiplayer": name}] in the schema's order from options/<variant>/options-live.tsv
    (server.exe --write-options-live; ids [(id, key)] of the schema), or None when no variant has the file (a server.exe
    older than 5722: build_installer.py lets only a --test-build through; LOUD here). Refused when one variant has it and
    another not, when the variants' files differ, or when the rows are not the schema's rows with a known letter and
    name."""
    have = {v: (out / 'options' / v / LIVE_FILE) for v in variants}
    present = [v for v, p in have.items() if p.is_file()]
    if not present:
        loud(f'no options\\<variant>\\{LIVE_FILE}: the staged server.exe has no --write-options-live (older than ticket '
             '5722), so the options carry no live and multiplayer fields')
        return None
    if len(present) != len(variants):
        raise Refused(f'{LIVE_FILE} is there for {", ".join(present)} only: every variant or none')
    try:
        texts = {v: have[v].read_bytes().decode('utf-8') for v in variants}
    except UnicodeDecodeError as e:
        raise Refused(f'{LIVE_FILE}: not UTF-8 ({e})')
    first = variants[0]
    for v in variants[1:]:
        if texts[v] != texts[first]:
            raise Refused(f'the {v} variant\'s {LIVE_FILE} differs from the {first} variant\'s')
    text = texts[first]
    if '\r' in text or (text and not text.endswith('\n')):
        raise Refused(f'{have[first]}: LF line ends expected, the last line ended too')
    lines = text.split('\n')[:-1] if text else []
    if len(lines) != len(ids):
        raise Refused(f'{have[first]} has {len(lines)} rows, the schema {len(ids)}: the same rows, in the same order')
    rows = []
    for n, (ln, (sid, key)) in enumerate(zip(lines, ids), 1):
        f = ln.split('\t')
        if len(f) != 4 or f[0] != sid or f[1] != key:
            raise Refused(f'{have[first]} line {n}: {ln[:80]!r}, the schema\'s row {n} is {sid} {key}')
        if f[2] not in LIVE_LETTERS:
            raise Refused(f'{have[first]} line {n}: {key} has the live group {f[2]!r}, not one of '
                          f'{"".join(LIVE_LETTERS)} (an unsorted option, options/include/vp64_options.h LiveGroup)')
        if f[3] not in MULTIPLAYER_NAMES:
            raise Refused(f'{have[first]} line {n}: {key} has the multiplayer rule {f[3]!r}, not one of '
                          f'{", ".join(MULTIPLAYER_NAMES)}')
        rows.append({'live': f[2], 'multiplayer': f[3]})
    return rows


# ------------------------------------------------------------------------------------------------- vpfix

def file_changes(out: Path, inv: dict, rec: dict) -> list:
    """37.2 "file_changes" from payload/vpfix/vpfix.tsv: one row per file row, its root by install.iss's rules; a fixed
    file whose SHA-256 is not the table's, a row of an unknown root and a row install.iss leaves are Refused."""
    if VPFIX not in inv:
        return []
    tsv = out / 'payload' / VPFIX / VPFIX_TABLE
    if not tsv.is_file():
        raise Refused(f'{tsv} is missing (payload\\{VPFIX} holds files)')
    own_ids = {f"{f['mod']}\\{f['path'].replace('/', chr(92))}".lower(): f.get('own')
               for f in ((rec.get('vp_fixes') or {}).get('files') or [])}
    vp_release = (rec.get('vp_fixes') or {}).get('release')
    rows, listed = [], {VPFIX_TABLE}
    for n, ln in enumerate(tsv.read_bytes().decode('utf-8').replace('\r\n', '\n').split('\n'), 1):
        f = ln.split('\t')
        if f[0] != 'file':
            continue
        if len(f) != 6:
            raise Refused(f'{tsv} line {n}: {len(f)} fields, 6 expected')
        _k, rel, before, after, ui, prs = f
        check_win_path(rel, f'{tsv} line {n}')
        before, after = before.lower(), after.lower()
        if not HEX64_RE.match(after) or not (HEX64_RE.match(before) or before == '-'):
            raise Refused(f'{tsv} line {n}: a SHA-256 is not 64 hex digits: {ln[:120]!r}')
        if rel not in inv[VPFIX]:
            raise Refused(f'{tsv} line {n}: the fixed file {rel} is not in payload\\{VPFIX}')
        if inv[VPFIX][rel][0] != after:
            raise Refused(f'payload\\{VPFIX}\\{rel}: SHA-256 {inv[VPFIX][rel][0]}, {VPFIX_TABLE} says {after}')
        listed.add(rel)
        low = rel.lower()
        head = rel.split('\\', 1)[0]
        ui_copy = None if ui in ('', '-') else ui
        if low in GAME_DLC_FILES:
            root, path = 'game_dlc', rel
            if (before == '-') != (GAME_DLC_FILES[low] == 'add'):
                raise Refused(f'{tsv} line {n}: {rel} is {"added" if GAME_DLC_FILES[low] == "add" else "replaced"} by '
                              f'install.iss, the row says {"-" if before == "-" else "a SHA-256"} before')
        elif low in MYGAMES_TEXT_FILES:
            root, path = 'mygames_text', rel[len(MYGAMES_TEXT_PREFIX):]
        elif MOD_FOLDER_RE.match(head) and '\\' in rel:
            root, path = 'mods', rel
        else:
            raise Refused(f'{tsv} line {n}: {rel} lies under no root of the format (a mod folder "(n) Name", or one '
                          'of the game-folder and My Games files install.iss places); install.iss would leave it')
        if before == '-' and root != 'game_dlc':
            raise Refused(f'{tsv} line {n}: {rel} has no SHA-256 before, which only a file install.iss adds may have')
        if ui_copy is not None and (root != 'mods' or '\\' in ui_copy):
            raise Refused(f'{tsv} line {n}: the modpack copy UI\\{ui_copy} is for a file of the mods folder only')
        if prs == 'own':
            fid = own_ids.get(low)
            try:
                label = vp_own_fixes().by_id(fid, vp_release)['label'] if fid else None
            except KeyError:
                label = None
            if not label:
                raise Refused(f'{tsv} line {n}: {rel} is the patch\'s own fix, and the record names no own fix id for '
                              'it that tools/installer/vp_own_fixes.py knows')
            why = f'own: {label}'
        elif re.match(r'^\d+(,\d+)*$', prs):
            why = ', '.join(f'#{p}' for p in prs.split(','))
        else:
            raise Refused(f'{tsv} line {n}: the last field {prs!r} is neither "own" nor pull request numbers')
        rows.append({'root': root, 'path': check_win_path(path, f'{tsv} line {n}'),
                     'sha256_before': None if before == '-' else before, 'sha256_after': after,
                     'modpack_ui_copy': ui_copy, 'zip': 'vpfix/' + rel.replace('\\', '/'), 'why': why})
    extra = sorted(set(inv[VPFIX]) - listed)
    if extra:
        raise Refused(f'payload\\{VPFIX} holds files {VPFIX_TABLE} does not name: {", ".join(extra)}')
    return rows


def file_changes_dlls(out: Path, inv: dict):
    """Lead-5672 on 5722 (5723's P1, release-builds.md 37.2): vpfix.tsv's dll lines, lower case, in the table's order:
    the VP DLLs the file changes are for. None when the payload has no vpfix folder (the field is then left out);
    Refused when the table names no DLL, a SHA-256 that is not 64 hex digits, or one DLL twice."""
    if VPFIX not in inv:
        return None
    tsv = out / 'payload' / VPFIX / VPFIX_TABLE
    dlls = []
    for n, ln in enumerate(tsv.read_bytes().decode('utf-8').replace('\r\n', '\n').split('\n'), 1):
        f = ln.split('\t')
        if f[0] != 'dll':
            continue
        h = f[1].lower() if len(f) == 2 else ''
        if not HEX64_RE.match(h):
            raise Refused(f'{tsv} line {n}: a dll line that is not "dll<TAB><sha256>": {ln[:100]!r}')
        if h in dlls:
            raise Refused(f'{tsv} line {n}: the DLL {h} is named twice')
        dlls.append(h)
    if not dlls:
        raise Refused(f'{tsv} names no dll line: the file changes would be for no Vox Populi DLL')
    return dlls


# ------------------------------------------------------------------------------------------------- zips

def write_zip(dst: Path, entries: list):
    """entries [(zip name, source path)] written sorted, each at ZIP_TIME, deflate level 9, no extra field (37.3)."""
    tmp = dst.with_name(dst.name + '.partial')
    with zipfile.ZipFile(tmp, 'w', compression=zipfile.ZIP_DEFLATED, compresslevel=9) as z:
        for name, src in sorted(entries):
            zi = zipfile.ZipInfo(name, date_time=ZIP_TIME)
            zi.compress_type = zipfile.ZIP_DEFLATED
            zi.create_system = 0
            zi.external_attr = 0
            z.writestr(zi, Path(src).read_bytes(), compress_type=zipfile.ZIP_DEFLATED, compresslevel=9)
    os.replace(tmp, dst)


def profdata_of(out: Path, x64_commit: str | None):
    """{"asset", "sha256"} of the one vp64-<pin>.profdata in --out whose pin starts the variant's x64 commit, or None."""
    found = [p for p in sorted(out.iterdir()) if p.is_file() and PROFDATA_RE.match(p.name)]
    if len(found) > 1:
        raise Refused(f'{out} holds {len(found)} profiles ({", ".join(p.name for p in found)}): one per release (D338)')
    if not found:
        return None
    pin = PROFDATA_RE.match(found[0].name).group(1)
    if not x64_commit or not x64_commit.startswith(pin):
        return None
    return {'asset': found[0].name, 'sha256': sha256_file(found[0])}


# ------------------------------------------------------------------------------------------------- main

def write_package(out, label: str | None = None, tools_tree=None) -> dict:
    """Writes the manifest, the zips and the sums lines into out; returns {name: sha256} of what it wrote."""
    out = Path(out).resolve()
    rec = read_json(out / RECORD, 'the build record')
    label = label or rec.get('release')
    if not label or not NAME_RE.match(str(label)):
        raise Refused(f'the label {label!r}: letters, digits, . _ - only')
    vp_version = rec.get('vp_version') or ''
    if not NAME_RE.match(vp_version):
        raise Refused(f'the record\'s vp_version {vp_version!r}')
    installer = check_exe(out, rec)
    inv = payload_inventory(out, rec)
    variants = [v for v in VARIANTS if v in inv]
    works = rec.get('works') or {}
    if not variants or variants[0] != 'std' or set(variants) != set(works):
        raise Refused(f'the payload holds the variants {variants}, the record\'s works {sorted(works)}: std first, the '
                      'same in both')
    config = rec.get('shell_config') or 'thin'
    options = option_rows(out, variants, config)
    changes = file_changes(out, inv, rec)
    change_dlls = file_changes_dlls(out, inv)   # 5722 (5723's P1)
    texts, tools_from = tools_sources(rec, Path(tools_tree) if tools_tree else None)
    switch = switch_of(texts, out / 'payload' / 'std')
    builds = exe_builds(texts[EXE_BUILD_H])
    mvc = (rec.get('min_vc_runtime') or {}).get('version')
    if not mvc:
        raise Refused(f'{out / RECORD} has no min_vc_runtime.version')
    source = rec.get('source')
    fork = (source or {}).get('repo') or DEFAULT_FORK
    written = {}
    packages, zips = [], []
    for v in variants:   # every check first: a refusal writes nothing
        vdir = out / 'payload' / v
        man = read_json(vdir / PACK_MANIFEST, 'the pack manifest')
        x86 = [e['sha256'].lower() for e in man.get('x86_dlls') or []]
        if not x86 or not all(HEX64_RE.match(h) for h in x86):
            raise Refused(f'{vdir / PACK_MANIFEST}: x86_dlls holds no SHA-256 (or one that is not 64 hex digits)')
        if sorted(x86) != sorted(h.lower() for h in (works[v].get('x86_dlls') or [])):
            raise Refused(f'{vdir / PACK_MANIFEST}: x86_dlls {x86}, the record says {works[v].get("x86_dlls")}')
        kept = vpproxy_lines(vdir).get('fallback_dll')
        if not kept:
            raise Refused(f'{vdir / VPPROXY} has no fallback_dll= line')
        check_win_path(kept, f'{vdir / VPPROXY} fallback_dll')
        if REPLACES not in inv[v]:
            raise Refused(f'{vdir / REPLACES} is missing (the proxy)')
        entries, files = [], []
        for rel, (h, n) in inv[v].items():
            zname = 'payload/' + rel.replace('\\', '/')
            entries.append((zname, vdir / rel))
            files.append({'zip': zname, 'root': 'cpdir', 'path': check_win_path(rel, f'payload\\{v}'), 'sha256': h,
                          'size': n})
        for c in changes:
            entries.append((c['zip'], out / 'payload' / VPFIX / c['zip'][len('vpfix/'):].replace('/', os.sep)))
        asset = f'VP64-Package-{label}-for-VP{vp_version}-{v}.zip'
        zips.append((asset, entries))
        packages.append({'variant': v, 'asset': asset, 'x86_dlls': x86, 'x86_dll_kept_as': kept, 'replaces': REPLACES,
                         'profdata': profdata_of(out, works[v].get('x64_commit')),
                         'files': sorted(files, key=lambda f: f['zip'])})
    for (asset, entries), pk in zip(zips, packages):
        write_zip(out / asset, entries)
        written[asset] = pk['sha256'] = sha256_file(out / asset)
        pk['size'] = (out / asset).stat().st_size
    doc = {
        'format': FORMAT, 'needs_reader': NEEDS_READER,
        'release': {'label': label, 'vp_release': works['std'].get('tag') or f'Release-{vp_version}',
                    'vp_version': vp_version, 'vp_link': rec.get('vp_link'), 'shell_config': config,
                    'source': source, 'installer': installer, 'test_build': bool(rec.get('test_build')),
                    # epic 5672 (MC #54422): build_installer --no-live-fields, a hotfix on a take older than 5722
                    **({'live_fields': False, 'live_fields_why': rec['no_live_fields']}
                       if rec.get('no_live_fields') else {})},
        'requires': {'exe_builds': builds, 'min_vc_runtime': mvc},
        'packages': packages,
        'file_changes': changes,
        **({'file_changes_dlls': change_dlls} if change_dlls is not None else {}),
        'switch': switch,
        'options': options,
        'options_live': False,
        'links': {'releases': fork.rstrip('/') + '/releases', 'issues': fork.rstrip('/') + '/issues'},
    }
    body = (json.dumps(doc, indent=2, sort_keys=True, ensure_ascii=False) + '\n').encode('utf-8')
    tmp = out / (MANIFEST + '.partial')
    tmp.write_bytes(body)
    os.replace(tmp, out / MANIFEST)
    written = {MANIFEST: sha256_bytes(body), **written}
    write_sums(out, written)
    print(f'package: OK {out / MANIFEST} sha256 {written[MANIFEST]} ({len(options)} options, {len(changes)} file '
          f'changes, {len(builds)} EXE builds; tools files from {tools_from})', flush=True)
    for name, h in written.items():
        if name != MANIFEST:
            print(f'package: OK {out / name} sha256 {h} ({(out / name).stat().st_size} bytes)', flush=True)
    return written


def write_sums(out: Path, written: dict):
    """SHA256SUMS.txt: its lines as they are (the .exe's first), less any earlier line of these names, then one line
    each for the manifest and the zips, "<sha256>  <name>", LF."""
    p = out / SUMS
    lines = [ln for ln in p.read_bytes().decode('ascii').split('\n') if ln]
    keep = [ln for ln in lines if ln.split('  ', 1)[-1] not in written]
    if not keep or keep[0] != lines[0]:
        raise Refused(f'{p}: its first line names a file of the package, not the .exe')
    keep += [f'{h}  {name}' for name, h in written.items()]
    tmp = out / (SUMS + '.partial')
    tmp.write_bytes(('\n'.join(keep) + '\n').encode('ascii'))
    os.replace(tmp, p)


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.split('\n\n')[0])
    ap.add_argument('--out', required=True, help='the --out folder of a finished build_installer.py run')
    ap.add_argument('--label', help='the release\'s label in the asset names (default: the record\'s release)')
    ap.add_argument('--tools-tree', help='read the build table and the helper\'s key table from this folder (tests)')
    try:
        a = ap.parse_args(argv)
    except SystemExit as e:
        return 2 if e.code not in (0, None) else 0
    try:
        write_package(a.out, a.label, a.tools_tree)
        return 0
    except Refused as e:
        print(f'package: REFUSED: {e}', flush=True)
        return 4
    except (Failed, OSError) as e:
        print(f'package: FAILED: {type(e).__name__}: {e}', flush=True)
        return 1


if __name__ == '__main__':
    sys.exit(main())
