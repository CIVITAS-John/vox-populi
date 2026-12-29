"""Ticket 5158: the fix of the patch's own making to EUI's game set-up file in the game folder
(tools/installer/vp_own_fixes.py, 'eui-traits-query', UI_bc1/GameSetup/PopulateUniques.lua) finishes the database
statement that the release's line leaves open, with the same row read; its edit makes exactly the file the fix table
names, for both releases. Own code (GPL-3.0-or-later), impl-5158, 2026-12-03.

    python -X utf8 tools/installer/tests/test_vp_own_fixes_eui.py -v      (plain python: lupa is in the user site)

Not `python -I`: lupa (the Lua 5.1 VM for Python, a test dependency since issue 0146) is in the user site; a missing
lupa is a failure, not a skip. The release tests read Vox Populi's files from the Community-Patch-DLL clone
(C5_VP_CLONE, no default since ticket 5625), read only; a missing clone or tag is a failure too.

What the Lua test proves: DB.CreateQuery's query is a stand-in whose iterator steps a pretend statement (open after a
row, finished when the iterator answers nil, as the game's binding resets a statement that reached its end; the binding
itself is not run here [I]). The release's line, run as populateCivilizationUniquesInitialized runs it, leaves the
statement open after its one row (the open cursor that the core-database reload at the next mod change walks after
freeing its pages: research 06 known-crash-causes.md, ticket 5158); the fixed lines read the same row and leave it
finished, for a leader with a trait and for one without.
"""
from __future__ import annotations

import hashlib
import os
import subprocess
import sys
import unittest
from pathlib import Path

import lupa.lua51 as lupa51  # no importorskip: a missing lupa is a failure

HERE = Path(__file__).resolve().parent
INST = HERE.parent
sys.path.insert(0, str(INST))
import vp_own_fixes  # noqa: E402
import vp_lua_fixes  # noqa: E402

CLONE = Path(os.environ.get('C5_VP_CLONE') or (Path(__file__).resolve().parent / 'C5_VP_CLONE-not-set'))   # 5625: no default
FIXES = [f for f in vp_own_fixes.OWN_FIXES if f['id'] == 'eui-traits-query']
FIX = FIXES[0]
(OLD, NEW), = FIX['edits']

# DB.CreateQuery as a stand-in: the query, called with its parameter, gives an iterator over the rows of a pretend
# statement; `stmt` records whether that statement is open (stepped to a row, not to its end) and how often it ran.
MOCKS = r"""
traits = { LEADER_CATHERINE = { Description = "TXT_KEY_TRAIT_SIBERIAN_RICHES", ShortDescription = "TXT_KEY_SR" } }
stmt = { open = false, runs = 0, rows = 0 }
DB = {}
function DB.CreateQuery(sql)
  return function(leaderType)
    stmt.runs = stmt.runs + 1
    stmt.open = false                      -- a new call rebinds and resets the statement
    local pending = { traits[leaderType] } -- LIMIT 1: at most one row
    local i = 0
    return function()
      i = i + 1
      local row = pending[i]
      if row then stmt.open = true; stmt.rows = stmt.rows + 1; return row end
      stmt.open = false                    -- stepped to its end: finished
      return nil
    end
  end
end
g_traitsQuery = DB.CreateQuery([[SELECT Description, ShortDescription FROM Traits inner join
  Leader_Traits ON Traits.Type = Leader_Traits.TraitType WHERE Leader_Traits.LeaderType = ? LIMIT 1]])
"""


def run_line(code: str, leader: str):
    """The populate function's few lines around the edit, with the edit's text as the release or the fix has it."""
    rt = lupa51.LuaRuntime()
    rt.execute(MOCKS)
    f = rt.eval('function(code) local fn, e = loadstring(code, "=PopulateUniques.lua"); '
                'if not fn then error(e) end; return fn end')(
        "local trait\nlocal civ = { LeaderType = ... }\n" + code + "return trait\n")
    trait = f(leader)
    stmt = rt.globals().stmt
    return (None if trait is None else (trait.Description, trait.ShortDescription)), bool(stmt.open), int(stmt.rows)


