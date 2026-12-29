"""Changes of the patch's own making to Vox Populi's Lua files (and, since ticket 5476, one text file of the player's My
Games folder), placed by the installer like Vox Populi's own fixes (ticket 0917; the route of ticket 0638, D225;
research/03-dll-engine-boundary/upstream-lua-fixes.md section 9; 5476: research/06-tooling-and-workflows/
installer-notes.md 28.5).

Vox Populi's files are GPL-3.0 (VoxPopuliTeam/Vox-Populi, formerly LoneGazebo/Community-Patch-DLL, D378), as this
repository (D22, COMMON rule 13). Nothing here is a file of Vox Populi: each fix is a list of exact text edits, each made on the release's own
file as the release tag holds it (LF line ends; the installed form is CRLF, vp_lua_fixes.installed). The quoted Lua
lines are taken from the file named in each fix at its release tag. An edit's old text must occur exactly once in that
file, or the fix is refused (exit 4 of vp_lua_fixes.py, a Refused of build_installer.py).

    SHIPPED      the one switch (ticket 0917's NOTE: shipping a Vox Populi UI file of the patch's own making is the
                 owner's decision before the merge): False leaves every fix below out of every installer build; the
                 table rows (vp_lua_fixes.tsv) stay, so the hashes are still checked. build_installer.py
                 --no-own-vp-fixes does the same for one build.

A table row of such a fix (vp_lua_fixes.tsv) is a `file` row whose commits field is `own:<fix id>` and whose pull
requests field is `-` (several fixes of one file make one row, `own:<id>+<id>`, ticket 0981: joined());
build_installer.py makes the fixed file from the release's file in the clone with apply().
"""
from __future__ import annotations

SHIPPED = True

# EUI's unit panel (VP's EUI compatibility copy) sorts the unit list by distance to the head selected unit each time
# the selection changes. Release-5.5's comparator asks the game for both units, the head unit and four positions and two
# distances in EVERY comparison (about 5,400 game calls for 68 units); in the 64-bit patch each call crosses to the
# server (31.5 ms against 4.7 ms in stock, ticket 0904, research/08-performance/auto-cycle-pan-cost.md 4.3). The fix
# reads the head unit's plot once per sort and each unit's distance once (about 270 calls); every comparison returns
# what the release's comparator returns for the same state (a number compare, or nil when a unit or the head unit is
# missing), so the sort gives the same order.
_UNITPANEL_SORT_OLD = (
    "local function sortUnitsByDistanceToSelectedUnit( instance1, instance2 )\n"
    "\tlocal unit1 = g_activePlayer:GetUnitByID( instance1:GetVoid1() )\n"
    "\tlocal unit2 = g_activePlayer:GetUnitByID( instance2:GetVoid1() )\n"
    "\tlocal unit = UI_GetHeadSelectedUnit()\n"
    "\tif unit and unit1 and unit2 then\n"
    "\t\tlocal x = unit:GetX()\n"
    "\t\tlocal y = unit:GetY()\n"
    "\t\treturn Map_PlotDistance( x, y, unit1:GetX(), unit1:GetY() ) < Map_PlotDistance( x, y, unit2:GetX(), unit2:GetY() )\n"
    "\tend\n"
    "end\n")
_UNITPANEL_SORT_NEW = (
    "-- The unit list is sorted by distance to the head selected unit. Its plot is read once per sort and each unit's\n"
    "-- distance once (not in every comparison): the same comparisons, so the same order, with far fewer game calls.\n"
    "local g_sortX, g_sortY\t\t-- the head selected unit's plot during a sort (nil: no head selected unit)\n"
    "local g_sortDistances\t\t-- unit ID -> plot distance to it (false: no such unit), filled during a sort\n"
    "\n"
    "local function unitDistanceToSelectedUnit( unitID )\n"
    "\tlocal distance = g_sortDistances[ unitID ]\n"
    "\tif distance == nil then\n"
    "\t\tlocal unit = g_activePlayer:GetUnitByID( unitID )\n"
    "\t\tdistance = unit and Map_PlotDistance( g_sortX, g_sortY, unit:GetX(), unit:GetY() ) or false\n"
    "\t\tg_sortDistances[ unitID ] = distance\n"
    "\tend\n"
    "\treturn distance\n"
    "end\n"
    "\n"
    "local function sortUnitsByDistanceToSelectedUnit( instance1, instance2 )\n"
    "\tif g_sortX then\n"
    "\t\tlocal distance1 = unitDistanceToSelectedUnit( instance1:GetVoid1() )\n"
    "\t\tlocal distance2 = unitDistanceToSelectedUnit( instance2:GetVoid1() )\n"
    "\t\tif distance1 and distance2 then\n"
    "\t\t\treturn distance1 < distance2\n"
    "\t\tend\n"
    "\tend\n"
    "end\n")
_UNITPANEL_CALL_OLD = (
    "\t\t\tControls.UnitStack:SortChildren( sortUnitsByDistanceToSelectedUnit )\n")
_UNITPANEL_CALL_NEW = (
    "\t\t\tlocal sortUnit = UI_GetHeadSelectedUnit()\n"
    "\t\t\tg_sortX = sortUnit and sortUnit:GetX()\n"
    "\t\t\tg_sortY = sortUnit and sortUnit:GetY()\n"
    "\t\t\tg_sortDistances = {}\n"
    "\t\t\tControls.UnitStack:SortChildren( sortUnitsByDistanceToSelectedUnit )\n"
    "\t\t\tg_sortX, g_sortY, g_sortDistances = nil, nil, nil\n")

# Ticket 0918: EUI's unit panel tests every action of GameInfoActions with Game.CanHandleAction, one call an action
# (about 1,100 a selection), and in the 64-bit patch each call crosses to the server and asks the EXE four things back
# (research/08-performance/auto-cycle-pan-cost.md section 9). The DLL of the fork branch x64-0918-canhandleactions has
# Game.CanHandleActions(plot, bTestVisible [, actionIDs]), the same test for many actions in one call; the panel uses it
# when the DLL has it and keeps the release's loop otherwise (VP's own DLL, the player's 32-bit DLL), so the edits are
# harmless where the function is missing. The edits do not touch the lines of 'unitpanel-sort' and apply to the
# release's file with or without it.
_UNITPANEL_LOOP1_OLD = (
    "\t-- loop over all the game actions\n"
    "\tlocal actions = {}\n"
    "\tfor actionID = 0, #GameInfoActions do\n"
    "\t\tlocal action = GameInfoActions[ actionID ]\n"
    "\t\t-- test CanHandleAction w/ visible flag (ie COULD train if ... )\n"
    "\t\tif action.Visible and Game.CanHandleAction( actionID, plot, true ) then\n")
