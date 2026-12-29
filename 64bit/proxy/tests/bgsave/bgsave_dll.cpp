// bgsave_dll.cpp - the test DLL around proxy/src/proxy_bgsave.cpp (ticket 5641). Own code, GPL-3.0-or-later.
//
// proxy_bgsave.cpp writes import slots of an image (in the product: the EXE). It must live in another module than the
// image it hooks, as the proxy does, so that its own file and process calls go through its own imports: this DLL
// (/MT, its own C runtime) carries it, and bgsave_host.exe (the stand-in EXE, /MD: MSVCR90, zlib1.dll) loads it.
// ProxyRtInt::Log writes to stdout (the host's console, one line each, under a lock).
#include "proxy_bgsave.h"
#include <windows.h>
#include <stdarg.h>
#include <stdio.h>

namespace
{
CRITICAL_SECTION g_logLock;
struct LogInit
{
	LogInit() { InitializeCriticalSection(&g_logLock); }
} g_logInit;

// The slow drive (ticket 5765): kernel32's own call after a wait. Each of create, body piece and close waits once when
// armed; `each` waits at every body piece until disarmed. A body piece is a write of 4 KB or more (not the length words).
volatile LONG g_slowCreate = 0, g_slowPiece = 0, g_slowClose = 0, g_slowEach = 0;
HANDLE WINAPI SlowCreateW(LPCWSTR path, DWORD access, DWORD share, LPSECURITY_ATTRIBUTES sa, DWORD how, DWORD flags, HANDLE tmpl)
{
	Sleep((DWORD)InterlockedExchange(&g_slowCreate, 0));
	return CreateFileW(path, access, share, sa, how, flags, tmpl);
}
BOOL WINAPI SlowWrite(HANDLE file, LPCVOID data, DWORD count, LPDWORD written, LPOVERLAPPED ov)
{
	if (count >= 4096) Sleep((DWORD)(InterlockedExchange(&g_slowPiece, 0) + g_slowEach));
	return WriteFile(file, data, count, written, ov);
}
BOOL WINAPI SlowClose(HANDLE file)
{
	Sleep((DWORD)InterlockedExchange(&g_slowClose, 0));
	return CloseHandle(file);
}
}  // namespace

namespace ProxyRtInt
{
void Log(const char* fmt, ...)
{
	char line[2048];
	va_list ap;
	va_start(ap, fmt);
	_vsnprintf_s(line, sizeof(line), _TRUNCATE, fmt, ap);
	va_end(ap);
	EnterCriticalSection(&g_logLock);
	printf("log: %s\n", line);
	fflush(stdout);
	LeaveCriticalSection(&g_logLock);
}
}  // namespace ProxyRtInt

extern "C" {
__declspec(dllexport) int __cdecl BgT_Configure(const wchar_t* worker, const wchar_t* folder1, const wchar_t* folder2,
                                                int key, HMODULE image, char* line, int cap)
{
	ProxyBgSave::Test::SetKey(key);
	ProxyBgSave::Host h;
	h.worker = worker ? worker : L"";
	if (folder1 && *folder1) h.folders.push_back(folder1);
	if (folder2 && *folder2) h.folders.push_back(folder2);
	h.image = image;
	return ProxyBgSave::Configure(h, line, (size_t)cap) ? 1 : 0;
}
__declspec(dllexport) void __cdecl BgT_SetOption(int on)  // ticket 5645: [Performance] BackgroundAutosave
{
	ProxyBgSave::SetOption(on != 0);
}
__declspec(dllexport) void* __cdecl BgT_ScopeBegin(int active)
{
	return new ProxyBgSave::Scope(active != 0);
}
__declspec(dllexport) void __cdecl BgT_ScopeEnd(void* s)
{
	delete static_cast<ProxyBgSave::Scope*>(s);
}
__declspec(dllexport) int __cdecl BgT_WaitIdle(DWORD ms)
{
	return ProxyBgSave::Test::WaitIdle(ms) ? 1 : 0;
}
__declspec(dllexport) void __cdecl BgT_Uninstall(DWORD ms, char* line, int cap)
{
	// the real exports again: Uninstall gives the slots what the module holds as the original (a slow call left there made the
	// next Configure refuse, GAP 5765 2026-12-18)
	const HMODULE k = GetModuleHandleW(L"kernel32.dll");
	ProxyBgSave::Test::SetFileCalls(reinterpret_cast<void*>(GetProcAddress(k, "CreateFileW")),
	                                reinterpret_cast<void*>(GetProcAddress(k, "WriteFile")),
	                                reinterpret_cast<void*>(GetProcAddress(k, "CloseHandle")));
	ProxyBgSave::Uninstall(ms, line, (size_t)cap);
}
__declspec(dllexport) void __cdecl BgT_SetWaitMs(DWORD ms)
{
	ProxyBgSave::Test::SetWaitMs(ms);
}
// what: 0 create, 1 one body piece, 2 close, 3 every body piece (0 ms = disarm). After BgT_Configure.
__declspec(dllexport) void __cdecl BgT_Slow(int what, int ms)
{
	ProxyBgSave::Test::SetFileCalls(reinterpret_cast<void*>(&SlowCreateW), reinterpret_cast<void*>(&SlowWrite),
	                                reinterpret_cast<void*>(&SlowClose));
	volatile LONG* const at[4] = {&g_slowCreate, &g_slowPiece, &g_slowClose, &g_slowEach};
	if (what >= 0 && what < 4) InterlockedExchange(at[what], ms);
}
__declspec(dllexport) int __cdecl BgT_TooSlow(int us, int bytes, DWORD* limitMs)
{
	return ProxyBgSave::Test::WriteTooSlow((unsigned __int64)us, (unsigned __int64)bytes, limitMs) ? 1 : 0;
}
__declspec(dllexport) void __cdecl BgT_Counters(char* out, int cap)
{
	ProxyBgSave::Test::Counters c;
	ProxyBgSave::Test::Get(c);
	char last[300];
	ProxyBgSave::Test::LastOutcome(last, sizeof(last));
	_snprintf_s(out, (size_t)cap, _TRUNCATE,
	            "counters scopes=%ld stored=%ld published=%ld kept=%ld busy=%ld waits=%ld waitTimeouts=%ld cancelled=%ld "
	            "orphans=%ld childFails=%ld waitMsTotal=%ld waitMsMax=%ld lastJobMs=%ld lastChildMs=%ld slowStock=%ld "
	            "lastWriteMs=%ld maxWriteMs=%ld last=%s",
	            c.scopes, c.stored, c.published, c.kept, c.busy, c.waits, c.waitTimeouts, c.cancelled, c.orphansRemoved,
	            c.childFails, c.waitMsTotal, c.waitMsMax, c.lastJobMs, c.lastChildMs, c.slowStock,
	            c.lastWriteMs, c.maxWriteMs, last);
}
__declspec(dllexport) void __cdecl BgT_CountersLine(char* out, int cap)
{
	ProxyBgSave::CountersLine(out, (size_t)cap);
}
}
