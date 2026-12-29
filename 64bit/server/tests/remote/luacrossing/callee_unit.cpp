// Ticket 5491: unit checks of server/src/remote/srv_lua_callee.h against stock Lua 5.1.4: the callee of a kRt_LuaCall
// pushed from a per-state cache of kept closures, and LuaPCall's error handler kept per Lua universe. Built by
// test_luacrossing_server.py once with -DLUACALLEE_TODAY (as before 5491: a new closure per call, the failing-first arm
// in which exactly the checks marked [5491] fail) and once as the server builds it. Own code, 2026-12-11
// (GPL-3.0-or-later).
extern "C" {
#include <lua.h>
#include <lauxlib.h>
#include <lualib.h>
}

#include "remote/srv_lua_callee.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <new>
#include <string>
#include <vector>

// ---- heap allocations counted (every operator new of the program; Lua's own heap uses realloc, not these) ----
static long g_news = 0;
void* operator new(size_t n)
{
	++g_news;
	void* p = malloc(n ? n : 1);
	if (!p) throw std::bad_alloc();
	return p;
}
void operator delete(void* p) noexcept { free(p); }
void* operator new[](size_t n) { return operator new(n); }
void operator delete[](void* p) noexcept { free(p); }

static int g_checks = 0, g_failed = 0;
static bool g_verbose = false;
static void Check(const char* name, bool ok, const char* detail = "")
{
	++g_checks;
	if (!ok) ++g_failed;
	if (!ok || g_verbose) printf("%s %s%s%s\n", ok ? "ok  " : "FAIL", name, *detail ? "  -- " : "", detail);
}

// ---- stand-ins of the DLL's three function shapes (srv_remote_lua.cpp PushFunc, CvLuaSupport.cpp at the pin) ----
static int PlainSum(lua_State* L)  // a plain C function: the sum of its number arguments, or an error on a string
{
	const int n = lua_gettop(L);
	double s = 0;
	for (int i = 1; i <= n; ++i)
	{
		if (lua_type(L, i) == LUA_TSTRING) return luaL_error(L, "PlainSum: a string as argument %d", i);
		s += lua_tonumber(L, i);
	}
	lua_pushnumber(L, s);
	lua_pushinteger(L, n);
	return 2;
}
static int Wrapper(lua_State* L)  // protectedWrapperAux's behaviour: call upvalue 1 with the arguments, re-raise
{
	const int args = lua_gettop(L);
	lua_pushvalue(L, lua_upvalueindex(1));
	for (int i = 1; i <= args; ++i) lua_pushvalue(L, i);
	if (lua_pcall(L, args, LUA_MULTRET, 0) == 0) return lua_gettop(L) - args;
	return lua_error(L);
}
static int AuxFn(lua_State* L)  // the aux of an iterator method: returns 42
{
	lua_pushinteger(L, 42);
	return 1;
}
static int Method(lua_State* L)  // an aux method: calls its upvalue (W{aux}) and adds its argument count
{
	const int n = lua_gettop(L);
	lua_pushvalue(L, lua_upvalueindex(1));
	lua_call(L, 0, 1);
	lua_pushinteger(L, lua_tointeger(L, -1) + n);
	return 1;
}
enum Shape { kPlain, kWrapped, kAux };
static void PushFunc(lua_State* L, Shape s)  // as srv_remote_lua.cpp PushFunc builds each shape
{
	if (s == kAux)
	{
		lua_pushcfunction(L, AuxFn);
		lua_pushcclosure(L, Wrapper, 1);
		lua_pushcclosure(L, Method, 1);
		lua_pushcclosure(L, Wrapper, 1);
		return;
	}
	lua_pushcfunction(L, PlainSum);
	if (s == kWrapped) lua_pushcclosure(L, Wrapper, 1);
}

