// Ticket 5605: unit checks of the server's half of the lean crossing (server/src/remote/srv_lua_lean.h with
// proxy/include/vp_lualean.h and server/src/remote/srv_lua_result.cpp) against stock Lua 5.1.4, x64. Built by
// test_lualean_server.py with clang-cl (the server's compiler) and with MSVC /fsanitize=address.
//
// A set of fake DLL functions (no result, nil, true, false, a number, -0, a string, a table, two values, an error, an
// instance, a table over the result bound) is called with each argument set twice: once as kRt_LuaCall carries it (the
// arguments encoded with the value codec into a vpipc::Writer, decoded as srv_remote_lua.cpp DecodeValue decodes
// nil, booleans, numbers and kLInstance, then CallAndReply lean = false) and once as kRt_LuaCallLean (vp_lualean.h
// PutRequest, GetRequest, PushSlots, CallAndReply lean = true). Checked: what the function sees (argument count with
// trailing nils, each type, each value's bits, the identity of each instance table) is the same; the general reply is
// kRt_LuaCall's RETURN; the lean reply is the scalar kind of that RETURN, or kRpGeneral followed by exactly its bytes.
// Negative: every GetRequest refusal; a stale instance (never called, one nil); an error; a result over the bound.
// Own code, 2026-12-15 (GPL-3.0-or-later).
extern "C" {
#include <lauxlib.h>
#include <lua.h>
#include <lualib.h>
}

#include "srv_lua_lean.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <new>
#include <string>
#include <vector>

#define NOMINMAX
#include <windows.h>

// ---- heap allocations counted (operator new only; Lua's heap uses realloc) ----
static long g_news = 0;
void* operator new(size_t n)
{
	++g_news;
	void* p = malloc(n ? n : 1);
	if (!p) throw std::bad_alloc();
	return p;
}
void operator delete(void* p) noexcept { free(p); }
void operator delete(void* p, size_t) noexcept { free(p); }
void* operator new[](size_t n) { return operator new(n); }
void operator delete[](void* p) noexcept { free(p); }
void operator delete[](void* p, size_t) noexcept { free(p); }

static int g_checks = 0, g_failed = 0;
static bool g_verbose = false;
static void Check(const char* name, bool ok, const char* detail = "")
{
	++g_checks;
	if (!ok) ++g_failed;
	if (!ok || g_verbose) printf("%s %s%s%s\n", ok ? "ok  " : "FAIL", name, *detail ? "  -- " : "", detail);
}

// =====================================================================================================================
// What a fake DLL function saw.
struct ArgRec
{
	int type;
	uint64_t bits;    // a number's bits, a boolean's value
	const void* ptr;  // a table's identity
	char vptype[16];  // an instance table's __vptype
	uint64_t inst;    // an instance table's __instance
};
struct CallRec
{
	int n;
	ArgRec a[8];
};
static CallRec g_last;
static long g_calls = 0;

static void Record(lua_State* L)
{
	++g_calls;
	memset(&g_last, 0, sizeof(g_last));
	g_last.n = lua_gettop(L);
	for (int i = 1; i <= g_last.n && i <= 8; ++i)
	{
		ArgRec& r = g_last.a[i - 1];
		r.type = lua_type(L, i);
		if (r.type == LUA_TNUMBER)
		{
			const double d = lua_tonumber(L, i);
			memcpy(&r.bits, &d, 8);
		}
		else if (r.type == LUA_TBOOLEAN)
			r.bits = (uint64_t)lua_toboolean(L, i);
		else if (r.type == LUA_TTABLE)
		{
			r.ptr = lua_topointer(L, i);
			lua_getfield(L, i, "__vptype");
			if (lua_isstring(L, -1)) strncpy_s(r.vptype, lua_tostring(L, -1), _TRUNCATE);
			lua_pop(L, 1);
			lua_getfield(L, i, "__instance");
			r.inst = (uint64_t)(uintptr_t)lua_touserdata(L, -1);
			lua_pop(L, 1);
		}
	}
}

enum Behaviour
{
	kBNone,
	kBNil,
	kBTrue,
	kBFalse,
	kBNumber,
	kBNegZero,
	kBString,
	kBTable,
	kBTwo,
	kBNilNil,
	kBError,
	kBFirstArg,
	kBHuge,
	kBCount
};
static const char* const kBNames[kBCount] = {"none", "nil", "true", "false", "number", "-0", "string", "table",
                                             "two values", "nil,nil", "error", "first argument", "huge table"};

