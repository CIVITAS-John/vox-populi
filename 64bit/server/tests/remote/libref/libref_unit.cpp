// libref_unit.cpp - unit test of server/src/remote/srv_lua_libref.h (ticket 5482): the server's decoding of vp_wire.h
// kLLib(name) pushes the scratch state's own library table of that name; with proxy/src/proxy_libref.h's encoding
// end to end (the colon call Map:IsWrapX()). Against stock Lua 5.1.4 built from source, x64; no game, nothing of the
// game. The decoder is modelled from srv_remote_lua.cpp's DecodeValue (the kLLib case calls SrvLuaLibRef::Push as the
// server does). Built with -DLIBREF_TODAY the model decoder has no kLLib case (the server before 5482: an unknown tag
// is a LOUD line and a nil): the failing-first arm, where the checks marked [5482] must FAIL.
// Built and run by test_libref_server.py. Prints "libref_unit: N/M checks passed"; exit 0 only when all pass.
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <string>
#include <vector>
#include <windows.h>

extern "C" {
#include <lua.h>
#include <lauxlib.h>
#include <lualib.h>
}
#include "proxy_libref.h"            // the proxy's side (the encoder's kLLib step and the registration's record)
#include "remote/srv_lua_libref.h"   // the server's side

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

// ------------------------------------------------------------------ the DLL's library (server scratch state)
const void* g_arg1 = NULL;  // what the last IsWrapX call got as argument 1
int g_arg1Type = LUA_TNONE;
int g_wrapCalls = 0;
int DllIsWrapX(lua_State* L)  // as CvLuaMap::lIsWrapX: argument 1 is not read; returns the map's flag
{
	g_arg1 = lua_topointer(L, 1);
	g_arg1Type = lua_type(L, 1);
	++g_wrapCalls;
	lua_pushboolean(L, 1);
	return 1;
}
int DllGetGridSize(lua_State* L)
{
	lua_pushinteger(L, 140);
	lua_pushinteger(L, 88);
	return 2;
}
int DllOther(lua_State* L)
{
	lua_pushnil(L);
	return 1;
}
// The C function registry of the kLCFunc ids (the server's FuncOf): id -> function.
lua_CFunction FuncOf(uint32_t id)
{
	switch (id)
	{
	case 1: return DllIsWrapX;
	case 2: return DllGetGridSize;
	default: return id < 200 ? DllOther : NULL;
	}
}
const int kMapN = 39;
// The DLL's registration on the scratch state: Map (39 functions; IsWrapX and GetGridSize real), Game, a number.
int RegisterDll(lua_State* S)
{
	lua_createtable(S, 0, kMapN);
	lua_pushcfunction(S, DllIsWrapX);
	lua_setfield(S, -2, "IsWrapX");
	lua_pushcfunction(S, DllIsWrapX);
	lua_setfield(S, -2, "IsWrapY");
	lua_pushcfunction(S, DllGetGridSize);
	lua_setfield(S, -2, "GetGridSize");
	for (int i = 3; i < kMapN; ++i)
	{
		lua_pushcfunction(S, DllOther);
		lua_setfield(S, -2, Fmt("Fn%02d", i).c_str());
	}
	lua_setglobal(S, "Map");
	lua_newtable(S);
	lua_pushcfunction(S, DllOther);
	lua_setfield(S, -2, "GetGameTurn");
	lua_setglobal(S, "Game");
	lua_pushnumber(S, 3);
	lua_setglobal(S, "SomeNumber");
	lua_pushvalue(S, LUA_GLOBALSINDEX);
	return luaL_ref(S, LUA_REGISTRYINDEX);  // LuaCtx::globalsRef
}

