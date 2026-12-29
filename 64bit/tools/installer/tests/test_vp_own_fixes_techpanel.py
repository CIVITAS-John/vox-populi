"""Ticket 5415: the fix of the patch's own making 'techpanel-hidden' (tools/installer/vp_own_fixes.py, Community Patch's
Core Files/Overrides/TechPanel.lua, Release-5.5.1) draws the same research panel as the release's file whenever the panel
is shown, and does no refresh while it is hidden. Own code (GPL-3.0-or-later), impl-5415, 2026-12-10.

    python -X utf8 tools/installer/tests/test_vp_own_fixes_techpanel.py -v     (plain python: lupa is in the user site)

Not `python -I`: lupa (Lua 5.1 for Python) is in the user site; a missing lupa is a failure, not a skip. The release's
file is read from the Community-Patch-DLL clone (C5_VP_CLONE, no default since ticket 5625), read only;
a missing clone or tag is a failure too.

Both whole files run under Lua 5.1 on stand-ins for the game's functions, with the same random orders of events (game
changes with their dirty event, the panel shown and hidden, the active player changed, an observer's AI turns). After
each event of a shown panel everything drawn is compared: a hidden control counts only as hidden. The show-hide handler
runs inside SetHide with the new state already readable, as ticket 0750 measured in the game
(research/03-dll-engine-boundary/ui-lua-lock-holds.md 7.6.3); whether the game also calls it when SetHide changes nothing
is not known, so both are run.

Where the two files may differ (class TestWhereTheyDiffer): the release's refresh leaves the round icon as it was when
the player has neither a current research nor a last acquired tech, and the techs of the icon's right click as they were
when there is no active player. What the panel then shows is left over from an earlier refresh, and the fix has skipped
the hidden ones. The random orders leave these two states out; the named tests pin them.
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
FIX_ID = 'techpanel-hidden'
FIX = vp_own_fixes.by_id(FIX_ID)
PROVEN = '03e22fdd9e817df86f2b183742b678d710096b3660e0ae54bddd8e1704276dc4'   # 0750's candidate, proven equal live

# The game's side. Techs are 0..9 (tech t has t % 6 small buttons, so 0 to 5); players 0..3.
MOCKS = r"""
refreshes, pedia = 0, "-"
local handlers = {}
local function event(name)
  handlers[name] = {}
  return setmetatable({ Add = function(f) table.insert(handlers[name], f) end },
                      { __call = function(_, ...) for _, f in ipairs(handlers[name]) do f(...) end end })
end
Events = {}
for _, n in ipairs{ "SerialEventGameDataDirty", "OpenInfoCorner", "SerialEventGameMessagePopup",
                    "GameplaySetActivePlayer", "AIProcessingStartedForPlayer", "SearchForPediaEntry" } do
  Events[n] = event(n)
end
Events.SearchForPediaEntry.Add(function(s) pedia = s end)

local NAMES = { "TechPopup", "ActiveStyle", "B1", "B2", "B3", "B4", "B5", "TechButton", "TechText", "BigTechButton",
                "TechIcon", "ResearchMeter" }
local function control(hidden)
  local c = { hidden = hidden, v = {}, cb = {} }
  function c:IsHidden() return self.hidden end
  function c:SetHide(b) self.hidden = b end
  function c:GetSize() return { x = 214, y = 214 } end
  function c:RegisterCallback(e, f) self.cb[e] = f end
  for _, m in ipairs{ "SetText", "SetToolTipString", "SetPercents", "SetSizeVal", "SetTexture" } do
    c[m] = function(self, a, b) self.v[m] = tostring(a) .. "," .. tostring(b) end
  end
  return c
end
Controls = {}
for _, n in ipairs(NAMES) do Controls[n] = control(n == "TechPopup" or n == "TechIcon") end

handler_always = false
ContextPtr = { hidden = true }
function ContextPtr:IsHidden() return self.hidden end
function ContextPtr:SetShowHideHandler(f) self.handler = f end
function ContextPtr:SetHide(b)
  local changed = self.hidden ~= b
  self.hidden = b
  if self.handler and (changed or handler_always) then self.handler(b) end
end

