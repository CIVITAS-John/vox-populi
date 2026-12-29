// The product's IsExternalLuaEnabled with a clock the test turns (its 2 s would make 10,000 looks take 5.5 hours).
#include "hook.h"
#include <stdarg.h>
#include <stdio.h>
#include <string>
static void Log(const char*, ...) {}
DWORD g_tick = 100000;
static DWORD Tick() { return g_tick; }
#define VP_LUAEXEC_UNIT_TEST 1
#define GetFileAttributesW LateAttr
#define GetTickCount Tick
#include "proxy_luaexec.cpp"
#undef GetTickCount
bool LuaLook(const wchar_t* folder) { g_tick += 2000; return IsExternalLuaEnabled(folder); }
