// name_trim_test.cpp - unit test of proxy/src/proxy_name_trim.cpp (ticket 5860) against stock Lua 5.1.4 built from source;
// no game, nothing of the game. The stand-in has the shape research/03-dll-engine-boundary/upstream-dll-takes.md 52.9
// describes: one Lua VM, one real table Network in its main globals, and per context an environment whose Network is an
// empty read-only table with the real one behind it. The stand-in sends note their arguments and whether the name would
// have run past the 128-byte field it is copied into.
// Built with -DNAME_TRIM_TODAY nothing is installed: the game as it is without the trim. The checks marked [5860] must
// FAIL there (the failing-first run); every other check passes in both.
// Built and run by test_name_trim.py. Prints "name_trim_test: N/M checks passed"; exit 0 only when all pass.
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <string>
#include <vector>
#include <windows.h>

#include "proxy_name_trim.h"

extern "C" {
#include "lua.h"
#include "lauxlib.h"
#include "lualib.h"
}

namespace
{
int g_checks = 0, g_failed = 0;
bool g_verbose = false;

void Check(const std::string& name, bool ok, const std::string& detail = std::string())
{
	++g_checks;
	if (!ok) ++g_failed;
	if (!ok || g_verbose)
		printf("%s %s%s%s\n", ok ? "ok  " : "FAIL", name.c_str(), detail.empty() ? "" : "  -- ", detail.c_str());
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

std::vector<std::string> g_lines;    // the proxy's log
std::vector<std::string> g_printed;  // Lua.log
void LogLine(const char* line) { g_lines.push_back(line); }
int Loud()
{
	int n = 0;
	for (size_t i = 0; i < g_lines.size(); ++i) n += g_lines[i].compare(0, 5, "LOUD:") == 0 ? 1 : 0;
	return n;
}

// ------------------------------------------------------------------------------------------------ the stand-in game
struct Call
{
	int which;        // 0 league, 1 found, 2 enhance, 3 another function of Network
	int args;
	int type3;
	std::string name;
	long ints[12];    // the arguments but the name, as integers
	bool overrun;     // the name and its terminator do not fit the 128-byte field
};
std::vector<Call> g_calls;
int g_returns = 0;    // how many values the next send returns
int g_raise = 0;      // 1: the next send raises a string, 2: a table
bool g_printRaises = false;

int Send(lua_State* L, int which)
{
	Call c;
	c.which = which;
	c.args = lua_gettop(L);
	c.type3 = lua_type(L, 3);
	c.overrun = false;
	memset(c.ints, 0, sizeof(c.ints));
	for (int i = 1; i <= c.args && i <= 12; ++i)
		if (i != 3) c.ints[i - 1] = (long)lua_tointeger(L, i);
	if (c.type3 == LUA_TSTRING)
	{
		size_t n = 0;
		const char* s = lua_tolstring(L, 3, &n);
		c.name.assign(s, n);
		c.overrun = strlen(s) + 1 > 128;
	}
	g_calls.push_back(c);
	if (g_raise == 1)
	{
		lua_pushstring(L, "stand-in error");
		return -1;
	}
	if (g_raise == 2)
	{
		lua_getfield(L, LUA_REGISTRYINDEX, "test.errobj");
		return -1;
	}
	for (int i = 0; i < g_returns; ++i) lua_pushinteger(L, 100 + i);
	return g_returns;
}
// lua_error leaves by longjmp: not from a frame with C++ objects.
int SendLeague(lua_State* L) { const int n = Send(L, 0); return n < 0 ? lua_error(L) : n; }
int SendFound(lua_State* L) { const int n = Send(L, 1); return n < 0 ? lua_error(L) : n; }
int SendEnhance(lua_State* L) { const int n = Send(L, 2); return n < 0 ? lua_error(L) : n; }
int SendOther(lua_State* L) { const int n = Send(L, 3); return n < 0 ? lua_error(L) : n; }
int ReadOnly(lua_State* L) { return luaL_error(L, "Attempt to modify read-only table"); }
int Print(lua_State* L)
{
	if (g_printRaises) return luaL_error(L, "print failed");
	g_printed.push_back(lua_isstring(L, 1) ? lua_tostring(L, 1) : "?");
	return 0;
}

const char* const kNames[3] = {"SendLeagueEditName", "SendFoundReligion", "SendEnhanceReligion"};
const lua_CFunction kSends[3] = {SendLeague, SendFound, SendEnhance};

void MakeNetwork(lua_State* L)
{
	lua_newtable(L);
	for (int i = 0; i < 3; ++i)
	{
		lua_pushcfunction(L, kSends[i]);
		lua_setfield(L, -2, kNames[i]);
	}
	lua_pushcfunction(L, SendOther);
	lua_setfield(L, -2, "SendOther");
	lua_setglobal(L, "Network");
}

// A context: an own thread with an own environment, its Network the read-only view of the real table.
lua_State* MakeContext(lua_State* M)
{
	lua_State* T = lua_newthread(M);
	luaL_ref(M, LUA_REGISTRYINDEX);
	lua_newtable(T);                              // env
	lua_newtable(T);                              // its Network
	lua_newtable(T);                              // the metatable
	lua_getfield(T, LUA_REGISTRYINDEX, "_LOADED");
	lua_getfield(T, -1, "_G");
	lua_getfield(T, -1, "Network");               // env, net, mt, loaded, g, real
	lua_setfield(T, -4, "__index");
	lua_pop(T, 2);
	lua_pushboolean(T, 0);
	lua_setfield(T, -2, "__metatable");
	lua_pushcfunction(T, ReadOnly);
	lua_setfield(T, -2, "__newindex");
	lua_setmetatable(T, -2);
	lua_setfield(T, -2, "Network");               // env
	lua_getfield(T, LUA_REGISTRYINDEX, "_LOADED");
	lua_getfield(T, -1, "_G");
	static const char* const kBase[] = {"string", "pcall", "type", "select", "tostring"};
	for (size_t i = 0; i < sizeof(kBase) / sizeof(kBase[0]); ++i)
	{
		lua_getfield(T, -1, kBase[i]);
		lua_setfield(T, 1, kBase[i]);
	}
	lua_pop(T, 2);
	lua_replace(T, LUA_GLOBALSINDEX);
	return T;
}

bool Install(lua_State* L)
{
#ifdef NAME_TRIM_TODAY
	(void)L;
	(void)LogLine;
	return false;
#else
	return ProxyNameTrim::Install(L, LogLine);
#endif
}

void Clear()
{
	ProxyNameTrim::ResetForTest();
	g_calls.clear();
	g_lines.clear();
	g_printed.clear();
	g_returns = g_raise = 0;
	g_printRaises = false;
}

struct Game
{
	lua_State* M;
	lua_State* ctx;      // made before the install
	lua_State* reg;      // the registration thread: another thread, its own environment
	lua_State* later;    // made after the install
	explicit Game(bool install = true)
	{
		Clear();
		M = luaL_newstate();
		luaL_openlibs(M);
		lua_pushcfunction(M, Print);
		lua_setglobal(M, "print");
		MakeNetwork(M);
		ctx = MakeContext(M);
		reg = MakeContext(M);
		if (install) Install(reg);
		later = MakeContext(M);
	}
	~Game() { lua_close(M); }
};

// Runs a chunk in T with the string s as its argument; "" or the error's text.
std::string Run(lua_State* T, const char* code, const std::string& s = std::string())
{
	const int top = lua_gettop(T);
	std::string err;
	if (luaL_loadstring(T, code) != 0)
		err = lua_tostring(T, -1);
	else
	{
		lua_pushlstring(T, s.data(), s.size());
		if (lua_pcall(T, 1, 0, 0) != 0) err = lua_isstring(T, -1) ? lua_tostring(T, -1) : "(no text)";
	}
	lua_settop(T, top);
	return err;
}

const char* const kSendLeague = "local s = ... ; Network.SendLeagueEditName(7, 3, s)";
const char* const kSendFound = "local s = ... ; Network.SendFoundReligion(1, 2, s, 4, 5, 6, 7, 8, 9)";

std::string Rep(const char* s, int n)
{
	std::string r;
	for (int i = 0; i < n; ++i) r += s;
	return r;
}
const char* const kKo = "\xED\x95\x9C";          // U+D55C, 3 bytes
const char* const kE2 = "\xC3\xA9";              // U+00E9, 2 bytes
const char* const kE4 = "\xF0\x9F\x8F\x9B";      // U+1F3DB, 4 bytes

// What upstream's trim gives: whole characters off the end while there are more than 127 bytes (valid UTF-8 only).
std::string Reference(std::string s)
{
	while (s.size() > 127)
	{
		size_t i = s.size() - 1;
		while (i > 0 && ((unsigned char)s[i] & 0xC0) == 0x80) --i;
		s.resize(i);
	}
	return s;
}

// ------------------------------------------------------------------------------------------------ the checks
void TestLengths()
{
	struct
	{
		const char* what;
		std::string in, out;
	} cases[] = {
		{"an empty name", "", ""},
		{"10 Latin letters", "Congress10", "Congress10"},
		{"126 bytes", std::string(126, 'a'), std::string(126, 'a')},
		{"127 bytes", std::string(127, 'a'), std::string(127, 'a')},
		{"[5860] 128 bytes", std::string(128, 'a'), std::string(127, 'a')},
		{"[5860] 129 bytes", std::string(129, 'a'), std::string(127, 'a')},
		{"[5860] 5000 bytes", std::string(5000, 'a'), std::string(127, 'a')},
		{"42 Korean and 1 Latin (127)", Rep(kKo, 42) + "a", Rep(kKo, 42) + "a"},
		{"[5860] 42 Korean and 2 Latin (128)", Rep(kKo, 42) + "ab", Rep(kKo, 42) + "a"},
		{"[5860] 43 Korean (129)", Rep(kKo, 43), Rep(kKo, 42)},
		{"[5860] 48 Korean (144, the most the box takes)", Rep(kKo, 48), Rep(kKo, 42)},
	};
	for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); ++i)
	{
		for (int w = 0; w < 2; ++w)
		{
			Game g;
			const std::string err = Run(w ? g.later : g.ctx, kSendLeague, cases[i].in);
			const bool ok = err.empty() && g_calls.size() == 1 && g_calls[0].name == cases[i].out && !g_calls[0].overrun &&
			                g_calls[0].args == 3 && g_calls[0].ints[0] == 7 && g_calls[0].ints[1] == 3;
			Check(std::string(cases[i].what) + (w ? ", a context made after the install" : ", a context made before it"), ok,
			      g_calls.empty() ? err : Fmt("the send got %u bytes%s", (unsigned)g_calls[0].name.size(),
			                                  g_calls[0].overrun ? ", past its field" : ""));
		}
	}
}