// DecodeCallee's use of the header (srv_remote_lua.cpp): the kept closure, else a new one that is then kept.
static void PushCallee(lua_State* L, SrvLuaCallee::Cache& c, uint32_t id, Shape s)
{
	if (SrvLuaCallee::Push(L, c, id)) return;
	PushFunc(L, s);
	SrvLuaCallee::Keep(L, c, id);
}

// Calls the function on the top with (1, 2, 3) in protected mode; the results as text.
static std::string CallText(lua_State* L)
{
	const int base = lua_gettop(L) - 1;
	lua_pushinteger(L, 1);
	lua_pushinteger(L, 2);
	lua_pushinteger(L, 3);
	const int rc = lua_pcall(L, 3, LUA_MULTRET, 0);
	std::string s = rc ? "error:" : "";
	for (int i = base + 1; i <= lua_gettop(L); ++i)
	{
		s += lua_isnumber(L, i) ? lua_tostring(L, i) : (lua_tostring(L, i) ? lua_tostring(L, i) : "?");
		s += ";";
	}
	lua_settop(L, base);
	return s;
}

static size_t GcBytes(lua_State* L) { return (size_t)lua_gc(L, LUA_GCCOUNT, 0) * 1024u + (size_t)lua_gc(L, LUA_GCCOUNTB, 0); }

static void TestCallee()
{
	lua_State* L = luaL_newstate();
	luaL_openlibs(L);
	lua_gc(L, LUA_GCSTOP, 0);
	SrvLuaCallee::Cache c;
	const Shape shapes[] = {kPlain, kWrapped, kAux};
	const char* names[] = {"plain", "wrapped", "aux"};
	for (int k = 0; k < 3; ++k)
	{
		const uint32_t id = 100u + (uint32_t)k;
		const int top = lua_gettop(L);
		PushCallee(L, c, id, shapes[k]);
		const void* p1 = lua_topointer(L, -1);
		const std::string r1 = CallText(L);
		const size_t g0 = GcBytes(L);
		PushCallee(L, c, id, shapes[k]);
		const size_t g1 = GcBytes(L);
		const void* p2 = lua_topointer(L, -1);
		const std::string r2 = CallText(L);
		PushFunc(L, shapes[k]);
		const std::string fresh = CallText(L);
		char name[160], detail[200];
		sprintf(detail, "%s / %s / fresh %s; %u bytes on the second push", r1.c_str(), r2.c_str(), fresh.c_str(),
		        (unsigned)(g1 - g0));
		sprintf(name, "[5491] callee (%s): the second call of an id pushes the same closure", names[k]);
		Check(name, p1 == p2, detail);
		sprintf(name, "[5491] callee (%s): the second call of an id allocates nothing in the Lua heap", names[k]);
		Check(name, g1 == g0, detail);
		sprintf(name, "callee (%s): the kept closure's results equal a new closure's", names[k]);
		Check(name, r1 == fresh && r2 == fresh && !fresh.empty() && fresh.compare(0, 6, "error:") != 0, detail);
		sprintf(name, "callee (%s): the stack is as before", names[k]);
		Check(name, lua_gettop(L) == top);
	}
	// a Lua error inside the DLL function: the same message through the kept wrapper as through a new one
	{
		PushCallee(L, c, 101, kWrapped);
		lua_pushstring(L, "x");
		const int rc1 = lua_pcall(L, 1, 0, 0);
		const std::string m1 = lua_tostring(L, -1) ? lua_tostring(L, -1) : "";
		lua_pop(L, 1);
		PushFunc(L, kWrapped);
		lua_pushstring(L, "x");
		const int rc2 = lua_pcall(L, 1, 0, 0);
		const std::string m2 = lua_tostring(L, -1) ? lua_tostring(L, -1) : "";
		lua_pop(L, 1);
		Check("callee: a Lua error of the function has the same message through the kept closure", rc1 != 0 &&
		      rc1 == rc2 && m1 == m2 && m1.find("a string as argument 1") != std::string::npos, m1.c_str());
	}
	// 100,000 calls of 3 ids: one ref per id, the stack unchanged
	{
		const int top = lua_gettop(L);
		bool same = true;
		const void* first = NULL;
		for (int i = 0; i < 100000; ++i)
		{
			PushCallee(L, c, 100u + (uint32_t)(i % 3), shapes[i % 3]);
			if (i == 0) first = lua_topointer(L, -1);
			if (i % 3 == 0 && lua_topointer(L, -1) != first) same = false;
			lua_pop(L, 1);
		}
		char detail[96];
		sprintf(detail, "keeps %ld, hits %ld", c.keeps, c.hits);
		Check("[5491] callee: 100,000 calls of 3 ids keep 3 closures and hit the rest", c.keeps == 3 && same, detail);
		Check("callee: 100,000 calls leave the stack as it was", lua_gettop(L) == top);
	}
	// negative: id 0, an id past kMaxIds, a non-function, another state
	{
		PushFunc(L, kPlain);
		SrvLuaCallee::Keep(L, c, 0);
		SrvLuaCallee::Keep(L, c, SrvLuaCallee::kMaxIds);
		lua_pop(L, 1);
		lua_pushinteger(L, 5);
		SrvLuaCallee::Keep(L, c, 200);
		lua_pop(L, 1);
		const int top = lua_gettop(L);
		const bool none = !SrvLuaCallee::Push(L, c, 0) && !SrvLuaCallee::Push(L, c, SrvLuaCallee::kMaxIds) &&
		                  !SrvLuaCallee::Push(L, c, 200) && !SrvLuaCallee::Push(L, c, 999);
		Check("callee (negative): id 0, an id past kMaxIds, a non-function and an unknown id are never pushed", none &&
		      lua_gettop(L) == top);
		lua_State* L2 = luaL_newstate();
		const bool other = !SrvLuaCallee::Push(L2, c, 100);
		PushFunc(L2, kPlain);
		SrvLuaCallee::Keep(L2, c, 300);
		const bool notKept = !SrvLuaCallee::Push(L2, c, 300) && !SrvLuaCallee::Push(L, c, 300);
		Check("callee (negative): another state never gets this state's closures nor keeps its own in this cache",
		      other && notKept && lua_gettop(L2) == 1);
		lua_close(L2);
	}
	lua_close(L);
}

