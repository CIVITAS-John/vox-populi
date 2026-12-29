"""Ticket 0917: the fix of the patch's own making to Vox Populi 5.5's EUI unit panel (tools/installer/vp_own_fixes.py,
'unitpanel-sort') gives the same order as the release's sort, with far fewer game calls; its edits make exactly the
file the fix table names. Own code (GPL-3.0-or-later), impl-0917, 2026-11-29.

    python -X utf8 tools/installer/tests/test_vp_own_fixes.py -v        (plain python: lupa is in the user site)

Not `python -I`: lupa (the Lua 5.1 VM for Python, accepted as a test dependency by the MC on 2026-11-13, issue 0146)
is in the user site; a missing lupa is a failure, not a skip. The clone tests read Vox Populi's Release-5.5 file from
the Community-Patch-DLL clone (C5_VP_CLONE, no default since ticket 5625), read only; a missing clone
or tag is a failure too.

What the Lua tests prove: the release's comparator (the edits' old text, which apply() checks is in the release's file
exactly once) and the fixed one with its call site (the edits' new text, run as UpdateDisplayNow runs it, with
Controls.UnitStack:SortChildren as a stand-in that sorts with the comparator and records it on every ordered pair)
return the same value (true, false or nil) for every ordered pair of ribbon entries, over scenes with equal distances,
a head unit in the list, entries whose unit is gone and no head unit at all. Equal comparator values on every pair give
the same order under any deterministic sort, the EXE's SortChildren included [I: its algorithm is not known; it sees
only the comparator's answers].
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
FIX = vp_own_fixes.by_id('unitpanel-sort')
(OLD_SORT, NEW_SORT), (OLD_CALL, NEW_CALL) = FIX['edits']

# The game's side, as Lua globals the two comparators reach: units with positions, the active player, the head unit,
# the plot distance (a hex distance on a map that wraps in x), and counters of every game call.
MOCKS = r"""
calls = { GetUnitByID = 0, GetX = 0, GetY = 0, PlotDistance = 0, Head = 0 }
units = {}
head = nil
local W = 128
function mkunit(id, x, y)
  local u = { id = id, x = x, y = y }
  function u:GetX() calls.GetX = calls.GetX + 1; return self.x end
  function u:GetY() calls.GetY = calls.GetY + 1; return self.y end
  function u:GetID() return self.id end
  units[id] = u
  return u
end
g_activePlayer = {}
function g_activePlayer:GetUnitByID(id) calls.GetUnitByID = calls.GetUnitByID + 1; return units[id] end
function UI_GetHeadSelectedUnit() calls.Head = calls.Head + 1; return head end
local function cube(x, y) local q = x - (y - (y % 2)) / 2; return q, y, -q - y end
function Map_PlotDistance(x1, y1, x2, y2)
  calls.PlotDistance = calls.PlotDistance + 1
  local best
  for _, dx in ipairs({ -W, 0, W }) do
    local a1, b1, c1 = cube(x1, y1)
    local a2, b2, c2 = cube(x2 + dx, y2)
    local d = math.max(math.abs(a1 - a2), math.abs(b1 - b2), math.abs(c1 - c2))
    if not best or d < best then best = d end
  end
  return best
end
function entry(id) return { GetVoid1 = function(self) return id end } end
function resetcalls() for k in pairs(calls) do calls[k] = 0 end end
-- the stand-in of SortChildren: records the comparator on every ordered pair (during the sort, as the EXE would
-- call it), then sorts by insertion with it
recorded = nil
Controls = { UnitStack = {}, UnitScrollPanel = { SetScrollValue = function() end } }
function Controls.UnitStack:SortChildren(cmp)
  local n = #self.children
  recorded = {}
  for i = 1, n do recorded[i] = {} for j = 1, n do recorded[i][j] = cmp(self.children[i], self.children[j]) end end
  local a = {}
  for i = 1, n do a[i] = self.children[i] end
  for i = 2, n do
    local e = a[i]; local j = i - 1
    while j >= 1 and cmp(e, a[j]) do a[j + 1] = a[j]; j = j - 1 end
    a[j + 1] = e
  end
  self.order = {}
  for i = 1, n do self.order[i] = a[i]:GetVoid1() end
