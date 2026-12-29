// lualean_test.cpp - unit test of the lean crossing's record (proxy/include/vp_lualean.h) and of the proxy's encoder
// (proxy/src/proxy_lualean.h, the token store's lean type in proxy_luacrossing.h), ticket 5605. Against stock Lua 5.1.4
// built from source; no game, nothing of the game. Built and run by test_lualean.py (clang-cl -m32 with the VC9
// headers, the proxy's toolchain, and MSVC x86 /fsanitize=address). Prints "lualean_test: N/M checks passed"; exit 0
// only when all pass. "-v" prints every check; "-t" adds the offline timing (indicative only).
//
// What is a stand-in here: MasterInstanceAt (proxy_lua.cpp, anonymous namespace) is copied below with its InstUd form
// (size 8, magic 'VMIN', the marker key in the metatable): the encoder takes it as a function pointer, and this copy has
// the product's logic line for line. The general codec's encoding of the same values (proxy_lua.cpp Enc / EncTable) is
// modelled by GeneralEncode below from that code (tag + f64; the instance's name and pointer from TokenStore::Lookup
// after a pushed "__instance" key), for the timing comparison and the byte checks only.
// Written 2026-12-15 for this repository (GPL-3.0-or-later).
#include <windows.h>

#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <new>
#include <string>
#include <vector>

#include "vp_lualean.h"
#include "proxy_lualean.h"
#include "proxy_luacrossing.h"
#include "vp_wire.h"
#include "vpipc/marshal.h"

extern "C" {
#include "lualib.h"
#include "lauxlib.h"
}

// ---- every C++ heap allocation of the program counted ----
static volatile long g_news = 0;
void* operator new(size_t n)
{
	InterlockedIncrement(&g_news);
	void* p = malloc(n ? n : 1);
	if (!p) throw std::bad_alloc();
	return p;
}
void operator delete(void* p) { free(p); }
void* operator new[](size_t n) { return operator new(n); }
void operator delete[](void* p) { free(p); }