_UNITPANEL_LOOP1_NEW = (
    "\t-- loop over all the game actions\n"
    "\tlocal actions = {}\n"
    "\t-- Game.CanHandleActions (a DLL that has it) tests every action in one call: the same answers as\n"
    "\t-- Game.CanHandleAction for one action at a time, with far fewer game calls\n"
    "\tlocal canHandleVisible = Game.CanHandleActions and Game.CanHandleActions( plot, true )\n"
    "\tfor actionID = 0, #GameInfoActions do\n"
    "\t\tlocal action = GameInfoActions[ actionID ]\n"
    "\t\t-- test CanHandleAction w/ visible flag (ie COULD train if ... )\n"
    "\t\tif action.Visible and ( canHandleVisible and canHandleVisible[ actionID ]\n"
    "\t\t\tor not canHandleVisible and Game.CanHandleAction( actionID, plot, true ) )\n"
    "\t\tthen\n")
_UNITPANEL_LOOP2_HEAD_OLD = (
    "\tlocal numBuildActions = 0\n"
    "\t-- loop over all the unit actions\n"
    "\tfor i = 1, #actions do\n")
_UNITPANEL_LOOP2_HEAD_NEW = (
    "\tlocal numBuildActions = 0\n"
    "\t-- the shown actions tested in one call too (the list of their IDs)\n"
    "\tlocal canHandleNow\n"
    "\tif Game.CanHandleActions and #actions > 0 then\n"
    "\t\tlocal actionIDs = {}\n"
    "\t\tfor i = 1, #actions do\n"
    "\t\t\tactionIDs[ i ] = actions[ i ].ID\n"
    "\t\tend\n"
    "\t\tcanHandleNow = Game.CanHandleActions( plot, false, actionIDs )\n"
    "\tend\n"
    "\t-- loop over all the unit actions\n"
    "\tfor i = 1, #actions do\n")
_UNITPANEL_LOOP2_TEST_OLD = (
    "\t\t-- test w/o visible flag (ie can train right now)\n"
    "\t\tif not Game.CanHandleAction( action.ID, plot, false ) then\n")
_UNITPANEL_LOOP2_TEST_NEW = (
    "\t\t-- test w/o visible flag (ie can train right now)\n"
    "\t\tif not ( canHandleNow and canHandleNow[ action.ID ]\n"
    "\t\t\tor not canHandleNow and Game.CanHandleAction( action.ID, plot, false ) )\n"
    "\t\tthen\n")

# Ticket 5158 (D185): EUI's own copy in the game folder (Assets\DLC\UI_bc1, what the front end runs before any mod is
# active) reads the first row of its file-level prepared traits query and never steps the statement to its end. After
# SET UP GAME the statement keeps a cursor and a read transaction open on the game database; at the next mod change the
# EXE's core-database reload frees the pages under that cursor and then walks it: an access violation in the game's
# database DLL (research/06-tooling-and-workflows/known-crash-causes.md, ticket 5158). Upstream #13467 made this exact
# change in VP's EUI compatibility copy ((3a) VP - EUI Compatibility Files/LUA/PopulateUniques.lua) but not in UI_bc1;
# the same loop and comment are used here. The query has LIMIT 1, so the loop runs once and the next step ends it.
_EUI_TRAITS_OLD = (
    "\t\ttrait = g_traitsQuery( civ.LeaderType )();\n")
_EUI_TRAITS_NEW = (
    "\t\t-- Step to the end so the statement closes; an open one blocks database rebuilds.\n"
    "\t\tfor row in g_traitsQuery( civ.LeaderType ) do\n"
    "\t\t\ttrait = row;\n"
    "\t\tend\n")

# Ticket 5415: Community Patch's research panel refreshes itself at every SerialEventGameDataDirty, also while it is
# hidden (ticket 5034 measured it: research/03-dll-engine-boundary/ui-lua-lock-holds.md 7.3). The fix is the form ticket
# 0750 proved equal live (7.6): the refresh body is renamed, and a new OnTechPanelUpdated, which every caller of the
# release's file reaches, only marks a refresh pending while the panel is hidden; the show-hide handler, which the game
# runs inside SetHide and so before the next frame is drawn, then refreshes once. The fixed file is 0750's candidate.
_TECHPANEL_BODY_OLD = (
    "local function OnTechPanelUpdated()\n"
    "\t-- Empty the UI when there's no active player")
_TECHPANEL_BODY_NEW = (
    "local function RefreshTechPanel()\n"
    "\t-- Empty the UI when there's no active player")
_TECHPANEL_LISTEN_OLD = (
    "Events.SerialEventGameDataDirty.Add(OnTechPanelUpdated);\n")
_TECHPANEL_LISTEN_NEW = (
    "-- No refresh while the panel is hidden: mark it pending and refresh once when the panel is shown.\n"
    "local bRefreshPending = false;\n"
    "local function OnTechPanelUpdated()\n"
    "\tif ContextPtr:IsHidden() then\n"
    "\t\tbRefreshPending = true;\n"
    "\t\treturn;\n"
    "\tend\n"
    "\tRefreshTechPanel();\n"
    "end\n"
    "\n"
    "ContextPtr:SetShowHideHandler(function (bIsHide)\n"
    "\tif not bIsHide and bRefreshPending then\n"
    "\t\tbRefreshPending = false;\n"
    "\t\tRefreshTechPanel();\n"
    "\tend\n"
    "end);\n"
    "\n"
    "Events.SerialEventGameDataDirty.Add(OnTechPanelUpdated);\n")

