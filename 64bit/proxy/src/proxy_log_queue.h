// proxy_log_queue.h - vpproxy.log's lines leave the calling thread (ticket 5785; research/03-dll-engine-boundary/
// proxy-design.md, "The log's writer thread"). Header only: proxy_rt.cpp compiles it, and the offline test
// (proxy/tests/log_queue) compiles it as it is.
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Written 2026-12-18 for this repository. Toolchain: clang-cl -m32, VC9 headers, C++03.
//
// Why: every line was one WriteFile on its caller's thread under one lock, the EXE's main thread included, so a disk
// that answers late held a frame (the server's log showed one write of 35.6 s, route-s-outer-bound.md 9.5). The server's
// and the compositor's logs have writer threads of their own (tickets 5054, 0898); this is the proxy's, for a process
// short of address space: a fixed ring of 64 KB, no heap, no allocation per line.
//
//   * EVERY line goes through the ring, so there is one order. While the writer thread runs, the caller only copies its
//     line and wakes it; without one (the boot, mode=off, after the stop) the caller writes the ring out itself before
//     it returns: the direct way, as before this ticket.
//   * The ring is full: ordinary lines are dropped until it is half empty, then ONE LOUD line says how many. The last
//     kReserve bytes are for LOUD lines only. A LOUD line is never dropped: without room its caller waits for the disk,
//     as every caller did before.
//   * `put` (a critical section) is held for the copy only, never across a write. The right to write out is `owner`, an
//     interlocked word (a thread id), not a lock, and `head` moves by compare-and-swap only. Every write goes to an
//     explicit place in the file (nothing else writes this file while the proxy has it open), so `owner` can be taken
//     from a thread that is dead or stays suspended: the taker writes the same piece to the same place again and goes on;
//     a holder that comes back writes the same bytes there, finds its compare-and-swap failed and leaves. It is never
//     taken from a thread that only waits for the disk. (The limit: a thread suspended alone between its look at `owner`
//     and its write, for kFrozenMs and 64 KB of further lines, then resumed, puts newer text at that old place: some
//     garbled log lines, nothing else.)
//   * The crash filter (Crash) and the process's end (Exit) use no lock at all: `tail` is published after the copy, so a
//     thread that froze or died inside a copy has published nothing. When the holder lives and its write does not end,
//     Crash gives up after kCrashGiveUpMs: the process must get to its exit (exe-crash.txt was written before).
//   * `look` (ticket 5954, may be NULL): what else the writer thread does for the proxy, every kLookMs: file looks that must
//     not hold the game (proxy_rt.cpp DiskLooks). Called with nothing held; it must not log. While one stands still the
//     lines wait in the ring: ordinary ones are dropped when it is full, a LOUD line's caller writes the ring out itself.
#ifndef PROXY_LOG_QUEUE_H
#define PROXY_LOG_QUEUE_H

#include <windows.h>
#include <stdio.h>
#include <string.h>

#include "proxy_thread_stop.h"