namespace
{
int g_checks = 0, g_failed = 0;
bool g_verbose = false;

void Check(const char* name, bool ok, const std::string& detail = std::string())
{
	++g_checks;
	if (!ok) ++g_failed;
	if (!ok || g_verbose) printf("%s %s%s%s\n", ok ? "ok  " : "FAIL", name, detail.empty() ? "" : "  -- ", detail.c_str());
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
uint64_t Bits(double d)
{
	uint64_t u;
	memcpy(&u, &d, 8);
	return u;
}
double FromBits(uint64_t u)
{
	double d;
	memcpy(&d, &u, 8);
	return d;
}
bool SameSlot(const vpll::Slot& a, const vpll::Slot& b) { return memcmp(&a, &b, sizeof(a)) == 0; }

// ------------------------------------------------------------------ Lua: a counting allocator
volatile long g_luaAllocs = 0;  // allocations and growths (nsize > osize); frees are not counted
void* CountingAlloc(void*, void* ptr, size_t osize, size_t nsize)
{
	if (nsize == 0)
	{
		free(ptr);
		return NULL;
	}
	if (nsize > osize || !ptr) InterlockedIncrement(&g_luaAllocs);
	return realloc(ptr, nsize);
}

// ------------------------------------------------------------------ the proxy's pieces, stood up offline
struct NoLock
{
};
ProxyLuaCrossing::TokenStore<NoLock> g_store;
char kKeyInst;          // the registry key of the anchored "__instance" (proxy_lua.cpp kKeyInstName)
char kKeyInstMarker;    // proxy_lua.cpp's marker key of a master-form metatable
const uint32_t kInstMagic = 0x4E494D56u;  // 'VMIN', as proxy_lua.cpp
struct InstUd
{
	uint32_t magic;
	uint32_t token;
};

// A copy of proxy_lua.cpp MasterInstanceAt (issue 0314), line for line.
bool MasterInstanceAt(lua_State* L, int idx, uint32_t* tok)
{
	if (lua_type(L, idx) != LUA_TUSERDATA || lua_objlen(L, idx) != sizeof(InstUd)) return false;
	const InstUd* u = static_cast<const InstUd*>(lua_touserdata(L, idx));
	if (!u || u->magic != kInstMagic || !lua_getmetatable(L, idx)) return false;
	lua_pushlightuserdata(L, &kKeyInstMarker);
	lua_rawget(L, -2);
	const bool marked = lua_type(L, -1) == LUA_TSTRING;
	lua_pop(L, 2);
	if (marked && tok) *tok = u->token;
	return marked;
}
bool LeanToken(uint32_t tok, uint32_t* t, uint64_t* p) { return g_store.LookupLean(tok, *t, *p); }
const ProxyLuaLean::Env kEnv = {&kKeyInst, MasterInstanceAt, LeanToken};

// Pushes an instance table {__instance = token} (the pin's form) with a metatable, as the proxy's PushInstance does.
void PushInstTable(lua_State* L, uint32_t tok)
{
	lua_createtable(L, 0, 1);
	lua_pushstring(L, "__instance");
	lua_pushlightuserdata(L, (void*)(uintptr_t)tok);
	lua_rawset(L, -3);
	lua_createtable(L, 0, 1);
	lua_setmetatable(L, -2);
}
// Pushes a master-form instance (an InstUd with the marker metatable), as PushMasterInstance does.
void PushMasterInst(lua_State* L, uint32_t tok, const char* typeName, uint32_t magic = kInstMagic)
{
	InstUd* u = static_cast<InstUd*>(lua_newuserdata(L, sizeof(InstUd)));
	u->magic = magic;
	u->token = tok;
	lua_createtable(L, 0, 2);
	lua_pushlightuserdata(L, &kKeyInstMarker);
	lua_pushstring(L, typeName);
	lua_rawset(L, -3);
	lua_setmetatable(L, -2);
}

// The general codec's encoding of one argument (proxy_lua.cpp Enc for nil/boolean/number, EncTable's instance branch,
// the master-form userdata branch): what kRt_LuaCall would carry for it.
bool GeneralEncode(lua_State* L, int idx, vpipc::Writer& w)
{
	switch (lua_type(L, idx))
	{
	case LUA_TNIL: w.u32(vpw::kLNil); return true;
	case LUA_TBOOLEAN: w.u32(lua_toboolean(L, idx) ? vpw::kLTrue : vpw::kLFalse); return true;
	case LUA_TNUMBER:
		w.u32(vpw::kLNumber);
		w.f64((double)lua_tonumber(L, idx));
		return true;
	case LUA_TTABLE:
	case LUA_TUSERDATA:
	{
		uint32_t tok = 0;
		if (lua_type(L, idx) == LUA_TTABLE)
		{
			lua_pushstring(L, "__instance");
			lua_rawget(L, idx);
			if (!lua_islightuserdata(L, -1))
			{
				lua_pop(L, 1);
				return false;
			}
			tok = (uint32_t)(uintptr_t)lua_touserdata(L, -1);
			lua_pop(L, 1);
		}
		else if (!MasterInstanceAt(L, idx, &tok))
			return false;
		std::string name;
		uint64_t ptr = 0;
		if (!g_store.Lookup(tok, name, ptr)) return false;
		w.u32(vpw::kLInstance);
		w.str(name.c_str(), (uint32_t)name.size());
		w.u64(ptr);
		return true;
	}
	default: return false;
	}
}

// The value a slot stands for, decoded from the general bytes of the same argument (the server's DecodeValue reads
// these): checks that a slot carries exactly what the general codec carried.
bool SlotMatchesGeneral(const vpll::Slot& s, const uint8_t* p, uint32_t n)
{
	vpipc::Reader r(p, n);
	const uint32_t tag = r.u32();
	switch (s.tag)
	{
	case vpll::kSlNil: return tag == vpw::kLNil && r.ok() && r.remaining() == 0;
	case vpll::kSlFalse: return tag == vpw::kLFalse && r.ok() && r.remaining() == 0;
	case vpll::kSlTrue: return tag == vpw::kLTrue && r.ok() && r.remaining() == 0;
	case vpll::kSlNumber:
	{
		const double d = r.f64();
		return tag == vpw::kLNumber && r.ok() && r.remaining() == 0 && Bits(d) == s.bits;
	}
	case vpll::kSlInstance:
	{
		uint32_t len = 0;
		const char* name = r.cstr(&len);
		const uint64_t ptr = r.u64();
		const char* listed = vpll::TypeName(s.type);
		return tag == vpw::kLInstance && r.ok() && r.remaining() == 0 && name && listed && len == strlen(listed) &&
		       memcmp(name, listed, len) == 0 && ptr == s.bits;
	}
	default: return false;
	}
}

// ------------------------------------------------------------------ 1. the record (vp_lualean.h)
void TestTypes()
{
	bool all = true;
	for (uint32_t i = 1; i <= vpll::kTypeCount; ++i)
	{
		const char* t = vpll::TypeName(i);
		all = all && t && vpll::TypeIndex(t, (uint32_t)strlen(t)) == i;
	}
	Check("types: TypeIndex(TypeName(i)) == i for the 12 listed types", all && vpll::kTypeCount == 12);
	Check("types: Plot is 6, Unit 10, Map 12 (the list's order is the wire's)",
	      vpll::TypeIndex("Plot", 4) == 6 && vpll::TypeIndex("Unit", 4) == 10 && vpll::TypeIndex("Map", 3) == 12);
	Check("types (negative): TypeName(0) and TypeName(13) are NULL",
	      vpll::TypeName(0) == NULL && vpll::TypeName(13) == NULL);
	Check("types (negative): 'plot', 'Plots', 'Plo', '', NULL are not listed",
	      vpll::TypeIndex("plot", 4) == 0 && vpll::TypeIndex("Plots", 5) == 0 && vpll::TypeIndex("Plo", 3) == 0 &&
	          vpll::TypeIndex("", 0) == 0 && vpll::TypeIndex(NULL, 4) == 0);
	Check("types: a name is matched with its length (TeamTech 8 bytes is TeamTech 8, its first 4 bytes are Team 7)",
	      vpll::TypeIndex("TeamTech", 8) == 8 && vpll::TypeIndex("TeamTech", 4) == 7 && vpll::TypeIndex("TeamTechs", 9) == 9);
}

bool RoundTrip(uint32_t fid, uint32_t word, const vpll::Slot* s, uint32_t argc, std::string* why)
{
	uint8_t buf[8 + 16 * 4];
	vpll::PutRequest(buf, fid, word, s, argc);
	uint32_t f2 = 0, w2 = 0, n2 = 99;
	vpll::Slot out[vpll::kMaxSlots];
	if (!vpll::GetRequest(buf, vpll::RequestBytes(argc), f2, w2, out, n2))
	{
		*why = "GetRequest refused";
		return false;
	}
	if (f2 != fid || w2 != word || n2 != argc)
	{
		*why = Fmt("fid %u/%u word %08x/%08x argc %u/%u", f2, fid, w2, word, n2, argc);
		return false;
	}
	for (uint32_t i = 0; i < argc; ++i)
		if (!SameSlot(out[i], s[i]))
		{
			*why = Fmt("slot %u differs", i);
			return false;
		}
	return true;
}

void TestRequest()
{
	const double nums[] = {0.0, -0.0, 1.0, -1.5, 9007199254740992.0, 1e308, -1e-308, HUGE_VAL};
	vpll::Slot kinds[] = {vpll::SlotNil(), vpll::SlotBool(false), vpll::SlotBool(true), vpll::SlotNumber(42.0),
	                      vpll::SlotInstance(6, 0x00007FF612345678ull), vpll::SlotInstance(12, 1)};
	const uint32_t nk = sizeof(kinds) / sizeof(kinds[0]);
	std::string why;
	bool all = true;
	// every tag in every position, every argc 0..4, every phase 0..2
	for (uint32_t argc = 0; argc <= vpll::kMaxSlots && all; ++argc)
		for (uint32_t k = 0; k < nk && all; ++k)
			for (uint32_t ph = 0; ph < 3 && all; ++ph)
			{
				vpll::Slot s[4];
				for (uint32_t i = 0; i < argc; ++i) s[i] = kinds[(k + i) % nk];
				all = RoundTrip(1000 + k, vpll::MakeWord(argc, ph << 30), s, argc, &why);
			}
	Check("request: every tag at every position, argc 0-4, phase 0-2 round-trips exactly", all, why);
	all = true;
	for (size_t i = 0; i < sizeof(nums) / sizeof(nums[0]) && all; ++i)
	{
		vpll::Slot s = vpll::SlotNumber(nums[i]);
		all = RoundTrip(7, vpll::MakeWord(1, 0), &s, 1, &why) && Bits(vpll::SlotDouble(s)) == Bits(nums[i]);
	}
	{
		vpll::Slot s = vpll::SlotNumber(FromBits(0x7FF8000000000001ull));  // a NaN with a payload
		all = all && RoundTrip(7, vpll::MakeWord(1, 0), &s, 1, &why) && s.bits == 0x7FF8000000000001ull;
	}
	Check("request: numbers keep their bits (0, -0.0, 2^53, 1e308, inf, a NaN with payload)", all, why);
	{
		vpll::Slot s[4] = {vpll::SlotInstance(6, 77), vpll::SlotNil(), vpll::SlotNil(), vpll::SlotNil()};
		Check("request: trailing nils are slots (an instance + 3 nils = 72 bytes, argc 4)",
		      vpll::RequestBytes(4) == 72 && RoundTrip(3, vpll::MakeWord(4, 1u << 30), s, 4, &why), why);
	}
	Check("request: MakeWord keeps argc in bits 0-2 and the phase in 30-31 only",
	      vpll::MakeWord(4, 2u << 30) == (4u | (2u << 30)) && vpll::MakeWord(4, 0xFFFFFFFFu) == (4u | (3u << 30)) &&
	          vpll::WordArgc(vpll::MakeWord(3, 1u << 30)) == 3 && vpll::WordPhase(vpll::MakeWord(3, 1u << 30)) == 1);

	// ---- refusals (negative): each must make GetRequest false
	uint8_t buf[8 + 16 * 4 + 16];
	vpll::Slot good[4] = {vpll::SlotInstance(6, 5), vpll::SlotNumber(1), vpll::SlotBool(true), vpll::SlotNil()};
	uint32_t f = 0, w = 0, n = 0;
	vpll::Slot out[4];
	vpll::PutRequest(buf, 9, vpll::MakeWord(4, 0), good, 4);
	Check("request (control): the good 4-slot request is accepted", vpll::GetRequest(buf, 72, f, w, out, n) && n == 4);
	bool reserved = true;
	for (uint32_t bit = 3; bit < 30; ++bit)
	{
		vpll::PutRequest(buf, 9, vpll::MakeWord(4, 0) | (1u << bit), good, 4);
		reserved = reserved && !vpll::GetRequest(buf, 72, f, w, out, n);
	}
	Check("request (negative): any reserved bit 3-29 of the word refuses", reserved);
	{
		vpll::PutRequest(buf, 9, 4u | (3u << 30), good, 4);
		Check("request (negative): phase 3 refuses", !vpll::GetRequest(buf, 72, f, w, out, n));
	}
	bool argcBad = true;
	for (uint32_t a = 5; a <= 7; ++a)
	{
		memset(buf, 0, sizeof(buf));
		vpll::PutRequest(buf, 9, vpll::MakeWord(4, 0), good, 4);
		memcpy(buf + 4, &a, 4);  // the word's argc 5, 6 or 7; buf holds 88 bytes = RequestBytes(5)
		argcBad = argcBad && !vpll::GetRequest(buf, 72, f, w, out, n) && !vpll::GetRequest(buf, 88, f, w, out, n);
	}
	Check("request (negative): argc 5, 6, 7 refuse (at 72 bytes and at 88, argc 5's size)", argcBad && sizeof(buf) == 88);
	vpll::PutRequest(buf, 9, vpll::MakeWord(4, 0), good, 4);
	Check("request (negative): wrong sizes refuse (71, 73, 88, 56, 7, 0, NULL)",
	      !vpll::GetRequest(buf, 71, f, w, out, n) && !vpll::GetRequest(buf, 73, f, w, out, n) &&
	          !vpll::GetRequest(buf, 88, f, w, out, n) && !vpll::GetRequest(buf, 56, f, w, out, n) &&
	          !vpll::GetRequest(buf, 7, f, w, out, n) && !vpll::GetRequest(buf, 0, f, w, out, n) &&
	          !vpll::GetRequest(NULL, 72, f, w, out, n));
	struct Bad
	{
		const char* what;
		vpll::Slot s;
	} bad[] = {{"tag 5", {5, 0, 0}},
	           {"tag 0xFFFFFFFF", {0xFFFFFFFFu, 0, 0}},
	           {"instance type 0", {vpll::kSlInstance, 0, 5}},
	           {"instance type 13", {vpll::kSlInstance, 13, 5}},
	           {"instance pointer 0", {vpll::kSlInstance, 6, 0}},
	           {"nil with a type", {vpll::kSlNil, 1, 0}},
	           {"nil with bits", {vpll::kSlNil, 0, 1}},
	           {"false with bits", {vpll::kSlFalse, 0, 1}},
	           {"true with a type", {vpll::kSlTrue, 6, 0}},
	           {"number with a type", {vpll::kSlNumber, 1, 0}}};
	for (size_t i = 0; i < sizeof(bad) / sizeof(bad[0]); ++i)
		for (uint32_t pos = 0; pos < 4; ++pos)
		{
			vpll::Slot s[4] = {good[0], good[1], good[2], good[3]};
			s[pos] = bad[i].s;
			vpll::PutRequest(buf, 9, vpll::MakeWord(4, 0), s, 4);
			const bool refused = !vpll::GetRequest(buf, 72, f, w, out, n);
			if (!refused || g_verbose || pos == 0)
				Check(Fmt("request (negative): a slot with %s at position %u refuses", bad[i].what, pos).c_str(), refused);
		}
}

void TestReply()
{
	uint8_t b[64];
	uint32_t kind = 99, gn = 0;
	double d = 1;
	const uint8_t* g = NULL;
	bool all = true;
	for (uint32_t k = vpll::kRpNone; k <= vpll::kRpTrue; ++k)
	{
		const uint32_t n = vpll::PutScalarReply(b, k, 0);
		all = all && n == 4 && vpll::GetReply(b, n, kind, d, g, gn) && kind == k && g == NULL && gn == 0 &&
		      !vpll::GetReply(b, 5, kind, d, g, gn) && !vpll::GetReply(b, 3, kind, d, g, gn);
	}
	Check("reply: kinds none, nil, false, true are 4 bytes exactly (3 and 5 refuse)", all);
	all = true;
	const double nums[] = {0.0, -0.0, 3.25, 9007199254740993.0, -HUGE_VAL};
	for (size_t i = 0; i < sizeof(nums) / sizeof(nums[0]); ++i)
	{
		const uint32_t n = vpll::PutScalarReply(b, vpll::kRpNumber, nums[i]);
		all = all && n == 12 && vpll::GetReply(b, 12, kind, d, g, gn) && kind == vpll::kRpNumber &&
		      Bits(d) == Bits(nums[i]) && !vpll::GetReply(b, 11, kind, d, g, gn) && !vpll::GetReply(b, 13, kind, d, g, gn);
	}
	{
		// a QUIET NaN with a payload: x86 code that moves a double through the x87 stack (MSVC x86's calls; the general
		// codec's Reader::f64 and lua_pushnumber alike) turns a signalling NaN into a quiet one, on either path (ASan arm,
		// 2026-12-15); Lua's arithmetic makes only quiet NaNs
		const uint32_t n = vpll::PutScalarReply(b, vpll::kRpNumber, FromBits(0xFFF8000000000123ull));
		all = all && n == 12 && vpll::GetReply(b, 12, kind, d, g, gn) && Bits(d) == 0xFFF8000000000123ull;
	}
	Check("reply: a number is 12 bytes with its bits (-0.0, 2^53+1, -inf, a NaN payload); 11 and 13 refuse", all);
	{
		const uint32_t k = vpll::kRpGeneral, st = 1, len = 5;
		memcpy(b, &k, 4);
		memcpy(b + 4, &st, 4);
		memcpy(b + 8, &len, 4);
		memcpy(b + 12, "boom\0\0\0", 8);
		Check("reply: kRpGeneral gives the bytes after the kind (an error RETURN: status 1, the message)",
		      vpll::GetReply(b, 20, kind, d, g, gn) && kind == vpll::kRpGeneral && g == b + 4 && gn == 16);
		Check("reply (negative): kRpGeneral without a whole status word refuses (4-7 bytes)",
		      !vpll::GetReply(b, 4, kind, d, g, gn) && !vpll::GetReply(b, 7, kind, d, g, gn) &&
		          vpll::GetReply(b, 8, kind, d, g, gn));
	}
	all = true;
	const uint32_t badKinds[] = {5, 6, 0x0F, 0x11, 0x20, 0xFFFFFFFFu};
	for (size_t i = 0; i < sizeof(badKinds) / sizeof(badKinds[0]); ++i)
	{
		memset(b, 0, sizeof(b));
		memcpy(b, &badKinds[i], 4);
		all = all && !vpll::GetReply(b, 4, kind, d, g, gn) && !vpll::GetReply(b, 12, kind, d, g, gn) &&
		      !vpll::GetReply(b, 20, kind, d, g, gn);
	}
	Check("reply (negative): unknown kinds (5, 6, 0x0F, 0x11, 0x20, 0xFFFFFFFF) refuse at any size", all);
	Check("reply (negative): fewer than 4 bytes or NULL refuse",
	      !vpll::GetReply(b, 0, kind, d, g, gn) && !vpll::GetReply(b, 3, kind, d, g, gn) &&
	          !vpll::GetReply(NULL, 12, kind, d, g, gn));
}

// ------------------------------------------------------------------ 2. the encoder against real Lua values
struct Tokens
{
	uint32_t plot, unit, city, game, foo, plotNull, map;
};
Tokens MakeTokens()
{
	Tokens t;
	t.plot = g_store.Append("Plot", 0x00007FF600001000ull);
	t.unit = g_store.Append("Unit", 0x00007FF600002000ull);
	t.city = g_store.Append("City", 0x00007FF600003000ull);
	t.game = g_store.Append("Game", 1);
	t.foo = g_store.Append("Foo", 0x00007FF600004000ull);
	t.plotNull = g_store.Append("Plot", 0);
	t.map = g_store.Append("Map", 1);
	return t;
}

void TestTokenStore(const Tokens& t)
{
	uint32_t ty = 99;
	uint64_t p = 0;
	Check("token store: LookupLean gives the listed type and the pointer (Plot 6, Unit 10, City 2, Game 11, Map 12)",
	      g_store.LookupLean(t.plot, ty, p) && ty == 6 && p == 0x00007FF600001000ull && g_store.LookupLean(t.unit, ty, p) &&
	          ty == 10 && g_store.LookupLean(t.city, ty, p) && ty == 2 && g_store.LookupLean(t.game, ty, p) && ty == 11 &&
	          p == 1 && g_store.LookupLean(t.map, ty, p) && ty == 12);
	Check("token store: an unlisted type's lean type is 0 (Foo)", g_store.LookupLean(t.foo, ty, p) && ty == 0);
	Check("token store (negative): token 0 and a token not appended yet are unknown",
	      !g_store.LookupLean(0, ty, p) && !g_store.LookupLean(g_store.Count() + 1, ty, p));
	std::string name;
	Check("token store: Lookup still gives the name (the general codec's path)",
	      g_store.Lookup(t.unit, name, p) && name == "Unit" && p == 0x00007FF600002000ull);
}

// Runs the encoder on L's whole stack; checks the result and the stack top.
ProxyLuaLean::Refusal Enc(lua_State* L, vpll::Slot* s)
{
	const int top = lua_gettop(L);
	const ProxyLuaLean::Refusal r = ProxyLuaLean::EncodeArgs(L, 1, top, kEnv, s);
	if (lua_gettop(L) != top) Check("encoder: the Lua stack is left as it was", false, Fmt("%d -> %d", top, lua_gettop(L)));
	return r;
}

void TestEncoder(lua_State* L, const Tokens& t)
{
	vpll::Slot s[4];
	// --- fits: every slot kind, and the slot equals what the general codec carries
	lua_settop(L, 0);
	PushInstTable(L, t.plot);
	lua_pushnumber(L, 3);
	lua_pushboolean(L, 1);
	lua_pushnil(L);
	ProxyLuaLean::Refusal r = Enc(L, s);
	Check("encoder: plot table, 3, true, nil fits", r == ProxyLuaLean::kFits && s[0].tag == vpll::kSlInstance &&
	                                                    s[0].type == 6 && s[0].bits == 0x00007FF600001000ull &&
	                                                    s[1].tag == vpll::kSlNumber && vpll::SlotDouble(s[1]) == 3.0 &&
	                                                    s[2].tag == vpll::kSlTrue && s[3].tag == vpll::kSlNil);
	bool same = r == ProxyLuaLean::kFits;
	for (int i = 0; i < 4 && same; ++i)
	{
		vpipc::Writer w;
		uint8_t buf[128];
		w.reset(buf, sizeof(buf), false);
		same = GeneralEncode(L, i + 1, w) && SlotMatchesGeneral(s[i], w.data(), w.size()) && vpll::SlotValid(s[i]);
	}
	Check("encoder: each slot carries what the general codec carries for that argument, and is valid", same);
	Check("encoder: the anchored \"__instance\" is in the registry after the first instance table", [&]() {
		lua_pushlightuserdata(L, &kKeyInst);
		lua_rawget(L, LUA_REGISTRYINDEX);
		const bool ok = lua_type(L, -1) == LUA_TSTRING && strcmp(lua_tostring(L, -1), "__instance") == 0;
		lua_pop(L, 1);
		return ok;
	}());

	// numbers: lua_tonumber's bits
	const double nums[] = {0.0, -0.0, 9007199254740992.0, 9007199254740993.0, -1.0, 0.1, 1e308, -HUGE_VAL};
	bool bits = true;
	for (size_t i = 0; i < sizeof(nums) / sizeof(nums[0]); ++i)
	{
		lua_settop(L, 0);
		lua_pushnumber(L, nums[i]);
		bits = bits && Enc(L, s) == ProxyLuaLean::kFits && s[0].tag == vpll::kSlNumber && s[0].type == 0 &&
		       s[0].bits == Bits(nums[i]);
	}
	lua_settop(L, 0);
	lua_pushnumber(L, FromBits(0x7FF8000000000000ull));
	const uint64_t nanBits = Bits(lua_tonumber(L, 1));
	bits = bits && Enc(L, s) == ProxyLuaLean::kFits && s[0].bits == nanBits && s[0].bits != Bits(0.0);
	Check("encoder: numbers keep lua_tonumber's bits (0, -0.0, 2^53, 2^53 + 1 as Lua holds it, 0.1, 1e308, -inf, NaN)",
	      bits);
	lua_settop(L, 0);
	lua_pushboolean(L, 0);
	lua_pushboolean(L, 1);
	Check("encoder: false and true", Enc(L, s) == ProxyLuaLean::kFits && s[0].tag == vpll::kSlFalse &&
	                                     s[1].tag == vpll::kSlTrue && s[0].bits == 0 && s[1].type == 0);
	lua_settop(L, 0);
	Check("encoder: no argument fits (argc 0)", Enc(L, s) == ProxyLuaLean::kFits);
	lua_settop(L, 0);
	PushMasterInst(L, t.unit, "Unit");
	PushMasterInst(L, t.map, "Map");
	lua_pushnil(L);
	lua_pushnil(L);
	r = Enc(L, s);
	Check("encoder: master-form userdata (Unit, Map) + 2 trailing nils fit as 4 slots",
	      r == ProxyLuaLean::kFits && s[0].tag == vpll::kSlInstance && s[0].type == 10 &&
	          s[0].bits == 0x00007FF600002000ull && s[1].type == 12 && s[1].bits == 1 && s[2].tag == vpll::kSlNil &&
	          s[3].tag == vpll::kSlNil);
	lua_settop(L, 0);
	PushInstTable(L, t.game);
	PushInstTable(L, t.city);
	Check("encoder: a Game table (pointer 1) and a City table fit",
	      Enc(L, s) == ProxyLuaLean::kFits && s[0].type == 11 && s[0].bits == 1 && s[1].type == 2);

	// --- refusals (negative)
	lua_settop(L, 0);
	for (int i = 0; i < 5; ++i) lua_pushnumber(L, i);
	Check("encoder (negative): 5 numbers refuse (more than 4)", Enc(L, s) == ProxyLuaLean::kTooMany);
	lua_settop(L, 0);
	for (int i = 0; i < 5; ++i) lua_pushnil(L);
	Check("encoder (negative): 5 nils refuse (more than 4)", Enc(L, s) == ProxyLuaLean::kTooMany);
	lua_settop(L, 0);
	PushInstTable(L, t.plot);
	lua_pushstring(L, "text");
	Check("encoder (negative): a string argument refuses", Enc(L, s) == ProxyLuaLean::kString);
	lua_settop(L, 0);
	lua_newtable(L);
	Check("encoder (negative): a plain table refuses", Enc(L, s) == ProxyLuaLean::kTable);
	lua_settop(L, 0);
	lua_createtable(L, 0, 1);
	lua_pushstring(L, "__instance");
	lua_pushnumber(L, t.plot);
	lua_rawset(L, -3);
	Check("encoder (negative): a table whose __instance is a number (not a light userdata) refuses",
	      Enc(L, s) == ProxyLuaLean::kTable);
	lua_settop(L, 0);
	lua_getglobal(L, "string");  // a library table: the general codec sends it as kLLib
	Check("encoder (negative): a library table (string) refuses", Enc(L, s) == ProxyLuaLean::kTable);
	lua_settop(L, 0);
	PushInstTable(L, 99999);
	Check("encoder (negative): an unknown token refuses", Enc(L, s) == ProxyLuaLean::kUnknownToken);
	lua_settop(L, 0);
	PushInstTable(L, t.foo);
	Check("encoder (negative): an instance of an unlisted type (Foo) refuses", Enc(L, s) == ProxyLuaLean::kTypeNotListed);
	lua_settop(L, 0);
	PushInstTable(L, t.plotNull);
	Check("encoder (negative): an instance with pointer 0 refuses", Enc(L, s) == ProxyLuaLean::kNullPointer);
	lua_settop(L, 0);
	PushMasterInst(L, t.unit, "Unit", 0x12345678u);
	Check("encoder (negative): a userdata of the instance size with another magic refuses", Enc(L, s) == ProxyLuaLean::kUserdata);
	lua_settop(L, 0);
	lua_newuserdata(L, 12);  // a server-side value's size (SRefUd)
	Check("encoder (negative): another userdata refuses", Enc(L, s) == ProxyLuaLean::kUserdata);
	lua_settop(L, 0);
	lua_getglobal(L, "print");
	Check("encoder (negative): a function refuses", Enc(L, s) == ProxyLuaLean::kOtherType);
	lua_settop(L, 0);
	lua_pushlightuserdata(L, &kKeyInst);
	Check("encoder (negative): a light userdata refuses", Enc(L, s) == ProxyLuaLean::kOtherType);
	lua_settop(L, 0);
	lua_newthread(L);
	Check("encoder (negative): a thread refuses", Enc(L, s) == ProxyLuaLean::kOtherType);
	lua_settop(L, 0);
	lua_pushnumber(L, 1);
	lua_pushnumber(L, 2);
	lua_pushnumber(L, 3);
	lua_pushstring(L, "x");
	Check("encoder (negative): a string in the last place refuses after 3 numbers fitted", Enc(L, s) == ProxyLuaLean::kString);
	{
		ProxyLuaLean::Env noMaster = kEnv;
		noMaster.masterAt = NULL;
		lua_settop(L, 0);
		PushMasterInst(L, t.unit, "Unit");
		Check("encoder (negative): without a masterAt, a master-form userdata refuses",
		      ProxyLuaLean::EncodeArgs(L, 1, 1, noMaster, s) == ProxyLuaLean::kUserdata && lua_gettop(L) == 1);
	}
	lua_settop(L, 0);
}

// A fresh global state: the anchor is per state (made on its first instance table, there only).
void TestAnchorPerState(const Tokens& t)
{
	lua_State* L2 = luaL_newstate();
	vpll::Slot s[4];
	lua_pushlightuserdata(L2, &kKeyInst);
	lua_rawget(L2, LUA_REGISTRYINDEX);
	const bool before = lua_isnil(L2, -1) != 0;
	lua_settop(L2, 0);
	lua_pushnumber(L2, 1);
	const bool numOnly = ProxyLuaLean::EncodeArgs(L2, 1, 1, kEnv, s) == ProxyLuaLean::kFits;
	lua_pushlightuserdata(L2, &kKeyInst);
	lua_rawget(L2, LUA_REGISTRYINDEX);
	const bool notYet = lua_isnil(L2, -1) != 0;
	lua_settop(L2, 0);
	PushInstTable(L2, t.unit);
	const bool fits = ProxyLuaLean::EncodeArgs(L2, 1, 1, kEnv, s) == ProxyLuaLean::kFits && s[0].type == 10;
	lua_settop(L2, 0);
	lua_pushlightuserdata(L2, &kKeyInst);
	lua_rawget(L2, LUA_REGISTRYINDEX);
	const bool after = lua_type(L2, -1) == LUA_TSTRING;
	lua_close(L2);
	Check("encoder: the anchor is per global state, made at its first instance table only (not by a number call)",
	      before && numOnly && notYet && fits && after);
}

// No allocation: after the anchor exists, the encoder makes no Lua allocation and no C++ allocation.
void TestNoAllocation(lua_State* L, const Tokens& t)
{
	vpll::Slot s[4];
	lua_settop(L, 0);
	PushInstTable(L, t.plot);
	lua_pushnumber(L, -0.0);
	PushMasterInst(L, t.unit, "Unit");
	lua_pushboolean(L, 0);
	Enc(L, s);  // anchors if needed
	lua_gc(L, LUA_GCSTOP, 0);  // not needed for the count (an allocation is counted either way); keeps the run steady
	const long lua0 = g_luaAllocs, new0 = g_news;
	bool fits = true;
	for (int i = 0; i < 20000; ++i) fits = fits && ProxyLuaLean::EncodeArgs(L, 1, 4, kEnv, s) == ProxyLuaLean::kFits;
	const long lua1 = g_luaAllocs, new1 = g_news;
	lua_gc(L, LUA_GCRESTART, 0);
	Check("encoder: 20,000 calls of 4 arguments (table, -0.0, userdata, false) make 0 Lua allocations and 0 C++ ones",
	      fits && lua1 == lua0 && new1 == new0, Fmt("lua %ld, new %ld", lua1 - lua0, new1 - new0));
	// controls: each counter must be able to see an allocation, or the zero above proves nothing
	const long c0 = g_news;
	std::string* p = new std::string("an allocation the counter must see");
	delete p;
	Check("encoder (control): the C++ counter sees an allocation", g_news > c0);
	const long l0 = g_luaAllocs;
	lua_newtable(L);
	lua_pop(L, 1);
	Check("encoder (control): the Lua counter sees an allocation", g_luaAllocs > l0);
	lua_settop(L, 0);
}

// ------------------------------------------------------------------ 3. the reply pushed: scalars as the general reply
// The general reply pushed as proxy_lua.cpp PushReplyBytes pushes it (for these scalar values: Dec of nil, booleans
// and numbers), or -1.
int PushGeneral(lua_State* L, const uint8_t* p, uint32_t n)
{
	vpipc::Reader r(p, n);
	if (r.u32() != 0) return -1;
	const uint32_t cnt = r.u32();
	for (uint32_t i = 0; i < cnt; ++i)
	{
		switch (r.u32())
		{
		case vpw::kLNil: lua_pushnil(L); break;
		case vpw::kLFalse: lua_pushboolean(L, 0); break;
		case vpw::kLTrue: lua_pushboolean(L, 1); break;
		case vpw::kLNumber: lua_pushnumber(L, r.f64()); break;
		default: return -1;
		}
	}
	return r.ok() && r.remaining() == 0 ? (int)cnt : -1;
}

bool SameValue(lua_State* L, int a, int b)
{
	if (lua_type(L, a) != lua_type(L, b)) return false;
	if (lua_type(L, a) == LUA_TNUMBER) return Bits(lua_tonumber(L, a)) == Bits(lua_tonumber(L, b));
	return lua_rawequal(L, a, b) != 0;
}

void TestReplyPush(lua_State* L)
{
	struct R
	{
		uint32_t kind;
		double d;
		uint32_t bytes;
	} rs[] = {{vpll::kRpNone, 0, 8},           {vpll::kRpNil, 0, 12},  {vpll::kRpFalse, 0, 12},
	          {vpll::kRpTrue, 0, 12},          {vpll::kRpNumber, 7, 20}, {vpll::kRpNumber, -0.0, 20},
	          {vpll::kRpNumber, 9007199254740992.0, 20}, {vpll::kRpNumber, FromBits(0x7FF8000000000000ull), 20}};
	bool all = true;
	std::string why;
	for (size_t i = 0; i < sizeof(rs) / sizeof(rs[0]) && all; ++i)
	{
		lua_settop(L, 0);
		uint8_t g[ProxyLuaLean::kGeneralScalarMax];
		const uint32_t n = ProxyLuaLean::ScalarAsGeneral(rs[i].kind, rs[i].d, g);
		const int a = ProxyLuaLean::PushScalar(L, rs[i].kind, rs[i].d);
		const int b = PushGeneral(L, g, n);
		all = n == rs[i].bytes && a == b && lua_gettop(L) == a + b && (a == 0 || SameValue(L, 1, 2));
		if (!all) why = Fmt("kind %u: bytes %u, pushed %d against %d", rs[i].kind, n, a, b);
	}
	lua_settop(L, 0);
	Check("reply: every scalar kind pushes what its general RETURN (ScalarAsGeneral, status 0) pushes, value for value", all,
	      why);
	{
		uint8_t g[20];
		const uint32_t n = ProxyLuaLean::ScalarAsGeneral(vpll::kRpNumber, 2.5, g);
		uint32_t st, cnt, tag;
		double d;
		memcpy(&st, g, 4);
		memcpy(&cnt, g + 4, 4);
		memcpy(&tag, g + 8, 4);
		memcpy(&d, g + 12, 8);
		Check("reply: ScalarAsGeneral of 2.5 is the server's EncodeValue form (0, 1, kLNumber, f64), 20 bytes",
		      n == 20 && st == 0 && cnt == 1 && tag == vpw::kLNumber && d == 2.5);
	}
	const long l0 = g_luaAllocs;
	lua_settop(L, 0);
	for (int i = 0; i < 18; ++i) ProxyLuaLean::PushScalar(L, i % 2 ? vpll::kRpNumber : vpll::kRpTrue, i);
	lua_settop(L, 0);
	Check("reply: PushScalar makes no Lua allocation (18 values onto a stack with room)", g_luaAllocs == l0);
}

// ------------------------------------------------------------------ 4. offline timing (indicative only)
double Now()
{
	LARGE_INTEGER c, f;
	QueryPerformanceCounter(&c);
	QueryPerformanceFrequency(&f);
	return (double)c.QuadPart / (double)f.QuadPart;
}
void Timing(lua_State* L, const Tokens& t)
{
	const int kN = 2000000;
	struct Shape
	{
		const char* what;
		int n;
	} shapes[] = {{"plot:IsWater() (1 instance table)", 1}, {"plot:CalculateYield(0, true) (table, number, bool)", 3}};
	for (size_t k = 0; k < 2; ++k)
	{
		lua_settop(L, 0);
		PushInstTable(L, t.plot);
		lua_pushnumber(L, 0);
		lua_pushboolean(L, 1);
		const int n = shapes[k].n;
		vpll::Slot s[4];
		uint8_t req[8 + 16 * 4];
		double best[2] = {1e9, 1e9};
		for (int rep = 0; rep < 5; ++rep)
		{
			double t0 = Now();
			for (int i = 0; i < kN; ++i)
			{
				ProxyLuaLean::EncodeArgs(L, 1, n, kEnv, s);
				vpll::PutRequest(req, 1, vpll::MakeWord((uint32_t)n, 0), s, (uint32_t)n);
			}
			double t1 = Now();
			best[0] = (t1 - t0) * 1e9 / kN < best[0] ? (t1 - t0) * 1e9 / kN : best[0];
			t0 = Now();
			for (int i = 0; i < kN; ++i)
			{
				vpipc::Writer w;
				uint8_t buf[256];
				w.reset(buf, sizeof(buf), true);
				for (int a = 1; a <= n; ++a) GeneralEncode(L, a, w);
			}
			t1 = Now();
			best[1] = (t1 - t0) * 1e9 / kN < best[1] ? (t1 - t0) * 1e9 / kN : best[1];
		}
		printf("info timing (offline, indicative only; best of 5 x %d): %s: lean encode %.1f ns, general encode (model of "
		       "EncTop) %.1f ns\n", kN, shapes[k].what, best[0], best[1]);
	}
	lua_settop(L, 0);
}
}  // namespace

int main(int argc, char** argv)
{
	bool timing = false;
	for (int i = 1; i < argc; ++i)
	{
		if (strcmp(argv[i], "-v") == 0) g_verbose = true;
		if (strcmp(argv[i], "-t") == 0) timing = true;
	}
	lua_State* L = lua_newstate(CountingAlloc, NULL);
	if (!L) return 2;
	luaL_openlibs(L);
	TestTypes();
	TestRequest();
	TestReply();
	const Tokens t = MakeTokens();
	TestTokenStore(t);
	TestEncoder(L, t);
	TestAnchorPerState(t);
	TestNoAllocation(L, t);
	TestReplyPush(L);
	if (timing) Timing(L, t);
	lua_close(L);
	printf("lualean_test: %d/%d checks passed\n", g_checks - g_failed, g_checks);
	return g_failed ? 1 : 0;
}