# Ticket 5476 (D411, VP64 only): EUI's interface option Highlight Building Bonuses is on unless the player turned it
# off, and its tooltip loses the red crash warning (the crash was the stock 32-bit game's: research/06-tooling-and-
# workflows/installer-notes.md 28.2). The option is read in two places: VP's EUI compatibility CityView.lua (the value the
# City View's building hover uses, read once when the City View loads) and EUI's OptionsMenu.lua in the game folder (the
# box shown); both read an unset key as on ('~= 0', the form of EUI's own default-on boxes AutoClose, CityAdvisor,
# CityRibbon). EUI's OK saves every box, so a player who ever pressed OK has 0 stored: the owner's 'once at install'
# (MC #40352) switches a stored 0 on ONCE per profile: whichever of the two files runs first with the mark key
# VP64HighlightBuildingBonusesOnce unset sets the option to 1 where 0 is stored, then sets the mark; once the mark is
# set nothing is switched again (a later off is kept, also over a removal and a reinstall). Removal puts VP's files
# back by hash and leaves both stored values as they are.
_HBB_MARK = (
    "if {o}.GetValue( \"VP64HighlightBuildingBonusesOnce\" ) ~= 1 then\n"
    "\tif {o}.GetValue( \"HighlightBuildingBonuses\" ) == 0 then\n"
    "\t\t{o}.SetValue( \"HighlightBuildingBonuses\", 1 )\n"
    "\tend\n"
    "\t{o}.SetValue( \"VP64HighlightBuildingBonusesOnce\", 1 )\n"
    "end\n")
_HBB_COMMENT = (
    "-- VP64: Highlight Building Bonuses is on unless the player turned it off (a stored 0). A 0 stored before VP64\n"
    "-- (OK in the options saves every box) is switched on once; the mark key keeps any later choice.\n")
_HBB_CITYVIEW_OLD = (
    "local g_isHighlightBuildingBonuses = g_options.GetValue( \"HighlightBuildingBonuses\" ) == 1\n")
_HBB_CITYVIEW_NEW = (
    _HBB_COMMENT + _HBB_MARK.format(o='g_options')
    + "local g_isHighlightBuildingBonuses = g_options.GetValue( \"HighlightBuildingBonuses\" ) ~= 0\n")
_HBB_OPTIONS_OPEN_OLD = (
    "local EUI_options = Modding.OpenUserData( \"Enhanced User Interface Options\", 1);\n")
_HBB_OPTIONS_OPEN_NEW = (
    _HBB_OPTIONS_OPEN_OLD + _HBB_COMMENT + _HBB_MARK.format(o='EUI_options'))
_HBB_OPTIONS_BOX_OLD = (
    "\tControls.HighlightBuildingBonusesCheckbox:SetCheck( EUI_options.GetValue( \"HighlightBuildingBonuses\" ) == 1 )\n")
_HBB_OPTIONS_BOX_NEW = (
    "\tControls.HighlightBuildingBonusesCheckbox:SetCheck( EUI_options.GetValue( \"HighlightBuildingBonuses\" ) ~= 0 )\n")
_HBB_TIP_OLD = (
    "[COLOR_NEGATIVE_TEXT](Requires reload to take effect. May cause crashes for some players when hovering over "
    "buildings in the City Screen.)[ENDCOLOR]")
_HBB_TIP_NEW = "[COLOR_NEGATIVE_TEXT](Requires reload to take effect.)[ENDCOLOR]"

# Ticket 6022: upstream pull request #13932 by JohnsterID (head 9b440e8fc3, open on 2026-12-23), its whole change: EUI's
# city screen took building 0 for "no building" in two places, and building 0 is the Courthouse; "no building" is -1 in
# both. An own fix and not a row of vp_lua_fixes.FIXES, because the file already carries 5476's change and a file has one
# row. #13932's base has the same CityView.lua as Release-5.5.1, so these edits alone make the pull request's own file
# (test_vp_own_fixes_courthouse.py checks its SHA-256).
_COURTHOUSE_HIDE_OLD = "elseif wParam == Keys.H and g_HoverBuildingID > 0 then\n"
_COURTHOUSE_HIDE_NEW = "elseif wParam == Keys.H and g_HoverBuildingID >= 0 then\n"
_COURTHOUSE_SELL_OLD = "if cityID and buildingID and buildingID > 0 and GetSelectedModifiableCity() then\n"
_COURTHOUSE_SELL_NEW = "if cityID and buildingID and buildingID >= 0 and GetSelectedModifiableCity() then\n"

# Ticket 5496: upstream #13689 (JohnsterID, merged 2026-12-11 as 3d60b6dcc): EUI's unit flags keep the unit object they
# were made for, and some unit events still arrive after the game has deleted the unit, before SerialEventUnitDestroyed
# removes its flag; the flag handlers then stop with a Lua error. The edits are the pull request's four changes, the
# same lines on Release-5.5.1's file (which differs from the pull request's base elsewhere: the sleep icons). NOT
# shipped: the guard is unit:IsNone(), and the DLL of Release-5.5.1 and of the x64 pin reads Lua stack index 0 there
# (GetInstance(L, false), idx 0 with errors raised; upstream master has GetInstance(L, 1, false) since #13776), so on
# those DLLs the guard raises or answers for whatever lies above the arguments (research/06-tooling-and-workflows/
# installer-notes.md section 30). Ship it ('shipped' True) only with a pin whose Unit.IsNone reads its argument.
# Ticket 5498: the installer picks own fixes by VP release only and does not check the packaged DLL's commit, so the
# flip ('shipped' True, the table row by vp_lua_fixes.py, TestNotShipped turned round) goes into the SAME commit that
# moves the VP 5.5.1 x64 pin onto a commit holding VP64 branch task-5498-isnone-551's IsNone fix (MC, 2026-12-11).
_UNITFLAGS_FINISH_OLD = (
    "\t-- DebugFlag( flag, \"FinishMove\" ) end\n"
    "\t-- Have we changed carrier ?\n"
    "\tlocal unit = flag.m_Unit\n")
_UNITFLAGS_FINISH_NEW = (
    "\t-- DebugFlag( flag, \"FinishMove\" ) end\n"
    "\tlocal unit = flag.m_Unit\n"
    "\t-- The unit can be gone already: events for it can still arrive before SerialEventUnitDestroyed removes its flag\n"
    "\tif unit:IsNone() or unit:IsDead() then\n"
    "\t\treturn\n"
    "\tend\n"
    "\t-- Have we changed carrier ?\n")
