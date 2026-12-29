// vp64_menu_test.cpp - offline test of ticket 5734 (proxy/src/proxy_vp64_menu.cpp): the list, the VP64 table and the
// opening of the options screen, against stock Lua 5.1.4 with a stand-in InGame environment, through the real frame hook
// (proxy_livereload.cpp), the real options path (proxy_options.cpp, vp64_options.cpp, vp64_ini_writer.cpp) and a stand-in
// screen. Built and run by test_vp64_menu.py with the proxy's toolchain and under MSVC ASan. Nothing of the game.
// SPDX-License-Identifier: GPL-3.0-or-later
//
//   vp64_menu_test.exe <scratch dir, absolute, ASCII> [-v] [--expect-fail]
//
// The scratch dir holds pack\release-options.txt (written by the script). The options file is <scratch>\opt\VP64Options.ini,
// named through VP64_OPTIONS; before anything reads or writes it the program checks that the product's own resolver gives
// exactly that path, else it ends with exit 3: no run can fall back to the player's Documents folder (5198).
// Writes <scratch>\list.tsv, schema.tsv and default.ini for the script's comparison with options_schema.py. Ends with
// "vp64_menu_test: N/M checks passed"; exit 0 when all pass.
//
// Ticket 5834: built with VP64_MENU_REAL_SOURCES (real_sources.h) it is another program: GetState's `ineffect` through the
// product's apply step, sinks, fights' core and overlays' owner, and nothing else.
#include "proxy_vp64_menu.h"
#include "proxy_livereload.h"
#include "proxy_options.h"
#include "proxy_live_apply.h"
#include "proxy_u8.h"
#include "srv_write_options.h"
#include <windows.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <string>
#include <vector>

extern "C" {
#include "lua.h"
#include "lualib.h"
#include "lauxlib.h"
}

// ---------------------------------------------------------------------------------------------- the proxy's other parts
namespace ProxyRtInt
{
std::string OptionsBoot(const std::string& x64Dir, bool d33, const std::string& sessionWhy);
const Vp64Opt::Options& ProxyOptions();

std::vector<std::string> g_lines;
bool g_verbose = false;
void Log(const char* fmt, ...)
{
	char buf[4096];
	va_list ap;
	va_start(ap, fmt);
	_vsnprintf_s(buf, sizeof(buf), _TRUNCATE, fmt, ap);
	va_end(ap);
	g_lines.push_back(buf);
	if (g_verbose) printf("    log| %s\n", buf);
}
bool PostLiveOptions(const unsigned char*, unsigned, std::string*) { return true; }
}  // namespace ProxyRtInt

#ifdef VP64_MENU_REAL_SOURCES
#include "real_sources.h"
#else
void ProxyLiveApply(const Vp64Opt::Options&, const Vp64Opt::Options&, unsigned) {}
int ProxyLiveBeforeLoad(const Vp64Opt::Options&, unsigned, ProxyLiveLoadPost, const char*) { return 0; }

namespace
{
int g_net = 0;
int g_loadId = -1, g_loadValue = 0;      // the stand-in of ticket 5732's reader: the option it owns, -1 = none
int g_refusedId = -1, g_refusedValue = 0;  // the stand-in of ticket 5731's
std::string g_refusedWhy, g_refusedReport;
int g_idleId = -1;                         // the stand-in of ticket 5834's: the option that is not in effect, -1 = none
ProxyLive::Ineffect g_idle;
unsigned g_idleMark = 0;
const char* g_idleTitle = NULL;             // the stand-in of ticket 5936's: the title in use, NULL = the chosen one
}
namespace ProxyLive
{
void Restart() {}
int NetworkGame() { return g_net; }
bool RunningGameValue(Vp64Opt::Id id, int* running)
{
	if ((int)id != g_loadId) return false;
	*running = g_loadValue;
	return true;
}
bool RefusedInProcess(Vp64Opt::Id id, int* value, std::string* why, std::string* report)
{
	if ((int)id != g_refusedId) return false;
	*value = g_refusedValue;
	*why = g_refusedWhy;
	*report = g_refusedReport;
	return true;
}
bool NotInEffect(Vp64Opt::Id id, const Vp64Opt::Options&, Ineffect* out)
{
	if ((int)id != g_idleId) return false;
	*out = g_idle;
	return true;
}
bool TextNotInEffect(Vp64Opt::TextId, const Vp64Opt::Options&, char* running, size_t cap, Ineffect* out)
{
	if (!g_idleTitle) return false;
	_snprintf_s(running, cap, _TRUNCATE, "%s", g_idleTitle);
	*out = g_idle;
	return true;
}
unsigned NotInEffectMark() { return g_idleMark; }
}  // namespace ProxyLive
#endif