// ------------------------------------------------------------------ the decoder (srv_remote_lua.cpp DecodeValue)
long g_libBad = 0, g_unknownTags = 0;
void Decode(lua_State* L, vpipc::Reader& r, int globalsRef, int depth)
{
	const uint32_t tag = r.u32();
	if (!r.ok())
	{
		lua_pushnil(L);
		return;
	}
	switch (tag)
	{
	case vpw::kLNil: lua_pushnil(L); return;
	case vpw::kLFalse: lua_pushboolean(L, 0); return;
	case vpw::kLTrue: lua_pushboolean(L, 1); return;
	case vpw::kLNumber: lua_pushnumber(L, r.f64()); return;
	case vpw::kLString:
	{
		uint32_t n = 0;
		const char* s = r.cstr(&n);
		if (s) lua_pushlstring(L, s, n);
		else lua_pushnil(L);
		return;
	}
	case vpw::kLTable:
	{
		const uint32_t n = r.u32();
		lua_createtable(L, 0, 0);
		const int t = lua_gettop(L);
		for (uint32_t i = 0; i < n && r.ok(); ++i)
		{
			Decode(L, r, globalsRef, depth + 1);
			Decode(L, r, globalsRef, depth + 1);
			if (lua_isnil(L, -2)) lua_pop(L, 2);
			else lua_rawset(L, t);
		}
		return;
	}
	case vpw::kLCFunc:
	{
		lua_CFunction f = FuncOf(r.u32());
		if (f) lua_pushcfunction(L, f);
		else lua_pushnil(L);
		return;
	}
#ifndef LIBREF_TODAY
	case vpw::kLLib:
	{
		uint32_t n = 0;
		const char* s = r.cstr(&n);
		if (!r.ok() || !s)
		{
			lua_pushnil(L);
			return;
		}
		if (!SrvLuaLibRef::Push(L, globalsRef, s, n)) ++g_libBad;
		return;
	}
#endif
	default:
		++g_unknownTags;  // the server: "remote: LOUD: Lua value tag %u unknown", a nil
		lua_pushnil(L);
		return;
	}
}

// Encodes Map of the engine state E as the proxy's encoder does (kLLib when recorded, else by value: each function as
// its kLCFunc id, the engine's thunks carry it as upvalue 1).
int Thunk(lua_State*) { return 0; }
void EncodeArg(lua_State* E, int idx, vpipc::Writer& w)
{
	if (ProxyLibRef::Encode(E, idx, w)) return;
	w.u32(vpw::kLTable);
	const uint32_t off = w.size();
	w.u32(0);
	uint32_t n = 0;
	lua_pushnil(E);
	while (lua_next(E, idx))
	{
		size_t len = 0;
		const char* k = lua_tolstring(E, -2, &len);
		w.u32(vpw::kLString);
		w.str(k, (uint32_t)len);
		lua_getupvalue(E, -1, 1);
		w.u32(vpw::kLCFunc);
		w.u32((uint32_t)lua_tonumber(E, -1));
		lua_pop(E, 2);
		++n;
	}
	memcpy(const_cast<uint8_t*>(w.data()) + off, &n, 4);
}
// The engine side: the proxy's registration of the server's Map (thunks with the same ids), recorded.
void EngineRegister(lua_State* E)
{
	lua_createtable(E, 0, kMapN);
	for (int i = 0; i < kMapN; ++i)
	{
		lua_pushnumber(E, i == 0 ? 1 : i == 1 ? 1 : i == 2 ? 2 : 100 + i);
		lua_pushcclosure(E, Thunk, 1);
		lua_setfield(E, -2, i == 0 ? "IsWrapX" : i == 1 ? "IsWrapY" : i == 2 ? "GetGridSize" : Fmt("Fn%02d", i).c_str());
	}
	const bool cand = ProxyLibRef::IsCandidate(E, -1, "Map", 3);
	lua_setglobal(E, "Map");
	if (cand) ProxyLibRef::RecordGlobal(E, "Map", 3);
}

// A colon call on the server: Map.IsWrapX(<decoded argument 1>) through the server's own Map.IsWrapX.
bool CallIsWrapX(lua_State* S, int globalsRef, const std::vector<uint8_t>& args, bool* result)
{
	const int top = lua_gettop(S);
	lua_rawgeti(S, LUA_REGISTRYINDEX, globalsRef);
	lua_getfield(S, -1, "Map");
	lua_getfield(S, -1, "IsWrapX");
	vpipc::Reader r;
	r.reset(args.empty() ? NULL : &args[0], (uint32_t)args.size());
	const uint32_t nargs = r.u32();
	for (uint32_t i = 0; i < nargs; ++i) Decode(S, r, globalsRef, 0);
	const int rc = lua_pcall(S, (int)nargs, 1, 0);
	*result = rc == 0 && lua_toboolean(S, -1) != 0;
	lua_settop(S, top);
	return rc == 0 && r.ok() && r.remaining() == 0;
}