// ---- LuaPCall's handler (srv_lua.cpp LuaTraceback: the message and the stack) ----
static int Traceback(lua_State* L)
{
	std::string s = lua_tostring(L, 1) ? lua_tostring(L, 1) : "(non-string error)";
	lua_Debug ar;
	for (int level = 1; level < 24 && lua_getstack(L, level, &ar); ++level)
	{
		lua_getinfo(L, "Sln", &ar);
		char sz[512];
		sprintf(sz, "\n    %s:%d %s", ar.short_src, ar.currentline, ar.name ? ar.name : "?");
		s += sz;
	}
	lua_pushstring(L, s.c_str());
	return 1;
}
static char s_key;
static int PCall(lua_State* L, int nArgs, int nRet)  // srv_lua.cpp LuaPCall with the header's handler
{
	const int base = lua_gettop(L) - nArgs;
	SrvLuaCallee::PushKeptCFunction(L, &s_key, Traceback);
	lua_insert(L, base);
	const int rc = lua_pcall(L, nArgs, nRet, base);
	lua_remove(L, base);
	return rc;
}
static int PCallFresh(lua_State* L, int nArgs, int nRet)  // LuaPCall before 5491
{
	const int base = lua_gettop(L) - nArgs;
	lua_pushcfunction(L, Traceback);
	lua_insert(L, base);
	const int rc = lua_pcall(L, nArgs, nRet, base);
	lua_remove(L, base);
	return rc;
}

