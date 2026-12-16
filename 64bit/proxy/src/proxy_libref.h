// proxy_libref.h - ticket 5482: a library table the DLL registered crosses to the server as a reference (vp_wire.h
// kLLib), not by value. Hand-written; used by proxy_lua.cpp and by proxy/tests/libref.
//
// Why: a map script that calls a library function with a colon (Continental_Drift's Map:IsWrapX()) passes the library
// table itself as argument 1. The encoder copied it by value on every call: every function of Map as a key string and
// a kLCFunc id, about 1.2 KB, and the server built a new table of the DLL's functions for it, per call; the DLL never
// reads that argument (research/03-dll-engine-boundary/server-host.md section 22). On stock the call passes a table
// reference in-process. Now RegisterScriptLibraries records each library table it set or merged as a global (Map, Game,
// Players, ...: the server's non-empty tables, never LuaTypes and never a type table, which the server sends empty) in a
// weak-keyed table of the engine registry (table -> global name), and the encoder sends a recorded table as
// kLLib(name): the server pushes its scratch state's global of that name, the table the DLL's own registration built
// there. An unrecorded table goes by value as before. Keys a script adds to the engine's Map after the registration are
// not in the server's table (the DLL reads no library table argument's contents: the grep of section 22.2, [C]).
#ifndef PROXY_LIBREF_H
#define PROXY_LIBREF_H

#include <intrin.h>
#include <string.h>
#include <string>

extern "C" {
#include <lua.h>
#include <lauxlib.h>
}

#include "vp_wire.h"
#include "vpipc/marshal.h"

