"""Ticket 5575: upstream #13759 (vaderkos, trusted D358; open, taken at its head f30d8c82e) in the VP 5.5.1 installer's
table of Vox Populi's own fixes (tools/installer/vp_lua_fixes.py, vp_lua_fixes.tsv), checked on the files the installer
ships. Own code (GPL-3.0-or-later), ticket 5575, 2026-12-14 (it replaces the #13863 test of 2026-12-13: Alpakinator closed
#13863 for #13759, and the MC moved the ticket to #13759 the same night).

    python -I -X utf8 tools/installer/tests/test_vp_upstream_13759_551.py -v

#13759 makes map generation ask the game less, with the same maps: in MapmakerUtilities.lua ((1) Community Patch/Core
Files/Overrides/Includes/) plot circles are walked from cached ring offsets without a coroutine and
Plot_GetFertilityInRange takes an optional per-scan cache table; in AssignStartingPlots.lua ((2) Vox Populi/Core
Files/Overrides/) the natural wonder and city state scans share such a table, cheap checks come first, and
PlaceSpecificNumberOfResources resumes its plot list scan. The 5.4.8 and 5.5 rows keep its first six commits (to
abba5fd55); Release-5.5.1 takes all eight (COMMIT_RELEASES).

On Release-5.5.1, AssignStartingPlots.lua is the pull request's base file, so its six commits are an exact chain (the
shipped file is upstream's blob at the head). MapmakerUtilities.lua at 5.5.1 is the base file plus #13748's squash merge
(IsTropical), so its four commits are merged onto 5.5.1's file (apply_chain's one-line case for the first, the 5131
rule for the rest): the shipped file differs from 5.5.1's by exactly the pull request's own change.

The shipped files are made by build_installer.stage_vpfix from the committed table and the clone. No Lua runtime is
needed (the behaviour under Lua 5.1 is test_vp_upstream_13759_551_lupa.py), so this runs under `python -I` with the
installer suite. The clone (C5_VP_CLONE, default ~/Documents/GitHub/Community-Patch-DLL), read only, must hold
refs/remotes/upstream/pr/13759 at f30d8c82e (installer-notes.md section 33); a missing clone or commit is a failure.
"""
from __future__ import annotations

import difflib
import hashlib
import os
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

HERE = Path(__file__).resolve().parent
INST = HERE.parent
sys.path.insert(0, str(INST))
import vp_lua_fixes  # noqa: E402
import build_installer  # noqa: E402
import notices  # noqa: E402

CLONE = Path(os.environ.get('C5_VP_CLONE') or (Path.home() / 'Documents' / 'GitHub' / 'Community-Patch-DLL'))
REL = 'Release-5.5.1'
PR = 13759
HEAD = 'f30d8c82e1ce555f812c56b09b47f609636e3e6b'   # #13759's head since 2026-12-11 (was abba5fd55)
BASE = '8cbddf877f5c9d289cf8d1559005a06d7c197732'   # its base on upstream master (#13706's merge), an ancestor of 5.5.1
OLD_HEAD = 'abba5fd55c56caf6789f9c7b461f0326c9d00432'
LATER = ['ad957c25c446b8ef15e17e1e684314d1bc6dbe04', HEAD]   # the two commits after OLD_HEAD: 5.5.1 only
MMU = ('(1) Community Patch', 'Core Files/Overrides/Includes/MapmakerUtilities.lua')
ASP = ('(2) Vox Populi', 'Core Files/Overrides/AssignStartingPlots.lua')
KEYS = (MMU, ASP)
CHAIN = {MMU: ['2711df8175747a9a4f2f89fd81989f4d4d47b3bf', '1f3fbb0bf72a4ac202c661afbd3b457df40b09d3', LATER[0], HEAD],
         ASP: ['2711df8175747a9a4f2f89fd81989f4d4d47b3bf', '8e49463904bd698805841be1f76a5f7cf78616f9',
               '3fff10935905ae1e04965ef56bd9e46cf7ce8135', '995293a099c5bc5e4f39aa3ebc94c604e223e828', OLD_HEAD, HEAD]}