_UNITFLAGS_CARRIER_OLD = (
    "\tif flag.m_TransportUnit ~= transportUnit then\n"
    "\t\tif flag.m_TransportUnit then\n")
_UNITFLAGS_CARRIER_NEW = (
    "\tif flag.m_TransportUnit ~= transportUnit then\n"
    "\t\t-- An upgrade moves the cargo to the new unit and deletes the old carrier before SerialEventUnitDestroyed "
    "removes its flag\n"
    "\t\tif flag.m_TransportUnit and not flag.m_TransportUnit:IsNone() then\n")
_UNITFLAGS_TYPE_OLD = (
    "\t-- DebugFlag( flag, \"UpdateFlagType\" ) end\n"
    "\n"
    "\tlocal unit = flag.m_Unit\n"
    "\tlocal textureName, maskName\n")
_UNITFLAGS_TYPE_NEW = (
    "\t-- DebugFlag( flag, \"UpdateFlagType\" ) end\n"
    "\n"
    "\tlocal unit = flag.m_Unit\n"
    "\tif unit:IsNone() or unit:IsDead() then\n"
    "\t\treturn\n"
    "\tend\n"
    "\tlocal textureName, maskName\n")
_UNITFLAGS_POSITION_OLD = (
    "\t\t\tlocal targetPlot = flag.m_Unit:GetPlot()\n"
    "\t\t\tif targetPlot ~= plot then\n")
_UNITFLAGS_POSITION_NEW = (
    "\t\t\tlocal unit = flag.m_Unit\n"
    "\t\t\tif not unit:IsNone() and not unit:IsDead() and unit:GetPlot() ~= plot then\n")

# Ticket 5644 (epic 5628 child C12, D420; row P2 of research/08-performance/multithreaded-ai-port.md 4.3): the same bug
# as 5496's, fixed another way, by OberjarlMagnus (the third-party "VP64 Multithreaded AI" build's source,
# package/.../UnitFlagManager.lua and PlotHelpManager.lua, taken over unchanged; research/08-performance/mt-ai-c12.md).
# EUI's unit flags no longer keep unit objects (flag.m_Unit, flag.m_TransportUnit): each handler looks its unit up by
# owner and ID when the event arrives (flag.m_Player:GetUnitByID( flag.m_UnitID ), nil for a unit already gone) and the
# carrier is kept as owner and ID (m_CarrierOwner, m_CarrierID). So no method is called on a deleted unit, on ANY DLL:
# unlike 5496's unit:IsNone() guard it needs no DLL fix, and it stays right on Vox Populi's own 32-bit DLL after
# "Remove 64bit patch" (the placed file stays, upstream-lua-fixes.md 9.2). It also renames the undefined `oldCarrier`
# of the airbase branch of UpdatePlotFlags to `carrier` (that branch is never reached: an airbase flag never has a
# carrier). The two unit-flag fixes change the same lines: at most one of them can ship (joined(), apply() refuses).
# NOT shipped (D420: off until the owner's OK; a bug fix may default on only with it, D169-D173): 'shipped' False is
# its key, as for 5496 (a key of VP64Options.ini cannot act on a file placed at install time: options-file.md 10.2 R13).
_UNITFLAGS_BYID_PARENT_OLD = '\telseif flag.m_TransportUnit or flag.m_IsAirCraft then\n'
_UNITFLAGS_BYID_PARENT_NEW = '\telseif flag.m_CarrierOwner or flag.m_IsAirCraft then\n'
_UNITFLAGS_BYID_AIRBASE_OLD = (
    "\t\tif flag.m_TransportUnit then\n"
    "\t\t\tlocal carrier = g_UnitFlags[ flag.m_TransportUnit:GetOwner() ][ flag.m_TransportUnit:GetID() ]\n"
    "\t\t\tif carrier then\n"
    "\t\t\t\toldCarrier.CargoBG:SetHide( true )\n")
_UNITFLAGS_BYID_AIRBASE_NEW = (
    "\t\tif flag.m_CarrierOwner then\n"
    "\t\t\tlocal carrier = g_UnitFlags[ flag.m_CarrierOwner ][ flag.m_CarrierID ]\n"
    "\t\t\tif carrier then\n"
    "\t\t\t\tcarrier.CargoBG:SetHide( true )\n")
_UNITFLAGS_BYID_FINISH_OLD = (
    "\t-- Have we changed carrier ?\n"
    "\tlocal unit = flag.m_Unit\n"
    "\tlocal transportUnit = unit:GetTransportUnit()\n"
    "\tif flag.m_TransportUnit ~= transportUnit then\n"
    "\t\tif flag.m_TransportUnit then\n"
    "\t\t\tlocal oldCarrier = g_UnitFlags[ flag.m_TransportUnit:GetOwner() ][ flag.m_TransportUnit:GetID() ]\n"
    "\t\t\tif oldCarrier then\n"
    "\t\t\t\tlocal cargo = oldCarrier.m_Unit:GetCargo()\n"
    "\t\t\t\toldCarrier.CargoBG:SetHide( cargo < 1 )\n"
    "\t\t\t\toldCarrier.Cargo:SetText( cargo )\n"
    "\t\t\tend\n"
    "\t\tend\n"
    "\t\tflag.m_TransportUnit = transportUnit\n"
    "\t\tif transportUnit then\n"
    "\t\t\tlocal newCarrier = g_UnitFlags[ transportUnit:GetOwner() ][ transportUnit:GetID() ]\n")