static int Fake(lua_State* L)
{
	Record(L);
	const int n = lua_gettop(L);
	switch ((int)lua_tointeger(L, lua_upvalueindex(1)))
	{
	case kBNone: return 0;
	case kBNil: lua_pushnil(L); return 1;
	case kBTrue: lua_pushboolean(L, 1); return 1;
	case kBFalse: lua_pushboolean(L, 0); return 1;
	case kBNumber:
	{
		double s = 0.25;
		for (int i = 1; i <= n; ++i)
			if (lua_type(L, i) == LUA_TNUMBER) s += lua_tonumber(L, i);
		lua_pushnumber(L, s + n);
		return 1;
	}
	case kBNegZero: lua_pushnumber(L, -0.0); return 1;
	case kBString: lua_pushstring(L, "lean"); return 1;
	case kBTable:
		lua_createtable(L, 0, 2);
		lua_pushnumber(L, 1);
		lua_setfield(L, -2, "a");
		lua_pushstring(L, "x");
		lua_setfield(L, -2, "b");
		return 1;
	case kBTwo: lua_pushnumber(L, 7); lua_pushnumber(L, 8); return 2;
	case kBNilNil: lua_pushnil(L); lua_pushnil(L); return 2;
	case kBError: return luaL_error(L, "fake error with %d arguments", n);
	case kBFirstArg: lua_pushvalue(L, 1); return 1;
	case kBHuge:
		lua_createtable(L, 0, 1);
		lua_pushboolean(L, 1);
		lua_setfield(L, -2, "__huge");
		return 1;
	}
	return 0;
}

// =====================================================================================================================
// The stand-in of srv_remote_lua.cpp's LuaCallHost.
static uint64_t g_stalePtr = 0;  // an instance with this pointer is stale

struct TestEnc : SrvLuaResult::Encoder
{
	std::string name;
	void Value(lua_State* L, int idx, vpipc::Writer& w)  // EncodeValue's cases a fake returns
	{
		switch (lua_type(L, idx))
		{
		case LUA_TNIL: w.u32(vpw::kLNil); return;
		case LUA_TBOOLEAN: w.u32(lua_toboolean(L, idx) ? vpw::kLTrue : vpw::kLFalse); return;
		case LUA_TNUMBER: w.u32(vpw::kLNumber); w.f64((double)lua_tonumber(L, idx)); return;
		case LUA_TSTRING:
		{
			size_t n = 0;
			const char* s = lua_tolstring(L, idx, &n);
			w.u32(vpw::kLString);
			w.str(s, (uint32_t)n);
			return;
		}
		case LUA_TTABLE:
		{
			lua_getfield(L, idx, "__instance");
			const bool inst = lua_type(L, -1) == LUA_TLIGHTUSERDATA;
			void* p = lua_touserdata(L, -1);
			lua_pop(L, 1);
			if (inst)
			{
				lua_getfield(L, idx, "__vptype");
				size_t n = 0;
				const char* s = lua_tolstring(L, -1, &n);
				w.u32(vpw::kLInstance);
				w.str(s, (uint32_t)n);
				w.u64((uint64_t)(uintptr_t)p);
				lua_pop(L, 1);
				return;
			}
			lua_getfield(L, idx, "__huge");
			const bool huge = lua_toboolean(L, -1) != 0;
			lua_pop(L, 1);
			if (huge)
			{
				w.u32(vpw::kLTable);
				uint8_t* d = w.reserve(SrvLuaResult::kMaxResultBytes);
				if (d) memset(d, 0, SrvLuaResult::kMaxResultBytes);
				return;
			}
			// a flat table of string keys and scalar values, in lua_next order
			uint32_t count = 0;
			lua_pushnil(L);
			while (lua_next(L, idx))
			{
				++count;
				lua_pop(L, 1);
			}
			w.u32(vpw::kLTable);
			w.u32(count);
			lua_pushnil(L);
			while (lua_next(L, idx))
			{
				const int top = lua_gettop(L);
				Value(L, top - 1, w);
				Value(L, top, w);
				lua_pop(L, 1);
			}
			return;
		}
		default: Unsupported(w, lua_typename(L, lua_type(L, idx))); return;
		}
	}
	void Unsupported(vpipc::Writer& w, const char* szKind)
	{
		w.u32(vpw::kLUnsupported);
		w.str(szKind);
	}
	std::string Name(const char*)
	{
		name = "Fake.Function";
		return name;
	}
};