void TestCutInsideACharacter()
{
	const struct
	{
		const char* ch;
		int n;
	} k[] = {{kE2, 2}, {kKo, 3}, {kE4, 4}};
	for (int c = 0; c < 3; ++c)
		for (int at = 127 - k[c].n; at <= 127; ++at)     // the character starts at byte `at` (counted from 0)
		{
			const std::string in = std::string(at, 'a') + k[c].ch + "tail";
			const std::string want = at + k[c].n <= 127 ? std::string(at, 'a') + k[c].ch : std::string(at, 'a');
			Game g;
			const std::string err = Run(g.ctx, kSendLeague, in);
			Check(Fmt("[5860] a %d-byte character at byte %d: whole or gone", k[c].n, at),
			      err.empty() && g_calls.size() == 1 && g_calls[0].name == want && want == Reference(in),
			      g_calls.empty() ? err : Fmt("%u bytes, wanted %u", (unsigned)g_calls[0].name.size(), (unsigned)want.size()));
		}
}

void TestManyNames()
{
	unsigned seed = 5860;
	int bad = 0, badAny = 0;
	Game g;
	for (int r = 0; r < 5000; ++r)
	{
		std::string s;
		const int want = 100 + (int)((seed = seed * 1103515245u + 12345u) >> 16) % 120;
		while ((int)s.size() < want)
		{
			const int p = (int)((seed = seed * 1103515245u + 12345u) >> 16) % 4;
			s += p == 0 ? "a" : p == 1 ? kE2 : p == 2 ? kKo : kE4;
		}
		g_calls.clear();
		if (!Run(g.ctx, kSendLeague, s).empty() || g_calls.size() != 1 || g_calls[0].name != Reference(s)) ++bad;
		std::string b;                                   // any bytes but 0
		for (int i = 0; i < want + 30; ++i) b += (char)(1 + ((seed = seed * 1103515245u + 12345u) >> 16) % 255);
		g_calls.clear();
		if (!Run(g.ctx, kSendLeague, b).empty() || g_calls.size() != 1) ++badAny;
		else
		{
			const size_t n = g_calls[0].name.size();
			if (n > 127 || n < 124 || g_calls[0].name != b.substr(0, n)) ++badAny;
		}
	}
	Check("[5860] 5,000 names of mixed characters are cut as the reference cuts them", bad == 0, Fmt("%d differ", bad));
	Check("[5860] 5,000 names of any bytes keep their first 124 to 127 bytes", badAny == 0, Fmt("%d wrong", badAny));
}

