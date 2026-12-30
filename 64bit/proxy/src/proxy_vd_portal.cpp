// proxy_vd_portal.cpp - Vox Deorum: see proxy_vd_portal.h. Hand-written. SPDX-License-Identifier: GPL-3.0-or-later
#include "proxy_vd_portal.h"
#include <windows.h>
#include <objbase.h>
#include <shellapi.h>
#include <stdlib.h>
#include <string.h>
extern "C" {
#include <lua.h>
}

#pragma comment(lib, "shell32.lib")
#pragma comment(lib, "ole32.lib")

namespace ProxyRtInt
{
void Log(const char* fmt, ...);  // proxy_rt_internal.h, not included so the unit test can build this file alone
}

namespace
{
const wchar_t kPipe[] = L"\\\\.\\pipe\\vox-deorum-desktop-controller";
const DWORD kAnswerMs = 2000;
const DWORD kFinishMs = 2000;

HANDLE g_thread = NULL;       // the thread of the last click; the main thread's alone
volatile LONG g_ending = 0;   // 1 once the proxy shuts down: a click still waiting for VD gives up

// Whether anyone serves the pipe. Does not connect, so VD never notices the question.
bool IsServed()
{
	return WaitNamedPipeW(kPipe, 1) || GetLastError() == ERROR_SEM_TIMEOUT;
}

// Whether a click that started at this tick should stop waiting.
bool GiveUp(DWORD start)
{
	return g_ending || GetTickCount() - start >= kAnswerMs;
}

// Connects to the pipe, waiting for a free instance until the deadline. INVALID_HANDLE_VALUE when that fails.
HANDLE Connect(DWORD start)
{
	for (;;)
	{
		// The server learns who asks and cannot act as the player.
		HANDLE pipe = CreateFileW(kPipe, GENERIC_READ, 0, NULL, OPEN_EXISTING, SECURITY_SQOS_PRESENT | SECURITY_IDENTIFICATION,
		                          NULL);
		if (pipe != INVALID_HANDLE_VALUE || GetLastError() != ERROR_PIPE_BUSY) return pipe;
		if (GiveUp(start)) return INVALID_HANDLE_VALUE;
		WaitNamedPipeW(kPipe, 100);
	}
}

// Asks VD for the portal's address. false when it gives no valid one in time.
bool ReadUrl(char* url, DWORD cap)
{
	const DWORD start = GetTickCount();
	HANDLE pipe = Connect(start);
	if (pipe == INVALID_HANDLE_VALUE) return false;
	DWORD ready = 0, got = 0;
	while (PeekNamedPipe(pipe, NULL, 0, NULL, &ready, NULL) && ready == 0 && !GiveUp(start)) Sleep(20);
	// VD sends the address in one write, so it is here as a whole.
	const bool read = ready > 0 && ReadFile(pipe, url, cap - 1, &got, NULL);
	CloseHandle(pipe);
	url[read ? got : 0] = 0;
	return !g_ending && ProxyVdPortal::IsPortalUrl(url);
}

// The thread of one click. It holds a reference to this module, given as self, because the EXE can unload the DLL
// while the browser is still starting.
DWORD WINAPI OpenThread(LPVOID self)
{
	const HRESULT com = CoInitializeEx(NULL, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);  // browsers can need COM
	char url[64];
	if (!ReadUrl(url, sizeof(url)))
		ProxyRtInt::Log("portal: Vox Deorum gave no portal address, nothing is opened");
	else
	{
		const INT_PTR result = (INT_PTR)ShellExecuteA(NULL, "open", url, NULL, NULL, SW_SHOWNORMAL);
		ProxyRtInt::Log("portal: %s %s (ShellExecute %d)", result > 32 ? "opened" : "could not open", url, (int)result);
	}
	if (SUCCEEDED(com)) CoUninitialize();
	FreeLibraryAndExitThread((HMODULE)self, 0);
	return 0;
}

// Starts the thread of one click. true when it runs, or when the one of an earlier click still does.
bool Open()
{
	if (g_ending) return false;
	if (g_thread && WaitForSingleObject(g_thread, 0) == WAIT_TIMEOUT) return true;
	if (g_thread) CloseHandle(g_thread);
	g_thread = NULL;
	HMODULE self = NULL;
	if (GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS, (LPCWSTR)&OpenThread, &self))
		g_thread = CreateThread(NULL, 0, OpenThread, self, 0, NULL);
	if (g_thread) return true;
	ProxyRtInt::Log("portal: the thread that opens it could not start (error %lu)", GetLastError());
	if (self) FreeLibrary(self);
	return false;
}

// VoxDeorumPortal.IsRunning()
int LuaIsRunning(lua_State* L)
{
	lua_pushboolean(L, IsServed());
	return 1;
}

// VoxDeorumPortal.Open()
int LuaOpen(lua_State* L)
{
	lua_pushboolean(L, Open());
	return 1;
}
}  // namespace

bool ProxyVdPortal::IsPortalUrl(const char* text)
{
	static const char kHost[] = "http://127.0.0.1:";
	if (strncmp(text, kHost, sizeof(kHost) - 1) != 0) return false;
	const char* port = text + sizeof(kHost) - 1;
	const size_t digits = strspn(port, "0123456789");
	return digits >= 1 && digits <= 5 && port[digits] == 0 && atoi(port) >= 1 && atoi(port) <= 65535;
}

void ProxyVdPortal::Finish()
{
	InterlockedExchange(&g_ending, 1);
	if (!g_thread) return;
	if (WaitForSingleObject(g_thread, kFinishMs) == WAIT_TIMEOUT)
		ProxyRtInt::Log("portal: the browser is still starting; this module stays loaded until it has");
	CloseHandle(g_thread);
	g_thread = NULL;
}

void ProxyVdPortal::AddTable(lua_State* L)
{
	lua_createtable(L, 0, 2);
	lua_pushcfunction(L, LuaIsRunning);
	lua_setfield(L, -2, "IsRunning");
	lua_pushcfunction(L, LuaOpen);
	lua_setfield(L, -2, "Open");
	lua_setfield(L, LUA_GLOBALSINDEX, "VoxDeorumPortal");
}