struct TestHost
{
	TestEnc enc;
	long flushes, errors, refusals, staleChecks, pushes;
	int staleFirst, staleLast;
	const std::string* lastName;
	std::string lastError;
	TestHost() : flushes(0), errors(0), refusals(0), staleChecks(0), pushes(0), staleFirst(0), staleLast(0), lastName(NULL) {}
	// As srv_remote_lua.cpp PushInstance's table form: one table per (type, pointer) in the state, kept, with the
	// type's metatable-less __instance and __vptype fields.
	void PushInstance(lua_State* L, const std::string& name, void* p)
	{
		++pushes;
		lastName = &name;
		lua_getfield(L, LUA_REGISTRYINDEX, "lean_instances");
		if (!lua_istable(L, -1))
		{
			lua_pop(L, 1);
			lua_newtable(L);
			lua_pushvalue(L, -1);
			lua_setfield(L, LUA_REGISTRYINDEX, "lean_instances");
		}
		lua_getfield(L, -1, name.c_str());
		if (!lua_istable(L, -1))
		{
			lua_pop(L, 1);
			lua_newtable(L);
			lua_pushvalue(L, -1);
			lua_setfield(L, -3, name.c_str());
		}
		lua_pushlightuserdata(L, p);
		lua_rawget(L, -2);
		if (!lua_istable(L, -1))
		{
			lua_pop(L, 1);
			lua_createtable(L, 0, 2);
			lua_pushlightuserdata(L, p);
			lua_setfield(L, -2, "__instance");
			lua_pushstring(L, name.c_str());
			lua_setfield(L, -2, "__vptype");
			lua_pushlightuserdata(L, p);
			lua_pushvalue(L, -2);
			lua_rawset(L, -4);
		}
		lua_replace(L, -3);
		lua_pop(L, 1);
	}
	bool Stale(lua_State* L, int first, int last)
	{
		++staleChecks;
		staleFirst = first;
		staleLast = last;
		if (!g_stalePtr) return false;
		bool stale = false;
		for (int i = first; i <= last; ++i)
		{
			if (lua_type(L, i) != LUA_TTABLE) continue;
			lua_getfield(L, i, "__instance");
			stale = stale || (uint64_t)(uintptr_t)lua_touserdata(L, -1) == g_stalePtr;
			lua_pop(L, 1);
		}
		return stale;
	}
	int PCall(lua_State* L, int n) { return lua_pcall(L, n, LUA_MULTRET, 0); }
	void Flush() { ++flushes; }
	void Error(const std::string& msg)
	{
		++errors;
		lastError = msg;
	}
	SrvLuaResult::Encoder& Enc() { return enc; }
	void Refused(const SrvLuaResult::Refusal&) { ++refusals; }
};

// =====================================================================================================================
// One argument of a set, in both forms.
struct Arg
{
	int tag;  // vpll::SlotTag
	uint32_t type;
	double num;
	uint64_t ptr;
};
static Arg ANil() { Arg a = {vpll::kSlNil, 0, 0, 0}; return a; }
static Arg ABool(bool b) { Arg a = {b ? vpll::kSlTrue : vpll::kSlFalse, 0, 0, 0}; return a; }
static Arg ANum(double d) { Arg a = {vpll::kSlNumber, 0, d, 0}; return a; }
static Arg AInst(uint32_t t, uint64_t p) { Arg a = {vpll::kSlInstance, t, 0, p}; return a; }

struct ArgSet
{
	const char* name;
	uint32_t n;
	Arg a[4];
};

static lua_State* g_L = NULL;

static void PushFake(lua_State* L, int b)
{
	lua_pushinteger(L, b);
	lua_pushcclosure(L, Fake, 1);
}

// kRt_LuaCall: the arguments through the value codec, decoded as DecodeValue decodes these tags, then CallAndReply.
static std::vector<uint8_t> CallGeneral(int b, const ArgSet& s, TestHost& h, CallRec* seen, int* topAfter)
{
	lua_State* L = g_L;
	vpipc::Writer w;
	w.reset(NULL, 0, true);
	w.u32(s.n);
	for (uint32_t i = 0; i < s.n; ++i)
	{
		const Arg& a = s.a[i];
		switch (a.tag)
		{
		case vpll::kSlNil: w.u32(vpw::kLNil); break;
		case vpll::kSlFalse: w.u32(vpw::kLFalse); break;
		case vpll::kSlTrue: w.u32(vpw::kLTrue); break;
		case vpll::kSlNumber: w.u32(vpw::kLNumber); w.f64(a.num); break;
		default:
			w.u32(vpw::kLInstance);
			w.str(vpll::TypeName(a.type));
			w.u64(a.ptr);
			break;
		}
	}
	const int top = lua_gettop(L);
	lua_checkstack(L, 64);
	PushFake(L, b);
	vpipc::Reader r(w.data(), w.size());
	const uint32_t n = r.u32() & 0x1FFFFFFFu;
	for (uint32_t i = 0; i < n && r.ok(); ++i)
	{
		lua_checkstack(L, 8);
		const uint32_t tag = r.u32();
		switch (tag)  // srv_remote_lua.cpp DecodeValue, these tags
		{
		case vpw::kLNil: lua_pushnil(L); break;
		case vpw::kLFalse: lua_pushboolean(L, 0); break;
		case vpw::kLTrue: lua_pushboolean(L, 1); break;
		case vpw::kLNumber: lua_pushnumber(L, (lua_Number)r.f64()); break;
		case vpw::kLInstance:
		{
			const std::string name = vpipc::read_string(r);
			const uint64_t p = r.u64();
			if (!p)
				lua_pushnil(L);
			else
				h.PushInstance(L, name, (void*)(uintptr_t)p);
			break;
		}
		default: lua_pushnil(L); break;
		}
	}
	vpipc::Writer ret;
	ret.reset(NULL, 0, true);
	memset(&g_last, 0, sizeof(g_last));
	g_last.n = -1;
	SrvLuaLean::CallAndReply(L, top, (int)n, false, ret, h);
	*seen = g_last;
	*topAfter = lua_gettop(L) - top;
	return std::vector<uint8_t>(ret.data(), ret.data() + ret.size());
}

