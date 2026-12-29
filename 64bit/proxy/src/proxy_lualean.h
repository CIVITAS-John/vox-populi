// proxy_lualean.h - ticket 5605 (fork #90): the proxy's half of the lean crossing of a DLL Lua call (kRt_LuaCallLean,
// proxy/include/vp_lualean.h; design research/03-dll-engine-boundary/ipc-design-and-measurements.md 8.7). Header-only,
// C++03, no proxy state: proxy_lua.cpp calls it from LuaCallImpl, proxy/tests/lualean drives it against stock Lua 5.1.4.
// Written 2026-12-15 for this repository (GPL-3.0-or-later).
//
// 1. EncodeArgs: one pass over a call's arguments that checks the lean shape and fills the slots at once. Each argument
//    must be nil, a boolean, a number or an instance (an instance table {__instance = token} or a master-form userdata)
//    whose token's type is in vpll::TypeName's list, at most vpll::kMaxSlots of them. The slots carry exactly what the
//    general codec (proxy_lua.cpp Enc) would send for these values: a number's lua_tonumber as f64 bits (so -0.0, NaN
//    and 2^53 cross unchanged), a boolean's lua_toboolean, an instance's server pointer from its token. Anything else
//    (a string, a plain table, a library table, a function, a server-side userdata, an unknown token, an unlisted type,
//    a token with pointer 0, a fifth argument) refuses: the caller then takes the general path, and nothing was sent.
//    The pass allocates nothing in Lua and in C++: lua_type, lua_toboolean, lua_tonumber, lua_touserdata, and for an
//    instance table a rawget with the string "__instance" taken from the registry (anchored there once per global
//    state, the first time an instance table is met: AnchorInstanceKey; the general codec pushes that string per table,
//    which may run a GC step). The token's lean type is a byte the token store filled when the token was made
//    (proxy_luacrossing.h TokenStore::LookupLean), so no type name is copied.
// 2. PushScalar: a reply of kinds kRpNone..kRpNumber pushed as the general reply of that value would be (PushReplyBytes).
// 3. ScalarAsGeneral: the general RETURN bytes of a scalar reply (status 0, the count, the value as the server's
//    EncodeValue writes it: srv_remote_lua.cpp), for the map answers' cache (5488), which keeps general bytes.
#pragma once
#include <stdint.h>
#include <string.h>
extern "C" {
#include <lua.h>
}
#include "vp_lualean.h"
#include "vp_wire.h"