_UNITFLAGS_BYID_FINISH_NEW = (
    "\t-- Have we changed carrier ?\n"
    "\t-- A movement event can outlive the unit. Resolve the owner and full ID at delivery.\n"
    "\tlocal unit = flag.m_Player:GetUnitByID( flag.m_UnitID )\n"
    "\tif not unit then return end\n"
    "\tlocal transportUnit = unit:GetTransportUnit()\n"
    "\tlocal owner = transportUnit and transportUnit:GetOwner()\n"
    "\tlocal id = transportUnit and transportUnit:GetID()\n"
    "\tif flag.m_CarrierOwner ~= owner or flag.m_CarrierID ~= id then\n"
    "\t\tif flag.m_CarrierOwner then\n"
    "\t\t\tlocal oldCarrier = g_UnitFlags[ flag.m_CarrierOwner ][ flag.m_CarrierID ]\n"
    "\t\t\tlocal previous = oldCarrier and oldCarrier.m_Player:GetUnitByID( flag.m_CarrierID )\n"
    "\t\t\tif previous then\n"
    "\t\t\t\tlocal cargo = previous:GetCargo()\n"
    "\t\t\t\toldCarrier.CargoBG:SetHide( cargo < 1 )\n"
    "\t\t\t\toldCarrier.Cargo:SetText( cargo )\n"
    "\t\t\tend\n"
    "\t\tend\n"
    "\t\tflag.m_CarrierOwner, flag.m_CarrierID = owner, id\n"
    "\t\tif transportUnit then\n"
    "\t\t\tlocal newCarrier = g_UnitFlags[ flag.m_CarrierOwner ][ flag.m_CarrierID ]\n")
_UNITFLAGS_BYID_TYPE_OLD = (
    "\n"
    "\tlocal unit = flag.m_Unit\n"
    "\tlocal textureName, maskName\n")
_UNITFLAGS_BYID_TYPE_NEW = (
    "\n"
    "\tlocal unit = flag.m_Player:GetUnitByID( flag.m_UnitID )\n"
    "\tif not unit then return end\n"
    "\tlocal textureName, maskName\n")
_UNITFLAGS_BYID_CREATE1_OLD = '\t\tflag.m_TransportUnit = nil\n'
_UNITFLAGS_BYID_CREATE1_NEW = '\t\tflag.m_CarrierOwner, flag.m_CarrierID = nil, nil\n'
_UNITFLAGS_BYID_CREATE2_OLD = (
    "\t\tflag.m_PlayerID = playerID\n"
    "\t\tflag.m_Unit = unit\n"
    "\t\tflag.m_UnitID = unitID\n")
_UNITFLAGS_BYID_CREATE2_NEW = (
    "\t\tflag.m_PlayerID = playerID\n"
    "\t\tflag.m_UnitID = unitID\n")
_UNITFLAGS_BYID_POSITION_OLD = (
    "\t\tif plot then\n"
    "\t\t\tif UnitMoving( playerID, unitID ) then\n"
    "\t\t\t\tflag.m_Plot = nil\n"
    "\t\t\tend\n"
    "\t\t\tlocal targetPlot = flag.m_Unit:GetPlot()\n")
_UNITFLAGS_BYID_POSITION_NEW = (
    "\t\tif plot then\n"
    "\t\t\tlocal unit = flag.m_Player:GetUnitByID( unitID )\n"
    "\t\t\tif not unit then return end\n"
    "\t\t\tif UnitMoving( playerID, unitID ) then\n"
    "\t\t\t\tflag.m_Plot = nil\n"
    "\t\t\tend\n"
    "\t\t\tlocal targetPlot = unit:GetPlot()\n")
# The same author's change of EUI's PlotHelpManager.lua (row P2's second file): a build without an improvement (a road,
# a route, removing a feature) is looked up as GameInfo.Improvements[-1] in the release, which finds no row; the change
# skips the lookup. The result is the same (nil) [C: Lua]; one table lookup fewer per such build in the plot tooltip.
_PLOTHELP_IMPROVEMENT_OLD = (
    "\t\t\t\tlocal buildImprovement = GameInfo.Improvements[ buildImprovementType or -1 ]\n")
_PLOTHELP_IMPROVEMENT_NEW = (
    "\t\t\t\tlocal buildImprovement = buildImprovementType and GameInfo.Improvements[ buildImprovementType ]\n")

# Ticket 5767 (fork #112's second part): after a change of the active player (observer mode, the AI takeover key, the
# next-player key, hot seat) two parts of the interface stayed wrong until a save was loaded (research/05-graphics-
# composition/extras.md X4d.2; upstream-lua-fixes.md section 23).
# (1) The resource icons over the map. The game's own ResourceIconManager.lua (Assets/UI/InGame, not a file of Vox
# Populi, so nothing of it is changed, quoted or shipped, D83) keeps one list per player that is filled only while that
# player is seated. Vox Populi's YieldIconManager.lua, which stands beside it in every form and hears of the change too,
# raises the game's own two icon events for the new player: "created" for each plot its TEAM has revealed and whose
# resource that team can identify (a city hides its plot's resource, as in the DLL's CvPlot::updateLayout), "destroyed"
# for a plot that had an icon in this session and may not show one now (hot seat: a resource only the other player's
# technology shows; an antiquity site dug up since). The game's file draws and keeps them as it does for its own events.
# Getters and interface events only: no game state, no random number, no network message.
_SEAT_ICONS_OLD = (
    "\tRecycleAll()\n"
    "\tUI.RefreshYieldVisibleMode()\n"
    "end)\n")
_SEAT_ICONS_NEW = (
    _SEAT_ICONS_OLD
    + "\n"
    "-- VP64: the resource icons of a newly seated player. The game's resource icons come from a list per player that is\n"
    "-- filled only while that player is seated, so after a change of the active player (observer mode, AI takeover, hot\n"
    "-- seat) icons were missing until a load. Raise the game's own icon events for what the new player's team has\n"
    "-- revealed and can identify, and for the icons it must not see (any more). Reads the game, changes nothing in it.\n"
    "local resource_icon_plots = {} --[[@type table<integer, true>]]\n"
    "\n"
    "CivEvents.SerialEventRawResourceIconCreated.Add(function(hex_x, hex_y)\n"
    "\tlocal gx, gy = civ_to_grid_from_hex(hex_x, hex_y)\n"
    "\tresource_icon_plots[gx + gy * WORLD_GW] = true\n"
    "end)\n"
    "\n"
    "CivEvents.GameplaySetActivePlayer.Add(function()\n"
    "\tlocal team = civ_game_get_active_team()\n"
    "\tif team < 0 then return end\n"
    "\n"
    "\tfor idx = 0, Map.GetNumPlots() - 1 do\n"
    "\t\tlocal plot = civ_map_get_plot_by_index(idx)\n"
    "\t\tlocal resource = plot:GetResourceType(team)\n"
    "\t\tlocal is_shown = resource >= 0 and plot:IsRevealed(team, false) and not plot:IsCity()\n"
    "\n"
    "\t\tif is_shown or resource_icon_plots[idx] then\n"
    "\t\t\tlocal hex = ToHexFromGrid({ x = plot:GetX(), y = plot:GetY() })\n"
    "\n"
    "\t\t\tif is_shown then\n"
    "\t\t\t\tCivEvents.SerialEventRawResourceIconCreated(hex.x, hex.y, plot:GetRevealedImprovementType(team, false), resource)\n"
    "\t\t\telse\n"
    "\t\t\t\tCivEvents.SerialEventRawResourceIconDestroyed(hex.x, hex.y)\n"
    "\t\t\tend\n"
    "\t\tend\n"
    "\tend\n"
    "end)\n")
