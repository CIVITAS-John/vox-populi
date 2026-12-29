// proxy_mapanswer.h - ticket 5488 (Restart Game / a new map, steps 2a and 2b of research/03-dll-engine-boundary/
// server-host.md 22.5): the proxy answers the map's dimensions and structure itself, exactly, without a crossing.
// Header-only, C++03, no proxy state (proxy/tests/mapanswer/ drives it against stock Lua 5.1.4); proxy_lua.cpp keeps
// the state and calls it from LuaCallImpl, proxy_rt.cpp marks the engine calls.
//
// What is answered (by the name the proxy learns for a DLL function id; the DLL's CvLuaMap.cpp of the 0.1b8 pin
// 22a12e2bc, read 2026-12-11):
//   kDims     Map.GetGridSize, Map.IsWrapX, Map.IsWrapY: the DLL reads no argument (lGetGridSize, lIsWrapX/Y push the
//             map's values), so any call with no argument or with one plain table (the colon call's library self) has
//             the same reply. Anything else (an instance, a number, two arguments) crosses.
//   kCoords   Map.GetPlot, Map.PlotDirection, Map.PlotXYWithRangeCheck, Map.GetPlotByIndex: lua_tointeger of arguments
//             1..5, a plot of the map's array (or nil). Kept only when 1..5 arguments are all numbers with an integral
//             value in the int32 range (the key is those values); a colon call (a table first) or anything else crosses.
//   kPlotSelf Plot.GetX, Plot.GetY, Plot.GetIndex: one argument, a plot instance; the key is the instance's token (one
//             (type name, server pointer) for the whole process, never reused: proxy_lua.cpp TokenFor).
// Only a status-0 RETURN of at most kReplyMax bytes is kept (an error or a table result is never kept); a hit pushes
// the kept bytes exactly as the crossing's RETURN would be pushed (PushReplyBytes).
//
// When an answer is exact (the generation rule) [C on the pin: the map's size, wrap and plot array change only in
// CvMap::init / reset / uninit / Read, reached from CvGame's init and the engine's map and game calls; no Lua function of
// the DLL reaches them (grep of CvGameCoreDLL_Expansion2/Lua for init, reset, uninit, read of the map: none)]:
//   - DLL code runs only while the EXE waits in a call into the server. A Lua call (kRt_LuaCall, kRt_LuaSweep, and the
//     Lua bookkeeping calls kRt_LuaRelease and kRt_LuaDescribeType) never changes the map; any other call into the
//     server (an engine call: ICvGame2::Init, a load, the map's Init, World Builder, ...) may.
//   - So the generation moves when such an engine call is sent and when it returns (EngineCall), and when the DLL calls
//     out to the EXE (Served): DLL code of an engine call in flight may have changed the map before calling out (the map
//     script itself runs inside a served CallCFunction while ICvGame2::Init is in flight on its thread).
//   - An answer is kept and given only in the generation it was read in, and only while no OTHER thread has an engine
//     call in flight (DLL code could then be changing the map at the same moment); the caller's own engine call in flight
//     is waiting for this very thread, so its DLL code is not running.
//   Restart Game and a load: their engine calls (ICvGame Uninit/Init, Read, the map's Init) move the generation at
//   their start and end and at every call out in between, so nothing read before them is answered after them.
#pragma once
#include <windows.h>
#include <stdint.h>
#include <string.h>
#include <stdlib.h>
extern "C" {
#include <lua.h>
}

