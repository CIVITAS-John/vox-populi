#!/usr/bin/env python3
"""Installs a VP64 release from its vp64-package.json and one package zip into an explicitly named test copy
(ticket 5723, epic 5672; the format is research/06-tooling-and-workflows/release-builds.md section 37).

    python -I tools/release/package_reader.py install --manifest <vp64-package.json> --zip <package.zip>
        --variant std|m43 --form mods|modpack --mygames <dir> --game-dir <dir> [--cpdir <dir>]
        [--set Section.Key=V ...]

Every path is required and has no default (5198). --cpdir is required in the modpack form (the modpack's
Mods\\(1) Community Patch); in the mods form it is <mygames>\\MODS\\(1) Community Patch and may be left out (when
given it must be that folder). --set takes the same items as the installer's /P64OPT (one per --set).

It does what the installer's silent install (tools/installer/install.iss P64Install, patch64.iss CurStepChanged) does
for a fresh install, and nothing else (37.2's closed set of actions):
  - checks: format 1; needs_reader not above READER_VERSION (else the update text of 37.2); every path of the json
    valid (no "..", no drive, no leading backslash, no name Windows refuses); the zip's size and SHA-256 as the json
    names them; every zip entry named by the json, with its SHA-256 and size (checked BEFORE anything is placed, and
    every placed file is hashed again AFTER placing); the payload's own rules (install.iss P64InstallCore); VP's DLL in
    the package's x86_dlls; no patch already in the folder;
  - VP's DLL copied to x86_dll_kept_as, checked against x86_dlls; the package's DLL placed over `replaces`;
  - Vox Populi's files of file_changes replaced only on sha256_before (the modpack's UI copy both or neither; a file
    already at sha256_after counted as done; anything else left and named), by install.iss P64PlaceVpFixes' rules;
  - the rest of the payload placed into the cpdir; vpproxy.ini gets the installer's comment lines about the fixes;
  - VP64Options.ini: the release's option set (i3) and the --set choices, by P64MergeChoices and P64WriteOptions;
  - the package's own vp64helper.exe `on --config --options --vp64-options` (i2, i3: config.ini through the helper
    only), then `terrain-cap on --graphics` (every configuration; a failure is a note, as in install.iss);
  - the manifest it installed from laid at <cpdir>\\VP64\\vp64-package.json (37.3).
No program other than that helper, no download, no registry write. Not done (the installer's own business, excluded
from 37.4's compare): <My Games>\\VP64\\install\\ (record and backups), the logs, the Start-menu entry, the remembered
folders. An update over an installed patch is refused (the installer removes it first; the reader is for fresh test
copies).

Refused, with nothing written (exit 6): any named path, and any place written, that resolves (realpath, any letter
case) under the real user's Documents\\My Games\\Sid Meier's Civilization 5 or under a Steam library's
steamapps\\common (the Steam folders and libraries read from the registry and libraryfolders.vdf, read only).

Exit codes: 0 installed; 2 usage (a missing or malformed argument, a --set the release does not take); 3 the json
refused (format, needs_reader, a field or path that is not valid); 4 the zip refused (size, SHA-256, an entry missing,
extra or of another hash, the payload's own rules); 5 the target refused (VP's DLL not one the package is for, the
patch already there, config.ini or VP64Options.ini the helper cannot take); 6 an owner path; 7 the install failed and
was undone (a write refused, the helper's `on` refused).

Proposals of 5723 to lead-5672 (#46664), followed until answered, each marked PROPOSAL in the code:
  P1 file_changes_dlls (top level, a list of SHA-256): the VP DLLs the fixes are for (vpfix.tsv's dll lines); absent:
     the package's x86_dlls;
  P2 `terrain-cap on` belongs to the closed set (install.iss runs it as its last step in every configuration);
  P3 vpproxy.ini's comment lines about the fixes are written as install.iss writes them, byte for byte;
  P4 file_changes' why "#a,#b" is the pull request list "a,b" of vpfix.tsv, "own..." is "own";
  P5 the option set is the payload's VP64/release-options.txt (i3), as install.iss reads it.

Python standard library only. Written 2026-12-17 for this repository (GPL-3.0-or-later).
"""
from __future__ import annotations

import argparse
import hashlib
import io
import json
import os
import re
import subprocess
import sys
import zipfile

READER_VERSION = 1
FORMAT = 1
UPDATE_TEXT = 'update the launcher (or tools/release/package_reader.py) to install this release'

EXIT_OK, EXIT_USAGE, EXIT_MANIFEST, EXIT_PACKAGE, EXIT_TARGET, EXIT_OWNER, EXIT_FAILED = 0, 2, 3, 4, 5, 6, 7

CP_FOLDER = '(1) Community Patch'
INI_NAME = 'vpproxy.ini'
HELPER_NAME = 'vp64helper.exe'
MANIFEST_IN_PAYLOAD = 'VP64\\manifest.json'
OPTION_SET = 'VP64\\release-options.txt'
OPTIONS_FILE = 'VP64Options.ini'
GFX_NAME = 'GraphicsSettingsDX11.ini'
LAID_MANIFEST = 'VP64\\vp64-package.json'
TMP_SUFFIX = '.p64tmp'
HELPER_CONFIGS = ('i2', 'i3')
CONFIGS = ('thin', 'i2', 'i3')
HELPER_OWNED = ('renderer', 'serverrenderer')
COMPOSITE = ('shell_composite.dll', 'shell_composite.sha256', 'shell_composite.ini')
SIDE_FILES = ('vp64-config-side.ini', 'vp64-options-side.ini')
GAME_NAME = "Sid Meier's Civilization 5"
# install.iss P64PlaceVpFixes: the only files of the game folder and of My Games\Text the fixes may change
GAME_ROWS = ('UI_bc1\\GameSetup\\PopulateUniques.lua', 'UI_bc1\\Options\\OptionsMenu.lua')
ADDED_ROW = 'VPUI\\FrontEnd\\LoadMenu.lua'
TEXT_ROW = 'VPUI Text\\VPUI_tips_en_us.xml'

HEX64 = re.compile(r'^[0-9a-f]{64}$')
OPT_NAME = re.compile(r'^[A-Za-z][A-Za-z0-9_]{0,63}$')
OPT_INT = re.compile(r'^-?[0-9]{1,9}$')
RESERVED = {'con', 'prn', 'aux', 'nul'} | {f'com{i}' for i in range(1, 10)} | {f'lpt{i}' for i in range(1, 10)}
BAD_CHARS = set('<>:"/|?*') | {chr(i) for i in range(32)}
TRIM = ''.join(chr(i) for i in range(33))   # Pascal Trim: every character up to the space