static void TestHandler()
{
	lua_State* L = luaL_newstate();
	luaL_openlibs(L);
	luaL_dostring(L, "function inner(x) error('bad ' .. tostring(x)) end function outer(x) inner(x) end");
	lua_gc(L, LUA_GCSTOP, 0);
	lua_getglobal(L, "outer");
	lua_pushinteger(L, 7);
	const int rc1 = PCall(L, 1, 0);
	const std::string m1 = lua_tostring(L, -1);
	lua_pop(L, 1);
	lua_getglobal(L, "outer");
	lua_pushinteger(L, 7);
	const int rc2 = PCallFresh(L, 1, 0);
	const std::string m2 = lua_tostring(L, -1);
	lua_pop(L, 1);
	Check("handler: the error text (message and stack) is the same as with a new handler per call", rc1 == LUA_ERRRUN &&
	      rc1 == rc2 && m1 == m2 && m1.find("bad 7") != std::string::npos && m1.find("inner") != std::string::npos,
	      m1.c_str());
	// a call without an error: the results and the stack as before
	lua_pushcfunction(L, PlainSum);
	lua_pushinteger(L, 4);
	lua_pushinteger(L, 5);
	const int top0 = lua_gettop(L) - 3;
	const int rc3 = PCall(L, 2, LUA_MULTRET);
	Check("handler: a call without an error returns its results, the handler removed", rc3 == 0 &&
	      lua_gettop(L) == top0 + 2 && lua_tonumber(L, -2) == 9 && lua_tointeger(L, -1) == 2);
	lua_settop(L, top0);
	// [5491] the handler is made once: the second protected call allocates no closure
	lua_getglobal(L, "outer");
	lua_pushinteger(L, 1);
	PCall(L, 1, 0);
	lua_pop(L, 1);
	lua_pushcfunction(L, PlainSum);
	const size_t g0 = GcBytes(L);
	PCall(L, 0, 0);
	const size_t g1 = GcBytes(L);
	char detail[64];
	sprintf(detail, "%u bytes", (unsigned)(g1 - g0));
	Check("[5491] handler: a protected call allocates no handler closure once one is kept", g1 == g0, detail);
	// the kept value is the handler itself; another universe has its own
	lua_pushlightuserdata(L, &s_key);
	lua_rawget(L, LUA_REGISTRYINDEX);
	const bool kept = lua_tocfunction(L, -1) == Traceback;
	lua_pop(L, 1);
	Check("[5491] handler: the registry keeps the handler under its key", kept);
	lua_State* L2 = luaL_newstate();
	luaL_openlibs(L2);
	luaL_dostring(L2, "function f() error('two') end");
	lua_getglobal(L2, "f");
	const int rc4 = PCall(L2, 0, 0);
	Check("handler: a second Lua universe gets its own handler and the same behaviour", rc4 == LUA_ERRRUN &&
	      std::string(lua_tostring(L2, -1)).find("two") != std::string::npos);
	lua_close(L2);
	// a value of another kind under the key (never written by anyone else; checked anyway) is replaced
	lua_pushlightuserdata(L, &s_key);
	lua_pushinteger(L, 5);
	lua_rawset(L, LUA_REGISTRYINDEX);
	lua_getglobal(L, "outer");
	lua_pushinteger(L, 3);
	const int rc5 = PCall(L, 1, 0);
	Check("handler (negative): a foreign value under the key is replaced by the handler", rc5 == LUA_ERRRUN &&
	      std::string(lua_tostring(L, -1)).find("bad 3") != std::string::npos);
	lua_pop(L, 1);
	lua_close(L);
}

