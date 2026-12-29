"""Ticket 0918: the fix of the patch's own making 'unitpanel-actions' (tools/installer/vp_own_fixes.py; shipped by ticket
0981, joined with 'unitpanel-sort' in one row of the file) makes
EUI's unit panel of Vox Populi 5.5 test its actions with the DLL's Game.CanHandleActions when the DLL has it, and gives
the same buttons as the release's loop. Own code (GPL-3.0-or-later), impl-0918, 2026-11-29.

    python -X utf8 tools/installer/tests/test_vp_own_fixes_actions.py -v     (plain python: lupa is in the user site)

Not `python -I`: lupa (the Lua 5.1 VM for Python, a test dependency since issue 0146) is in the user site; a missing
lupa is a failure, not a skip. The release's file is read from the Community-Patch-DLL clone (C5_VP_CLONE, no default
since ticket 5625, tag Release-5.5), read only; a missing clone or tag is a failure too.

What the Lua tests prove: the whole UpdateUnitActions function as the release has it and as the fix makes it (its text
cut from the file, run under Lua 5.1 against stand-ins of the game and the UI) shows the same buttons in the same order,
each enabled or disabled the same, the same city button and the same panel state, over random scenes (visible and
hidden actions, promotions, builds, a unit with and without moves); with Game.CanHandleActions present it asks the game
twice (never CanHandleAction), and with it missing (VP's own DLL) it makes exactly the release's calls. A batch that
answers one action wrong is caught (the negative control). The DLL's side (Game.CanHandleActions gives
Game.CanHandleAction's answer for every action) is checked live on the huge save by perf/evidence/0918/job0918.py
(LUA_IDENT), not here.
"""
from __future__ import annotations

import hashlib
import os
import random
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
FIX = vp_own_fixes.by_id('unitpanel-actions')
SORT = vp_own_fixes.by_id('unitpanel-sort')


def git_show(rev, path):
    r = subprocess.run(['git', '-C', str(CLONE), 'show', f'{rev}:{path}'], capture_output=True)
    if r.returncode != 0:
        raise AssertionError(f'the clone {CLONE} has no {rev}:{path} (C5_VP_CLONE): {r.stderr[:200]!r}')
    return r.stdout


def cut(text, start, what):
    """The text of a top-level function: from its first line to the first line that is exactly 'end'."""
    i = text.find(start)
    if i < 0:
        raise AssertionError(f'{what}: {start!r} not found')
    j = text.find('\nend\n', i)
    if j < 0:
        raise AssertionError(f'{what}: no end of {start!r}')
    return text[i:j + 5]