Mouse = { eLClick = 1, eRClick = 2 }
InfoCornerID = { None = 0, Tech = 1 }
ButtonPopupTypes = { BUTTONPOPUP_CHOOSETECH = 1, BUTTONPOPUP_CHOOSE_TECH_TO_STEAL = 2 }
OptionsManager = { GetSmallUIAssets = function() return false end }
Locale = { Lookup = function(k) return k end }
function include() end
local SB = {}
SB.__index = SB
function SB.New() return setmetatable({}, SB) end
function SB:Append(s) if s ~= nil then self[#self + 1] = s end; return self end
function SB:Concat(sep) return table.concat(self, sep) end
CPK = { UI = { Control = { Hide = function(c) c:SetHide(true) end, Show = function(c) c:SetHide(false) end } },
        Util = { StringBuilder = SB } }

GameInfo = { Technologies = {} }
for t = 0, 9 do
  GameInfo.Technologies[t] = { ID = t, Description = "TECH" .. t, PortraitIndex = t, IconAtlas = "ATLAS" }
end
state = { active = 0, observer = false, override = -1, p = {} }
for i = 0, 3 do state.p[i] = { cur = -1, last = -1, prog = 0, sci = 100 } end
Game = { GetActivePlayer = function() return state.active end,
         GetObserverUIOverridePlayer = function() return state.override end }
Players, Teams = {}, {}
for i = 0, 3 do
  local s = state.p[i]
  Players[i] = {
    GetTeam = function() return i end,
    GetCurrentResearch = function() refreshes = refreshes + 1; return s.cur end,   -- once in each refresh of a player
    GetResearchTurnsLeft = function() return 10 - s.prog end,
    GetResearchProgressTimes100 = function() return s.prog * 100 end,
    GetResearchCost = function(_, t) return 50 + t end,
    GetScienceTimes100 = function() return s.sci end,
    IsObserver = function() return state.observer and i == state.active end,
    IsMajorCiv = function() return i ~= 3 end }                                    -- player 3: a city-state
  Teams[i] = { GetTeamTechs = function() return { GetLastTechAcquired = function() return s.last end } end }
end
function GetHelpTextForTech(t) return "HELP" .. t end
function IconHookup(index, size, atlas, c) c:SetTexture(atlas, index); return true end
-- as the game's include: an unused small button is hidden, its texts stay as they were
function AddSmallButtonsToTechButton(controls, tech, max)
  local n = tech.ID % 6
  for i = 1, max do
    local b = controls["B" .. i]
    b:SetHide(i > n)
    if i <= n then b:SetToolTipString(tech.ID, i); b:SetTexture("SMALL" .. tech.ID, i) end
  end
  return n
end
function AddCallbackToSmallButtons(controls, max, a, b, e, f)
  for i = 1, max do controls["B" .. i]:RegisterCallback(e, f) end
end

-- everything drawn, and what a right click on the round button looks up
function drawn()
  if ContextPtr.hidden then return "hidden" end
  local out = {}
  for _, n in ipairs(NAMES) do
    local c = Controls[n]
    local off = c.hidden or (n:match("^B%d$") and Controls.ActiveStyle.hidden)
    out[#out + 1] = n .. "=" .. (off and "hidden" or "")
    if not off then
      for _, m in ipairs{ "SetText", "SetToolTipString", "SetPercents", "SetSizeVal", "SetTexture" } do
        out[#out + 1] = tostring(c.v[m])
      end
    end
  end
  pedia = "-"
  Controls.BigTechButton.cb[Mouse.eRClick]()
  out[#out + 1] = "pedia=" .. pedia
  return table.concat(out, "|")
end
function load_panel(src)
  local f, e = loadstring(src, "=TechPanel.lua")
  if not f then error(e) end
  f()
end
function dirty() Events.SerialEventGameDataDirty() end
function corner(id) Events.OpenInfoCorner(id) end
function set_active(p) state.active = p; Events.GameplaySetActivePlayer(p) end
function ai_turn(p) Events.AIProcessingStartedForPlayer(p) end
function popup() Events.SerialEventGameMessagePopup({ Type = ButtonPopupTypes.BUTTONPOPUP_CHOOSETECH }) end
"""

TECH, NONE = 1, 0    # InfoCornerID


def git_show(rev, path):
    r = subprocess.run(['git', '-C', str(CLONE), 'show', f'{rev}:{path}'], capture_output=True)
    if r.returncode != 0:
        raise AssertionError(f'the clone {CLONE} has no {rev}:{path} (C5_VP_CLONE): {r.stderr[:200]!r}')
    return r.stdout


BLOB = git_show(FIX['release'], FIX['path'])
RELEASE = BLOB.decode('utf-8')
FIXED = vp_own_fixes.apply(FIX, BLOB).decode('utf-8')


class Panel:
    """One of the two files in its own Lua, on its own copy of the game state."""

    def __init__(self, src, techs=True, always=False, observer=False):
        self.rt = lupa51.LuaRuntime()
        self.rt.execute(MOCKS)
        self.g = self.rt.globals()
        self.g.handler_always = always
        self.g.state.observer = observer
        if techs:
            for i in range(4):
                self.g.state.p[i].last = i
        self.g.load_panel(src)

    def do(self, op):
        kind, *a = op
        if kind == 'set':                 # a change of a player's research and the dirty event the game sends for it
            p, field, value = a
            self.g.state.p[p][field] = value
            self.g.dirty()
        elif kind == 'override':
            self.g.state.override = a[0]
        else:
            self.g[kind](*a)
        return self.g.drawn()

    @property
    def refreshes(self):
        return int(self.g.refreshes)


def random_ops(rng, n, observer):
    ops = []
    for _ in range(n):
        k = rng.randrange(10)
        p = rng.randrange(4)
        if k < 2:
            ops.append(('set', p, 'cur', rng.randrange(-1, 10)))
        elif k == 2:
            ops.append(('set', p, 'last', rng.randrange(0, 10)))     # never back to none: see TestWhereTheyDiffer
        elif k == 3:
            ops.append(('set', p, rng.choice(['prog', 'sci']), rng.randrange(0, 10)))
        elif k == 4:
            ops.append(('dirty',))
        elif k in (5, 6):
            ops.append(('corner', rng.choice([TECH, NONE, NONE])))
        elif k == 7:
            ops.append(('popup',))
        elif observer:
            # an observer's AI turns; the city-state (no active player) only in TestWhereTheyDiffer
            ops.append(('ai_turn', rng.randrange(3)))
        else:
            ops.append(('set_active', p))
    return ops


def first_difference(a_src, b_src, seeds, length=60):
    """The first (seed, step) at which the two files draw a different panel, or None; and the shown steps compared."""
    shown = 0
    for seed in seeds:
        rng = random.Random(seed)
        observer, always = seed % 4 == 3, seed % 2 == 1
        a, b = (Panel(s, always=always, observer=observer) for s in (a_src, b_src))
        for i, op in enumerate(random_ops(rng, length, observer)):
            da, db = a.do(op), b.do(op)
            if da != 'hidden':
                shown += 1
            if da != db:
                return (seed, i, op), shown
    return None, shown


class TestSamePanel(unittest.TestCase):
    def test_same_panel_whenever_it_is_shown(self):
        diff, shown = first_difference(RELEASE, FIXED, range(200))
        self.assertIsNone(diff, f'the fixed file draws another panel (seed, step, event): {diff}')
        self.assertGreater(shown, 2000, 'too few shown steps were compared')

    def test_no_refresh_while_hidden_and_one_on_show(self):
        for always in (False, True):
            old, new = Panel(RELEASE, always=always), Panel(FIXED, always=always)
            old0, new0 = old.refreshes, new.refreshes
            self.assertEqual((old0, new0), (1, 0))                    # the call at the file's load, while hidden
            for _ in range(26):                                       # as many as 0750 counted in one hidden end turn
                old.do(('dirty',))
                new.do(('dirty',))
            self.assertEqual((old.refreshes - old0, new.refreshes - new0), (26, 0))
            self.assertEqual(old.do(('corner', TECH)), new.do(('corner', TECH)))
            self.assertEqual(new.refreshes, 1)
            new.do(('corner', NONE))
            new.do(('corner', TECH))                                  # nothing happened while hidden: no refresh
            self.assertEqual(new.refreshes, 1)

    def test_mutations_are_caught(self):
        show = "\tif not bIsHide and bRefreshPending then\n\t\tbRefreshPending = false;\n\t\tRefreshTechPanel();\n"
        self.assertEqual(FIXED.count(show), 1)
        for name, old, new in (
                ('never pending', "\t\tbRefreshPending = true;\n", ""),
                ('refreshed on hide', "if not bIsHide and", "if bIsHide and"),
                ('not refreshed on show', show, show.replace("\t\tRefreshTechPanel();\n", "")),
                ('hidden check inverted', "\tif ContextPtr:IsHidden() then\n\t\tbRefresh",
                 "\tif not ContextPtr:IsHidden() then\n\t\tbRefresh")):
            with self.subTest(mutation=name):
                self.assertEqual(FIXED.count(old), 1)
                diff, _ = first_difference(RELEASE, FIXED.replace(old, new), range(40))
                self.assertIsNotNone(diff, f'the mutation "{name}" was not caught')


class TestWhereTheyDiffer(unittest.TestCase):
    """The two left-over states of the release's own refresh (the docstring). A failure here means that the limits
    written in research/03-dll-engine-boundary/upstream-lua-fixes.md section 21 no longer hold."""

    @staticmethod
    def differing(a, b):
        return [(x, y) for x, y in zip(a.split('|'), b.split('|')) if x != y]

    def test_icon_with_no_current_and_no_last_tech(self):
        # player 0 has a research, the panel is hidden throughout, then player 1 (no tech at all) looks at it
        old, new = (Panel(s, techs=False) for s in (RELEASE, FIXED))
        for op in (('set', 0, 'cur', 4), ('set_active', 1)):
            old.do(op)
            new.do(op)
        a, b = old.do(('corner', TECH)), new.do(('corner', TECH))
        self.assertIn('TechIcon=|', a)            # the release: player 0's icon is left on player 1's panel
        self.assertIn('TechIcon=hidden|', b)      # the fix: no icon
        # the icon is the only control that differs
        strip = [[x for x in s.split('|') if x.startswith(('TechText=', 'ActiveStyle=', 'pedia='))] for s in (a, b)]
        self.assertEqual(strip[0], strip[1])
        self.assertEqual(a[:a.index('TechIcon=')], b[:b.index('TechIcon=')])
        self.assertEqual(a[a.index('ResearchMeter='):], b[b.index('ResearchMeter='):])
        # and the next research makes them equal again
        self.assertEqual(old.do(('set', 1, 'cur', 2)), new.do(('set', 1, 'cur', 2)))

    def test_no_tech_at_all_is_equal_from_the_start(self):
        # a new game's first turn, one player: nothing was ever refreshed with a tech
        old, new = (Panel(s, techs=False) for s in (RELEASE, FIXED))
        for op in (('dirty',), ('popup',), ('set', 0, 'cur', 3), ('corner', NONE), ('set', 0, 'prog', 2),
                   ('corner', TECH)):
            self.assertEqual(old.do(op), new.do(op), op)

    def test_right_click_for_an_observer_at_a_city_states_turn(self):
        old, new = (Panel(s, observer=True) for s in (RELEASE, FIXED))
        for op in (('ai_turn', 1), ('ai_turn', 3)):
            old.do(op)
            new.do(op)
        a, b = old.do(('corner', TECH)), new.do(('corner', TECH))
        self.assertEqual([d[0].split('=')[0] for d in self.differing(a, b)], ['pedia'])


class TestOnTheRelease(unittest.TestCase):
    def test_only_release_5_5_1_has_the_fix(self):
        self.assertEqual([f['release'] for f in vp_own_fixes.OWN_FIXES if f['id'] == FIX_ID], ['Release-5.5.1'])

    def test_fixed_file_is_the_tables_and_the_proven_one(self):
        rows = [r for r in vp_lua_fixes.read(INST / 'vp_lua_fixes.tsv')['file'] if r.get('own') == FIX_ID]
        self.assertEqual([r['release'] for r in rows], ['Release-5.5.1'])
        row = rows[0]
        self.assertEqual(f"{row['mod']}/{row['path']}", FIX['path'])
        fixed_i = vp_lua_fixes.installed(FIXED.encode('utf-8'), 'fixed')
        self.assertEqual(hashlib.sha256(vp_lua_fixes.installed(BLOB, 'release')).hexdigest(), row['sha_installed'])
        self.assertEqual(hashlib.sha256(fixed_i).hexdigest(), row['sha_fixed'])
        self.assertEqual(len(fixed_i), row['size'])
        self.assertEqual(row['sha_fixed'], PROVEN)
        back = FIXED
        for old, new in reversed(FIX['edits']):
            self.assertEqual(back.count(new), 1)
            back = back.replace(new, old)
        self.assertEqual(back, RELEASE)           # the edits are the only change


if __name__ == '__main__':
    unittest.main()