namespace ProxyMapAnswer
{
enum Kind
{
	kNone = 0,
	kDims = 1,
	kCoords = 2,
	kPlotSelf = 3
};

inline Kind KindOfName(const char* name)
{
	static const struct
	{
		const char* n;
		Kind k;
	} t[] = {{"Map.GetGridSize", kDims},
	         {"Map.IsWrapX", kDims},
	         {"Map.IsWrapY", kDims},
	         {"Map.GetPlot", kCoords},
	         {"Map.PlotDirection", kCoords},
	         {"Map.PlotXYWithRangeCheck", kCoords},
	         {"Map.GetPlotByIndex", kCoords},
	         {"Plot.GetX", kPlotSelf},
	         {"Plot.GetY", kPlotSelf},
	         {"Plot.GetIndex", kPlotSelf}};
	if (!name) return kNone;
	for (size_t i = 0; i < sizeof(t) / sizeof(t[0]); ++i)
		if (strcmp(name, t[i].n) == 0) return t[i].k;
	return kNone;
}

// ------------------------------------------------------------------------------------------------ the generation
struct Gen
{
	volatile LONG gen;       // moves at every event above
	volatile LONG inflight;  // engine calls in flight, all threads
};

// The methods that never change the map (the Lua crossings and their bookkeeping): vp_wire.h's values, repeated here
// so that this header needs no proxy include (proxy/tests/mapanswer checks them against vp_wire.h).
// Ticket 5605: + kRt_LuaCallLean (a kRt_LuaCall in a fixed record; it never reaches EngineCall either, its send path
// in proxy_rt.cpp skips the engine-call scope, but a method that is a Lua call must be one here too).
const uint32_t kRtLuaDescribeType = 0xFFF00011u, kRtLuaCall = 0xFFF00012u, kRtLuaRelease = 0xFFF00014u,
               kRtLuaSweep = 0xFFF00015u, kRtLuaCallLean = 0xFFF00016u;
inline bool IsLuaMethod(uint32_t m)
{
	return m == kRtLuaCall || m == kRtLuaSweep || m == kRtLuaRelease || m == kRtLuaDescribeType || m == kRtLuaCallLean;
}

// An engine call is sent (begin = true) or has returned (begin = false); `mine` is this thread's own count.
inline void EngineCall(Gen& g, LONG& mine, uint32_t method, bool begin)
{
	if (IsLuaMethod(method)) return;
	InterlockedIncrement(&g.gen);
	if (begin)
	{
		++mine;
		InterlockedIncrement(&g.inflight);
	}
	else
	{
		--mine;
		InterlockedDecrement(&g.inflight);
	}
	InterlockedIncrement(&g.gen);
}

// The DLL calls out to the EXE (a served call starts or ends on this side).
inline void Served(Gen& g) { InterlockedIncrement(&g.gen); }

// True when answers may be used now; *gen = the generation to use.
inline bool Usable(const Gen& g, LONG mine, uint32_t* gen)
{
	const LONG g0 = g.gen;
	MemoryBarrier();
	const LONG others = g.inflight - mine;
	MemoryBarrier();
	if (others != 0 || g.gen != g0) return false;
	*gen = (uint32_t)g0;
	return true;
}

// ------------------------------------------------------------------------------------------------ keys and the cache
const uint32_t kMaxArgs = 5, kReplyMax = 40;

struct Key
{
	uint32_t fid;
	uint32_t n;  // number of values in a
	int32_t a[kMaxArgs];
};

// The token of a plot instance at idx (proxy_lua.cpp: a master-form userdata's or an instance table's __instance).
typedef bool (*TokenFn)(lua_State* L, int idx, uint32_t* tok);

inline bool IntegralArg(lua_State* L, int idx, int32_t* out)
{
	if (lua_type(L, idx) != LUA_TNUMBER) return false;
	const lua_Number v = lua_tonumber(L, idx);
	if (!(v >= -2147483648.0 && v <= 2147483647.0)) return false;
	const int32_t i = (int32_t)v;
	if ((lua_Number)i != v) return false;
	*out = i;
	return true;
}

// The key of a call of a kind-`kind` function with arguments L[first .. first+nargs-1]; false: the call crosses.
inline bool KeyOf(lua_State* L, Kind kind, uint32_t fid, int first, int nargs, TokenFn token, Key& k)
{
	memset(&k, 0, sizeof(k));
	k.fid = fid;
	switch (kind)
	{
	case kDims:
		if (nargs == 0) return true;
		if (nargs != 1 || lua_type(L, first) != LUA_TTABLE) return false;
		lua_pushstring(L, "__instance");  // an instance table is not a library self
		lua_rawget(L, first);
		{
			const bool inst = !lua_isnil(L, -1);
			lua_pop(L, 1);
			return !inst;
		}
	case kCoords:
		if (nargs < 1 || nargs > (int)kMaxArgs) return false;
		for (int i = 0; i < nargs; ++i)
			if (!IntegralArg(L, first + i, &k.a[i])) return false;
		k.n = (uint32_t)nargs;
		return true;
	case kPlotSelf:
	{
		uint32_t tok = 0;
		if (nargs != 1 || !token || !token(L, first, &tok) || tok == 0) return false;
		k.a[0] = (int32_t)tok;
		k.n = 1;
		return true;
	}
	default: return false;
	}
}

struct Entry
{
	uint32_t gen;
	uint32_t used;
	Key k;
	uint32_t len;
	uint8_t reply[kReplyMax];
};

inline bool SameKey(const Key& a, const Key& b)
{
	if (a.fid != b.fid || a.n != b.n) return false;
	for (uint32_t i = 0; i < a.n; ++i)
		if (a.a[i] != b.a[i]) return false;
	return true;
}

inline uint32_t Hash(const Key& k)
{
	uint32_t h = 2166136261u ^ k.fid;
	h *= 16777619u;
	h ^= k.n;
	h *= 16777619u;
	for (uint32_t i = 0; i < k.n; ++i)
	{
		h ^= (uint32_t)k.a[i];
		h *= 16777619u;
	}
	return h ^ (h >> 15);
}

// A status-0 RETURN of at most kReplyMax bytes (status u32 0, u32 n, the values): the replies kept.
inline bool Keepable(const uint8_t* r, uint32_t len)
{
	if (!r || len < 8 || len > kReplyMax) return false;
	uint32_t st;
	memcpy(&st, r, 4);
	return st == 0;
}

// One direct-mapped table per thread (a slot holds the last key that hashed there).
class Cache
{
public:
	Cache() : m_t(NULL), m_mask(0) {}
	~Cache() { free(m_t); }
	bool Init(uint32_t slots)  // a power of two
	{
		if (m_t || !slots || (slots & (slots - 1))) return m_t != NULL;
		m_t = static_cast<Entry*>(calloc(slots, sizeof(Entry)));
		if (!m_t) return false;
		m_mask = slots - 1;
		return true;
	}
	// The kept reply of k in generation gen, or NULL.
	const Entry* Find(const Key& k, uint32_t gen) const
	{
		if (!m_t) return NULL;
		const Entry& e = m_t[Hash(k) & m_mask];
		return (e.used && e.gen == gen && SameKey(e.k, k)) ? &e : NULL;
	}
	bool Put(const Key& k, uint32_t gen, const uint8_t* reply, uint32_t len)
	{
		if (!m_t || !Keepable(reply, len)) return false;
		Entry& e = m_t[Hash(k) & m_mask];
		e.used = 1;
		e.gen = gen;
		e.k = k;
		e.len = len;
		memcpy(e.reply, reply, len);
		return true;
	}
	uint32_t Slots() const { return m_t ? m_mask + 1 : 0; }

private:
	Cache(const Cache&);
	Cache& operator=(const Cache&);
	Entry* m_t;
	uint32_t m_mask;
};

const uint32_t kSlots = 16384;  // 16384 x 80 B = 1.25 MB, only on a thread that asks these functions

// proxy_lua.cpp: the process's generation; proxy_rt.cpp calls these at every call into the server (End) and every
// served call (OnCall).
void OnEngineCall(uint32_t method, bool begin);
void OnServed();
void FreeThread();  // DLL_THREAD_DETACH and the unload: this thread's cache

// Counters (proxy_lua.cpp keeps one set; the report prints them).
struct Counts
{
	volatile LONG hits, stores, misses, noKey, unusable, verified, mismatches;
};
}  // namespace ProxyMapAnswer