# Stand-ins of what UpdateUnitActions reaches. Buttons record what the panel does to them; the game's two functions
# answer from the scene's tables and count their calls.
MOCKS = r"""
calls = { one = 0, batch = 0 }
local Any
Any = setmetatable({}, { __index = function() return Any end, __call = function() return 0, 0 end })
function newButton(log)
  local b = { log = log }
  function b:SetAlpha(v) self.alpha = v end
  function b:SetDisabled(v) self.disabled = v end
  function b:RegisterCallback() end
  function b:SetVoid1(v) self.void1 = v; log[#log + 1] = self end
  function b:SetToolTipCallback() end
  function b:SetHide(v) self.hidden = v end
  return b
end
function newInstance(log)
  return { UnitActionButton = newButton(log), UnitActionIcon = Any, UnitActionText = Any, WorkerProgressBar = Any }
end
function newIM(log)
  local im = {}
  function im:ResetInstances() end
  function im:GetInstance() return newInstance(log) end
  function im:Commit() end
  return im
end
ActionSubTypes = { ACTIONSUBTYPE_PROMOTION = 1, ACTIONSUBTYPE_BUILD = 2, ACTIONSUBTYPE_MISSION = 3, ACTIONSUBTYPE_COMMAND = 4 }
Mouse = { eLClick = 1 }
function OnUnitActionClicked() end
function ActionToolTipHandler() end
bnw_mode = true
table_insert = table.insert
math_ceil = math.ceil
math_max = math.max
function L(s) return s end
function IconHookup() end
g_actionIconSize = 45
g_actionButtonSpacing = 50
g_actionIconIndexAndAtlas = {}
for _, st in pairs(ActionSubTypes) do g_actionIconIndexAndAtlas[st] = function(a) return 0, 'atlas' end end
function getUnitBuildProgressData(plot, data, unit) return 2, 1, 3 end
GameInfo = { Improvements = {} }
function GameInfo_Builds() return function() return nil end end
Controls = Any
function setScene(nActions, seed, movesLeft, withBatch, wrong)
  math.randomseed(seed)
  local subs = { 1, 2, 3, 4, 3, 4, 1 }
  GameInfoActions = {}
  canVis, canNow = {}, {}
  for id = 0, nActions - 1 do
    local st = subs[math.random(#subs)]
    local ty = ({ 'MISSION_MOVE_TO', 'MISSION_FOUND', 'COMMAND_CANCEL', 'COMMAND_STOP_AUTOMATION', 'AUTOMATE_BUILD',
                  'INTERFACEMODE_ROUTE_TO', 'MISSION_FORTIFY', 'X' })[math.random(8)]
    GameInfoActions[id] = { Type = ty .. id, SubType = st, Visible = math.random() < 0.8, OrderPriority = math.random(20),
                            MissionData = id, TextKey = 'TXT' .. id }
    if math.random() < 0.05 then GameInfoActions[id].Type = ty end
    canVis[id] = math.random() < 0.4
    canNow[id] = canVis[id] and math.random() < 0.6
  end
  log = {}
  g_ActionIM = newIM(log)
  g_BuildIM = newIM(log)
  g_recommendedActionButton = newInstance(log)
  g_existingBuild = newInstance(log)
  Controls = setmetatable({ BuildCityButton = newButton(log) }, { __index = function() return Any end })
  calls.one, calls.batch = 0, 0
  Game = {}
  function Game.CanHandleAction(id, plot, vis)
    calls.one = calls.one + 1
    if vis then return canVis[id] end
    return canNow[id]
  end
  if withBatch then
    function Game.CanHandleActions(plot, vis, ids)
      calls.batch = calls.batch + 1
      local t, src = {}, vis and canVis or canNow
      if ids then
        for _, id in ipairs(ids) do if src[id] then t[id] = true end end
      else
        -- the DLL's default: the visible actions only (CvLuaGame.cpp lCanHandleActions)
        for id = 0, nActions - 1 do if GameInfoActions[id].Visible and src[id] then t[id] = true end end
      end
      if wrong ~= nil then t[wrong] = not t[wrong] or nil end
      return t
    end
  end
  local plot = { GetImprovementType = function() return -1 end }
  unit = { MovesLeft = function() return movesLeft end, GetPlot = function() return plot end,
           IsActionRecommended = function(self, id) return id % 7 == 0 end }
end
function record()
  local out = {}
  for i, b in ipairs(log) do
    out[#out + 1] = string.format('%s:%s:%s:%s', tostring(b.void1), tostring(b.disabled), tostring(b.alpha),
                                  tostring(b.hidden))
  end
  out[#out + 1] = 'city:' .. tostring(Controls.BuildCityButton.hidden) .. ':' .. tostring(g_isWorkerActionPanelOpen)
  return table.concat(out, ' ')
end
"""


class Panel:
    def __init__(self, text):
        self.rt = lupa51.LuaRuntime()
        self.rt.execute(MOCKS)
        body = cut(text, 'function ActionSortingFunction', 'sort function') + \
            cut(text, 'local function UpdateUnitActions( unit )', 'UpdateUnitActions')
        self.update = self.rt.execute(body + '\nreturn UpdateUnitActions')

    def run(self, n, seed, moves, batch, wrong=None):
        g = self.rt.globals()
        g.setScene(n, seed, moves, batch, wrong)
        self.update(g.unit)
        return g.record(), int(g.calls['one']), int(g.calls['batch'])