void TestBytesThatAreNoUtf8()
{
	const struct
	{
		const char* what;
		std::string in;
		size_t out;
	} k[] = {
		{"200 bytes 0x80", std::string(200, '\x80'), 127},
		{"200 bytes 0xFF", std::string(200, '\xFF'), 127},
		{"200 lead bytes 0xE4", std::string(200, '\xE4'), 127},
		{"stray 0x80 after a letter at the cut", std::string(127, 'a') + std::string(20, '\x80'), 127},
		{"a 2-byte lead with more bytes behind it than it has", std::string(124, 'a') + "\xC3" + std::string(20, '\x80'), 127},
	};
	for (size_t i = 0; i < sizeof(k) / sizeof(k[0]); ++i)
	{
		Game g;
		const std::string err = Run(g.ctx, kSendLeague, k[i].in);
		Check(std::string("[5860] no valid UTF-8: ") + k[i].what,
		      err.empty() && g_calls.size() == 1 && g_calls[0].name == k[i].in.substr(0, k[i].out),
		      g_calls.empty() ? err : Fmt("%u bytes", (unsigned)g_calls[0].name.size()));
	}
	for (int at = 0; at <= 126; at += at < 120 ? 40 : 1)
	{
		Game g;
		const std::string text = std::string(at, 'x');   // the game reads a name up to its first 0 byte
		Run(g.ctx, kSendLeague, text + std::string(1, '\0') + std::string(300, '\x80'));
		Check(Fmt("a 0 byte at %d in a long string: the text the game reads is the same", at),
		      g_calls.size() == 1 && text == g_calls[0].name.c_str() && !g_calls[0].overrun);
	}
}