# Release-5.5.1's files as installed (CRLF) and the shipped files, SHA-256 (also the live check's arms, 33)
SHA_REL = {MMU: '37093fb096152086436649eb1599d76fd20ef8bde9429a5b23916b1912669c53',
           ASP: '8f8589663770c05c1eaf8c45e15a8b4cab96200dd9e55cd60eebe4e93be57fed'}
SHA_FIX = {MMU: '3ec7d5461d660bdda30ff0a75652326db16b611c96d031833af68ba9d89dd841',
           ASP: '3adeec77f1a73068b9c5424a051656190cac59bbb3dcaacfa50e802a03d6cee2'}


def git_show(rev, path, ok=False):
    r = subprocess.run(['git', '-C', str(CLONE), 'show', f'{rev}:{path}'], capture_output=True)
    if r.returncode != 0:
        if ok:
            return None
        raise AssertionError(f'the clone {CLONE} has no {rev}:{path} (C5_VP_CLONE; installer-notes.md 33 names the '
                             f'fetch of refs/pull/{PR}/head): {r.stderr[:200]!r}')
    return r.stdout


def sha(b: bytes) -> str:
    return hashlib.sha256(b).hexdigest()


def crlf(b: bytes) -> bytes:
    return b.replace(b'\n', b'\r\n')


def table():
    return vp_lua_fixes.read(INST / 'vp_lua_fixes.tsv')


def rows_of(t, release):
    return {(f['mod'], f['path']): f for f in t['file'] if f['release'] == release and not f['own']}


def changes(a: bytes, b: bytes):
    """(removed lines, added lines) of a -> b, in order (difflib, no junk heuristic)."""
    al, bl = a.decode('utf-8').splitlines(), b.decode('utf-8').splitlines()
    rm, add = [], []
    for op, i1, i2, j1, j2 in difflib.SequenceMatcher(None, al, bl, autojunk=False).get_opcodes():
        if op in ('replace', 'delete'):
            rm += al[i1:i2]
        if op in ('replace', 'insert'):
            add += bl[j1:j2]
    return rm, add


class TestTheTable(unittest.TestCase):
    """The committed table (vp_lua_fixes.tsv) and the generator's entries."""

    def test_release_5_5_1_ships_both_files_at_the_head(self):
        rows = rows_of(table(), REL)
        self.assertIn(MMU, rows, f'no {REL} row for MapmakerUtilities.lua')
        self.assertIn(ASP, rows, f'no {REL} row for AssignStartingPlots.lua')
        self.assertEqual((rows[MMU]['commits'], rows[MMU]['applied'], rows[MMU]['prs']), (CHAIN[MMU], [True] * 4, [PR]))
        self.assertEqual((rows[ASP]['commits'], rows[ASP]['applied'], rows[ASP]['prs']), (CHAIN[ASP], [False] * 6, [PR]))
        for k in KEYS:
            self.assertEqual((rows[k]['sha_installed'], rows[k]['sha_fixed'], rows[k]['ui']), (SHA_REL[k], SHA_FIX[k], None))

    def test_no_left_row_and_not_dropped_on_5_5_1(self):
        t = table()
        left = {(f['mod'], f['path']) for f in t['left'] if f['release'] == REL}
        self.assertFalse(left & set(KEYS), left)
        self.assertNotIn(PR, vp_lua_fixes.DROPPED)

    def test_the_other_releases_keep_the_six_commits(self):
        """5.4.8 and 5.5 keep #13759 at abba5fd55 (D410: 5.4.8 takes crash fixes only; no 5.5 installer, D407)."""
        t = table()
        seen = 0
        for f in t['file']:
            if f['release'] != REL and PR in f['prs']:
                seen += 1
                self.assertFalse(set(LATER) & set(f['commits']), f)
                self.assertIn(OLD_HEAD if f['path'].endswith('AssignStartingPlots.lua') else
                              '1f3fbb0bf72a4ac202c661afbd3b457df40b09d3', f['commits'])
        self.assertEqual(seen, 4)   # two files x two releases
        self.assertEqual(vp_lua_fixes.COMMIT_RELEASES, {c: (REL,) for c in LATER})

    def test_the_author_is_credited_and_the_head_pinned(self):
        self.assertEqual(vp_lua_fixes.PR_AUTHORS[PR], 'vaderkos')
        self.assertEqual(vp_lua_fixes.PR_WORDS[PR], 'slow map generation')
        self.assertEqual(vp_lua_fixes.OPEN_PRS[PR], (f'refs/remotes/upstream/pr/{PR}', HEAD))
        self.assertEqual([c for c, p, _ in vp_lua_fixes.FIXES if p == PR][-2:], LATER)
        self.assertIn(PR, vp_lua_fixes.APPLY_ON_TOP)
        self.assertNotIn(13863, vp_lua_fixes.PR_AUTHORS)   # closed upstream for this one; not taken
        self.assertNotIn(13863, [p for _, p, _ in vp_lua_fixes.FIXES])

    def test_the_hashes_and_the_line_of_history(self):
        for k in KEYS:
            rel = git_show(REL, '/'.join(k))
            self.assertNotIn(b'\r', rel)
            self.assertEqual(sha(crlf(rel)), SHA_REL[k], k)
        self.assertTrue(vp_lua_fixes.is_ancestor(CLONE, BASE, REL))
        self.assertEqual(git_show(BASE, '/'.join(ASP)), git_show(REL, '/'.join(ASP)))
        self.assertNotEqual(git_show(BASE, '/'.join(MMU)), git_show(REL, '/'.join(MMU)))
        self.assertEqual(sha(crlf(git_show(HEAD, '/'.join(ASP)))), SHA_FIX[ASP])