// kRt_LuaCallLean: PutRequest (the proxy's half), GetRequest, PushSlots, CallAndReply.
static std::vector<uint8_t> CallLean(int b, const ArgSet& s, TestHost& h, CallRec* seen, int* topAfter, bool* gotReq)
{
	lua_State* L = g_L;
	vpll::Slot slots[vpll::kMaxSlots];
	for (uint32_t i = 0; i < s.n; ++i)
	{
		const Arg& a = s.a[i];
		switch (a.tag)
		{
		case vpll::kSlNil: slots[i] = vpll::SlotNil(); break;
		case vpll::kSlFalse: slots[i] = vpll::SlotBool(false); break;
		case vpll::kSlTrue: slots[i] = vpll::SlotBool(true); break;
		case vpll::kSlNumber: slots[i] = vpll::SlotNumber(a.num); break;
		default: slots[i] = vpll::SlotInstance(a.type, a.ptr); break;
		}
	}
	uint8_t req[8 + 16 * vpll::kMaxSlots];
	vpll::PutRequest(req, 77u, vpll::MakeWord(s.n, 2u << 30), slots, s.n);
	uint32_t fid = 0, word = 0, argc = 0;
	vpll::Slot got[vpll::kMaxSlots];
	*gotReq = vpll::GetRequest(req, vpll::RequestBytes(s.n), fid, word, got, argc) && fid == 77u && argc == s.n &&
	          vpll::WordPhase(word) == 2u;
	const int top = lua_gettop(L);
	lua_checkstack(L, 64);
	PushFake(L, b);
	SrvLuaLean::PushSlots(L, got, argc, h);
	vpipc::Writer ret;
	ret.reset(NULL, 0, true);
	memset(&g_last, 0, sizeof(g_last));
	g_last.n = -1;
	SrvLuaLean::CallAndReply(L, top, (int)argc, true, ret, h);
	*seen = g_last;
	*topAfter = lua_gettop(L) - top;
	return std::vector<uint8_t>(ret.data(), ret.data() + ret.size());
}

static bool SameCall(const CallRec& a, const CallRec& b, char* why, size_t whyN)
{
	if (a.n != b.n)
	{
		sprintf_s(why, whyN, "argument count %d against %d", a.n, b.n);
		return false;
	}
	for (int i = 0; i < a.n && i < 8; ++i)
	{
		const ArgRec& x = a.a[i];
		const ArgRec& y = b.a[i];
		if (x.type != y.type || x.bits != y.bits || x.ptr != y.ptr || strcmp(x.vptype, y.vptype) || x.inst != y.inst)
		{
			sprintf_s(why, whyN, "argument %d: type %d/%d bits %llx/%llx table %p/%p %s/%s", i + 1, x.type, y.type,
			          (unsigned long long)x.bits, (unsigned long long)y.bits, x.ptr, y.ptr, x.vptype, y.vptype);
			return false;
		}
	}
	return true;
}

// The lean kind a general RETURN maps to: kRpGeneral for an error, more than one result or a non-scalar one.
static uint32_t ExpectedKind(const std::vector<uint8_t>& g, double* d)
{
	vpipc::Reader r(g.data(), (uint32_t)g.size());
	const uint32_t status = r.u32();
	if (status != 0) return vpll::kRpGeneral;
	const uint32_t count = r.u32();
	if (count == 0) return vpll::kRpNone;
	if (count != 1) return vpll::kRpGeneral;
	switch (r.u32())
	{
	case vpw::kLNil: return vpll::kRpNil;
	case vpw::kLFalse: return vpll::kRpFalse;
	case vpw::kLTrue: return vpll::kRpTrue;
	case vpw::kLNumber: *d = r.f64(); return vpll::kRpNumber;
	default: return vpll::kRpGeneral;
	}
}

static const uint64_t P1 = 0x00007FF612340010ull, P2 = 0x00007FF612340020ull, P3 = 0x000001D0ABCD0040ull;

static void TestTypeNames()
{
	bool ok = true;
	char detail[200] = "";
	for (uint32_t i = 1; i <= vpll::kTypeCount; ++i)
		if (SrvLuaLean::TypeName(i) != vpll::TypeName(i) || &SrvLuaLean::TypeName(i) != &SrvLuaLean::TypeName(i))
		{
			ok = false;
			sprintf_s(detail, "type %u: '%s'", i, SrvLuaLean::TypeName(i).c_str());
		}
	Check("type names: each listed type's std::string equals vpll::TypeName and is one object for the process", ok, detail);
	Check("type names (negative): index 0 and one past the list give the empty string",
	      SrvLuaLean::TypeName(0).empty() && SrvLuaLean::TypeName(vpll::kTypeCount + 1).empty() &&
	          SrvLuaLean::TypeName(0xFFFFFFFFu).empty());
}