class TestTheLoops(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        rel = git_show(FIX['release'], FIX['path'])
        cls.release = rel.decode('utf-8')
        cls.fixed = vp_own_fixes.apply(FIX, rel).decode('utf-8')
        cls.old = Panel(cls.release)
        cls.new = Panel(cls.fixed)

    def test_same_buttons_with_the_batch_and_two_calls(self):
        for seed in range(1, 61):
            for moves in (0, 1):
                n = 30 + seed * 9
                want, one_old, _ = self.old.run(n, seed, moves, False)
                got, one_new, batch = self.new.run(n, seed, moves, True)
                self.assertEqual(got, want, f'seed {seed} moves {moves}')
                self.assertEqual(one_new, 0, 'with the batch the panel must not call CanHandleAction')
                self.assertIn(batch, (1, 2))
                self.assertGreater(one_old, n // 2)

    def test_without_the_batch_the_release_calls(self):
        for seed in range(1, 41):
            want, one_old, _ = self.old.run(200, seed, 1, False)
            got, one_new, batch = self.new.run(200, seed, 1, False)
            self.assertEqual(got, want)
            self.assertEqual((one_new, batch), (one_old, 0))

    def test_a_wrong_batch_is_caught(self):
        caught = 0
        for seed in range(1, 41):
            want, _, _ = self.old.run(150, seed, 1, False)
            g = self.new.rt.globals()
            g.setScene(150, seed, 1, False, None)
            target = next((i for i in range(150) if g.GameInfoActions[i].Visible), None)
            got, _, _ = self.new.run(150, seed, 1, True, target)
            caught += got != want
        self.assertGreaterEqual(caught, 35, 'the comparison does not see a wrong batch answer')


class TestTheFix(unittest.TestCase):
    def test_shipped_in_one_row_with_the_sort_fix(self):
        """Ticket 0981 (D341): shipped, and joined with 'unitpanel-sort' (the installer replaces a file by one row):
        the row's id names both, the sort's edits first, and its fixed file is release + sort + actions."""
        self.assertIsNot(FIX.get('shipped', True), False)
        both_id = SORT['id'] + vp_own_fixes.JOIN + FIX['id']
        shipped = vp_own_fixes.for_release(FIX['release'])
        self.assertEqual([f['id'] for f in shipped if f['path'] == FIX['path']], [both_id])
        both = vp_own_fixes.by_id(both_id)
        self.assertEqual(both['parts'], [SORT['id'], FIX['id']])
        self.assertEqual(both['edits'], SORT['edits'] + FIX['edits'])
        self.assertEqual((both['release'], both['path']), (FIX['release'], FIX['path']))
        self.assertIn(SORT['label'], both['label'])
        self.assertIn(FIX['label'], both['label'])
        rows = [f for f in vp_lua_fixes.read(INST / 'vp_lua_fixes.tsv')['file'] if f['path'] == 'LUA/UnitPanel.lua'
                and f['release'] == FIX['release']]
        self.assertEqual([f['own'] for f in rows], [both_id])
        rel = git_show(FIX['release'], FIX['path'])
        whole = vp_own_fixes.apply(both, rel)
        self.assertEqual(whole, vp_own_fixes.apply(FIX, vp_own_fixes.apply(SORT, rel)))
        self.assertEqual(hashlib.sha256(vp_lua_fixes.installed(whole, 'both')).hexdigest(), rows[0]['sha_fixed'])
        self.assertEqual(rows[0]['sha_fixed'], 'd7a0f1715081425a94c8b52629e23544f969d8c0ce65587c1e40cd1a08ab908f')
        with self.assertRaises(ValueError):
            vp_own_fixes.joined([SORT, dict(FIX, path='(2) Vox Populi/LUA/UnitPanel.lua')])

    def test_joined_file_same_buttons_and_sort(self):
        """Ticket 0981: the shipped file (release + sort + actions) gives the release's buttons with the batch and
        without it (the fallback on a DLL that lacks Game.CanHandleActions: VP's own DLL, the patch off)."""
        rel = git_show(FIX['release'], FIX['path'])
        whole = Panel(vp_own_fixes.apply(vp_own_fixes.by_id(SORT['id'] + vp_own_fixes.JOIN + FIX['id']),
                                         rel).decode('utf-8'))
        old = Panel(rel.decode('utf-8'))
        for seed in range(1, 31):
            want, one_old, _ = old.run(120, seed, 1, False)
            got, one_new, batch = whole.run(120, seed, 1, True)
            self.assertEqual(got, want, f'batch, seed {seed}')
            self.assertEqual(one_new, 0)
            got, one_new, batch = whole.run(120, seed, 1, False)
            self.assertEqual(got, want, f'fallback, seed {seed}')
            self.assertEqual((one_new, batch), (one_old, 0))

    def test_applies_alone_and_after_the_sort_fix_and_compiles(self):
        rel = git_show(FIX['release'], FIX['path'])
        alone = vp_own_fixes.apply(FIX, rel)
        both = vp_own_fixes.apply(FIX, vp_own_fixes.apply(SORT, rel))
        rt = lupa51.LuaRuntime()
        comp = rt.eval('function(s) local f, e = loadstring(s, "=UnitPanel.lua"); return f ~= nil, e end')
        for blob in (alone, both):
            ok, err = comp(blob.decode('utf-8'))
            self.assertTrue(ok, f'does not compile under Lua 5.1: {err}')
        text = alone.decode()
        for old, new in FIX['edits']:
            text = text.replace(new, old)
        self.assertEqual(text, rel.decode(), 'the only changes are the edits')
        # the file the laptop series measured (perf/evidence/0918, arm b): release + sort + actions, installed (CRLF)
        self.assertEqual(hashlib.sha256(vp_lua_fixes.installed(both, 'both')).hexdigest(),
                         'd7a0f1715081425a94c8b52629e23544f969d8c0ce65587c1e40cd1a08ab908f')

    def test_refuses_a_file_without_the_text_or_with_it_twice(self):
        rel = git_show(FIX['release'], FIX['path'])
        with self.assertRaises(vp_own_fixes.EditRefused):
            vp_own_fixes.apply(FIX, vp_own_fixes.apply(FIX, rel))
        with self.assertRaises(vp_own_fixes.EditRefused):
            vp_own_fixes.apply(FIX, rel + FIX['edits'][0][0].encode())


if __name__ == '__main__':
    unittest.main()
