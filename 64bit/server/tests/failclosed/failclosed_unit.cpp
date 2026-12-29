// failclosed_unit.cpp - ticket 6016: does the line that says why the server ended reach server.log when the window guard
// ends the process (srv_guard.cpp FailClosed)? Built and driven by test_failclosed.py.
//
// Real code: srv_guard.cpp and the log writer (render/srv_render_common.cpp), linked; SrvLog and GuardLogSink, cut out of
// srv_main.cpp into srvlog.gen.h. The end is the real one: CIVBG_GUARD=1, C5_GUARD_TEST_FAIL=veto-late, and a window. The
// window is invisible (WS_POPUP, never shown) and the driver starts this program on a hidden desktop.
//   failclosed_unit.exe <case> <server.log>       prints "T0 <unix ms>" right before the window
// SPDX-License-Identifier: GPL-3.0-or-later
#include "srv_guard.h"
#include "srv_render_common.h"
#include <windows.h>
#include <tlhelp32.h>
#include <share.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <set>
#include <string>

static FILE* s_pLog = NULL;
static CRITICAL_SECTION s_csLog;
static ULONGLONG s_start;
static double NowS() { return (GetTickCount64() - s_start) / 1000.0; }
#include "srvlog.gen.h"

static DWORD s_main;
static volatile LONG s_onWriter = 0;

static HWND Window()
{
	return CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, L"STATIC", L"6016 (invisible)", WS_POPUP, 0, 0, 8, 8, NULL, NULL,
	                       GetModuleHandleW(NULL), NULL);
}
static void T0()
{
	FILETIME ft;
	GetSystemTimeAsFileTime(&ft);
	const ULONGLONG t = ((ULONGLONG)ft.dwHighDateTime << 32) | ft.dwLowDateTime;
	char sz[64];
	const int n = sprintf_s(sz, "T0 %llu\n", t / 10000 - 11644473600000ull);
	DWORD w;
	WriteFile(GetStdHandle(STD_OUTPUT_HANDLE), sz, (DWORD)n, &w, NULL);
}
static DWORD WINAPI WindowThread(void*)
{
	Window();
	return 0;
}
// The writer's clock: called on its own thread, for the lines it writes itself
static double WriterNow()
{
	if(s_onWriter && GetCurrentThreadId() != s_main)
	{
		T0();
		Window();
	}
	return NowS();
}
static std::set<DWORD> Threads()
{
	std::set<DWORD> r;
	const HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0);
	THREADENTRY32 te;
	te.dwSize = sizeof(te);
	for(BOOL ok = Thread32First(snap, &te); ok; ok = Thread32Next(snap, &te))
		if(te.th32OwnerProcessID == GetCurrentProcessId())
			r.insert(te.th32ThreadID);
	CloseHandle(snap);
	return r;
}
static LONG WINAPI Filter(bool flushed)
{
	if(flushed)
		srvrender::LogFlushForCrash("6016 test");
	T0();
	Window();
	return EXCEPTION_EXECUTE_HANDLER;
}
static void Fault(bool flushed)
{
	__try
	{
		RaiseException(0xE0006016, 0, 0, NULL);
	}
	__except(Filter(flushed))
	{
	}
}