// ---- srv_rt.cpp OnCall's copy of a served call's arguments ----
static void TestArgsCopy()
{
	const uint32_t sizes[] = {0, 4, 24, 60, 255, 256, 257, 4096, 1000000};
	bool exact = true;
	char detail[160] = "";
	for (size_t k = 0; k < sizeof(sizes) / sizeof(sizes[0]); ++k)
	{
		std::vector<uint8_t> src(sizes[k] + 1u);
		for (size_t i = 0; i < src.size(); ++i) src[i] = (uint8_t)(i * 13u + k);
		const SrvLuaCallee::ArgsCopy c(&src[0], sizes[k]);
		src[0] ^= 0xFF;  // the channel's data area overwritten by a nested call: the copy must not change
		const bool ok = c.size() == sizes[k] && (sizes[k] == 0 ? c.data() == NULL :
		                (c.data() != &src[0] && c.data()[0] == (uint8_t)(0 * 13u + k) &&
		                 memcmp(c.data() + 1, &src[1], sizes[k] - 1) == 0));
		if (!ok && exact) sprintf(detail, "size %u", (unsigned)sizes[k]);
		exact = exact && ok;
	}
	Check("args copy: a private copy of exactly the arguments, 0 to 1,000,000 bytes (NULL when empty)", exact, detail);
	uint8_t kRtLuaCall[60] = {};
	long before = g_news;
	for (int i = 0; i < 1000; ++i)
	{
		const SrvLuaCallee::ArgsCopy c(kRtLuaCall, sizeof(kRtLuaCall));
		if (!c.data()) break;
	}
	const long small = g_news - before;
	std::vector<uint8_t> big(4096, 1);
	before = g_news;
	{
		const SrvLuaCallee::ArgsCopy c(&big[0], 4096);
	}
	const long large = g_news - before;
	sprintf(detail, "allocations: 1,000 copies of 60 B %ld, one of 4096 B %ld", small, large);
	Check("[5491] args copy: 1,000 copies of a 60-byte kRt_LuaCall allocate nothing", small == 0, detail);
	Check("args copy: arguments over 256 bytes take the heap (as before)", large >= 1, detail);
}

// =====================================================================================================================
// Ticket 5501: srv_remote_lua.cpp's kRt_LuaCall table compiled from the product's own text (test_luacrossing_server.py
// copies it under --scratch as luastat_unit.inl: LuaStatAdd, LuaStatRead), with the 64-bit interlocked adds counted.
// (5501's flat call of DLL functions, without the wrapper's nested pcall, and its tests were dropped: no gain in the
// crossing profile; branch commit 79cb102a0 has them.)
#define NOMINMAX
#include <windows.h>

#include <map>

static volatile long g_locked = 0;  // interlocked 64-bit adds made by LuaStatAdd
static LONG64 CountedInc64(volatile LONG64* p)
{
	InterlockedIncrement(&g_locked);
	return _InterlockedIncrement64(p);
}
static LONG64 CountedAdd64(volatile LONG64* p, LONG64 v)
{
	InterlockedIncrement(&g_locked);
	return _InterlockedExchangeAdd64(p, v);
}
#undef InterlockedIncrement64
#undef InterlockedExchangeAdd64
#define InterlockedIncrement64 CountedInc64
#define InterlockedExchangeAdd64 CountedAdd64
namespace StatTest
{
#include "luastat_unit.inl"
}
#undef InterlockedIncrement64
#undef InterlockedExchangeAdd64

struct StatJob
{
	uint32_t chan;
	int n;
};
static DWORD WINAPI StatWorker(LPVOID p)
{
	const StatJob* j = static_cast<const StatJob*>(p);
	for (int i = 0; i < j->n; ++i) StatTest::LuaStatAdd(20, j->chan, 2, 3, 5, 7, i % 3 == 0);
	return 0;
}

