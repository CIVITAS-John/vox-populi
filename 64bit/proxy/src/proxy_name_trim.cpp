// proxy_name_trim.cpp - see proxy_name_trim.h (ticket 5860). Hand-written. SPDX-License-Identifier: GPL-3.0-or-later
// No proxy runtime here: the unit test proxy/tests/name_trim compiles this file alone against stock Lua.
#if defined(_MSC_VER) && !defined(_CRT_SECURE_NO_WARNINGS)
#define _CRT_SECURE_NO_WARNINGS
#endif
#include "proxy_name_trim.h"
#include <stdio.h>
#include <string.h>
extern "C" {
#include <lua.h>
#include <lauxlib.h>
}

namespace
{
const char* const kRegistryKey = "VP64.NameTrim";   // the record in the VM's registry: the functions, what was cut

bool g_failSaid = false;

// Everything the functions use is a local or an upvalue, so no script can change it later. `record` is kept in the
// registry: record[name] is the function this chunk made for Network[name], record.cut the first cut in words.
// Returns the number of functions made now and the names that are missing.
const char kChunk[] =
"local record, network, type, select, byte, sub, pcall, print = ...\n"
"local function cut(s)\n"
"  local b = byte(s, 128)\n"
"  if b >= 128 and b < 192 then\n"                      // the first byte that has to go is inside a character
"    for i = 127, 125, -1 do\n"
"      b = byte(s, i)\n"
"      if b >= 192 then\n"                              // the byte the character starts with
"        if i + (b >= 240 and 4 or b >= 224 and 3 or 2) > 128 then return sub(s, 1, i - 1) end\n"
"        break\n"
"      elseif b < 128 then break end\n"
"    end\n"
"  end\n"
"  return sub(s, 1, 127)\n"
"end\n"
"local function cover(name, send)\n"
"  return function(...)\n"
"    if select('#', ...) >= 3 then\n"
"      local a, b, s = ...\n"
"      if type(s) == 'string' and #s > 127 then\n"
"        local t = cut(s)\n"
"        if not record.cut then\n"
"          record.cut = 'Network.' .. name .. ': a name of ' .. #s .. ' bytes was cut to ' .. #t\n"
"          pcall(print, 'VP64: ' .. record.cut .. ' bytes, the most the game can send')\n"
"        end\n"
"        return send(a, b, t, select(4, ...))\n"
"      end\n"
"    end\n"
"    return send(...)\n"
"  end\n"
"end\n"
"local made, missing = 0, ''\n"
"for i = 1, 3 do\n"
"  local name = i == 1 and 'SendLeagueEditName' or i == 2 and 'SendFoundReligion' or 'SendEnhanceReligion'\n"
"  local send = network[name]\n"
"  if type(send) ~= 'function' then missing = missing .. ' ' .. name\n"
"  elseif send ~= record[name] then\n"
"    local f = cover(name, send)\n"
"    record[name] = f\n"                                // the record first: a failure here leaves Network as it was
"    network[name] = f\n"
"    made = made + 1\n"
"  end\n"
"end\n"
"return made, missing\n";

struct Ctx
{
	int made;
	char missing[120];  // "" = none
	char cut[160];      // "" = nothing new
	const char* why;    // the step that could not be made, NULL = none
};

void RawField(lua_State* L, int table, const char* key)  // table: an absolute or pseudo index
{
	lua_pushstring(L, key);
	lua_rawget(L, table);
}

void Copy(char* out, size_t cap, const char* s)
{
	const size_t n = s ? strlen(s) : 0;
	const size_t k = n < cap ? n : cap - 1;
	if (k) memcpy(out, s, k);
	out[k] = 0;
}

// c->cut = the first cut, when no registration has logged it yet. Two values stay on the stack.
bool Untold(lua_State* L, int record, Ctx* c)
{
	RawField(L, record, "told");
	const bool told = !lua_isnil(L, -1);
	RawField(L, record, "cut");
	if (told || lua_type(L, -1) != LUA_TSTRING) return false;
	Copy(c->cut, sizeof(c->cut), lua_tostring(L, -1));
	return true;
}

int ReadBody(lua_State* L)
{
	Ctx* c = static_cast<Ctx*>(lua_touserdata(L, 1));
	RawField(L, LUA_REGISTRYINDEX, kRegistryKey);
	if (lua_istable(L, -1)) Untold(L, lua_gettop(L), c);
	return 0;
}

void CutLine(const Ctx& c, char* out, size_t cap)
{
	_snprintf(out, cap - 1, "LOUD: name trim: %s bytes before the send; the EXE would have written past its field (the first "
	          "one of this process)", c.cut);
	out[cap - 1] = 0;
}

// Under lua_cpcall: a Lua error may leave any line here, so plain data only.
int Body(lua_State* L)
{
	Ctx* c = static_cast<Ctx*>(lua_touserdata(L, 1));
	luaL_checkstack(L, 20, NULL);
	c->why = "the VM has no library table";
	RawField(L, LUA_REGISTRYINDEX, "_LOADED");
	if (!lua_istable(L, -1)) return 0;
	const int loaded = lua_gettop(L);
	RawField(L, loaded, "_G");
	if (!lua_istable(L, -1)) return 0;
	const int g = lua_gettop(L);
	c->why = "the game's table Network is not there";
	RawField(L, g, "Network");
	if (!lua_istable(L, -1)) return 0;
	const int network = lua_gettop(L);
	RawField(L, LUA_REGISTRYINDEX, kRegistryKey);
	if (!lua_istable(L, -1))
	{
		lua_pop(L, 1);
		lua_newtable(L);
		lua_pushstring(L, kRegistryKey);
		lua_pushvalue(L, -2);
		lua_rawset(L, LUA_REGISTRYINDEX);
	}
	const int record = lua_gettop(L);

	c->why = "a library function it needs is missing";
	RawField(L, loaded, "string");
	const int strings = lua_gettop(L);
	if (!lua_istable(L, strings)) return 0;
	c->why = "its Lua code did not compile";
	if (luaL_loadbuffer(L, kChunk, sizeof(kChunk) - 1, "=VP64 name trim") != 0) return 0;
	lua_newtable(L);      // an empty environment: else the registration thread's would stay alive with the functions
	lua_setfenv(L, -2);
	lua_pushvalue(L, record);
	lua_pushvalue(L, network);
	c->why = "a library function it needs is missing";
	static const char* const kFunctions[] = {"type", "select", "byte", "sub", "pcall", "print"};
	for (int i = 0; i < 6; ++i)
	{
		RawField(L, i == 2 || i == 3 ? strings : g, kFunctions[i]);
		if (i < 5 && !lua_isfunction(L, -1)) return 0;   // without print only the line in Lua.log is missing
	}
	c->why = "its Lua code raised an error";
	lua_call(L, 8, 2);
	c->why = NULL;
	c->made = (int)lua_tointeger(L, -2);
	Copy(c->missing, sizeof(c->missing), lua_tostring(L, -1));

	if (Untold(L, record, c))
	{
		lua_pushstring(L, "told");
		lua_pushboolean(L, 1);
		lua_rawset(L, record);
	}
	return 0;
}
}  // namespace