end
"""


def runtime():
    rt = lupa51.LuaRuntime(unpack_returned_tuples=True)
    rt.execute(MOCKS)
    old = rt.execute(OLD_SORT + '\nreturn sortUnitsByDistanceToSelectedUnit\n')
    new_sort, run = rt.execute(NEW_SORT + '\nlocal function run()\n' + NEW_CALL + 'end\n'
                               'return sortUnitsByDistanceToSelectedUnit, run\n')
    return rt, old, new_sort, run


class TestSameOrder(unittest.TestCase):
    def scene(self, rt, ids_pos, head_id, stack_ids):
        g = rt.globals()
        rt.execute('units = {}; head = nil')
        for i, (x, y) in ids_pos.items():
            g.mkunit(i, x, y)
        if head_id is not None:
            rt.execute(f'head = units[{head_id}]')
        stack = rt.table(*[g.entry(i) for i in stack_ids])
        g.Controls.UnitStack.children = stack
        return stack

    def check(self, ids_pos, head_id, stack_ids):
        rt, old, new_sort, run = runtime()
        g = rt.globals()
        stack = self.scene(rt, ids_pos, head_id, stack_ids)
        n = len(stack_ids)
        g.resetcalls()
        want = [[old(stack[i + 1], stack[j + 1]) for j in range(n)] for i in range(n)]
        old_calls = dict(g.calls)
        g.resetcalls()
        run()   # the fixed call site: sets the plot, sorts with the fixed comparator, clears its state
        new_calls = dict(g.calls)
        got = [[g.recorded[i + 1][j + 1] for j in range(n)] for i in range(n)]
        self.assertEqual(got, want, 'the fixed comparator differs from the release\'s on some pair')
        order_new = [g.Controls.UnitStack.order[k + 1] for k in range(n)]
        # the release's comparator through the same stand-in sort
        g.Controls.UnitStack.SortChildren(g.Controls.UnitStack, old)
        order_old = [g.Controls.UnitStack.order[k + 1] for k in range(n)]
        self.assertEqual(order_new, order_old)
        # the state of the sort is cleared after it: the comparator outside a sort answers nil
        if n >= 2:
            self.assertIsNone(new_sort(stack[1], stack[2]))
        return old_calls, new_calls, order_new

    def test_random_scenes_same_order_and_fewer_calls(self):
        rnd = random.Random(917)
        for k in range(60):
            n = rnd.randint(0, 70)
            ids = rnd.sample(range(1, 5000), n)
            pos = {i: (rnd.randrange(0, 128), rnd.randrange(0, 80)) for i in ids}
            if n and k % 3 == 0:   # many equal distances: units stacked on few plots
                plots = [(rnd.randrange(0, 128), rnd.randrange(0, 80)) for _ in range(3)]
                pos = {i: rnd.choice(plots) for i in ids}
            head = rnd.choice(ids) if ids and k % 7 else None
            stack = list(ids)
            if k % 4 == 1:
                stack.append(99999)          # a ribbon entry whose unit is gone
            rnd.shuffle(stack)
            old_calls, new_calls, _ = self.check(pos, head, stack)
            m = len(stack)
            if head is not None:
                self.assertLessEqual(new_calls['GetUnitByID'], m)
                self.assertLessEqual(new_calls['PlotDistance'], len(ids))
                self.assertLessEqual(new_calls['GetX'], len(ids) + 1)
                self.assertLessEqual(new_calls['Head'], 1)

    def test_no_head_unit_compares_nothing(self):
        old_calls, new_calls, order = self.check({1: (3, 4), 2: (9, 9), 3: (1, 1)}, None, [3, 1, 2])
        self.assertEqual(order, [3, 1, 2])
        self.assertEqual(new_calls['GetUnitByID'], 0)

    def test_the_huge_save_count(self):
        """68 units (the active player's on VP55-HUGE_0350-B, ticket 0904): about 5,400 game calls in the release's
        sort over its comparisons against about 270 in the fixed one."""
        rnd = random.Random(68)
        ids = list(range(100, 168))
        pos = {i: (rnd.randrange(0, 128), rnd.randrange(0, 80)) for i in ids}
        rt, old, new_sort, run = runtime()
        g = rt.globals()
        stack = self.scene(rt, pos, ids[0], ids)
        # count the release's calls for one real sort through the stand-in (insertion sort part only)
        rt.execute("""
          function plainsort(cmp)
            local s = Controls.UnitStack
            local a = {}
            for i = 1, #s.children do a[i] = s.children[i] end
            local c = 0
            local function cc(x, y) c = c + 1; return cmp(x, y) end
            for i = 2, #a do local e = a[i]; local j = i - 1
              while j >= 1 and cc(e, a[j]) do a[j + 1] = a[j]; j = j - 1 end
              a[j + 1] = e end
            return c
          end""")
        g.resetcalls()
        cmps = g.plainsort(old)
        old_total = sum(g.calls.values())
        self.assertGreater(old_total, 9 * cmps)        # about ten game calls a comparison
        g.resetcalls()
        run()
        new_total = sum(g.calls.values())
        self.assertLessEqual(new_total, 68 * 4 + 3)    # each unit's ID, X, Y and distance once; the head once


class TestNegativeControl(unittest.TestCase):
    """Each mutation of the fixed text must make TestSameOrder fail (the tests can see a wrong comparator)."""

    def test_mutations_are_caught(self):
        global NEW_SORT, NEW_CALL
        base_sort, base_call = NEW_SORT, NEW_CALL
        muts = [
            ('<= for <', base_sort.replace('return distance1 < distance2', 'return distance1 <= distance2'), base_call),
            ('false for a missing unit', base_sort.replace(
                'if distance1 and distance2 then',
                'if true then\n\t\t\tif not (distance1 and distance2) then return false end'), base_call),
            ('state not cleared', base_sort, base_call.replace('g_sortX, g_sortY, g_sortDistances = nil, nil, nil', '')),
            ('the head read from the first entry', base_sort, base_call.replace(
                'local sortUnit = UI_GetHeadSelectedUnit()',
                'local sortUnit = g_activePlayer:GetUnitByID(Controls.UnitStack.children[1] and '
                'Controls.UnitStack.children[1]:GetVoid1() or -1)')),
        ]
        missed = []
        try:
            for name, s, c in muts:
                self.assertNotEqual((s, c), (base_sort, base_call), f'mutation {name} changed nothing')
                NEW_SORT, NEW_CALL = s, c
                with open(os.devnull, 'w') as dn:
                    r = unittest.TextTestRunner(stream=dn, verbosity=0).run(
                        unittest.defaultTestLoader.loadTestsFromTestCase(TestSameOrder))
                if r.wasSuccessful():
                    missed.append(name)
        finally:
            NEW_SORT, NEW_CALL = base_sort, base_call
        self.assertEqual(missed, [], 'mutations TestSameOrder did not catch')


class TestEdits(unittest.TestCase):
    def test_refuses_a_file_without_the_text_or_with_it_twice(self):
        with self.assertRaises(vp_own_fixes.EditRefused):
            vp_own_fixes.apply(FIX, b'-- nothing here\n')
        with self.assertRaises(vp_own_fixes.EditRefused):
            vp_own_fixes.apply(FIX, (OLD_SORT + OLD_SORT + OLD_CALL).encode())
        with self.assertRaises(vp_own_fixes.EditRefused):
            vp_own_fixes.apply(FIX, (OLD_SORT + OLD_CALL).replace('\n', '\r\n').encode())

    def test_switch_is_a_bool(self):
        self.assertIsInstance(vp_own_fixes.SHIPPED, bool)


def git_show(rev, path):
    r = subprocess.run(['git', '-C', str(CLONE), 'show', f'{rev}:{path}'], capture_output=True)
    if r.returncode != 0:
        raise AssertionError(f'the clone {CLONE} has no {rev}:{path} (C5_VP_CLONE): {r.stderr[:200]!r}')
    return r.stdout


class TestOnTheRelease(unittest.TestCase):
    def test_fixed_file_is_the_tables_and_compiles(self):
        blob = git_show(FIX['release'], FIX['path'])
        fixed = vp_own_fixes.apply(FIX, blob)
        # ticket 0981: the file's row holds the fixes of that file joined ('unitpanel-sort+unitpanel-actions'), this
        # fix's edits first
        rows = [f for f in vp_lua_fixes.read(INST / 'vp_lua_fixes.tsv')['file']
                if FIX['id'] in (f.get('own') or '').split(vp_own_fixes.JOIN)
                and f['release'] == FIX['release']]   # 5384 added Release-5.5.1's copy (corrected under 5415, MC #39099)
        self.assertEqual(len(rows), 1)
        row = rows[0]
        self.assertEqual(row['own'].split(vp_own_fixes.JOIN)[0], FIX['id'])
        self.assertEqual((row['release'], f"{row['mod']}/{row['path']}"), (FIX['release'], FIX['path']))
        self.assertEqual(hashlib.sha256(vp_lua_fixes.installed(blob, 'release')).hexdigest(), row['sha_installed'])
        whole = vp_own_fixes.apply(vp_own_fixes.by_id(row['own']), blob)
        self.assertEqual(hashlib.sha256(vp_lua_fixes.installed(whole, 'fixed')).hexdigest(), row['sha_fixed'])
        self.assertEqual(len(vp_lua_fixes.installed(whole, 'fixed')), row['size'])
        rt = lupa51.LuaRuntime()
        comp = rt.eval('function(s) local f, e = loadstring(s, "=UnitPanel.lua"); return f ~= nil, e end')
        ok, err = comp(fixed.decode('utf-8'))
        self.assertTrue(ok, f'the fixed file does not compile under Lua 5.1: {err}')
        # the only changes are the edits (the rest of the file is the release's, byte for byte)
        self.assertEqual(fixed.decode().replace(NEW_SORT, OLD_SORT).replace(NEW_CALL, OLD_CALL), blob.decode())


if __name__ == '__main__':
    unittest.main()