class Refused(Exception):
    def __init__(self, code: int, text: str):
        super().__init__(text)
        self.code = code
        self.text = text


def say(s: str) -> None:
    print(s, flush=True)


def sha256_bytes(b: bytes) -> str:
    return hashlib.sha256(b).hexdigest()


def sha256_file(path: str) -> str:
    """Lower-case SHA-256 of a file, '' when it is missing or cannot be read (install.iss P64Sha)."""
    if not os.path.isfile(path):
        return ''
    h = hashlib.sha256()
    try:
        with open(path, 'rb') as f:
            for chunk in iter(lambda: f.read(1 << 20), b''):
                h.update(chunk)
    except OSError:
        return ''
    return h.hexdigest()


def same_text(a: str, b: str) -> bool:
    return a.lower() == b.lower()


def starts_text(s: str, prefix: str) -> bool:
    return s.lower().startswith(prefix.lower())


def ptrim(s: str) -> str:
    return s.strip(TRIM)


def join(root: str, rel: str) -> str:
    return os.path.join(root, *rel.split('\\'))


# ---------------------------------------------------------------------------------------------------------------
# The owner's folders (read only: the environment, the registry and libraryfolders.vdf)

def _reg_value(hive: str, key: str, name: str):
    """One registry value as text, None when there is none. Read only. Tests replace this function."""
    try:
        import winreg
    except ImportError:
        return None
    root = {'HKCU': winreg.HKEY_CURRENT_USER, 'HKLM': winreg.HKEY_LOCAL_MACHINE}[hive]
    try:
        with winreg.OpenKey(root, key, 0, winreg.KEY_READ) as k:
            v, _t = winreg.QueryValueEx(k, name)
    except OSError:
        return None
    return v if isinstance(v, str) else None


def _documents_dirs() -> list:
    out = []
    env = os.environ
    for var in ('USERPROFILE',):
        if env.get(var):
            out.append(os.path.join(env[var], 'Documents'))
    for var in ('OneDrive', 'OneDriveConsumer', 'OneDriveCommercial'):
        if env.get(var):
            out.append(os.path.join(env[var], 'Documents'))
    for key in (r'Software\Microsoft\Windows\CurrentVersion\Explorer\User Shell Folders',
                r'Software\Microsoft\Windows\CurrentVersion\Explorer\Shell Folders'):
        v = _reg_value('HKCU', key, 'Personal')
        if v:
            out.append(os.path.expandvars(v))
    return out


def _steam_roots() -> list:
    out = []
    for hive, key, name in (('HKCU', r'Software\Valve\Steam', 'SteamPath'),
                            ('HKLM', r'SOFTWARE\WOW6432Node\Valve\Steam', 'InstallPath'),
                            ('HKLM', r'SOFTWARE\Valve\Steam', 'InstallPath')):
        v = _reg_value(hive, key, name)
        if v:
            out.append(v.replace('/', '\\'))
    for var in ('ProgramFiles(x86)', 'ProgramFiles'):
        if os.environ.get(var):
            out.append(os.path.join(os.environ[var], 'Steam'))
    return out


VDF_PATH = re.compile(r'"path"\s+"((?:[^"\\]|\\.)*)"', re.IGNORECASE)


def _steam_libraries() -> list:
    libs = []
    for root in _steam_roots():
        libs.append(root)
        for rel in (('steamapps', 'libraryfolders.vdf'), ('config', 'libraryfolders.vdf')):
            p = os.path.join(root, *rel)
            try:
                with open(p, 'r', encoding='utf-8', errors='replace') as f:
                    text = f.read()
            except OSError:
                continue
            for m in VDF_PATH.finditer(text):
                libs.append(m.group(1).replace('\\\\', '\\'))
    return libs


def _norm(p: str) -> str:
    return os.path.normcase(os.path.realpath(os.path.abspath(p)))


def owner_roots() -> list:
    """(what, folder) for every folder the reader never touches, each resolved (realpath)."""
    roots = []
    for d in _documents_dirs():
        roots.append(('the real My Games folder', _norm(os.path.join(d, 'My Games', GAME_NAME))))
    for lib in _steam_libraries():
        roots.append(("a Steam library's steamapps\\common", _norm(os.path.join(lib, 'steamapps', 'common'))))
    seen, out = set(), []
    for what, r in roots:
        if r not in seen:
            seen.add(r)
            out.append((what, r))
    return out


def under(path_norm: str, root_norm: str) -> bool:
    return path_norm == root_norm or path_norm.startswith(root_norm.rstrip('\\/') + os.sep)


def owner_hit(path: str, roots) -> str:
    """'' when `path` is not the owner's; else the refusal's text."""
    n = _norm(path)
    for what, r in roots:
        if under(n, r):
            return f'{path} resolves to {n}, under {what} ({r}): the reader installs into test copies only'
    return ''


# ---------------------------------------------------------------------------------------------------------------
# The json (37.2)

def valid_rel(p) -> bool:
    """A path of the json: backslashes, relative, no '..', no drive, no name Windows refuses."""
    if not isinstance(p, str) or p == '' or p.startswith('\\'):
        return False
    for part in p.split('\\'):
        if part in ('', '.', '..') or part != part.rstrip(' .') or any(c in BAD_CHARS for c in part):
            return False
        if part.split('.')[0].lower().rstrip(' ') in RESERVED:
            return False
    return True


def valid_zip_name(n: str) -> bool:
    if not n or n.startswith('/') or '\\' in n:
        return False
    return valid_rel(n.replace('/', '\\'))


def is_hex(v) -> bool:
    return isinstance(v, str) and bool(HEX64.match(v))


def is_int(v) -> bool:
    return isinstance(v, int) and not isinstance(v, bool)


def plain_name(v) -> bool:
    return isinstance(v, str) and valid_rel(v) and '\\' not in v