void TestOtherArguments()
{
	{
		Game g;
		const std::string err = Run(g.ctx,
		    "Network.SendLeagueEditName(1, 2, nil) ; Network.SendLeagueEditName(1, 2) ; Network.SendLeagueEditName() ; "
		    "Network.SendLeagueEditName(1, 2, 12.5) ; Network.SendLeagueEditName(1, 2, true) ; Network.SendLeagueEditName(1, 2, {}) ; "
		    "Network.SendLeagueEditName(nil, nil, nil, nil) ; Network.SendLeagueEditName(nil)");
		const int types[] = {LUA_TNIL, LUA_TNONE, LUA_TNONE, LUA_TNUMBER, LUA_TBOOLEAN, LUA_TTABLE, LUA_TNIL, LUA_TNONE};
		const int args[] = {3, 2, 0, 3, 3, 3, 4, 1};
		bool ok = err.empty() && g_calls.size() == 8;
		for (size_t i = 0; ok && i < 8; ++i) ok = g_calls[i].type3 == types[i] && g_calls[i].args == args[i];
		Check("nil, no name, no argument, a number, a boolean, a table, nils: the send gets the same values and as many", ok, err);
		Check("none of them made a line in either log", Loud() == 0 && g_printed.empty());
	}
	const std::string lng = std::string(140, 'r');
	{
		Game g;
		g_returns = 3;
		const std::string err = Run(g.ctx,
		    "local s = ... ; local n = select('#', Network.SendFoundReligion(1, 2, s, 4, 5, 6, 7, 8, 9)) ; "
		    "local a, b, c = Network.SendFoundReligion(1, 2, 'x', 4, 5, 6, 7, 8, 9) ; "
		    "if n ~= 3 or a ~= 100 or b ~= 101 or c ~= 102 then n = nil + 1 end", lng);
		bool rest = g_calls.size() == 2 && g_calls[0].args == 9 && g_calls[1].args == 9 && g_calls[0].which == 1;
		for (int i = 1; rest && i <= 9; ++i) rest = i == 3 || (g_calls[0].ints[i - 1] == i && g_calls[1].ints[i - 1] == i);
		Check("SendFoundReligion: its other 8 arguments and all 3 results are unchanged, cut or not", rest && err.empty(), err);
		Check("[5860] SendFoundReligion: the name is cut to 127 bytes", !g_calls.empty() && g_calls[0].name == lng.substr(0, 127));
	}
	{
		Game g;
		Run(g.ctx, "local s = ... ; Network.SendEnhanceReligion(1, 2, s, 4, 5, 6, 7) ; Network.SendEnhanceReligion(1, 2, nil, 4, 5, 6, 7)", lng);
		bool rest = g_calls.size() == 2 && g_calls[0].args == 7 && g_calls[0].which == 2 && g_calls[1].type3 == LUA_TNIL;
		for (int i = 1; rest && i <= 7; ++i) rest = i == 3 || (g_calls[0].ints[i - 1] == i && g_calls[1].ints[i - 1] == i);
		Check("SendEnhanceReligion: its other 6 arguments are unchanged, and so is Vox Populi's nil name", rest);
		Check("[5860] SendEnhanceReligion: the name is cut to 127 bytes", !g_calls.empty() && g_calls[0].name == lng.substr(0, 127));
	}
	{
		Game g;
		Run(g.ctx, "local s = ... ; Network.SendLeagueEditName(1, 2, s, 4, nil)", lng);
		Check("a long name with more arguments behind it: as many arrive", g_calls.size() == 1 && g_calls[0].args == 5 && g_calls[0].ints[3] == 4);
	}
	{
		Game g;
		Run(g.ctx, "local s = ... ; Network.SendOther(1, 2, s)", lng);
		Check("another function of Network is not touched", g_calls.size() == 1 && g_calls[0].which == 3 && g_calls[0].name == lng);
	}
	{
		Game g;
		Run(g.ctx, "local Network = Network ; local s = ... ; local f = Network.SendLeagueEditName ; f(1, 2, s)", lng);
		Check("[5860] a script that keeps Network or the function in a local is covered", g_calls.size() == 1 && g_calls[0].name.size() == 127);
		const std::string err = Run(g.ctx, "Network.SendLeagueEditName = 1");
		Check("a script's write to Network is still refused by the game", err.find("read-only") != std::string::npos, err);
	}
}