# (2) EUI's grid of unit types (lower left): its handler of the change builds the grid anew only when the option to hide
# it has changed, so the old player's units and counts stayed. The handler forgets the option's last value first, so
# UpdateOptions builds the grid for the new player (or keeps it hidden, as the option says). A player without units (an
# observer) then has an empty grid, where the release's column count is 0 / 0: one column there, the same for any other.
_SEAT_GRID_OLD = (
    "\tg_ActivePlayerUnitTypes = g_AllPlayerOptions.UnitTypes[ g_activePlayerID ] or {}\n")
_SEAT_GRID_NEW = (
    _SEAT_GRID_OLD
    + "\tg_isHideUnitTypes = nil -- VP64: UpdateOptions builds the unit types for the new player\n")
_SEAT_GRID_WRAP_OLD = (
    "\t\t\tlocal n = Controls.UnitTypesStack:GetNumChildren()\n")
_SEAT_GRID_WRAP_NEW = (
    "\t\t\tlocal n = math_max( Controls.UnitTypesStack:GetNumChildren(), 1 ) -- VP64: no units: one column, not 0 / 0\n")

# The files of the game install that an own fix may change (ticket 5158; the MC's narrow exception to #9044 (2), #28561:
# exactly these files, only on Vox Populi's shipped hash, backed up and put back by hash; ticket 5476 widens it by EUI's
# OptionsMenu.lua, D411). The row's mod folder is the path's first part (UI_bc1); the installer puts the file under
# <game folder>\Assets\DLC (Vox Populi's installer puts EUI there in both forms), not under MODS, and install.iss refuses
# any other game-folder row.
GAME_FILES = ('UI_bc1/GameSetup/PopulateUniques.lua', 'UI_bc1/Options/OptionsMenu.lua')
GAME_FOLDERS = tuple(sorted({p.split('/', 1)[0] for p in GAME_FILES}))
# Ticket 5476 (D411; the MC's route: a new kind of own-fix entry): the files of the player's My Games folder that an
# own fix may change. Vox Populi's installer puts its 'VPUI Text' files into <My Games>\Text in both forms; the row's
# mod folder is 'VPUI Text', install.iss places the file under <My Games>\Text, only on Vox Populi's hash, backed up and
# put back by hash on removal, and refuses any other such row. Vox Populi's .gitattributes has `*.xml eol=crlf`, so the
# installed form is CRLF as for the Lua files (c5h-551-a, -b, -mpk: equal by SHA-256, 2026-12-11).
MYGAMES_TEXT = 'VPUI Text'
MYGAMES_FILES = ('VPUI Text/VPUI_tips_en_us.xml',)

