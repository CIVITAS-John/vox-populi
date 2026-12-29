// mapanswer_test.cpp - unit test of proxy/src/proxy_mapanswer.h (ticket 5488): the map's dimensions (GetGridSize,
// IsWrapX, IsWrapY) and structure (GetPlot, PlotDirection, PlotXYWithRangeCheck, GetPlotByIndex, Plot.GetX/GetY/GetIndex)
// answered in the proxy without a crossing, exactly: only in the generation the reply was read in, only while no other
// thread has an engine call in flight. Against stock Lua 5.1.4 built from source; no game, nothing of the game. The
// call path is modelled here from proxy_lua.cpp's LuaCallImpl (MapAnswer before the crossing, MapKeep after it) and the
// server by a fake map whose replies are made from its state. Built with -DMAPANSWER_TODAY the model leaves out both
// steps, as proxy_lua.cpp before 5488 (every call crosses): the failing-first run (the checks marked [5488] must FAIL
// there and no other). Built and run by test_mapanswer.py. Prints "mapanswer_test: N/M checks passed"; exit 0 only when
// all pass. Written 2026-12-11 for this repository (GPL-3.0-or-later).
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <string>
#include <vector>
#include <windows.h>

#include "proxy_mapanswer.h"
#include "vp_wire.h"

extern "C" {
#include "lualib.h"
#include "lauxlib.h"
}