def load_manifest(raw: bytes, variant: str) -> dict:
    """The json checked as 37.2 says; the chosen package and the fields the reader uses. Raises Refused(3)."""
    def bad(text):
        raise Refused(EXIT_MANIFEST, f'vp64-package.json: {text}')
    try:
        m = json.loads(raw.decode('utf-8'))
    except (UnicodeDecodeError, ValueError) as e:
        bad(f'not valid UTF-8 JSON ({e})')
    if not isinstance(m, dict):
        bad('not a JSON object')
    if not is_int(m.get('format')) or m['format'] != FORMAT:
        bad(f'format {m.get("format")!r}; this reader reads format {FORMAT} only: {UPDATE_TEXT}')
    nr = m.get('needs_reader')
    if not is_int(nr) or nr < 1:
        bad(f'needs_reader {nr!r} is not a whole number from 1')
    if nr > READER_VERSION:
        bad(f'needs_reader {nr}, this reader is version {READER_VERSION}: {UPDATE_TEXT}')
    rel = m.get('release')
    if not isinstance(rel, dict):
        bad('no "release" object')
    label = rel.get('label')
    if not isinstance(label, str) or not label or any(ord(c) < 32 for c in label):
        bad(f'release.label {label!r}')
    config = rel.get('shell_config')
    if config not in CONFIGS:
        bad(f'release.shell_config {config!r}: one of {", ".join(CONFIGS)}')
    pkgs = m.get('packages')
    if not isinstance(pkgs, list) or not pkgs:
        bad('no "packages" list')
    seen_v, pkg = set(), None
    for p in pkgs:
        if not isinstance(p, dict) or p.get('variant') not in ('std', 'm43'):
            bad(f'a package without variant std or m43: {p!r:.120}')
        if p['variant'] in seen_v:
            bad(f'two packages of variant {p["variant"]}')
        seen_v.add(p['variant'])
        if p['variant'] == variant:
            pkg = p
    if pkg is None:
        bad(f'no package of variant {variant}')
    if not is_hex(pkg.get('sha256')) or not is_int(pkg.get('size')) or pkg['size'] < 0:
        bad(f'package {variant}: sha256 or size not valid')
    x86 = pkg.get('x86_dlls')
    if not isinstance(x86, list) or not x86 or not all(is_hex(h) for h in x86):
        bad(f'package {variant}: x86_dlls must list SHA-256 values')
    for k in ('x86_dll_kept_as', 'replaces'):
        if not plain_name(pkg.get(k)):
            bad(f'package {variant}: {k} {pkg.get(k)!r} is not a file name')
    if same_text(pkg['x86_dll_kept_as'], pkg['replaces']):
        bad(f'package {variant}: x86_dll_kept_as and replaces name the same file')
    files = pkg.get('files')
    if not isinstance(files, list) or not files:
        bad(f'package {variant}: no files')
    paths = set()
    for f in files:
        if not isinstance(f, dict):
            bad(f'package {variant}: a file row that is not an object')
        if f.get('root') != 'cpdir':
            bad(f'package {variant}: file {f.get("path")!r}: root {f.get("root")!r} (a payload file\'s root is cpdir)')
        if not valid_rel(f.get('path')):
            bad(f'package {variant}: path {f.get("path")!r} is not valid')
        if f.get('zip') != 'payload/' + f['path'].replace('\\', '/'):
            bad(f'package {variant}: file {f["path"]}: zip {f.get("zip")!r}, expected payload/<path>')
        if not is_hex(f.get('sha256')) or not is_int(f.get('size')) or f['size'] < 0:
            bad(f'package {variant}: file {f["path"]}: sha256 or size not valid')
        if f['path'].lower() in paths:
            bad(f'package {variant}: {f["path"]} named twice')
        paths.add(f['path'].lower())
    for need in (pkg['replaces'], HELPER_NAME, INI_NAME, MANIFEST_IN_PAYLOAD):
        if need.lower() not in paths:
            bad(f'package {variant}: the payload has no {need}')
    if pkg['x86_dll_kept_as'].lower() in paths:
        bad(f'package {variant}: the payload holds {pkg["x86_dll_kept_as"]} (VP\'s DLL is never shipped)')
    if LAID_MANIFEST.lower() in paths:
        bad(f'package {variant}: the payload holds {LAID_MANIFEST}, the reader\'s own file (37.3)')
    changes = m.get('file_changes', [])
    if not isinstance(changes, list):
        bad('"file_changes" is not a list')
    rows = [check_change(c, bad) for c in changes]
    fix_dlls = m.get('file_changes_dlls')   # PROPOSAL P1 (#46664)
    if fix_dlls is None:
        fix_dlls = list(x86)
    elif not isinstance(fix_dlls, list) or not all(is_hex(h) for h in fix_dlls):
        bad('file_changes_dlls must list SHA-256 values')
    opts = m.get('options', [])
    if not isinstance(opts, list):
        bad('"options" is not a list')
    return {'json': m, 'label': label, 'config': config, 'pkg': pkg, 'rows': rows, 'fix_dlls': fix_dlls,
            'options': [o for o in opts if isinstance(o, dict)]}


def check_change(c, bad) -> dict:
    """One row of file_changes as install.iss reads a vpfix.tsv row (Rel = the zip path after vpfix/)."""
    if not isinstance(c, dict):
        bad('a file_changes row that is not an object')
    root, path, z = c.get('root'), c.get('path'), c.get('zip')
    if root not in ('mods', 'game_dlc', 'mygames_text'):
        bad(f'file_changes {path!r}: root {root!r}')
    if not valid_rel(path):
        bad(f'file_changes: path {path!r} is not valid')
    if not isinstance(z, str) or not z.startswith('vpfix/') or not valid_zip_name(z):
        bad(f'file_changes {path}: zip {z!r} is not vpfix/<path>')
    rel = z[len('vpfix/'):].replace('/', '\\')
    want_root = ('game_dlc' if starts_text(rel, 'VPUI\\') or starts_text(rel, 'UI_bc1\\')
                 else 'mygames_text' if starts_text(rel, 'VPUI Text\\') else 'mods')
    want_path = rel[len('VPUI Text\\'):] if want_root == 'mygames_text' else rel
    if root != want_root or not same_text(path, want_path):
        bad(f'file_changes {path}: root {root} and path do not match its zip {z} (expected root {want_root}, '
            f'path {want_path})')
    before, after = c.get('sha256_before'), c.get('sha256_after')
    if not is_hex(after):
        bad(f'file_changes {path}: sha256_after not valid')
    if before is None:
        if not same_text(rel, ADDED_ROW):   # install.iss: '-' only on the one file the fixes add
            bad(f'file_changes {path}: sha256_before null on a file other than {ADDED_ROW} (a line not understood)')
    elif not is_hex(before):
        bad(f'file_changes {path}: sha256_before not valid')
    ui = c.get('modpack_ui_copy')
    if ui is not None and not plain_name(ui):
        bad(f'file_changes {path}: modpack_ui_copy {ui!r} is not a file name')
    why = c.get('why', '')
    if not isinstance(why, str):
        bad(f'file_changes {path}: why is not a text')
    # PROPOSAL P4 (#46664): "own..." is vpfix.tsv's "own"; "#a,#b" its pull request list "a,b"
    if why.strip().lower().startswith('own'):
        prs = ['own']
    else:
        prs = [t.strip().lstrip('#').strip() for t in why.split(',')]
        prs = [t for t in prs if t]
    return {'root': root, 'path': path, 'rel': rel, 'zip': z, 'before': before or '-', 'after': after,
            'ui': ui or '-', 'prs': prs}


