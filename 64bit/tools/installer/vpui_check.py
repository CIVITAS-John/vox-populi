"""The installer's check of Vox Populi's interface files (ticket 5096; research/06-tooling-and-workflows/
fork26-worker-planner-crash.md 3, installer-notes.md 19).

    python -I tools/installer/vpui_check.py --fork <Community-Patch-DLL clone> [--check] [--table FILE]
    C5_VP_CLONE=<clone> python -I tools/installer/vpui_check.py [--check] [--table FILE]
    python -I tools/installer/vpui_check.py --file <Highlights.xml>

Vox Populi 5.5's Worker Planner highlights plots with styles that only Vox Populi 5.5's own
`Assets\\DLC\\VPUI\\Core\\Highlights.xml` defines. With an older Vox Populi's copy of that file (left in place when only the
mod folders or a modpack were updated) the EXE's style lookup inserts a record of stack garbage for every missing style,
and the game crashes, with or without the patch. The installer therefore reads that file (read only) and warns when it
has fewer highlight styles than the Vox Populi release it installs over, or lacks the style the table names, or is
missing; the player may go on or cancel. Nothing of Vox Populi is copied: the table (`vpui_styles.tsv`) holds counts
and one style name per release.

The count rule, the same here and in patch64.iss (VpuiStyleCount): XML comments (`<!-- ... -->`) removed, then every
`<style` (any case) followed by a space, tab, CR or LF. The marker is `name="<marker>"`, case as written.

--fork reads `Release-<version>:VPUI/Core/Highlights.xml` of every table row from the clone (read only; a
damaged object ends the run: vp_releases.blob_bytes, ticket 5775) and
prints its count, marker and SHA-256; with --check it exits 1 when a count or a marker disagrees with the table.
--file prints one file's count. Exit 0 ok, 1 differs, 2 usage or refused.

Ticket 5691 (the follow-up of 5625, the class of the 2026-12-04 helper-default-paths incident): the clone has NO
default (it was a clone in the user's own GitHub folder): --fork CLONE, else the setting C5_VP_CLONE (the same setting
build_installer.py --vp-clone and the installer tests read); without either, or when the named clone is no folder, the
check refuses with one `vpui_check: REFUSED:` line, exit 2, before any clone is read.
"""
from __future__ import annotations

import argparse
import hashlib
import os
import re
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import vp_releases  # noqa: E402

TABLE = HERE / 'vpui_styles.tsv'
VP_CLONE_SETTING = 'C5_VP_CLONE'   # ticket 5691: --fork, else this setting; no default (build_installer.py's form)
REL_PATH = 'Assets\\DLC\\VPUI\\Core\\Highlights.xml'     # under the game folder
CLONE_PATH = 'VPUI/Core/Highlights.xml'                 # in a Release-* tag of the Community-Patch-DLL repository
_COMMENT = re.compile(r'<!--.*?-->', re.S)
_STYLE = re.compile(r'<style[ \t\r\n]')


def count_styles(data: bytes) -> int:
    text = _COMMENT.sub('', data.decode('latin-1')).lower()
    return len(_STYLE.findall(text))


def has_marker(data: bytes, marker: str) -> bool:
    return not marker or ('name="%s"' % marker) in _COMMENT.sub('', data.decode('latin-1'))


def read_table(path=TABLE) -> dict:
    """{version: {'styles': int, 'marker': str, 'where': str}}"""
    rows = {}
    for ln in Path(path).read_text(encoding='utf-8').splitlines():
        if not ln.strip() or ln.startswith('#'):
            continue
        f = ln.split('\t') + ['', '', '']
        ver, styles, marker, where = f[0].strip(), f[1].strip(), f[2].strip(), f[3].strip()
        if not re.fullmatch(r'[0-9][0-9.]*', ver) or not styles.isdigit() or int(styles) < 1:
            raise ValueError('%s: a bad row %r' % (path, ln))
        if not re.fullmatch(r'[A-Za-z0-9_]*', marker) or any(c in where for c in '"\'\r\n'):
            raise ValueError('%s: a bad marker or place in %r' % (path, ln))
        if ver in rows:
            raise ValueError('%s: version %s twice' % (path, ver))
        rows[ver] = {'styles': int(styles), 'marker': marker, 'where': where}
    return rows


def clone_file(clone, version):
    return vp_releases.blob_bytes(clone, 'Release-%s' % version, CLONE_PATH)   # ticket 5775: checked; None: no such file


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.split('\n\n')[0])
    g = ap.add_mutually_exclusive_group()
    g.add_argument('--fork', help='a Community-Patch-DLL clone with the Release-* tags (read only); ticket 5691: no '
                                  f'default: --fork, else the setting {VP_CLONE_SETTING}; refused (exit 2) without one')
    g.add_argument('--file', help='one Highlights.xml (instead of --fork)')
    ap.add_argument('--table', default=str(TABLE))
    ap.add_argument('--check', action='store_true', help='with --fork: exit 1 when the clone disagrees with the table')
    a = ap.parse_args(argv)
    if a.file:
        data = Path(a.file).read_bytes()
        print('vpui_check: %s: %d highlight styles, SHA-256 %s' % (a.file, count_styles(data),
                                                                    hashlib.sha256(data).hexdigest()))
        return 0
    fork = a.fork or os.environ.get(VP_CLONE_SETTING) or None
    if not fork:   # ticket 5691: never a fallback to the user's folders
        print(f'vpui_check: REFUSED: --fork is needed: name the Community-Patch-DLL clone with --fork CLONE (or the '
              f'setting {VP_CLONE_SETTING}); there is no default (ticket 5691)', flush=True)
        return 2
    if not Path(fork).is_dir():
        print(f'vpui_check: REFUSED: the clone {fork} (from {"--fork" if a.fork else VP_CLONE_SETTING}) is no folder',
              flush=True)
        return 2
    rows = read_table(a.table)
    bad = 0
    for ver, row in rows.items():
        data = clone_file(fork, ver)
        if data is None:
            print('vpui_check: Release-%s: no %s in %s' % (ver, CLONE_PATH, fork))
            bad += 1
            continue
        n, m = count_styles(data), has_marker(data, row['marker'])
        ok = n == row['styles'] and m
        bad += not ok
        print('vpui_check: Release-%s: %d highlight styles (table %d), marker %r %s, SHA-256 %s: %s'
              % (ver, n, row['styles'], row['marker'], 'present' if m else 'MISSING', hashlib.sha256(data).hexdigest(),
                 'ok' if ok else 'DIFFERS'))
    return 1 if (bad and a.check) else 0


if __name__ == '__main__':
    sys.exit(main())