OWN_FIXES = [
    {
        'id': 'unitpanel-sort',
        'ticket': '0917',
        'release': 'Release-5.5',
        'path': '(3a) VP - EUI Compatibility Files/LUA/UnitPanel.lua',
        'what': "EUI's unit panel sorts the unit list with each unit's distance computed once (the same order; about "
                "5,400 game calls a selection down to about 270)",
        # the installer's words for it (a player reads them on the checks page, the ready page and in the notice)
        'label': "the unit panel's list of units sorted the same way with far fewer game calls",
        'edits': [(_UNITPANEL_SORT_OLD, _UNITPANEL_SORT_NEW), (_UNITPANEL_CALL_OLD, _UNITPANEL_CALL_NEW)],
    },
    {
        # Ticket 0918, shipped by ticket 0981 (D341, beta 6) with the DLL pins that carry Game.CanHandleActions
        # (x64 126d6de1a, i0 77812123a). The installer replaces a file by one row, so its edits and 'unitpanel-sort''s
        # make one row of the file: for_release() joins them as 'unitpanel-sort+unitpanel-actions' (JOIN).
        'id': 'unitpanel-actions',
        'ticket': '0918',
        'release': 'Release-5.5',
        'path': '(3a) VP - EUI Compatibility Files/LUA/UnitPanel.lua',
        'what': "EUI's unit panel tests its actions with Game.CanHandleActions, one call for all, when the DLL has it "
                "(the same answers; about 1,100 game calls a selection down to 2)",
        'label': "the unit panel's actions tested the same way with far fewer game calls",
        'edits': [(_UNITPANEL_LOOP1_OLD, _UNITPANEL_LOOP1_NEW), (_UNITPANEL_LOOP2_HEAD_OLD, _UNITPANEL_LOOP2_HEAD_NEW),
                  (_UNITPANEL_LOOP2_TEST_OLD, _UNITPANEL_LOOP2_TEST_NEW)],
    },
    {
        # Ticket 5158: a crash fix; the file is in the game folder (GAME_FOLDERS), not in a mod folder
        'id': 'eui-traits-query',
        'ticket': '5158',
        'release': 'Release-5.5',
        'path': 'UI_bc1/GameSetup/PopulateUniques.lua',
        'what': "EUI's game set-up screen steps its leader-trait query to the end (as Vox Populi's EUI compatibility "
                "copy does since #13467), so no database statement stays open into the next change of mods",
        'label': "EUI's game set-up screen no longer leaves a database query open (a crash at the next change of mods)",
        'edits': [(_EUI_TRAITS_OLD, _EUI_TRAITS_NEW)],
    },
]
# the same fix for Release-5.4.8's copy of the file (the installer of a 5.4.8 beta, D355), when that file has the line
OWN_FIXES.append(dict(OWN_FIXES[-1], release='Release-5.4.8'))
# Ticket 5384 (D396, beta 8 for VP 5.5.1 only): the three 5.5 fixes for Release-5.5.1, whose (3a) LUA/UnitPanel.lua and
# UI_bc1/GameSetup/PopulateUniques.lua are the same files as 5.5's (GitHub compare Release-5.5...Release-5.5.1 changes
# neither; apply() refuses an edit whose old text is not found exactly once, so a changed file would stop the table)
OWN_FIXES += [dict(f, release='Release-5.5.1') for f in OWN_FIXES if f['release'] == 'Release-5.5']
# Ticket 5415: for Release-5.5.1 only (D407: later installers are for VP 5.5.1 only), so it stands after the copies above
OWN_FIXES.append({
    'id': 'techpanel-hidden',
    'ticket': '5415',
    'release': 'Release-5.5.1',
    'path': '(1) Community Patch/Core Files/Overrides/TechPanel.lua',
    'what': "the research panel is not refreshed while it is hidden; showing it refreshes it once (the same panel "
            "whenever it is shown)",
    'label': "the research panel refreshed when it is shown, not while it is hidden",
    'edits': [(_TECHPANEL_BODY_OLD, _TECHPANEL_BODY_NEW), (_TECHPANEL_LISTEN_OLD, _TECHPANEL_LISTEN_NEW)],
})
# Ticket 5476 (D411): Release-5.5.1 only. Release-5.4.8's CityView.lua is another file and carries upstream #13539's
# row, so 5.4.8 gets none of the three (a box shown on while the City View reads it as off would disagree; D410: 5.4.8
# gets crash fixes only, MC #40352).
OWN_FIXES += [
    {
        'id': 'highlight-bonuses-cityview',
        'ticket': '5476',
        'changes_game': True,   # what the game shows changes (an option's default): the notice does not say otherwise
        'release': 'Release-5.5.1',
        'path': '(3a) VP - EUI Compatibility Files/LUA/CityView.lua',
        'what': "the City View uses Highlight Building Bonuses unless the player turned it off (on by default; a 0 "
                "stored before is switched on once)",
        'label': "Highlight Building Bonuses on by default in the City View",
        'edits': [(_HBB_CITYVIEW_OLD, _HBB_CITYVIEW_NEW)],
    },
    {
        'id': 'highlight-bonuses-options',
        'ticket': '5476',
        'changes_game': True,
        'release': 'Release-5.5.1',
        'path': 'UI_bc1/Options/OptionsMenu.lua',
        'what': "EUI's options show Highlight Building Bonuses ticked unless the player turned it off (a 0 stored "
                "before is switched on once)",
        'label': "Highlight Building Bonuses shown on by default in the options",
        'edits': [(_HBB_OPTIONS_OPEN_OLD, _HBB_OPTIONS_OPEN_NEW), (_HBB_OPTIONS_BOX_OLD, _HBB_OPTIONS_BOX_NEW)],
    },
    {
        'id': 'highlight-bonuses-text',
        'ticket': '5476',
        'changes_game': True,
        'release': 'Release-5.5.1',
        'path': 'VPUI Text/VPUI_tips_en_us.xml',
        'what': "the tooltip of Highlight Building Bonuses without the crash warning (the crash was the 32-bit game's)",
        'label': "the tooltip of Highlight Building Bonuses without its crash warning",
        'edits': [(_HBB_TIP_OLD, _HBB_TIP_NEW)],
    },
]
# Ticket 5767: Release-5.5.1 only (D407; D410: no crash fix, so not for 5.4.8). 'seat-unit-grid' joins the two UnitPanel.lua
# fixes in one row (JOIN).
OWN_FIXES += [
    {
        'id': 'seat-resource-icons',
        'ticket': '5767',
        'changes_game': True,   # the interface shows other icons after a change of the player
        'release': 'Release-5.5.1',
        'path': '(1) Community Patch/Core Files/Overrides/YieldIconManager.lua',
        'what': "after a change of the player at the screen (observer mode, AI takeover, hot seat) the map shows the "
                "resource icons of the new player at once, not only after a load",
        'label': "the resource icons of the new player after observer mode, AI takeover or a hot-seat hand-over",
        'edits': [(_SEAT_ICONS_OLD, _SEAT_ICONS_NEW)],
    },
    {
        'id': 'seat-unit-grid',
        'ticket': '5767',
        'changes_game': True,
        'release': 'Release-5.5.1',
        'path': '(3a) VP - EUI Compatibility Files/LUA/UnitPanel.lua',
        'what': "EUI's grid of unit types shows the new player's units after a change of the player at the screen",
        'label': "the unit panel's grid of unit types showing the new player's units then",
        'edits': [(_SEAT_GRID_OLD, _SEAT_GRID_NEW), (_SEAT_GRID_WRAP_OLD, _SEAT_GRID_WRAP_NEW)],
    },
]
# Ticket 6022: Release-5.5.1 only (D410: no crash fix, so not for 5.4.8). Joins 5476's CityView.lua fix in one row (JOIN).
# 'author': whose change it is; 'what' names them for the notice
OWN_FIXES.append({
    'id': 'eui-courthouse',
    'ticket': '6022',
    'changes_game': True,
    'author': 'JohnsterID',
    'release': 'Release-5.5.1',
    'path': '(3a) VP - EUI Compatibility Files/LUA/CityView.lua',
    'what': "the Courthouse can be sold in the City View and hidden from its production list like any other building "
            "(the change of Vox Populi's pull request #13932 by JohnsterID)",
    'label': "the Courthouse sold and hidden like any other building in EUI's City View",
    'edits': [(_COURTHOUSE_HIDE_OLD, _COURTHOUSE_HIDE_NEW), (_COURTHOUSE_SELL_OLD, _COURTHOUSE_SELL_NEW)],
})
# Ticket 5496: Release-5.5.1 only, not shipped (see _UNITFLAGS_FINISH_OLD's comment); D410: not for 5.4.8 (no crash fix)
OWN_FIXES.append({
    'id': 'eui-unitflags-gone',
    'ticket': '5496',
    'shipped': False,
    'release': 'Release-5.5.1',
    'path': '(3a) VP - EUI Compatibility Files/LUA/UnitFlagManager.lua',
    'what': "EUI's unit flags skip their updates for a unit that is already gone (as upstream #13689 does), instead of "
            "stopping with a Lua error",
    'label': "EUI's unit flags no longer stop with an error for a unit that is already gone",
    'edits': [(_UNITFLAGS_FINISH_OLD, _UNITFLAGS_FINISH_NEW), (_UNITFLAGS_CARRIER_OLD, _UNITFLAGS_CARRIER_NEW),
              (_UNITFLAGS_TYPE_OLD, _UNITFLAGS_TYPE_NEW), (_UNITFLAGS_POSITION_OLD, _UNITFLAGS_POSITION_NEW)],
})
# Ticket 5644 (D420): Release-5.5.1 only, not shipped (see _UNITFLAGS_BYID_PARENT_OLD's comment); 'author' names whose
# code it is (the notice must name them if it ships)
OWN_FIXES += [
    {
        'id': 'eui-unitflags-byid',
        'ticket': '5644',
        'shipped': False,
        'author': 'OberjarlMagnus',
        'release': 'Release-5.5.1',
        'path': '(3a) VP - EUI Compatibility Files/LUA/UnitFlagManager.lua',
        'what': "EUI's unit flags look their unit up by owner and ID when an event arrives instead of keeping the unit "
                "object, so no flag update calls a unit that is already gone (a Lua error, a read of a freed unit in "
                "the 32-bit game)",
        'label': "EUI's unit flags no longer call units that are already gone",
        'edits': [(_UNITFLAGS_BYID_PARENT_OLD, _UNITFLAGS_BYID_PARENT_NEW),
                  (_UNITFLAGS_BYID_AIRBASE_OLD, _UNITFLAGS_BYID_AIRBASE_NEW),
                  (_UNITFLAGS_BYID_FINISH_OLD, _UNITFLAGS_BYID_FINISH_NEW),
                  (_UNITFLAGS_BYID_TYPE_OLD, _UNITFLAGS_BYID_TYPE_NEW),
                  (_UNITFLAGS_BYID_CREATE1_OLD, _UNITFLAGS_BYID_CREATE1_NEW),
                  (_UNITFLAGS_BYID_CREATE2_OLD, _UNITFLAGS_BYID_CREATE2_NEW),
                  (_UNITFLAGS_BYID_POSITION_OLD, _UNITFLAGS_BYID_POSITION_NEW)],
    },
    {
        'id': 'eui-plothelp-improvement',
        'ticket': '5644',
        'shipped': False,
        'author': 'OberjarlMagnus',
        'release': 'Release-5.5.1',
        'path': '(3a) VP - EUI Compatibility Files/LUA/PlotHelpManager.lua',
        'what': "EUI's plot tooltip skips the improvement lookup of a build that makes no improvement (the same "
                "tooltip)",
        'label': "EUI's plot tooltip without a lookup for builds that make no improvement",
        'edits': [(_PLOTHELP_IMPROVEMENT_OLD, _PLOTHELP_IMPROVEMENT_NEW)],
    },
]


