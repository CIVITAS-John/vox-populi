// watchdog.h - ticket 6034: ends the test's process after a limit, so that a hang cannot outlive the script that started it.
// The thread is made without the loader's part of its start: it runs even while the loader's lock is held.
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <windows.h>

static DWORD WINAPI WatchdogMain(void* ms)
{
	Sleep((DWORD)(ULONG_PTR)ms);
	TerminateProcess(GetCurrentProcess(), 6077);
	return 0;
}
static bool Watchdog(DWORD ms)
{
	typedef LONG(NTAPI * PFN)(HANDLE*, ACCESS_MASK, void*, HANDLE, void*, void*, ULONG, SIZE_T, SIZE_T, SIZE_T, void*);
	const PFN create = (PFN)GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "NtCreateThreadEx");
	HANDLE h = NULL;	// 0x2: no DllMain calls for it, 0x20: no loader start
	return create && create(&h, THREAD_ALL_ACCESS, NULL, GetCurrentProcess(), (void*)WatchdogMain, (void*)(ULONG_PTR)ms, 0x22, 0, 0, 0, NULL) >= 0;
}
