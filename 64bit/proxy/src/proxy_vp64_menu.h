// proxy_vp64_menu.h - the in-game options menu's way into the proxy (ticket 5734, epic 5669, decision D426 step 4).
// Written 2026-12-18 for this repository. Hand-written. SPDX-License-Identifier: GPL-3.0-or-later
//
// The contract with the screen (proxy/ui/VP64OptionsMenu.lua and .xml, ticket 5735) is
// research/06-tooling-and-workflows/live-options.md section 4.2; a change is made there first. Two parts:
//
// 1. The model (no Lua, no proxy runtime): one record per option the installer offers, made from the option table
//    (Vp64Opt::Definition, TextDefinition) and the default file's text (Vp64Opt::DefaultFileText, which fixes the order),
//    by the rules in the header of tools/installer/options_schema.py. No option is named here but [Renderer]
//    ServerRenderer (the installer's, as there). The offline test compares the list with options_schema.py's, option by option.
// 2. The Lua side: the table VP64 (GetList, GetRevision, GetState, Set, GetPresets, Contract, File) and the opening of the screen,
//    once per InGame environment.
//
// How it is reached: OnFrame is chained behind ProxyLiveReload::OnFrame (the Lua bridge's frame hook: the EXE's main
// thread, the InGame context's environment, once per frame) by a pointer this file's only static object sets while the
// DLL loads. The bridge installs its hook only from the RegisterScriptLibraries of a running 64-bit boot, so with the patch
// off nothing of this file runs but that one store. Once the screen is open a frame costs one comparison of the environment's
// address; every kEveryFrames frames the mark in the environment is read (a new environment may get a freed one's address).
//
// Rules kept here: every call into Lua runs under lua_cpcall; no frame a Lua error can cross holds an object with a
// destructor (the Lua C functions hold plain data and references, all C++ work is done by functions that make no Lua
// call); no write but LiveOptionsSet's; no EXE address. Every failure is one LOUD line and the game goes on.
#pragma once
// The STL layout must match the other proxy TUs (see proxy_rt_logic.h).
#if defined(_MSC_VER) && !defined(_SECURE_SCL)
#define _SECURE_SCL 0
#endif
#if defined(_MSC_VER) && !defined(_HAS_ITERATOR_DEBUGGING)
#define _HAS_ITERATOR_DEBUGGING 0
#endif
#include <stddef.h>
#include <string>
#include <vector>
#include "vp64_options.h"

struct lua_State;

namespace ProxyVp64Menu
{
// ================================================================================================ the model
enum Kind
{
	kCheck = 0,   // 0 or 1
	kChoice = 1,  // one of the help's value lines (a value, or a range that takes any whole number in it)
	kText = 2     // a line of text
};

struct Choice
{
	int from, to;      // from == to: one value
	std::string text;  // the short caption: the value's text up to its first ": " or ". " (the installer's radio button)
	std::string full;  // the value's whole text, its continuation lines joined
};

struct Record
{
	bool isText;              // id is a Vp64Opt::TextId, else a Vp64Opt::Id
	int id;
	Kind kind;
	const char* section;      // the table's own strings from here on
	const char* key;
	const char* title;
	std::string help;         // without the value lines that are in `choices`; paragraphs separated by one '\n'
	int defaultValue, shipped, minValue, maxValue;  // whole-number options
	const char* defaultText;  // text options (the release's option set holds whole numbers only: shipped = default)
	std::vector<Choice> choices;  // also for kCheck (the texts of 0 and 1); empty for kText
	const char* category;     // "switch", "bugfix", "visual", "gameplay" or NULL
	int parent;               // index in the list of the row it hangs under, -1 = none
	int depth;                // 0 = directly under its section
	unsigned char live;         // Vp64Opt::LiveGroup
	unsigned char multiplayer;  // Vp64Opt::Multiplayer
	bool changeable;          // false: shown only (ServerRenderer, which `vp64helper on` owns)
	std::vector<int> needs;   // Vp64Opt::Ids its help names as "needs <Key> = 1"
};

struct Shipped
{
	int id;  // Vp64Opt::Id
	int value;
};

// The list in the order of the installer's page. False: a row breaks a rule of options_schema.py (the installer's build
// would refuse it); *why names each, the list is still complete and usable (such a row sits at its section's top).
bool BuildList(const std::vector<Shipped>& shipped, std::vector<Record>* list, std::string* why);

// Whether the option has no effect in o although its value is not 0 or could be set. Extras first by Vp64Opt::Extra (the
// category switch, the extra it needs), then the options its help names as needed ("needs <Key> = 1") whose value is 0,
// each followed up its own chain. *by = the option that switches it off.
bool OffNow(const Vp64Opt::Options& o, const Record& r, Vp64Opt::Id* by);

// The value the option acts with in o: an extra's effective value (0 while it is off), else its own.
int EffectiveValue(const Vp64Opt::Options& o, const Record& r);

// Whether r and the two sets of values differ as the game acts on them.
bool Differs(const Vp64Opt::Options& a, const Vp64Opt::Options& b, const Record& r);

// Locked while a network (or hot seat) game runs: every option that is not picture-only (5670's hold, design 4.4).
bool LockedInNetworkGame(const Record& r);

// ================================================================================================ the Lua side
enum
{
	kContract = 1,       // VP64.Contract
	kEveryFrames = 60,   // between two looks at the mark, and between two raises while the screen asks for a retry
	kMaxRetries = 10,    // raises after the first one
	kNetworkCacheMs = 1000  // GetState's answer to the network question may be this old (it can cross to the server)
};
#define VP64MENU_FILE "VP64OptionsMenu"   // .lua and .xml in the pack's VP64 folder

// A value of a whole-number option the running game refused after the file had it (contract 4.2, `refused`): shown until the
// process ends, and Set refuses that value with the same sentence.
struct Refused
{
	int value;
	char why[400];     // a sentence for the player
	char report[260];  // the report file's name, "" = none
};
// The source: true and *out when the game refused a value of `key`. No Lua call, no exception.
typedef bool (*RefusedFn)(const char* key, Refused* out);

// Chained behind ProxyLiveReload::OnFrame (above). L = the bridge's listener state, main thread.
void OnFrame(lua_State* L);

// The forms of the screen's path (no extension) for ContextPtr:LoadNewContext, in the order they are tried: one for an
// ASCII path. The one place that decides the encoding (.cpp: what is known about it).
void PathForms(const std::string& packDirU8, std::vector<std::string>* forms);

struct Stats
{
	long opened;     // InGame environments opened (marked)
	long loads;      // LoadNewContext calls
	long raises;     // LuaEvents.VP64MenuAttach raises
	long attached;   // environments whose screen said rec.ok
	long loud;       // LOUD lines
	long setOk, setRefused;
	long networkAsked;
};
Stats GetStats();

void ResetForTest();  // tests only: as at the DLL's load
void SetRefusedForTest(RefusedFn fn);  // tests only: a stand-in source; NULL = the product's
}  // namespace ProxyVp64Menu