static void TestLuaStat()
{
	char detail[200];
	long before = g_locked;
	for (uint32_t c = 0; c < 3; ++c)
		for (int i = 0; i < 1000; ++i) StatTest::LuaStatAdd(10, c, 1, 100, 24, 20, (i & 1) != 0);
	const long onChan = g_locked - before;
	before = g_locked;
	StatTest::LuaStatAdd(10, 15, 1, 100, 24, 20, true);
	const long noChan = g_locked - before;
	sprintf(detail, "interlocked adds: 3,000 calls on channels 0-2 %ld, one call without a channel %ld", onChan, noChan);
	Check("[5501] luastat: 3,000 calls on the three channels make no interlocked add", onChan == 0, detail);
	Check("luastat: a call from a thread without a channel adds interlocked (5 adds with would)", noChan == 5, detail);
	const StatTest::LuaStat u = StatTest::LuaStatRead(10, 0, 1), a = StatTest::LuaStatRead(10, 2, 1);
	sprintf(detail, "ui %lld %lld %lld %lld %lld; aux %lld %lld %lld %lld %lld", u.calls, u.ticks, u.bytesIn, u.bytesOut,
	        u.would, a.calls, a.ticks, a.bytesIn, a.bytesOut, a.would);
	Check("luastat: the totals of a channel are exact, and aux includes the call without a channel",
	      u.calls == 1000 && u.ticks == 100000 && u.bytesIn == 24000 && u.bytesOut == 20000 && u.would == 500 &&
	      a.calls == 1001 && a.ticks == 100100 && a.bytesIn == 24024 && a.bytesOut == 20020 && a.would == 501, detail);
	// five threads at once: one per channel, two without a channel (all on one id and phase)
	StatJob jobs[5] = {{0, 300000}, {1, 300000}, {2, 300000}, {15, 300000}, {15, 300000}};
	HANDLE h[5];
	for (int i = 0; i < 5; ++i) h[i] = CreateThread(NULL, 0, StatWorker, &jobs[i], 0, NULL);
	WaitForMultipleObjects(5, h, TRUE, INFINITE);
	for (int i = 0; i < 5; ++i) CloseHandle(h[i]);
	const StatTest::LuaStat t0 = StatTest::LuaStatRead(20, 0, 2), t1 = StatTest::LuaStatRead(20, 1, 2),
	                        t2 = StatTest::LuaStatRead(20, 2, 2);
	sprintf(detail, "ui %lld, core %lld, aux %lld calls; aux ticks %lld, in %lld, out %lld, would %lld", t0.calls, t1.calls,
	        t2.calls, t2.ticks, t2.bytesIn, t2.bytesOut, t2.would);
	Check("luastat: five threads (one per channel, two without one), 300,000 calls each: every total exact",
	      t0.calls == 300000 && t1.calls == 300000 && t0.would == 100000 && t1.ticks == 900000 && t2.calls == 900000 &&
	      t2.ticks == 2700000 && t2.bytesIn == 4500000 && t2.bytesOut == 6300000 && t2.would == 300000, detail);
	StatTest::LuaStatAdd(StatTest::kLuaStatIds + 5, 1, 7, 1, 1, 1);
	const StatTest::LuaStat over = StatTest::LuaStatRead(StatTest::kLuaStatOver, 1, 0);
	Check("luastat (negative): an id past the table counts under the overflow row, a phase past 2 as unknown",
	      over.calls == 1 && over.ticks == 1);
	// Ticket 5605: the lean column (proxy-lua-calls.tsv lean_calls): a kRt_LuaCallLean counts in its function's row as a
	// kRt_LuaCall would, and in lean besides; never in would.
	for (int i = 0; i < 100; ++i) StatTest::LuaStatAdd(30, 1, 2, 10, 24, 4, false, i % 4 == 0);
	before = g_locked;
	StatTest::LuaStatAdd(30, 15, 2, 10, 24, 4, false, true);
	const long leanNoChan = g_locked - before;
	const StatTest::LuaStat lc = StatTest::LuaStatRead(30, 1, 2), la = StatTest::LuaStatRead(30, 2, 2);
	sprintf(detail, "core %lld calls, %lld lean, %lld would; aux %lld calls, %lld lean; interlocked adds without a channel %ld",
	        lc.calls, lc.lean, lc.would, la.calls, la.lean, leanNoChan);
	Check("luastat (5605): lean calls count in their row and in the lean column (25 of 100), never as would",
	      lc.calls == 100 && lc.lean == 25 && lc.would == 0 && lc.ticks == 1000 && la.calls == 1 && la.lean == 1, detail);
	Check("luastat (5605): a lean call from a thread without a channel adds interlocked (5 adds: calls, ticks, in, out, lean)",
	      leanNoChan == 5, detail);
	Check("luastat (5605): calls without the lean flag leave the lean column at 0",
	      StatTest::LuaStatRead(10, 0, 1).lean == 0 && StatTest::LuaStatRead(20, 2, 2).lean == 0);
}