double Us(LARGE_INTEGER a, LARGE_INTEGER b, LARGE_INTEGER f, int n)
{
	return (double)(b.QuadPart - a.QuadPart) * 1e6 / f.QuadPart / n;
}

void Run()
{
	lua_State* S = luaL_newstate();
	luaL_openlibs(S);
	const int globalsRef = RegisterDll(S);
	lua_State* E = luaL_newstate();
	luaL_openlibs(E);
	EngineRegister(E);
	const int baseS = lua_gettop(S), baseE = lua_gettop(E);

	// The colon call end to end: the engine's Map, encoded by the proxy, decoded by the server, IsWrapX called.
	lua_getglobal(E, "Map");
	vpipc::Writer w;
	uint8_t buf[256];
	w.reset(buf, sizeof(buf), true);
	w.u32(1);
	EncodeArg(E, lua_gettop(E), w);
	std::vector<uint8_t> args(w.data(), w.data() + w.size());
	lua_settop(E, baseE);
	Check("the proxy side encodes the engine's recorded Map as kLLib (16 bytes with nargs)", args.size() == 16,
	      Fmt("%u bytes", (unsigned)args.size()));
	bool res = false;
	g_arg1 = NULL;
	g_arg1Type = LUA_TNONE;
	const bool called = CallIsWrapX(S, globalsRef, args, &res);
	lua_getglobal(S, "Map");
	const void* serverMap = lua_topointer(S, -1);
	lua_settop(S, baseS);
	Check("[5482] Map:IsWrapX() end to end: the DLL's IsWrapX gets the server's own Map table as argument 1",
	      called && g_arg1Type == LUA_TTABLE && g_arg1 == serverMap,
	      Fmt("arg 1 type %d (table %d), same table %d", g_arg1Type, LUA_TTABLE, g_arg1 == serverMap));
	Check("[5482] Map:IsWrapX() end to end: the result is the DLL's (true)", called && res);

	// The map script's case: its Map is a copy of the library (an unrecorded table with the same thunks): the proxy's
	// colon-call self step (EncodeSelf, SendLuaCall) sends kLLib("Map"), and the DLL gets the server's own Map.
	{
		lua_State* E4 = luaL_newstate();
		lua_createtable(E4, 0, 1);
		lua_pushnumber(E4, 1);
		lua_pushcclosure(E4, Thunk, 1);
		lua_setfield(E4, -2, "IsWrapX");
		vpipc::Writer w4;
		w4.reset(buf, sizeof(buf), true);
		w4.u32(1);
		const bool self = ProxyLibRef::EncodeSelf(E4, lua_gettop(E4), "Map", 3, "IsWrapX", 7, Thunk, 1, w4);
		std::vector<uint8_t> a4(w4.data(), w4.data() + w4.size());
		bool r4 = false;
		g_arg1 = NULL;
		const bool c4 = CallIsWrapX(S, globalsRef, a4, &r4);
		Check("[5482] a copy of Map as the colon call's self: kLLib(\"Map\") end to end, the DLL gets the server's Map",
		      self && c4 && r4 && g_arg1 == serverMap, Fmt("self %d, called %d, same %d", self, c4, g_arg1 == serverMap));
		lua_close(E4);
	}

	// The same call with the argument by value (the encoding before 5482): the DLL's result is the same.
	{
		lua_State* E2 = luaL_newstate();
		luaL_openlibs(E2);
		lua_createtable(E2, 0, 0);
		lua_pushnumber(E2, 1);
		lua_pushcclosure(E2, Thunk, 1);
		lua_setfield(E2, -2, "IsWrapX");
		vpipc::Writer w2;
		w2.reset(buf, sizeof(buf), true);
		w2.u32(1);
		EncodeArg(E2, lua_gettop(E2), w2);  // not recorded in E2: by value
		std::vector<uint8_t> a2(w2.data(), w2.data() + w2.size());
		bool res2 = false;
		const bool c2 = CallIsWrapX(S, globalsRef, a2, &res2);
		Check("by value (an unrecorded table): the DLL gets a new table as argument 1 and returns the same result",
		      c2 && res2 == res && g_arg1Type == LUA_TTABLE && g_arg1 != serverMap);
		lua_close(E2);
	}

	// The decoder alone.
	{
		vpipc::Writer d;
		uint8_t b2[128];
		d.reset(b2, sizeof(b2), true);
		d.u32(vpw::kLLib);
		d.str("Map", 3);
		d.u32(vpw::kLLib);
		d.str("Game", 4);
		d.u32(vpw::kLLib);
		d.str("NoSuchLibrary", 13);
		d.u32(vpw::kLLib);
		d.str("SomeNumber", 10);
		vpipc::Reader r;
		r.reset(d.data(), d.size());
		const long bad0 = g_libBad;
		Decode(S, r, globalsRef, 0);
		lua_getglobal(S, "Map");
		Check("[5482] kLLib(\"Map\") decodes to the scratch state's global Map (rawequal)", lua_rawequal(S, -1, -2) != 0);
		lua_settop(S, baseS);
		Decode(S, r, globalsRef, 0);
		lua_getglobal(S, "Game");
		Check("[5482] kLLib(\"Game\") decodes to the global Game (rawequal)", lua_rawequal(S, -1, -2) != 0);
		lua_settop(S, baseS);
		Decode(S, r, globalsRef, 0);
		Check("[5482] (negative) kLLib of an unknown name: an empty table, counted (the server's LOUD line)",
		      lua_istable(S, -1) && !ProxyLibRef::IsNonEmptyTable(S, -1) && g_libBad == bad0 + 1,
		      Fmt("type %d, bad %ld", lua_type(S, -1), g_libBad - bad0));
		lua_settop(S, baseS);
		Decode(S, r, globalsRef, 0);
		Check("[5482] (negative) kLLib of a global that is not a table (SomeNumber): an empty table, counted",
		      lua_istable(S, -1) && g_libBad == bad0 + 2);
		lua_settop(S, baseS);
		Check("[5482] the four values used the whole payload", r.ok() && r.remaining() == 0);
	}

	// SrvLuaLibRef::Push directly: a scratch thread with its own globals, LUA_NOREF, NULL, the stack balance.
	{
		lua_State* T = lua_newthread(S);
		lua_newtable(T);  // the thread's own globals, with __index to the main globals (as the server's S threads)
		lua_newtable(T);
		lua_rawgeti(T, LUA_REGISTRYINDEX, globalsRef);
		lua_setfield(T, -2, "__index");
		lua_setmetatable(T, -2);
		lua_newtable(T);  // and a thread-own global Map that is not the DLL's
		lua_setfield(T, -2, "Map");
		lua_replace(T, LUA_GLOBALSINDEX);
		const int t0 = lua_gettop(T);
		const bool ok = SrvLuaLibRef::Push(T, globalsRef, "Map", 3);
		lua_rawgeti(T, LUA_REGISTRYINDEX, globalsRef);
		lua_getfield(T, -1, "Map");
		Check("on a scratch thread with its own globals: the main state's Map (the DLL's registration), not the thread's",
		      ok && lua_rawequal(T, -1, t0 + 1) != 0 && lua_gettop(T) == t0 + 3);
		lua_settop(T, t0);
		Check("(negative) LUA_NOREF: an empty table and false, one value pushed",
		      !SrvLuaLibRef::Push(T, LUA_NOREF, "Map", 3) && lua_istable(T, -1) && lua_gettop(T) == t0 + 1);
		lua_settop(T, t0);
		Check("(negative) a NULL name: an empty table and false",
		      !SrvLuaLibRef::Push(T, globalsRef, NULL, 0) && lua_istable(T, -1) && lua_gettop(T) == t0 + 1);
		lua_settop(T, t0);
		lua_pushnumber(T, 1);
		const int bad = luaL_ref(T, LUA_REGISTRYINDEX);  // a registry slot that is not a table
		Check("(negative) a globals ref that is not a table: an empty table and false",
		      !SrvLuaLibRef::Push(T, bad, "Map", 3) && lua_istable(T, -1) && lua_gettop(T) == t0 + 1);
		lua_settop(T, t0);
		// VP 5.5.1's form: the DLL's Map is a full userdata on the server (a static of #13489): pushed as it is.
		lua_newuserdata(S, 8);
		lua_setglobal(S, "MapU");
		const bool okU = SrvLuaLibRef::Push(T, globalsRef, "MapU", 4);
		lua_getglobal(S, "MapU");
		lua_xmove(S, T, 1);
		Check("a library that is a full userdata (VP 5.5.1's Map static): kLLib pushes that userdata (rawequal)",
		      okU && lua_type(T, -2) == LUA_TUSERDATA && lua_rawequal(T, -1, -2) != 0);
		lua_settop(T, t0);
		lua_settop(S, baseS);
	}

	// (negative) a truncated kLLib: the reader fails, a nil is pushed.
	{
		vpipc::Writer d;
		uint8_t b2[64];
		d.reset(b2, sizeof(b2), true);
		d.u32(vpw::kLLib);
		d.str("Map", 3);
		vpipc::Reader r;
		r.reset(d.data(), 6);  // the tag and half of the length
		const int t0 = lua_gettop(S);
		Decode(S, r, globalsRef, 0);
		Check("[5482] (negative) a truncated kLLib: not ok, a nil pushed", !r.ok() && lua_isnil(S, -1) && lua_gettop(S) == t0 + 1);
		lua_settop(S, baseS);
	}

	// Cost on the server: decoding Map as argument 1, 200,000 times, by reference and by value.
	{
		LARGE_INTEGER f, a0, a1, b0, b1;
		QueryPerformanceFrequency(&f);
		vpipc::Writer v;
		std::vector<uint8_t> byValue;
		{
			lua_State* E3 = luaL_newstate();
			lua_createtable(E3, 0, kMapN);
			for (int i = 0; i < kMapN; ++i)
			{
				lua_pushnumber(E3, i < 3 ? i + 1 : 100 + i);
				lua_pushcclosure(E3, Thunk, 1);
				lua_setfield(E3, -2, Fmt("Fn%02d", i).c_str());
			}
			uint8_t b3[4096];
			v.reset(b3, sizeof(b3), true);
			EncodeArg(E3, lua_gettop(E3), v);
			byValue.assign(v.data(), v.data() + v.size());
			lua_close(E3);
		}
		std::vector<uint8_t> byRef(args.begin() + 4, args.end());
		const int n = 200000;
		QueryPerformanceCounter(&a0);
		for (int i = 0; i < n; ++i)
		{
			vpipc::Reader r;
			r.reset(&byRef[0], (uint32_t)byRef.size());
			Decode(S, r, globalsRef, 0);
			lua_settop(S, baseS);
		}
		QueryPerformanceCounter(&a1);
		QueryPerformanceCounter(&b0);
		for (int i = 0; i < n; ++i)
		{
			vpipc::Reader r;
			r.reset(&byValue[0], (uint32_t)byValue.size());
			Decode(S, r, globalsRef, 0);
			lua_settop(S, baseS);
		}
		QueryPerformanceCounter(&b1);
		printf("info [%s] server decode of Map as argument 1: by reference %.3f us (%u bytes), by value %.3f us (%u bytes)\n",
		       kArm, Us(a0, a1, f, n), (unsigned)byRef.size(), Us(b0, b1, f, n), (unsigned)byValue.size());
	}
	Check("[5482] no unknown tag reached the decoder", g_unknownTags == 0, Fmt("%ld unknown", g_unknownTags));
	lua_close(E);
	lua_close(S);
}
}  // namespace

int main(int argc, char** argv)
{
	for (int i = 1; i < argc; ++i)
		if (strcmp(argv[i], "-v") == 0) g_verbose = true;
	printf("libref_unit arm: %s\n", kArm);
	Run();
	printf("libref_unit: %d/%d checks passed\n", g_checks - g_failed, g_checks);
	return g_failed ? 1 : 0;
}