# ---------------------------------------------------------------------------------------------------------------
# The zip (37.3)

def read_zip(zip_path: str, m: dict) -> dict:
    """{zip name: bytes} for every file entry, each checked against the json. Raises Refused(4)."""
    pkg = m['pkg']
    try:
        raw = open(zip_path, 'rb').read()
    except OSError as e:
        raise Refused(EXIT_PACKAGE, f'cannot read {zip_path}: {e}')
    if len(raw) != pkg['size'] or sha256_bytes(raw) != pkg['sha256']:
        raise Refused(EXIT_PACKAGE, f'{zip_path}: size {len(raw)}, SHA-256 {sha256_bytes(raw)}; the json names size '
                      f'{pkg["size"]}, SHA-256 {pkg["sha256"]}')
    want = {f['zip']: (f['sha256'], f['size']) for f in pkg['files']}
    for r in m['rows']:
        want[r['zip']] = (r['after'], None)
    got = {}
    try:
        with zipfile.ZipFile(io.BytesIO(raw)) as zf:
            for info in zf.infolist():
                if info.is_dir():
                    continue
                n = info.filename
                if not valid_zip_name(n):
                    raise Refused(EXIT_PACKAGE, f'{zip_path}: entry {n!r} is not a valid path')
                if n in got:
                    raise Refused(EXIT_PACKAGE, f'{zip_path}: entry {n} twice')
                if n not in want:
                    raise Refused(EXIT_PACKAGE, f'{zip_path}: entry {n} is not named by the json')
                got[n] = zf.read(info)
    except zipfile.BadZipFile as e:
        raise Refused(EXIT_PACKAGE, f'{zip_path}: not a zip ({e})')
    for n, (sha, size) in want.items():
        if n not in got:
            raise Refused(EXIT_PACKAGE, f'{zip_path}: no entry {n}, which the json names')
        h = sha256_bytes(got[n])
        if h != sha or (size is not None and len(got[n]) != size):
            raise Refused(EXIT_PACKAGE, f'{zip_path}: entry {n} has SHA-256 {h}, size {len(got[n])}; the json '
                          f'names {sha}, size {size}')
    return got


def payload_bytes(m: dict, data: dict) -> dict:
    """{path (backslashes, as in the json): bytes} of the payload."""
    return {f['path']: data[f['zip']] for f in m['pkg']['files']}


def payload_get(pay: dict, rel: str):
    for k, v in pay.items():
        if same_text(k, rel):
            return v
    return None


def payload_manifest_x86(b: bytes) -> list:
    try:
        j = json.loads(b.decode('utf-8'))
        if j.get('format') != 1:
            raise ValueError(f'format {j.get("format")!r}')
        out = [d['sha256'].lower() for d in j['x86_dlls']]
        if not out or not all(HEX64.match(h) for h in out):
            raise ValueError('x86_dlls')
        return out
    except (ValueError, KeyError, TypeError, AttributeError) as e:
        raise Refused(EXIT_PACKAGE, f'the payload\'s {MANIFEST_IN_PAYLOAD} cannot be read ({e})')


# ---------------------------------------------------------------------------------------------------------------
# Options (install.iss P64ReadOptionSet, P64MergeChoices, P64IniSet, P64WriteOptions; patch64.iss OptFromParam)

def split_lines(text: str) -> list:
    """Inno's LoadStringsFromFile: lines end at CR LF, LF or CR; no empty line after the last line end."""
    lines = re.split(r'\r\n|\n|\r', text)
    if lines and lines[-1] == '':
        lines.pop()
    return lines


def field(line: str, idx: int) -> str:
    parts = line.split('\t')
    return parts[idx] if idx < len(parts) else ''


def read_option_set(b: bytes) -> list:
    """[(section, key, value)] of VP64/release-options.txt. Raises Refused(4)."""
    text = b.decode('cp1252', errors='replace')
    if text.startswith('﻿'):
        text = text[1:]
    if text.startswith('ï»¿'):
        text = text[3:]
    rows = []
    for line in split_lines(text):
        if ptrim(line) == '' or ptrim(line)[0] == '#':
            continue
        s, k, v = ptrim(field(line, 0)), ptrim(field(line, 1)), ptrim(field(line, 2))
        if not OPT_NAME.match(s) or not OPT_NAME.match(k) or not OPT_INT.match(v) or field(line, 3) != '':
            raise Refused(EXIT_PACKAGE, f'the option set {OPTION_SET} has a row that is not '
                          f'"Section<TAB>Key<TAB>integer": {line}')
        if (s.lower(), k.lower()) == HELPER_OWNED:
            raise Refused(EXIT_PACKAGE, f'the option set {OPTION_SET} names [Renderer] ServerRenderer, which '
                          '`vp64helper on` sets')
        if any(same_text(s, a) and same_text(k, b2) for a, b2, _ in rows):
            raise Refused(EXIT_PACKAGE, f'the option set {OPTION_SET} names [{s}] {k} twice')
        rows.append((s, k, v))
    if not rows:
        raise Refused(EXIT_PACKAGE, f'the option set {OPTION_SET} is empty')
    return rows


def opt_quoted(s: str) -> bool:
    return (2 <= len(s) <= 66 and s[0] == '"' and s[-1] == '"'
            and not any(c == '"' or ord(c) < 32 or ord(c) == 127 for c in s[1:-1]))


def opt_differs(v: str, d: str) -> bool:
    if OPT_INT.match(v) and OPT_INT.match(d):
        return int(v) != int(d)
    return v != d


def choices_from_sets(sets: list, options: list) -> list:
    """[(section, key, value, default)] from the --set items, as patch64.iss OptFromParam takes /P64OPT. Raises
    Refused(2)."""
    out = []
    for item in sets:
        item = item.strip()
        if not item:
            continue
        q, p = item.find('.'), item.find('=')
        if q < 1 or p < q + 2:
            raise Refused(EXIT_USAGE, f'--set "{item}" is not Section.Key=value')
        sec, key, val = item[:q], item[q + 1:p], item[p + 1:]
        opt = next((o for o in options if isinstance(o.get('key'), str) and same_text(o['key'], key)), None)
        if opt is None or not isinstance(opt.get('section'), str) or not same_text(opt['section'], sec):
            raise Refused(EXIT_USAGE, f'--set [{sec}] {key} is not an option of this release')
        if (opt['section'].lower(), opt['key'].lower()) == HELPER_OWNED:
            raise Refused(EXIT_USAGE, f'--set [{sec}] {key} is set by `vp64helper on`, not by a choice')
        text_kind = opt.get('kind') == 'text'
        lo = opt.get('min') if is_int(opt.get('min')) else 0
        hi = opt.get('max') if is_int(opt.get('max')) else (1 if text_kind else 0)
        if not re.match(r'^-?[0-9]+$', val) or not lo <= int(val) <= hi:
            raise Refused(EXIT_USAGE, f'--set {key} = {val} is not a whole number from {lo} to {hi}')
        v = int(val)
        if text_kind:
            if v == 1:       # a text option's 1 leaves the player's file as it is: no choice
                continue
            dtext = opt.get('default') if isinstance(opt.get('default'), str) else ''
            out.append((opt['section'], opt['key'], '""', f'"{dtext}"'))
        else:
            d = opt.get('default')
            out.append((opt['section'], opt['key'], str(v), str(d) if is_int(d) else str(d)))
    return out


