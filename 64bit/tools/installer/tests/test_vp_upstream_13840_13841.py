"""Ticket 5535: upstream #13840 and #13841 (JohnsterID, trusted D358; merged 2026-12-12 as d092acf08 and cbf5f4f75) in
the VP 5.5.1 installer's table of Vox Populi's own fixes (tools/installer/vp_lua_fixes.py, vp_lua_fixes.tsv), checked on
the files the installer ships. Own code (GPL-3.0-or-later), ticket 5535, 2026-12-12.

    python -I -X utf8 tools/installer/tests/test_vp_upstream_13840_13841.py -v

- #13840: the Military Overview ((2) Vox Populi/Core Files/Overrides/MilitaryOverview.lua) and the Squads list ((4a)
  Squads for VP/UI/Squads.lua) look up the icon of a religious unit's religion; a Great Prophet whose owner has no
  religion yet has none, so the lookup stopped with a Lua error and the units after it were left out of the list. The
  fixed files skip the icon when there is no religion.
- #13841: the plain load screen ((2) Vox Populi/LUA/LoadScreen.xml, the form without EUI) gets the colours of the EUI
  load screen's progress label, so upstream's "Preparing map: N%" text is readable over the empty bar.

The shipped files are made by build_installer.stage_vpfix, the function the installer build runs, from the committed
table and the clone. No Lua runtime is needed (the behaviour under Lua 5.1 is test_vp_upstream_13840_lupa.py), so this
runs under `python -I` with the installer suite. The release's files are read from the Community-Patch-DLL clone
(C5_VP_CLONE, default ~/Documents/GitHub/Community-Patch-DLL), read only; the clone must hold upstream's merge commits
(research/06-tooling-and-workflows/installer-notes.md section 31); a missing clone or commit is a failure, not a skip.
"""
from __future__ import annotations

import hashlib
import os
import re
import subprocess
import sys
import tempfile
import unittest
import xml.etree.ElementTree as ET
from pathlib import Path

HERE = Path(__file__).resolve().parent
INST = HERE.parent
sys.path.insert(0, str(INST))
import vp_lua_fixes  # noqa: E402
import build_installer  # noqa: E402

CLONE = Path(os.environ.get('C5_VP_CLONE') or (Path.home() / 'Documents' / 'GitHub' / 'Community-Patch-DLL'))
REL = 'Release-5.5.1'
M40 = 'd092acf0873e2b037165e86e6ef8b325c4f29045'   # #13840, squash merge on upstream master; its parent is M41
M41 = 'cbf5f4f7556d4eafc95bc44666e14bca0d7e5bd8'   # #13841, squash merge on upstream master
MILOV = ('(2) Vox Populi', 'Core Files/Overrides/MilitaryOverview.lua')
SQUADS = ('(4a) Squads for VP', 'UI/Squads.lua')
LOADXML = ('(2) Vox Populi', 'LUA/LoadScreen.xml')
EUI_LOADXML = '(3a) VP - EUI Compatibility Files/LUA/LoadScreen.xml'
WANT = {LOADXML: ([M41], [13841]), MILOV: ([M40], [13840]), SQUADS: ([M40], [13840])}

# #13840's change, the same in both Lua files (the Inquisitor branch of the religious units)
OLD = ("\t\t\telse -- Inquisitor\n"
       "\t\t\t\tinstance.UnitName:SetText( unitname..\" \"..GameInfo.Religions[unit:GetReligion()].IconString);\n")
NEW = ("\t\t\telse -- Inquisitor, or a Great Prophet whose owner has not founded a religion yet (no religion, no icon)\n"
       "\t\t\t\tlocal kReligion = GameInfo.Religions[unit:GetReligion()];\n"
       "\t\t\t\tif kReligion then\n"
       "\t\t\t\t\tinstance.UnitName:SetText( unitname..\" \"..kReligion.IconString);\n"
       "\t\t\t\tend\n")


def git_show(rev, path, ok=False):
    r = subprocess.run(['git', '-C', str(CLONE), 'show', f'{rev}:{path}'], capture_output=True)
    if r.returncode != 0:
        if ok:
            return None
        raise AssertionError(f'the clone {CLONE} has no {rev}:{path} (C5_VP_CLONE; installer-notes.md 31 names the '
                             f'fetch): {r.stderr[:200]!r}')
    return r.stdout