static void TestRefusals()
{
	// a valid request of 4 slots, then one fault at a time
	vpll::Slot s[4] = {vpll::SlotInstance(6, P1), vpll::SlotNumber(3), vpll::SlotBool(true), vpll::SlotNil()};
	uint8_t req[8 + 64 + 16];
	uint32_t fid, word, argc;
	vpll::Slot got[vpll::kMaxSlots];
	vpll::PutRequest(req, 5, vpll::MakeWord(4, 1u << 30), s, 4);
	Check("refusals: the valid 4-slot request is accepted", vpll::GetRequest(req, 72, fid, word, got, argc) && argc == 4);
	for (uint32_t n = 0; n <= 4; ++n)
	{
		uint8_t q[8 + 64 + 16];
		memset(q, 0, sizeof(q));
		vpll::PutRequest(q, 5, vpll::MakeWord(n, 0), s, n);
		char name[120];
		sprintf_s(name, "refusals: %u slots accepted at exactly %u bytes; refused (negative) at %u, %u and %u", n,
		          vpll::RequestBytes(n), vpll::RequestBytes(n) - 4, vpll::RequestBytes(n) + 4, vpll::RequestBytes(n) + 16);
		Check(name, vpll::GetRequest(q, vpll::RequestBytes(n), fid, word, got, argc) && argc == n &&
		                !vpll::GetRequest(q, vpll::RequestBytes(n) - 4, fid, word, got, argc) &&
		                !vpll::GetRequest(q, vpll::RequestBytes(n) + 4, fid, word, got, argc) &&
		                !vpll::GetRequest(q, vpll::RequestBytes(n) + 16, fid, word, got, argc));
	}
	Check("refusals (negative): no pointer, fewer than 8 bytes",
	      !vpll::GetRequest(NULL, 8, fid, word, got, argc) && !vpll::GetRequest(req, 4, fid, word, got, argc) &&
	          !vpll::GetRequest(req, 0, fid, word, got, argc));
	struct Case
	{
		const char* name;
		uint32_t word;
		int slot;
		vpll::Slot bad;
	};
	const vpll::Slot ok0 = vpll::SlotNil();
	const Case cases[] = {
	    {"a reserved bit of the word (bit 3)", vpll::MakeWord(4, 0) | (1u << 3), -1, ok0},
	    {"a reserved bit of the word (bit 29, kRt_LuaCall's would bit)", vpll::MakeWord(4, 0) | (1u << 29), -1, ok0},
	    {"argument count 5", 5u, -1, ok0},
	    {"argument count 7", 7u, -1, ok0},
	    {"phase 3", vpll::MakeWord(4, 3u << 30), -1, ok0},
	    {"an unknown tag (5)", vpll::MakeWord(4, 0), 2, {5u, 0, 0}},
	    {"an unknown tag (0xFFFFFFFF)", vpll::MakeWord(4, 0), 0, {0xFFFFFFFFu, 0, 0}},
	    {"a nil with a type", vpll::MakeWord(4, 0), 3, {vpll::kSlNil, 1, 0}},
	    {"a nil with bits", vpll::MakeWord(4, 0), 3, {vpll::kSlNil, 0, 1}},
	    {"a false with bits", vpll::MakeWord(4, 0), 1, {vpll::kSlFalse, 0, 1}},
	    {"a true with a type", vpll::MakeWord(4, 0), 1, {vpll::kSlTrue, 6, 0}},
	    {"a number with a type", vpll::MakeWord(4, 0), 1, {vpll::kSlNumber, 6, 0}},
	    {"an instance of type 0 (not listed)", vpll::MakeWord(4, 0), 0, {vpll::kSlInstance, 0, P1}},
	    {"an instance of type 13 (past the list)", vpll::MakeWord(4, 0), 0, {vpll::kSlInstance, vpll::kTypeCount + 1, P1}},
	    {"an instance with pointer 0", vpll::MakeWord(4, 0), 0, {vpll::kSlInstance, 6, 0}},
	};
	for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); ++i)
	{
		const Case& c = cases[i];
		vpll::Slot t[4] = {s[0], s[1], s[2], s[3]};
		if (c.slot >= 0) t[c.slot] = c.bad;
		uint8_t q[8 + 64 + 48];
		memset(q, 0, sizeof(q));
		const uint32_t argcW = vpll::WordArgc(c.word);
		vpll::PutRequest(q, 5, c.word, t, argcW <= 4 ? argcW : 4);
		if (argcW > 4)  // a request that says 5 or 7 slots, with that many bytes (the extra slots valid nils)
			for (uint32_t k = 4; k < argcW; ++k) memcpy(q + 8 + 16 * k, &ok0, 16);
		const uint32_t n = 8 + 16 * argcW;
		char name[160];
		sprintf_s(name, "refusals (negative): %s is refused", c.name);
		Check(name, !vpll::GetRequest(q, n, fid, word, got, argc));
	}
	// the phases a request may carry
	bool phases = true;
	for (uint32_t ph = 0; ph < 3; ++ph)
	{
		uint8_t q[8];
		vpll::PutRequest(q, 9, vpll::MakeWord(0, ph << 30), s, 0);
		phases = phases && vpll::GetRequest(q, 8, fid, word, got, argc) && vpll::WordPhase(word) == ph && argc == 0;
	}
	Check("refusals: phases 0, 1, 2 with no argument are accepted and read back", phases);
	// every listed type and the number's free bits
	bool types = true;
	for (uint32_t t = 1; t <= vpll::kTypeCount; ++t)
	{
		vpll::Slot one = vpll::SlotInstance(t, P2);
		uint8_t q[24];
		vpll::PutRequest(q, 9, vpll::MakeWord(1, 0), &one, 1);
		types = types && vpll::GetRequest(q, 24, fid, word, got, argc) && got[0].type == t && got[0].bits == P2;
	}
	Check("refusals: an instance of each of the 12 listed types is accepted", types);
}

