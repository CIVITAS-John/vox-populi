// window_dll.cpp - ticket 6016: the library that test_failclosed.py --bin names as server.cfg's lua_dll. It makes one invisible
// top-level window (WS_POPUP, never shown; hidden desktop) while server.exe loads it: with CIVBG_GUARD=1 and
// C5_GUARD_TEST_FAIL=veto-late the server's guard ends the process there, inside the loader. SPDX-License-Identifier: GPL-3.0-or-later
#include <windows.h>

BOOL WINAPI DllMain(HINSTANCE h, DWORD why, LPVOID)
{
	if(why == DLL_PROCESS_ATTACH)
		CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, L"STATIC", L"6016 (invisible)", WS_POPUP, 0, 0, 8, 8, NULL, NULL, h, NULL);
	return FALSE;   // never stays: a server that is still there says "LoadLibrary failed" and ends
}