void TestErrors()
{
	for (int w = 0; w < 2; ++w)
	{
		const std::string name = w ? std::string(140, 'e') : std::string("short");
		const std::string what = w ? " (a long name)" : " (a short name)";
		{
			Game g;
			g_raise = 1;
			const std::string err = Run(g.ctx, kSendLeague, name);
			Check("an error text of the send reaches the script unchanged" + what, err == "stand-in error", err);
			g_raise = 0;
			Check("after the error the next send works" + what, Run(g.ctx, kSendLeague, "x").empty() && g_calls.size() == 2);
		}
		{
			Game g;
			lua_newtable(g.M);
			lua_setfield(g.M, LUA_REGISTRYINDEX, "test.errobj");
			g_raise = 2;
			lua_State* T = g.ctx;
			luaL_loadstring(T, kSendLeague);
			lua_pushlstring(T, name.data(), name.size());
			const int rc = lua_pcall(T, 1, 0, 0);
			lua_getfield(T, LUA_REGISTRYINDEX, "test.errobj");
			Check("an error object of the send reaches the script as the same object" + what,
			      rc == LUA_ERRRUN && lua_rawequal(T, -1, -2));
			lua_settop(T, 0);
		}
	}
}

#ifndef NAME_TRIM_TODAY
const void* Current(lua_State* M, int i, bool* isC = NULL)
{
	lua_getglobal(M, "Network");
	lua_getfield(M, -1, kNames[i]);
	const void* p = lua_topointer(M, -1);
	if (isC) *isC = lua_iscfunction(M, -1) != 0;
	lua_pop(M, 2);
	return p;
}