static void TestPairs()
{
	const double nan = sqrt(-1.0);
	const ArgSet sets[] = {
	    {"()", 0, {}},
	    {"(nil)", 1, {ANil()}},
	    {"(nil, nil, nil, nil): trailing nils", 4, {ANil(), ANil(), ANil(), ANil()}},
	    {"(Plot, 0, true)", 3, {AInst(6, P1), ANum(0), ABool(true)}},
	    {"(Plot, 0, nil): a trailing nil", 3, {AInst(6, P1), ANum(0), ANil()}},
	    {"(Unit, false, nil, 2.5)", 4, {AInst(10, P2), ABool(false), ANil(), ANum(2.5)}},
	    {"(City, Player, Plot, Team): four instances", 4, {AInst(2, P3), AInst(5, P1), AInst(6, P2), AInst(7, P3)}},
	    {"(Game, Map): the statics", 2, {AInst(11, 1), AInst(12, 1)}},
	    {"(-0, 1e308, -7, 2^53+1)", 4, {ANum(-0.0), ANum(1e308), ANum(-7), ANum(9007199254740993.0)}},
	    {"(NaN, inf)", 2, {ANum(nan), ANum(HUGE_VAL)}},
	    {"(Area, Deal, League, TeamTech)", 4, {AInst(1, P1), AInst(3, P2), AInst(4, P3), AInst(8, P1)}},
	    {"(TeamTechs)", 1, {AInst(9, P2)}},
	};
	const size_t nSets = sizeof(sets) / sizeof(sets[0]);
	int pairs = 0, sameArgs = 0, sameGeneral = 0, sameScalar = 0, stackOk = 0, flushOk = 0, kindsAsDesigned = 0;
	char first[512] = "";
	for (int b = 0; b < kBCount; ++b)
		for (size_t k = 0; k < nSets; ++k)
		{
			const ArgSet& s = sets[k];
			TestHost hg, hl;
			CallRec cg, cl;
			int tg = 0, tl = 0;
			bool gotReq = false;
			const std::vector<uint8_t> g = CallGeneral(b, s, hg, &cg, &tg);
			const std::vector<uint8_t> l = CallLean(b, s, hl, &cl, &tl, &gotReq);
			++pairs;
			char why[256] = "";
			const bool argsSame = gotReq && SameCall(cg, cl, why, sizeof(why));
			sameArgs += argsSame ? 1 : 0;
			uint32_t kind = 0xFFFFFFFFu;
			double d = 0, dg = 0;
			const uint8_t* gen = NULL;
			uint32_t genN = 0;
			const bool parsed = vpll::GetReply(l.data(), (uint32_t)l.size(), kind, d, gen, genN);
			const uint32_t want = ExpectedKind(g, &dg);
			bool replyOk = parsed && kind == want;
			if (replyOk && kind == vpll::kRpGeneral)
			{
				replyOk = genN == g.size() && memcmp(gen, g.data(), genN) == 0;
				sameGeneral += replyOk ? 1 : 0;
			}
			else if (replyOk)
			{
				replyOk = kind != vpll::kRpNumber || memcmp(&d, &dg, 8) == 0;
				sameScalar += replyOk ? 1 : 0;
			}
			// the kinds the design names for each behaviour
			uint32_t designed = vpll::kRpGeneral;
			switch (b)
			{
			case kBNone: designed = vpll::kRpNone; break;
			case kBNil: designed = vpll::kRpNil; break;
			case kBTrue: designed = vpll::kRpTrue; break;
			case kBFalse: designed = vpll::kRpFalse; break;
			case kBNumber:
			case kBNegZero: designed = vpll::kRpNumber; break;
			case kBFirstArg:
				designed = s.n == 0 || s.a[0].tag == vpll::kSlNil ? vpll::kRpNil
				           : s.a[0].tag == vpll::kSlNumber        ? vpll::kRpNumber
				           : s.a[0].tag == vpll::kSlInstance      ? vpll::kRpGeneral
				                                                  : (s.a[0].tag == vpll::kSlTrue ? vpll::kRpTrue : vpll::kRpFalse);
				break;
			default: break;  // string, table, two values, nil+nil, error, huge: kRpGeneral
			}
			kindsAsDesigned += kind == designed ? 1 : 0;
			const bool stack = tg == 0 && tl == 0;
			stackOk += stack ? 1 : 0;
			const bool flush = hg.flushes == 1 && hl.flushes == 1 && hg.errors == hl.errors && hg.lastError == hl.lastError &&
			                   hg.refusals == hl.refusals && hg.pushes == hl.pushes &&
			                   hg.staleChecks == (s.n ? 1 : 0) && hl.staleChecks == hg.staleChecks &&
			                   (s.n == 0 || (hl.staleFirst == hg.staleFirst && hl.staleLast - hl.staleFirst + 1 == (int)s.n));
			flushOk += flush ? 1 : 0;
			if (!*first && !(argsSame && replyOk && kind == designed && stack && flush))
				sprintf_s(first, "%s %s: args %s (%s), reply %s (kind %u, general kind %u, %zu/%zu bytes), designed %u, stack %d/%d, "
				          "flushes %ld/%ld errors %ld/%ld refusals %ld/%ld stale %ld/%ld",
				          kBNames[b], s.name, argsSame ? "same" : "DIFFER", why, replyOk ? "ok" : "BAD", kind, want, l.size(),
				          g.size(), designed, tg, tl, hg.flushes, hl.flushes, hg.errors, hl.errors, hg.refusals, hl.refusals,
				          hg.staleChecks, hl.staleChecks);
		}
	char detail[700];
	sprintf_s(detail, "%d pairs (%d functions x %zu argument sets); first difference: %s", pairs, (int)kBCount, nSets,
	          *first ? first : "none");
	Check("pairs: the function sees the same arguments both ways (count with trailing nils, types, bits, instance identity)",
	      sameArgs == pairs, detail);
	Check("pairs: every lean reply is the scalar kind of kRt_LuaCall's RETURN or kRpGeneral + that RETURN byte for byte",
	      sameGeneral + sameScalar == pairs && sameGeneral > 0 && sameScalar > 0, detail);
	Check("pairs: each function's lean kind is the design's (none, nil, booleans, numbers scalar; string, table, two "
	      "values, nil+nil, error, instance, over the bound general)",
	      kindsAsDesigned == pairs, detail);
	Check("pairs: the Lua stack is back at its top after every call, both ways", stackOk == pairs, detail);
	Check("pairs: one release flush per call, the same error and refusal counts, the stale check over exactly the "
	      "arguments (none without arguments), both ways",
	      flushOk == pairs, detail);
	sprintf_s(detail, "%d general, %d scalar", sameGeneral, sameScalar);
	Check("pairs: both reply forms were exercised", sameGeneral >= 5 * (int)nSets && sameScalar >= 5 * (int)nSets, detail);
}

