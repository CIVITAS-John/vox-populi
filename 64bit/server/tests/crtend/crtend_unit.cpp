// crtend_unit.cpp - ticket 6034: are server.log's queued lines written when the C runtime itself ends the process (abort, a pure
// virtual call, std::terminate, an invalid parameter)? Built and driven by test_crtend.py.
//
// Real code: the log writer (render/srv_render_common.cpp, included here so that a case can hold its lock); SrvLog and, when
// srv_main.cpp has them, the C runtime's handlers, cut into srvlog.gen.h; the runtime itself (/MD, as the server).
//   crtend_unit.exe <end> <writer> <server.log>        prints "T0 <unix ms>" right before the end,
//   "T1 <unix ms>" when the handler of srv_main.cpp is done
//   end     abort | pure | terminate | invalid
//   writer  plain    running            stall  held up for 500 ms, then goes on      held   held up for good
//           own      its own thread fails            qlock  the failing thread holds the queue's lock
//           loader   the failing thread holds the loader's lock                  none   not started
//           two      stall, and two threads end the process at the same time     again  the handler's own line fails in turn
//           late     held up for 500 ms from the moment the handler's own line is made
//           early    another thread holds the loader's lock for 500 ms while the writer starts; then as loader. Prints "READY 1" when
//                    the writer had written a line by the time CrtEndInstall came back
// SPDX-License-Identifier: GPL-3.0-or-later
#include "srv_render_common.cpp"
#include "watchdog.h"
#include <exception>
#include <share.h>
#include <signal.h>
#include <stdarg.h>
#include <stdlib.h>

static FILE* s_pLog = NULL;
static CRITICAL_SECTION s_csLog;
static ULONGLONG s_start;
static DWORD s_again = 0;	// SrvLog's clock ends the process on this thread
static DWORD s_late = 0;	// SrvLog's clock holds the writer up, once, on this thread
static DWORD WINAPI Release(void* h)
{
	Sleep(500);
	SetEvent((HANDLE)h);
	return 0;
}
static double NowS()
{
	if(s_again == GetCurrentThreadId())
		abort();
	if(s_late == GetCurrentThreadId())
	{
		s_late = 0;
		const HANDLE hold = CreateEventW(NULL, TRUE, FALSE, NULL);
		srvrender::LogTestHoldWriter(hold);
		CreateThread(NULL, 0, Release, hold, 0, NULL);
	}
	return (GetTickCount64() - s_start) / 1000.0;
}
static void Stamp(const char* name)
{
	FILETIME ft;
	GetSystemTimeAsFileTime(&ft);
	const ULONGLONG t = ((ULONGLONG)ft.dwHighDateTime << 32) | ft.dwLowDateTime;
	char sz[64];
	const int n = sprintf_s(sz, "%s %llu\n", name, t / 10000 - 11644473600000ull);
	DWORD w;
	WriteFile(GetStdHandle(STD_OUTPUT_HANDLE), sz, (DWORD)n, &w, NULL);
}
void Watson(const wchar_t* expr, const wchar_t* func, const wchar_t* file, unsigned int line, uintptr_t r)
{
	Stamp("T1");
	_invoke_watson(expr, func, file, line, r);
}
#define _invoke_watson Watson	// the handler's last call
#define CRT_HANDLERS 0
#include "srvlog.gen.h"	// SrvLog; with the handlers it sets CRT_HANDLERS to 1
#undef _invoke_watson
#if CRT_HANDLERS
static void __cdecl AbortTimed(int n)
{
	OnCrtAbort(n);
	Stamp("T1");
}
#endif

typedef LONG(NTAPI * PFN_LOCK)(ULONG, ULONG*, ULONG_PTR*);
typedef LONG(NTAPI * PFN_UNLOCK)(ULONG, ULONG_PTR);
static PFN_LOCK s_lock;
static PFN_UNLOCK s_unlock;
static DWORD WINAPI HoldLoader(void* held)
{
	ULONG_PTR cookie = 0;
	s_lock(0, NULL, &cookie);
	SetEvent((HANDLE)held);
	Sleep(500);
	s_unlock(0, cookie);
	return 0;
}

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

