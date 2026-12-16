// libref_test.cpp - unit test of proxy/src/proxy_libref.h (ticket 5482): a library table that RegisterScriptLibraries
// recorded crosses as vp_wire.h kLLib(name), not by value. Against stock Lua 5.1.4 built from source; no game, nothing
// of the game. The registration and the encoder are modelled here from proxy_lua.cpp (RegisterScriptLibraries' loop:
// IsCandidate before the set or merge, RecordGlobal after it; EncTable: the __instance check, then ProxyLibRef::Encode,
// then by value). Built with -DLIBREF_TODAY the model encoder leaves out the ProxyLibRef::Encode step, as proxy_lua.cpp
// before 5482: the failing-first run (the checks marked [5482] must FAIL there).
// Built and run by test_libref.py. Prints "libref_test: N/M checks passed"; exit 0 only when all pass.
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <string>
#include <vector>
#include <windows.h>

#include "proxy_libref.h"

extern "C" {
#include "lualib.h"
}

namespace
{
int g_checks = 0, g_failed = 0;
bool g_verbose = false;
#ifdef LIBREF_TODAY
const char* const kArm = "today (before 5482)";
#else
const char* const kArm = "5482";
#endif

void Check(const char* name, bool ok, const std::string& detail = std::string())
{
	++g_checks;
	if (!ok) ++g_failed;
	if (!ok || g_verbose)
		printf("%s %s%s%s\n", ok ? "ok  " : "FAIL", name, detail.empty() ? "" : "  -- ", detail.c_str());
}
std::string Fmt(const char* f, ...)
{
	char b[512];
	va_list a;
	va_start(a, f);
	_vsnprintf_s(b, sizeof(b), _TRUNCATE, f, a);
	va_end(a);
	return b;
}

// The proxy's FuncThunk: a C closure whose upvalue 1 is the DLL function id (encodes as kLCFunc).
int FuncThunk(lua_State*) { return 0; }
void PushThunk(lua_State* L, uint32_t id)
{
	lua_pushnumber(L, (lua_Number)id);
	lua_pushcclosure(L, FuncThunk, 1);
}

// ------------------------------------------------------------------ the encoder (proxy_lua.cpp Enc / EncTable)
void Enc(lua_State* L, int idx, vpipc::Writer& w, int depth);
void EncTable(lua_State* L, int idx, vpipc::Writer& w, int depth)
{
	lua_pushstring(L, "__instance");
	lua_rawget(L, idx);
	if (lua_islightuserdata(L, -1))
	{
		lua_pop(L, 1);
		w.u32(vpw::kLInstance);
		w.str("Unit", 4);
		w.u64(1);
		return;
	}
	lua_pop(L, 1);
#ifndef LIBREF_TODAY
	if (ProxyLibRef::Encode(L, idx, w)) return;  // ticket 5482
#endif
	if (depth >= (int)vpw::kLuaMaxDepth)
	{
		w.u32(vpw::kLUnsupported);
		w.str("table (deeper than kLuaMaxDepth)");
		return;
	}
	w.u32(vpw::kLTable);
	const uint32_t off = w.size();
	w.u32(0);
	uint32_t n = 0;
	lua_pushnil(L);
	while (lua_next(L, idx))
	{
		const int top = lua_gettop(L);
		Enc(L, top - 1, w, depth + 1);
		Enc(L, top, w, depth + 1);
		++n;
		lua_pop(L, 1);
	}
	if (!w.overflowed()) memcpy(const_cast<uint8_t*>(w.data()) + off, &n, 4);
}
void Enc(lua_State* L, int idx, vpipc::Writer& w, int depth)
{
	if (idx < 0) idx = lua_gettop(L) + idx + 1;
	switch (lua_type(L, idx))
	{
	case LUA_TNIL: w.u32(vpw::kLNil); return;
	case LUA_TBOOLEAN: w.u32(lua_toboolean(L, idx) ? vpw::kLTrue : vpw::kLFalse); return;
	case LUA_TNUMBER: w.u32(vpw::kLNumber); w.f64(lua_tonumber(L, idx)); return;
	case LUA_TSTRING:
	{
		size_t n = 0;
		const char* s = lua_tolstring(L, idx, &n);
		w.u32(vpw::kLString);
		w.str(s, (uint32_t)n);
		return;
	}
	case LUA_TTABLE: EncTable(L, idx, w, depth); return;
	case LUA_TFUNCTION:
		if (lua_tocfunction(L, idx) == FuncThunk)
		{
			lua_getupvalue(L, idx, 1);
			w.u32(vpw::kLCFunc);
			w.u32((uint32_t)lua_tonumber(L, -1));
			lua_pop(L, 1);
			return;
		}
		w.u32(vpw::kLERef);
		w.u32(1);
		w.u32(LUA_TFUNCTION);
		return;
	default: w.u32(vpw::kLUnsupported); w.str(lua_typename(L, lua_type(L, idx))); return;
	}
}
// The arguments of a call as SendLuaCall writes them: u32 nargs, then each value.
struct Bytes
{
	std::vector<uint8_t> b;
};
Bytes EncodeArgs(lua_State* L, int first, int nargs)
{
	vpipc::Writer w;
	uint8_t buf[256];
	w.reset(buf, sizeof(buf), true);
	w.u32((uint32_t)nargs);
	for (int i = 0; i < nargs; ++i) Enc(L, first + i, w, 0);
	Bytes out;
	out.b.assign(w.data(), w.data() + w.size());
	return out;
}
// The library and key of each function id, as proxy_lua.cpp's g_fnLib / g_fnKey (filled by NoteLibrary at registration).
const uint32_t kIds = 1024;
std::string g_lib[kIds], g_key[kIds];
// The arguments of a call of the DLL function `id` as SendLuaCall writes them since 5482: argument 1 that is a colon
// call's self copying the function's library goes as kLLib(library) (EncodeSelf), the rest as EncodeArgs.
Bytes EncodeCall(lua_State* L, uint32_t id, int first, int nargs)
{
	vpipc::Writer w;
	uint8_t buf[256];
	w.reset(buf, sizeof(buf), true);
	w.u32((uint32_t)nargs);
	for (int i = 0; i < nargs; ++i)
	{
#ifndef LIBREF_TODAY
		if (i == 0 && id < kIds && !g_lib[id].empty() &&
		    ProxyLibRef::EncodeSelf(L, first, g_lib[id].data(), g_lib[id].size(), g_key[id].data(), g_key[id].size(),
		                            FuncThunk, id, w))
			continue;
#endif
		Enc(L, first + i, w, 0);
	}
	Bytes out;
	out.b.assign(w.data(), w.data() + w.size());
	return out;
}
// The tag and, for kLLib, the name of the value after the u32 nargs.
uint32_t FirstTag(const Bytes& a, std::string* name = NULL)
{
	vpipc::Reader r;
	r.reset(a.b.empty() ? NULL : &a.b[0], (uint32_t)a.b.size());
	r.u32();
	const uint32_t tag = r.u32();
	if (tag == vpw::kLLib && name)
	{
		uint32_t n = 0;
		const char* s = r.cstr(&n);
		*name = s ? std::string(s, n) : std::string("<null>");
	}
	return r.ok() ? tag : 0xFFFFFFFFu;
}
// Every kLLib name anywhere in an encoded value list (a walk over the tags).
bool Walk(vpipc::Reader& r, std::vector<std::string>& libs, int depth)
{
	const uint32_t tag = r.u32();
	if (!r.ok() || depth > 40) return false;
	switch (tag)
	{
	case vpw::kLNil: case vpw::kLFalse: case vpw::kLTrue: return true;
	case vpw::kLNumber: r.f64(); return r.ok();
	case vpw::kLString: case vpw::kLUnsupported: r.cstr(); return r.ok();
	case vpw::kLTable:
	{
		const uint32_t n = r.u32();
		for (uint32_t i = 0; i < n && r.ok(); ++i)
			if (!Walk(r, libs, depth + 1) || !Walk(r, libs, depth + 1)) return false;
		return r.ok();
	}
	case vpw::kLCFunc: r.u32(); return r.ok();
	case vpw::kLSRef: case vpw::kLERef: r.u32(); r.u32(); return r.ok();
	case vpw::kLInstance: r.cstr(); r.u64(); return r.ok();
	case vpw::kLLib:
	{
		uint32_t n = 0;
		const char* s = r.cstr(&n);
		libs.push_back(s ? std::string(s, n) : std::string());
		return r.ok();
	}
	default: return false;
	}
}
std::vector<std::string> LibNames(const Bytes& a, bool* ok)
{
	vpipc::Reader r;
	r.reset(a.b.empty() ? NULL : &a.b[0], (uint32_t)a.b.size());
	const uint32_t n = r.u32();
	std::vector<std::string> libs;
	*ok = r.ok();
	for (uint32_t i = 0; i < n && *ok; ++i) *ok = Walk(r, libs, 0);
	*ok = *ok && r.remaining() == 0;
	return libs;
}

// ------------------------------------------------------------------ the registration (RegisterScriptLibraries)
// The 39 functions of CvLuaMap's library table (names as the DLL registers them; the ids are arbitrary).
const char* const kMapFns[] = {
	"Areas", "CalculateInfluenceDistance", "ChangeAIMapHint", "DefaultContinentStamper", "FindBiggestArea",
	"FindWater", "GetAIMapHint", "GetArea", "GetCustomOption", "GetFractalFlags", "GetGridSize", "GetLandPlots",
	"GetNumBadFoodPlots", "GetNumNaturalWonders", "GetNumResources", "GetNumResourcesOnLand", "GetNumUniqueResources",
	"GetPlot", "GetPlotByIndex", "GetPlotXY", "GetRandomResourceQuantity", "GetRandomPlot", "GetWorldSize",
	"IsPlot", "IsWrapX", "IsWrapY", "MaxPlotDistance", "NumPlots", "PlotDistance", "PlotDirection",
	"PlotXYWithRangeCheck", "Rand", "RecalculateAreas", "RecalculateLandmasses", "Recalculate", "SetAIMapHint",
	"SetPlotTypes", "UpdateDeferredFog", "ChangeLandPlots"};
const int kMapN = (int)(sizeof(kMapFns) / sizeof(kMapFns[0]));

void PushLibrary(lua_State* L, const char* const* names, int n, uint32_t idBase)
{
	lua_createtable(L, 0, n);
	for (int i = 0; i < n; ++i)
	{
		PushThunk(L, idBase + (uint32_t)i);
		lua_setfield(L, -2, names[i]);
	}
}
uint32_t g_noted = 0;  // ids NoteLibrary named
// One global of the reply, decoded: as proxy_lua.cpp's loop does with it (merge into an existing table, else set),
// with 5482's IsCandidate before and RecordGlobal after.
void RegisterOne(lua_State* L, const char* name)
{
	const size_t len = strlen(name);
	const bool cand = ProxyLibRef::IsCandidate(L, -1, name, len);
	if (cand) g_noted += ProxyLibRef::NoteLibrary(L, -1, name, len, FuncThunk, g_lib, g_key, kIds);
	lua_pushlstring(L, name, len);
	lua_rawget(L, LUA_GLOBALSINDEX);  // old, new
	if (lua_istable(L, -1) && lua_istable(L, -2))
	{
		lua_pushnil(L);
		while (lua_next(L, -3))
		{
			lua_pushvalue(L, -2);
			lua_insert(L, -2);
			lua_rawset(L, -4);
		}
		lua_pop(L, 2);
	}
	else
	{
		lua_pop(L, 1);
		lua_setfield(L, LUA_GLOBALSINDEX, name);
	}
	if (cand) ProxyLibRef::RecordGlobal(L, name, len);
}
// The InGame registration's shape: Map, Game, Players (instances), the type tables the server sends empty, LuaTypes.
void Register(lua_State* L)
{
	PushLibrary(L, kMapFns, kMapN, 100);
	RegisterOne(L, "Map");
	static const char* const kGame[] = {"GetGameTurn", "IsNetworkMultiPlayer", "GetActivePlayer", "Rand", "DoControl"};
	PushLibrary(L, kGame, 5, 300);
	RegisterOne(L, "Game");
	lua_newtable(L);  // Players: [0] = an instance table
	lua_newtable(L);
	lua_pushlightuserdata(L, (void*)(uintptr_t)7);
	lua_setfield(L, -2, "__instance");
	lua_rawseti(L, -2, 0);
	RegisterOne(L, "Players");
	lua_newtable(L);  // a type table: the server sends it empty
	RegisterOne(L, "Unit");
	lua_newtable(L);
	RegisterOne(L, "Team");
	lua_newtable(L);
	lua_newtable(L);
	lua_setfield(L, -2, "Unit");
	RegisterOne(L, "LuaTypes");
	PushLibrary(L, kGame, 1, 400);  // a non-empty table named Player (a type alias): never recorded by name
	RegisterOne(L, "Player");
	lua_pushnumber(L, 3);  // a non-table global
	RegisterOne(L, "SomeNumber");
}

double Ms(LARGE_INTEGER a, LARGE_INTEGER b, LARGE_INTEGER f) { return (double)(b.QuadPart - a.QuadPart) * 1000.0 / f.QuadPart; }

void Run()
{
	lua_State* L = luaL_newstate();
	luaL_openlibs(L);
	Register(L);
	const int base = lua_gettop(L);

	// [5482] the colon call Map:IsWrapX(): argument 1 is the Map table.
	lua_getglobal(L, "Map");
	Bytes a = EncodeArgs(L, base + 1, 1);
	std::string nm;
	const uint32_t tag = FirstTag(a, &nm);
	Check("[5482] Map:IsWrapX(): argument 1 (the Map table) crosses as kLLib(\"Map\")",
	      tag == vpw::kLLib && nm == "Map", Fmt("tag %u, %u bytes (kLTable = %u, kLLib = %u)", tag,
	                                            (unsigned)a.b.size(), vpw::kLTable, vpw::kLLib));
	Check("[5482] Map:IsWrapX(): the arguments take at most 16 bytes (u32 nargs, u32 tag, u32 length, \"Map\" padded)",
	      a.b.size() <= 16, Fmt("%u bytes", (unsigned)a.b.size()));
	printf("info [%s] Map:IsWrapX() arguments: %u bytes, first tag %u\n", kArm, (unsigned)a.b.size(), tag);
	lua_settop(L, base);

	// [5482] Game and Players, as recorded globals.
	lua_getglobal(L, "Game");
	a = EncodeArgs(L, base + 1, 1);
	Check("[5482] Game:IsNetworkMultiPlayer(): Game crosses as kLLib(\"Game\")", FirstTag(a, &nm) == vpw::kLLib && nm == "Game");
	lua_settop(L, base);
	lua_getglobal(L, "Players");
	a = EncodeArgs(L, base + 1, 1);
	Check("[5482] Players crosses as kLLib(\"Players\")", FirstTag(a, &nm) == vpw::kLLib && nm == "Players");
	lua_settop(L, base);

	// [5482] nested: {Map, x = 1} and {[Map] = true}: the table goes by value, Map inside it as kLLib.
	lua_newtable(L);
	lua_getglobal(L, "Map");
	lua_rawseti(L, -2, 1);
	lua_pushnumber(L, 1);
	lua_setfield(L, -2, "x");
	a = EncodeArgs(L, base + 1, 1);
	bool ok = false;
	std::vector<std::string> libs = LibNames(a, &ok);
	Check("[5482] {Map, x = 1}: a table by value with Map inside as kLLib", FirstTag(a) == vpw::kLTable && ok &&
	      libs.size() == 1 && libs[0] == "Map", Fmt("first tag %u, %u kLLib", FirstTag(a), (unsigned)libs.size()));
	lua_settop(L, base);
	lua_newtable(L);
	lua_getglobal(L, "Map");
	lua_pushboolean(L, 1);
	lua_rawset(L, -3);
	a = EncodeArgs(L, base + 1, 1);
	libs = LibNames(a, &ok);
	Check("[5482] {[Map] = true}: Map as a key crosses as kLLib", ok && libs.size() == 1 && libs[0] == "Map");
	lua_settop(L, base);

	// Not recorded: by value as before (these hold in both arms).
	lua_newtable(L);
	lua_pushnumber(L, 1);
	lua_rawseti(L, -2, 1);
	a = EncodeArgs(L, base + 1, 1);
	libs = LibNames(a, &ok);
	Check("a plain table {1} crosses by value (kLTable, no kLLib)", FirstTag(a) == vpw::kLTable && ok && libs.empty());
	lua_settop(L, base);
	static const char* const kNotRecorded[] = {"Team", "Player", "LuaTypes", "Unit"};
	for (int i = 0; i < 4; ++i)
	{
		lua_getglobal(L, kNotRecorded[i]);
		a = EncodeArgs(L, base + 1, 1);
		libs = LibNames(a, &ok);
		Check(Fmt("the type-table global %s is not recorded: by value", kNotRecorded[i]).c_str(),
		      FirstTag(a) == vpw::kLTable && ok && libs.empty(), Fmt("first tag %u", FirstTag(a)));
		lua_settop(L, base);
	}
	lua_getglobal(L, "LuaTypes");
	lua_getfield(L, -1, "Unit");
	a = EncodeArgs(L, base + 2, 1);
	Check("LuaTypes.Unit is not recorded: by value", FirstTag(a) == vpw::kLTable);
	lua_settop(L, base);
	lua_getglobal(L, "Players");
	lua_rawgeti(L, -1, 0);
	a = EncodeArgs(L, base + 2, 1);
	Check("an instance table (Players[0]) crosses as kLInstance, not kLLib", FirstTag(a) == vpw::kLInstance);
	lua_settop(L, base);
	// Record refuses an instance table and a non-library name.
	lua_newtable(L);
	lua_pushlightuserdata(L, (void*)(uintptr_t)9);
	lua_setfield(L, -2, "__instance");
	Check("Record refuses an instance table", !ProxyLibRef::Record(L, -1, "Inst", 4));
	Check("Record refuses the name LuaTypes", !ProxyLibRef::Record(L, -1, "LuaTypes", 8));
	Check("Record refuses an empty name", !ProxyLibRef::Record(L, -1, "", 0));
	lua_pushnumber(L, 1);
	Check("Record refuses a non-table", !ProxyLibRef::Record(L, -1, "N", 1));
	lua_settop(L, base);
	Check("IsCandidate: an empty table is not a library (the server sends type tables empty)",
	      (lua_newtable(L), !ProxyLibRef::IsCandidate(L, -1, "Unit", 4)));
	lua_settop(L, base);

	Check("three library globals recorded (Map, Game, Players; Team, Player, LuaTypes, Unit, SomeNumber not)",
	      ProxyLibRef::RecordedNow(L) == 3, Fmt("%d recorded", ProxyLibRef::RecordedNow(L)));

	// Merge: an engine global table Map that exists before the registration stays the global and is the one recorded.
	{
		lua_State* M = luaL_newstate();
		luaL_openlibs(M);
		lua_newtable(M);
		lua_pushnumber(M, 5);
		lua_setfield(M, -2, "EngineOnly");
		lua_pushvalue(M, -1);
		lua_setglobal(M, "Map");
		const void* engineMap = lua_topointer(M, -1);
		lua_pop(M, 1);
		Register(M);
		lua_getglobal(M, "Map");
		Check("merge: the engine's own Map table stays the global (the server's keys merged in)",
		      lua_topointer(M, -1) == engineMap);
		lua_getfield(M, -1, "IsWrapX");
		Check("merge: Map.IsWrapX is the DLL's thunk", lua_tocfunction(M, -1) == FuncThunk);
		lua_pop(M, 1);
		size_t n = 0;
		const char* rec = ProxyLibRef::NameOf(M, -1, &n);
		Check("merge: the engine's Map table is the one recorded", rec && std::string(rec, n) == "Map");
		lua_close(M);
	}

	// A second global state has its own registry: nothing recorded there until its own registration.
	{
		lua_State* L2 = luaL_newstate();
		luaL_openlibs(L2);
		PushLibrary(L2, kMapFns, kMapN, 100);
		lua_setglobal(L2, "Map");
		lua_getglobal(L2, "Map");
		Bytes b = EncodeArgs(L2, lua_gettop(L2), 1);
		Check("another engine state without registration: its Map goes by value", FirstTag(b) == vpw::kLTable);
		lua_close(L2);
	}

	// Weak keys: a recorded table that is no longer referenced is collected and leaves the map.
	{
		lua_newtable(L);
		lua_pushnumber(L, 1);
		lua_setfield(L, -2, "f");
		Check("Record a scratch table as Tmp", ProxyLibRef::Record(L, -1, "Tmp", 3));
		const int before = ProxyLibRef::RecordedNow(L);
		lua_settop(L, base);
		lua_gc(L, LUA_GCCOLLECT, 0);
		lua_gc(L, LUA_GCCOLLECT, 0);
		Check("weak keys: the dropped table left the map after a full collection", ProxyLibRef::RecordedNow(L) == before - 1,
		      Fmt("%d before, %d after", before, ProxyLibRef::RecordedNow(L)));
		lua_getglobal(L, "Map");
		Check("weak keys: Map (still a global) is still recorded", ProxyLibRef::NameOf(L, -1, NULL) != NULL);
		lua_settop(L, base);
	}

	// The engine side's decoding of kLLib.
	{
		const long bad0 = ProxyLibRef::Count().decodedBad;
		ProxyLibRef::PushDecoded(L, "Map", 3);
		lua_getglobal(L, "Map");
		Check("PushDecoded(\"Map\") is the global Map (rawequal)", lua_rawequal(L, -1, -2) != 0);
		lua_settop(L, base);
		ProxyLibRef::PushDecoded(L, "NoSuchLibrary", 13);
		Check("(negative) PushDecoded of an unknown name: an empty table, counted",
		      lua_istable(L, -1) && !ProxyLibRef::IsNonEmptyTable(L, -1) && ProxyLibRef::Count().decodedBad == bad0 + 1);
		lua_settop(L, base);
		ProxyLibRef::PushDecoded(L, "Team", 4);
		Check("(negative) PushDecoded of a global that is not recorded (Team): an empty table, not the global",
		      lua_istable(L, -1) && ProxyLibRef::Count().decodedBad == bad0 + 2);
		lua_getglobal(L, "Team");
		Check("(negative) ... and not rawequal to Team", lua_rawequal(L, -1, -2) == 0);
		lua_settop(L, base);
		ProxyLibRef::PushDecoded(L, NULL, 0);
		Check("(negative) PushDecoded(NULL): an empty table", lua_istable(L, -1));
		lua_settop(L, base);
	}

	// The map script's case (live, 2026-12-11): its Map is a COPY of the registered library (another table holding the
	// same thunks), so the recorded-table step does not see it; the colon call's self step does (EncodeSelf).
	Check("NoteLibrary named the 44 functions of Map and Game (39 + 5), none of Player (a type name) or Players",
	      g_noted == 44 && g_lib[100 + 24] == "Map" && g_key[100 + 24] == "IsWrapX" && g_lib[301] == "Game" &&
	      g_lib[400].empty(), Fmt("%u named; id 124 = %s.%s", g_noted, g_lib[124].c_str(), g_key[124].c_str()));
	{
		lua_State* T = luaL_newstate();  // another engine state (the map script's), no registration of its own
		luaL_openlibs(T);
		PushLibrary(T, kMapFns, kMapN, 100);  // the copy: the same function ids, another table
		lua_setglobal(T, "Map");
		const int tb = lua_gettop(T);
		const uint32_t idWrapX = 100 + 24;  // kMapFns[24] = "IsWrapX"
		lua_getglobal(T, "Map");
		Bytes c = EncodeCall(T, idWrapX, tb + 1, 1);
		Check("[5482] the map script's Map:IsWrapX() on a COPY of Map: argument 1 crosses as kLLib(\"Map\")",
		      FirstTag(c, &nm) == vpw::kLLib && nm == "Map", Fmt("tag %u, %u bytes", FirstTag(c), (unsigned)c.b.size()));
		Check("[5482] ... in 16 bytes", c.b.size() == 16, Fmt("%u bytes", (unsigned)c.b.size()));
		printf("info [%s] Map:IsWrapX() on a copy of Map: %u bytes\n", kArm, (unsigned)c.b.size());
		lua_settop(T, tb);
		lua_getglobal(T, "Map");
		c = EncodeCall(T, 100 + 10, tb + 1, 1);  // kMapFns[10] = "GetGridSize" called with the copy as argument 1
		Check("[5482] Map:GetGridSize() on the copy: kLLib(\"Map\") too", FirstTag(c, &nm) == vpw::kLLib && nm == "Map");
		lua_settop(T, tb);
		// Not a colon call's self: by value as before (both arms).
		lua_getglobal(T, "Map");
		c = EncodeCall(T, 300, tb + 1, 1);  // Game.GetGameTurn(<the Map copy>): Map does not hold that function
		Check("a copy of Map passed to a Game function: by value", FirstTag(c) == vpw::kLTable);
		lua_settop(T, tb);
		lua_newtable(T);
		PushThunk(T, 999);
		lua_setfield(T, -2, "IsWrapX");
		c = EncodeCall(T, idWrapX, tb + 1, 1);
		Check("a table whose IsWrapX is another function: by value", FirstTag(c) == vpw::kLTable);
		lua_settop(T, tb);
		lua_newtable(T);
		PushThunk(T, idWrapX);
		lua_setfield(T, -2, "IsWrapX");
		lua_pushlightuserdata(T, (void*)(uintptr_t)3);
		lua_setfield(T, -2, "__instance");
		c = EncodeCall(T, idWrapX, tb + 1, 1);
		Check("an instance table holding the function: kLInstance, not kLLib", FirstTag(c) == vpw::kLInstance);
		lua_settop(T, tb);
		lua_pushnumber(T, 5);
		c = EncodeCall(T, idWrapX, tb + 1, 1);
		Check("a dot call with a number: a number", FirstTag(c) == vpw::kLNumber);
		lua_settop(T, tb);
		lua_pushnumber(T, 1);
		lua_getglobal(T, "Map");
		c = EncodeCall(T, idWrapX, tb + 1, 2);
		libs = LibNames(c, &ok);
		Check("the copy as argument 2: by value (only argument 1 is a self)", ok && libs.empty());
		lua_settop(T, tb);
		lua_getglobal(T, "Map");
		c = EncodeCall(T, 900, tb + 1, 1);
		Check("a function with no library noted (id 900): by value", FirstTag(c) == vpw::kLTable);
		lua_settop(T, tb);
		Check("IsSelfOf: NULL or empty key, a non-table: false",
		      (lua_getglobal(T, "Map"), !ProxyLibRef::IsSelfOf(T, -1, NULL, 0, FuncThunk, idWrapX)) &&
		      !ProxyLibRef::IsSelfOf(T, -1, "", 0, FuncThunk, idWrapX) &&
		      (lua_pushnumber(T, 1), !ProxyLibRef::IsSelfOf(T, -1, "IsWrapX", 7, FuncThunk, idWrapX)));
		lua_settop(T, tb);
		Check("IsSelfOf leaves the stack as it was", lua_gettop(T) == tb);
		// VP 5.5.1's form (live, 2026-12-11): the engine's Map is built from the function names the server sends, so the
		// library comes from the name (proxy_lua.cpp NoteFuncName -> SplitLibName), not from NoteLibrary.
		std::string lb, ky;
		Check("SplitLibName(\"Map.IsWrapX\") = Map, IsWrapX", ProxyLibRef::SplitLibName("Map.IsWrapX", lb, ky) &&
		      lb == "Map" && ky == "IsWrapX");
		lb.clear();
		ky.clear();
		Check("(negative) SplitLibName refuses \"IsWrapX\", \".x\", \"Map.\", \"a.b.c\", \"LuaTypes.Unit\", \"Player.GetName\"",
		      !ProxyLibRef::SplitLibName("IsWrapX", lb, ky) && !ProxyLibRef::SplitLibName(".x", lb, ky) &&
		      !ProxyLibRef::SplitLibName("Map.", lb, ky) && !ProxyLibRef::SplitLibName("a.b.c", lb, ky) &&
		      !ProxyLibRef::SplitLibName("LuaTypes.Unit", lb, ky) && !ProxyLibRef::SplitLibName("Player.GetName", lb, ky) &&
		      lb.empty() && ky.empty());
		{
			const uint32_t idN = 700;  // a function the registration's tables never held; named "Map.NamedOnly"
			Check("a name-derived library: SplitLibName(\"Map.NamedOnly\")",
			      ProxyLibRef::SplitLibName("Map.NamedOnly", g_lib[idN], g_key[idN]));
			lua_newtable(T);  // the engine's Map as the master form builds it: another table, the thunk under its name
			PushThunk(T, idN);
			lua_setfield(T, -2, "NamedOnly");
			c = EncodeCall(T, idN, tb + 1, 1);
			Check("[5482] VP 5.5.1's form: Map:NamedOnly() on a Map built from the names crosses as kLLib(\"Map\")",
			      FirstTag(c, &nm) == vpw::kLLib && nm == "Map", Fmt("tag %u", FirstTag(c)));
			lua_settop(T, tb);
			g_lib[idN].clear();
			g_key[idN].clear();
		}
		lua_close(T);
	}

	// Cost of the colon call's argument (this arm), 200,000 encodings of argument 1.
	{
		LARGE_INTEGER f, t0, t1;
		QueryPerformanceFrequency(&f);
		lua_getglobal(L, "Map");
		const int idx = lua_gettop(L);
		vpipc::Writer w;
		uint8_t buf[4096];
		size_t bytes = 0;
		QueryPerformanceCounter(&t0);
		for (int i = 0; i < 200000; ++i)
		{
			w.reset(buf, sizeof(buf), true);
			w.u32(1);
			Enc(L, idx, w, 0);
			bytes += w.size();
		}
		QueryPerformanceCounter(&t1);
		printf("info [%s] Map as argument 1: %.3f us per encoding, %.0f bytes per call (200000 encodings)\n", kArm,
		       Ms(t0, t1, f) * 1000.0 / 200000.0, (double)bytes / 200000.0);
		lua_settop(L, base);
	}
	lua_close(L);
}
}  // namespace

int main(int argc, char** argv)
{
	for (int i = 1; i < argc; ++i)
		if (strcmp(argv[i], "-v") == 0) g_verbose = true;
	printf("libref_test arm: %s\n", kArm);
	Run();
	printf("libref_test: %d/%d checks passed\n", g_checks - g_failed, g_checks);
	return g_failed ? 1 : 0;
}