namespace
{
using ProxyRtInt::g_lines;

int g_checks = 0, g_passed = 0;
bool g_verbose = false;
std::string g_dir, g_pack, g_file;   // scratch, scratch\pack, the options file

void Check(const char* name, bool ok, const std::string& detail = std::string())
{
	++g_checks;
	if (ok) ++g_passed;
	if (!ok || g_verbose)
		printf("%s %s%s%s%s\n", ok ? "ok  " : "FAIL", name, detail.empty() ? "" : "  [", detail.c_str(), detail.empty() ? "" : "]");
}

std::string Num(long v)
{
	char b[32];
	_snprintf_s(b, sizeof(b), _TRUNCATE, "%ld", v);
	return b;
}

int LogCount(const char* a, const char* b = "")
{
	int n = 0;
	for (size_t i = 0; i < g_lines.size(); ++i)
		n += g_lines[i].find(a) != std::string::npos && g_lines[i].find(b) != std::string::npos ? 1 : 0;
	return n;
}

std::string ReadAll(const std::wstring& path, bool* there = NULL)
{
	std::string out;
	HANDLE h = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL,
	                       OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
	if (there) *there = h != INVALID_HANDLE_VALUE;
	if (h == INVALID_HANDLE_VALUE) return out;
	char b[4096];
	DWORD got = 0;
	while (ReadFile(h, b, sizeof(b), &got, NULL) && got) out.append(b, got);
	CloseHandle(h);
	return out;
}

void WriteAll(const std::wstring& path, const std::string& text)
{
	HANDLE h = CreateFileW(path.c_str(), GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
	DWORD put = 0;
	if (h == INVALID_HANDLE_VALUE || !WriteFile(h, text.data(), (DWORD)text.size(), &put, NULL) || put != text.size())
	{
		printf("FAIL cannot write a file of the test (error %lu)\n", GetLastError());
		exit(3);
	}
	CloseHandle(h);
}

std::string File() { return ReadAll(U8::Wide(g_file)); }

// The lines that differ; -1 when the number of lines does.
int LinesChanged(const std::string& a, const std::string& b)
{
	std::vector<std::string> x[2];
	const std::string* s[2] = {&a, &b};
	for (int k = 0; k < 2; ++k)
	{
		size_t p = 0;
		for (;;)
		{
			const size_t e = s[k]->find('\n', p);
			x[k].push_back(s[k]->substr(p, e == std::string::npos ? e : e - p));
			if (e == std::string::npos) break;
			p = e + 1;
		}
	}
	if (x[0].size() != x[1].size()) return -1;
	int n = 0;
	for (size_t i = 0; i < x[0].size(); ++i) n += x[0][i] != x[1][i] ? 1 : 0;
	return n;
}

// ---------------------------------------------------------------------------------------------- Lua: a counting allocator
long g_allocFail = -1;   // fails every allocation from this one on (0 = the next), -1 = never
long g_allocs = 0;
void* Alloc(void*, void* p, size_t, size_t n)
{
	if (!n)
	{
		free(p);
		return NULL;
	}
	++g_allocs;
	if (g_allocFail >= 0)
	{
		if (g_allocFail == 0) return NULL;
		--g_allocFail;
	}
	return realloc(p, n);
}

lua_State* L = NULL;

// load_engine(path, codepage): the text of path .. ".lua" read with a file name in that code page, or nil.
int LoadEngine(lua_State* s)
{
	const char* path = luaL_checkstring(s, 1);
	const UINT cp = (UINT)luaL_checkinteger(s, 2);
	wchar_t w[2048];
	if (!MultiByteToWideChar(cp, cp == CP_UTF8 ? MB_ERR_INVALID_CHARS : 0, path, -1, w, 2000)) return 0;
	wcscat_s(w, 2048, L".lua");
	static std::string text;   // no object of this frame: luaL errors cannot cross it
	bool there = false;
	text = ReadAll(w, &there);
	if (!there) return 0;
	lua_pushlstring(s, text.data(), text.size());
	return 1;
}

// The stand-in InGame environment and the screen's side of the contract. T: what the test reads and sets.
const char kStandIn[] =
    "T = { behave = 'ok', okAt = 1, tries = {}, calls = {}, cp = 65001 }\n"
    "function NewInGame()\n"
    "  local env, events = setmetatable({}, { __index = _G }), {}\n"
    "  env.LuaEvents = setmetatable({}, { __index = function(_, name)\n"
    "    local ev = events[name]\n"
    "    if not ev then\n"
    "      local list = {}\n"
    "      ev = setmetatable({ Add = function(f) list[#list + 1] = f end },\n"
    "        { __call = function(_, ...) for _, f in ipairs(list) do f(...) end end })\n"
    "      events[name] = ev\n"
    "    end\n"
    "    return ev\n"
    "  end })\n"
    "  env.ContextPtr = { LoadNewContext = function(self, path)\n"
    "    T.calls[#T.calls + 1] = path\n"
    "    if T.loadError then error('load failed') end\n"
    "    local text = load_engine(path, T.cp)\n"
    "    if not text then return nil end\n"
    "    local f = assert(loadstring(text))\n"
    "    local ctx = { GetID = function() return '' end }\n"
    "    setfenv(f, setmetatable({ LuaEvents = env.LuaEvents, ContextPtr = ctx }, { __index = _G }))\n"
    "    f()\n"
    "    return ctx\n"
    "  end }\n"
    "  return env\n"
    "end\n";

const char kScreen[] =
    "-- the stand-in screen of vp64_menu_test.cpp (ticket 5734), not the product's\n"
    "T.screens = (T.screens or 0) + 1\n"
    "if T.behave ~= 'silent' then\n"
    "  LuaEvents.VP64MenuAttach.Add(function(vp64, rec)\n"
    "    T.vp64 = vp64\n"
    "    T.tries[#T.tries + 1] = rec.try\n"
    "    if T.behave == 'raise' then error('the screen failed') end\n"
    "    if T.behave == 'err' then rec.err = 'no font' rec.gamemenu = true return end\n"
    "    if T.behave == 'retry' and rec.try < T.okAt then rec.retry = true return end\n"
    "    rec.gamemenu, rec.options, rec.ok = true, true, true\n"
    "  end)\n"
    "end\n";

int g_envRef = LUA_NOREF;

void Run(const char* chunk)
{
	if (luaL_dostring(L, chunk) == 0) return;
	Check("a chunk of the test ran", false, lua_tostring(L, -1));
	lua_pop(L, 1);
}

void NewEnv()
{
	if (g_envRef != LUA_NOREF) luaL_unref(L, LUA_REGISTRYINDEX, g_envRef);
	lua_getglobal(L, "NewInGame");
	if (lua_pcall(L, 0, 1, 0) != 0) Check("NewInGame", false, lua_tostring(L, -1));
	g_envRef = luaL_ref(L, LUA_REGISTRYINDEX);
}

// The bridge's drain: a C function in the InGame context's environment.
int Drain(lua_State* s)
{
	const int top = lua_gettop(s);
	ProxyLiveReload::OnFrame(s);
	if (lua_gettop(s) != top) return luaL_error(s, "OnFrame left the stack %d higher", lua_gettop(s) - top);
	return 0;
}

// n frames, each through a new closure (a new generation of the bridge makes one too). state: another Lua thread.
bool Frames(int n, lua_State* state = NULL, long failAfter = -1)
{
	lua_State* s = state ? state : L;
	for (int i = 0; i < n; ++i)
	{
		lua_pushcfunction(s, Drain);
		lua_rawgeti(s, LUA_REGISTRYINDEX, g_envRef);
		lua_setfenv(s, -2);
		g_allocFail = failAfter;
		const int rc = lua_pcall(s, 0, 0, 0);
		g_allocFail = -1;
		if (rc != 0)
		{
			Check("a frame raised no error", false, lua_tostring(s, -1));
			lua_pop(s, 1);
			return false;
		}
	}
	return true;
}

// The string value of an expression evaluated with env = the InGame environment, v = the table the screen got.
std::string Eval(const std::string& expr)
{
	const std::string chunk = "local env = ... local v = T.vp64 local r = (" + expr + ") return tostring(r)";
	std::string out;
	if (luaL_loadstring(L, chunk.c_str()) != 0)
		out = std::string("COMPILE ") + lua_tostring(L, -1);
	else
	{
		lua_rawgeti(L, LUA_REGISTRYINDEX, g_envRef);
		out = lua_pcall(L, 1, 1, 0) == 0 ? lua_tostring(L, -1) : std::string("ERROR ") + lua_tostring(L, -1);
	}
	lua_pop(L, 1);
	return out;
}

void Is(const char* name, const std::string& expr, const std::string& want)
{
	const std::string got = Eval(expr);
	Check(name, got == want, expr + " = " + got + ", want " + want);
}

// v.Set(key, value) with value a Lua expression. "true", or "false|<reason>".
std::string Set(const std::string& key, const std::string& value)
{
	return Eval("(function() local a, b = v.Set('" + key + "', " + value + ") return b and tostring(a) .. '|' .. b or tostring(a) end)()");
}

unsigned long g_clock = 100000;
void Poll()   // the thread that calls ICvGame1::Update, a second later
{
	g_clock += 1000;
	ProxyRtInt::LiveOptionsPollAt(g_clock);
}

void Fresh(const char* behave)
{
	ProxyVp64Menu::ResetForTest();
	g_net = 0;
	g_lines.clear();
	lua_settop(L, 0);
	Run("T.behave, T.okAt, T.tries, T.calls, T.vp64, T.loadError, T.screens, T.cp = 'ok', 1, {}, {}, nil, nil, 0, 65001");
	Run((std::string("T.behave = '") + behave + "'").c_str());
	NewEnv();
}

// ---------------------------------------------------------------------------------------------- records found by the table
typedef ProxyVp64Menu::Record Rec;
std::vector<Rec> g_list;

const Rec* Find(const char* key)
{
	for (size_t i = 0; i < g_list.size(); ++i)
		if (strcmp(g_list[i].key, key) == 0) return &g_list[i];
	return NULL;
}

// The first checkbox of that live group and kind of multiplayer field, no extra, changeable.
const Rec* FindCheck(int live, bool pictureOnly)
{
	for (size_t i = 0; i < g_list.size(); ++i)
	{
		const Rec& r = g_list[i];
		if (r.kind == ProxyVp64Menu::kCheck && !r.category && r.changeable && (live == 0 || r.live == live) &&
		    (r.multiplayer == Vp64Opt::kMpPictureOnly) == pictureOnly)
			return &r;
	}
	return NULL;
}

int ValueOf(const Rec& r)
{
	Vp64Opt::Options o;
	unsigned rev = 0;
	ProxyRtInt::LiveOptionsValues(&o, &rev);
	return o.value[r.id];
}

// ---------------------------------------------------------------------------------------------- the cases
void TestNoPack()
{
	Fresh("ok");
	Frames(200);
	const ProxyVp64Menu::Stats s = ProxyVp64Menu::GetStats();
	Check("before the first OptionsBoot: nothing is opened or marked", s.opened == 0 && s.loads == 0 && s.raises == 0 &&
	      Eval("rawget(env, 'VP64MenuOpened')") == "nil" && Eval("rawget(env, 'VP64')") == "nil");
	Check("before the first OptionsBoot: one line, not LOUD", LogCount("menu: ") == 1 && s.loud == 0, Num(LogCount("menu: ")));
}

void Boot()
{
	ProxyRtInt::OptionsBoot(g_pack, true, "the test's D33 session");
	Check("the options file of the test was created", U8::IsFile(g_file));
	Check("the boot's options: ServerRenderer 1", ProxyRtInt::ProxyOptions().ServerRenderer() == 1);
	Poll();
}

void TestModel()
{
	ProxyRtInt::MenuSource src;
	ProxyRtInt::OptionsMenuSource(&src);
	Check("the accessor: pack folder, file and the release's set", src.packDir == g_pack && src.file == g_file && src.setState == 1 &&
	      !src.set.empty(), src.packDir + " | " + src.file + " | " + src.setWhy);
	Check("the accessor: the boot's values", memcmp(src.boot.value, ProxyRtInt::ProxyOptions().value, sizeof(src.boot.value)) == 0);
	std::vector<ProxyVp64Menu::Shipped> set;
	for (size_t i = 0; i < src.set.size(); ++i)
	{
		const ProxyVp64Menu::Shipped s = {src.set[i].id, src.set[i].value};
		set.push_back(s);
	}
	std::string why;
	Check("the list breaks no rule of the options page", ProxyVp64Menu::BuildList(set, &g_list, &why), why);
	size_t offered = Vp64Opt::kTextCount;
	bool hidden = true;
	for (int i = 0; i < Vp64Opt::kCount; ++i)
	{
		const Vp64Opt::Def& d = Vp64Opt::Definition((Vp64Opt::Id)i);
		if (d.key[0] && !d.testOnly) ++offered;
		if (d.key[0] && d.testOnly) hidden = hidden && !Find(d.key);
	}
	Check("the list has every offered option once", g_list.size() == offered, Num((long)g_list.size()) + " of " + Num((long)offered));
	Check("test values are left out", hidden);

	// off: the rows' own rules, on values made here
	Vp64Opt::Options o;
	Vp64Opt::Id by = Vp64Opt::kCount;
	for (size_t i = 0; i < g_list.size(); ++i)
		if (!g_list[i].isText) o.value[g_list[i].id] = 1;   // everything on
	int off = 0;
	for (size_t i = 0; i < g_list.size(); ++i) off += ProxyVp64Menu::OffNow(o, g_list[i], &by) ? 1 : 0;
	Check("off: with every option at 1 no row is off", off == 0, Num(off));
	int wrong = 0, seen = 0;
	for (size_t i = 0; i < g_list.size(); ++i)   // each row's parent at 0 switches it off, whatever the row
	{
		const Rec& r = g_list[i];
		if (r.parent < 0 || r.isText) continue;
		const Rec& p = g_list[r.parent];
		Vp64Opt::Options q = o;
		q.value[p.id] = 0;
		++seen;
		const bool offNow = ProxyVp64Menu::OffNow(q, r, &by);
		if (!offNow || by != p.id) ++wrong;
		q.value[r.id] = 0;   // "or could be set"
		if (!ProxyVp64Menu::OffNow(q, r, &by) || by != p.id) ++wrong;
	}
	Check("off: the option a row hangs under switches it off, also when the row is 0", seen > 10 && wrong == 0, Num(wrong) + " of " + Num(seen));
	const Rec* fight = Find("ServerCombat");
	if (fight)
	{
		Vp64Opt::Options q = o;
		q.value[Vp64Opt::kServerRenderer] = 0;
		Check("off: up the chain (ServerCombat by ServerRenderer)", ProxyVp64Menu::OffNow(q, *fight, &by) && by == Vp64Opt::kServerRenderer);
	}
}

void TestOpen()
{
	Fresh("ok");
	Frames(1);
	ProxyVp64Menu::Stats s = ProxyVp64Menu::GetStats();
	Check("open: loaded and attached in the first frame, through the live reload's hook", s.loads == 1 && s.attached == 1 && s.loud == 0);
	Is("open: the path", "T.calls[1] == [[" + g_pack + "\\" VP64MENU_FILE "]]", "true");
	Is("open: rec.try", "T.tries[1]", "1");
	Is("open: the mark holds the screen's context", "type(rawget(env, 'VP64MenuOpened'))", "table");
	Is("open: the global VP64 of the InGame environment is the table the screen got", "rawget(env, 'VP64') == v", "true");
	Is("open: no global outside it", "rawget(_G, 'VP64') == nil and rawget(_G, 'VP64MenuOpened') == nil", "true");
	Is("VP64.Contract", "v.Contract", "1");
	Is("VP64.File", "v.File == [[" + g_file + "]]", "true");
	Frames(200);
	lua_State* other = lua_newthread(L);   // the bridge's next generation may come with another thread of the same context
	Frames(130, other);
	lua_settop(L, 0);
	s = ProxyVp64Menu::GetStats();
	Check("once per environment: a new generation in the same one opens nothing", s.loads == 1 && s.raises == 1 && s.opened == 1);
	NewEnv();
	Frames(1);
	s = ProxyVp64Menu::GetStats();
	Check("a new environment opens the screen again", s.loads == 2 && s.attached == 2 && s.opened == 2);
	Run("T.calls = {}");
	lua_rawgeti(L, LUA_REGISTRYINDEX, g_envRef);   // a new environment at a freed one's address: same address, no mark
	lua_pushnil(L);
	lua_setfield(L, -2, "VP64MenuOpened");
	lua_settop(L, 0);
	Frames(ProxyVp64Menu::kEveryFrames);
	Check("an unmarked environment at the same address is opened within 60 frames", ProxyVp64Menu::GetStats().loads == 3);
}

void TestFailures()
{
	ProxyVp64Menu::Stats s;
	Fresh("retry");
	Run("T.okAt = 4");
	Frames(1 + 2 * 60);
	Check("retry: raised every 60 frames", ProxyVp64Menu::GetStats().raises == 3, Num(ProxyVp64Menu::GetStats().raises));
	Frames(300);
	s = ProxyVp64Menu::GetStats();
	Check("retry: attached at the fourth try, then no more", s.raises == 4 && s.attached == 1 && s.loads == 1 && s.loud == 0);
	Is("retry: rec.try counts", "table.concat(T.tries, ',')", "1,2,3,4");

	Fresh("retry");
	Run("T.okAt = 99");
	Frames(60 * 20);
	s = ProxyVp64Menu::GetStats();
	Check("retry: at most 10 times, then one LOUD line", s.raises == 1 + ProxyVp64Menu::kMaxRetries && s.loud == 1 && s.attached == 0,
	      Num(s.raises) + " raises, " + Num(s.loud) + " LOUD");

	const struct { const char* behave; const char* chunk; const char* line; int raises; } kCases[] = {
	    {"err", "", "no font", 1},
	    {"raise", "", "the screen failed", 1},
	    {"silent", "", "did not load", 1},
	    {"ok", "T.loadError = true", "load failed", 0},
	};
	for (size_t i = 0; i < sizeof(kCases) / sizeof(kCases[0]); ++i)
	{
		Fresh(kCases[i].behave);
		Run(kCases[i].chunk);
		Frames(400);
		s = ProxyVp64Menu::GetStats();
		const bool one = kCases[i].raises ? s.loud == 1 : s.loud == 2;   // the raised error, and that the screen did not load
		Check((std::string("failure '") + kCases[i].behave + "' " + kCases[i].chunk + ": LOUD, tried once, the game goes on").c_str(),
		      one && s.loads == 1 && s.raises == kCases[i].raises && LogCount("LOUD", kCases[i].line) == 1 && s.attached == 0,
		      Num(s.loud) + " LOUD, " + Num(s.loads) + " loads, " + Num(s.raises) + " raises");
	}

	Fresh("ok");
	lua_rawgeti(L, LUA_REGISTRYINDEX, g_envRef);
	lua_pushnil(L);
	lua_setfield(L, -2, "ContextPtr");
	lua_settop(L, 0);
	Frames(200);
	s = ProxyVp64Menu::GetStats();
	Check("no ContextPtr: one LOUD line, nothing raised", s.loud == 1 && s.raises == 0 && LogCount("LOUD", "no ContextPtr") == 1);

	// no file there: one line (not LOUD), nothing more in that game
	const std::wstring lua = U8::Wide(g_pack + "\\" VP64MENU_FILE ".lua");
	DeleteFileW(lua.c_str());
	Fresh("ok");
	Frames(200);
	s = ProxyVp64Menu::GetStats();
	Check("no screen file: one line, no load, the table is there", s.loads == 0 && s.loud == 0 && s.opened == 1 &&
	      LogCount("no in-game options screen") == 1 && Eval("type(rawget(env, 'VP64'))") == "table");
	WriteAll(lua, kScreen);

	// memory: every allocation of the opening fails once; no error leaves the frame and the stack is even (Drain checks it)
	bool clean = true;
	long done = 0;
	for (long n = 0; n < 4000 && clean; ++n)
	{
		Fresh("ok");
		clean = Frames(1, NULL, n);
		done = n;
		if (ProxyVp64Menu::GetStats().attached == 1 && ProxyVp64Menu::GetStats().loud == 0) break;
	}
	Check("an allocation failing anywhere in the opening raises nothing in the frame", clean && done > 50 && done < 3999, Num(done) + " points");
	g_lines.clear();
}

void TestPathForms()
{
	std::vector<std::string> f;
	ProxyVp64Menu::PathForms(g_pack + "/../pack", &f);
	Check("path: ASCII gives one form, absolute, backslashes, no \"..\"", f.size() == 1 && f[0] == g_pack + "\\" VP64MENU_FILE,
	      f.empty() ? "" : f[0]);
	// A pack folder with a letter of the Western code page, read by an engine in UTF-8 and by one in the system code page.
	const std::wstring dir = U8::Wide(g_dir) + L"\\p\x00E4" L"ck";
	const std::string dirU8 = U8::FromWide(dir);
	CreateDirectoryW(dir.c_str(), NULL);
	WriteAll(dir + L"\\" L"VP64OptionsMenu.lua", kScreen);
	WriteAll(dir + L"\\" L"VP64OptionsMenu.xml", "<Context/>");
	WriteAll(dir + L"\\release-options.txt", ReadAll(U8::Wide(g_pack) + L"\\release-options.txt"));
	ProxyVp64Menu::PathForms(dirU8, &f);
	Check("path: a letter outside ASCII: UTF-8 first", !f.empty() && f[0] == dirU8 + "\\" VP64MENU_FILE);
	ProxyRtInt::OptionsBoot(dirU8, true, "the test's D33 session");
	const int cps[2] = {CP_UTF8, (int)GetACP()};
	for (int i = 0; i < 2; ++i)
	{
		Fresh("ok");
		Run(("T.cp = " + Num(cps[i])).c_str());
		Frames(200);
		const ProxyVp64Menu::Stats s = ProxyVp64Menu::GetStats();
		const long want = cps[i] == CP_UTF8 ? 1 : 2;   // the second form when the engine reads the system code page
		Check(i ? "path: an engine of the system code page is reached by the second form" : "path: an engine of UTF-8 by the first",
		      s.loads == want && s.attached == 1 && s.loud == 0 && Eval("T.screens") == "1", Num(s.loads) + " loads");
	}
	ProxyRtInt::OptionsBoot(g_pack, true, "the test's D33 session");
	Poll();
}

void TestDump()
{
	Fresh("ok");
	Frames(1);
	Run("function Esc(s) if s == nil then return '-' end return (tostring(s):gsub('\\\\', '\\\\\\\\'):gsub('\\n', '\\\\n'):gsub('\\t', '\\\\t')) end\n"
	    "function Dump(v) local out = {}\n"
	    "  for _, r in ipairs(v.GetList()) do\n"
	    "    local f = {}\n"
	    "    for _, k in ipairs{'key','section','title','kind','default','shipped','min','max','maxbytes','category','parent','depth',\n"
	    "                       'group','mp','changeable','help'} do f[#f + 1] = Esc(r[k]) end\n"
	    "    for _, c in ipairs(r.choices or {}) do f[#f + 1] = c.from; f[#f + 1] = c.to; f[#f + 1] = Esc(c.text); f[#f + 1] = Esc(c.full) end\n"
	    "    out[#out + 1] = table.concat(f, '\\t')\n"
	    "  end return table.concat(out, '\\n') .. '\\n' end");
	const std::string list = Eval("Dump(v)");
	Check("GetList answers", list.size() > 10000 && list.compare(0, 5, "ERROR") != 0, list.substr(0, 200));
	Is("GetList: the same every time", "Dump(v) == Dump(v)", "true");
	WriteAll(U8::Wide(g_dir + "\\list.tsv"), list);
	// ticket 6111: the presets, for the script; each value is one that Set would take from the menu
	const std::string presets = Eval("(function() local rec, out = {}, '' for _, r in ipairs(v.GetList()) do rec[r.key] = r end "
	    "for _, p in ipairs(v.GetPresets()) do out = out .. table.concat({'preset', p.id, Esc(p.name), Esc(p.text)}, '\\t') .. '\\n' "
	    "for k, n in pairs(p.values) do local r = rec[k] "
	    "if not r or not r.changeable or type(n) ~= 'number' or n < r.min or n > r.max then return 'ERROR ' .. k end "
	    "out = out .. table.concat({p.id, k, n}, '\\t') .. '\\n' end end return out end)()");
	Check("GetPresets answers with values the menu can set", presets.compare(0, 7, "preset\t") == 0, presets.substr(0, 200));
	WriteAll(U8::Wide(g_dir + "\\presets.tsv"), presets);
	const std::string ini = g_dir + "\\default.ini", tsv = g_dir + "\\schema.tsv";
	char exe[] = "t", a[] = "--write-options", b[] = "--write-options-schema";
	std::vector<char> i(ini.begin(), ini.end()), t(tsv.begin(), tsv.end());
	i.push_back(0);
	t.push_back(0);
	char* argv[] = {exe, a, &i[0], b, &t[0]};
	Check("the schema and the default file were written for the script", SrvWriteOptionsVerb(5, argv) == 0);
}

// The refusal leaves the file's bytes alone and gives a sentence.
void Refused(const char* name, const std::string& key, const std::string& value, const char* says)
{
	const std::string before = File();
	const std::string r = Set(key, value);
	Check((std::string("Set refuses ") + name + ", the file unchanged").c_str(),
	      r.compare(0, 6, "false|") == 0 && r.size() > 16 && r.find(says) != std::string::npos && File() == before, key + ": " + r);
}

bool StandInRefusal(const char* key, ProxyVp64Menu::Refused* out)
{
	if (strcmp(key, "ServerUnits") != 0) return false;
	out->value = 1;
	strcpy_s(out->why, sizeof(out->why), "The unit art of this game cannot be drawn by the patch.");
	strcpy_s(out->report, sizeof(out->report), "report-1.txt");
	return true;
}

#ifndef VP64_MENU_REAL_SOURCES
void TestSetAndState()
{
	Fresh("ok");
	Frames(1);
	const Rec* picture = FindCheck(Vp64Opt::kLiveRedraw, true);
	const Rec* match = FindCheck(0, false);
	const Rec* match2 = Find("HiddenEmbarks");
	if (match2) match = match2;
	Check("rows for the cases were found by the table's fields", picture && match);
	if (!picture || !match) return;
	const std::string pk = picture->key, mk = match->key;
	Is("GetState: no network game", "v.GetState().network", "false");
	Is("GetState: nothing waits, runs on an old value or was refused",
	   "next(v.GetState().waits) == nil and next(v.GetState().running) == nil and next(v.GetState().refused) == nil", "true");
	Is("GetState: nothing is without effect", "next(v.GetState().ineffect) == nil", "true");
	Is("GetState: a value for every row",
	   "(function() local s = v.GetState().values for _, r in ipairs(v.GetList()) do if s[r.key] == nil then return r.key end end return 'all' end)()",
	   "all");

	// one line of the file and nothing else; in force only after the poll
	std::string before = File();
	const int was = ValueOf(*picture), now = was ? 0 : 1;
	const std::string rev0 = Eval("v.GetRevision()");
	Check("Set: true", Set(pk, Num(now)) == "true");
	Check("Set: one line of the file changed", LinesChanged(before, File()) == 1, Num(LinesChanged(before, File())));
	Is("Set: the value in force is the old one until the file is read", "v.GetState().values['" + pk + "']", Num(was));
	Poll();
	Is("after the poll the value is the new one", "v.GetState().values['" + pk + "']", Num(now));
	Check("after the poll the revision is the next one", atoi(Eval("v.GetRevision()").c_str()) == atoi(rev0.c_str()) + 1 &&
	      Eval("v.GetState().revision") == Eval("v.GetRevision()"));
	before = File();
	Check("Set: the value the file has: true, nothing written", Set(pk, Num(now)) == "true" && File() == before);
	Check("Set back", Set(pk, Num(was)) == "true");
	Poll();
	Is("Set back: in force", "v.GetState().values['" + pk + "']", Num(was));

	// text
	const Vp64Opt::TextDef& t = Vp64Opt::TextDefinition((Vp64Opt::TextId)0);
	before = File();
	Check("text: set", Set(t.key, "'[T\\195\\164st; #1] '") == "true" && LinesChanged(before, File()) == 1);
	Poll();
	Is("text: in force", std::string("v.GetState().values.") + t.key + " == '[T\\195\\164st; #1] '", "true");
	Check("text: the empty text", Set(t.key, "''") == "true");
	Poll();
	Is("text: the empty text in force", std::string("v.GetState().values.") + t.key + " == ''", "true");
	Check("text: the default again", Set(t.key, std::string("'") + t.defaultValue + "'") == "true");
	Poll();
	Refused("a text with a double quote", t.key, "'a\"b'", "double quote");
	Refused("a text with a control character", t.key, "'a\\nb'", "control character");
	Refused("a text with a NUL", t.key, "'a\\0b'", "control character");
	Refused("a text of 65 bytes", t.key, "string.rep('x', 65)", "longer than 64");
	Refused("a number for a text option", t.key, "5", "takes a text");

	// numbers
	Refused("an unknown option", "NoSuchOption", "1", "no option");
	Refused("a key with a NUL", pk + "\\0x", "1", "no option");
	Refused("the empty key", "", "1", "no option");
	for (int i = 0; i < Vp64Opt::kCount; ++i)
		if (Vp64Opt::Definition((Vp64Opt::Id)i).testOnly) Refused("a test value", Vp64Opt::Definition((Vp64Opt::Id)i).key, "1", "no option");
	Refused("ServerRenderer", "ServerRenderer", "0", "installer");
	Refused("a text for a number", pk, "'1'", "whole number");
	Refused("true", pk, "true", "number or a text");
	Refused("nil", pk, "nil", "number or a text");
	Refused("1.5", pk, "1.5", "whole number");
	Refused("not a number", pk, "0/0", "whole number");
	Refused("infinity", pk, "1/0", "whole number");
	Refused("a value above the range", pk, "2", "from 0 to 1");
	Refused("a value below the range", pk, "-1", "from 0 to 1");
	for (size_t i = 0; i < g_list.size(); ++i)
		if (g_list[i].kind == ProxyVp64Menu::kChoice)
		{
			Refused("a choice one above its range", g_list[i].key, Num(g_list[i].maxValue + 1L), "must be from");
			Refused("a choice one below its range", g_list[i].key, Num(g_list[i].minValue - 1L), "must be from");
		}

	// the network game: locked by the table's field; no answer counts as one
	const int mwas = ValueOf(*match);
	for (int net = 1; net >= -1; net -= 2)
	{
		g_net = net;
		Refused(net > 0 ? "a locked option in a network game" : "a locked option when the game type is unknown", mk, Num(mwas ? 0 : 1),
		        "lock");
	}
	g_net = 1;
	Check("a picture-only option can be set in a network game", Set(pk, Num(now)) == "true" && Set(pk, Num(was)) == "true");
	Poll();
	Fresh("ok");
	g_net = -1;
	Frames(1);
	Is("GetState: an unknown game type counts as a network game", "v.GetState().network", "true");
	const long asked = ProxyVp64Menu::GetStats().networkAsked;
	Is("GetState again", "v.GetState().network", "true");
	Check("GetState asks the network question once a second", ProxyVp64Menu::GetStats().networkAsked == asked);
	g_net = 0;
	Check("Set asks anew", Set(mk, Num(mwas ? 0 : 1)) == "true" && ProxyVp64Menu::GetStats().networkAsked == asked + 1);
	Set(mk, Num(mwas));
	Poll();

	// a file that cannot be written
	SetFileAttributesW(U8::Wide(g_file).c_str(), FILE_ATTRIBUTE_READONLY);
	Refused("a read-only file", pk, Num(now), "options file was not changed");
	SetFileAttributesW(U8::Wide(g_file).c_str(), FILE_ATTRIBUTE_NORMAL);

	// a value the running game refused (a stand-in source)
	const Rec* units = Find("ServerUnits");
	if (units)
	{
		const int uwas = ValueOf(*units);
		Check("before the refusal the value can be set", Set("ServerUnits", "0") == "true");
		Poll();
		ProxyVp64Menu::SetRefusedForTest(StandInRefusal);
		Is("refused: value, why, report", "v.GetState().refused.ServerUnits.value .. '|' .. v.GetState().refused.ServerUnits.why .. '|' .. "
		   "v.GetState().refused.ServerUnits.report", "1|The unit art of this game cannot be drawn by the patch.|report-1.txt");
		Refused("the refused value, with the same sentence", "ServerUnits", "1", "The unit art of this game cannot be drawn by the patch.");
		Check("another value of that option can be set", Set("ServerUnits", "0") == "true");
		ProxyVp64Menu::SetRefusedForTest(NULL);
		Is("no source names a refusal: none is shown", "next(v.GetState().refused) == nil", "true");
		// the product's source (ProxyLive::RefusedInProcess), without a report and with a sentence longer than the record holds
		g_refusedId = units->id;
		g_refusedValue = 1;
		g_refusedWhy = "The server refused it." + std::string(600, 'x');
		Is("the product's source: value, the sentence cut, no report", "v.GetState().refused.ServerUnits.value .. '|' .. "
		   "#v.GetState().refused.ServerUnits.why .. '|' .. tostring(v.GetState().refused.ServerUnits.report)", "1|399|nil");
		g_refusedWhy = "The server refused it.";
		g_refusedReport = "report-2";
		Is("the product's source: the report", "v.GetState().refused.ServerUnits.report", "report-2");
		Refused("the value the product's source refused", "ServerUnits", "1", "The server refused it.");
		g_refusedId = -1;
		Is("off: ServerCombat by ServerUnits", "v.GetState().off.ServerCombat.why .. ' ' .. v.GetState().off.ServerCombat.by", "needs ServerUnits");
		Check("set back", Set("ServerUnits", Num(uwas)) == "true");
		Poll();
	}
	Is("off: a visual addition by its switch",
	   "(function() local s = v.GetState() for _, r in ipairs(v.GetList()) do if r.category == 'visual' then local o = s.off[r.key] "
	   "if not o or o.why ~= 'switch' or o.by ~= r.parent then return r.key end end end return 'all' end)()",
	   ValueOf(*Find("EnableVisualAdditions")) ? "not expected" : "all");

	// nothing but the options file in its folder
	int files = 0;
	WIN32_FIND_DATAW fd;
	HANDLE h = FindFirstFileW(U8::Wide(g_dir + "\\opt\\*").c_str(), &fd);
	if (h != INVALID_HANDLE_VALUE)
	{
		do
			files += (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) ? 0 : 1;
		while (FindNextFileW(h, &fd));
		FindClose(h);
	}
	Check("nothing but the options file is left in its folder", files == 1, Num(files));
}

void TestWaits()
{
	Fresh("ok");
	Frames(1);
	const Rec* d = FindCheck(Vp64Opt::kLiveNextLoad, true);
	const Rec* e = FindCheck(Vp64Opt::kLiveNextStart, true);
	Check("rows of group D and E were found", d && e);
	if (!d || !e) return;
	const std::string dk = d->key, ek = e->key;
	const int dw = ValueOf(*d), ew = ValueOf(*e);
	Set(dk, Num(!dw));
	Set(ek, Num(!ew));
	Poll();
	const std::string all = "(function() local s, n = v.GetState(), 0 for _ in pairs(s.waits) do n = n + 1 end for _ in pairs(s.running) do n = n + 1 end "
	                        "return n .. ' ' .. tostring(s.waits['" + dk + "']) .. ' ' .. tostring(s.running['" + dk + "']) .. ' ' .. "
	                        "tostring(s.waits['" + ek + "']) .. ' ' .. tostring(s.running['" + ek + "']) end)()";
	Is("waits and running: D the load, E the start, with the values the game still uses", all, "4 load " + Num(dw) + " start " + Num(ew));
	Is("waits: the values are the new ones", "v.GetState().values['" + dk + "'] .. ' ' .. v.GetState().values['" + ek + "']",
	   Num(!dw) + " " + Num(!ew));
	NewEnv();
	Frames(1);
	Is("a new environment (a load): only the group E entry is left", all, "2 nil nil start " + Num(ew));
	Set(dk, Num(dw));
	Set(ek, Num(ew));
	Poll();
	Is("set back: D waits for the next load, E no longer", all, "2 load " + Num(!dw) + " nil nil");
	NewEnv();
	Frames(1);
	Is("the next load: nothing waits", all, "0 nil nil nil nil");

	// an option of group D that the proxy's own step before a load owns: its answer counts, not the environment's
	g_loadId = d->id;
	g_loadValue = !dw;
	Is("the step before the load kept the other value: it waits", all, "2 load " + Num(!dw) + " nil nil");
	NewEnv();
	Frames(1);
	Is("also after a load that did not take it", all, "2 load " + Num(!dw) + " nil nil");
	g_loadValue = dw;
	Is("the step took it: nothing waits", all, "0 nil nil nil nil");
	g_loadId = -1;

	// an extra of group D that its category switch turns off: it acts with 0 from the next load
	const Rec* x = NULL;
	for (size_t i = 0; i < g_list.size(); ++i)
		if (g_list[i].live == Vp64Opt::kLiveNextLoad && g_list[i].category && strcmp(g_list[i].category, "bugfix") == 0 &&
		    ValueOf(g_list[i]) != 0)
			x = &g_list[i];
	if (x)
	{
		const std::string sw = g_list[x->parent].key, xk = x->key;
		Set(sw, "0");
		Poll();
		Is("a group D extra waits when its switch changes", "tostring(v.GetState().waits['" + xk + "']) .. ' ' .. tostring(v.GetState().running['" + xk + "'])",
		   "load " + Num(ValueOf(*x)));
		Set(sw, "1");
		Poll();
	}
	else
		printf("note: the table has no bugfix of group D that is on: that case has nothing to test\n");
}

// ticket 5834: what the reader says is handed on as it is, but not for a row that is in `off`
void TestIneffect()
{
	Fresh("ok");
	Frames(1);
	const Rec* r = Find("ServerCombat");
	Check("ServerCombat is in the list", r != NULL);
	if (!r) return;
	const std::string before = File(), rev = Eval("v.GetRevision()");
	const std::string all = "(function() local s = v.GetState().ineffect local n = 0 for _ in pairs(s) do n = n + 1 end local e = s.ServerCombat or {} "
	                        "return n .. '|' .. tostring(e.running) .. '|' .. tostring(e.ends) .. '|' .. tostring(e.why) end)()";
	g_idleId = r->id;
	const ProxyLive::Ineffect a = {0, ProxyLive::kEndsAtStart, "A sentence."}, b = {3, ProxyLive::kEndsItself, "Another one."};
	g_idle = a;
	Is("ineffect: until the next start", all, "1|0|start|A sentence.");
	g_idle = b;
	Is("ineffect: ends by itself", all, "1|3|itself|Another one.");
	Is("ineffect: the second number of GetRevision", "select(2, v.GetRevision())", "0");
	g_idleMark = 4000000000u;
	Is("ineffect: the whole of it", "string.format('%.0f', (select(2, v.GetRevision())))", "4000000000");
	Check("ineffect: the revision and the file stay", Eval("v.GetRevision()") == rev && File() == before);
	Check("the units off", Set("ServerUnits", "0") == "true");
	Poll();
	Is("ineffect: not beside off", "tostring(v.GetState().off.ServerCombat ~= nil) .. tostring(v.GetState().ineffect.ServerCombat)", "truenil");
	Check("the units on", Set("ServerUnits", "1") == "true");
	Poll();
	g_idleId = -1;
	Is("ineffect: gone with the state", "next(v.GetState().ineffect) == nil", "true");
	// a text option (ticket 5936): `running` is a string, also an empty one
	const std::string title = "(function() local s = v.GetState().ineffect local n = 0 for _ in pairs(s) do n = n + 1 end local e = s.WindowTitlePrefix or {} "
	                          "return n .. '|' .. type(e.running) .. '|' .. tostring(e.running) .. '|' .. tostring(e.ends) .. '|' .. tostring(e.why) end)()";
	g_idle = a;
	g_idleTitle = "7";
	Is("ineffect: a text option", title, "1|string|7|start|A sentence.");
	g_idleTitle = "";
	Is("ineffect: a text option, the text in use empty", title, "1|string||start|A sentence.");
	g_idleTitle = NULL;
	Is("ineffect: a text option: gone with the state", title, "0|nil|nil|nil|nil");
}

struct ThreadCall
{
	lua_State* s;
	std::string answer;
};
DWORD WINAPI OtherThread(void* p)
{
	ThreadCall* c = (ThreadCall*)p;
	c->answer = Eval("(function() local out = '' for _, f in ipairs{'GetList', 'GetRevision', 'GetState', 'Set', 'GetPresets'} do local a, b = v[f]('x', 1) "
	                 "out = out .. tostring(a) .. ':' .. tostring(b) .. ' ' end return out end)()");
	return 0;
}

void TestThread()
{
	Fresh("ok");
	Frames(1);
	ThreadCall c;
	c.s = L;
	HANDLE h = CreateThread(NULL, 0, OtherThread, &c, 0, NULL);   // this thread waits, so the state has one user
	WaitForSingleObject(h, INFINITE);
	CloseHandle(h);
	Check("another thread gets nil and \"not_ui_thread\" from every function", c.answer == "nil:not_ui_thread nil:not_ui_thread nil:not_ui_thread nil:not_ui_thread nil:not_ui_thread ",
	      c.answer);
	// memory failures inside the table's functions stay ordinary Lua errors (no crash, no leak under ASan)
	int failed = 0;
	for (long n = 0; n < 3000; n += 7)
	{
		lua_getglobal(L, "T");
		lua_getfield(L, -1, "vp64");
		lua_getfield(L, -1, n % 2 ? "GetList" : "GetState");
		g_allocFail = n;
		failed += lua_pcall(L, 0, 0, 0) != 0 ? 1 : 0;
		g_allocFail = -1;
		lua_settop(L, 0);
	}
	Check("a failed allocation in GetList or GetState is a Lua error", failed > 20, Num(failed));
}
#else
// ---------------------------------------------------------------------------------------------- ticket 5834, the real sources
const char kFight[] = "so the game plays every fight itself";

// GetState's whole `ineffect`: "<key> <running> <ends> <why>;" per entry, in the list's order.
std::string Idle()
{
	return Eval("(function() local s, out = v.GetState(), '' for _, r in ipairs(v.GetList()) do local e = s.ineffect[r.key] "
	            "if e then out = out .. r.key .. ' ' .. e.running .. ' ' .. e.ends .. ' ' .. e.why .. ';' end end return out end)()");
}

std::string g_bytes, g_numbers;   // the file and GetRevision's two numbers at the last look
std::string Numbers() { return Eval("table.concat({v.GetRevision()}, ' ')"); }
void Look()
{
	g_bytes = File();
	g_numbers = Numbers();
}

// One entry and no other, the screen told without a new revision, the file untouched, the chosen value kept.
void Says(const char* name, const char* key, const char* head, const char* part, int value)
{
	const std::string idle = Idle(), want = std::string(key) + " " + head + " ", now = Numbers();
	Check((std::string(name) + ": GetState names it, and nothing else").c_str(),
	      idle.compare(0, want.size(), want) == 0 && idle.find(part) != std::string::npos && idle.find(';') == idle.size() - 1, idle);
	Check((std::string(name) + ": a plain sentence").c_str(), idle.size() > want.size() + 30 && idle.size() < want.size() + 130 &&
	      idle[idle.size() - 2] == '.' && idle.find_first_of("_=[]0123456789", want.size()) == std::string::npos, idle);
	Check((std::string(name) + ": the second number says so, the revision stays").c_str(),
	      now != g_numbers && now.substr(0, now.find(' ')) == g_numbers.substr(0, g_numbers.find(' ')), g_numbers + " -> " + now);
	Check((std::string(name) + ": the file is not touched").c_str(), File() == g_bytes);
	Is((std::string(name) + ": the chosen value stays").c_str(), std::string("v.GetState().values.") + key, Num(value));
	Look();
}

void Nothing(const char* name)
{
	const std::string idle = Idle();
	Check((std::string(name) + ": nothing is said").c_str(), idle.empty(), idle);
}

void Give(const char* key, int value)
{
	Check((std::string(key) + " = " + Num(value) + " set").c_str(), Set(key, Num(value)) == "true");
	Poll();
	Look();
}

void TestFights()
{
	Give("FixHitlessCityStrike", 0);   // ticket 5936: it acts in the patch's fights alone and would be named beside ServerCombat
	AllParts();
	Fights(true);
	Check("the fights are taken", RS::Engaged());
	Nothing("the server plays the fights");
	Look();
	RS::HoldWatchdog(7, 22000, true);
	FightFrames(1);
	Check("one lost fight is let go", RS::CurrentState() == RS::kArmed);
	Nothing("one lost fight let go: the fights go on");
	RS::HoldWatchdog(8, 22000, true);
	FightFrames(1);
	Check("the second one disarms", RS::CurrentState() == RS::kDisarmed);
	Says("disarmed, fights lost", "ServerCombat", "0 start", kFight, 1);
	RS::Ask(2);   // a load
	RS::ServerDecision(VPTRIG_TAKEN_YES);
	FightFrames(600);
	Check("a load does not change it", Idle().find("ServerCombat 0 start") == 0, Idle());
	Give("ServerCombat", 0);
	Nothing("the player's 0 is in effect");
	Give("ServerCombat", 1);
	Check("1 again: still not before the next start", Idle().find("ServerCombat 0 start") == 0, Idle());
	Give("ServerUnits", 0);
	Nothing("with ServerUnits = 0 the row is in `off`");
	Give("ServerUnits", 1);

	Fights(true);
	Look();
	RS::HoldWatchdogBound(9, 30000, RS::kWdStalled, 30000);
	FightFrames(1);
	Says("disarmed, the queue stands", "ServerCombat", "0 start", "did not come to their end", 1);

	Fights(true);
	Look();
	g_partSilent[RS::kSound] = true;
	FightFrames(1);
	Says("disarmed, a part stopped", "ServerCombat", "0 start", "stopped working", 1);
	AllParts();

	Fights(false);
	Look();
	RS::ServerDecision(VPTRIG_TAKEN_REFUSED);
	Says("disarmed, not taken by the server", "ServerCombat", "0 start", "did not take over the fights", 1);

	for (int p = 0; p <= RS::kPartCount; ++p)   // each part refuses; then the bit
	{
		AllParts();
		Fights(true);
		Nothing("before");
		Look();
		if (p < RS::kPartCount) g_partRefuses[p] = true; else g_bitRefuses = true;
		Fights(false);
		Check("not armed", RS::CurrentState() == RS::kNotArmed);
		Says("not armed, refused", "ServerCombat", "0 start", "cannot work on this game", 1);
	}
	AllParts();
	Fights(true);
	Look();
	g_partSilent[RS::kEffect] = true;
	Fights(false);
	Nothing("while the parts are asked");
	FightFrames(400);
	Says("not armed, no answer", "ServerCombat", "0 start", "did not start in time", 1);
	AllParts();
	Fights(true);
	Nothing("the next start");
	Give("FixHitlessCityStrike", 1);
}

void TestOverlays()
{
	for (int o = 0; o < UiBridge::kOvlCount; ++o)
	{
		const char* key = o == UiBridge::kOvlArc ? "ServerArc" : "ServerPath";
		UiBridge::OverlayOwnerIn& in = g_ownerIn[o];
		memset(&in, 0, sizeof(in));
		in.events = 1;
		g_owner[o].Start(false);
		OverlayFrames(o, 10);
		Nothing("off, and the server not ready");
		Give(key, 1);
		OverlayFrames(o, 300);   // 4.8 s
		Nothing("switched on, the first seconds");
		OverlayFrames(o, 400);
		Says("switched on, the server not ready", key, "0 itself", "by itself as soon as it can", 1);
		in.ready = true;
		OverlayFrames(o, 1);
		Nothing("ready");
		Check("ready: the number changed", Numbers() != g_numbers);
		OverlayFrames(o, 20);
		Check("ready: the server draws it", g_owner[o].Server());
		Nothing("the server draws it");
		in.ready = false;
		OverlayFrames(o, 60);   // 1 s: the device made again
		Nothing("a short loss");
		in.ready = true;
		OverlayFrames(o, 10);
		Look();
		in.ready = false;
		OverlayFrames(o, 200);
		Says("the server lost it", key, "0 itself", "the game draws it", 1);
		Give(key, 0);
		OverlayFrames(o, 1);
		Nothing("the player's 0 is in effect");
		// a start with the option on whose pass never comes
		Give(key, 1);
		g_owner[o].Start(true);
		OverlayFrames(o, 500);
		Nothing("a start, the first seconds");
		Look();
		OverlayFrames(o, 200);
		Says("a start, the server not ready", key, "0 itself", "the game draws it", 1);
		in.ready = true;
		in.shown = 1;
		++in.events;
		OverlayFrames(o, 5);
		Nothing("ready while it is shown: an ordinary wait");
		in.shown = 0;
		++in.events;
		OverlayFrames(o, 20);
		Check("and taken", g_owner[o].Server());
		Give(key, 0);
		OverlayFrames(o, 20);
	}
}

void TestRefusedValues()
{
	Give("MaxFrameRate", 30);
	Nothing("a value taken");
	g_refuse = true;
	Check("MaxFrameRate = 60 set", Set("MaxFrameRate", "60") == "true");
	Look();
	Poll();
	const std::string idle = Idle();
	Check("a refused value: the one in use, until the next start", idle.find("MaxFrameRate 30 start The patch could not") == 0 &&
	      idle.find(';') == idle.size() - 1, idle);
	Is("a refused value: the chosen one stays", "v.GetState().values.MaxFrameRate", "60");
	Check("a refused value: the file is not touched, both numbers changed", File() == g_bytes && Numbers() != g_numbers);
	Give("ServerPath", 1);
	Check("another option changes: it stays", Idle() == idle, Idle());
	Give("ServerPath", 0);
	{
		const std::string was = Eval("select(2, v.GetRevision())");
		Give("MaxFrameRate", 30);
		Nothing("the value in use again");
		Check("the value in use again: the second number changed", Eval("select(2, v.GetRevision())") != was, was);
	}
	Give("MaxFrameRate", 60);
	Check("refused again", Idle() == idle, Idle());
	g_refuse = false;
	Give("MaxFrameRate", 0);
	Nothing("another value, taken");
	// an extra through its category switch
	g_refuse = true;
	Give("EnableBugfixes", 0);
	Check("an extra whose switch goes off and that cannot go off: its row is in `off`, so nothing is said here", Idle().find("FixSmoothWheel") == std::string::npos,
	      Idle());
	g_refuse = false;
	Give("EnableBugfixes", 1);
	Nothing("the switch on again");
	// the value the server refused is told by `refused` alone
	Give("ServerUnits", 0);
	Check("ServerUnits = 1 set", Set("ServerUnits", "1") == "true");
	Poll();
	ProxyLive::Refuse(Vp64Opt::kServerUnits, 1, "The server refused it.", "");
	Is("refused, before the file is back: not said twice", "tostring(v.GetState().ineffect.ServerUnits) .. v.GetState().refused.ServerUnits.value", "nil1");
	Poll();
	Nothing("refused, the file back");
	std::string w;   // the same value again, by hand: refused by the apply step itself, until the line is back
	Check("ServerUnits = 1 by hand", ProxyRtInt::LiveOptionsSet("ServerUnits", "1", &w), w);
	Poll();
	Is("refused again: not said twice", "v.GetState().values.ServerUnits .. tostring(v.GetState().ineffect.ServerUnits)", "1nil");
	Poll();
	Nothing("refused again, the file back");
}

// ---------------------------------------------------------------------------------------------- ticket 5936
void ByHand(const char* key, const char* value)   // what the menu itself does not set: a line changed in the file
{
	std::string w;
	Check((std::string(key) + " = " + value + " by hand").c_str(), ProxyRtInt::LiveOptionsSet(key, value, &w), w);
	Poll();
}

int Named()   // GetState's entries
{
	return atoi(Eval("(function() local n = 0 for _ in pairs(v.GetState().ineffect) do n = n + 1 end return n end)()").c_str());
}

bool Names(const std::string& key, const char* rest)
{
	const std::string idle = ";" + Idle();
	return idle.find(";" + key + " " + rest) != std::string::npos;
}

// A state that comes and goes by itself: named once, the number changes both ways, the player's 0 is in effect.
template <class T>
void ComesAndGoes(const char* key, T* state, T bad, const char* part)
{
	const T good = *state;
	Give(key, 1);
	Nothing((std::string(key) + ": it runs").c_str());
	Look();
	*state = bad;
	Says(key, key, "0 start", part, 1);
	Give(key, 0);
	Nothing((std::string(key) + ": the player's 0").c_str());
	Give(key, 1);
	Check((std::string(key) + ": 1 again: named again").c_str(), Names(key, "0 start"), Idle());
	Look();
	*state = good;
	Nothing((std::string(key) + ": the state gone").c_str());
	Check((std::string(key) + ": the state gone: the second number changed").c_str(), Numbers() != g_numbers, g_numbers);
}

void TestGivenUpFeatures()
{
	const char kStock[] = "The patch could not make this work";
	ComesAndGoes("FixSmoothWheel", &g_wheelRefused, true, kStock);   // the first of kGivenUpOptions: a mark that loses it fails here
	ComesAndGoes("FixMinimapUnexplored", &g_fog, ProxyMinimapFog::kRefused, kStock);
	Give("EnableVisualAdditions", 1);
	ComesAndGoes("WarSongsOnly", &g_warSongsGivenUp, true, kStock);
	Give("WarSongsOnly", 0);
	Give("EnableVisualAdditions", 0);
	ComesAndGoes("PlotYieldsOneCrossing", &g_sweepGivenUp, true, "each yield is fetched on its own");
	Give("PlotYieldsOneCrossing", 0);
	ComesAndGoes("ServerMinimap", &g_reader, ProxyMinimapFog::kRefused, "which part of the map is explored");
	Give("ServerMinimap", 0);
}

void TestHeld()
{
	Give("AiSkipVisualDrain", 1);
	Look();
	for (int net = 1; net >= -1; net -= 2)   // such a game runs; it could not be asked
	{
		g_net = net;
		ByHand("AiSkipVisualDrain", "2");
		Check("held: the value in use, not until the start alone, and nothing else",
		      Idle().find("AiSkipVisualDrain 1 itself This option does not change during a network") == 0 && Named() == 1, Idle());
		Is("held: the chosen value stays", "v.GetState().values.AiSkipVisualDrain", "2");
		const std::string was = Numbers();
		Give("ServerPath", 1);
		Check("held: it stays while another option changes in that game", Names("AiSkipVisualDrain", "1 itself") && Named() == 1, Idle());
		Give("ServerPath", 0);
		g_net = 0;
		Check("held: the game's end alone does not end it", Names("AiSkipVisualDrain", "1 itself"), Idle());
		Give("ServerPath", 1);
		Nothing("held: taken with the next change outside such a game");
		Check("held: the second number changed", Numbers() != was);
		Give("ServerPath", 0);
		Give("AiSkipVisualDrain", 1);
	}
	g_net = 1;
	ByHand("AiSkipVisualDrain", "0");
	Check("held: a 0 is said too", Names("AiSkipVisualDrain", "1 itself"), Idle());
	ByHand("AiSkipVisualDrain", "1");
	Nothing("held: the value in use again");
	ByHand("ServerPath", "1");
	Nothing("held: an option of the picture alone is not held");
	g_net = 0;
	Give("ServerPath", 0);
	Give("AiSkipVisualDrain", 0);
}

void TestTitle()
{
	const std::string entry = "(function() local e = v.GetState().ineffect.WindowTitlePrefix if not e then return 'none' end "
	                          "return e.running .. '|' .. e.ends .. '|' .. e.why end)()";
	Check("the title is set", Set("WindowTitlePrefix", "'Mine '") == "true");
	Poll();
	Is("title: taken: nothing", entry, "none");
	Look();
	g_refuseTitle = true;
	Check("another title is set", Set("WindowTitlePrefix", "'Other '") == "true");
	Poll();
	Is("title: refused: the text in use", entry, "Mine |start|The patch could not make this change in the running game.");
	Is("title: refused: the chosen text stays", "v.GetState().values.WindowTitlePrefix", "Other ");
	Check("title: refused: nothing else is named, the numbers changed", Named() == 1 && Numbers() != g_numbers, Num(Named()));
	Check("the title in use is set again", Set("WindowTitlePrefix", "'Mine '") == "true");
	Look();
	Poll();
	Is("title: the text in use again: nothing", entry, "none");
	g_refuseTitle = false;
	Check("the title is set back", Set("WindowTitlePrefix", "''") == "true");
	Poll();
	Is("title: empty: nothing", entry, "none");
}

void TestFightOptions()
{
	const char* const keys[] = {"QuickCombatAnimations", "AirAnimationMaxSeconds", "FixHitlessCityStrike", "AircraftDamageSmoke"};
	Give("EnableVisualAdditions", 1);
	for (int i = 0; i < 4; ++i) Give(keys[i], 1);
	Fights(true);
	Nothing("the patch plays the fights: its options act");
	Look();
	g_partRefuses[0] = true;
	Fights(false);
	for (int i = 0; i < 4; ++i)
		Check((std::string(keys[i]) + ": without the patch's fights").c_str(), Names(keys[i], "0 start This works only in fights that the patch plays"),
		      Idle());
	Check("the fights' options: ServerCombat's own reason, five in all, the numbers changed", Names("ServerCombat", "0 start A part of the patch") &&
	      Named() == 5 && Numbers() != g_numbers, Idle());
	Give("QuickCombatAnimations", 0);
	Check("the fights' options: the player's 0 is in effect", !Names("QuickCombatAnimations", "") && Named() == 4, Idle());
	Give("ServerCombat", 0);
	Nothing("the fights' options: ServerCombat = 0 is the player's choice, and no start would bring them");
	Give("ServerCombat", 1);
	AllParts();
	Fights(true);
	Nothing("the fights' options: the next start");
	for (int i = 0; i < 4; ++i) Give(keys[i], i == 2 ? 1 : 0);
	Give("EnableVisualAdditions", 0);
}

void TestNoPicture()
{
	const char* const drawn[] = {"ServerUnits", "ServerCombat", "ServerPath", "ServerArc", "ServerFarmFields", "ServerMinimap", "ServerCities",
	    "ServerLandmarks", "ModelStore", "TerrainFactor2Grid", "BakedTileCameraRadius", "RenderFrameJobs", "FixUnknownWonderBase",
	    "FixUnitPlacement", "FixAirBases", "FixPillageAtOnce", "FixFieldsOverRoads", "FixHitlessCityStrike", "VisibleAreaOutline",
	    "PerimeterGarrisons", "ShipsMoored", "AirInterceptPatrol", "AirRebaseFlight", "AircraftDamageSmoke", "WonderPlacement",
	    "QuickCombatAnimations", "AirAnimationMaxSeconds", "RoadLayout", "RoadJunction", "RoadJitter", "RoadClearance",
	    "RoadConnectionLook", "RailConnectionLook", "RoadConnectionAnyOwner"};
	const int n = sizeof(drawn) / sizeof(drawn[0]);
	const char* const others[] = {"WhiteFogMask", "WarSongsOnly", "FixSmoothWheel", "FixMinimapUnexplored", "HiddenEmbarks", "PlotYieldsOneCrossing"};
	Give("EnableVisualAdditions", 1);
	std::vector<std::string> was;
	for (int i = 0; i < n; ++i)
	{
		was.push_back(Eval(std::string("v.GetState().values.") + drawn[i]));
		Give(drawn[i], 1);
	}
	for (int i = 1; i < 6; ++i) Give(others[i], 1);
	Nothing("the server's picture, every option of it on");
	Look();
	g_picture = false;
	for (int i = 0; i < n; ++i)
		Check((std::string(drawn[i]) + ": no picture of the server").c_str(), Names(drawn[i], "0 start The patch's server cannot show its picture"), Idle());
	Check("no picture: ServerRenderer too, and no other row", Names("ServerRenderer", "0 start The patch's server") && Named() == n + 1, Idle());
	Is("no picture: a new row of [Renderer] must be named here or be known to work without it",
	   "(function() local s, out = v.GetState().ineffect, '' for _, r in ipairs(v.GetList()) do if r.section == 'Renderer' and not s[r.key] then "
	   "out = out .. r.key .. ';' end end return out end)()", "WhiteFogMask;");
	Check("no picture: the numbers changed, the file stays", Numbers() != g_numbers && File() == g_bytes);
	ByHand("ServerRenderer", "0");
	Nothing("ServerRenderer = 0 in the file: the next start would not bring it");
	ByHand("ServerRenderer", "1");
	Check("ServerRenderer = 1 again", Named() == n + 1, Num(Named()));
	g_picture = true;
	Nothing("the next start");
	for (int i = 0; i < n; ++i) Give(drawn[i], atoi(was[i].c_str()));
	Give("WarSongsOnly", 0);
	Give("HiddenEmbarks", 0);
	Give("PlotYieldsOneCrossing", 0);
	Give("EnableVisualAdditions", 0);
}
#endif
}  // namespace

int main(int argc, char** argv)
{
	bool expectFail = false;
	for (int i = 1; i < argc; ++i)
	{
		if (strcmp(argv[i], "-v") == 0) g_verbose = ProxyRtInt::g_verbose = true;
		else if (strcmp(argv[i], "--expect-fail") == 0) expectFail = true;
		else g_dir = argv[i];
	}
	if (g_dir.size() < 4 || g_dir[1] != ':')
	{
		printf("usage: vp64_menu_test.exe <scratch dir, absolute> [-v] [--expect-fail]\n");
		return 3;
	}
	g_pack = g_dir + "\\pack";
	g_file = g_dir + "\\opt\\VP64Options.ini";
	CreateDirectoryW(U8::Wide(g_dir + "\\opt").c_str(), NULL);
	SetEnvironmentVariableW(VP64OPT_ENV_VAR, U8::Wide(g_file).c_str());
	wchar_t path[1024];
	if (Vp64Opt::DefaultPath(path, 1024) != Vp64Opt::kPathEnv || U8::FromWide(path) != g_file)
	{
		printf("FAIL the options file is not the test's own: nothing was run (5198)\n");
		return 3;
	}
	DeleteFileW(path);
	WriteAll(U8::Wide(g_pack + "\\" VP64MENU_FILE ".lua"), kScreen);
	WriteAll(U8::Wide(g_pack + "\\" VP64MENU_FILE ".xml"), "<Context/>");

	L = lua_newstate(Alloc, NULL);
	luaL_openlibs(L);
	lua_register(L, "load_engine", LoadEngine);
	Run(kStandIn);

#ifdef VP64_MENU_REAL_SOURCES
	AllParts();
	Boot();
	Fresh("ok");
	Frames(1);
	Check("the screen has the table", Eval("type(v)") == "table");
	Nothing("a start");
	TestFights();
	TestOverlays();
	TestRefusedValues();
	ProxyLive::Test::Reset();   // the server's refusal of ServerUnits = 1 ends with the process
	Give("ServerUnits", 1);
	TestGivenUpFeatures();
	TestHeld();
	TestTitle();
	TestFightOptions();
	TestNoPicture();
#else
	TestNoPack();
	Boot();
	// the boot came late: the same, still unmarked environment is opened at the next look
	Frames(ProxyVp64Menu::kEveryFrames);
	Check("a boot that comes after the first frames is followed by the opening", ProxyVp64Menu::GetStats().attached == 1);
	TestModel();
	TestOpen();
	TestFailures();
	TestPathForms();
	TestDump();
	TestSetAndState();
	TestWaits();
	TestIneffect();
	TestThread();
#endif
	if (expectFail) Check("the deliberate failure", false);

	lua_close(L);
	printf("vp64_menu_test: %d/%d checks passed\n", g_passed, g_checks);
	return g_passed == g_checks ? 0 : 1;
}