static std::string s_end;
static DWORD s_main;
static volatile LONG s_onWriter = 0;

static void End()
{
	char sz[64];
	DWORD w;
	Stamp("T0");
	if(s_end == "abort")
		abort();
	if(s_end == "terminate")
		std::terminate();
	if(s_end == "pure")
		Derived d;
	if(s_end == "invalid")
	{
		const char* volatile none = NULL;
		strcpy_s(sz, sizeof(sz), none);
	}
	WriteFile(GetStdHandle(STD_OUTPUT_HANDLE), "STILL HERE\n", 11, &w, NULL);
	TerminateProcess(GetCurrentProcess(), 0);
}
// The writer's clock: called on its own thread, for the lines it writes itself
static double WriterNow()
{
	if(s_onWriter && GetCurrentThreadId() != s_main)
		End();
	return NowS();
}
static DWORD WINAPI EndThread(void*)
{
	End();
	return 0;
}

int main(int argc, char** argv)
{
	if(argc != 4)
		return 2;
	if(!Watchdog(7000))	// less than the script's 8 s
		return 3000;
	s_end = argv[1];
	const std::string c = argv[2];
	SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX | SEM_NOOPENFILEERRORBOX);
	_set_abort_behavior(0, _WRITE_ABORT_MSG | _CALL_REPORTFAULT);	// as srv_main.cpp
	setvbuf(stdout, NULL, _IONBF, 0);
	s_main = GetCurrentThreadId();
	s_start = GetTickCount64();
	InitializeCriticalSection(&s_csLog);
	s_pLog = _fsopen(argv[3], "w", _SH_DENYWR);
	if(!s_pLog)
		return 5;
	srvrender::LogSetServerSink(s_pLog, &WriterNow);
	const HMODULE nt = GetModuleHandleW(L"ntdll.dll");
	s_lock = (PFN_LOCK)GetProcAddress(nt, "LdrLockLoaderLock");
	s_unlock = (PFN_UNLOCK)GetProcAddress(nt, "LdrUnlockLoaderLock");
	if(!s_lock || !s_unlock)
		return 7;
	if(c == "early")
	{
		const HANDLE held = CreateEventW(NULL, TRUE, FALSE, NULL);
		CreateThread(NULL, 0, HoldLoader, held, 0, NULL);
		WaitForSingleObject(held, INFINITE);
	}
	if(c != "none" && !srvrender::LogWriterStart())
		return 6;
	SrvLog("first line");	// the server's line after LogWriterStart, before CrtEndInstall
#if CRT_HANDLERS
	CrtEndInstall();
	if(signal(SIGABRT, AbortTimed) != OnCrtAbort)	// the same handler with a time stamp after it
		return 10;
#endif
	if(c == "early")
		printf("READY %d\n", srvrender::LogCounters().written > 0);
	else
		srvrender::LogSync(5000);
	const HANDLE hold = CreateEventW(NULL, TRUE, FALSE, NULL);
	if((c == "stall" || c == "two" || c == "held" || c == "own") && !srvrender::LogTestHoldWriter(hold))
		return 8;
	if(c == "own")	// ten lines too many make the writer write a line of its own
	{
		for(size_t i = 0; i < srvrender::kLogQueueLines + 10; ++i)
			srvrender::LogQueueServer("x\n", 2, false);
		s_onWriter = 1;
		SetEvent(hold);
		srvrender::LogTestHoldWriter(NULL);
		Sleep(10000);
		return 9;
	}
	for(int i = 0; i < 100; ++i)
		SrvLog("queued line %d", i);
	if(c == "stall" || c == "two")
		CreateThread(NULL, 0, Release, hold, 0, NULL);
	if(c == "two")
		CreateThread(NULL, 0, EndThread, NULL, 0, NULL);
	if(c == "again")
		s_again = GetCurrentThreadId();
	if(c == "late")
		s_late = GetCurrentThreadId();
	if(c == "qlock")
		AcquireSRWLockExclusive(&srvrender::s_qLock);
	if(c == "loader" || c == "early")
	{
		ULONG_PTR cookie = 0;
		if(s_lock(0, NULL, &cookie) != 0)
			return 7;
	}
	End();
	return 0;
}