def ini_section(line: str):
    t = ptrim(line)
    if len(t) >= 2 and t[0] == '[' and t[-1] == ']':
        return ptrim(t[1:-1])
    return None


def ini_key_line(line: str, key: str):
    """(sets the key, commented) by install.iss P64IniKeyLine."""
    t = ptrim(line)
    commented = t != '' and t[0] == ';'
    if commented:
        t = ptrim(t[1:])
    p = t.find('=')
    if p < 0:
        return False, commented
    hit = same_text(ptrim(t[:p]), key)
    if hit and commented:
        hit = bool(OPT_INT.match(ptrim(t[p + 1:])))
    return hit, commented


def ini_set(lines: list, section: str, key: str, val: str) -> None:
    n = len(lines)
    sec_line = last_in = unc = com = -1
    in_sec = in_first = False
    for i in range(n):
        cur = ini_section(lines[i])
        if cur is not None:
            in_sec = same_text(cur, section)
            in_first = in_sec and sec_line < 0
            if in_first:
                sec_line = last_in = i
        elif in_sec:
            if in_first and ptrim(lines[i]) != '':
                last_in = i
            hit, c = ini_key_line(lines[i], key)
            if hit:
                if not c:
                    unc = i
                elif com < 0:
                    com = i
    at = unc if unc >= 0 else com
    if at >= 0:
        lines[at] = f'{key} = {val}'
        return
    if sec_line >= 0:
        lines.insert(last_in + 1, f'{key} = {val}')
        return
    if n > 0 and ptrim(lines[n - 1]) != '':
        lines.append('')
    lines.append(f'[{section}]')
    lines.append(f'{key} = {val}')


def read_opt_lines(path: str):
    """(lines, eol) of the options file by install.iss P64ReadOptLines. Raises Refused(5) on a file that is not
    plain text."""
    if not os.path.isfile(path):
        return [], '\r\n'
    raw = open(path, 'rb').read()
    if raw[:2] in (b'\xff\xfe', b'\xfe\xff') or b'\x00' in raw:
        raise Refused(EXIT_TARGET, f'{path} is not a plain text file (UTF-16 or binary); the release\'s options were '
                      'not written. Delete it (the patch writes a fresh one) and run the installer again')
    text = raw.decode('cp1252', errors='replace')
    eol = '\n' if ('\n' in text and '\r\n' not in text) else '\r\n'
    lines = text.split('\n')
    if lines and lines[-1] == '':
        lines.pop()
    lines = [ln[:-1] if ln.endswith('\r') else ln for ln in lines]
    return lines, eol


def opt_uncommented(lines: list, section: str, key: str) -> bool:
    in_sec = False
    for ln in lines:
        cur = ini_section(ln)
        if cur is not None:
            in_sec = same_text(cur, section)
        elif in_sec:
            hit, c = ini_key_line(ln, key)
            if hit and not c:
                return True
    return False


def merge_choices(rows: list, choices: list, opt_path: str) -> list:
    """install.iss P64MergeChoices. rows: [[s, k, v]]."""
    for i, (s, k, v, d) in enumerate(choices):
        if not OPT_NAME.match(s) or not OPT_NAME.match(k) or not (OPT_INT.match(v) or opt_quoted(v)) \
                or not (OPT_INT.match(d) or opt_quoted(d)) or bool(OPT_INT.match(v)) != bool(OPT_INT.match(d)):
            raise Refused(EXIT_USAGE, f'a choice is not "[Section] Key = integer" or "[Section] Key = "text"": '
                          f'[{s}] {k} = {v} (default {d})')
        if any(same_text(choices[j][1], k) for j in range(i)):
            raise Refused(EXIT_USAGE, f'the choices name {k} twice')
    if not choices:
        return rows
    lines, _eol = read_opt_lines(opt_path)
    for s, k, v, d in choices:
        found = -1
        for j, r in enumerate(rows):
            if same_text(r[0], s) and same_text(r[1], k):
                found = j
        if found >= 0:
            rows[found][2] = v
        elif opt_differs(v, d) or opt_uncommented(lines, s, k):
            rows.append([s, k, v])
    return rows


def options_text(opt_path: str, label: str, rows: list) -> bytes:
    """install.iss P64WriteOptions' new text of the options file."""
    lines, eol = read_opt_lines(opt_path)
    if not os.path.isfile(opt_path):
        lines = [f'; VP64Options.ini - options of the Vox Populi 64-bit patch, written by its installer ({label}).',
                 '; Every option is described in OPTIONS.md, shipped with the patch. Delete this file to get the full',
                 '; file with every option at the next start (this also drops the settings the installer made).']
    for s, k, v in rows:
        ini_set(lines, s, k, v)
    return ''.join(ln + eol for ln in lines).encode('cp1252', errors='replace')


def config_ini_problem(mg: str) -> str:
    """install.iss P64ConfigIniProblem: '' when `vp64helper on` can take config.ini."""
    f = os.path.join(mg, 'config.ini')
    if not os.path.isfile(f):
        return f'no config.ini in {mg}: start the game once with Vox Populi, then run this installer again'
    if not os.access(f, os.W_OK):
        return (f'{f} is read-only, so the patch cannot write its settings into it. Clear its Read-only box, then run '
                'this installer again; nothing was changed')
    raw = open(f, 'rb').read()
    if raw[:2] in (b'\xff\xfe', b'\xfe\xff'):
        return f'{f} is saved as UTF-16 ("Unicode"), which the patch cannot edit; nothing was changed'
    if b'\x00' in raw:
        return f'{f} is not a text file (it holds NUL bytes); nothing was changed'
    b = 3 if raw[:3] == b'\xef\xbb\xbf' else 0
    found = False
    for line in raw[b:].split(b'\n'):
        if line.endswith(b'\r'):
            line = line[:-1]
        if line.strip(b' \t').lower() == b'[disablesystems]':
            found = True
            break
    if not found:
        if b'[disablesystems]' in raw.lower():
            return (f'{f} has a [DisableSystems] line the patch cannot read: its line ends are not the game\'s own '
                    '(CR LF); nothing was changed')
        return f'{f} has no [DisableSystems] section (an empty or damaged file); nothing was changed'
    return ''