class EditRefused(Exception):
    pass


def apply(fix: dict, blob: bytes) -> bytes:
    """The release's file (LF form, as the tag holds it) with the fix's edits made; EditRefused when an old text does
    not occur exactly once (the release's file is not the one the fix was written for)."""
    if b'\r' in blob:
        raise EditRefused(f"{fix['release']}:{fix['path']} holds a CR: the edits are made on the LF form")
    text = blob.decode('utf-8')
    for i, (old, new) in enumerate(fix['edits']):
        n = text.count(old)
        if n != 1:
            raise EditRefused(f"{fix['release']}:{fix['path']}: edit {i + 1} of {fix['id']} finds its text {n} times "
                              "(not exactly once)")
        text = text.replace(old, new)
    return text.encode('utf-8')


JOIN = '+'   # ticket 0981: the id of several fixes of one file joined into one table row, in OWN_FIXES order


def joined(fixes) -> dict:
    """Ticket 0981: several fixes of one file as one fix (the installer replaces a file by one row): the edits of each
    in turn, so the first fix's edits are made first. Each fix's old texts must still occur once after the earlier
    fixes' edits (apply() refuses otherwise)."""
    fixes = list(fixes)
    if len(fixes) == 1:
        return fixes[0]
    if not fixes or len({(f['release'], f['path']) for f in fixes}) != 1:
        raise ValueError('only fixes of one file of one release are joined: '
                         + ', '.join(f"{f['id']} ({f['release']}:{f['path']})" for f in fixes))
    return {'id': JOIN.join(f['id'] for f in fixes),
            'ticket': ','.join(f['ticket'] for f in fixes),
            'release': fixes[0]['release'],
            'path': fixes[0]['path'],
            'parts': [f['id'] for f in fixes],
            'changes_game': any(f.get('changes_game') for f in fixes),   # ticket 5476
            'what': '; '.join(f['what'] for f in fixes),
            'label': '; '.join(f['label'] for f in fixes),
            'edits': [e for f in fixes for e in f['edits']]}


def by_id(fix_id: str, release: str | None = None) -> dict:
    """One fix of OWN_FIXES, or a joined id ('a+b', ticket 0981) as joined() makes it. A fix written for several
    releases (ticket 5158: one entry each) is found by its release; without one, the first entry of that id."""
    if JOIN in fix_id:
        return joined(by_id(i, release) for i in fix_id.split(JOIN))
    found = [f for f in OWN_FIXES if f['id'] == fix_id]
    for f in found:
        if release is None or f['release'] == release:
            return f
    if found:
        return found[0]   # the caller compares the release and refuses (build_installer._own_fix)
    raise KeyError(f'no own fix {fix_id!r} in vp_own_fixes.OWN_FIXES')


def for_release(release: str):
    """The fixes the installer ships for a release, one a file: a fix with 'shipped': False is left out (ticket 0918),
    and the shipped fixes of one file are joined into one (ticket 0981, joined())."""
    by_path = {}
    for f in OWN_FIXES:
        if f['release'] == release and f.get('shipped', True):
            by_path.setdefault(f['path'], []).append(f)
    return [joined(fs) for fs in by_path.values()]
