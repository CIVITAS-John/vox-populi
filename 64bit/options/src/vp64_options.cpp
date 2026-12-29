// vp64_options.cpp - the options file of the 64-bit patch (one-off 9042, decisions D89 and D88). Hand-written.
// Built into the x86 proxy (proxy/build_proxy.py), the x64 server (server/build_server.py) and the unit tests of both
// trees (options/CMakeLists.txt, run by `python ipc/build.py --test`). No STL, no C++11 library header, no exceptions.
// SPDX-License-Identifier: GPL-3.0-or-later
#include "vp64_options.h"
#include <windows.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

namespace Vp64Opt
{
namespace
{
// ================================================================================================ the table
// Help lines are written into a new file as comments; keep them short (under about 100 characters) and plain ASCII.
// Every row with a key fills every field up to its title (one-off 9081: the installer's options page shows it; the
// owner's wording, one place); valueCategory (ticket 4940) only on a row with a category per value (none since one-off
// 9081: RoadLayout, the only one, became a plain visual addition, the owner 2026-11-23). A
// reserved row (an empty key) leaves the trailing fields out on purpose (zero: kCatNone, no needsKey, no title, no
// valueCategory); clang's -Wextra (clang-cl /W4) would call that a missing initializer.
// Ticket 5667 (D426 step 2): every row with a key ends with its live-change group and its multiplayer field (LiveGroup,
// Multiplayer; vp64_options.h), each set from where the code takes the value: the option-by-option reading, with the file
// and function, is research/06-tooling-and-workflows/live-options.md section 2. A new option sorts itself there too.

#if defined(__clang__)
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wmissing-field-initializers"
#endif
const Def kDefs[kCount] = {
	{"Renderer", "BakedTileCameraRadius", kTypeInt, -1, -1, 128,
	 "How much of the map's terrain the patch keeps baked and ready to draw, so that no tile\n"
	 "shows gray after you pan or jump the camera.\n"
	 "Recommended: -1 (the default): no gray tiles. Lower it only if video memory runs short.\n"
	 "  -1 = prevent gray tiles by caching the whole map at the cost of resource usage (default).\n"
	 "      Uses the most video memory: about 400 MB on a huge map.\n"
	 "  0 to 128 = only the tiles within that many rings (hexes) of the screen. Uses less video\n"
	 "      memory; tiles further away are baked when the camera comes near them.\n"
	 "      5 is a good value when video memory is short.",
	 kCatNone, NULL, "How much of the map's terrain stays baked", NULL, 0, kLiveRedraw, kMpPictureOnly},
	{"Renderer", "ServerRenderer", kTypeInt, 0, 0, 1,
	 "Whether the patch's 64-bit server draws the map's terrain (experimental).\n"
	 "Not a choice on this page: the installer switches it on with the patch, and the patch's\n"
	 "other drawing options work only while it is on.\n"
	 "  0 = off (default): the game draws the map itself.\n"
	 "  1 = on: the server draws the terrain and the patch's compositor puts it into the\n"
	 "      game's picture. Needs shell_composite.dll and shell_composite.sha256 beside the\n"
	 "      patch's VP64 folder; if they are missing or do not match, the game draws the map.",
	 kCatNone, NULL, "Server draws the map's terrain", NULL, 0, kLiveNextStart, kMpUnknown},
	{"Renderer", "WhiteFogMask", kTypeInt, 1, 0, 1,
	 "Whether the patch gives the game's buildings, wonders, improvements, resources and trees\n"
	 "their textures when the game's own fog-of-war drawing is switched off.\n"
	 "Recommended: on (the default); off only to compare pictures.\n"
	 "  1 = on (default): the patch loads one small white texture with the game's own loader and\n"
	 "      uses it as the fog mask of those models. Works only with this exact game build;\n"
	 "      otherwise the patch does nothing and says why in vpproxy.log.\n"
	 "  0 = off: nothing changes; with the game's fog-of-war drawing off, those models draw dark red.",
	 kCatNone, NULL, "Textures for models when fog drawing is off", NULL, 0, kLiveNextStart, kMpPictureOnly},
	// id 3: was [Renderer] UiDrawListGrowth (ticket 0487, default 1). The owner, in person, one-off 9081, 2026-11-22:
	// no longer an option; the proxy always grows the EXE's UI draw buffers (proxy_uidraw.cpp keeps its own build and
	// byte checks).
	// Reserved for ever (ids never renumber); a player's "UiDrawListGrowth = ..." line is an unknown key now.
	{"Renderer", "", kTypeInt, 0, 0, 0, ""},
	// ticket 4781 (D352): default 1 (was 0, epic 0040's O1 (a), until 2026-12-02); the installer has written 1 since beta 5
	{"Renderer", "ServerUnits", kTypeInt, 1, 0, 1,
	 "Whether the patch's 64-bit server draws the units too (needs ServerRenderer = 1).\n"
	 "Off also turns off the extras for units (garrisons, moored ships, aircraft).\n"
	 "Recommended: on (the default); off only if units look, move or fight wrong (please report).\n"
	 "  0 = off: the game draws the units itself.\n"
	 "  1 = on (default): the server draws the units, and with ServerCombat = 1 (its\n"
	 "      default) it also plays the fights. Does nothing while ServerRenderer is 0.",
	 kCatNone, NULL, "Server draws the units", NULL, 0, kLiveHandOver, kMpUnknown},
	{"Renderer", "ServerArc", kTypeInt, 0, 0, 1,
	 "Whether the patch's 64-bit server draws the red arc of an aimed ranged attack\n"
	 "(experimental; needs ServerRenderer = 1).\n"
	 "You see the same kind of arc either way, with no known gain in speed or memory. The\n"
	 "server's arc is a test of the patch's renderer: it has not been checked against the game's\n"
	 "picture for a release. If the server cannot draw it, the game draws the arc itself and the\n"
	 "patch's log says so.\n"
	 "Recommended: off (the default and the installer's setting).\n"
	 "  0 = off (default): the game draws the arc itself.\n"
	 "  1 = on: the server draws the arc and the game's own is switched off.\n"
	 "      Does nothing while ServerRenderer is 0.",
	 kCatNone, NULL, "Server draws the ranged-attack arc", NULL, 0, kLiveHandOver, kMpPictureOnly},
	{"Renderer", "ServerPath", kTypeInt, 0, 0, 1,
	 "Whether the patch's 64-bit server draws the markers of a unit's planned move (the turn\n"
	 "discs, the chevrons between them and the ring on the destination; experimental; needs\n"
	 "ServerRenderer = 1).\n"
	 "You see the same markers either way, with no known gain in speed or memory. The server's\n"
	 "markers are a test of the patch's renderer: they have not been checked against the game's\n"
	 "picture for a release. If the server cannot draw them, the game draws the markers itself\n"
	 "and the patch's log says so.\n"
	 "Recommended: off (the default and the installer's setting).\n"
	 "  0 = off (default): the game draws the markers itself.\n"
	 "  1 = on: the server draws them and the game's own are switched off.\n"
	 "      Does nothing while ServerRenderer is 0.",
	 kCatNone, NULL, "Server draws the planned-move markers", NULL, 0, kLiveHandOver, kMpPictureOnly},
	{"Renderer", "ServerFarmFields", kTypeInt, 0, 0, 1,
	 "Whether the patch's 64-bit server lays out and draws the farm fields and the tracks\n"
	 "between them (experimental; needs ServerRenderer = 1).\n"
	 "It removes a crash: the game's own farm-field layout can crash huge loads and large late\n"
	 "games. The cost: the fields' pattern is the patch's, not the game's, and each farm's\n"
	 "building stands at the centre of its tile.\n"
	 "Recommended: on (the installer's setting), for the crash fix.\n"
	 "  0 = off (default): the game lays out the farm fields itself.\n"
	 "  1 = on: the server draws them, the same fields on every load of a save, and the game's\n"
	 "      own farm-field layout is no longer run. Does nothing while ServerRenderer is 0.",
	 kCatNone, NULL, "Server lays out and draws the farm fields", NULL, 0, kLiveNextLoad, kMpPictureOnly},
	// ticket 0566 (D191): default 0 (was -1, stock pacing, until 2026-11-19)
	{"Performance", "AiUpdateTickMs", kTypeInt, 0, -1, 100,
	 "How often the game asks for the next AI player's moves during the AI turns.\n"
	 "Your own turn and the game's results do not change; only the AI turns get shorter.\n"
	 "Recommended: 0 (the default and the installer's setting), for the shortest AI turns.\n"
	 "  0 = on the next frame, only while the AI players move (default, highest performance):\n"
	 "      the AI turns go faster, the game's results do not change.\n"
	 "  1 to 100 = at most this many milliseconds, only while the AI players move.\n"
	 "  -1 = as the game does it: every 100 ms at most. The patch changes nothing.\n"
	 "      Your own turn is not changed. Works only with this exact game build;\n"
	 "      otherwise the patch writes an error report and the game keeps its own pacing.",
	 kCatNone, NULL, "How often the AI's next moves are asked for", NULL, 0, kLiveAtOnce, kMpUnknown},
	{"Performance", "AiSkipVisualDrain", kTypeInt, 0, 0, 2,
	 "Whether the next AI player may start before the previous one's moves have been shown\n"
	 "(experimental).\n"
	 "Acts only while the game's Quick Combat and Quick Movement are both on; otherwise the game\n"
	 "waits after each AI player as usual. The game's results do not change.\n"
	 "Recommended: 1 (the installer's setting), with AiDrainUnordered = 1: shorter AI turns.\n"
	 "  0 = off (default): as the game does it. The patch changes nothing.\n"
	 "  1 = on: the AI turns go faster; the AI's moves are shown further behind the game.\n"
	 "  2 = on, but after an AI player with many moves to show the next one waits until\n"
	 "      they are shown (prototype; best with AiDrainUnordered = 1).\n"
	 "      Your own turn is not changed. Works only with this exact game build;\n"
	 "      otherwise the patch writes an error report and the game keeps its own pacing.",
	 kCatNone, NULL, "AI players' turns end before last moves shown", NULL, 0, kLiveAtOnce, kMpMustMatch},
	{"Performance", "AiDrainUnordered", kTypeInt, 0, 0, 1,
	 "Whether the AI's moves that are still to be shown at the end of the AI turns are shown\n"
	 "all at once instead of one step per frame (experimental; needs AiSkipVisualDrain = 1 or 2).\n"
	 "The game's results do not change.\n"
	 "Recommended: on (the installer's setting), with AiSkipVisualDrain = 1.\n"
	 "  0 = off (default): as the game does it. The patch changes nothing.\n"
	 "  1 = on: the end of the AI turns is shorter; the AI's last moves appear together.\n"
	 "      Only with Quick Combat and Quick Movement on. Works only with this exact game\n"
	 "      build; otherwise the patch writes an error report and the game keeps its own pacing.",
	 kCatNone, NULL, "Show the AI's last moves all at once", NULL, 0, kLiveAtOnce, kMpMustMatch},
	{"Performance", "GameEventsOneCrossing", kTypeInt, 0, 0, 1,
	 "Whether a Lua game event the game raises crosses from the 64-bit server to the game once\n"
	 "instead of once per argument (experimental speed-up; the game plays the same).\n"
	 "The installer leaves it off.\n"
	 "  0 = off (default): every event crosses as before.\n"
	 "  1 = on: the server keeps the event's arguments and sends them with the event.",
	 kCatNone, NULL, "Lua events cross to the game once (speedup)", NULL, 0, kLiveAtOnce, kMpMustMatch},
	{"Renderer", "ServerCities", kTypeInt, 0, 0, 1,
	 "Whether the patch's 64-bit server draws the cities: their buildings, walls, wonders and\n"
	 "ruins (experimental; needs ServerRenderer = 1).\n"
	 "You see the same cities either way; a mod's model the server lacks is drawn by the game.\n"
	 "Recommended: on (the installer's setting): the patch is tested and released with it on.\n"
	 "  0 = off (default): the game draws the cities itself.\n"
	 "  1 = on: the server draws every city model it has; a model it lacks (a mod's) is still\n"
	 "      drawn by the game. Does nothing while ServerRenderer is 0.",
	 kCatNone, NULL, "Server draws the cities", NULL, 0, kLiveHandOver, kMpPictureOnly},
	{"Renderer", "ServerLandmarks", kTypeInt, 0, 0, 1,
	 "Whether the patch's 64-bit server draws the improvements, resources, natural wonders\n"
	 "and pontoon bridges (experimental; needs ServerRenderer = 1).\n"
	 "You see the same models either way; a mod's model the server lacks is drawn by the game.\n"
	 "Recommended: on (the installer's setting): the patch is tested and released with it on.\n"
	 "  0 = off (default): the game draws them itself.\n"
	 "  1 = on: the server draws every such model it has; a model it lacks (a mod's) is still\n"
	 "      drawn by the game. Does nothing while ServerRenderer is 0.",
	 kCatNone, NULL, "Server draws improvements and resources", NULL, 0, kLiveHandOver, kMpPictureOnly},
	// id 14 (ticket 0613, reserved for 0465's [Extras] flag under K4; MC #13471): a bugfix, default 1 (D169), the owner's
	// word at the merge. An [Extras] row here, among the ids below the switches: written in the [Extras] block all the same
	{"Extras", "FixUnknownWonderBase", kTypeInt, 1, 0, 1,
	 "Draws a natural wonder that the game does not know (one added by a mod) on its tile's own\n"
	 "ground: flat land, hills or a mountain, as the tile is. Needs ServerRenderer = 1.\n"
	 "Vox Populi adds no such wonder: without a mod that does, this changes nothing.\n"
	 "Only the picture changes; the game's rules and saves do not.\n"
	 "Recommended: on (the default).\n"
	 "  1 = on (the default; also needs EnableBugfixes = 1).\n"
	 "  0 = off: as the game draws it, on the ground of Mount Fuji.",
	 kCatBugfix, NULL,
	 "Unknown natural wonders on their own ground", NULL, 0, kLiveNextLoad, kMpPictureOnly},
	{"Performance", "HiddenEmbarks", kTypeInt, 0, 0, 1,
	 "Whether the game skips showing the AI's units boarding and leaving boats where no human\n"
	 "player can see them, and shows each such unit as it is when it comes into view.\n"
	 "The game's results do not change. Multiplayer has not been tested with it.\n"
	 "Recommended: on (the installer's setting): about 2 to 3 s shorter AI turns mid-game.\n"
	 "  0 = off (default): as the game does it. The patch changes nothing.\n"
	 "  1 = on: the AI turns are shorter; out of sight nothing changes, and a unit that comes\n"
	 "      into view shows its right model. Needs the patch's own game DLL; otherwise the\n"
	 "      patch writes an error report and the game shows every embark as before.",
	 kCatNone, NULL, "Skip AI embarks no one can see", NULL, 0, kLiveAtOnce, kMpMustMatch},
	// ---- [Extras] (ticket 4931; docs/extras/flags-and-messages-design.md 1.2). Written last in the default file, as one
	// block (DefaultFileText): the switches, then the bugfixes, then the visual additions. A feature row comes with its
	// feature (E12): it fills one of the reserved rows below with its key, help, category and needsKey, default 0 until
	// the maintainer accepts it (E4; test_options.cpp kApprovedDefaults).
	{"Extras", "EnableBugfixes", kTypeInt, 1, 0, 1,
	 "Fixes for things the game draws wrongly (roads, bridges, buildings on roads, ...).\n"
	 "Only the picture changes; the game's rules and saves do not.\n"
	 "Recommended: on (the default).\n"
	 "  1 = on (default): every fix below that is switched on is used.\n"
	 "  0 = off: every fix below is off, whatever its own line says; the game draws as it always did.",
	 kCatSwitch, NULL,
	 "Bugfixes", NULL, 0, kLiveRedraw, kMpUnknown},
	{"Extras", "EnableVisualAdditions", kTypeInt, 0, 0, 1,
	 "New visual polish that the game does not have.\n"
	 "Only the picture changes; the game's rules and saves do not. Some shorten\n"
	 "animations (fights, walks), so turns that show them wait less.\n"
	 "  0 = off (default): no addition is used, whatever its own line says.\n"
	 "  1 = on: every addition below that is switched on is used. The installer asks you about this.",
	 kCatSwitch, NULL,
	 "Visual additions", NULL, 0, kLiveRedraw, kMpUnknown},
	// id 18 (ticket 4934, MC #7273, D212; ticket 4940, D215, MC #8261 and #10673): RoadLayout (was FixRoadLayout 0-1, never
	// shipped); default 0 until the maintainer changes it (E4, D212). A visual addition with every value (the owner, 2026-11-23,
	// in person to one-off 9081: the road options sit with the visual additions; was a category per value, 1 a bugfix and
	// 2 a visual addition, MC #8261)
	{"Extras", "RoadLayout", kTypeInt, 0, 0, 2,
	 "How roads and railroads are laid out (also needs EnableVisualAdditions = 1); without that\n"
	 "switch, as with 0. Needs ServerRenderer = 1: the patch's server draws the roads.\n"
	 "Only the picture changes; the game's rules and saves do not.\n"
	 "  0 = as the game lays them out (default for now).\n"
	 "  1 = tidy: straight from plot centre to plot centre with short curves, branches merging\n"
	 "      into the through road, and no rings of road around nothing.\n"
	 "  2 = all connections: every two neighbouring plots with a road are joined, as in\n"
	 "      Civilization III, laid out as 1. RoadJunction and RoadJitter shape it.",
	 kCatVisual, NULL,
	 "Road and railroad layout", NULL, 0, kLiveRedraw, kMpPictureOnly},
	// ids 19 and 21: reserved (MC #7273, K4) for FixRoadBridges and ExperimentSharperTerrain; each feature's own ticket
	// fills its row. An empty key is never matched, written or documented, and is no extra.
	{"Extras", "", kTypeInt, 0, 0, 0, ""},
	// id 20 (ticket 4936, MC C1 #25154/#25622): reserved as FixRoadClearance; a visual addition, so named without Fix (rule
	// 1.6, as RoadLayout). Default 0 (a default is the owner's). No needsKey (as RoadJunction: RoadLayout has three values);
	// the consumer reads it only while RoadLayout >= 1 is in effect (srv_render_host.cpp -> RoadLayoutChoice::clearance)
	{"Extras", "RoadClearance", kTypeInt, 0, 0, 1,
	 "Keeps roads and railroads off the improvements and resources standing on their tiles\n"
	 "(farm buildings, mines, plantations, animals): each tile's road bends around them.\n"
	 "Used only with RoadLayout = 1 or 2 (also needs EnableVisualAdditions = 1), and only with\n"
	 "ServerLandmarks = 1: the patch learns where the models stand from what the game draws.\n"
	 "Only the picture changes; the game's rules and saves do not.\n"
	 "  0 = off (default). 1 = on.",
	 kCatVisual, NULL,
	 "Roads keep clear of improvements", NULL, 0, kLiveRedraw, kMpPictureOnly},
	{"Extras", "", kTypeInt, 0, 0, 0, ""},
	// id 22 (ticket 4938, MC #7345): the contribution guide's worked example, a visual addition; default 0 (E4)
	{"Extras", "VisibleAreaOutline", kTypeInt, 0, 0, 1,
	 "A thin line on the ground around the area your units and cities can see now.\n"
	 "Only the picture changes; the game's rules and saves do not.\n"
	 "  0 = off (default). 1 = on (also needs EnableVisualAdditions = 1).",
	 kCatVisual, NULL,
	 "Outline of the area you see", NULL, 0, kLiveAtOnce, kMpPictureOnly},
	// ids 23-27 (epic 0455, MC #7491; 26 FixAirBases, a bugfix, by MC #7901; 27 AirInterceptPatrol by MC #8114): the
	// unit extras; each needs ServerUnits = 1 (its consumer says so, one line);
	// default 0 until the maintainer accepts (E4; ShipsMoored off by default by D207)
	{"Extras", "FixUnitPlacement", kTypeInt, 0, 0, 1,
	 "Keeps unit figures out of mountain and hill rock: a land unit at rest stands on the flattest\n"
	 "ground near its tile's centre, each figure on the ground under its feet. Needs ServerUnits = 1.\n"
	 "Only the picture changes; the game's rules and saves do not.\n"
	 "Recommended: on (the installer's setting).\n"
	 "  0 = off (default for now). 1 = on (also needs EnableBugfixes = 1).",
	 kCatBugfix, NULL,
	 "Units kept out of mountain and hill rock", NULL, 0, kLiveAtOnce, kMpPictureOnly},
	// id 24: a test value since D243 (ticket 4983, MC #11877: looks a-c are not offered to players; PerimeterGarrisons,
	// id 32, is): read and logged, not in the default file or on the installer's page (Def::testOnly)
	{"Extras", "GarrisonVisible", kTypeInt, 0, 0, 1,
	 "Shows a city's garrison: the military unit stationed in a city is drawn at the city.\n"
	 "Needs ServerUnits = 1.\n"
	 "  0 = off (default). 1 = on (also needs EnableVisualAdditions = 1).",
	 kCatVisual, NULL,
	 "City garrison shown at the city", NULL, 1, kLiveAtOnce, kMpPictureOnly},
	// D250 (the owner, 2026-11-24) and D381 (2026-12-05, ticket 5247): 1 = look (a), the bow to the city at the ship's own
	// size (was look (d), 0.8 of it), 2 = look (b); looks (c) and (d) are not offered (tickets 4984, 5247)
	{"Extras", "ShipsMoored", kTypeInt, 0, 0, 2,
	 "Shows ships in a city, moored on the city's water side (also needs EnableVisualAdditions = 1).\n"
	 "Needs ServerUnits = 1.\n"
	 "Only the picture changes; the game's rules and saves do not.\n"
	 "  0 = off (default).\n"
	 "  1 = bow to the city, at the ship's own size; each ship at its own corner of the city's tile.\n"
	 "  2 = alongside the shore; each ship at its own edge of the city's tile.",
	 kCatVisual, NULL,
	 "Ships moored in cities", NULL, 0, kLiveAtOnce, kMpPictureOnly},
	{"Extras", "FixAirBases", kTypeInt, 1, 0, 1,
	 "Draws your aircraft at their city or carrier also after a rebase, a carrier's move or a fight,\n"
	 "as the game draws them after a load. Needs ServerUnits = 1.\n"
	 "Only the picture changes; the game's rules and saves do not.\n"
	 "Recommended: on (the default).\n"
	 "  0 = off. 1 = on (the default; also needs EnableBugfixes = 1).",
	 kCatBugfix, NULL,
	 "Aircraft shown at their base after a move", NULL, 0, kLiveAtOnce, kMpPictureOnly},
	// ticket 4986 (MC #29821, the D250 pattern): the value is the look, 1-4 = looks (a)-(d); default 0 until the owner
	// picks (D169)
	{"Extras", "AirInterceptPatrol", kTypeInt, 0, 0, 4,
	 "Shows your and your team's aircraft on intercept duty flying a holding ring round their base\n"
	 "(also needs EnableVisualAdditions = 1). Needs ServerUnits = 1.\n"
	 "Only the picture changes; the game's rules and saves do not. The installer\n"
	 "sets 4, shown only while visual additions are on.\n"
	 "  0 = off (default).\n"
	 "  1 = a ring at half the intercept range, at the height of an air strike.\n"
	 "  2 = a ring at the full intercept range, at the height of an air strike.\n"
	 "  3 = a ring at half the intercept range, flown low over the base.\n"
	 "  4 = a small ring of one and a half tiles close to the base.",
	 kCatVisual, NULL,
	 "Intercepting aircraft fly a patrol loop", NULL, 0, kLiveAtOnce, kMpPictureOnly},
	// id 28 (ticket 4783, MC #8627): route S's switch; default 1 (the MC's: the beta's fights are the server's), a
	// troubleshooting switch a tester can be asked to set to 0
	{"Renderer", "ServerCombat", kTypeInt, 1, 0, 1,
	 "Whether the patch's 64-bit server also plays the fights: their timing, sounds and effects\n"
	 "(needs ServerUnits = 1).\n"
	 "Recommended: on (the default): the patch is tested and released with it on.\n"
	 "  1 = on (default): the server plays the fights; if a part of it cannot work on this game,\n"
	 "      the game plays every fight itself and the patch shows one error report.\n"
	 "  0 = off: the game times the fights and plays their sounds and effects itself; the units\n"
	 "      are still drawn by the server. Switch this off if fights look or sound wrong.\n"
	 "      Does nothing while ServerUnits is 0.",
	 kCatNone, NULL, "Server plays the fights", NULL, 0, kLiveHandOver, kMpUnknown},
	// id 29 (ticket 0635, MC #9004, #9011; D224): read only by the proxy's BootOff (the patch switched off); default 1
	{"Proxy", "GuardsWhenOff", kTypeInt, 1, 0, 1,
	 "Whether the patch keeps its guards against the game's own crashes while the patch is\n"
	 "switched off (the game then runs on Vox Populi's own 32-bit DLL). OPTIONS.md lists them.\n"
	 "The guards stop two of the game's own crashes: on long loads (the interface's message\n"
	 "queue) and in the farm-field layout of large late games.\n"
	 "Recommended: on (the default); off only to find out whether a guard causes a problem.\n"
	 "  1 = on (default): the UI message queue guard and the farm builder guard run then too\n"
	 "      (a farm field or road curve may be missing until the plot is redrawn).\n"
	 "  0 = off: the patch adds nothing while it is switched off (for diagnosis only).",
	 kCatNone, NULL, "Crash guards while the patch is off", NULL, 0, kLiveNextStart, kMpPictureOnly},
	// ids 30-31 (ticket 4940, MC #10673): the shape of RoadLayout = 2 (all connections); visual additions, default 0 until
	// the maintainer picks from the sheets (E4). No needsKey: the installer's page puts an extra under the extra it needs
	// only when that one is a checkbox, and RoadLayout has three values; the consumer reads them only while RoadLayout = 2
	// is in effect (srv_extra_roads.cpp, RoadLayoutChoiceFromOptions).
	{"Extras", "RoadJunction", kTypeInt, 0, 0, 3,
	 "The centre of a plot where four to six roads meet, when every connection is drawn.\n"
	 "Used only with RoadLayout = 2 (also needs EnableVisualAdditions = 1).\n"
	 "Only the picture changes; the game's rules and saves do not.\n"
	 "  0 = through (default): one road passes through, the others merge into it, as with\n"
	 "      RoadLayout = 1.\n"
	 "  1 = cross: the roads cross in the centre, each two opposite roads in one straight line.\n"
	 "  2 = ring: a small roundabout in the centre, every road ending on it.\n"
	 "  3 = rosette: each two neighbouring roads joined by a short curve round the centre.",
	 kCatVisual, NULL,
	 "Road crossings with all connections", NULL, 0, kLiveRedraw, kMpPictureOnly},
	{"Extras", "RoadJitter", kTypeInt, 0, 0, 7,
	 "How much the roads wobble from plot to plot when every connection is drawn, so that they\n"
	 "run tile to tile but not ruler-straight.\n"
	 "Used only with RoadLayout = 2 (also needs EnableVisualAdditions = 1).\n"
	 "Only the picture changes; the game's rules and saves do not.\n"
	 "  0 = none (default): straight from plot centre to plot centre.\n"
	 "  1 to 7 = each plot's crossing point moved a fixed small amount: 1 a little, 7 the most.",
	 kCatVisual, NULL,
	 "Road wobble with all connections", NULL, 0, kLiveRedraw, kMpPictureOnly},
	// id 32 (ticket 4983, D243, MC #11877): the owner's "Perimeter Garrisons", GarrisonVisible's look (d) as the players'
	// option; a visual addition, default 0 (D243)
	{"Extras", "PerimeterGarrisons", kTypeInt, 0, 0, 1,
	 "Shows a city's garrison: the figures of the military unit stationed in a city stand in a\n"
	 "ring along the city tile's edges that face land, facing outward. Needs ServerUnits = 1.\n"
	 "Only the picture changes; the game's rules and saves do not.\n"
	 "  0 = off (default). 1 = on (also needs EnableVisualAdditions = 1).",
	 kCatVisual, NULL,
	 "Perimeter Garrisons", NULL, 0, kLiveAtOnce, kMpPictureOnly},
	// id 33 (ticket 0727, 0552's route R1): a bugfix of the EXE's own minimap, default 1 (D169; the ticket's default)
	{"Extras", "FixMinimapUnexplored", kTypeInt, 1, 0, 1,
	 "Clears tiles from the minimap when the game hides them again (a mod or a script that sets\n"
	 "tiles back to unexplored); without it they stay on the minimap until the next load.\n"
	 "Vox Populi hides tiles again only in its debug mode: without a mod or script that does,\n"
	 "this changes nothing. Only the picture changes; the game's rules and saves do not.\n"
	 "Recommended: on (the default).\n"
	 "  1 = on (the default; also needs EnableBugfixes = 1).\n"
	 "  0 = off: as the game does it.",
	 kCatBugfix, NULL,
	 "Minimap forgets tiles hidden again", NULL, 0, kLiveAtOnce, kMpPictureOnly},
	// ids 34-36 (ticket 0745, D255: 0739's audit gaps G2-G4, research/07 options-file.md section 10): features that shipped
	// without a key. Each default is the behaviour of main before the key existed.
	{"Proxy", "KeyboardHookThread", kTypeInt, 1, 0, 1,
	 "Whether the patch moves the game's keyboard hook (the one that keeps Alt+Enter from\n"
	 "switching the game's screen mode) off the game's main thread, so that a busy game does\n"
	 "not make typing lag in other programs.\n"
	 "  1 = on (default): the hook runs on a thread of the patch's own; Alt+Enter is held back\n"
	 "      only while the game's window is in front, and Windows shows no \"Not Responding\"\n"
	 "      ghost window for a busy game.\n"
	 "  0 = off: as the game does it: the hook runs on the game's main thread (for diagnosis only).",
	 kCatNone, NULL, "Keyboard hook off the game's main thread", NULL, 0, kLiveNextStart, kMpPictureOnly},
	{"Proxy", "LeaderScenes", kTypeInt, 0, 0, 2,
	 "Whether the 3D leader scenes of the civilizations in slots 22 to 42 are loaded (the\n"
	 "43-civ variant only; the game itself loads them only for the first 22). Each scene costs\n"
	 "the 32-bit game about 32 MB of its 4 GB of address space, so many of them make an\n"
	 "out-of-memory crash late in a large game more likely.\n"
	 "  0 = off (default): as the game does it: those leaders talk without their 3D scene.\n"
	 "  1 = on demand: a leader's scene is loaded when its diplomacy screen first opens.\n"
	 "  2 = all at load: every such AI leader's scene is loaded when the game loads.",
	 kCatNone, NULL, "3D leader scenes for civilizations 22-42", NULL, 0, kLiveNextStart, kMpPictureOnly},
	{"Performance", "RenderFrameJobs", kTypeInt, -1, -1, 8,
	 "How many helper threads the patch's 64-bit server uses to prepare each picture of the map\n"
	 "(needs ServerRenderer = 1).\n"
	 "Helper threads get each picture of the map ready sooner on a processor with spare threads;\n"
	 "more than 2 has not been measured to help. 0 uses the least processor time.\n"
	 "  -1 = automatic (default): 2 on a processor with more than 2 threads, else none.\n"
	 "  0 = none: the server prepares each picture on its drawing thread alone.\n"
	 "  1 to 8 = that many helper threads.",
	 kCatNone, NULL, "Helper threads for the server's pictures", NULL, 0, kLiveAtOnce, kMpPictureOnly},
	// id 37 (ticket 0755, D255; research/02 camera-and-picking.md 11.4): a bugfix of the EXE's wheel handling, default 1
	// as proposed in the ticket (D169: a bugfix is on by default); the owner confirms it at the merge
	{"Extras", "FixSmoothWheel", kTypeInt, 1, 0, 1,
	 "Makes a trackpad or a smooth (high-resolution) mouse wheel zoom the map and scroll lists\n"
	 "one step per notch, as a notched wheel does. The game takes every wheel message as one\n"
	 "full step whatever its size, so a light trackpad flick zooms three steps or more, and a\n"
	 "fast spin of several notches can count as one.\n"
	 "Recommended: on (the default); a notched mouse wheel works as before.\n"
	 "  1 = on (the default; also needs EnableBugfixes = 1): small movements are added up to\n"
	 "      whole notches, and each notch is one step.\n"
	 "  0 = off: as the game does it.",
	 kCatBugfix, NULL,
	 "Trackpad and smooth wheel zoom per notch", NULL, 0, kLiveAtOnce, kMpPictureOnly},
	// id 38 (ticket 0747, D255 G5/G5b; research/07 options-file.md 10.4): the disk the patch's logs keep; default 10, the
	// proxy's keep_runs before the key (proxy/src/proxy_rt.cpp EffectiveKeepRuns), now also the compositor's kept logs
	{"Logs", "KeepRuns", kTypeInt, 10, 1, 100,
	 "How many of the patch's diagnostic logs are kept in the game's Logs folder: the run\n"
	 "folders in Logs\\VP64\\run (one for each start of the patch's server, about 33 MB an hour\n"
	 "of play) and the compositor's older logs (shell_composite.<date>.log, about 25 MB an\n"
	 "hour). The oldest go first; saves, this file and error reports are never deleted.\n"
	 "More logs help when you report a problem; fewer save disk space. Play is not affected.\n"
	 "  1 to 100 = keep that many of each (default 10); the newest is always kept.",
	 kCatNone, NULL, "How many diagnostic logs are kept", NULL, 0, kLiveNextStart, kMpPictureOnly},
	// id 39: was [Renderer] HideTreadEffect (ticket 0784, D268, default 1). The owner, D316, 2026-11-28 (ticket 0896): a bug
	// fix, no option; the landship's tread effect is always hidden while the server draws the units (proxy_shell.cpp sets
	// VPSHELL_TREAD_FILTER=1 whenever ServerUnits = 1; the compositor's farm guard keeps its own byte checks and LOUD line).
	// Reserved for ever (ids never renumber); a player's "HideTreadEffect = ..." line is an unknown key now.
	{"Renderer", "", kTypeInt, 0, 0, 0, ""},
	// id 40 (ticket 0789, D269, D255; research/07 architect-2026-11-25-retained-world.md 6.1): the server's model store,
	// default 1; 0 = ticket 0709's keep (the server's model drawing as before 0789). The server reads it
	// (server/src/render/srv_render_host.cpp; server.cfg render_models_store, a test switch, wins)
	{"Renderer", "ModelStore", kTypeInt, 1, 0, 1,
	 "Whether the patch's 64-bit server remembers every city and improvement model it has drawn,\n"
	 "so that none of them flashes away for a frame while the map moves or a turn is processed\n"
	 "(needs ServerRenderer = 1 and ServerCities or ServerLandmarks = 1).\n"
	 "Recommended: on (the default): no flashing models. The memory is the 64-bit server's,\n"
	 "not the 32-bit game's.\n"
	 "  1 = on (default): a model stays drawn until the game shows it is gone; some tens of\n"
	 "      megabytes of the server's memory on the largest maps.\n"
	 "  0 = off: only the models of the last few seconds are remembered (the patch before).",
	 kCatNone, NULL, "Server keeps every model it has drawn", NULL, 0, kLiveRedraw, kMpPictureOnly},
	// id 41 (ticket 0787, D255; research/07 deferred-ai-deals-spec.md 3, 7.7): the first gameplay change, default 0 (D170,
	// E4: 0 = stock until approved). The server hands its state to the DLL (server/src/srv_defer_ai_diplomacy.cpp)
	{"Extras", "DeferAIDiplomacy", kTypeInt, 0, 0, 1,
	 "Lets the AI players play their turns without stopping for you: every contact an AI starts\n"
	 "with you in its turn (an offer, a demand, a threat, a peace offer, a request for help, a\n"
	 "denouncement, a declaration of war) waits, and its leader screens open one after another\n"
	 "at the start of your turn. Single player and hot seat only; network games do not change.\n"
	 "What changes for you:\n"
	 "  - you see the AI's contacts only at the start of your turn;\n"
	 "  - an AI that offers peace keeps attacking for the rest of its turn;\n"
	 "  - an offer may be rebalanced or withdrawn by your turn (a deal renewal too, and a demand\n"
	 "    or request you can no longer meet is withdrawn);\n"
	 "  - pacts and deals you accept start in your turn, not in the AI's;\n"
	 "  - the AI reacts to your answers a turn later (a war over a refused demand is declared in\n"
	 "    your turn and fought from the AI's next one).\n"
	 "Not kept in saves: a save made while contacts wait opens them at the start of your turn.\n"
	 "Needs the patch's own game DLL with this feature, else the patch writes an error report.\n"
	 "  0 = off (default): the AI's leader screens open during its turn, as in the game.\n"
	 "  1 = on (also needs EnableGameplayChanges = 1): the AI's contacts wait for your turn.",
	 kCatGameplay, NULL,
	 "AI diplomacy waits for your turn", NULL, 0, kLiveAtOnce, kMpMustMatch},
	// id 42 (ticket 0797, D270, D255; research/05 quick-combat-extra.md 6, 11): the owner's V2 as the one value; a visual
	// addition, default 0 (D169, D255). Works under ServerUnits = 1 and ServerCombat = 1, which are no extras (no needsKey):
	// the consumer asks QuickCombatAnimationsState()
	{"Extras", "QuickCombatAnimations", kTypeInt, 0, 0, 1,
	 "Shows each fight briefly, as a quick version of the whole animation: the attackers run up\n"
	 "at twice the speed, the first strike is shown at normal speed, and the rest of the fight\n"
	 "(the other strikes, the deaths and the walk back) at three times the speed. The fight's\n"
	 "result is the same; only the time it is shown changes. Needs ServerUnits = 1 and\n"
	 "ServerCombat = 1 (the server plays the fights). With the game's own Quick Combat on no\n"
	 "fight is shown at all, so this has nothing to shorten.\n"
	 "A fight of 2.5 to 5 seconds takes about 1.5 to 2.5, so turns with many fights end sooner.\n"
	 "Only the picture changes; the game's rules and saves do not.\n"
	 "  0 = off (default): every fight at its full length.\n"
	 "  1 = on (also needs EnableVisualAdditions = 1): every fight shown briefly.",
	 kCatVisual, NULL,
	 "Quick combat animations", NULL, 0, kLiveAtOnce, kMpUnknown},
	// id 43 (ticket 0787; the MC 2026-11-27, #19070/#19072, spec O1): the switch of the third category, default 0 (an
	// extra's default is the owner's approval, D170/D173); the same rule as EnableVisualAdditions
	{"Extras", "EnableGameplayChanges", kTypeInt, 0, 0, 1,
	 "Changes to how the game plays (what the AI does and when), which the game does not have.\n"
	 "A game with one of them on plays differently from the same game without it.\n"
	 "  0 = off (default): no gameplay change is used, whatever its own line says.\n"
	 "  1 = on: every gameplay change below that is switched on is used.",
	 kCatSwitch, NULL,
	 "Gameplay changes", NULL, 0, kLiveAtOnce, kMpMustMatch},
	// ids 44-45 (ticket 0807, D255, MC #19459: one key per kind, a value per variant, as RoadLayout): the look of a city
	// connection (the roads and railroads the game counts as connecting a city to the capital; stock draws them in a band
	// of their own, wider than a plain road); visual additions, default 0 (stock's look) until the owner picks per kind
	// (D170). No needsKey (RoadLayout has three values, as for 30-31); the server reads them only while RoadLayout is 1 or
	// 2 in effect (srv_render_host.cpp). Ticket 5853 (fork #119): value 7, two lanes as wide as 5's with 4's gap
	{"Extras", "RoadConnectionLook", kTypeInt, 0, 0, 7,
	 "How a road is drawn where it is part of a city connection (the road the game counts as\n"
	 "joining a city to your capital; the game already draws it a little wider than a plain\n"
	 "road). Used only with RoadLayout = 1 or 2 (also needs EnableVisualAdditions = 1).\n"
	 "Only the picture changes; the game's rules and saves do not.\n"
	 "  0 = as the game draws a connection (default).\n"
	 "  1 = 1.25 times as wide. 2 = 1.5 times. 3 = 1.75 times.\n"
	 "  4 = two lanes with a gap between them, as wide as 0. 5 = two lanes, 1.5 times.\n"
	 "  6 = two lanes, 1.75 times.\n"
	 "  7 = two lanes as wide as in 5, with the narrower gap of 4 (1.4 times in all).",
	 kCatVisual, NULL,
	 "City connection roads", NULL, 0, kLiveRedraw, kMpPictureOnly},
	{"Extras", "RailConnectionLook", kTypeInt, 0, 0, 7,
	 "How a railroad is drawn where it is part of a city connection (the game already draws it\n"
	 "wider than a plain railroad).\n"
	 "Used only with RoadLayout = 1 or 2 (also needs EnableVisualAdditions = 1).\n"
	 "Only the picture changes; the game's rules and saves do not.\n"
	 "  0 = as the game draws a connection (default).\n"
	 "  1 = 1.25 times as wide. 2 = 1.5 times. 3 = 1.75 times.\n"
	 "  4 = a double track, as wide as 0. 5 = a double track, 1.5 times.\n"
	 "  6 = a double track, 1.75 times.\n"
	 "  7 = a double track, each track as wide as in 5, with the narrower gap of 4\n"
	 "      (1.4 times in all).",
	 kCatVisual, NULL,
	 "City connection railroads", NULL, 0, kLiveRedraw, kMpPictureOnly},
	// ticket 0891 (MC #22209, D255): the pillaged look at once; default 1 by D328 (the owner, 2026-11-29, MC #22228);
	// 0 = as the game (the look of the last load)
	{"Extras", "FixPillageAtOnce", kTypeInt, 1, 0, 1,
	 "Shows a pillaged farm's fields in their pillaged look as soon as the farm is pillaged.\n"
	 "The game changes a farm's fields only when it loads a save: a farm pillaged in play keeps\n"
	 "its normal fields (only the smoke shows) until the next load, and a repaired one keeps its\n"
	 "pillaged fields until then.\n"
	 "Only the picture changes; the game's rules and saves do not.\n"
	 "Recommended: on (the default).\n"
	 "  1 = on (the default; also needs EnableBugfixes = 1): the fields follow the farm at once.\n"
	 "  0 = off: as the game; the fields keep the look of the last load.\n"
	 "With RoadLayout = 1 or 2 it does the same for pillaged roads and railroads. With RoadLayout = 0\n"
	 "(the default) it changes no road: the game's own roads already show a pillage at once.",
	 kCatBugfix, NULL,
	 "Pillaged farm fields at once", NULL, 0, kLiveRedraw, kMpPictureOnly},
	// id 47 (ticket 4987, epic 0455 X6c; the ticket's "next free id, default 0, visual addition"): the rebase flight
	{"Extras", "AirRebaseFlight", kTypeInt, 0, 0, 1,
	 "Shows your and your team's aircraft flying from their old base to the new one when you rebase\n"
	 "them, at the height of an air strike. Needs ServerUnits = 1.\n"
	 "Only the picture changes; the game's rules and saves do not.\n"
	 "  0 = off (default). 1 = on (also needs EnableVisualAdditions = 1).",
	 kCatVisual, NULL,
	 "Rebased aircraft fly to their new base", NULL, 0, kLiveAtOnce, kMpPictureOnly},
	// id 48 (ticket 0925, D255; research/08-performance/frame-rate-phase2.md 4.5): no CPU read of driver memory in the
	// compositor's model capture; default 1 since beta 6 (D340, ticket 0980; 0 before)
	{"Performance", "ModelCaptureStaging", kTypeInt, 1, 0, 1,
	 "Makes the patch's copy of the game's 3D model data avoid reading graphics memory back,\n"
	 "which is slow on some graphics drivers (AMD Radeon) and under Wine/Proton on Linux\n"
	 "(needs ServerRenderer = 1).\n"
	 "Recommended: on (the default): faster on AMD Radeon cards and on Linux, little change on\n"
	 "NVIDIA. Switch it off if you suspect it of a picture fault, and report it.\n"
	 "  1 = on (default): the game writes those buffers into ordinary memory that the patch\n"
	 "      then passes on to the graphics driver. Parts of a buffer the game did not fill this\n"
	 "      time keep their older contents instead of whatever the driver held there.\n"
	 "  0 = off: the copy reads that memory as before.",
	 kCatNone, NULL, "Model copy without graphics-memory reads", NULL, 0, kLiveAtOnce, kMpPictureOnly},
	// id 49 (ticket 0959, fork #21; research/08-performance/idle-frame-rate.md section 5): a frame-rate cap in the
	// compositor's Present hook; default 0 (no cap, D169: a default is the owner's)
	{"Performance", "MaxFrameRate", kTypeInt, 0, 0, 1000,
	 "Limits how many pictures a second the game draws, to save processor and graphics card work\n"
	 "(and power and fan noise) when the game would otherwise draw more than you need. At 30 and\n"
	 "60 the AI players' turns were not slower in our tests; limits below 20 are untested. Works\n"
	 "with ServerRenderer = 1; VSync and the graphics driver's own limit still apply on top of it.\n"
	 "Measured on a huge map (4-core machine): a limit of 60 used 57 % less processor time,\n"
	 "30 used 79 % less. The game's results do not change.\n"
	 "  0 = no limit (default): as the game.\n"
	 "  1 to 1000 = at most this many pictures a second, for example 60 or 30.",
	 kCatNone, NULL, "Frame rate limit (pictures a second)", NULL, 0, kLiveAtOnce, kMpPictureOnly},
	// id 50 (ticket 4988, epic 0455 X7; the ticket's "next free id, 0 = stock length, default the owner's"): a visual
	// addition, default 0 (D170: a default is the owner's approval); the consumer asks AirAnimationMaxSecondsState()
	{"Extras", "AirAnimationMaxSeconds", kTypeInt, 0, 0, 20,
	 "Shortens the fights of aircraft and missiles (air strikes, interceptions, nuclear attacks):\n"
	 "each one ends at most this many seconds after it starts, as the game ends a fight that\n"
	 "runs to its own 20-second limit (whatever is not shown by then is skipped; the aircraft\n"
	 "are back at their base). The fight's result is the same; the AI players' turns wait less.\n"
	 "Needs ServerUnits = 1 and ServerCombat = 1 (the server plays the fights).\n"
	 "A short limit can end an air strike before its bombs land: then its explosion and sound\n"
	 "are not shown. Only the picture changes; the game's rules and saves do not.\n"
	 "  0 = off (default): every air fight at its full length.\n"
	 "  1 to 20 = at most this many seconds (also needs EnableVisualAdditions = 1).",
	 kCatVisual, NULL,
	 "Air fights at most (seconds)", NULL, 0, kLiveAtOnce, kMpUnknown},
	// id 51 (ticket 5203, epic 0377, D255): the server's minimap; default 0 (a default of 1 is the MC's and the owner's
	// call after the D112 pictures, epic brief 4.6)
	{"Renderer", "ServerMinimap", kTypeInt, 0, 0, 1,
	 "Whether the patch's 64-bit server draws the minimap (experimental; needs\n"
	 "ServerRenderer = 1).\n"
	 "You see the same minimap either way, with no known gain in speed or memory. The server's\n"
	 "minimap is new; the installer leaves it off.\n"
	 "  0 = off (default): the game draws the minimap itself.\n"
	 "  1 = on: the server draws it and the game shows the server's picture; the game's own\n"
	 "      drawing is switched off except for one frame whenever the explored area grows, so\n"
	 "      clicks on the minimap move the camera as before. Does nothing while ServerRenderer\n"
	 "      is 0; if the server's picture stops, the game draws its own again.",
	 kCatNone, NULL, "Server draws the minimap", NULL, 0, kLiveHandOver, kMpPictureOnly},
	// id 52 (ticket 5146, D255, D169/D170: a visual addition, default 0; research/05 extras.md X3.16): the connection look
	// on the plots of a connection that the game draws plain (nobody's plot, another player's). No needsKey (RoadLayout
	// has three values, as for 44-45); the server's feed reads it (srv_options.cpp SrvRoadConnectionAnyOwner), the road
	// producer draws the plots' bit only under RoadLayout 1 or 2
	{"Extras", "RoadConnectionAnyOwner", kTypeInt, 0, 0, 1,
	 "Draws a city connection's road or railroad in the city connection look over its whole\n"
	 "length (see RoadConnectionLook and RailConnectionLook). The game draws that look only on\n"
	 "the plots of the civilization whose connection it is: where a connection crosses land\n"
	 "nobody owns, or the land of another civilization or a city-state, it is drawn as a plain\n"
	 "road although it still counts for the connection.\n"
	 "Used only with RoadLayout = 1 or 2 (also needs EnableVisualAdditions = 1).\n"
	 "Only the picture changes; the game's rules and saves do not.\n"
	 "  0 = off (default): as the game draws it.\n"
	 "  1 = on: the connection look wherever a connection runs.",
	 kCatVisual, NULL,
	 "City connection look on unowned land", NULL, 0, kLiveRedraw, kMpPictureOnly},
	// id 53 (ticket 5159, D255, D169/D170: a bugfix, default 1; research/05 unit-combat-server.md 18.79): a city attack
	// whose animation has no hit moment (the Mobile SAM's) lands, as 5121 made it; 0 = stock's 12 s hold. No needsKey;
	// the render host reads it (render_units_hitless_city_strike, CombatParams::hitless_city_strike_lands)
	{"Extras", "FixHitlessCityStrike", kTypeInt, 1, 0, 1,
	 "Ends a city attack whose animation has no hit moment (the Mobile SAM's) when its strike\n"
	 "lands. The game never lands that strike: the fight's animation holds for its full 12 seconds\n"
	 "before the game moves on. The patch lands it where the unit's normal attack lands.\n"
	 "  1 = on (the default; also needs EnableBugfixes = 1): the fight ends after its strike.\n"
	 "  0 = off: as the game; the fight's animation holds for 12 seconds.\n"
	 "The fight's result is the same; such a fight no longer holds the turn for 12 seconds.\n"
	 "Recommended: on (the default).\n"
	 "Used only while the server draws the fights (ServerCombat = 1).",
	 kCatBugfix, NULL,
	 "City attacks without a hit moment end", NULL, 0, kLiveAtOnce, kMpUnknown},
	// id 54 (ticket 5175, fork #45, D255, D169: a bugfix, default 1; research/05 extras.md X3.20): farm fields at or above
	// the routes' priority (VP's rice paddies, Crops_Asia 0.8) drawn at 0.65, under the roads; 0 = stock VP's look. No
	// needsKey; the render host reads it (render_farm_fields_under_routes, srvrender::CapFieldPriorities)
	{"Extras", "FixFieldsOverRoads", kTypeInt, 1, 0, 1,
	 "Shows roads and railroads over the fields of rice farms, as over every other farm.\n"
	 "Vox Populi draws the rice paddies on top of the roads, so a road that crosses a rice farm\n"
	 "disappears under its fields and shows again beyond them.\n"
	 "  1 = on (the default; also needs EnableBugfixes = 1): the road is drawn over the fields.\n"
	 "  0 = off: as the game; the rice fields cover the road.\n"
	 "Only the picture changes; the game's rules and saves do not.\n"
	 "Recommended: on (the default).\n"
	 "Used only while the patch's server draws the world (ServerRenderer = 1).",
	 kCatBugfix, NULL,
	 "Roads over rice farm fields", NULL, 0, kLiveRedraw, kMpPictureOnly},
	// id 55 (ticket 5213, epic 0455 X9, D169/D170: a visual addition, default 0; research/05 extras-units.md 4991, 5213):
	// the proxy caps the DLL's GetMoveRate answer to the EXE (proxy_brief_movement.cpp) so a walk lasts at most 0.5 s;
	// air units keep the game's rate. No needsKey: the EXE's own walk is shortened, whoever draws the units
	{"Extras", "ExperimentBriefMovement", kTypeInt, 0, 0, 1,
	 "Plays the walks of units that you can see quickly: each move lasts at most half a second,\n"
	 "however far the unit goes (the game's own walk takes up to 3 seconds). The path is still\n"
	 "shown, only faster, and the AI players' turns wait less for their walks. Aircraft keep\n"
	 "their own pace. Where a unit ends up is the same; only the animation is shorter. The game's\n"
	 "Quick Movement option, when on, skips the walks altogether and wins over this one.\n"
	 "  0 = off (default): every walk at the game's pace.\n"
	 "  1 = on (also needs EnableVisualAdditions = 1): walks of at most half a second.",
	 kCatVisual, NULL,
	 "Brief unit walks (at most half a second)", NULL, 0, kLiveAtOnce, kMpUnknown},
	// id 56 (ticket 5260, K60, fork #53, D255; research/06 known-crash-causes.md K60): under Wine the proxy gives
	// server.exe DXVK_CONFIG "dxvk.enableDescriptorHeap = False" unless the player's DXVK_CONFIG names that option
	// (ProxyLogic::ServerDxvkEnv). Default 1 proposed (the owner's call at the merge): it acts only under Wine/Proton, and
	// on the boards of DXVK issue doitsujin/dxvk#6067 the server's drawing does not run without it. Ticket 5270: value 2
	// = off only on an NVIDIA graphics card (the proxy reads the vendor from Vulkan, ProxyLogic::ReadVulkanGpus; an
	// unreadable vendor counts as NVIDIA); the default stays 1 (D384)
	{"Compatibility", "ProtonDescriptorHeapOff", kTypeInt, 1, 0, 2,
	 "Linux with Proton only (no effect on Windows). Turns off a DXVK feature, the descriptor\n"
	 "heap, for the patch's server, because with it the server's drawing crashes on some NVIDIA\n"
	 "systems (GeForce RTX 50 boards with recent Proton). The game itself keeps your settings.\n"
	 "If your own DXVK_CONFIG already sets dxvk.enableDescriptorHeap, yours is used.\n"
	 "Recommended: 1 (the default): it prevents that crash.\n"
	 "  1 = on (default): the server gets dxvk.enableDescriptorHeap = False.\n"
	 "  2 = only with an NVIDIA graphics card: AMD and Intel cards keep DXVK's own choice.\n"
	 "  0 = off: the server uses DXVK's own choice.",
	 kCatNone, NULL, "Proton: descriptor heap off for the server", NULL, 0, kLiveNextStart, kMpPictureOnly},
	// id 57 (ticket 5242, fork #18, D255; research/08 yield-icons-scroll.md 9-11): one crossing for a plot's yields
	// asked by the interface's yield icons (proxy_lua.cpp, SweptCall; kRt_LuaSweep). Default 0 until the owner's word
	// at the merge (MC #31943)
	{"Performance", "PlotYieldsOneCrossing", kTypeInt, 0, 0, 1,
	 "Whether the yields of a map tile that the interface asks for one by one (the yield icons\n"
	 "on the map ask all of them for every tile that scrolls into view) are fetched from the\n"
	 "64-bit server in one go instead of one at a time. The answers are the same, and it takes\n"
	 "less processor time; a smoother scroll was not measured.\n"
	 "  1 = on: one request for all of a tile's yields.\n"
	 "  0 = off (default): every yield is asked from the server on its own, as in earlier versions.",
	 kCatNone, NULL, "Tile yields fetched in one go (speedup)", NULL, 0, kLiveAtOnce, kMpMustMatch},
	// id 58 (ticket 5252, D255; F1 of ticket 5209, the idea from YANYVDU's fork, fork #47; research/03 save-load-time.md
	// 5-6): a save load's engine stream read in blocks bounded by the save file's body; default 1
	// (the owner's decision D385; D255: each default is the owner's call)
	{"Performance", "SaveStreamReadAhead", kTypeInt, 1, 0, 1,
	 "Reads a save in large blocks while it loads (faster loads with the 64-bit patch: on a huge\n"
	 "save about eight seconds less). The game's data are the same either way: the blocks are checked\n"
	 "against the save file, and on any difference the load goes on in small pieces.\n"
	 "Recommended: on (the default): faster loads, the same game.\n"
	 "  1 = on (default).\n"
	 "  0 = off: the save is read in small pieces, as before.",
	 kCatNone, NULL, "Faster save loading (read in blocks)", NULL, 0, kLiveNextLoad, kMpPictureOnly},
	// id 59 (ticket 5297, upstream #13810 part one by the VP64 route, D255; research/03 upstream-13810-terrain-memory.md
	// 6 and 8): the proxy frees the EXE's start-up terrain pool reserve before each game (proxy_terrainpool.h). Default 0
	// until the owner's word on the live numbers (D255: each default is the owner's call)
	{"Memory", "FreeTerrainReserve", kTypeInt, 0, 0, 1,
	 "Frees the memory the game sets aside at start-up for the terrain of the largest map size\n"
	 "(178 MB) before each new game and each load, so that the game then takes only what the\n"
	 "map needs: about 125 MB less on a Standard map, 52 MB less on a Huge map. More room for the\n"
	 "game's 32-bit process on long games.\n"
	 "The map and the game are the same either way.\n"
	 "Recommended: on (the installer's setting), for the memory it frees.\n"
	 "  1 = on.\n"
	 "  0 = off (default): the game keeps the memory it set aside, as before.",
	 kCatNone, NULL, "Free unused terrain memory (more headroom)", NULL, 0, kLiveNextLoad, kMpPictureOnly},
	// id 60 (ticket 4989, epic 0455 X8; the ticket's "one [Extras] key, default 0, a visual addition under
	// EnableVisualAdditions"): a damaged aircraft trails smoke while it flies (srv_unit_damage_smoke.h)
	{"Extras", "AircraftDamageSmoke", kTypeInt, 0, 0, 1,
	 "Shows a damaged aircraft (at or below half its hit points) trailing the game's own fire and\n"
	 "smoke trail while it flies: on its way to and from an air strike, and on the flights that\n"
	 "AirInterceptPatrol and AirRebaseFlight draw. A parked aircraft does not smoke.\n"
	 "Needs ServerUnits = 1 and ServerCombat = 1.\n"
	 "Only the picture changes; the game's rules and saves do not.\n"
	 "  0 = off (default). 1 = on (also needs EnableVisualAdditions = 1).",
	 kCatVisual, NULL,
	 "Damaged aircraft trail smoke", NULL, 0, kLiveAtOnce, kMpPictureOnly},
	// id 61 (ticket 5512, fork #78; the ticket's "visual addition, default 0"): a wonder the game put over water moves to a
	// land corner of its class (srv_wonder_place.h)
	{"Extras", "WonderPlacement", kTypeInt, 0, 0, 1,
	 "Moves a wonder that the game puts beside a city partly in the water (such as the Pyramids\n"
	 "beside a coastal city) to a spot on land at the same distance from the city. Wonders that\n"
	 "stand on land stay where the game puts them; the choice is made once per city and does not\n"
	 "change while you play. Wonders inside the city and harbour wonders never move.\n"
	 "Needs ServerCities = 1.\n"
	 "Only the picture changes; the game's rules and saves do not.\n"
	 "  0 = off (default). 1 = on (also needs EnableVisualAdditions = 1).",
	 kCatVisual, NULL,
	 "Move wonders off the water", NULL, 0, kLiveRedraw, kMpPictureOnly},
	// id 62 (ticket 5548, fork #83's idea; the ticket's "kCatVisual, default 0 until the owner decides"): the war playlist
	// without the songs the peace playlist shares (proxy/src/proxy_music_state.h, exe-audio.md 15.8)
	{"Extras", "WarSongsOnly", kTypeInt, 0, 0, 1,
	 "While you are at war, plays only songs that belong to war: the game's war playlist\n"
	 "for your civilization also holds songs that its peace playlist plays (for Indonesia\n"
	 "18 of 44), and these are left out of the war playlist for the game. A civilization\n"
	 "with fewer than 4 war-only songs keeps its whole war playlist. The peace playlist and\n"
	 "the leader screens' music do not change.\n"
	 "Only the music changes; the game's rules and saves do not.\n"
	 "  0 = off (default). 1 = on (also needs EnableVisualAdditions = 1).",
	 kCatVisual, NULL,
	 "War songs only while at war", NULL, 0, kLiveAtOnce, kMpPictureOnly},
	// id 63 (ticket 5780, upstream #13810 part two by the VP64 route, D255; research/03 upstream-13810-terrain-memory.md
	// 9): the proxy packs the terrain blocks of one value after each map build (proxy_terrainpack.h). Default 0 until a
	// release decision of the owner
	{"Memory", "PackTerrain", kTypeInt, 0, 0, 1,
	 "Stores flat land and open sea more tightly in the game's memory after the map is built, so\n"
	 "that the game's 32-bit process has more room on long games and large maps.\n"
	 "The map and the game are the same either way. A change counts from the next game or load.\n"
	 "  0 = off (default): every piece of terrain keeps its own memory, as before.\n"
	 "  1 = on.",
	 kCatNone, NULL, "Pack flat terrain in memory (more headroom)", NULL, 0, kLiveNextLoad, kMpPictureOnly},
	// id 64 (ticket 5822, the find of 5807, fork #114, D255; research/04 ownership-and-ceiling.md 9.6 and 9.7): the number
	// of leaders' scenes the EXE keeps (proxy_scenes_kept.h). 0 = automatic, so that one default serves both systems: 1
	// under Wine/Proton, the EXE's own number on Windows until a slow disk has been measured
	{"Memory", "LeaderScenesKept", kTypeInt, 0, -1, 42,
	 "How many AI leaders' 3D scenes the game keeps in memory. With every game it loads the\n"
	 "scenes of up to 21 leaders and keeps them all, about 150 MB, also those of leaders you\n"
	 "never meet. With a smaller number it keeps only the ones you saw last and reads another\n"
	 "one from the disk when that leader's screen opens: about 0.15 seconds on a fast disk,\n"
	 "longer on a slow one. The leaders look the same.\n"
	 "If you have set MaxResidentScenes in the game's own GraphicsSettingsDX11.ini, yours is used.\n"
	 "Recommended: 0 (the default). With memory trouble in long games on Windows, try 1.\n"
	 "  0 = automatic (default): 1 on Linux and Mac (Wine, Proton), all of them on Windows.\n"
	 "  -1 = all of them, as the game does it.\n"
	 "  1 to 42 = at most this many, for example 1 or 4.",
	 kCatNone, NULL, "Leader scenes kept in memory", NULL, 0, kLiveNextLoad, kMpPictureOnly},
	// id 65 (ticket 5549, fork #83's idea; the ticket's "kCatVisual, default 0 until the owner decides"): the active
	// leader's war theme once when a war begins (proxy/src/proxy_music_state.h, exe-audio.md 15.8.4). A live change is
	// taken at the music's next poll (ticket 5924; group E before)
	{"Extras", "LeaderWarThemeAtWar", kTypeInt, 0, 0, 1,
	 "When a war begins, plays your leader's war theme once, then the war songs as usual.\n"
	 "The game plays your own leader's theme only as the first track after you start or\n"
	 "load a game, so a war that begins later switches straight to the war songs. With this\n"
	 "on, the switch to war starts with your leader's war theme. A later peace and a new war\n"
	 "play it again. The leader screens' music does not change.\n"
	 "Only the music changes; the game's rules and saves do not.\n"
	 "  0 = off (default). 1 = on (also needs EnableVisualAdditions = 1).",
	 kCatVisual, NULL,
	 "Leader's war theme when a war begins", NULL, 0, kLiveAtOnce, kMpPictureOnly},
	// id 66 (ticket 5872, K89, D255; research/02 renderer-handle-pools.md 6): a bugfix; default 1 since D432 (the owner,
	// 2026-12-21, ticket 5899; 0 before). The proxy reads it at each end of a game (proxy_wall_release_hook.cpp)
	{"Extras", "FixWallBuffers", kTypeInt, 1, 0, 1,
	 "Gives back the memory of the city walls when a game ends. The game forgets to, so each\n"
	 "load of another save leaves the walls of the old one behind. After many loads of large\n"
	 "maps without starting the game again (about 16 with 250 walled cities) it runs out, and\n"
	 "city walls and other things are missing or drawn wrong.\n"
	 "  1 = on (the default): the walls are given back at the end of each game\n"
	 "      (also needs EnableBugfixes = 1).\n"
	 "  0 = off: as the game.\n"
	 "The game's rules and saves do not change. A change counts from the next load.",
	 kCatBugfix, NULL,
	 "City walls' memory back after each game", NULL, 0, kLiveNextLoad, kMpPictureOnly},
	// id 67 (ticket 5874, D255; research/02 exe-audio.md 15.8.9): a bugfix; default 1 since D433 (the owner, 2026-12-21,
	// ticket 5905; 0 before). The proxy takes a live change at the music's next poll (ticket 5924; group E before)
	{"Extras", "FixMusicKeptSound", kTypeInt, 1, 0, 1,
	 "Ends the music's silences after a war is declared in a leader's screen. The game can then\n"
	 "keep the name of a song it has already let go, and a later song may end itself at once:\n"
	 "20 seconds without music, often more than once.\n"
	 "  1 = on (the default): the music forgets the song it let go\n"
	 "      (also needs EnableBugfixes = 1).\n"
	 "  0 = off: as the game.\n"
	 "The game's rules and saves do not change. A change counts at once.",
	 kCatBugfix, NULL,
	 "Music without silences after a war screen", NULL, 0, kLiveAtOnce, kMpPictureOnly},
	// id 68 (ticket 5701, follows 5677 and VP64 fork issue #102, CIVITAS-John's idea; D255: off until the owner's word;
	// research/05 terrain-surface.md 16): c5r::terrain::Options::factor2Grid. The server's ParseHostConfig reads it
	// (srv_render_host.cpp g_factor2Grid); a live change acts from the next frame, after one warm-up draw (group A)
	{"Renderer", "TerrainFactor2Grid", kTypeInt, 0, 0, 1,
	 "How the patch's 64-bit server draws the terrain's surface at the usual detail (needs\n"
	 "ServerRenderer = 1). The game draws it with the graphics card's tessellation stages; at\n"
	 "the usual tessellation factor 2 the server can draw the same points as one plain grid of\n"
	 "triangles instead. The picture is the same (checked pixel for pixel); the terrain takes\n"
	 "less time on the graphics card (1 to 30 % less on the three cards measured so far), and may\n"
	 "gain more where tessellation is slow (Wine on a Mac).\n"
	 "  0 = off (default): the tessellation stages, as the game.\n"
	 "  1 = on: the plain grid at factor 2; other factors and the overlay pass as before.",
	 kCatNone, NULL, "Terrain without tessellation stages", NULL, 0, kLiveAtOnce, kMpPictureOnly},
	// id 69 (ticket 5605, fork #90; research/03 ipc-design-and-measurements.md 8.7): a DLL Lua call of the lean shape
	// crosses as one fixed record (kRt_LuaCallLean, proxy_lua.cpp). Default 0 until the grade A series, the same map
	// twice, D24 and local_verify pass (MC #44183); then the MC sets the release default
	{"Performance", "LeanLuaCrossing", kTypeInt, 0, 0, 1,
	 "Whether the game's scripts (the interface, mods and map scripts) call the 64-bit server in a\n"
	 "shorter form when a call carries only numbers, true/false values or game objects such as a\n"
	 "plot or a unit. The answers are the same; each such call takes less processor time.\n"
	 "  1 = on: the shorter form where a call fits it.\n"
	 "  0 = off (default): every call in the general form, as in earlier versions.",
	 kCatNone, NULL, "Shorter script calls to the server (speedup)", NULL, 0, kLiveNextStart, kMpMustMatch},
	// ids 70-74 (ticket 5645, epic 5628, D420): the working parts of the port of OberjarlMagnus's build "VP64 Multithreaded
	// AI"; each default 0 until the owner's word (D255)
	{"Performance", "SaveWriteBlocks", kTypeInt, 0, 0, 1,
	 "Experimental. The game writes its saves in larger pieces instead of value by value. The\n"
	 "save files are the same. Writing a save takes about 5 % less time (measured on a huge map\n"
	 "without a game window); turns are not shorter. Acts in single player only. Adapted from\n"
	 "OberjarlMagnus's build \"VP64 Multithreaded AI\".\n"
	 "  0 = off (default): saves are written as before.\n"
	 "  1 = on.",
	 kCatNone, NULL, "Write saves in blocks (experimental)", NULL, 0, kLiveNextStart, kMpPictureOnly},
	{"Performance", "BackgroundAutosave", kTypeInt, 0, 0, 1,
	 "Experimental. The autosave after each turn is first written uncompressed, and compressed in\n"
	 "the background while the game goes on. The finished file is the one the game writes. With\n"
	 "AutosaveBufferReuse also on, that autosave holds the game up 0.26 s less (measured on one\n"
	 "PC, a large map at turn 200). Acts in single player only.\n"
	 "If your drive writes a save more slowly than this option saves time, the patch notices it\n"
	 "after one autosave, goes back to the game's normal way until you restart, and says so in\n"
	 "its log.\n"
	 "Adapted from OberjarlMagnus's build \"VP64 Multithreaded AI\".\n"
	 "  0 = off (default): the game waits while the autosave is compressed, as before.\n"
	 "  1 = on.",
	 kCatNone, NULL, "Background autosave (experimental)", NULL, 0, kLiveNextStart, kMpPictureOnly},
	{"Performance", "AutosaveBufferReuse", kTypeInt, 0, 0, 1,
	 "Experimental. The 64-bit server keeps one piece of memory (at most 64 MB) for the autosave\n"
	 "after each turn instead of asking for new memory for every part of it. The save files are the\n"
	 "same. Its time was measured only together with BackgroundAutosave. Acts in single player\n"
	 "only. Adapted from OberjarlMagnus's build \"VP64 Multithreaded AI\".\n"
	 "  0 = off (default): new memory for every part, as before.\n"
	 "  1 = on.",
	 kCatNone, NULL, "Keep the autosave's memory (experimental)", NULL, 0, kLiveNextStart, kMpPictureOnly},
	{"Performance", "EndTurnQuickTick", kTypeInt, 0, 0, 1,
	 "Experimental. After you press End Turn the game asks at once whether the turn can end,\n"
	 "instead of waiting for its next tenth of a second. The wait between End Turn and the other\n"
	 "players' moves is 0.14 to 0.17 s shorter (measured on one PC, a huge map). In that short time\n"
	 "your units' moves may look faster. Acts in single player only, and not with\n"
	 "AiUpdateTickMs at -1.\n"
	 "Adapted from OberjarlMagnus's build \"VP64 Multithreaded AI\".\n"
	 "  0 = off (default): the game's own pace after End Turn.\n"
	 "  1 = on.",
	 kCatNone, NULL, "Shorter wait after End Turn (experimental)", NULL, 0, kLiveAtOnce, kMpPictureOnly},
	{"Performance", "BakeFreshFirst", kTypeInt, 0, 0, 1,
	 "Experimental. After a load the patch's 64-bit server first paints the land that has no\n"
	 "picture yet, and renews land it has already painted afterwards. The last piece of land got its\n"
	 "first picture 9.5 s sooner (measured on one PC, a huge map); the work as a whole is not\n"
	 "shorter, and land in view may show an older picture a little longer. The animals on a pasture\n"
	 "may stand differently. Needs ServerRenderer = 1, and acts only while the whole map is kept\n"
	 "painted (BakedTileCameraRadius = -1).\n"
	 "Adapted from OberjarlMagnus's build \"VP64 Multithreaded AI\".\n"
	 "  0 = off (default): the order as before.\n"
	 "  1 = on.",
	 kCatNone, NULL, "Paint new land first (experimental)", NULL, 0, kLiveNextStart, kMpPictureOnly},
	// id 75 (ticket 6046, epic 5393): the sync checks of 5438 to 5440 and the peer check in front of them, one key. The one
	// row of [Multiplayer]. Default 0 until the owner's word
	{"Multiplayer", "SyncCheck", kTypeInt, 0, 0, 1,
	 "For testing in multiplayer games. Switches on Vox Populi's own checks for whether the games of\n"
	 "all players still agree. When a check finds a difference, a chat line tells everyone, and the\n"
	 "values in question are taken from the player they belong to. After such a repair the games may\n"
	 "still differ in other values. The checks do not cover everything; gold, for example, is not\n"
	 "among the values they compare.\n"
	 "Every player needs the same VP64 build and this option on; otherwise the game runs without\n"
	 "the checks, as before. Does nothing in single player.\n"
	 "  0 = off (default): no checks, as before.\n"
	 "  1 = on.",
	 kCatNone, NULL, "Check that all games agree (multiplayer)", NULL, 0, kLiveNextStart, kMpMustMatch},
};
#if defined(__clang__)
#pragma clang diagnostic pop
#endif

// Ticket 0680: the text options (vp64_options.h, TextId). Their sections come after the whole-number ones and before
// [Extras] in the default file.
const TextDef kTextDefs[kTextCount] = {
	{"Shell", "WindowTitlePrefix", "[VP64] ",
	 "Text put in front of the game window's title while the patch runs, so that the taskbar\n"
	 "and Alt+Tab show that the game runs with the patch. Keep the double quotes: they keep the\n"
	 "space at the end. With the patch switched off the title is the game's own.\n"
	 "Nothing in play changes.\n"
	 "  \"[VP64] \" = the default: the title reads \"[VP64] Sid Meier's Civilization V (DX11)\".\n"
	 "  \"\" = the game's own title, unchanged. At most 64 characters.",
	 // ticket 0745 (G1): the installer's options page shows this row as a checkbox with this title (ticked = the
	 // default text, unticked = ""); was "Window title prefix" until 2026-11-25
	 "Show [VP64] in the window title", kLiveAtOnce, kMpPictureOnly},
};

const char kExtrasSection[] = "Extras";
const char kExtrasComment[] =
	"; Extras are optional changes to what the patch draws and, as gameplay changes, to how the game\r\n"
	"; plays. Each one is used only when its category switch below AND its own line are both 1. Fixes\r\n"
	"; are on by default; visual additions are off until you switch them on (the installer asks);\r\n"
	"; gameplay changes are off until you switch them on. Every extra is described in OPTIONS.md.\r\n";

const char kHeader[] =
	"; VP64Options.ini - options of the Vox Populi 64-bit patch.\r\n"
	";\r\n"
	"; Edit this file with any text editor (Notepad is fine) while the game is closed;\r\n"
	"; the patch reads it when the game starts.\r\n"
	";\r\n"
	"; Lines that start with ; are comments. Every option below is shown at its default value,\r\n"
	"; commented out. To change one, delete the ; at the start of its line and edit the value.\r\n"
	"; An option that is missing, or has a value the patch cannot use, takes its default;\r\n"
	"; the patch's log (vpproxy.log) names every line it did not understand.\r\n"
	"; Delete this file to get a fresh copy with the current defaults at the next start.\r\n"
	"; Every option is described in OPTIONS.md, shipped with the patch.\r\n";

char Lower(char c) { return (c >= 'A' && c <= 'Z') ? (char)(c - 'A' + 'a') : c; }

bool EqualNoCase(const char* a, size_t alen, const char* b)
{
	const size_t blen = strlen(b);
	if (alen != blen) return false;
	for (size_t i = 0; i < alen; ++i)
		if (Lower(a[i]) != Lower(b[i])) return false;
	return true;
}

bool IsSpace(char c) { return c == ' ' || c == '\t'; }

void Trim(const char* text, size_t& s, size_t& e)
{
	while (s < e && IsSpace(text[s])) ++s;
	while (e > s && IsSpace(text[e - 1])) --e;
}

bool SectionKnown(const char* name, size_t len)
{
	for (int i = 0; i < kCount; ++i)
		if (EqualNoCase(name, len, kDefs[i].section)) return true;
	for (int i = 0; i < kTextCount; ++i)
		if (EqualNoCase(name, len, kTextDefs[i].section)) return true;
	return false;
}

// Shown text is cut to this many bytes in warnings.
const int kShow = 80;
int ShowLen(size_t n) { return n > (size_t)kShow ? kShow : (int)n; }

struct Warner
{
	WarnFn fn;
	void* ctx;
	unsigned count;
	void operator()(const char* fmt, ...)
	{
		++count;
		if (!fn) return;
		char buf[640];
		va_list ap;
		va_start(ap, fmt);
		_vsnprintf_s(buf, sizeof(buf), _TRUNCATE, fmt, ap);
		va_end(ap);
		fn(ctx, buf);
	}
};

// A whole number: optional sign, 1 to 9 digits, nothing else (so no overflow in an int).
bool ParseInt(const char* v, size_t n, int& out)
{
	size_t i = 0;
	bool neg = false;
	if (i < n && (v[i] == '+' || v[i] == '-'))
	{
		neg = v[i] == '-';
		++i;
	}
	if (i == n || n - i > 9) return false;
	int x = 0;
	for (; i < n; ++i)
	{
		if (v[i] < '0' || v[i] > '9') return false;
		x = x * 10 + (v[i] - '0');
	}
	out = neg ? -x : x;
	return true;
}

// Appends to a bounded buffer; len counts everything, written or not.
struct Appender
{
	char* buf;
	size_t cap, len;
	void Put(const char* s, size_t n)
	{
		for (size_t i = 0; i < n; ++i, ++len)
			if (buf && len + 1 < cap) buf[len] = s[i];
	}
	void Put(const char* s) { Put(s, strlen(s)); }
	void Finish()
	{
		if (buf && cap) buf[len < cap ? len : cap - 1] = 0;
	}
};
}  // namespace

// ================================================================================================ the options
const Def& Definition(Id id) { return kDefs[id]; }

unsigned char CategoryOf(const Def& d, int v)
{
	if (!d.valueCategory || v == 0 || v < d.minValue || v > d.maxValue) return d.category;
	return d.valueCategory[v - d.minValue];
}

const char* LiveGroupLetter(unsigned char group)
{
	static const char* const kLetters[] = {"?", "A", "B", "C", "D", "E"};
	return group <= kLiveNextStart ? kLetters[group] : "?";
}

const char* MultiplayerName(unsigned char mp)
{
	static const char* const kNames[] = {"?", "must match", "picture only", "unknown"};
	return mp <= kMpUnknown ? kNames[mp] : "?";
}

Id FindKey(const char* key, size_t len)
{
	for (int i = 0; i < kCount; ++i)
		if (kDefs[i].key[0] && EqualNoCase(key, len, kDefs[i].key)) return (Id)i;   // a reserved id (empty key): never
	return kCount;
}

const TextDef& TextDefinition(TextId id) { return kTextDefs[id]; }

TextId FindTextKey(const char* key, size_t len)
{
	for (int i = 0; i < kTextCount; ++i)
		if (EqualNoCase(key, len, kTextDefs[i].key)) return (TextId)i;
	return kTextCount;
}

bool TextValueValid(const char* value, size_t len, const char** why)
{
	const char* dummy = NULL;
	const char** w = why ? why : &dummy;
	if (len > (size_t)kMaxTextBytes)
	{
		*w = "longer than 64 bytes";
		return false;
	}
	for (size_t i = 0; i < len;)
	{
		const unsigned char c = (unsigned char)value[i];
		if (c < 0x20 || c == 0x7F)
		{
			*w = "a control character";
			return false;
		}
		if (c < 0x80)
		{
			++i;
			continue;
		}
		// UTF-8: the lead byte's length, continuation bytes 10xxxxxx, no overlong form, no surrogate, at most U+10FFFF
		size_t n = 0;
		unsigned cp = 0;
		if (c >= 0xC2 && c <= 0xDF) n = 2, cp = c & 0x1F;
		else if (c >= 0xE0 && c <= 0xEF) n = 3, cp = c & 0x0F;
		else if (c >= 0xF0 && c <= 0xF4) n = 4, cp = c & 0x07;
		if (!n || i + n > len)
		{
			*w = "not valid UTF-8";
			return false;
		}
		for (size_t k = 1; k < n; ++k)
		{
			const unsigned char cc = (unsigned char)value[i + k];
			if ((cc & 0xC0) != 0x80)
			{
				*w = "not valid UTF-8";
				return false;
			}
			cp = (cp << 6) | (cc & 0x3F);
		}
		if ((n == 3 && (cp < 0x800 || (cp >= 0xD800 && cp <= 0xDFFF))) || (n == 4 && (cp < 0x10000 || cp > 0x10FFFF)))
		{
			*w = "not valid UTF-8";
			return false;
		}
		if (cp >= 0x80 && cp < 0xA0)
		{
			*w = "a control character";
			return false;
		}
		i += n;
	}
	return true;
}

void Options::SetDefaults()
{
	for (int i = 0; i < kCount; ++i)
	{
		value[i] = kDefs[i].defaultValue;
		fromFile[i] = 0;
	}
	for (int i = 0; i < kTextCount; ++i)
	{
		strcpy_s(text[i], sizeof(text[i]), kTextDefs[i].defaultValue);
		textFromFile[i] = 0;
	}
}

// ================================================================================================ parsing
unsigned Parse(const char* text, size_t len, Options& out, WarnFn warn, void* ctx)
{
	out.SetDefaults();
	Warner w = {warn, ctx, 0};
	if (!text) len = 0;
	size_t i = 0;
	if (len >= 3 && (unsigned char)text[0] == 0xEF && (unsigned char)text[1] == 0xBB && (unsigned char)text[2] == 0xBF)
		i = 3;
	unsigned lineNo = 0;
	bool inSection = false;
	char section[64] = {0};
	size_t sectionLen = 0;
	unsigned lastLine[kCount];
	for (int k = 0; k < kCount; ++k) lastLine[k] = 0;
	unsigned lastTextLine[kTextCount];  // ticket 0680
	for (int k = 0; k < kTextCount; ++k) lastTextLine[k] = 0;
	while (i < len)
	{
		++lineNo;
		size_t s = i;
		while (i < len && text[i] != '\n' && text[i] != '\r') ++i;
		size_t e = i;
		if (i < len) i += (text[i] == '\r' && i + 1 < len && text[i + 1] == '\n') ? 2 : 1;
		Trim(text, s, e);
		if (s == e || text[s] == ';' || text[s] == '#') continue;
		if (text[s] == '[')
		{
			if (text[e - 1] != ']' || e - s < 2)
			{
				w("line %u: '%.*s': a section header must end with ']' (ignored)", lineNo, ShowLen(e - s), text + s);
				continue;
			}
			size_t ns = s + 1, ne = e - 1;
			Trim(text, ns, ne);
			sectionLen = ne - ns < sizeof(section) - 1 ? ne - ns : sizeof(section) - 1;
			memcpy(section, text + ns, sectionLen);
			section[sectionLen] = 0;
			inSection = true;
			if (!SectionKnown(text + ns, ne - ns))
				w("line %u: [%.*s]: no option belongs to this section; its keys are still read", lineNo,
				  ShowLen(ne - ns), text + ns);
			continue;
		}
		size_t eq = s;
		while (eq < e && text[eq] != '=') ++eq;
		if (eq == e)
		{
			w("line %u: '%.*s': not a comment, a [section] or key = value (ignored)", lineNo, ShowLen(e - s), text + s);
			continue;
		}
		size_t ks = s, ke = eq;
		Trim(text, ks, ke);
		size_t vs = eq + 1, ve = e;
		Trim(text, vs, ve);
		const size_t rawVs = vs, rawVe = ve;  // ticket 0680: a text option reads its quoted value from here
		// inline comment: ';' or '#' at the start of the value or after a space or tab
		for (size_t c = vs; c < ve; ++c)
			if ((text[c] == ';' || text[c] == '#') && (c == vs || IsSpace(text[c - 1])))
			{
				ve = c;
				Trim(text, vs, ve);
				break;
			}
		if (ve - vs >= 2 && text[vs] == '"' && text[ve - 1] == '"')
		{
			++vs;
			--ve;
			Trim(text, vs, ve);
		}
		if (ks == ke)
		{
			w("line %u: '%.*s': no key before '=' (ignored)", lineNo, ShowLen(e - s), text + s);
			continue;
		}
		const Id id = FindKey(text + ks, ke - ks);
		if (id == kCount)
		{
			const TextId tid = FindTextKey(text + ks, ke - ks);
			if (tid == kTextCount)
			{
				w("line %u: unknown option '%.*s' (ignored)", lineNo, ShowLen(ke - ks), text + ks);
				continue;
			}
			// Ticket 0680: a text option. Quoted: exactly what stands between the quotes; after the closing quote only
			// blanks or a comment. Unquoted: the value as every other option reads it (trimmed, inline comment cut).
			const TextDef& td = kTextDefs[tid];
			if (!inSection)
				w("line %u: %s comes before any section; it belongs in [%s] and is read anyway", lineNo, td.key, td.section);
			else if (!EqualNoCase(section, sectionLen, td.section))
				w("line %u: %s belongs in [%s], not [%s]; it is read anyway", lineNo, td.key, td.section, section);
			if (lastTextLine[tid])
				w("line %u: %s is set again (first on line %u); the last one counts", lineNo, td.key, lastTextLine[tid]);
			lastTextLine[tid] = lineNo;
			size_t ts = vs, te = ve;
			const char* bad = NULL;
			if (rawVs < rawVe && text[rawVs] == '"')
			{
				size_t q = rawVs + 1;
				while (q < rawVe && text[q] != '"') ++q;
				if (q == rawVe)
					bad = "has no closing double quote";
				else
				{
					size_t r = q + 1;
					while (r < rawVe && IsSpace(text[r])) ++r;
					if (r < rawVe && text[r] != ';' && text[r] != '#')
						bad = "has text after its closing double quote";
					ts = rawVs + 1;
					te = q;
				}
			}
			const char* why = NULL;
			if (!bad && !TextValueValid(text + ts, te - ts, &why)) bad = why;
			if (bad)
			{
				w("line %u: %s = %.*s: %s; the default \"%s\" is used", lineNo, td.key, ShowLen(rawVe - rawVs), text + rawVs,
				  bad, td.defaultValue);
				strcpy_s(out.text[tid], sizeof(out.text[tid]), td.defaultValue);
				out.textFromFile[tid] = 0;
			}
			else
			{
				memcpy(out.text[tid], text + ts, te - ts);
				out.text[tid][te - ts] = 0;
				out.textFromFile[tid] = 1;
			}
			continue;
		}
		const Def& d = kDefs[id];
		if (!inSection)
			w("line %u: %s comes before any section; it belongs in [%s] and is read anyway", lineNo, d.key, d.section);
		else if (!EqualNoCase(section, sectionLen, d.section))
			w("line %u: %s belongs in [%s], not [%s]; it is read anyway", lineNo, d.key, d.section, section);
		if (lastLine[id])
			w("line %u: %s is set again (first on line %u); the last one counts", lineNo, d.key, lastLine[id]);
		lastLine[id] = lineNo;
		int v = 0;
		if (vs == ve)
		{
			w("line %u: %s has no value; the default %d is used", lineNo, d.key, d.defaultValue);
			out.value[id] = d.defaultValue;
			out.fromFile[id] = 0;
		}
		else if (!ParseInt(text + vs, ve - vs, v) || v < d.minValue || v > d.maxValue)
		{
			w("line %u: %s = %.*s: not a whole number from %d to %d; the default %d is used", lineNo, d.key,
			  ShowLen(ve - vs), text + vs, d.minValue, d.maxValue, d.defaultValue);
			out.value[id] = d.defaultValue;
			out.fromFile[id] = 0;
		}
		else
		{
			out.value[id] = v;
			out.fromFile[id] = 1;
		}
	}
	return w.count;
}

namespace
{
// An option's help as comment lines.
void PutHelp(Appender& a, const char* help)
{
	for (const char* p = help; *p;)
	{
		const char* nl = strchr(p, '\n');
		const size_t n = nl ? (size_t)(nl - p) : strlen(p);
		a.Put("; ");
		a.Put(p, n);
		a.Put("\r\n");
		p += n + (nl ? 1 : 0);
	}
}

// One option's help as comments and its commented default line.
void PutOption(Appender& a, const Def& d)
{
	PutHelp(a, d.help);
	char line[160];
	_snprintf_s(line, sizeof(line), _TRUNCATE, "; %s = %d\r\n", d.key, d.defaultValue);
	a.Put(line);
}
}  // namespace

size_t DefaultFileText(char* buf, size_t cap)
{
	Appender a = {buf, cap, 0};
	a.Put(kHeader);
	const char* lastSection = "";
	for (int i = 0; i < kCount; ++i)
	{
		const Def& d = kDefs[i];
		if (!d.key[0] || d.testOnly) continue;   // a reserved id (ticket 4875: id 11 on this branch); a test value (4983)
		if (strcmp(d.section, kExtrasSection) == 0) continue;   // [Extras] comes last, as one block (ticket 4931)
		if (strcmp(d.section, lastSection) != 0)
		{
			a.Put("\r\n[");
			a.Put(d.section);
			a.Put("]\r\n");
			lastSection = d.section;
		}
		else
			a.Put("\r\n");
		PutOption(a, d);
	}
	// Ticket 0680: the text options, after the whole-number sections, each value in double quotes.
	for (int i = 0; i < kTextCount; ++i)
	{
		const TextDef& d = kTextDefs[i];
		if (strcmp(d.section, lastSection) != 0)
		{
			a.Put("\r\n[");
			a.Put(d.section);
			a.Put("]\r\n");
			lastSection = d.section;
		}
		else
			a.Put("\r\n");
		PutHelp(a, d.help);
		char line[160];
		_snprintf_s(line, sizeof(line), _TRUNCATE, "; %s = \"%s\"\r\n", d.key, d.defaultValue);
		a.Put(line);
	}
	// [Extras] once, at the end (design 1.5, Q5): the switches, then the bugfixes, then the visual additions, then the
	// gameplay changes (ticket 0787), each by id,
	// except that the road options (keys starting with "Road", and since ticket 0807 "Rail") close their category together
	// (the owner, 2026-11-23, one-off 9081: RoadLayout beside RoadJunction and RoadJitter; the installer's page follows this
	// order).
	a.Put("\r\n[");
	a.Put(kExtrasSection);
	a.Put("]\r\n");
	a.Put(kExtrasComment);
	const unsigned char order[] = {kCatSwitch, kCatBugfix, kCatVisual, kCatGameplay};
	for (size_t c = 0; c < sizeof(order); ++c)
		for (int roads = 0; roads < 2; ++roads)
			for (int i = 0; i < kCount; ++i)
			{
				const Def& d = kDefs[i];
				if (!d.key[0] || d.testOnly || d.category != order[c] || strcmp(d.section, kExtrasSection) != 0) continue;
				const bool roadKey = strncmp(d.key, "Road", 4) == 0 || strncmp(d.key, "Rail", 4) == 0;   // 0807: Rail* too
				if (roadKey != (roads == 1)) continue;
				a.Put("\r\n");
				PutOption(a, d);
			}
	a.Finish();
	return a.len;
}

// ================================================================================================ extras (ticket 4931)
namespace
{
Id SwitchOf(unsigned char category)
{
	return category == kCatBugfix ? kEnableBugfixes : category == kCatVisual ? kEnableVisualAdditions
	                                              : category == kCatGameplay ? kEnableGameplayChanges : kCount;
}

bool IsExtraRow(const Def& d)
{
	return d.key && d.key[0] && (d.category == kCatBugfix || d.category == kCatVisual || d.category == kCatGameplay);
}

ExtraState NotAnExtra()
{
	ExtraState s = {false, 0, kExtraNotAnExtra, kCount};
	return s;
}

// depth bounds the needs chain at run time (a unit test forbids cycles; this keeps a broken table from recursing).
ExtraState ExtraAt(const Options& o, Id id, int depth)
{
	if ((int)id < 0 || (int)id >= (int)kCount || !IsExtraRow(kDefs[id])) return NotAnExtra();
	const Def& d = kDefs[id];
	ExtraState need = NotAnExtra();
	const ExtraState* needp = NULL;
	if (d.needsKey)
	{
		const Id nid = FindKey(d.needsKey, strlen(d.needsKey));
		if (nid != kCount && nid != id && depth < 8)
		{
			need = ExtraAt(o, nid, depth + 1);
			needp = &need;
		}
	}
	ExtraState s = ExtraOf(d, o.value[id], needp, o);
	if (s.decidedBy == kCount && (s.why == kExtraOn || s.why == kExtraFlagOff)) s.decidedBy = id;
	return s;
}
}  // namespace

ExtraState ExtraOf(const Def& d, int ownValue, const ExtraState* need, const Options& o)
{
	if (!IsExtraRow(d)) return NotAnExtra();
	// ticket 4940: the switch of the value's category (RoadLayout = 2 is a visual addition: its switch off gives stock, 0)
	Id sw = SwitchOf(CategoryOf(d, ownValue));
	if (sw == kCount) sw = SwitchOf(d.category);   // a broken per-value entry: the row's own switch decides (the safe side)
	ExtraState s = {false, 0, kExtraOn, kCount};
	if (o.value[sw] == 0)
	{
		s.why = kExtraCategoryOff;
		s.decidedBy = sw;
	}
	else if (ownValue == 0)
		s.why = kExtraFlagOff;
	else if (d.needsKey && (!need || !need->on))
	{
		s.why = kExtraNeedsOff;
		s.decidedBy = FindKey(d.needsKey, strlen(d.needsKey));
	}
	else
	{
		s.on = true;
		s.value = ownValue;
	}
	return s;
}

ExtraState Extra(const Options& o, Id id) { return ExtraAt(o, id, 0); }

size_t DescribeExtraOf(const Def& d, int ownValue, bool ownFromFile, const ExtraState& s, const Options& o, char* buf,
                       size_t cap)
{
	char line[400];
	const char* key = d.key && d.key[0] ? d.key : "(no key)";
	const char* src = ownFromFile ? "from the file" : "default";
	// ticket 4940: the value's category (CategoryOf), as ExtraOf decides
	const unsigned char cat = SwitchOf(CategoryOf(d, ownValue)) != kCount ? CategoryOf(d, ownValue) : d.category;
	const Id sw = SwitchOf(cat);
	if (s.why == kExtraNotAnExtra || sw == kCount)
		_snprintf_s(line, sizeof(line), _TRUNCATE, "%s: not an extra", key);
	else
	{
		const char* swSrc = o.fromFile[sw] ? "from the file" : "default";
		const char* catName = cat == kCatBugfix ? "bugfix" : cat == kCatVisual ? "visual addition" : "gameplay change";
		switch (s.why)
		{
		case kExtraOn:
			_snprintf_s(line, sizeof(line), _TRUNCATE, "%s: in effect (%s = %d %s; %s = %d %s)", key, key, ownValue, src,
			            kDefs[sw].key, o.value[sw], swSrc);
			break;
		case kExtraCategoryOff:
			if (d.valueCategory && ownValue != 0)   // ticket 4940: name the value whose category it is
				_snprintf_s(line, sizeof(line), _TRUNCATE, "%s: off: %s = %d (%s) switches off every %s (%s = %d is one)", key,
				            kDefs[sw].key, o.value[sw], swSrc, catName, key, ownValue);
			else
				_snprintf_s(line, sizeof(line), _TRUNCATE, "%s: off: %s = %d (%s) switches off every %s", key, kDefs[sw].key,
				            o.value[sw], swSrc, catName);
			break;
		case kExtraNeedsOff:
			_snprintf_s(line, sizeof(line), _TRUNCATE, "%s: off: it needs %s, which is off", key,
			            d.needsKey ? d.needsKey : "(none)");
			break;
		default:  // kExtraFlagOff
			_snprintf_s(line, sizeof(line), _TRUNCATE, "%s: off: %s = %d (%s)", key, key, ownValue, src);
			break;
		}
	}
	Appender a = {buf, cap, 0};
	a.Put(line);
	a.Finish();
	return a.len;
}

size_t DescribeExtra(const Options& o, Id id, char* buf, size_t cap)
{
	if ((int)id < 0 || (int)id >= (int)kCount || !kDefs[id].key[0])
	{
		char line[64];
		_snprintf_s(line, sizeof(line), _TRUNCATE, "option %d: not an extra", (int)id);
		Appender a = {buf, cap, 0};
		a.Put(line);
		a.Finish();
		return a.len;
	}
	return DescribeExtraOf(kDefs[id], o.value[id], o.fromFile[id] != 0, Extra(o, id), o, buf, cap);
}

size_t DescribeSwitches(const Options& o, char* buf, size_t cap)
{
	char line[240];
	_snprintf_s(line, sizeof(line), _TRUNCATE, "%s = %d (%s), %s = %d (%s), %s = %d (%s)", kDefs[kEnableBugfixes].key,
	            o.value[kEnableBugfixes], o.fromFile[kEnableBugfixes] ? "from the file" : "default",
	            kDefs[kEnableVisualAdditions].key, o.value[kEnableVisualAdditions],
	            o.fromFile[kEnableVisualAdditions] ? "from the file" : "default", kDefs[kEnableGameplayChanges].key,
	            o.value[kEnableGameplayChanges], o.fromFile[kEnableGameplayChanges] ? "from the file" : "default");
	Appender a = {buf, cap, 0};
	a.Put(line);
	a.Finish();
	return a.len;
}

// Ticket 0797's rule, shared since ticket 4988: an extra that acts only where the server owns each fight's clock (route S):
// its own state, then ServerRenderer, ServerUnits and ServerCombat = 1. Returns its value in force, 0 when off.
static int RouteSExtraState(const Options& o, Id id, char* buf, size_t cap)
{
	const ExtraState s = Extra(o, id);
	char line[400];
	int v = 0;
	if (!s.on)
		DescribeExtra(o, id, line, sizeof(line));
	else if (o.value[kServerRenderer] == 0)
		_snprintf_s(line, sizeof(line), _TRUNCATE, "%s: off: %s = %d (%s): the game draws the map and the units",
		            kDefs[id].key, kDefs[kServerRenderer].key, o.value[kServerRenderer],
		            o.fromFile[kServerRenderer] ? "from the file" : "default");
	else if (o.value[kServerUnits] == 0)
		_snprintf_s(line, sizeof(line), _TRUNCATE, "%s: off: %s = %d (%s): the game draws the units",
		            kDefs[id].key, kDefs[kServerUnits].key, o.value[kServerUnits],
		            o.fromFile[kServerUnits] ? "from the file" : "default");
	else if (o.value[kServerCombat] == 0)
		_snprintf_s(line, sizeof(line), _TRUNCATE, "%s: off: %s = %d (%s): the game times the fights",
		            kDefs[id].key, kDefs[kServerCombat].key, o.value[kServerCombat],
		            o.fromFile[kServerCombat] ? "from the file" : "default");
	else
	{
		DescribeExtra(o, id, line, sizeof(line));
		v = s.value;
	}
	Appender a = {buf, cap, 0};
	a.Put(line);
	a.Finish();
	return v;
}

int QuickCombatAnimationsState(const Options& o, char* buf, size_t cap)
{
	return RouteSExtraState(o, kQuickCombatAnimations, buf, cap);
}

// Ticket 4988: the cap in seconds (0 = off)
int AirAnimationMaxSecondsState(const Options& o, char* buf, size_t cap)
{
	return RouteSExtraState(o, kAirAnimationMaxSeconds, buf, cap);
}

// ================================================================================================ files
LoadStatus LoadFile(const wchar_t* path, Options& out, WarnFn warn, void* ctx, unsigned* warnings)
{
	out.SetDefaults();
	Warner w = {warn, ctx, 0};
	LoadStatus st = kLoaded;
	HANDLE h = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL,
	                       OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
	char* data = NULL;
	char* conv = NULL;
	if (h == INVALID_HANDLE_VALUE)
	{
		const DWORD err = GetLastError();
		if (err == ERROR_FILE_NOT_FOUND || err == ERROR_PATH_NOT_FOUND)
			st = kMissing;
		else
		{
			w("cannot open the file: error %lu; every option takes its default", (unsigned long)err);
			st = kUnreadable;
		}
	}
	else
	{
		LARGE_INTEGER size;
		DWORD got = 0;
		if (!GetFileSizeEx(h, &size))
		{
			w("cannot read the file's size: error %lu; every option takes its default", (unsigned long)GetLastError());
			st = kUnreadable;
		}
		else if (size.QuadPart > kMaxFileBytes)
		{
			w("the file is %I64d bytes, more than the %d an options file may have; it is not read and every option "
			  "takes its default", size.QuadPart, (int)kMaxFileBytes);
			st = kTooLarge;
		}
		else if ((data = (char*)HeapAlloc(GetProcessHeap(), 0, (SIZE_T)size.QuadPart + 1)) == NULL)
		{
			w("out of memory reading the file; every option takes its default");
			st = kUnreadable;
		}
		else if (!ReadFile(h, data, (DWORD)size.QuadPart, &got, NULL) || got != (DWORD)size.QuadPart)
		{
			w("cannot read the file: error %lu; every option takes its default", (unsigned long)GetLastError());
			st = kUnreadable;
		}
		CloseHandle(h);
		if (st == kLoaded)
		{
			const char* text = data;
			size_t len = got;
			if (len >= 2 && (unsigned char)data[0] == 0xFE && (unsigned char)data[1] == 0xFF)
			{
				w("the file is saved as UTF-16 big-endian, which the patch does not read; save it as UTF-8 or ANSI. "
				  "Every option takes its default");
				st = kUnreadable;
			}
			else if (len >= 2 && (unsigned char)data[0] == 0xFF && (unsigned char)data[1] == 0xFE)
			{
				// UTF-16LE with a byte order mark (Notepad's "Unicode"): convert to UTF-8.
				const int wn = (int)((len - 2) / 2);
				const wchar_t* ws = (const wchar_t*)(data + 2);
				const int need = wn ? WideCharToMultiByte(CP_UTF8, 0, ws, wn, NULL, 0, NULL, NULL) : 0;
				if (wn && (need <= 0 || (conv = (char*)HeapAlloc(GetProcessHeap(), 0, (SIZE_T)need)) == NULL ||
				           WideCharToMultiByte(CP_UTF8, 0, ws, wn, conv, need, NULL, NULL) != need))
				{
					w("cannot convert the UTF-16 file to UTF-8; every option takes its default");
					st = kUnreadable;
				}
				else
				{
					text = conv;
					len = (size_t)need;
				}
			}
			if (st == kLoaded) w.count += Parse(text, len, out, warn, ctx);
		}
	}
	if (st != kLoaded) out.SetDefaults();
	if (conv) HeapFree(GetProcessHeap(), 0, conv);
	if (data) HeapFree(GetProcessHeap(), 0, data);
	if (warnings) *warnings = w.count;
	return st;
}

CreateStatus CreateDefaultFile(const wchar_t* path, unsigned long* error)
{
	if (error) *error = 0;
	const size_t n = DefaultFileText(NULL, 0);
	char* text = (char*)HeapAlloc(GetProcessHeap(), 0, n + 1);
	if (!text)
	{
		if (error) *error = ERROR_NOT_ENOUGH_MEMORY;
		return kCreateFailed;
	}
	DefaultFileText(text, n + 1);
	HANDLE h = CreateFileW(path, GENERIC_WRITE, 0, NULL, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, NULL);
	if (h == INVALID_HANDLE_VALUE)
	{
		const DWORD err = GetLastError();
		HeapFree(GetProcessHeap(), 0, text);
		if (err == ERROR_FILE_EXISTS || err == ERROR_ALREADY_EXISTS) return kExists;
		if (error) *error = err;
		return kCreateFailed;
	}
	DWORD put = 0;
	const BOOL ok = WriteFile(h, text, (DWORD)n, &put, NULL) && put == (DWORD)n;
	const DWORD err = ok ? 0 : GetLastError();
	CloseHandle(h);
	HeapFree(GetProcessHeap(), 0, text);
	if (!ok)
	{
		DeleteFileW(path);  // never leave a half-written file behind: the next start tries again
		if (error) *error = err ? err : ERROR_WRITE_FAULT;
		return kCreateFailed;
	}
	return kCreated;
}

PathSource DefaultPath(wchar_t* buf, size_t cap)
{
	if (!buf || !cap) return kPathNone;
	buf[0] = 0;
	const DWORD n = GetEnvironmentVariableW(VP64OPT_ENV_VAR, buf, (DWORD)cap);
	if (n > 0 && n < cap) return kPathEnv;
	buf[0] = 0;
	if (n >= cap) return kPathNone;  // set but longer than the buffer: refuse rather than fall back silently
	// SHGetFolderPathW(NULL, CSIDL_PERSONAL = 5, NULL, SHGFP_TYPE_CURRENT = 0, out) through shell32 loaded by name.
	typedef HRESULT(WINAPI * SHGetFolderPathWFn)(HWND, int, HANDLE, DWORD, LPWSTR);
	HMODULE shell = GetModuleHandleW(L"shell32.dll");
	if (!shell) shell = LoadLibraryW(L"shell32.dll");  // kept loaded: the EXE has it loaded anyway
	void* proc = shell ? (void*)GetProcAddress(shell, "SHGetFolderPathW") : NULL;
	SHGetFolderPathWFn fn = (SHGetFolderPathWFn)proc;
	wchar_t docs[MAX_PATH] = {0};
	if (!fn || FAILED(fn(NULL, 5, NULL, 0, docs)) || !docs[0]) return kPathNone;
	const wchar_t* tail = L"\\My Games\\Sid Meier's Civilization 5\\" VP64OPT_FILE_NAME;
	const size_t dl = wcslen(docs), tl = wcslen(tail);
	if (dl + tl + 1 > cap) return kPathNone;
	memcpy(buf, docs, dl * sizeof(wchar_t));
	memcpy(buf + dl, tail, (tl + 1) * sizeof(wchar_t));
	return kPathDocuments;
}

bool WideToUtf8(const wchar_t* in, char* out, size_t cap)
{
	if (!in || !out || !cap) return false;
	const int n = WideCharToMultiByte(CP_UTF8, 0, in, -1, out, (int)cap, NULL, NULL);
	if (n <= 0)
	{
		out[0] = 0;
		return false;
	}
	return true;
}

bool Utf8ToWide(const char* in, wchar_t* out, size_t cap)
{
	if (!in || !out || !cap) return false;
	const int n = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, in, -1, out, (int)cap);
	if (n <= 0)
	{
		out[0] = 0;
		return false;
	}
	return true;
}
}  // namespace Vp64Opt
