// srv_lua_callee.h - ticket 5491: the callee of a kRt_LuaCall (and kRt_LuaSweep) from a per-state cache of the
// closures the server builds for DLL function ids. Hand-written; used by srv_remote_lua.cpp and by
// server/tests/remote/luacrossing.
//
// Before 5491 every crossing decoded its callee as any kLCFunc value: FuncOf(id) under the function table's SRW lock,
// then PushFunc, which builds the function again: one new C closure for a plain C function, two for upstream master's
// wrapped form (protectedWrapperAux{f}, issue 0313), four for an aux method (ticket 5348). 5488's profile put that part
// at 0.27 us of each of about 10 M crossings a map (research/03-dll-engine-boundary/server-host.md 22.4, `dfn`).
//
// The closure of an id is the same on every call: the function table only grows (an id's (f, wrapper, aux) never
// changes), the wrapper only reads its upvalue (CvLuaSupport.cpp protectedWrapperAux at the pin 22a12e2bc: pushes
// upvalue 1 and calls it), and no DLL function reads or sets its environment (no LUA_ENVIRONINDEX, lua_getfenv or
// lua_setfenv in CvGameCoreDLL_Expansion2 at the pin). So the first push of an id in a state is kept in that state's
// registry and the next call pushes the kept closure: one lua_rawgeti, no lock, no allocation. Only the callee
// position uses it: a function passed as an argument is still built per value (DecodeValue), as before.
//
// A cache belongs to one lua_State (its registry); the server's scratch states live as long as their service thread
// and are never closed, so the refs are never released. Ids past kMaxIds are pushed as before, uncached.
#ifndef SRV_LUA_CALLEE_H
#define SRV_LUA_CALLEE_H

#include <lua.h>
#include <lauxlib.h>

#include <stdint.h>
#include <string.h>
#include <vector>

namespace SrvLuaCallee
{
const uint32_t kMaxIds = 1u << 16;  // the DLL registers about 4,300 functions; a larger id is pushed uncached

struct Cache
{
	lua_State* L;           // the state whose registry holds the refs (NULL until the first Keep)
	std::vector<int> refs;  // by function id: a registry ref of the kept closure, or 0 (none yet)
	long hits, keeps;       // counters for the report
	Cache() : L(NULL), hits(0), keeps(0) {}
};

// Pushes the kept closure of id and returns true; false (nothing pushed) when none is kept for that id in L.
inline bool Push(lua_State* L, Cache& c, uint32_t id)
{
#ifdef LUACALLEE_TODAY
	(void)L, (void)c, (void)id;
	return false;  // the failing-first arm (server/tests/remote/luacrossing): as before 5491, nothing is kept
#else
	if (c.L != L || id >= c.refs.size() || c.refs[id] <= 0) return false;
	lua_rawgeti(L, LUA_REGISTRYINDEX, c.refs[id]);
	++c.hits;
	return true;
#endif
}

// Keeps the function on the top of L (left there) as id's closure. Nothing happens for an id past kMaxIds, a value
// that is not a function, or a state other than the cache's first.
inline void Keep(lua_State* L, Cache& c, uint32_t id)
{
	if (id == 0 || id >= kMaxIds || !lua_isfunction(L, -1)) return;
	if (!c.L) c.L = L;
	if (c.L != L) return;
	if (id >= c.refs.size()) c.refs.resize((size_t)id + 1u, 0);
	if (c.refs[id] > 0) return;
	lua_pushvalue(L, -1);
	const int ref = luaL_ref(L, LUA_REGISTRYINDEX);
	if (ref > 0)
	{
		c.refs[id] = ref;
		++c.keeps;
	}
}

// srv_rt.cpp OnCall's private copy of a served call's arguments (the channel's data area is overwritten by the next
// nested call on the channel). Before 5491 it was a std::vector per call, so every served call allocated and freed a
// heap block; now up to kInline bytes (every kRt_LuaCall of the map script: a few dozen) stay in this object, on the
// caller's stack, and only larger arguments take the heap. data() is NULL for an empty copy, as the vector's was.
class ArgsCopy
{
public:
	enum { kInline = 256 };
	ArgsCopy(const uint8_t* p, uint32_t n) : m_p(NULL), m_n(n)
	{
		if (!n) return;
#ifndef LUACALLEE_TODAY
		if (n <= (uint32_t)kInline)
		{
			memcpy(m_inl, p, n);
			m_p = m_inl;
			return;
		}
#endif
		m_big.assign(p, p + n);
		m_p = &m_big[0];
	}
	const uint8_t* data() const { return m_p; }
	uint32_t size() const { return m_n; }

private:
	ArgsCopy(const ArgsCopy&);  // m_p may point into m_inl: no copies
	ArgsCopy& operator=(const ArgsCopy&);
	uint8_t m_inl[kInline];
	std::vector<uint8_t> m_big;
	const uint8_t* m_p;
	uint32_t m_n;
};

// Pushes the C function f as a closure without upvalues kept in L's registry under the light userdata key (made and
// kept on the first call in a Lua universe). For srv_lua.cpp LuaPCall's error handler: before 5491 every protected
// call pushed a new closure of it (lua_pushcfunction allocates one). The function called is f either way.
inline void PushKeptCFunction(lua_State* L, const void* key, lua_CFunction f)
{
#ifdef LUACALLEE_TODAY
	(void)key;
	lua_pushcfunction(L, f);  // as before 5491
#else
	lua_checkstack(L, 3);
	lua_pushlightuserdata(L, const_cast<void*>(key));
	lua_rawget(L, LUA_REGISTRYINDEX);
	if (lua_tocfunction(L, -1) == f) return;
	lua_pop(L, 1);
	lua_pushcfunction(L, f);
	lua_pushlightuserdata(L, const_cast<void*>(key));
	lua_pushvalue(L, -2);
	lua_rawset(L, LUA_REGISTRYINDEX);
#endif
}
}  // namespace SrvLuaCallee

#endif