namespace ProxyLuaLean
{
// What the encoder needs from the proxy (proxy_lua.cpp gives its own; the offline test gives stand-ins).
struct Env
{
	void* instKey;  // a registry key (light userdata) whose value is the string "__instance" (AnchorInstanceKey)
	// A master-form instance (proxy_lua.cpp MasterInstanceAt: a userdata of its own kind with the marker metatable); its
	// token in *tok. Must allocate nothing. NULL: no userdata is an instance.
	bool (*masterAt)(lua_State* L, int idx, uint32_t* tok);
	// The token's lean type (vpll::TypeIndex of its name, 0 = not listed) and server pointer; false: unknown token.
	bool (*token)(uint32_t tok, uint32_t* leanType, uint64_t* ptr);
};

// Why a call does not fit (counted per reason by the proxy; kFits = 0 = it fits).
enum Refusal
{
	kFits = 0,
	kTooMany,       // more than vpll::kMaxSlots arguments
	kString,        // a string argument
	kTable,         // a table that is not an instance table (a library table, a plain table)
	kUserdata,      // a userdata that is not a master-form instance (a server-side value)
	kOtherType,     // a function, a light userdata, a thread
	kUnknownToken,  // an instance whose token the store does not know (the general codec sends kLUnsupported)
	kTypeNotListed, // an instance of a type outside vpll::TypeName's list
	kNullPointer,   // an instance whose server pointer is 0
	kRefusalCount
};

inline const char* RefusalName(int r)
{
	static const char* const k[kRefusalCount] = {"fits", "more than 4 arguments", "a string", "a table", "a userdata",
	                                             "a function or other value", "an unknown token",
	                                             "an instance of an unlisted type", "an instance with pointer 0"};
	return (r >= 0 && r < kRefusalCount) ? k[r] : "?";
}

// Sets registry[instKey] = "__instance" in L's global state (pushes a string: may run a GC step; once per state).
inline void AnchorInstanceKey(lua_State* L, void* instKey)
{
	lua_pushlightuserdata(L, instKey);
	lua_pushliteral(L, "__instance");
	lua_rawset(L, LUA_REGISTRYINDEX);
}

// The token of an instance table at idx (absolute): the light userdata under "__instance". 1 = found (*tok set), 0 = no
// instance table, -1 = the anchored key is missing (the caller anchors it and asks again).
inline int InstanceTableToken(lua_State* L, int idx, void* instKey, uint32_t* tok)
{
	lua_pushlightuserdata(L, instKey);
	lua_rawget(L, LUA_REGISTRYINDEX);
	if (lua_type(L, -1) != LUA_TSTRING)
	{
		lua_pop(L, 1);
		return -1;
	}
	lua_rawget(L, idx);  // the key on the top is replaced by t["__instance"]
	const bool inst = lua_type(L, -1) == LUA_TLIGHTUSERDATA;
	if (inst) *tok = (uint32_t)(uintptr_t)lua_touserdata(L, -1);
	lua_pop(L, 1);
	return inst ? 1 : 0;
}

// The arguments L[first .. first + nargs - 1] (first > 0, an absolute index) as slots s[0 .. nargs - 1]; kFits when the
// call has the lean shape, else why not (the slots are then of no use). Pushes and pops at most 2 stack values.
inline Refusal EncodeArgs(lua_State* L, int first, int nargs, const Env& e, vpll::Slot* s)
{
	if (nargs < 0 || nargs > (int)vpll::kMaxSlots) return kTooMany;
	for (int i = 0; i < nargs; ++i)
	{
		const int idx = first + i;
		uint32_t tok = 0;
		switch (lua_type(L, idx))
		{
		case LUA_TNONE:
		case LUA_TNIL: s[i] = vpll::SlotNil(); continue;
		case LUA_TBOOLEAN: s[i] = vpll::SlotBool(lua_toboolean(L, idx) != 0); continue;
		case LUA_TNUMBER: s[i] = vpll::SlotNumber((double)lua_tonumber(L, idx)); continue;
		case LUA_TSTRING: return kString;
		case LUA_TTABLE:
		{
			int got = InstanceTableToken(L, idx, e.instKey, &tok);
			if (got < 0)
			{
				AnchorInstanceKey(L, e.instKey);  // once per global state
				got = InstanceTableToken(L, idx, e.instKey, &tok);
			}
			if (got != 1) return kTable;
			break;
		}
		case LUA_TUSERDATA:
			if (!e.masterAt || !e.masterAt(L, idx, &tok)) return kUserdata;
			break;
		default: return kOtherType;
		}
		uint32_t type = 0;
		uint64_t ptr = 0;
		if (!e.token || !e.token(tok, &type, &ptr)) return kUnknownToken;
		if (type < 1 || type > vpll::kTypeCount) return kTypeNotListed;
		if (ptr == 0) return kNullPointer;
		s[i] = vpll::SlotInstance(type, ptr);
	}
	return kFits;
}

// Pushes a scalar reply's value (kRpNone pushes nothing); returns the number of results, as PushReplyBytes does for
// the general reply of that value. Pushes no string: no GC step.
inline int PushScalar(lua_State* L, uint32_t kind, double d)
{
	switch (kind)
	{
	case vpll::kRpNil: lua_pushnil(L); return 1;
	case vpll::kRpFalse: lua_pushboolean(L, 0); return 1;
	case vpll::kRpTrue: lua_pushboolean(L, 1); return 1;
	case vpll::kRpNumber: lua_pushnumber(L, (lua_Number)d); return 1;
	default: return 0;  // kRpNone
	}
}

// The general RETURN bytes of a scalar reply (kind kRpNone..kRpNumber) into out (kGeneralScalarMax bytes): u32 0
// (status), u32 count, then the value as the server's EncodeValue writes it. Returns the size.
const uint32_t kGeneralScalarMax = 20;
inline uint32_t ScalarAsGeneral(uint32_t kind, double d, uint8_t* out)
{
	const uint32_t status = 0, count = kind == vpll::kRpNone ? 0u : 1u;
	memcpy(out, &status, 4);
	memcpy(out + 4, &count, 4);
	if (!count) return 8;
	uint32_t tag = vpw::kLNil;
	if (kind == vpll::kRpFalse) tag = vpw::kLFalse;
	else if (kind == vpll::kRpTrue) tag = vpw::kLTrue;
	else if (kind == vpll::kRpNumber) tag = vpw::kLNumber;
	memcpy(out + 8, &tag, 4);
	if (kind != vpll::kRpNumber) return 12;
	memcpy(out + 12, &d, 8);
	return 20;
}
}  // namespace ProxyLuaLean