# ---------------------------------------------------------------------------------------------------------------
# The helper (the one program the reader runs)

def run_helper(exe: str, args: list, cwd: str):
    """(started, exit code, what it printed). Tests replace this function with a fake that records its arguments."""
    try:
        r = subprocess.run([exe] + list(args), cwd=cwd, capture_output=True, text=True, errors='replace',
                           timeout=300, creationflags=getattr(subprocess, 'CREATE_NO_WINDOW', 0))
    except (OSError, subprocess.SubprocessError) as e:
        return False, 2, str(e)
    said = ' / '.join(s.strip() for s in (r.stdout + '\n' + r.stderr).splitlines() if s.strip())
    return True, r.returncode, said


# ---------------------------------------------------------------------------------------------------------------
# Writes: every one checked against the owner's folders and its named root, journaled, undone on a failure

class Writer:
    def __init__(self, roots, owner):
        self.roots = [(r, _norm(r)) for r in roots]   # the named folders writes may go into
        self.owner = owner
        self.journal = []   # (path, bytes before or None)
        self.dirs = []      # folders created

    def check(self, path: str) -> None:
        hit = owner_hit(path, self.owner)
        if hit:
            raise Refused(EXIT_OWNER, hit)
        ab = os.path.abspath(path)
        for r, rn in self.roots:
            ra = os.path.abspath(r)
            if under(os.path.normcase(ab), os.path.normcase(ra)):
                rel = os.path.relpath(ab, ra)
                want = os.path.normcase(os.path.join(rn, rel)) if rel != '.' else rn
                if _norm(ab) != want:   # a junction or link on the way
                    raise Refused(EXIT_FAILED, f'{path} resolves to {_norm(ab)}, not under its folder {r}: a link '
                                  'or junction on the way; nothing is written through links')
                return
        raise Refused(EXIT_FAILED, f'{path} is not under a folder named on the command line')

    def mkdirs(self, d: str) -> None:
        todo = []
        while d and not os.path.isdir(d):
            todo.append(d)
            parent = os.path.dirname(d)
            if parent == d:
                break
            d = parent
        for x in reversed(todo):
            self.check(x)
            os.mkdir(x)
            self.dirs.append(x)

    def remember(self, path: str) -> None:
        if any(p == path for p, _ in self.journal):
            return
        self.journal.append((path, open(path, 'rb').read() if os.path.isfile(path) else None))

    def place(self, path: str, data: bytes, want_sha: str) -> None:
        """Through <path>.p64tmp and a replace; the copy and the placed file hashed (install.iss P64PlaceFile)."""
        self.check(path)
        self.mkdirs(os.path.dirname(path))
        self.remember(path)
        tmp = path + TMP_SUFFIX
        with open(tmp, 'wb') as f:
            f.write(data)
        if sha256_file(tmp) != want_sha:
            os.remove(tmp)
            raise Refused(EXIT_FAILED, f'the copy {tmp} is not {want_sha}')
        os.replace(tmp, path)
        got = sha256_file(path)
        if got != want_sha:
            raise Refused(EXIT_FAILED, f'{path} has SHA-256 {got} after placing, expected {want_sha}')
        say(f'placed {path} ({want_sha})')

    def write(self, path: str, data: bytes) -> None:
        self.place(path, data, sha256_bytes(data))

    def rollback(self) -> list:
        problems = []
        for path, before in reversed(self.journal):
            try:
                tmp = path + TMP_SUFFIX
                if os.path.isfile(tmp):
                    os.remove(tmp)
                if before is None:
                    if os.path.isfile(path):
                        os.remove(path)
                else:
                    with open(path, 'wb') as f:
                        f.write(before)
            except OSError as e:
                problems.append(f'{path}: {e}')
        for d in reversed(self.dirs):
            try:
                os.rmdir(d)
            except OSError:
                pass
        return problems


# ---------------------------------------------------------------------------------------------------------------
# Vox Populi's files (install.iss P64PlaceVpFixes, P64AppendVpFixLines)

