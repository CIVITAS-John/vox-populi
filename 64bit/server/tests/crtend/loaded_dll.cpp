// loaded_dll.cpp - ticket 6034: the built server's lua_dll in test_crtend.py. The thread that loads it ends the process inside
// DllMain, the loader's lock held. C5T_LOADED=abort|invalid|pure|hang (hang: stands still, for the watchdog's own check).
// SPDX-License-Identifier: GPL-3.0-or-later
#include "watchdog.h"
#include <stdlib.h>
#include <string.h>

struct Base
{
	Base() { Call(); }
	void Call();
	virtual void F() = 0;
};
struct Derived : Base
{
	void F() override {}
};
__declspec(noinline) void Base::Call() { F(); }

BOOL WINAPI DllMain(HINSTANCE, DWORD why, LPVOID)
{
	char what[16] = "";
	if(why != DLL_PROCESS_ATTACH || !GetEnvironmentVariableA("C5T_LOADED", what, sizeof(what)))
		return TRUE;
	if(!Watchdog(15000))
		TerminateProcess(GetCurrentProcess(), 6078);
	if(!strcmp(what, "abort"))
		abort();
	if(!strcmp(what, "invalid"))
	{
		char sz[2];
		const char* volatile none = NULL;
		strcpy_s(sz, sizeof(sz), none);
	}
	if(!strcmp(what, "pure"))
		Derived d;
	if(!strcmp(what, "hang"))
		Sleep(INFINITE);
	TerminateProcess(GetCurrentProcess(), 6034);	// still here
	return TRUE;
}