class TestStatementFinished(unittest.TestCase):
    def test_the_release_line_leaves_the_statement_open(self):
        trait, still_open, rows = run_line(OLD, 'LEADER_CATHERINE')
        self.assertEqual(trait, ('TXT_KEY_TRAIT_SIBERIAN_RICHES', 'TXT_KEY_SR'))
        self.assertTrue(still_open, 'the release line should leave the statement on its row (the crash cause)')

    def test_the_fix_reads_the_same_row_and_finishes_the_statement(self):
        for leader in ('LEADER_CATHERINE', 'LEADER_WITHOUT_TRAIT'):
            old_trait, _o, old_rows = run_line(OLD, leader)
            new_trait, still_open, new_rows = run_line(NEW, leader)
            self.assertEqual(new_trait, old_trait, leader)
            self.assertEqual(new_rows, old_rows, leader)
            self.assertFalse(still_open, f'{leader}: the fixed lines leave the statement open')

    def test_mutation_is_caught(self):
        # a fix that breaks out of the loop after its row would read the row and still leave the statement open
        broken = NEW.replace("\t\t\ttrait = row;\n", "\t\t\ttrait = row;\n\t\t\tbreak\n")
        self.assertNotEqual(broken, NEW)
        _t, still_open, _r = run_line(broken, 'LEADER_CATHERINE')
        self.assertTrue(still_open, 'the stand-in does not tell a finished statement from an open one')


def git_show(rev, path):
    r = subprocess.run(['git', '-C', str(CLONE), 'show', f'{rev}:{path}'], capture_output=True)
    if r.returncode != 0:
        raise AssertionError(f'the clone {CLONE} has no {rev}:{path} (C5_VP_CLONE): {r.stderr[:200]!r}')
    return r.stdout


class TestOnTheRelease(unittest.TestCase):
    def test_both_releases_have_a_row(self):
        # ticket 5384 added Release-5.5.1's copy (corrected under 5415, MC #38941)
        self.assertEqual(sorted(f['release'] for f in FIXES), ['Release-5.4.8', 'Release-5.5', 'Release-5.5.1'])

    def test_fixed_file_is_the_tables_and_compiles(self):
        table = vp_lua_fixes.read(INST / 'vp_lua_fixes.tsv')['file']
        for fix in FIXES:
            with self.subTest(release=fix['release']):
                blob = git_show(fix['release'], fix['path'])
                fixed = vp_own_fixes.apply(fix, blob)
                rows = [r for r in table if r.get('own') == fix['id'] and r['release'] == fix['release']]
                self.assertEqual(len(rows), 1)
                row = rows[0]
                self.assertEqual(f"{row['mod']}/{row['path']}", fix['path'])
                self.assertIn(row['mod'], vp_own_fixes.GAME_FOLDERS)
                self.assertEqual(hashlib.sha256(vp_lua_fixes.installed(blob, 'release')).hexdigest(),
                                 row['sha_installed'])
                self.assertEqual(hashlib.sha256(vp_lua_fixes.installed(fixed, 'fixed')).hexdigest(), row['sha_fixed'])
                self.assertEqual(len(vp_lua_fixes.installed(fixed, 'fixed')), row['size'])
                comp = lupa51.LuaRuntime().eval(
                    'function(s) local f, e = loadstring(s, "=PopulateUniques.lua"); return f ~= nil, e end')
                ok, err = comp(fixed.decode('utf-8'))
                self.assertTrue(ok, f'the fixed file does not compile under Lua 5.1: {err}')
                # the only change is the edit (the rest of the file is the release's, byte for byte)
                self.assertEqual(fixed.decode().replace(NEW, OLD), blob.decode())
                self.assertEqual(blob.decode().count(OLD), 1)

    def test_the_eui_compatibility_copy_already_has_the_loop(self):
        # upstream #13467 made the same change in VP's own EUI compatibility copy: the fix follows it
        blob = git_show('Release-5.5', '(3a) VP - EUI Compatibility Files/LUA/PopulateUniques.lua').decode()
        self.assertIn("for row in g_traitsQuery( civ.LeaderType ) do", blob)
        self.assertNotIn("g_traitsQuery( civ.LeaderType )()", blob)


if __name__ == '__main__':
    unittest.main()