def place_fixes(w: Writer, m: dict, data: dict, cp: str, form: str, game: str, mg: str, vp_sha: str) -> list:
    """The comment lines for vpproxy.ini (without '# '). Places what the rules allow."""
    rows = m['rows']
    lines = []

    def line(s):
        lines.append(s)
        say(f'vpfix: {s}')
    if not rows:
        return lines
    if vp_sha not in m['fix_dlls']:   # patch64.iss VpFixApplies false: P64VpFixOffNote
        line('Vox Populi\'s own Lua fixes: not put in: this Vox Populi (DLL SHA-256 ' + vp_sha + ') is not one the '
             'fixes are for, no file of Vox Populi was changed')
        return lines
    mods_root = os.path.dirname(cp)
    total = placed = already = absent = left = added = 0
    all_prs, left_names, has_own = [], [], False
    for r in rows:
        total += 1
        rel, orig, fixed, ui = r['rel'], r['before'], r['after'], r['ui']
        for p in r['prs']:
            if p == 'own':
                has_own = True
            elif p not in all_prs:
                all_prs.append(p)
        src = data[r['zip']]
        if starts_text(rel, 'VPUI\\'):
            if not same_text(rel, ADDED_ROW) or orig != '-':
                left += 1
                left_names.append(rel)
                line('vpfix left (a file of the game folder that the installer does not change): ' + rel)
                continue
            p = join(os.path.join(game, 'Assets', 'DLC'), rel)
            if not os.path.isdir(os.path.dirname(p)):
                absent += 1
                say(f'vpfix: not installed (no folder {os.path.dirname(p)}): {p}')
                continue
            if not os.path.isfile(p):
                w.place(p, src, fixed)
                placed += 1
                added += 1
            elif sha256_file(p) == fixed:
                already += 1
            else:
                left += 1
                left_names.append(rel)
                line('vpfix left (a file the installer did not put there: another mod\'s or a newer Vox Populi\'s): '
                     + rel + ' SHA-256 ' + sha256_file(p))
            continue
        if starts_text(rel, 'UI_bc1\\'):
            if not any(same_text(rel, g) for g in GAME_ROWS):
                left += 1
                left_names.append(rel)
                line('vpfix left (a file of the game folder that the installer does not change): ' + rel)
                continue
            p = join(os.path.join(game, 'Assets', 'DLC'), rel)
            has_u = False
        elif starts_text(rel, 'VPUI Text\\'):
            if not same_text(rel, TEXT_ROW):
                left += 1
                left_names.append(rel)
                line('vpfix left (a file of the My Games folder that the installer does not change): ' + rel)
                continue
            p = join(os.path.join(mg, 'Text'), rel[len('VPUI Text\\'):])
            has_u = False
        else:
            p = join(mods_root, rel)
            has_u = form == 'modpack' and ui not in ('-', '')
        u = join(os.path.join(os.path.dirname(mods_root), 'UI'), ui) if has_u else ''
        if not os.path.isfile(p):
            absent += 1
            say(f'vpfix: not installed (an optional part of Vox Populi, or another form): {p}')
            continue
        sp = sha256_file(p)
        su = sha256_file(u) if has_u else ''
        if sp == orig and (not has_u or su == orig):
            w.place(p, src, fixed)
            if has_u:
                w.place(u, src, fixed)
            placed += 1
        elif sp == fixed and (not has_u or su == fixed):
            already += 1
            say(f'vpfix: already the fixed file: {p}')
        else:
            left += 1
            left_names.append(rel)
            if sp != orig and sp != fixed:
                line('vpfix left (not Vox Populi\'s own file: changed by another mod or by hand): ' + rel +
                     ' SHA-256 ' + sp)
            elif su == '':
                line(f'vpfix left (the modpack\'s copy UI\\{ui} is missing; both or neither): ' + rel)
            else:
                line(f'vpfix left (the modpack\'s copy UI\\{ui} is another file, SHA-256 {su}; both or neither): '
                     + rel)
    if has_own:
        summary = f'{placed} of {total} files replaced by the changed versions'
    else:
        summary = f'{placed} of {total} files replaced by Vox Populi\'s fixed versions'
    if added > 0:
        summary += f' ({added} of them added: Vox Populi has no such file)'
    if already > 0:
        summary += f', {already} already fixed'
    if absent > 0:
        summary += f', {absent} not installed (not used by this Vox Populi)'
    if left > 0:
        summary += f', {left} left as they are (changed by another mod or by hand: {"; ".join(left_names)})'
    prs = ','.join(all_prs)
    if not has_own:
        line(f'Vox Populi\'s own Lua fixes (pull requests {prs}): {summary}')
    elif prs == '':
        line(f'the patch\'s own Lua changes to Vox Populi: {summary}')
    else:
        line(f'Vox Populi\'s own Lua fixes (pull requests {prs}) and the patch\'s own Lua changes: {summary}')
    return lines


# ---------------------------------------------------------------------------------------------------------------

