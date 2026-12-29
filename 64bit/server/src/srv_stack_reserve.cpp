// srv_stack_reserve.cpp - ticket 6041: every thread of the server keeps some stack for the crash report of a stack overflow.
//
// An unhandled exception's filter runs on the thread that faulted. After a stack overflow Windows leaves it about one page: the
// DLL's filter (crashes.log, minidump) and the server's own (server.log) faulted themselves, and the process ended without a word.
// SetThreadStackGuarantee keeps kReserve bytes back. A TLS callback of the EXE is the one place that every new thread of the process
// passes on itself, whoever makes it (the server, std::thread, the DLL, a driver); at the process's start it runs on the main thread.
// Every thread that runs the DLL has 16 MB or more (the EXE's own reserve is 16 MB): the reserve takes under 1 % of it.
// Measured need of the DLL's filter with dbghelp's writer: 40 KB are enough, 32 KB are not (server-host.md section 27).
// Not reached: threads that reserve less than kMinStack (vpipc's monitor thread, 64 KB), and those that skip the attach calls (THREAD_CREATE_FLAGS_SKIP_THREAD_ATTACH).
// SPDX-License-Identifier: GPL-3.0-or-later
#undef _WIN32_WINNT
#define _WIN32_WINNT 0x0602	// GetCurrentThreadStackLimits (Windows 8); the build says 0x0601
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

#ifndef SRV_STACK_RESERVE
#define SRV_STACK_RESERVE (128 * 1024)
#endif

namespace
{
const ULONG kReserve = SRV_STACK_RESERVE;
const ULONG_PTR kMinStack = 1024 * 1024;	// a stack of 64 KB has less than the reserve

void NTAPI OnThread(PVOID, DWORD reason, PVOID)
{
	if(reason != DLL_PROCESS_ATTACH && reason != DLL_THREAD_ATTACH)
		return;
	ULONG_PTR low = 0, high = 0;
	GetCurrentThreadStackLimits(&low, &high);
	ULONG n = kReserve;
	if(high - low >= kMinStack)
		SetThreadStackGuarantee(&n);	// never lowers a larger one; a failure leaves the thread as Windows made it
}
}  // namespace

// The callback's place in the TLS directory (.CRT$XLA .. XLZ), and the directory itself
#pragma comment(linker, "/INCLUDE:_tls_used")
#pragma comment(linker, "/INCLUDE:srv_stack_reserve_callback")
#pragma const_seg(".CRT$XLM")
extern "C" const PIMAGE_TLS_CALLBACK srv_stack_reserve_callback = OnThread;
#pragma const_seg()
