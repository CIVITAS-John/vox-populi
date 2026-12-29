// proxy_name_trim.h - a World Congress or religion name over 127 bytes is cut before the game sends it (ticket 5860).
// Written 2026-12-20 for this repository. Hand-written. SPDX-License-Identifier: GPL-3.0-or-later
//
// The stock EXE's Network.SendLeagueEditName, SendFoundReligion and SendEnhanceReligion copy the name (argument 3) into a
// 128-byte field of a message on their stack without a bound: a name of 128 bytes or more ends the game on the sender's
// machine (known-crash-causes.md K88; upstream-dll-takes.md section 52).
//
// Install puts a Lua function in front of each of the three: a string of more than 127 bytes is cut to at most 127, on a
// whole UTF-8 character; every other call goes on with the same values and the same number of them, and results and errors
// come back as the game gave them. It writes the one real Network table of the EXE's Lua VM, which every context's own
// Network reads through, so contexts that exist already have it too. No EXE byte is written.
//
// The functions are Lua, not C, on purpose: the VM outlives this DLL (a mod change unloads the proxy and loads it again,
// proxy-design.md 38.3), so nothing in it may point into this image. They stay when the proxy goes: a name trim, no more.
#pragma once
#include <stddef.h>

struct lua_State;

namespace ProxyNameTrim
{
// L: any thread of the EXE's VM, on the thread that runs its Lua (the RegisterScriptLibraries hook: once at the boot and
// once per game left). True when all three functions are covered. A call after the first changes nothing and writes the
// LOUD line when a name was cut since (once; it holds lengths, never the name; the Lua side prints its own line to Lua.log
// at the cut). Raises no Lua error and leaves the stack as it was. A failure is one LOUD line; the game goes on as before.
bool Install(lua_State* L, void (*log)(const char* line));

// The shutdown step (proxy_lua.cpp ProxyLua_InertImage): the same LOUD line when a name was cut and no registration came
// after it, so that a player who exits to Windows has it too. Reads the record only. False: nothing to say.
bool UntoldCut(lua_State* L, char* line, size_t cap);

void ResetForTest();  // tests only: as at the DLL's load
}  // namespace ProxyNameTrim