static void TestSpecific()
{
	char detail[300];
	// the error text and the number's bits, spelled out
	{
		const ArgSet s = {"(Plot, 3)", 2, {AInst(6, P1), ANum(3)}};
		TestHost hg, hl;
		CallRec c;
		int t;
		bool req;
		const std::vector<uint8_t> g = CallGeneral(kBError, s, hg, &c, &t);
		const std::vector<uint8_t> l = CallLean(kBError, s, hl, &c, &t, &req);
		vpipc::Reader r(l.data() + 4, (uint32_t)l.size() - 4);
		const uint32_t kind = *(const uint32_t*)l.data();
		const uint32_t status = r.u32();
		const std::string msg = vpipc::read_string(r);
		sprintf_s(detail, "kind 0x%x status %u message '%s' (general '%s')", kind, status, msg.c_str(), hg.lastError.c_str());
		Check("error (negative): the lean reply is kRpGeneral, status 1 and kRt_LuaCall's message; counted once each way",
		      kind == vpll::kRpGeneral && status == 1 && msg == hg.lastError && msg.find("fake error with 2 arguments") !=
		              std::string::npos && hg.errors == 1 && hl.errors == 1,
		      detail);
	}
	{
		const ArgSet s = {"(1.5, 2)", 2, {ANum(1.5), ANum(2)}};
		TestHost h;
		CallRec c;
		int t;
		bool req;
		const std::vector<uint8_t> l = CallLean(kBNumber, s, h, &c, &t, &req);
		uint32_t kind;
		double d;
		const uint8_t* gen;
		uint32_t genN;
		const bool ok = vpll::GetReply(l.data(), (uint32_t)l.size(), kind, d, gen, genN);
		sprintf_s(detail, "%zu bytes, kind %u, value %.17g", l.size(), kind, d);
		Check("number: (1.5, 2) -> kRpNumber, 12 bytes, 5.75", ok && l.size() == 12 && kind == vpll::kRpNumber && d == 5.75,
		      detail);
		const std::vector<uint8_t> z = CallLean(kBNegZero, s, h, &c, &t, &req);
		const bool zok = vpll::GetReply(z.data(), (uint32_t)z.size(), kind, d, gen, genN);
		Check("number: -0 keeps its sign bit", zok && kind == vpll::kRpNumber && d == 0 && copysign(1.0, d) < 0);
		const std::vector<uint8_t> n = CallLean(kBNone, s, h, &c, &t, &req);
		const std::vector<uint8_t> f = CallLean(kBFalse, s, h, &c, &t, &req);
		Check("scalars: no result is kRpNone in 4 bytes, false is kRpFalse in 4 bytes",
		      n.size() == 4 && *(const uint32_t*)n.data() == vpll::kRpNone && f.size() == 4 &&
		          *(const uint32_t*)f.data() == vpll::kRpFalse);
	}
	// ticket 0576: a stale instance
	{
		g_stalePtr = P2;
		const ArgSet last = {"(1, nil, true, Unit stale)", 4, {ANum(1), ANil(), ABool(true), AInst(10, P2)}};
		const ArgSet firstA = {"(Unit stale)", 1, {AInst(10, P2)}};
		const ArgSet fresh = {"(Unit other)", 1, {AInst(10, P3)}};
		bool ok = true;
		const ArgSet* const sets[2] = {&last, &firstA};
		for (int i = 0; i < 2; ++i)
		{
			TestHost hg, hl;
			CallRec c;
			int tg, tl;
			bool req;
			const long before = g_calls;
			const std::vector<uint8_t> g = CallGeneral(kBNumber, *sets[i], hg, &c, &tg);
			const std::vector<uint8_t> l = CallLean(kBNumber, *sets[i], hl, &c, &tl, &req);
			const uint32_t gw[3] = {0, 1, vpw::kLNil};
			ok = ok && g_calls == before && g.size() == 12 && memcmp(g.data(), gw, 12) == 0 && l.size() == 4 &&
			     *(const uint32_t*)l.data() == vpll::kRpNil && hg.flushes == 1 && hl.flushes == 1 && tg == 0 && tl == 0;
		}
		Check("stale (negative): a stale instance first or last: the function is not called; general one nil, lean kRpNil; "
		      "releases flushed; stack back",
		      ok);
		TestHost h;
		CallRec c;
		int t;
		bool req;
		const long before = g_calls;
		CallLean(kBNumber, fresh, h, &c, &t, &req);
		Check("stale: another instance of the same type is called as usual", g_calls == before + 1);
		g_stalePtr = 0;
	}
	// ticket 5469: a result over the bound
	{
		const ArgSet s = {"()", 0, {}};
		TestHost hg, hl;
		CallRec c;
		int t;
		bool req;
		const std::vector<uint8_t> g = CallGeneral(kBHuge, s, hg, &c, &t);
		const std::vector<uint8_t> l = CallLean(kBHuge, s, hl, &c, &t, &req);
		vpipc::Reader r(g.data(), (uint32_t)g.size());
		const uint32_t status = r.u32();
		const std::string msg = vpipc::read_string(r);
		sprintf_s(detail, "general %zu bytes status %u '%.80s'; lean %zu bytes; refusals %ld/%ld", g.size(), status,
		          msg.c_str(), l.size(), hg.refusals, hl.refusals);
		Check("over the bound (negative): a Lua error naming the function both ways, lean = kRpGeneral + the same bytes, "
		      "the refusal counted once each way",
		      status == 1 && msg.find("Fake.Function") != std::string::npos && hg.refusals == 1 && hl.refusals == 1 &&
		          l.size() == g.size() + 4 && *(const uint32_t*)l.data() == vpll::kRpGeneral &&
		          memcmp(l.data() + 4, g.data(), g.size()) == 0,
		      detail);
	}
}

