// srv_lua_lean.h - ticket 5605 (fork #90): the server's half of the lean crossing kRt_LuaCallLean, and the call and reply
// that kRt_LuaCall shares with it (research/03-dll-engine-boundary/ipc-design-and-measurements.md 8.7; the record:
// proxy/include/vp_lualean.h).
//
// Why: a Lua call into the DLL whose arguments are at most four nils, booleans, numbers or instances of the listed types
// crosses as a fixed record (no value codec): the server pushes each slot directly and answers no result, one nil, one
// boolean or one number with a kind word (and the f64). Every other outcome (an error, a string, a table, an instance,
// several results) is answered with kRpGeneral followed by exactly the bytes kRt_LuaCall's RETURN would carry.
//
// What this file does: the slot push (PushSlots) and the protected call with its reply (CallAndReply), templated on a
// Host that gives the server's parts (the instance decode, the 0576 stale check, the protected call, the release flush,
// the error count, the value codec and the 5469 refusal count). srv_remote_lua.cpp's kRt_LuaCall and kRt_LuaCallLean
// both call CallAndReply, so the general reply and the lean reply's general part are one code and cannot drift.
//
// This file depends on Lua, vpipc's marshal, vp_wire.h, vp_lualean.h and srv_lua_result.h only (no server header), so
// server/tests/remote/lualean/ compiles it with a stand-in Host. Header only: no builder lists a new source.
// Written 2026-12-15 for this repository (GPL-3.0-or-later).
#pragma once
extern "C" {
#include <lua.h>
}
#include "srv_lua_result.h"
#include "vp_lualean.h"
#include "vp_wire.h"
#include "vpipc/marshal.h"
#include "vpipc/stl.h"
#include <stdint.h>
#include <string>

namespace SrvLuaLean
{
// The type name of a listed instance type (vpll::TypeName) as a std::string made once per process, so that an instance
// slot reaches DecodeMaster / PushInstance (which take const std::string&) with no allocation per call. Index 0 or one
// past the list: the empty string (GetRequest refuses such a slot before anything is pushed).
inline const std::string& TypeName(uint32_t type)
{
	struct Names
	{
		std::string s[vpll::kTypeCount + 1];
		Names()
		{
			for(uint32_t i = 1; i <= vpll::kTypeCount; ++i)
				s[i] = vpll::TypeName(i);
		}
	};
	static const Names k;  // initialised once (C++11 thread-safe static)
	return k.s[type <= vpll::kTypeCount ? type : 0];
}

// Pushes the argc slots onto L in argument order, exactly one value each, as kRt_LuaCall's DecodeValue pushes the same
// values: nil, a boolean, lua_pushnumber of the f64, an instance through h.PushInstance (the server: DecodeMaster, then
// PushInstance). The slots were checked by vpll::GetRequest; the caller made room on the stack.
template <class Host>
void PushSlots(lua_State* L, const vpll::Slot* s, uint32_t argc, Host& h)
{
	for(uint32_t i = 0; i < argc; ++i)
	{
		switch(s[i].tag)
		{
		case vpll::kSlFalse: lua_pushboolean(L, 0); break;
		case vpll::kSlTrue: lua_pushboolean(L, 1); break;
		case vpll::kSlNumber: lua_pushnumber(L, (lua_Number)vpll::SlotDouble(s[i])); break;
		case vpll::kSlInstance: h.PushInstance(L, TypeName(s[i].type), (void*)(uintptr_t)s[i].bits); break;
		default: lua_pushnil(L); break;  // kSlNil (GetRequest refuses any other tag)
		}
	}
}

// The scalar reply kind of one result at idx, or kRpGeneral when it is not a nil, a boolean or a number.
inline uint32_t ScalarKind(lua_State* L, int idx)
{
	switch(lua_type(L, idx))
	{
	case LUA_TNIL: return vpll::kRpNil;
	case LUA_TBOOLEAN: return lua_toboolean(L, idx) ? vpll::kRpTrue : vpll::kRpFalse;
	case LUA_TNUMBER: return vpll::kRpNumber;
	default: return vpll::kRpGeneral;
	}
}

// Calls the function at top + 1 with the n arguments above it and writes the reply into ret; the stack is reset to top.
//   lean false (kRt_LuaCall): the general body: u32 0, u32 count, the results; or u32 1 and the error message.
//   lean true (kRt_LuaCallLean): kRpNone for no result; kRpNil / kRpFalse / kRpTrue / kRpNumber (+ f64) for one such
//     result; else u32 kRpGeneral followed by exactly the general body above.
// Ticket 0576: a stale Unit or City argument (h.Stale over the n arguments) never reaches the DLL: the reply is one nil
// (general: u32 0, u32 1, kLNil; lean: kRpNil). Releases are flushed after the call (or instead of it) in both forms.
// Returns true when the call was made (false: stale, not made).
template <class Host>
bool CallAndReply(lua_State* L, int top, int n, bool lean, vpipc::Writer& ret, Host& h)
{
	if(n > 0 && h.Stale(L, top + 2, top + 1 + n))
	{
		lua_settop(L, top);
		h.Flush();
		if(lean)
			ret.u32(vpll::kRpNil);
		else
		{
			ret.u32(0);
			ret.u32(1);
			ret.u32(vpw::kLNil);
		}
		return false;
	}
	const int rc = h.PCall(L, n);
	h.Flush();
	if(lean)
	{
		const int nres = rc == 0 ? lua_gettop(L) - top : -1;
		const uint32_t kind = nres == 0 ? (uint32_t)vpll::kRpNone : nres == 1 ? ScalarKind(L, top + 1) : (uint32_t)vpll::kRpGeneral;
		if(kind != vpll::kRpGeneral)
		{
			const double d = kind == vpll::kRpNumber ? (double)lua_tonumber(L, top + 1) : 0.0;
			uint8_t* p = ret.reserve(kind == vpll::kRpNumber ? 12u : 4u);
			if(p)
				vpll::PutScalarReply(p, kind, d);
			lua_settop(L, top);
			return true;
		}
		ret.u32(vpll::kRpGeneral);
	}
	if(rc != 0)
	{
		const std::string msg = lua_tostring(L, -1) ? lua_tostring(L, -1) : "(non-string error)";
		h.Error(msg);
		ret.u32(1);
		vpipc::write_string(ret, msg);
	}
	else
	{
		// Ticket 5469: a result table over the result bound answers a named Lua error, never a nil.
		SrvLuaResult::Refusal refusal;
		if(!SrvLuaResult::Write(L, top + 1, lua_gettop(L) - top, ret, h.Enc(), SrvLuaResult::ResultBound(), NULL,
		                        &refusal))
			h.Refused(refusal);
	}
	lua_settop(L, top);
	return true;
}
}  // namespace SrvLuaLean