bool ProxyNameTrim::Install(lua_State* L, void (*log)(const char* line))
{
	if (!L) return false;
	Ctx c;
	memset(&c, 0, sizeof(c));
	char line[520];
	const int top = lua_gettop(L);
	const int rc = lua_cpcall(L, Body, &c);
	const bool ok = rc == 0 && !c.why && !c.missing[0];
	if (!ok && !g_failSaid)
	{
		g_failSaid = true;
		char err[200] = "";
		if (rc != 0 && lua_type(L, -1) == LUA_TSTRING) Copy(err, sizeof(err), lua_tostring(L, -1));
		_snprintf(line, sizeof(line) - 1, "LOUD: name trim: %s%s%s%s%s: a World Congress or religion name over 127 bytes may end the "
		          "game when it is sent", c.why ? c.why : c.missing[0] ? "Network has no" : "an error", c.missing,
		          err[0] ? " (" : "", err, err[0] ? ")" : "");
		line[sizeof(line) - 1] = 0;
		if (log) log(line);
	}
	lua_settop(L, top);
	if (c.made > 0)
	{
		_snprintf(line, sizeof(line) - 1, "name trim: %d of the game's 3 sends with a World Congress or religion name cut it to 127 "
		          "bytes from now on, in every Lua context", c.made);
		line[sizeof(line) - 1] = 0;
		if (log) log(line);
	}
	if (c.cut[0])
	{
		CutLine(c, line, sizeof(line));
		if (log) log(line);
	}
	return ok;
}

bool ProxyNameTrim::UntoldCut(lua_State* L, char* line, size_t cap)
{
	if (!L || !line || cap < 2) return false;
	Ctx c;
	memset(&c, 0, sizeof(c));
	const int top = lua_gettop(L);
	const int rc = lua_cpcall(L, ReadBody, &c);
	lua_settop(L, top);
	if (rc != 0 || !c.cut[0]) return false;
	CutLine(c, line, cap);
	return true;
}

void ProxyNameTrim::ResetForTest() { g_failSaid = false; }