void TestInstallTwice()
{
	Game g;
	const void* p[3];
	for (int i = 0; i < 3; ++i) p[i] = Current(g.M, i);
	const size_t lines = g_lines.size();
	const bool again = Install(g.ctx);             // the next registration: another thread of the same VM
	bool same = true;
	for (int i = 0; i < 3; ++i) same = same && Current(g.M, i) == p[i];
	Check("a second registration: the same three functions, no second line", again && same && g_lines.size() == lines);
	ProxyNameTrim::ResetForTest();                 // the proxy's image was unloaded and loaded again in this process
	const bool next = Install(g.later);
	for (int i = 0; i < 3; ++i) same = same && Current(g.M, i) == p[i];
	Check("a registration by the next image of the proxy: the same three functions", next && same);
	Run(g.ctx, kSendLeague, std::string(200, 'a'));
	Check("after them one call of the send per call of the script", g_calls.size() == 1 && g_calls[0].name.size() == 127);
	Check("the install leaves the stacks as they were", lua_gettop(g.M) == 0 && lua_gettop(g.reg) == 0 && lua_gettop(g.ctx) == 0 &&
	      lua_gettop(g.later) == 0);
	Check("the first install says so in one line, not LOUD", lines == 1 && Loud() == 0);
}

// Follows everything the function on top of L reaches through upvalues; counts C functions that are not in `known`.
int ForeignC(lua_State* L, const std::vector<const void*>& known, std::vector<const void*>& seen)
{
	const void* p = lua_topointer(L, -1);
	for (size_t i = 0; i < seen.size(); ++i)
		if (seen[i] == p) return 0;
	seen.push_back(p);
	if (lua_iscfunction(L, -1))
	{
		for (size_t i = 0; i < known.size(); ++i)
			if (known[i] == p) return 0;
		return 1;
	}
	int n = 0;
	for (int i = 1; lua_getupvalue(L, -1, i); ++i)
	{
		if (lua_isfunction(L, -1)) n += ForeignC(L, known, seen);
		lua_pop(L, 1);
	}
	return n;
}

void TestNothingOfTheProxyInTheVm()
{
	Game g(false);
	std::vector<const void*> known;                // every C function that was there before the install
	lua_pushnil(g.M);
	while (lua_next(g.M, LUA_GLOBALSINDEX))
	{
		if (lua_isfunction(g.M, -1)) known.push_back(lua_topointer(g.M, -1));
		if (lua_istable(g.M, -1))
		{
			lua_pushnil(g.M);
			while (lua_next(g.M, -2))
			{
				if (lua_isfunction(g.M, -1)) known.push_back(lua_topointer(g.M, -1));
				lua_pop(g.M, 1);
			}
		}
		lua_pop(g.M, 1);
	}
	Install(g.reg);
	int foreign = 0, c = 0, env = 0, reached = 0;
	for (int i = 0; i < 3; ++i)
	{
		bool isC = false;
		Current(g.M, i, &isC);
		c += isC ? 1 : 0;
		lua_getglobal(g.M, "Network");
		lua_getfield(g.M, -1, kNames[i]);
		std::vector<const void*> seen;
		foreign += ForeignC(g.M, known, seen);
		reached += (int)seen.size();
		lua_getfenv(g.M, -1);                      // not the registration thread's environment (it would live for ever)
		lua_pushnil(g.M);
		env += lua_next(g.M, -2) ? 1 : 0;
		lua_settop(g.M, 0);
	}
	Check("the three functions are Lua functions and reach no C function that was not there before", c == 0 && foreign == 0 &&
	      reached >= 3 * 8, Fmt("%d C, %d foreign, %d functions reached", c, foreign, reached));
	Check("their environment is an empty table", env == 0);
}

void TestScriptsCannotBreakIt()
{
	Game g;
	const std::string err = Run(g.M,
	    "string.sub = nil ; string.byte = nil ; type = nil ; select = nil ; pcall = nil ; print = nil ; tostring = nil");
	const std::string e2 = Run(g.ctx, kSendLeague, Rep(kKo, 43));
	Check("the trim works after a script removed the library functions it uses", err.empty() && e2.empty() &&
	      g_calls.size() == 1 && g_calls[0].name == Rep(kKo, 42) && g_printed.size() == 1, err + e2);
}

