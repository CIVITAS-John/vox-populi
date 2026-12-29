// proxy_core_wake.h - the EXE's game-core thread after a lost wake-up (ticket 5811, known-crash-causes.md K86). Hand-written.
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Why: the EXE's main thread asks its game-core thread for one ICvGame1::Update at a time: it sets "update pending" and
// resumes the thread; the thread runs one step, takes "pending" back, releases the game object, sets its own "suspend
// requested" byte and suspends itself (research/02-exe-internals/game-core-thread.md sections 1 and 7). A request that falls
// between the first and the last of these resumes a thread that is not suspended yet, which does nothing; the thread then
// suspends itself, and every later request returns at once because an update is pending. The world is drawn for ever and no
// turn goes on. The fault is the stock EXE's (the project's rule: EXE bugs eliminated).
//
// What: once per frame on the EXE's main thread (the UI bridge's frame hook) the watch asks the EXE's own
// ICvEngineUtility1::IsGameCoreExecuting ("an update is pending"). When the answer has been yes for kStuckMs of running
// game (each frame counts its time, at most kFrameMs of it, so at least five frames; a standstill of the main thread
// counts as one frame), with no Update begun or ended meanwhile and none running, it calls ResumeThread on the proxy's
// own handle of the game-core thread. ResumeThread returns the suspend count before the call:
//   0      the thread was not suspended: the call did nothing (Win32's contract); nothing is said; asked again after
//          another kStuckMs, without a limit (the thread may stand just before its own SuspendThread);
//   1 up   the wake-up was lost: the thread now runs the step for the request the EXE has already made; one LOUD line.
//
// Why a wake-up is never false: every request and every resume of the EXE is made by the main thread, as ours is, so none
// of them is under way while the watch runs; between two requests a pending update means that the thread has been resumed
// for it, so it is suspended only when that resume was lost (or by a foreign program, which the kStuckMs and the running
// Update rule out). The step then takes back exactly the request that was made: no Update more and none in another order,
// so nothing changes in a network game either. While the EXE holds the updates back (a leader's screen) the step skips the
// Update as it does for every request. The suspend byte is left as it is: the thread reads it only after it has set it
// itself. A suspend count above 1 goes down by one per attempt. A new game in the same process has a new thread: its
// first Update brings the new handle. One handle is held at most; the thread's id cannot be given out again while it is.
// Stop, at the start of the proxy's shutdown and at its unload, ends the watch for good.
//
// Nothing of the EXE is written and no address of it is used (D228): the interface method, and a handle that the proxy
// makes for itself on the game-core thread. Off, with one line, on an EXE build the patch does not know.
//
// The game's end (ticket 5937, section 8.4): the EXE's stop of the thread sets "stop requested" and then waits without a
// limit for the thread to end, so no frame comes and OnFrame cannot help. The thread can sleep through that stop in three
// ways (kWay in the .cpp). A second watch, a thread of the proxy, looks every kStuckMs at that one byte of the EXE's
// thread object (read only). When it has been set for two looks and the game-core thread still lives, the thread is
// resumed, once per look. This cannot start an Update whoever makes the call: with "stop requested" set, a thread that
// leaves SuspendThread goes to its exit. The object is found without an address, by the game-core thread itself: it is the
// value of one of its TLS slots, known by its thread id and handle. It is read through ReadProcessMemory: the EXE frees it
// only when the thread is past its last suspend, so a read that comes too late can do no harm. The watch outlives Stop (at
// the exit to the desktop the EXE's stop comes after the proxy's shutdown); it ends with the game-core thread, or in
// EndWatchDetach. Its thread takes no lock and writes no line, so an unload that has to leave it suspended (after 2 s) can
// wait for nothing that it holds; the LOUD line is written by the main thread, in Stop or EndWatchDetach.
//
// Toolchain: clang-cl -m32, VC9 headers, C++03. Win32 only; the engine's method and the clock come through Env (the tests
// give their own). Offline test: proxy/tests/core_wake/test_core_wake.py.
#pragma once
#include <windows.h>
#include <stddef.h>

namespace ProxyCoreWake
{
const DWORD kStuckMs = 250;  // how long a pending update must stand still before the thread is looked at
const DWORD kFrameMs = 50;   // what one frame counts at most
const LONG kSaidEach = 20;   // the first wake-ups each have a line; later ones every 100th

struct Env
{
	bool (*pending)();                        // an update is pending (false: no game, or it cannot be asked)
	DWORD (*now)();                           // GetTickCount
	void (*log)(const char* line, bool loud);  // one whole line
	const char* (*refuse)();                  // NULL: this EXE is known; else why the watch stays off (asked once)
	DWORD(WINAPI* resume)(HANDLE);            // ResumeThread
	bool (*busy)();                           // a crash is being recorded: the watch of the end stands still (may be NULL)
};
void SetEnv(const Env& e);  // the tests; the product sets its own in proxy_core_wake_rt.cpp

// The game-core thread, at the top of each outermost ICvGame1::Update and after it.
void OnUpdateBegin();
void OnUpdateEnd();
// The EXE's main thread, once per frame. Two loads, one virtual call and a compare while nothing is wrong.
void OnFrame();

// For the error report and the log: "game-core thread: ..." (any thread; reads only, asks the EXE nothing).
void StatusLine(char* out, size_t cap);
// Woken so far in this load of the proxy.
LONG Wakes();
// The proxy's shutdown or unload, for the watch of the frames (the watch of the end goes on): nothing is looked at or resumed after it; the handle closed; the closing line of the last
// game (said once; also said for the game before when a new game's thread begins, with the count also when it is 0).
void Stop(const char* why);
// DLL_PROCESS_DETACH under FreeLibrary, before the log closes: the watch of the end is out of the image's code after it.
void EndWatchDetach();
// While one lives (an error report is being written) the watch of the end stands still. A plain interlocked count: no lock,
// no memory. If the report itself crashes the count stays up and the watch stands still for good, which is the safe side.
struct ReportScope
{
	ReportScope();
	~ReportScope();
};
namespace Test
{
void Reset();  // the state of a fresh load
}
}  // namespace ProxyCoreWake