// A real Lua VM and a second native caller, without a running game.
namespace OwnerTest
{
struct ScratchThread { uint32_t engineId; };
struct LuaCtx { lua_State* L; uint32_t chan; std::map<lua_State*, ScratchThread> threads; };
uint32_t s_registerFid = 1, s_unregisterFid = 2, s_externalFid = 3;
CRITICAL_SECTION drain;
lua_State* service;
struct ERef { uint32_t id, type, thread; };
const char* kERefMeta = "engine ref";

// Supply a proxy function id followed by its Lua type.
namespace vpipc {
struct Reader
{
	uint32_t n = 0;
	bool ok() const { return n <= 2; }
	uint32_t u32() { return n++ ? LUA_TFUNCTION : 42; }
};
}

// A function argument must decode without the unsupported-value path.
void CountUnsupported(const char*) { abort(); }

// Report the actual destination the decoded closure would send to the proxy.
int EStub(lua_State* L)
{
	ERef* e = static_cast<ERef*>(lua_touserdata(L, lua_upvalueindex(1)));
	lua_pushinteger(L, e->thread);
	lua_pushinteger(L, e->id);
	return 2;
}

// Stand in for the optional DLL export and its recursive, nonblocking drain fence.
lua_State* TryConnection(CRITICAL_SECTION** lock)
{
	if(!TryEnterCriticalSection(&drain)) return NULL;
	*lock = &drain;
	return service;
}

// Model the normal per-channel context independently of the portable VM.
LuaCtx* Ctx()
{
	static thread_local LuaCtx channel = {};
	return &channel;
}

// Return the engine destination instead of issuing a real RPC.
int ChunkStub(lua_State* L);
auto o_loadstring = luaL_loadstring;
#include "owner_unit.inl"

// A script should reach its original engine, even after a channel change.
int ChunkStub(lua_State* L)
{
	lua_pushinteger(L, FindThread(L)->engineId);
	return 1;
}

// A concurrent UI update must not touch the registry during an active drain.
DWORD WINAPI Contend(void*)
{
	CallbackScope scope;
	return scope.Enter(s_unregisterFid) ? 1 : 0;
}

// Exercise the actual engine-table chunk with a one-row database and no game process.
void TestGameplayTables(lua_State* L)
{
	luaL_openlibs(L);
	const char* fixture =
		"function __SrvQuery(sql) "
		"if sql:find('Defines') then return {{Name='LIMIT',Value=7}} end "
		"return {{ID=0,Type='UNIT_TEST'}} end";
	Check("gameplay bindings load locally", !HookLoadString(L, fixture) && !lua_pcall(L, 0, 0, 0)
	      && !HookLoadString(L, kEngineTablesLua) && !lua_pcall(L, 0, 0, 0));
	Check("local GameInfo retains iteration and lookup without desktop saves or listeners",
	      !luaL_dostring(L, "assert(GameDefines.LIMIT==7 and not Modding and not GameEvents and not LuaEvents); "
	                       "local row=GameInfo.Units()(); assert(row==GameInfo.Units[0] and row==GameInfo.Units.UNIT_TEST); "
	                       "assert(DB.Query('SELECT ID FROM Units')().ID==0)"));
	Check("standalone retains save and event bindings", !luaL_dostring(L, fixture)
	      && !luaL_dostring(L, "__SrvSaveQuery=__SrvQuery") && !luaL_dostring(L, kEngineTablesLua)
	      && !luaL_dostring(L, "assert(Modding.OpenSaveData().Query('SELECT ID')().ID==0 and GameEvents and LuaEvents)"));
}

// Load a script from the core channel after setup on the UI channel.
DWORD WINAPI Drain(void* ptr)
{
	LuaCtx* ctx = static_cast<LuaCtx*>(ptr);
	lua_State* S = ctx->threads.begin()->first;
	lua_State* gameplay = luaL_newstate();
	TestGameplayTables(gameplay);
	lua_close(gameplay);
	Check("both stacks follow the owner", Owner(S) == ctx && Owner(ctx->L) == ctx && ctx != Ctx());
	Check("hook forwards after handoff",
	      !HookLoadString(S, "return 0") && !lua_pcall(S, 0, 1, 0) && lua_tointeger(S, -1) == 18);
	lua_settop(S, 0);
	lua_State* L = ctx->L;
	lua_getfield(L, LUA_REGISTRYINDEX, "stored");
	Check("registered UI closure preserves both engine destination and function id",
	      !lua_pcall(L, 0, 2, 0) && lua_tointeger(L, -2) == 18 && lua_tointeger(L, -1) == 42);
	lua_settop(L, 0);
	return 0;
}

// The channel registry remains separate; teardown must remove both published pointers.
void TestOwner()
{
	LuaCtx& ctx = *new LuaCtx();
	InitializeCriticalSection(&drain);
	ctx.chan = kConnectionOwner;
	ctx.L = luaL_newstate();
	lua_State* S = lua_newthread(ctx.L);
	ctx.threads[S].engineId = 18;
	SetConnectionOwner(S, &ctx, true);
	s_tryConnection = TryConnection;
	service = S;
	{
		CallbackScope direct, nested, normal;
		Check("top-level UI registration uses private VM", direct.Enter(s_registerFid) && direct.ctx == &ctx && direct.thread == 18);
		Check("nested external callback", nested.Enter(s_externalFid) && nested.ctx == &ctx && nested.thread == 18);
		Check("ordinary call stays on channel", normal.Enter(4) && !normal.ctx && !normal.thread);
		vpipc::Reader r;
		DecodeCallArgs(ctx.L, r, direct.ctx, direct, 1);
		lua_setfield(ctx.L, LUA_REGISTRYINDEX, "stored");
		HANDLE contending = CreateThread(NULL, 0, Contend, NULL, 0, NULL);
		DWORD rc = 1;
		if(!contending || WaitForSingleObject(contending, 5000) != WAIT_OBJECT_0) abort();
		Check("concurrent unregister refuses without waiting", GetExitCodeThread(contending, &rc) && !rc);
		CloseHandle(contending);
	}
	HANDLE h = CreateThread(NULL, 0, Drain, &ctx, 0, NULL);
	if(!h || WaitForSingleObject(h, INFINITE) != WAIT_OBJECT_0) abort();
	CloseHandle(h);
	service = NULL;
	{
		CallbackScope closed;
		Check("closed service refuses registration", !closed.Enter(s_registerFid) && closed.lock);
	}
	CloseConnection(S, &ctx);
	Check("detach both stacks", s_owners.empty());
	lua_State* local = luaL_newstate();
	Check("unpaired loads stay local", !HookLoadString(local, "return 42") && !lua_pcall(local, 0, 1, 0) && lua_tointeger(local, -1) == 42);
	lua_close(local);
	DeleteCriticalSection(&drain);
}
}

int main(int argc, char** argv)
{
	g_verbose = argc > 1 && !strcmp(argv[1], "-v");
	TestArgsCopy();
#ifdef LUACALLEE_TODAY
	printf("info built with LUACALLEE_TODAY (the behaviour before 5491 and 5501)\n");
#endif
	TestCallee();
	TestHandler();
	TestLuaStat();
	OwnerTest::TestOwner();
	printf("callee_unit: %d/%d checks passed\n", g_checks - g_failed, g_checks);
	return g_failed ? 1 : 0;
}