void TestLines()
{
	const std::string secret = "SecretLeague";
	{
		Game g;
		Run(g.ctx, kSendLeague, secret + std::string(130, 'z'));
		Run(g.later, kSendLeague, secret + std::string(150, 'z'));
		Run(g.ctx, kSendFound, secret + std::string(150, 'z'));
		Check("three cut names: one line in Lua.log at once", g_printed.size() == 1, Fmt("%u", (unsigned)g_printed.size()));
		char a[520] = "", b[520] = "", tiny[8] = "";
		const bool first = ProxyNameTrim::UntoldCut(g.reg, a, sizeof(a)), second = ProxyNameTrim::UntoldCut(g.reg, b, sizeof(b));
		Check("the shutdown step reads the LOUD line and changes nothing", first && second && strcmp(a, b) == 0 &&
		      strncmp(a, "LOUD:", 5) == 0 && strstr(a, "142") && !strstr(a, "Secret") && lua_gettop(g.reg) == 0, a);
		Check("a small buffer is not overrun", ProxyNameTrim::UntoldCut(g.reg, tiny, sizeof(tiny)) && strlen(tiny) == 7);
		Install(g.ctx);
		Install(g.ctx);
		Check("after a registration said it the shutdown step does not", !ProxyNameTrim::UntoldCut(g.reg, b, sizeof(b)));
		Check("and one LOUD line in the proxy's log at the next registration", Loud() == 1, Fmt("%d", Loud()));
		std::string line;
		bool leak = false;
		std::vector<std::string> all(g_lines);
		all.insert(all.end(), g_printed.begin(), g_printed.end());
		for (size_t i = 0; i < all.size(); ++i)
		{
			if (all[i].compare(0, 5, "LOUD:") == 0) line = all[i];
			leak = leak || all[i].find("Secret") != std::string::npos || all[i].find("zzz") != std::string::npos;
		}
		Check("the LOUD line names the function and both lengths", line.find("SendLeagueEditName") != std::string::npos &&
		      line.find("142") != std::string::npos && line.find("127") != std::string::npos, line);
		Check("the Lua.log line does too", !g_printed.empty() && g_printed[0].find("142") != std::string::npos &&
		      g_printed[0].find("127") != std::string::npos);
		Check("no line of either log holds the name", !leak);
	}
	{
		Game g;
		Run(g.ctx, kSendLeague, std::string(127, 'z'));
		char a[520];
		const bool untold = ProxyNameTrim::UntoldCut(g.ctx, a, sizeof(a));
		Install(g.ctx);
		Check("a name that fits makes no line", Loud() == 0 && g_printed.empty() && !untold);
	}
	{
		Game g;
		g_printRaises = true;
		const std::string err = Run(g.ctx, kSendLeague, std::string(200, 'z'));
		Check("a print that fails does not stop the send", err.empty() && g_calls.size() == 1 && g_calls[0].name.size() == 127, err);
	}
}

void TestMissing()
{
	{
		Clear();
		lua_State* M = luaL_newstate();
		luaL_openlibs(M);
		const bool a = Install(M), b = Install(M);
		char line[520];
		Check("no table Network: not installed, one LOUD line, no error", !a && !b && Loud() == 1 && lua_gettop(M) == 0 &&
		      !ProxyNameTrim::UntoldCut(M, line, sizeof(line)));
		MakeNetwork(M);
		const void* own = Current(M, 0);
		Check("a later registration that finds it installs", Install(M) && Current(M, 0) != own);
		lua_close(M);
	}
	{
		Clear();
		lua_State* M = luaL_newstate();            // no library: no _LOADED
		Check("a VM without the library table: not installed, no error", !Install(M) && Loud() == 1 && lua_gettop(M) == 0);
		lua_close(M);
	}
	{
		Game g(false);
		lua_getglobal(g.M, "Network");
		lua_pushnil(g.M);
		lua_setfield(g.M, -2, kNames[1]);
		lua_settop(g.M, 0);
		const bool ok = Install(g.M), again = Install(g.M);
		Run(g.ctx, kSendLeague, std::string(200, 'a'));
		Check("one send missing: one LOUD line that names it, the others are covered, it stays missing", !ok && !again &&
		      Loud() == 1 && g_lines[0].find(kNames[1]) != std::string::npos && g_calls.size() == 1 &&
		      g_calls[0].name.size() == 127 && Current(g.M, 1) == NULL, g_lines.empty() ? "" : g_lines[0]);
	}
	{
		Game g(false);
		lua_getglobal(g.M, "string");
		lua_pushnil(g.M);
		lua_setfield(g.M, -2, "sub");
		lua_settop(g.M, 0);
		const void* own = Current(g.M, 0);
		Check("a library function it needs is missing: not installed, one LOUD line, the send as it was", !Install(g.M) &&
		      Loud() == 1 && Current(g.M, 0) == own && Run(g.ctx, kSendLeague, "x").empty() && g_calls.size() == 1);
	}
}