def sha(b: bytes) -> str:
    return hashlib.sha256(b).hexdigest()


def table():
    return vp_lua_fixes.read(INST / 'vp_lua_fixes.tsv')


def rows_of(t, release):
    return {(f['mod'], f['path']): f for f in t['file'] if f['release'] == release and not f['own']}


def label_colours(xml_bytes: bytes):
    """The LoadingLabel's Color0, Color1 and Color2 as tuples of numbers (EUI's file writes 255.255.200.255, Vox
    Populi's 255,255,200,255)."""
    root = ET.fromstring(xml_bytes)
    found = [e for e in root.iter('Label') if e.get('ID') == 'LoadingLabel']
    if len(found) != 1:
        raise AssertionError(f'{len(found)} LoadingLabel labels, not one')
    # whole numbers in both files, so '.' and ',' are both separators
    return tuple(tuple(int(x) for x in re.split('[.,]', found[0].get(k))) for k in ('Color0', 'Color1', 'Color2'))


class TestTheTable(unittest.TestCase):
    """The committed table (vp_lua_fixes.tsv) and the generator's entries."""

    def test_release_5_5_1_has_the_three_rows(self):
        rows = rows_of(table(), REL)
        for key, (commits, prs) in WANT.items():
            self.assertIn(key, rows, f'no {REL} row for {key}')
            f = rows[key]
            self.assertEqual((f['commits'], f['applied'], f['prs'], f['ui']), (commits, [False], prs, None), key)

    def test_no_other_release_takes_them(self):
        """VP 5.5.1 only (D407); 5.4.8 only for a crash fix (D410): a Lua error and a colour are not."""
        t = table()
        for f in t['file']:
            if f['release'] != REL:
                self.assertFalse({13840, 13841} & set(f['prs']), f)
        for f in t['left']:
            self.assertNotIn('13840', f['why'])
            self.assertNotIn('13841', f['why'])
        self.assertEqual(vp_lua_fixes.RELEASES_OF[13840], (REL,))
        self.assertEqual(vp_lua_fixes.RELEASES_OF[13841], (REL,))

    def test_the_author_is_credited_and_the_fixes_named(self):
        self.assertEqual(vp_lua_fixes.PR_AUTHORS[13840], 'JohnsterID')
        self.assertEqual(vp_lua_fixes.PR_AUTHORS[13841], 'JohnsterID')
        self.assertIn('Military Overview', vp_lua_fixes.PR_WORDS[13840])
        self.assertIn('load screen', vp_lua_fixes.PR_WORDS[13841])
        self.assertEqual([c for c, p, _ in vp_lua_fixes.FIXES if p in (13840, 13841)], [M41, M40])
        self.assertNotIn(13840, vp_lua_fixes.OPEN_PRS)   # merged: taken at the merge commits, no pinned head
        self.assertNotIn(13841, vp_lua_fixes.OPEN_PRS)

    def test_each_row_is_an_exact_chain_on_the_release_file(self):
        """0638's rule: the release's file is upstream's file at the merge commit's parent, so the fixed file is
        upstream's file at the merge commit and nothing else; the hashes are of the installed (CRLF) form."""
        rows = rows_of(table(), REL)
        for key, (commits, _prs) in WANT.items():
            path = '/'.join(key)
            rel_b = git_show(REL, path)
            self.assertEqual(git_show(commits[0] + '^', path), rel_b, key)
            fixed = git_show(commits[0], path)
            self.assertNotIn(b'\r', rel_b + fixed)
            f = rows[key]
            self.assertEqual(f['sha_installed'], sha(rel_b.replace(b'\n', b'\r\n')), key)
            self.assertEqual(f['sha_fixed'], sha(fixed.replace(b'\n', b'\r\n')), key)
            self.assertEqual(f['size'], len(fixed.replace(b'\n', b'\r\n')), key)

    def test_only_the_named_ui_layout_xml_is_taken(self):
        """The generator takes .xml only by name (a UI context's layout file); database XML stays out (MC #36156)."""
        self.assertEqual(vp_lua_fixes.UPSTREAM_UI_XML, ('/'.join(LOADXML),))
        t = table()
        xml = sorted((f['release'], f['mod'], f['path']) for f in t['file'] if f['path'].endswith('.xml') and not f['own'])
        self.assertEqual(xml, [(REL,) + LOADXML])

    def test_the_eui_load_screen_is_not_touched(self):
        """#13841 matters only without EUI: (3a)'s LoadScreen.xml already has the readable colours and gets no row."""
        rows = rows_of(table(), REL)
        self.assertNotIn(tuple(EUI_LOADXML.split('/', 1)), rows)