int main(int argc, char** argv)
{
	if(argc != 3)
		return 2;
	const std::string c = argv[1];
	SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX | SEM_NOOPENFILEERRORBOX);
	setvbuf(stdout, NULL, _IONBF, 0);
	s_main = GetCurrentThreadId();
	s_start = GetTickCount64();
	InitializeCriticalSection(&s_csLog);
	// watchdog: a window made while the guard is off, found by the guard's own thread once it is on (the section made first
	// keeps its "enabled")
	volatile LONG* shm = NULL;
	if(c == "watchdog")
	{
		char name[64];
		sprintf_s(name, "Local\\CivBgGuard_%lu", GetCurrentProcessId());
		const HANDLE map = CreateFileMappingA(INVALID_HANDLE_VALUE, NULL, PAGE_READWRITE, 0, 4096, name);
		shm = map ? (volatile LONG*)MapViewOfFile(map, FILE_MAP_ALL_ACCESS, 0, 0, 4096) : NULL;
		if(!shm)
			return 3;
		shm[0] = 0x31474243;
	}
	char why[768] = "";
	const int g = SrvGuardInstall(why, sizeof(why));
	if(g != SRV_GUARD_INSTALLED)
	{
		printf("GUARD %d %s\n", g, why);
		return 4;
	}
	s_pLog = _fsopen(argv[2], "w", _SH_DENYWR);
	if(!s_pLog)
		return 5;
	SrvGuardSetLogSink(GuardLogSink);
	srvrender::LogSetServerSink(s_pLog, &WriterNow);
	const std::set<DWORD> before = Threads();
	if(c != "nowriter" && !srvrender::LogWriterStart())
		return 6;
	SrvLog("first line");
	srvrender::LogSync(5000);
	if(c == "seh" || c == "crash")
		Fault(c == "crash");
	else if(c == "loader")   // as from a DllMain: the loader's lock is this thread's
	{
		typedef LONG(NTAPI * PFN)(ULONG, ULONG*, ULONG_PTR*);
		const PFN lock = (PFN)GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "LdrLockLoaderLock");
		ULONG_PTR cookie = 0;
		if(!lock || lock(0, NULL, &cookie) != 0)
			return 7;
		T0();
		Window();
	}
	else if(c == "stdout")   // the writer needs a lock that the failing thread holds
	{
		_lock_file(stdout);
		T0();
		Window();
	}
	else if(c == "held")   // the writer hangs, as on a dead disk
	{
		if(!srvrender::LogTestHoldWriter(CreateEventW(NULL, TRUE, FALSE, NULL)))
			return 8;
		T0();
		Window();
	}
	else if(c == "dead")   // the writer's thread is gone
	{
		int n = 0;
		for(DWORD t : Threads())
			if(!before.count(t))
			{
				const HANDLE h = OpenThread(THREAD_TERMINATE | SYNCHRONIZE, FALSE, t);
#pragma warning(suppress : 6258)
				n += h && TerminateThread(h, 0) && WaitForSingleObject(h, 5000) == WAIT_OBJECT_0;
			}
		if(n != 1)
			return 9;
		T0();
		Window();
	}
	else if(c == "own")   // the writer's own thread fails: ten lines too many make it write a line of its own
	{
		const HANDLE hold = CreateEventW(NULL, TRUE, FALSE, NULL);
		if(!srvrender::LogTestHoldWriter(hold))
			return 8;
		for(size_t i = 0; i < srvrender::kLogQueueLines + 10; ++i)
			srvrender::LogQueueServer("x\n", 2, false);
		s_onWriter = 1;
		SetEvent(hold);
		srvrender::LogTestHoldWriter(NULL);
		Sleep(10000);
	}
	else if(c == "watchdog")
	{
		Window();
		T0();
		shm[2] = 1;
		MSG m;
		for(const ULONGLONG t = GetTickCount64(); GetTickCount64() - t < 10000; Sleep(5))
			while(PeekMessageW(&m, NULL, 0, 0, PM_REMOVE))
				DispatchMessageW(&m);
	}
	else   // plain, busy, two, nowriter: a thread like any other
	{
		if(c == "busy")
			for(int i = 0; i < 3000; ++i)
				SrvLog("busy line %d of a server at work, as long as server.log's lines are on average, more or less", i);
		HANDLE t[2] = {CreateThread(NULL, 0, WindowThread, NULL, CREATE_SUSPENDED, NULL), CreateThread(NULL, 0, WindowThread, NULL, CREATE_SUSPENDED, NULL)};
		T0();
		ResumeThread(t[0]);
		if(c == "two")
			ResumeThread(t[1]);
		WaitForSingleObject(t[0], 20000);
	}
	printf("STILL HERE\n");
	fflush(stdout);
	TerminateProcess(GetCurrentProcess(), 0);
	return 0;
}