class TestTheOneLineCase(unittest.TestCase):
    """vp_lua_fixes.apply_chain's one-line case (ticket 5575) on the real clone: only for a commit that may be applied,
    only as the first of its file's chain, only when its parent commit is an ancestor of the release (or the release of
    it)."""

    def test_without_may_apply_the_file_is_a_left_row(self):
        prev, applied, why = vp_lua_fixes.apply_chain(CLONE, REL, '/'.join(MMU), [(c, False) for c in CHAIN[MMU]])
        self.assertIsNone(prev)
        self.assertIn('carries changes made after', why)

    def test_with_may_apply_only_the_pull_requests_own_change(self):
        rel = git_show(REL, '/'.join(MMU))
        prev, applied, why = vp_lua_fixes.apply_chain(CLONE, REL, '/'.join(MMU), [(c, True) for c in CHAIN[MMU]])
        self.assertIsNone(why)
        self.assertEqual(applied, [True] * 4)
        self.assertEqual(changes(rel, prev), changes(git_show(BASE, '/'.join(MMU)), git_show(HEAD, '/'.join(MMU))))

    def test_not_for_a_commit_off_the_release_line(self):
        """The head commit alone: its parent (ad957c25c) is not an ancestor of 5.5.1, nor 5.5.1 of it: refused."""
        self.assertFalse(vp_lua_fixes.is_ancestor(CLONE, LATER[0], REL))
        self.assertFalse(vp_lua_fixes.is_ancestor(CLONE, REL, HEAD))
        with self.assertRaises(vp_lua_fixes.Refused):
            vp_lua_fixes.apply_chain(CLONE, REL, '/'.join(MMU), [(HEAD, True)])

    def test_not_after_an_earlier_commit_of_the_chain(self):
        """After the first commit, a commit whose parent is not a state of the chain is refused (a commit skipped)."""
        with self.assertRaises(vp_lua_fixes.Refused):
            vp_lua_fixes.apply_chain(CLONE, REL, '/'.join(MMU), [(CHAIN[MMU][0], True), (LATER[0], True)])