def install(a) -> int:
    owner = owner_roots()
    mg = os.path.abspath(a.mygames)
    game = os.path.abspath(a.game_dir)
    if a.form == 'mods':
        cp_mods = os.path.join(mg, 'MODS', CP_FOLDER)
        if a.cpdir and os.path.normcase(os.path.abspath(a.cpdir)) != os.path.normcase(cp_mods):
            raise Refused(EXIT_USAGE, f'--cpdir {a.cpdir}: in the mods form the folder is {cp_mods}')
        cp = cp_mods
    else:
        if not a.cpdir:
            raise Refused(EXIT_USAGE, '--cpdir is required in the modpack form (the modpack\'s '
                          'Mods\\(1) Community Patch); there is no default')
        cp = os.path.abspath(a.cpdir)
        if starts_text(cp, os.path.join(mg, 'MODS') + '\\'):
            raise Refused(EXIT_USAGE, f'--cpdir {cp} lies under {mg}\\MODS: that is the mods form')
    # 1. the owner's folders: nothing named may resolve there (inputs included)
    for what, p in (('--manifest', a.manifest), ('--zip', a.zip), ('--mygames', mg), ('--game-dir', game),
                    ('--cpdir', cp)):
        hit = owner_hit(p, owner)
        if hit:
            raise Refused(EXIT_OWNER, f'{what}: {hit}')
    # 2. the json and the zip; nothing changes yet
    try:
        raw = open(a.manifest, 'rb').read()
    except OSError as e:
        raise Refused(EXIT_USAGE, f'cannot read --manifest {a.manifest}: {e}')
    m = load_manifest(raw, a.variant)
    data = read_zip(a.zip, m)
    pay = payload_bytes(m, data)
    pkg, config, label = m['pkg'], m['config'], m['label']
    say(f'package {label}, variant {a.variant}, configuration {config}: {len(pay)} payload files, '
        f'{len(m["rows"])} file changes, every SHA-256 checked')
    # the payload's own rules (install.iss P64InstallCore)
    if config in HELPER_CONFIGS and not all(payload_get(pay, c) is not None for c in COMPOSITE):
        raise Refused(EXIT_PACKAGE, f'the {config} configuration needs {", ".join(COMPOSITE)} in the payload')
    set_bytes = payload_get(pay, OPTION_SET)
    if config == 'i3':
        if set_bytes is None:
            raise Refused(EXIT_PACKAGE, f'the i3 configuration needs its option set {OPTION_SET} in the payload')
        rows = [list(r) for r in read_option_set(set_bytes)]   # PROPOSAL P5 (#46664)
    elif set_bytes is not None:
        raise Refused(EXIT_PACKAGE, f'the payload holds an option set ({OPTION_SET}) but its configuration is {config}')
    else:
        rows = []
    man_x86 = payload_manifest_x86(payload_get(pay, MANIFEST_IN_PAYLOAD))
    if sorted(man_x86) != sorted(h.lower() for h in pkg['x86_dlls']):
        raise Refused(EXIT_PACKAGE, f'the json\'s x86_dlls of {a.variant} are not the payload\'s '
                      f'{MANIFEST_IN_PAYLOAD} x86_dlls')
    choices = choices_from_sets(a.set or [], m['options'])
    # 3. the target
    for d, what in ((mg, 'the My Games folder'), (cp, 'the folder'), (game, 'the game folder')):
        if not os.path.isdir(d):
            raise Refused(EXIT_TARGET, f'{what} {d} does not exist')
    vp_dll = os.path.join(cp, pkg['replaces'])
    kept = os.path.join(cp, pkg['x86_dll_kept_as'])
    if not os.path.isfile(vp_dll):
        raise Refused(EXIT_TARGET, f'no {pkg["replaces"]} in {cp}')
    if os.path.isfile(kept) and os.path.isfile(os.path.join(cp, INI_NAME)):
        raise Refused(EXIT_TARGET, f'the patch is already installed in {cp} ({pkg["x86_dll_kept_as"]} and {INI_NAME}); '
                      'the reader installs into fresh copies only (the installer removes it first)')
    for rec in ('record.txt', 'record.partial'):
        if os.path.isfile(os.path.join(mg, 'VP64', 'install', rec)):
            raise Refused(EXIT_TARGET, f'an install record is already in {os.path.join(mg, "VP64", "install")}')
    opt_path = os.path.join(mg, OPTIONS_FILE)
    rows = merge_choices(rows, choices, opt_path)
    opt_new = options_text(opt_path, label, rows) if rows else None
    if config in HELPER_CONFIGS:
        why = config_ini_problem(mg)
        if why:
            raise Refused(EXIT_TARGET, why)
    vp_sha = sha256_file(vp_dll)
    if vp_sha not in [h.lower() for h in pkg['x86_dlls']]:
        raise Refused(EXIT_TARGET, f'the Vox Populi DLL {vp_dll} (SHA-256 {vp_sha}) is not one the package '
                      f'{a.variant} was made for')
    say(f'install {label} ({a.variant}, {config}, {a.form} form) into {cp}; VP DLL {vp_sha}')

    # 4. the install; any failure undoes every write
    # the modpack's own folder too: its Mods\ (Vox Populi's files) and UI\ (the copies) lie beside the cpdir
    w = Writer([mg, cp, game] + ([os.path.dirname(os.path.dirname(cp))] if a.form == 'modpack' else []), owner)
    try:
        w.mkdirs(os.path.join(mg, 'VP64'))
        # VP's DLL kept, checked against x86_dlls; then the package's DLL in its place
        w.place(kept, open(vp_dll, 'rb').read(), vp_sha)
        if sha256_file(kept) not in pkg['x86_dlls']:
            raise Refused(EXIT_FAILED, f'the kept copy {kept} is not in x86_dlls')
        proxy = next(f for f in pkg['files'] if same_text(f['path'], pkg['replaces']))
        w.place(vp_dll, pay[proxy['path']], proxy['sha256'])
        fix_lines = place_fixes(w, m, data, cp, a.form, game, mg, vp_sha)
        for f in pkg['files']:
            if f is proxy:
                continue
            dest = join(cp, f['path'])
            w.place(dest, pay[f['path']], f['sha256'])
            if same_text(f['path'], INI_NAME) and fix_lines:   # PROPOSAL P3 (#46664): install.iss's comment lines
                b = pay[f['path']] + ''.join('# ' + s + '\r\n' for s in fix_lines).encode('cp1252', errors='replace')
                w.write(dest, b)
        w.write(join(cp, LAID_MANIFEST), raw)
        helper = join(cp, HELPER_NAME)
        helper_sha = next(f['sha256'] for f in pkg['files'] if same_text(f['path'], HELPER_NAME))
        if config in HELPER_CONFIGS:
            for name in ('config.ini', OPTIONS_FILE) + SIDE_FILES:
                w.check(os.path.join(mg, name))
                w.remember(os.path.join(mg, name))
        if opt_new is not None:
            w.write(opt_path, opt_new)
            for s, k, v in rows:
                say(f'options: [{s}] {k} = {v} in {opt_path}')
        if config in HELPER_CONFIGS:
            if sha256_file(helper) != helper_sha:
                raise Refused(EXIT_FAILED, f'{helper} is not the package\'s helper')
            args = ['on', '--config', os.path.join(mg, 'config.ini'), '--options', join(cp, INI_NAME),
                    '--vp64-options', opt_path]
            say(f'run {helper} ' + ' '.join(f'"{x}"' if ' ' in x else x for x in args))
            started, code, said = run_helper(helper, args, cp)
            if not started:
                raise Refused(EXIT_FAILED, f'`vp64helper on` could not be started: {said}')
            if code != 0:
                raise Refused(EXIT_FAILED, f'`vp64helper on` refused with exit code {code}: '
                              f'{said or "(the helper printed no reason)"}')
            say(f'helper on: exit 0; it said: {said}')
    except Refused as e:
        return undo(w, e.code, e.text)
    except OSError as e:
        return undo(w, EXIT_FAILED, str(e))
    # 5. PROPOSAL P2 (#46664): Terrain64Chunks capped, every configuration; never a failure (install.iss)
    gfx = os.path.join(mg, GFX_NAME)
    try:
        w.check(gfx)
        w.check(os.path.join(mg, 'vp64-graphics-side.ini'))
        started, code, said = run_helper(join(cp, HELPER_NAME), ['terrain-cap', 'on', '--graphics', gfx], cp)
        if not started:
            say(f'NOTE: Terrain64Chunks in {gfx} was not capped (the helper could not be started)')
        elif code != 0:
            say(f'NOTE: Terrain64Chunks in {gfx} was not capped (`vp64helper terrain-cap on` exit code {code})')
    except Refused as e:
        say(f'NOTE: terrain-cap not run: {e.text}')
    say(f'RESULT: installed {label} ({a.variant}, {config}, {a.form} form) into {cp}')
    return EXIT_OK


def undo(w: Writer, code: int, text: str) -> int:
    say(f'install FAILED: {text}; undoing {len(w.journal)} writes')
    problems = w.rollback()
    if problems:
        say('LOUD: the rollback could not put everything back: ' + '; '.join(problems))
    else:
        say('rollback complete')
    say(f'RESULT: FAILED (exit {code}): {text}')
    return code


class Parser(argparse.ArgumentParser):
    def error(self, message):
        self.print_usage(sys.stdout)
        print(f'RESULT: USAGE (exit {EXIT_USAGE}): {message}', flush=True)
        raise SystemExit(EXIT_USAGE)


def main(argv=None) -> int:
    ap = Parser(prog='package_reader.py', description=__doc__.split('\n\n')[0])
    sub = ap.add_subparsers(dest='cmd', required=True)
    p = sub.add_parser('install', help='install a package into a test copy')
    p.error = ap.error
    p.add_argument('--manifest', required=True)
    p.add_argument('--zip', required=True)
    p.add_argument('--variant', required=True, choices=('std', 'm43'))
    p.add_argument('--form', required=True, choices=('mods', 'modpack'))
    p.add_argument('--mygames', required=True)
    p.add_argument('--game-dir', required=True)
    p.add_argument('--cpdir')
    p.add_argument('--set', action='append', metavar='Section.Key=V')
    try:
        a = ap.parse_args(argv)
    except SystemExit as e:
        return e.code if isinstance(e.code, int) else EXIT_USAGE
    try:
        return install(a)
    except Refused as e:
        say(f'RESULT: REFUSED (exit {e.code}): {e.text}')
        return e.code


if __name__ == '__main__':
    sys.exit(main())
