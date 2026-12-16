// srv_lua_libref.h - ticket 5482: the server's decoding of vp_wire.h kLLib, a library table the proxy sends by
// reference (proxy/src/proxy_libref.h). Hand-written; used by srv_remote_lua.cpp (DecodeValue) and by
// server/tests/remote/libref.
//
// kLLib(name) pushes the global `name` of the scratch state's main globals table (LuaCtx::globalsRef): the table the
// DLL's own RegisterScriptLibraries built on that state, the same relation as on stock, where a colon call such as
// Map:IsWrapX() gives the DLL the VM's own Map table as argument 1. Before 5482 the argument was a by-value copy built
// per call (about 1.2 KB and a wrapper closure per function, research/03-dll-engine-boundary/server-host.md section 22).
// On VP 5.5.1's DLL (upstream master's form, pin 22a12e2bc) the DLL's Map and Game are full userdata on the server (the
// statics of #13489) while the engine's are tables built from the function names: kLLib("Map") then pushes that
// userdata, which is what the DLL's own VM holds as Map, as on stock. A name whose global is neither a table nor a
// userdata (none is expected) pushes an empty table, and the caller counts it and writes a LOUD line.
#ifndef SRV_LUA_LIBREF_H
#define SRV_LUA_LIBREF_H

#include <lua.h>
#include <lauxlib.h>

#include <stdint.h>

namespace SrvLuaLibRef
{
// Pushes the library `name` (len bytes, a table or a full userdata) of the globals table held in L's registry at
// globalsRef. Returns false (and pushes an empty table) when that global is neither or the name is missing.
inline bool Push(lua_State* L, int globalsRef, const char* name, uint32_t len)
{
	if (!name || globalsRef == LUA_NOREF || globalsRef == LUA_REFNIL)
	{
		lua_newtable(L);
		return false;
	}
	lua_rawgeti(L, LUA_REGISTRYINDEX, globalsRef);
	if (!lua_istable(L, -1))
	{
		lua_pop(L, 1);
		lua_newtable(L);
		return false;
	}
	lua_pushlstring(L, name, len);
	lua_rawget(L, -2);  // raw: the globals' own value, never an __index of the scratch thread's globals
	lua_remove(L, -2);
	if (lua_istable(L, -1) || lua_type(L, -1) == LUA_TUSERDATA)
		return true;
	lua_pop(L, 1);
	lua_newtable(L);
	return false;
}
}  // namespace SrvLuaLibRef

#endif  // SRV_LUA_LIBREF_H