namespace ProxyLogQueue
{
const DWORD kRing = 64 * 1024;       // a power of two (head and tail run freely and wrap with the DWORD)
const DWORD kReserve = 16 * 1024;    // the part only LOUD lines may use
const DWORD kPiece = 4096;           // a longer text (the ini's problems) goes in pieces, cut at a line's end
const DWORD kFrozenMs = 2000;        // a holder of `owner` that stays suspended so long is taken to be frozen for good
const DWORD kCrashFrozenMs = 500;    // ... in the crash filter
const DWORD kCrashGiveUpMs = 3000;   // the crash filter's wait for a holder that lives
const DWORD kStuckMs = 1000;         // Exit: a write that ran so long when its thread was killed: a disk that stands still
const DWORD kSlowMs = 250;           // a write of the writer's at least this long gets a line
const DWORD kLookMs = 500;           // from the end of one `look` to the next
const DWORD kSlowLinesMax = 16;      // ... at most so many

// n bytes to the place `at` of the file; the bytes written
typedef DWORD (*WriteFn)(HANDLE file, LONGLONG at, const char* p, DWORD n);

struct Queue
{
	CRITICAL_SECTION put;        // the copy into the ring, the episode of drops and the counters
	HANDLE file;                 // the log; INVALID_HANDLE_VALUE: lines are discarded, as before
	HANDLE wake;                 // auto-reset: the ring was empty and has a line
	double (*now)();             // the log's clock
	WriteFn write;               // FileWrite; the tests put a slow disk here
	void (*look)();              // set before Start and left alone while the thread runs; NULL: none
	volatile LONG writerOn;      // the writer thread takes the lines
	volatile LONG owner;         // the thread that writes out (0: none)
	volatile LONG head;          // written up to here
	volatile LONG tail;          // published up to here
	// `owner` only
	LONGLONG base;               // the place in the file of the byte `head` is base + (DWORD)head
	volatile DWORD pieceTick;    // when the last write began
	// under `put`
	bool dropping;
	DWORD dropLines, dropBytes;
	double dropFirst, dropLast;
	DWORD lines, dropped, peak;
	// the writer's own
	DWORD slowWrites, slowestMs;
	DWORD slowLooks;
	ProxyThreadStop::Worker worker;
	char ring[kRing];
};

inline DWORD FileWrite(HANDLE file, LONGLONG at, const char* p, DWORD n)
{
	DWORD sum = 0;
	while (sum < n)
	{
		OVERLAPPED o;
		ZeroMemory(&o, sizeof(o));
		const LONGLONG to = at + sum;
		o.Offset = (DWORD)(to & 0xFFFFFFFF);
		o.OffsetHigh = (DWORD)(to >> 32);
		DWORD w = 0;
		if (!WriteFile(file, p + sum, n - sum, &w, &o) || !w) break;  // as before: a failed write is not repeated
		sum += w;
	}
	return sum;
}

// q is a global (zero at the start). Makes the lock; called under the loader lock (DLL_PROCESS_ATTACH).
inline void Init(Queue& q, double (*now)())
{
	InitializeCriticalSection(&q.put);
	q.file = INVALID_HANDLE_VALUE;
	q.now = now;
	q.write = &FileWrite;
	ProxyThreadStop::Init(q.worker);
}

// ------------------------------------------------------------------------------------------------ writing out
enum Holder
{
	kRuns,
	kSuspended,
	kDead
};

// What became of the thread that has `owner`. No heap, no loader call.
inline Holder Look(DWORD tid)
{
	const HANDLE t = OpenThread(THREAD_SUSPEND_RESUME | SYNCHRONIZE, FALSE, tid);
	if (!t) return kDead;
	Holder r = kRuns;
	if (WaitForSingleObject(t, 0) == WAIT_OBJECT_0)
		r = kDead;
	else
	{
		const DWORD n = SuspendThread(t);  // the count before this call
		if (n != (DWORD)-1)
		{
			ResumeThread(t);
			if (n > 0) r = kSuspended;
		}
	}
	CloseHandle(t);
	return r;
}

enum Got
{
	kGot,
	kMine,   // this thread has it already: a line logged from inside its own write (the outer call writes it out)
	kGaveUp
};

// Gets `owner`. A holder that runs is waited for, as the log's lock was before this ticket (giveUpMs: at most so long);
// it is taken from one that is dead, or suspended for frozenMs on end.
inline Got Acquire(Queue& q, DWORD frozenMs, DWORD giveUpMs)
{
	const LONG me = (LONG)GetCurrentThreadId();
	if (q.owner == me) return kMine;
	const DWORD t0 = GetTickCount();
	DWORD looked = t0, runs = t0;
	LONG last = 0;
	for (DWORD spin = 0;; ++spin)
	{
		const LONG holder = InterlockedCompareExchange(&q.owner, me, 0);
		if (holder == 0) return kGot;
		const DWORD t = GetTickCount();
		if (holder != last)
		{
			last = holder;
			runs = t;
		}
		if (t - looked >= 50)
		{
			looked = t;
			const Holder state = Look((DWORD)holder);
			if (state == kRuns) runs = t;
			if ((state == kDead || t - runs >= frozenMs) && InterlockedCompareExchange(&q.owner, me, holder) == holder)
				return kGot;
		}
		if (giveUpMs != INFINITE && t - t0 >= giveUpMs) return kGaveUp;
		Sleep(spin < 32 ? 0 : 1);
	}
}

inline void Release(Queue& q)
{
	InterlockedCompareExchange(&q.owner, 0, (LONG)GetCurrentThreadId());  // nothing when it was taken meanwhile
	if (q.tail != q.head && q.writerOn && q.wake) SetEvent(q.wake);
}

// The caller holds `owner`. Writes out until the ring is empty (or maxBytes are written).
inline void Drain(Queue& q, DWORD maxBytes, DWORD* written)
{
	const LONG me = (LONG)GetCurrentThreadId();
	DWORD sum = 0;
	for (;;)
	{
		const LONG h = q.head;
		const LONGLONG to = q.base + (DWORD)h;
		DWORD n = (DWORD)(q.tail - h);
		if (written) *written = sum;
		if (!n || sum >= maxBytes) return;
		const DWORD at = (DWORD)h & (kRing - 1);
		if (n > kRing - at) n = kRing - at;  // up to the ring's end; the rest in the next turn
		q.pieceTick = GetTickCount();
		if (q.owner != me) return;  // taken while this thread was frozen: the taker has written this piece
		const DWORD w = q.write(q.file, to, q.ring + at, n);
		if (InterlockedCompareExchange(&q.head, h + (LONG)n, h) != h) continue;
		if (q.owner == me)
		{
			if (w < n) q.base -= n - w;                                 // a write that failed leaves no hole
			if ((DWORD)h + n < (DWORD)h) q.base += 0x100000000LL;       // the count wrapped (a log of 4 GB)
		}
		sum += n;
	}
}

// The log's file, just opened and empty. Called while nothing is queued.
inline void SetFile(Queue& q, HANDLE file)
{
	q.base = -(LONGLONG)(DWORD)q.head;
	q.file = file;
}

// ------------------------------------------------------------------------------------------------ putting in
// `put` held and room checked. True: the ring was empty, so the writer must be woken. The full barriers of the two
// interlocked stores (tail here, head in Drain) make sure that either this sees the empty ring or Drain sees the line.
inline bool CopyIn(Queue& q, const char* p, DWORD n)
{
	const LONG t = q.tail;
	const DWORD at = (DWORD)t & (kRing - 1);
	const DWORD first = n < kRing - at ? n : kRing - at;
	memcpy(q.ring + at, p, first);
	if (n > first) memcpy(q.ring, p + first, n - first);
	InterlockedExchange(&q.tail, t + (LONG)n);
	const DWORD used = (DWORD)(q.tail - q.head);
	if (used > q.peak) q.peak = used;
	++q.lines;
	return q.head == t;
}

// `put` held, the ring at most half full: the one line about the lines dropped. Its time stamp is now; it stands where
// they are missing.
inline bool EndEpisode(Queue& q)
{
	char b[400];
	const int n = _snprintf_s(b, sizeof(b), _TRUNCATE,
	                          "[%10.6f] [%5u] LOUD: log: %lu lines (%lu bytes) dropped here, the first at %.6f, the last at "
	                          "%.6f: the queue (%lu KB) was full while the disk held its writer up; no caller waited (ticket "
	                          "5785)\n",
	                          q.now(), (unsigned)GetCurrentThreadId(), (unsigned long)q.dropLines, (unsigned long)q.dropBytes,
	                          q.dropFirst, q.dropLast, (unsigned long)(kRing / 1024));
	q.dropping = false;
	q.dropLines = q.dropBytes = 0;
	return n > 0 && CopyIn(q, b, (DWORD)n);
}

enum PutResult
{
	kPut,
	kDropped,
	kFull  // a line that must not be dropped found no room
};

inline PutResult Put(Queue& q, const char* p, DWORD n, bool must, bool* wake)
{
	PutResult r = kPut;
	EnterCriticalSection(&q.put);
	const DWORD used = (DWORD)(q.tail - q.head);
	if (q.dropping && used <= kRing / 2) *wake |= EndEpisode(q);
	const DWORD now = (DWORD)(q.tail - q.head);
	if (!must && (q.dropping || now + n > kRing - kReserve))
	{
		const double t = q.now();
		if (!q.dropping)
		{
			q.dropping = true;
			q.dropFirst = t;
		}
		q.dropLast = t;
		++q.dropLines;
		++q.dropped;
		q.dropBytes += n;
		r = kDropped;
	}
	else if (now + n > kRing)
		r = kFull;
	else
		*wake |= CopyIn(q, p, n);
	LeaveCriticalSection(&q.put);
	return r;
}

// The direct way: this thread writes out what is in the ring, and waits for the disk.
inline void WriteOut(Queue& q)
{
	if (Acquire(q, kFrozenMs, INFINITE) != kGot) return;
	Drain(q, 4 * kRing, NULL);
	Release(q);
}

inline void WriteOne(Queue& q, const char* p, DWORD n, bool must)
{
	const bool writer = q.writerOn != 0;
	bool wake = false;
	const DWORD t0 = GetTickCount();
	while (Put(q, p, n, must || !writer, &wake) == kFull)
	{
		if (q.owner == (LONG)GetCurrentThreadId()) return;  // logged from inside this thread's own write, no room
		if (writer && q.writerOn && GetTickCount() - t0 < kFrozenMs)
		{
			SetEvent(q.wake);
			Sleep(1);
		}
		else
			WriteOut(q);
	}
	if (writer && q.writerOn)  // looked at again after the put: a stop in between would leave the line to nobody
	{
		if (wake) SetEvent(q.wake);
		return;
	}
	WriteOut(q);
}

// One text (a line with its '\n', or the ini's problems: several lines). loud: never dropped.
inline void Write(Queue& q, const char* text, bool loud)
{
	if (q.file == INVALID_HANDLE_VALUE) return;
	size_t left = strlen(text);
	while (left > kPiece)
	{
		DWORD n = kPiece;
		while (n && text[n - 1] != '\n') --n;
		if (!n) n = kPiece;
		WriteOne(q, text, n, true);
		text += n;
		left -= n;
	}
	if (left) WriteOne(q, text, (DWORD)left, loud);
}

// What was put before this call is written out when it returns (a pending note about dropped lines too).
inline void Sync(Queue& q)
{
	if (q.file == INVALID_HANDLE_VALUE) return;
	if (Acquire(q, kFrozenMs, INFINITE) != kGot) return;
	Drain(q, 4 * kRing, NULL);
	if (q.dropping)
	{
		EnterCriticalSection(&q.put);
		if (q.dropping && (DWORD)(q.tail - q.head) <= kRing / 2) EndEpisode(q);
		LeaveCriticalSection(&q.put);
		Drain(q, 4 * kRing, NULL);
	}
	Release(q);
}

// ------------------------------------------------------------------------------------------------ the writer thread
inline DWORD WINAPI WriterProc(LPVOID arg)
{
	Queue& q = *static_cast<Queue*>(arg);
	DWORD looked = GetTickCount() - kLookMs;  // the first look at once
	for (;;)
	{
		const HANDLE h[2] = {q.worker.stop, q.wake};
		DWORD wait = 1000;
		if (q.look)
		{
			const DWORD since = GetTickCount() - looked;
			wait = since < kLookMs ? kLookMs - since : 0;
		}
		const bool stop = WaitForMultipleObjects(2, h, FALSE, wait) == WAIT_OBJECT_0;
		if (q.tail != q.head && Acquire(q, kFrozenMs, INFINITE) == kGot)
		{
			DWORD bytes = 0;
			const DWORD t0 = GetTickCount();
			Drain(q, 0xFFFFFFFF, &bytes);
			const DWORD ms = GetTickCount() - t0;
			Release(q);
			if (ms > q.slowestMs) q.slowestMs = ms;
			if (ms >= kSlowMs && ++q.slowWrites <= kSlowLinesMax)
			{
				char b[300];
				_snprintf_s(b, sizeof(b), _TRUNCATE,
				            "[%10.6f] [%5u] log writer: a write of %lu bytes took %lu ms (the disk's wait; no caller waited, the "
				            "EXE's main thread included; slow write %lu%s; ticket 5785)\n",
				            q.now(), (unsigned)GetCurrentThreadId(), (unsigned long)bytes, (unsigned long)ms,
				            (unsigned long)q.slowWrites, q.slowWrites == kSlowLinesMax ? ", the last one with a line" : "");
				Write(q, b, false);
			}
		}
		if (q.dropping)
		{
			bool wake = false;
			EnterCriticalSection(&q.put);
			if (q.dropping && (DWORD)(q.tail - q.head) <= kRing / 2) wake = EndEpisode(q);
			LeaveCriticalSection(&q.put);
			if (wake) SetEvent(q.wake);
		}
		if (!stop && q.look && GetTickCount() - looked >= kLookMs)
		{
			const DWORD t0 = GetTickCount();
			q.look();
			looked = GetTickCount();
			if (looked - t0 >= kSlowMs && ++q.slowLooks <= kSlowLinesMax)
			{
				char b[300];
				_snprintf_s(b, sizeof(b), _TRUNCATE,
				            "[%10.6f] [%5u] log writer: a look at the options file and luaexec.enabled took %lu ms (the disk's wait; "
				            "the game did not wait; slow look %lu%s; ticket 5954)\n",
				            q.now(), (unsigned)GetCurrentThreadId(), (unsigned long)(looked - t0), (unsigned long)q.slowLooks,
				            q.slowLooks == kSlowLinesMax ? ", the last one with a line" : "");
				WriteOut(q);  // the lines that waited meanwhile, first: a full ring would drop this one
				Write(q, b, false);
			}
		}
		if (stop) ProxyThreadStop::Leave(q.worker);  // what came after the last Drain: Stop writes it out
	}
}

// Not under the loader lock. False: no thread, every line stays direct.
inline bool Start(Queue& q)
{
	if (q.file == INVALID_HANDLE_VALUE || q.worker.thread) return false;
	SetLastError(0);
	if (!q.wake) q.wake = CreateEventW(NULL, FALSE, FALSE, NULL);
	if (!q.wake || !ProxyThreadStop::Start(q.worker, &WriterProc, &q)) return false;
	InterlockedExchange(&q.writerOn, 1);
	return true;
}

// Lines are direct from here on; the thread ends (proxy_thread_stop.h) and what is left is written out.
inline ProxyThreadStop::Result Stop(Queue& q, bool loaderLock, DWORD timeoutMs, ProxyThreadStop::LineFn log, DWORD* ms)
{
	InterlockedExchange(&q.writerOn, 0);
	const ProxyThreadStop::Result r = ProxyThreadStop::Stop(q.worker, loaderLock, timeoutMs, "log writer", log, ms);
	Sync(q);
	return r;
}

// ------------------------------------------------------------------------------------------------ crash and exit
// The crash filter's: what is in the ring, then its own line. No lock, no heap, no CRT. The line is not written when a
// living thread's write does not end within kCrashGiveUpMs (the disk stands still; exe-crash.txt has the line).
inline void Crash(Queue& q, const char* line, DWORD n)
{
	if (q.file == INVALID_HANDLE_VALUE) return;
	if (Acquire(q, kCrashFrozenMs, kCrashGiveUpMs) == kGaveUp) return;  // kMine: it faulted inside its own write: go on
	Drain(q, 4 * kRing, NULL);
	const LONGLONG at = q.base + (DWORD)q.head;
	DWORD w = 0;
	if (q.dropping)
	{
		static const char kNote[] = "LOUD: log: lines were dropped before this one: the queue was full (ticket 5785)\n";
		w = q.write(q.file, at, kNote, sizeof(kNote) - 1);
	}
	w += q.write(q.file, at + w, line, n);
	q.base += w;
	Release(q);
}

// DLL_PROCESS_DETACH at the process's end: the other threads are dead, whatever they held. Nothing is written when one
// of them was killed inside a write that had run for kStuckMs: this thread would wait for the same disk.
inline void Exit(Queue& q)
{
	InterlockedExchange(&q.writerOn, 0);
	const LONG me = (LONG)GetCurrentThreadId();
	if (q.file == INVALID_HANDLE_VALUE || q.tail == q.head) return;
	if (q.owner != 0 && q.owner != me && GetTickCount() - q.pieceTick >= kStuckMs) return;
	InterlockedExchange(&q.owner, me);
	Drain(q, 4 * kRing, NULL);
	Release(q);
}

// "N lines, N dropped, at most N of 64 KB in use, ..." for the log's end lines
inline void StatusText(const Queue& q, char* out, size_t cap)
{
	_snprintf_s(out, cap, _TRUNCATE,
	            "%lu lines, %lu dropped, at most %lu of %lu bytes in the queue, %lu slow writes (%lu ms or more), the slowest "
	            "%lu ms (ticket 5785)",
	            (unsigned long)q.lines, (unsigned long)q.dropped, (unsigned long)q.peak, (unsigned long)kRing,
	            (unsigned long)q.slowWrites, (unsigned long)kSlowMs, (unsigned long)q.slowestMs);
}
}  // namespace ProxyLogQueue

#endif  // PROXY_LOG_QUEUE_H