namespace
{
int g_checks = 0, g_failed = 0;
bool g_verbose = false;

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

using namespace ProxyMapAnswer;

// ------------------------------------------------------------------ the fake server: a map and its replies
enum Fid
{
	kFGridSize = 11,
	kFWrapX,
	kFWrapY,
	kFGetPlot,
	kFPlotDirection,
	kFRange,
	kFByIndex,
	kFGetX,
	kFGetY,
	kFGetIndex,
	kFRand,  // not answered here (Map.Rand)
	kFBig,   // a kCoords function whose reply is larger than kReplyMax (a test name)
	kFErr,   // a kCoords function that answers a Lua error (a test name)
	kFCount
};
const char* const kNames[kFCount] = {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, "Map.GetGridSize", "Map.IsWrapX", "Map.IsWrapY",
                                     "Map.GetPlot", "Map.PlotDirection", "Map.PlotXYWithRangeCheck",
                                     "Map.GetPlotByIndex", "Plot.GetX", "Plot.GetY", "Plot.GetIndex", "Map.Rand",
                                     "Map.GetPlot", "Map.GetPlot"};
uint8_t g_kind[kFCount];

struct FakeMap
{
	int w, h;
	bool wx, wy;
	uint32_t base;  // the plot array's "address"
} g_map = {140, 88, true, false, 0x10000000u};
int g_crossings = 0;
uint32_t g_rand = 1;
void (*g_duringCrossing)() = NULL;  // runs inside the next crossing (a nested served call, another thread's call)

// A RETURN: u32 status, u32 n, n x f64 (enough for the header: it only reads the status and keeps the bytes).
std::string Ret(uint32_t status, const double* v, uint32_t n)
{
	std::string s;
	s.append(reinterpret_cast<const char*>(&status), 4);
	s.append(reinterpret_cast<const char*>(&n), 4);
	for (uint32_t i = 0; i < n; ++i) s.append(reinterpret_cast<const char*>(&v[i]), 8);
	return s;
}
int ArgInt(lua_State* L, int idx) { return (int)lua_tointeger(L, idx); }
double PlotAt(int x, int y)
{
	if (g_map.wx) x = ((x % g_map.w) + g_map.w) % g_map.w;
	if (g_map.wy) y = ((y % g_map.h) + g_map.h) % g_map.h;
	if (x < 0 || y < 0 || x >= g_map.w || y >= g_map.h) return 0;  // nil
	return (double)(g_map.base + 64u * (uint32_t)(y * g_map.w + x));
}
std::string FakeServer(uint32_t fid, lua_State* L, int first, int nargs)
{
	++g_crossings;
	if (g_duringCrossing)
	{
		void (*f)() = g_duringCrossing;
		g_duringCrossing = NULL;
		f();
	}
	double v[8];
	switch (fid)
	{
	case kFGridSize: v[0] = g_map.w; v[1] = g_map.h; return Ret(0, v, 2);
	case kFWrapX: v[0] = g_map.wx; return Ret(0, v, 1);
	case kFWrapY: v[0] = g_map.wy; return Ret(0, v, 1);
	case kFGetPlot: v[0] = PlotAt(ArgInt(L, first), ArgInt(L, first + 1)); return Ret(0, v, 1);
	case kFPlotDirection: v[0] = PlotAt(ArgInt(L, first) + ArgInt(L, first + 2), ArgInt(L, first + 1)); return Ret(0, v, 1);
	case kFRange: v[0] = PlotAt(ArgInt(L, first) + ArgInt(L, first + 2), ArgInt(L, first + 1) + ArgInt(L, first + 3)); return Ret(0, v, 1);
	case kFByIndex: v[0] = g_map.base + 64.0 * ArgInt(L, first); return Ret(0, v, 1);
	case kFGetX:
	case kFGetY:
	case kFGetIndex:
	{
		uint32_t tok = 0;
		if (lua_type(L, first) == LUA_TTABLE)
		{
			lua_pushstring(L, "__instance");
			lua_rawget(L, first);
			tok = (uint32_t)(uintptr_t)lua_touserdata(L, -1);
			lua_pop(L, 1);
		}
		if (!tok) return Ret(1, v, 0);  // the DLL's instance check fails: a Lua error
		const uint32_t idx = (tok - g_map.base) / 64u;
		v[0] = fid == kFGetX ? (double)(idx % (uint32_t)g_map.w) : fid == kFGetY ? (double)(idx / (uint32_t)g_map.w) : idx;
		return Ret(0, v, 1);
	}
	case kFRand: v[0] = (double)(g_rand = g_rand * 1103515245u + 12345u); return Ret(0, v, 1);
	case kFBig: for (int i = 0; i < 8; ++i) v[i] = i; return Ret(0, v, 8);
	case kFErr: return std::string("\x01\0\0\0\x05\0\0\0error", 13);
	default: return Ret(1, v, 0);
	}
	(void)nargs;
}

// ------------------------------------------------------------------ the model call path (proxy_lua.cpp LuaCallImpl)
Gen g_gen = {0, 0};
LONG t_mine = 0;  // the test is single-threaded: "another thread" is modelled by g_gen.inflight
Cache* t_cache = NULL;
bool TokenOf(lua_State* L, int idx, uint32_t* tok)
{
	if (lua_type(L, idx) != LUA_TTABLE) return false;
	lua_pushstring(L, "__instance");
	lua_rawget(L, idx);
	const bool ok = lua_islightuserdata(L, -1) != 0;
	if (ok) *tok = (uint32_t)(uintptr_t)lua_touserdata(L, -1);
	lua_pop(L, 1);
	return ok;
}

// The call of DLL function fid with L's whole stack as arguments; returns its reply bytes (what the thunk pushes).
std::string Call(lua_State* L, uint32_t fid)
{
	const int first = 1, nargs = lua_gettop(L);
#ifndef MAPANSWER_TODAY
	Key k;
	uint32_t gen = 0;
	bool keep = false;
	if (g_kind[fid] && KeyOf(L, (Kind)g_kind[fid], fid, first, nargs, TokenOf, k) && Usable(g_gen, t_mine, &gen))
	{
		if (!t_cache)
		{
			t_cache = new Cache();
			t_cache->Init(kSlots);
		}
		const Entry* e = t_cache->Find(k, gen);
		if (e) return std::string(reinterpret_cast<const char*>(e->reply), e->len);
		keep = true;
	}
#endif
	const std::string reply = FakeServer(fid, L, first, nargs);
#ifndef MAPANSWER_TODAY
	uint32_t now = 0;
	if (keep && Usable(g_gen, t_mine, &now) && now == gen)
		t_cache->Put(k, gen, reinterpret_cast<const uint8_t*>(reply.data()), (uint32_t)reply.size());
#endif
	return reply;
}

void Args(lua_State* L, const char* fmt, ...)  // n = number, t = plain table, i<tok> = instance table, s = string
{
	lua_settop(L, 0);
	va_list a;
	va_start(a, fmt);
	for (const char* p = fmt; *p; ++p)
	{
		if (*p == 'n') lua_pushnumber(L, va_arg(a, double));
		else if (*p == 't') lua_newtable(L);
		else if (*p == 's') lua_pushstring(L, "x");
		else if (*p == 'i')
		{
			const uint32_t tok = va_arg(a, uint32_t);
			lua_newtable(L);
			lua_pushstring(L, "__instance");
			lua_pushlightuserdata(L, (void*)(uintptr_t)tok);
			lua_rawset(L, -3);
		}
	}
	va_end(a);
}

// Two calls (args from fmt each time); the crossings they made.
int Twice(lua_State* L, uint32_t fid, std::string* r1, std::string* r2, const char* fmt, double a = 0, double b = 0,
          double c = 0)
{
	const int c0 = g_crossings;
	Args(L, fmt, a, b, c);
	*r1 = Call(L, fid);
	Args(L, fmt, a, b, c);
	*r2 = Call(L, fid);
	return g_crossings - c0;
}

void EngineCallAround(uint32_t method, void (*body)())
{
	EngineCall(g_gen, t_mine, method, true);
	if (body) body();
	EngineCall(g_gen, t_mine, method, false);
}
void ResizeMap() { g_map.w = 106; g_map.h = 66; g_map.wx = false; }
void RemakeSameSize() { g_map.base += 0x01000000u; }
void ServedNested() { Served(g_gen); }
void OtherThreadBegins() { InterlockedIncrement(&g_gen.inflight); InterlockedIncrement(&g_gen.gen); }
}  // namespace