class TestTheShippedFiles(unittest.TestCase):
    """The files as the installer build stages them (build_installer.stage_vpfix, payload/vpfix/)."""

    @classmethod
    def setUpClass(cls):
        t = table()
        files = [f for f in t['file'] if f['release'] == REL and (f['mod'], f['path']) in KEYS]
        if len(files) != len(KEYS):
            raise AssertionError(f'{REL} rows for {KEYS}: {len(files)} found')
        cls.files = files
        dlls = sorted(d['sha256'] for d in t['dll'] if d['release'] == REL)
        cls.tmp = tempfile.TemporaryDirectory(prefix='t5575-')
        dst = Path(cls.tmp.name) / 'vpfix'
        build_installer.stage_vpfix(dst, CLONE, REL, dlls, files)
        cls.staged = {k: dst.joinpath(k[0], *k[1].split('/')).read_bytes() for k in KEYS}
        cls.vpfix_tsv = (dst / 'vpfix.tsv').read_text(encoding='ascii')

    @classmethod
    def tearDownClass(cls):
        cls.tmp.cleanup()

    def lf(self, key):
        b = self.staged[key]
        self.assertNotIn(b'\n', b.replace(b'\r\n', b''), f'{key}: a bare LF in the CRLF form')
        return b.replace(b'\r\n', b'\n')

    def test_the_staged_hashes(self):
        for k in KEYS:
            self.assertEqual(sha(self.staged[k]), SHA_FIX[k], k)

    def test_assignstartingplots_is_upstreams_file_at_the_head(self):
        self.assertEqual(self.lf(ASP), git_show(HEAD, '/'.join(ASP)))

    def test_mapmakerutilities_is_5_5_1s_file_plus_the_pull_requests_change(self):
        rel = git_show(REL, '/'.join(MMU))
        shipped = self.lf(MMU)
        self.assertEqual(changes(rel, shipped), changes(git_show(BASE, '/'.join(MMU)), git_show(HEAD, '/'.join(MMU))))
        # 5.5.1's own later change (#13748's IsTropical by the rainfall option's name) stays; the base's form does not
        # come back
        self.assertEqual(changes(git_show(BASE, '/'.join(MMU)), rel),
                         changes(git_show(HEAD, '/'.join(MMU)), shipped))
        # failing first: the release's file still walks circles with a coroutine and has no ring offsets
        self.assertIn(b'coroutine.wrap', rel)
        self.assertNotIn(b'coroutine.wrap', shipped)
        self.assertIn(b'local function GetRingOffsets(iParity, iRadius)', shipped)
        self.assertIn(b'function Plot_GetFertilityInRange(plot, range, yieldID, tPlotFertility)', shipped)

    def test_the_scans_share_a_fertility_table_and_end_it(self):
        text = self.lf(ASP).decode('utf-8')
        for name in ('tNaturalWonderPlotFertility', 'tCityStatePlotFertility'):
            self.assertEqual(text.count(f'self.{name} = {{}};'), 1, name)
            self.assertEqual(text.count(f'self.{name} = nil;'), 1, name)
            self.assertLess(text.index(f'self.{name} = {{}};'), text.index(f'self.{name} = nil;'), name)
        self.assertNotIn('PlotFertility', git_show(REL, '/'.join(ASP)).decode('utf-8'))

    def test_vpfix_tsv_names_the_rows_for_the_installer(self):
        lines = [ln.split('\t') for ln in self.vpfix_tsv.splitlines() if ln.startswith('file\t')]
        got = {ln[1]: ln[5] for ln in lines}
        self.assertEqual(got, {r'(1) Community Patch\Core Files\Overrides\Includes\MapmakerUtilities.lua': str(PR),
                               r'(2) Vox Populi\Core Files\Overrides\AssignStartingPlots.lua': str(PR)})

    def test_the_notice_credits_the_author_and_says_the_merge(self):
        text = notices.vp_fixes_text('5.5.1', {
            'release': REL, 'files': self.files, 'own': {}, 'words': vp_lua_fixes.fix_words([PR]),
            'crash_only': False, 'authors': {PR: 'vaderkos'}, 'open': [PR]})
        self.assertIn('(pull request #13759 by vaderkos)', text)
        self.assertIn(f"Vox Populi 5.5.1's file with the changes of upstream commits {CHAIN[MMU][0]}", text)
        self.assertIn(f'upstream commit {HEAD} (pull request #13759 by vaderkos)', text)
        self.assertIn('Pull request #13759 was not yet merged', text)


if __name__ == '__main__':
    unittest.main()