class TestTheShippedFiles(unittest.TestCase):
    """The files as the installer build stages them (build_installer.stage_vpfix, payload/vpfix/)."""

    @classmethod
    def setUpClass(cls):
        t = table()
        files = [f for f in t['file'] if f['release'] == REL and (f['mod'], f['path']) in WANT]
        if len(files) != len(WANT):
            raise AssertionError(f'{REL} rows for {sorted(WANT)}: {len(files)} found')
        dlls = sorted(d['sha256'] for d in t['dll'] if d['release'] == REL)
        cls.tmp = tempfile.TemporaryDirectory(prefix='t5535-')
        dst = Path(cls.tmp.name) / 'vpfix'
        build_installer.stage_vpfix(dst, CLONE, REL, dlls, files)
        cls.staged = {k: dst.joinpath(k[0], *k[1].split('/')).read_bytes() for k in WANT}
        cls.vpfix_tsv = (dst / 'vpfix.tsv').read_text(encoding='ascii')

    @classmethod
    def tearDownClass(cls):
        cls.tmp.cleanup()

    def lf(self, key):
        b = self.staged[key]
        self.assertNotIn(b'\n', b.replace(b'\r\n', b''), f'{key}: a bare LF in the CRLF form')
        return b.replace(b'\r\n', b'\n')

    def test_the_shipped_bytes_are_upstreams_merged_files(self):
        for key, (commits, _prs) in WANT.items():
            self.assertEqual(self.lf(key), git_show(commits[0], '/'.join(key)), key)

    def test_the_lua_files_change_only_the_religion_icon_lookup(self):
        """The release's file with the Inquisitor branch's lookup guarded, and nothing else: a unit with no religion
        (GameInfo.Religions[-1] is nil) no longer stops the list."""
        for key in (MILOV, SQUADS):
            rel = git_show(REL, '/'.join(key)).decode('utf-8')
            self.assertEqual(rel.count(OLD), 1, key)
            self.assertEqual(self.lf(key).decode('utf-8'), rel.replace(OLD, NEW), key)
            # the release's unguarded lookup is what stopped the list (failing-first: it is in the release's file)
            self.assertIn('GameInfo.Religions[unit:GetReligion()].IconString);', rel)

    def test_the_load_screen_label_has_the_eui_label_colours(self):
        rel = git_show(REL, '/'.join(LOADXML))
        eui = git_show(REL, EUI_LOADXML)
        shipped = self.lf(LOADXML)
        self.assertEqual(label_colours(shipped), label_colours(eui))
        self.assertNotEqual(label_colours(rel), label_colours(eui))   # the release's dark teal
        self.assertEqual(label_colours(shipped)[0], (255, 255, 200, 255))
        diff = [(a, b) for a, b in zip(rel.split(b'\n'), shipped.split(b'\n')) if a != b]
        self.assertEqual(len(rel.split(b'\n')), len(shipped.split(b'\n')))
        self.assertEqual(len(diff), 1)
        self.assertIn(b'ID="LoadingLabel"', diff[0][1])

    def test_vpfix_tsv_names_the_rows_for_the_installer(self):
        lines = [ln.split('\t') for ln in self.vpfix_tsv.splitlines() if ln.startswith('file\t')]
        got = {ln[1]: ln[5] for ln in lines}
        self.assertEqual(got, {r'(2) Vox Populi\LUA\LoadScreen.xml': '13841',
                               r'(2) Vox Populi\Core Files\Overrides\MilitaryOverview.lua': '13840',
                               r'(4a) Squads for VP\UI\Squads.lua': '13840'})


if __name__ == '__main__':
    unittest.main()