int main(int argc, char** argv)
{
	g_verbose = argc > 1 && strcmp(argv[1], "-v") == 0;
	for (int i = 0; i < kFCount; ++i) g_kind[i] = kNames[i] ? (uint8_t)KindOfName(kNames[i]) : 0;
	lua_State* L = luaL_newstate();
	std::string r1, r2;
	int n;

	// --- the header's tables (both arms)
	Check("KindOfName: the three dimension functions are kDims", KindOfName("Map.GetGridSize") == kDims &&
	      KindOfName("Map.IsWrapX") == kDims && KindOfName("Map.IsWrapY") == kDims);
	Check("KindOfName: the four structure functions are kCoords", KindOfName("Map.GetPlot") == kCoords &&
	      KindOfName("Map.PlotDirection") == kCoords && KindOfName("Map.PlotXYWithRangeCheck") == kCoords &&
	      KindOfName("Map.GetPlotByIndex") == kCoords);
	Check("KindOfName: Plot.GetX/GetY/GetIndex are kPlotSelf", KindOfName("Plot.GetX") == kPlotSelf &&
	      KindOfName("Plot.GetY") == kPlotSelf && KindOfName("Plot.GetIndex") == kPlotSelf);
	Check("KindOfName: Map.Rand, Plot.GetTerrainType, Map.GetPlotXY, NULL and \"\" are not answered here",
	      KindOfName("Map.Rand") == kNone && KindOfName("Plot.GetTerrainType") == kNone &&
	      KindOfName("Map.GetPlotXY") == kNone && KindOfName(NULL) == kNone && KindOfName("") == kNone);
	Check("the Lua methods are vp_wire.h's", kRtLuaCall == vpw::kRt_LuaCall && kRtLuaSweep == vpw::kRt_LuaSweep &&
	      kRtLuaRelease == vpw::kRt_LuaRelease && kRtLuaDescribeType == vpw::kRt_LuaDescribeType &&
	      kRtLuaCallLean == vpw::kRt_LuaCallLean);  // ticket 5605
	Check("IsLuaMethod: kRt_LuaCallLean (5605) is a Lua method, the next id (0xFFF00017) is not",
	      IsLuaMethod(vpw::kRt_LuaCallLean) && !IsLuaMethod(0xFFF00017u));
	{
		Gen g = {5, 0};
		LONG mine = 0;
		EngineCall(g, mine, vpw::kRt_LuaCall, true);
		EngineCall(g, mine, vpw::kRt_LuaSweep, false);
		EngineCall(g, mine, vpw::kRt_LuaCallLean, true);   // ticket 5605
		EngineCall(g, mine, vpw::kRt_LuaCallLean, false);
		Check("a Lua call (kRt_LuaCall, kRt_LuaSweep, kRt_LuaCallLean) moves neither the generation nor the in-flight count",
		      g.gen == 5 && g.inflight == 0 && mine == 0);
		EngineCall(g, mine, 0x00010001u, true);
		const LONG g1 = g.gen;
		uint32_t gen = 0;
		const bool own = Usable(g, mine, &gen);
		EngineCall(g, mine, 0x00010001u, false);
		Check("an engine call moves the generation when sent and when returned; its own thread may still answer inside it",
		      g1 > 5 && g.gen > g1 && g.inflight == 0 && mine == 0 && own && gen == (uint32_t)g1, Fmt("%ld %ld", g1, g.gen));
		Gen g2 = {9, 1};
		Check("another thread's engine call in flight: not usable", !Usable(g2, 0, &gen));
		Check("Keepable: status 0 within kReplyMax only", Keepable((const uint8_t*)"\0\0\0\0\1\0\0\0", 8) &&
		      !Keepable((const uint8_t*)"\1\0\0\0\1\0\0\0", 8) && !Keepable(NULL, 8) &&
		      !Keepable((const uint8_t*)"\0\0\0\0", 4));
	}

	// --- [5488] answers within one generation
	n = Twice(L, kFGridSize, &r1, &r2, "");
	Check("[5488] Map.GetGridSize() twice in one generation: one crossing", n == 1, Fmt("%d crossings", n));
	Check("Map.GetGridSize(): both replies are the server's (140 x 88)", r1 == r2 && r1.size() == 24);
	n = Twice(L, kFWrapX, &r1, &r2, "t");
	Check("[5488] Map:IsWrapX() (the library table as self) twice: one crossing", n == 1, Fmt("%d crossings", n));
	{
		const int c0 = g_crossings;
		Args(L, "");
		const std::string r3 = Call(L, kFWrapX);
		Check("[5488] Map.IsWrapX() after Map:IsWrapX(): the same entry (the DLL reads no argument), no crossing",
		      g_crossings == c0 && r3 == r1);
	}
	n = Twice(L, kFGetPlot, &r1, &r2, "nn", 3, 4);
	Check("[5488] Map.GetPlot(3, 4) twice: one crossing", n == 1, Fmt("%d crossings", n));
	{
		const int c0 = g_crossings;
		Args(L, "nn", 4.0, 3.0);
		const std::string r3 = Call(L, kFGetPlot);
		Check("Map.GetPlot(4, 3) is another key: it crosses and differs from (3, 4)", g_crossings == c0 + 1 && r3 != r1);
	}
	n = Twice(L, kFPlotDirection, &r1, &r2, "nnn", 7, 8, 2);
	Check("[5488] Map.PlotDirection(7, 8, 2) twice: one crossing", n == 1, Fmt("%d crossings", n));
	n = Twice(L, kFByIndex, &r1, &r2, "n", 100);
	Check("[5488] Map.GetPlotByIndex(100) twice: one crossing", n == 1, Fmt("%d crossings", n));
	{
		const uint32_t tok = g_map.base + 64u * 300u;
		const int c0 = g_crossings;
		std::string a, b;
		lua_settop(L, 0);
		Args(L, "i", tok);
		a = Call(L, kFGetX);
		Args(L, "i", tok);
		b = Call(L, kFGetX);
		Check("[5488] Plot.GetX(plot) twice (the instance's token): one crossing", g_crossings - c0 == 1,
		      Fmt("%d crossings", g_crossings - c0));
		double x = -1;
		memcpy(&x, a.data() + 8, 8);
		Check("Plot.GetX(plot): the server's value (300 mod 140 = 20) both times", a == b && x == 20.0, Fmt("%g", x));
	}

	// --- never answered (both arms)
	n = Twice(L, kFRand, &r1, &r2, "nn", 1, 10);
	Check("Map.Rand twice: two crossings and two different values (not answered here)", n == 2 && r1 != r2);
	n = Twice(L, kFGetPlot, &r1, &r2, "nn", 1.5, 2);
	Check("Map.GetPlot(1.5, 2): not an integral argument: two crossings", n == 2);
	n = Twice(L, kFGetPlot, &r1, &r2, "tnn", 1, 2);
	Check("Map:GetPlot(1, 2) (a table first): the DLL reads the table as x: two crossings", n == 2);
	n = Twice(L, kFGetPlot, &r1, &r2, "ns", 1);
	Check("Map.GetPlot(1, \"x\"): a string argument: two crossings", n == 2);
	n = Twice(L, kFGetPlot, &r1, &r2, "nn", 4294967296.0, 1);
	Check("Map.GetPlot(2^32, 1): outside int32: two crossings", n == 2);
	n = Twice(L, kFGetPlot, &r1, &r2, "");
	Check("Map.GetPlot(): no argument: two crossings", n == 2);
	{
		const int c0 = g_crossings;
		Args(L, "i", 0x12345u);
		Call(L, kFGridSize);
		Args(L, "i", 0x12345u);
		Call(L, kFGridSize);
		Check("Map.GetGridSize(instance): an instance is no library self: two crossings", g_crossings - c0 == 2);
		Args(L, "nn", 1.0, 2.0);
		Call(L, kFGridSize);
		Args(L, "nn", 1.0, 2.0);
		Call(L, kFGridSize);
		Check("Map.GetGridSize(1, 2): two crossings", g_crossings - c0 == 4);
	}
	{
		const int c0 = g_crossings;
		Args(L, "n", 1.0);
		Call(L, kFGetX);
		Args(L, "n", 1.0);
		Call(L, kFGetX);
		Check("Plot.GetX(1): no instance: two crossings", g_crossings - c0 == 2);
	}
	n = Twice(L, kFErr, &r1, &r2, "nn", 1, 1);
	Check("a Lua error reply is never kept: two crossings", n == 2);
	n = Twice(L, kFBig, &r1, &r2, "nn", 2, 2);
	Check("a reply over kReplyMax bytes is never kept: two crossings", n == 2);

	// --- the generation: every answer after an engine call or a served call crosses again (both arms)
	Args(L, "");
	Call(L, kFGridSize);
	EngineCallAround(0x00010001u, ResizeMap);
	{
		const int c0 = g_crossings;
		Args(L, "");
		const std::string r = Call(L, kFGridSize);
		double w = 0, h = 0;
		memcpy(&w, r.data() + 8, 8);
		memcpy(&h, r.data() + 16, 8);
		Check("after an engine call that resized the map: GetGridSize crosses and gives the new size (106 x 66)",
		      g_crossings == c0 + 1 && w == 106 && h == 66, Fmt("%g x %g", w, h));
	}
	Args(L, "nn", 5.0, 5.0);
	r1 = Call(L, kFGetPlot);
	EngineCallAround(0x00010002u, RemakeSameSize);  // Restart Game: the same size, a new plot array
	{
		const int c0 = g_crossings;
		Args(L, "nn", 5.0, 5.0);
		r2 = Call(L, kFGetPlot);
		Check("Restart (same size, a new plot array): GetPlot(5, 5) crosses and gives the new plot", g_crossings == c0 + 1
		      && r1 != r2);
	}
	Args(L, "");
	Call(L, kFWrapX);
	ServedNested();  // the DLL called out: its code may have changed the map before
	{
		const int c0 = g_crossings;
		Args(L, "");
		Call(L, kFWrapX);
		Check("after a served call: IsWrapX crosses again", g_crossings == c0 + 1);
	}
	{
		g_duringCrossing = ServedNested;  // the DLL calls out during the crossing: the reply is not kept
		Args(L, "nn", 9.0, 9.0);
		Call(L, kFGetPlot);
		const int c0 = g_crossings;
		Args(L, "nn", 9.0, 9.0);
		Call(L, kFGetPlot);
		Args(L, "nn", 9.0, 9.0);
		Call(L, kFGetPlot);
		Check("[5488] a served call inside the crossing: that reply is not kept (the next call crosses), the next one is",
		      g_crossings == c0 + 1, Fmt("%d", g_crossings - c0));
	}
	{
		g_duringCrossing = OtherThreadBegins;  // another thread's engine call starts during the crossing
		const int c0 = g_crossings;
		for (int i = 0; i < 3; ++i)
		{
			Args(L, "nn", 11.0, 11.0);
			Call(L, kFGetPlot);
		}
		Check("another thread's engine call in flight: every call crosses, nothing is kept or answered",
		      g_crossings == c0 + 3);
		InterlockedDecrement(&g_gen.inflight);
		InterlockedIncrement(&g_gen.gen);
	}
	{
		// the caller's own engine call in flight (the map script inside ICvGame2::Init on its thread): answered
		EngineCall(g_gen, t_mine, 0x00010003u, true);
		Served(g_gen);  // the DLL calls the map script (CallCFunction)
		const int c0 = g_crossings;
		std::string a, b;
		Args(L, "nn", 12.0, 13.0);
		a = Call(L, kFGetPlot);
		Args(L, "nn", 12.0, 13.0);
		b = Call(L, kFGetPlot);
		Served(g_gen);
		EngineCall(g_gen, t_mine, 0x00010003u, false);
		Check("[5488] inside the thread's own engine call (the map script in Init): one crossing for two GetPlot",
		      g_crossings == c0 + 1 && a == b, Fmt("%d", g_crossings - c0));
	}

	// --- the cache's slots: a key that lands on a kept key's slot replaces it; the old key misses (exactness)
	{
		Cache c;
		Check("Cache::Init(16384)", c.Init(kSlots) && c.Slots() == kSlots);
		Check("Cache::Init refuses a size that is not a power of two", !Cache().Init(1000));
		Key a, b;
		memset(&a, 0, sizeof(a));
		a.fid = kFGetPlot;
		a.n = 2;
		a.a[0] = 1;
		a.a[1] = 1;
		b = a;
		bool found = false;
		for (int32_t x = 2; x < 2000000 && !found; ++x)
		{
			b.a[0] = x;
			found = (Hash(b) & (kSlots - 1)) == (Hash(a) & (kSlots - 1));
		}
		const uint8_t ra[12] = {0, 0, 0, 0, 1, 0, 0, 0, 7, 7, 7, 7}, rb[12] = {0, 0, 0, 0, 1, 0, 0, 0, 9, 9, 9, 9};
		c.Put(a, 3, ra, 12);
		const bool aThere = c.Find(a, 3) != NULL && c.Find(a, 4) == NULL;
		c.Put(b, 3, rb, 12);
		const Entry* eb = c.Find(b, 3);
		Check("Cache: a kept key is found in its generation only", aThere);
		Check("Cache: a colliding key replaces it; the old key then misses, the new one has its own bytes",
		      found && c.Find(a, 3) == NULL && eb && memcmp(eb->reply, rb, 12) == 0);
	}

	delete t_cache;
	lua_close(L);
	printf("mapanswer_test: %d/%d checks passed\n", g_checks - g_failed, g_checks);
	return g_failed ? 1 : 0;
}
