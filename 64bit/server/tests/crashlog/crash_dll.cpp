// crash_dll.cpp - tickets 6028 and 6041: a crash planted in the built server once the DLL is loaded. A Lua probe
// (run_server.py --lua-probe) loads this library with package.loadlib. Arm*(): a new thread, unguarded as a service thread of
// remote mode is, waits spinning; Go(): that thread faults at once, and the calling thread stands still. Here(): the calling
// thread itself runs out of stack. C5T_GUARANTEE=<bytes>: the new thread asks for that much stack for its handlers itself.
// C5T_DEPTH=<file>: while the new thread crashes, another one writes how far down its stack was used, in bytes below the fault.
// Remote mode (test_stack_overflow.py) has no Lua probe: there this library is server.cfg's lua_dll. C5T_FILE=<file>: a thread of
// its own waits for that file, then C5T_WHO=service|main|worker (a service thread, the process's first thread, this thread)
// does C5T_WHAT=overflow|av|throw.
// SPDX-License-Identifier: GPL-3.0-or-later
#include <windows.h>
#include <intrin.h>
#include <tlhelp32.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static volatile LONG s_ready = 0, s_go = 0;
static volatile ULONG_PTR s_at = 0;

static ULONG Env(const char* name)
{
	char sz[32];
	return GetEnvironmentVariableA(name, sz, sizeof(sz)) ? strtoul(sz, NULL, 10) : 0;
}
// The committed part of a stack only grows downwards: its low end after the crash is how deep the handlers went
static DWORD WINAPI Depth(void*)
{
	char path[MAX_PATH];
	if(!GetEnvironmentVariableA("C5T_DEPTH", path, sizeof(path)))
		return 0;
	const HANDLE f = CreateFileA(path, GENERIC_WRITE, FILE_SHARE_READ, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
	ULONG_PTR low = s_at & ~(ULONG_PTR)4095;
	for(;;)
	{
		ULONG_PTR p = low;
		MEMORY_BASIC_INFORMATION m;
		while(VirtualQuery((void*)(p - 4096), &m, sizeof(m)) && m.State == MEM_COMMIT && !(m.Protect & PAGE_GUARD))
			p -= 4096;
		if(p != low)
		{
			char sz[64];
			DWORD w;
			WriteFile(f, sz, (DWORD)sprintf_s(sz, "%llu\n", (unsigned long long)(s_at - p)), &w, NULL);
			low = p;
		}
		YieldProcessor();
	}
}

static void WaitForGo()
{
	InterlockedExchange(&s_ready, 1);
	while(!s_go)
		_mm_pause();
}
static DWORD WINAPI Av(void*)
{
	volatile char here = 0;
	s_at = (ULONG_PTR)&here;
	CreateThread(NULL, 0, Depth, NULL, 0, NULL);
	WaitForGo();
	*(volatile int*)0x28 = 6028;
	return 0;
}
// Ticket 6034: the ends that the C runtime makes itself (no exception filter runs)
static DWORD WINAPI Abort(void*)
{
	WaitForGo();
	abort();
}
static DWORD WINAPI Invalid(void*)
{
	WaitForGo();
	char sz[2];
	const char* volatile none = NULL;
	strcpy_s(sz, sizeof(sz), none);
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
static DWORD WINAPI Pure(void*)
{
	WaitForGo();
	Derived d;
	return 0;
}
static DWORD WINAPI Throw(void*)
{
	WaitForGo();
	throw 6028;
}
// What this thread keeps for its handlers (0 as Windows starts it)
static ULONG Reserved()
{
	ULONG n = 0;
	return SetThreadStackGuarantee(&n) ? n : 0;
}
// Down to 64 KB above the end of the stack first, so that the overflow follows Go() at once
static __declspec(noinline) int Deep(ULONG_PTR low, int n)
{
	volatile char room[2048];
	room[0] = (char)n;
	if(!s_ready && (ULONG_PTR)&room[0] < low + 65536)
		WaitForGo();
	return Deep(low, n + 1) + room[0];
}
#pragma warning(suppress : 4717)
static DWORD WINAPI Stack(void*)
{
	ULONG n = Env("C5T_GUARANTEE");
	if(n && !SetThreadStackGuarantee(&n))
		ExitProcess(6041);
	ULONG_PTR low = 0, high = 0;
	GetCurrentThreadStackLimits(&low, &high);
	return (DWORD)Deep(low + Reserved(), 0);
}
static bool Is(const char* name, const char* value)
{
	char sz[32];
	return GetEnvironmentVariableA(name, sz, sizeof(sz)) && !strcmp(sz, value);
}
static void Crash()
{
	if(Is("C5T_WHAT", "av"))
		*(volatile int*)0x28 = 6041;
	if(Is("C5T_WHAT", "throw"))
		throw 6041;
	Deep(0, 0);
}
// Sends a waiting thread into Crash(), when its wait ends; with bEnd: ends a service thread
static bool Redirect(DWORD tid, bool service, bool end)
{
	struct BASIC { LONG status; char* teb; HANDLE ids[2]; ULONG_PTR rest[2]; } b;
	typedef LONG(NTAPI * PFN)(HANDLE, int, void*, ULONG, ULONG*);
	const PFN query = (PFN)GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "NtQueryInformationThread");
	const HANDLE h = OpenThread(THREAD_ALL_ACCESS, FALSE, tid);
	// A service thread is known by its 64 MB (TEB: StackBase at 0x08, DeallocationStack at 0x1478)
	if(!h || query(h, 0, &b, sizeof(b), NULL) || (service && *(ULONG_PTR*)(b.teb + 8) - *(ULONG_PTR*)(b.teb + 0x1478) != 64 * 1024 * 1024))
		return false;
	if(end)
		return TerminateThread(h, 0) != 0;
	CONTEXT c;
	c.ContextFlags = CONTEXT_CONTROL;
	SuspendThread(h);
	// Only a thread inside a system call's stub (the two bytes before are "syscall"): Crash() then stands in the stub's place, its
	// return address on top of the stack. With any other one the frames cannot be walked to the thread's first frame, whose
	// handler calls the exception filter, and Windows ends the process without a filter in every build.
	const bool stub = GetThreadContext(h, &c) && *(WORD*)(c.Rip - 2) == 0x050F;
	if(stub)
	{
		c.Rip = (ULONG_PTR)Crash;
		SetThreadContext(h, &c);
	}
	ResumeThread(h);
	return stub;
}
static DWORD WINAPI Remote(void*)
{
	char path[MAX_PATH];
	GetEnvironmentVariableA("C5T_FILE", path, sizeof(path));
	while(GetFileAttributesA(path) == INVALID_FILE_ATTRIBUTES)
		Sleep(20);
	s_ready = 1;
	if(Is("C5T_WHO", "worker"))
		Crash();
	// The first thread waits for all service threads without a limit: it is sent first, then they are ended
	const bool main = Is("C5T_WHO", "main");
	bool sent = false;
	for(int i = 0; i < 100; ++i, Sleep(20))
	{
		const HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0);
		THREADENTRY32 te;
		te.dwSize = sizeof(te);
		for(BOOL ok = Thread32First(snap, &te); ok; ok = Thread32Next(snap, &te))
		{
			if(te.th32OwnerProcessID != GetCurrentProcessId() || te.th32ThreadID == GetCurrentThreadId())
				continue;
			const bool done = Redirect(te.th32ThreadID, !main || sent, main && sent);
			sent |= done;
			if(done && !main)
				return 0;
			if(main && !sent)	// the first of the process's threads in the snapshot, and no other
				break;
		}
		CloseHandle(snap);
		if(sent)
			return 0;
	}
	ExitProcess(6041);	// no thread to send
}
BOOL WINAPI DllMain(HINSTANCE, DWORD why, LPVOID)
{
	if(why == DLL_PROCESS_ATTACH && GetEnvironmentVariableA("C5T_FILE", NULL, 0))
		CreateThread(NULL, 0, Remote, NULL, 0, NULL);
	return TRUE;
}
static int Arm(LPTHREAD_START_ROUTINE pfn)
{
	CreateThread(NULL, 0, pfn, NULL, 0, NULL);
	while(!s_ready)
		Sleep(1);
	return 0;
}
extern "C"
{
	__declspec(dllexport) int ArmAv(void*) { return Arm(Av); }
	__declspec(dllexport) int ArmThrow(void*) { return Arm(Throw); }
	__declspec(dllexport) int ArmAbort(void*) { return Arm(Abort); }
	__declspec(dllexport) int ArmInvalid(void*) { return Arm(Invalid); }
	__declspec(dllexport) int ArmPure(void*) { return Arm(Pure); }
	__declspec(dllexport) int ArmStack(void*) { return Arm(Stack); }
	__declspec(dllexport) int Here(void*)
	{
		s_ready = 1;
		return (int)Deep(0, 0);
	}
	__declspec(dllexport) int Go(void*)
	{
		InterlockedExchange(&s_go, 1);
		Sleep(INFINITE);
		return 0;
	}
}