static void TestNoAllocation()
{
	lua_State* L = g_L;
	TestHost h;
	vpll::Slot s[4] = {vpll::SlotInstance(6, P1), vpll::SlotInstance(10, P2), vpll::SlotNumber(4), vpll::SlotBool(true)};
	const int top = lua_gettop(L);
	SrvLuaLean::PushSlots(L, s, 4, h);  // warm: the type names made, the instance tables made
	lua_settop(L, top);
	const long before = g_news;
	for (int i = 0; i < 1000; ++i)
	{
		SrvLuaLean::PushSlots(L, s, 4, h);
		lua_settop(L, top);
	}
	char detail[120];
	sprintf_s(detail, "%ld operator new calls in 1,000 pushes of 4 slots", g_news - before);
	Check("push: an instance slot's type name reaches PushInstance with no allocation per call", g_news == before, detail);
	Check("push: the name passed is the process's one std::string of that type", h.lastName == &SrvLuaLean::TypeName(10));
	// argc 0 pushes nothing
	SrvLuaLean::PushSlots(L, s, 0, h);
	Check("push: no slot pushes nothing", lua_gettop(L) == top);
}

int main(int argc, char** argv)
{
	SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX);
	_set_abort_behavior(0, _WRITE_ABORT_MSG | _CALL_REPORTFAULT);
	g_verbose = argc > 1 && !strcmp(argv[1], "-v");
	g_L = luaL_newstate();
	luaL_openlibs(g_L);
	TestTypeNames();
	TestRefusals();
	TestPairs();
	TestSpecific();
	TestNoAllocation();
	lua_close(g_L);
	printf("lean_unit: %d/%d checks passed\n", g_checks - g_failed, g_checks);
	return g_failed ? 1 : 0;
}