namespace ProxyLibRef
{
// The registry key of the table -> name map (one per engine global state; its threads share the registry).
inline void* Key()
{
	static char s_key;
	return &s_key;
}

// Counters (process-wide; read for the log and by the unit test).
struct Counts
{
	volatile long recorded;   // tables recorded by Record
	volatile long encoded;    // values sent as kLLib because the table is a recorded one (Encode)
	volatile long decodedBad; // kLLib values decoded on the engine side that named no recorded table (empty table)
	volatile long encodedSelf; // values sent as kLLib as a colon call's self that is a copy of the library (EncodeSelf)
};
inline Counts& Count()
{
	static Counts s_c = {0, 0, 0, 0};
	return s_c;
}

// A global of the server's registration that may be recorded: not the empty name, not LuaTypes, not the type aliases
// Team and Player (the proxy builds those itself), and only when the server sent a non-empty table (the server sends
// every type table empty, so a type table of #13776's UID form is never recorded either).
inline bool IsLibraryName(const char* name, size_t len)
{
	if (!name || len == 0) return false;
	static const char* const kNot[] = { "LuaTypes", "Team", "Player" };
	for (size_t i = 0; i < sizeof(kNot) / sizeof(kNot[0]); ++i)
		if (len == strlen(kNot[i]) && memcmp(name, kNot[i], len) == 0) return false;
	return true;
}
inline bool IsNonEmptyTable(lua_State* L, int idx)
{
	if (!lua_istable(L, idx)) return false;
	lua_pushnil(L);
	if (!lua_next(L, idx < 0 && idx > LUA_REGISTRYINDEX ? idx - 1 : idx)) return false;
	lua_pop(L, 2);
	return true;
}

// Pushes the table -> name map of L's registry; makes it (weak keys) when absent and make is true, else pushes nil.
inline void PushMap(lua_State* L, bool make)
{
	lua_pushlightuserdata(L, Key());
	lua_rawget(L, LUA_REGISTRYINDEX);
	if (lua_istable(L, -1) || !make) return;
	lua_pop(L, 1);
	lua_newtable(L);
	lua_createtable(L, 0, 1);
	lua_pushliteral(L, "__mode");
	lua_pushliteral(L, "k");
	lua_rawset(L, -3);
	lua_setmetatable(L, -2);
	lua_pushlightuserdata(L, Key());
	lua_pushvalue(L, -2);
	lua_rawset(L, LUA_REGISTRYINDEX);
}

// Records the table at idx as the library global `name`. An instance table ({__instance = ...}) is never recorded.
inline bool Record(lua_State* L, int idx, const char* name, size_t len)
{
	if (idx < 0 && idx > LUA_REGISTRYINDEX) idx = lua_gettop(L) + idx + 1;
	if (!lua_istable(L, idx) || !IsLibraryName(name, len)) return false;
	lua_pushliteral(L, "__instance");
	lua_rawget(L, idx);
	const bool inst = !lua_isnil(L, -1);
	lua_pop(L, 1);
	if (inst) return false;
	PushMap(L, true);
	lua_pushvalue(L, idx);
	lua_pushlstring(L, name, len);
	lua_rawset(L, -3);
	lua_pop(L, 1);
	_InterlockedIncrement(&Count().recorded);
	return true;
}

// RegisterScriptLibraries, per global of the server's reply: IsCandidate on the decoded value before it is set or merged,
// RecordGlobal after it (the global is then the engine's own table where a merge kept it, else the decoded one).
inline bool IsCandidate(lua_State* L, int idx, const char* name, size_t len)
{
	return IsLibraryName(name, len) && IsNonEmptyTable(L, idx);
}
inline bool RecordGlobal(lua_State* L, const char* name, size_t len)
{
	lua_pushlstring(L, name, len);
	lua_rawget(L, LUA_GLOBALSINDEX);
	const bool ok = Record(L, -1, name, len);
	lua_pop(L, 1);
	return ok;
}

// The number of tables recorded in L's registry now (the unit test and the registration's log line).
inline int RecordedNow(lua_State* L)
{
	PushMap(L, false);
	int n = 0;
	if (lua_istable(L, -1))
	{
		lua_pushnil(L);
		while (lua_next(L, -2))
		{
			++n;
			lua_pop(L, 1);
		}
	}
	lua_pop(L, 1);
	return n;
}

// The global name the table at idx was recorded under, or NULL. The string stays valid while the map holds the table
// (the caller uses it at once).
inline const char* NameOf(lua_State* L, int idx, size_t* len)
{
	if (idx < 0 && idx > LUA_REGISTRYINDEX) idx = lua_gettop(L) + idx + 1;
	PushMap(L, false);
	if (!lua_istable(L, -1))
	{
		lua_pop(L, 1);
		return NULL;
	}
	lua_pushvalue(L, idx);
	lua_rawget(L, -2);
	const char* s = lua_type(L, -1) == LUA_TSTRING ? lua_tolstring(L, -1, len) : NULL;
	lua_pop(L, 2);
	return s;
}

// The encoder's first look at a table (after the __instance check): a recorded library table is written as
// kLLib(name) and true is returned; any other table is left to the by-value encoding (false).
inline bool Encode(lua_State* L, int idx, vpipc::Writer& w)
{
	size_t len = 0;
	const char* name = NameOf(L, idx, &len);
	if (!name) return false;
	w.u32(vpw::kLLib);
	w.str(name, (uint32_t)len);
	_InterlockedIncrement(&Count().encoded);
	return true;
}

// The self of a colon call on a library function that is a COPY of the library table (found live, 2026-12-11: the
// map script's Map in the EXE's "Map Script" thread is not the table RegisterScriptLibraries set, so Encode above does
// not see it, and Map:IsWrapX() still sent 1,177 bytes): argument 1 of a call of the DLL function `id` is a table (not an
// instance table) whose raw field `key` is that very function (the proxy's thunk of `id`). Then argument 1 is the
// library `lib` the function was registered in, as far as the DLL is concerned (no library function reads argument 1 as
// a table, server-host.md 22.2), and it goes as kLLib(lib). `thunk` is the proxy's DLL-function thunk (upvalue 1 = id).
inline bool IsSelfOf(lua_State* L, int idx, const char* key, size_t keyLen, lua_CFunction thunk, uint32_t id)
{
	if (idx < 0 && idx > LUA_REGISTRYINDEX) idx = lua_gettop(L) + idx + 1;
	if (lua_type(L, idx) != LUA_TTABLE || !key || keyLen == 0) return false;
	lua_pushlstring(L, key, keyLen);
	lua_rawget(L, idx);
	bool self = false;
	if (lua_tocfunction(L, -1) == thunk && lua_getupvalue(L, -1, 1))
	{
		self = lua_type(L, -1) == LUA_TNUMBER && (uint32_t)lua_tonumber(L, -1) == id;
		lua_pop(L, 1);
	}
	lua_pop(L, 1);
	if (!self) return false;
	lua_pushliteral(L, "__instance");
	lua_rawget(L, idx);
	const bool inst = !lua_isnil(L, -1);
	lua_pop(L, 1);
	return !inst;
}
// At the registration, for a library table at idx (IsCandidate): every DLL function in it (a thunk, upvalue 1 = id
// below maxId) gets libOf[id] = lib and keyOf[id] = its key, the first such name only (an id kept under two names keeps
// its first). Returns how many ids were named now.
inline uint32_t NoteLibrary(lua_State* L, int idx, const char* lib, size_t libLen, lua_CFunction thunk,
                            std::string* libOf, std::string* keyOf, uint32_t maxId)
{
	if (idx < 0 && idx > LUA_REGISTRYINDEX) idx = lua_gettop(L) + idx + 1;
	if (!lua_istable(L, idx) || !IsLibraryName(lib, libLen)) return 0;
	uint32_t n = 0;
	lua_pushnil(L);
	while (lua_next(L, idx))
	{
		if (lua_type(L, -2) == LUA_TSTRING && lua_tocfunction(L, -1) == thunk && lua_getupvalue(L, -1, 1))
		{
			const uint32_t id = lua_type(L, -1) == LUA_TNUMBER ? (uint32_t)lua_tonumber(L, -1) : 0u;
			lua_pop(L, 1);
			if (id && id < maxId && libOf[id].empty())
			{
				size_t kl = 0;
				const char* k = lua_tolstring(L, -2, &kl);  // a string key: no conversion, lua_next stays valid
				libOf[id].assign(lib, libLen);
				keyOf[id].assign(k, kl);
				++n;
			}
		}
		lua_pop(L, 1);
	}
	return n;
}
// The library and key from a DLL function's registered name "<library>.<key>" (exactly one dot, both parts non-empty,
// the library a possible library name). VP 5.5.1's DLL (pin 22a12e2bc, upstream master's form) registers Map and Game
// on the server as userdata; the engine's Map and Game tables are built from the function names the server sends
// (kLuaFuncNamesKey), so NoteLibrary never sees them, and the name is where the library comes from (found live,
// 2026-12-11: 10 functions named by NoteLibrary, Map's and Game's not among them).
inline bool SplitLibName(const std::string& name, std::string& lib, std::string& key)
{
	const size_t dot = name.find('.');
	if (dot == std::string::npos || dot == 0 || dot + 1 >= name.size() || name.find('.', dot + 1) != std::string::npos)
		return false;
	if (!IsLibraryName(name.data(), dot)) return false;
	lib.assign(name, 0, dot);
	key.assign(name, dot + 1, std::string::npos);
	return true;
}
inline bool EncodeSelf(lua_State* L, int idx, const char* lib, size_t libLen, const char* key, size_t keyLen,
                       lua_CFunction thunk, uint32_t id, vpipc::Writer& w)
{
	if (!lib || libLen == 0 || !IsSelfOf(L, idx, key, keyLen, thunk, id)) return false;
	w.u32(vpw::kLLib);
	w.str(lib, (uint32_t)libLen);
	_InterlockedIncrement(&Count().encodedSelf);
	return true;
}

// The engine side's decoding of kLLib(name) (the server does not send it in ticket 5482's step; accepted for symmetry):
// the global of that name when it is a table recorded under that name, else an empty table (counted).
inline void PushDecoded(lua_State* L, const char* name, size_t len)
{
	lua_pushlstring(L, name ? name : "", name ? len : 0);
	lua_rawget(L, LUA_GLOBALSINDEX);
	size_t n = 0;
	const char* rec = lua_istable(L, -1) ? NameOf(L, -1, &n) : NULL;
	if (rec && n == len && memcmp(rec, name, len) == 0) return;
	lua_pop(L, 1);
	lua_newtable(L);
	_InterlockedIncrement(&Count().decodedBad);
}
}  // namespace ProxyLibRef

#endif  // PROXY_LIBREF_H