// Every allocation of the install fails once: no crash, and each send is either the game's own or covered.
int g_failAt = -1, g_allocs = 0;
void* Alloc(void*, void* p, size_t, size_t n)
{
	if (n == 0)
	{
		free(p);
		return NULL;
	}
	if (g_failAt >= 0 && g_allocs++ >= g_failAt) return NULL;
	return realloc(p, n);
}

void TestNoMemory()
{
	int bad = 0, failed = 0, worked = 0;
	for (int at = 0; at < 600; ++at)
	{
		Clear();
		g_failAt = -1;
		lua_State* M = lua_newstate(Alloc, NULL);
		luaL_openlibs(M);
		lua_pushcfunction(M, Print);
		lua_setglobal(M, "print");
		MakeNetwork(M);
		lua_State* T = MakeContext(M);
		lua_settop(M, 0);
		g_allocs = 0;
		g_failAt = at;
		const bool ok = Install(M);
		g_failAt = -1;
		++(ok ? worked : failed);
		if (lua_gettop(M) != 0) ++bad;
		if (!Run(T, kSendLeague, "short").empty() || g_calls.size() != 1) ++bad;
		if (!Install(M)) ++bad;                    // the next registration repairs it
		g_calls.clear();
		if (!Run(T, kSendLeague, std::string(200, 'a')).empty() || g_calls.size() != 1 || g_calls[0].name.size() != 127) ++bad;
		lua_close(M);
	}
	Check("no memory at any point of the install: no crash, the send works, the next registration installs",
	      bad == 0 && failed > 0 && worked > 0, Fmt("%d wrong, %d failed installs, %d complete", bad, failed, worked));
}

void Cost()
{
	Game g;
	const char* const plain = "local s = ... ; local f = Network.SendOther ; for i = 1, 200000 do f(1, 2, s) end";
	const char* const covered = "local s = ... ; local f = Network.SendLeagueEditName ; for i = 1, 200000 do f(1, 2, s) end";
	LARGE_INTEGER f, t[4];
	QueryPerformanceFrequency(&f);
	g_calls.reserve(700000);
	QueryPerformanceCounter(&t[0]);
	Run(g.ctx, plain, "Congress");
	QueryPerformanceCounter(&t[1]);
	Run(g.ctx, covered, "Congress");
	QueryPerformanceCounter(&t[2]);
	Run(g.ctx, covered, std::string(144, 'a'));
	QueryPerformanceCounter(&t[3]);
	const double us = 1e6 / (double)f.QuadPart / 200000;
	printf("info cost per call: the stand-in send alone %.3f us, through the trim %.3f us, with a cut name %.3f us\n",
	       (t[1].QuadPart - t[0].QuadPart) * us, (t[2].QuadPart - t[1].QuadPart) * us, (t[3].QuadPart - t[2].QuadPart) * us);
}
#endif
}  // namespace

int main(int argc, char** argv)
{
	SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX);
	g_verbose = argc > 1 && strcmp(argv[1], "-v") == 0;
	TestLengths();
	TestCutInsideACharacter();
	TestManyNames();
	TestBytesThatAreNoUtf8();
	TestOtherArguments();
	TestErrors();
#ifndef NAME_TRIM_TODAY
	TestInstallTwice();
	TestNothingOfTheProxyInTheVm();
	TestScriptsCannotBreakIt();
	TestLines();
	TestMissing();
	TestNoMemory();
	Cost();
#endif
	printf("name_trim_test: %d/%d checks passed\n", g_checks - g_failed, g_checks);
	return g_failed ? 1 : 0;
}
