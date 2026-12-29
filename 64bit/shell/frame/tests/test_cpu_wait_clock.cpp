// tests/test_cpu_wait_clock.cpp - the ring sink's CPU-sync GPU wait across a standstill (ticket 5927).
// Single process, no GPU, no real time: ring_sink.cpp is compiled into this file and its wait (CpuWait, the loop of
// RingSink::end() in CPU-sync mode) is driven with a stand-in GPU (done at a set clock value, or never), a stand-in removed
// reason and a stand-in clock, so a minute or an hour of sleep passes in an instant. A standstill is a jump of the clock
// between two of the wait's reads with no running time: what a system sleep or a suspended process looks like from inside
// (QPC runs on during a sleep on Windows). The same file compiles against the wait before 5927 (wall time): that is the
// failing-first run (server/evidence/5927/).
// Build and run: shell/frame/tests/test_cpu_wait_clock.cmd <outdir> [asan]. Exit 0 = every check passed.
#ifndef _CRT_SECURE_NO_WARNINGS
#define _CRT_SECURE_NO_WARNINGS
#endif
#include "../ring_sink.cpp"
#include <stdio.h>
#include <string.h>

namespace {

int g_failures = 0;
#define CHECK(cond) do { if (!(cond)) { ++g_failures; printf("  line %d: CHECK failed: %s\n", __LINE__, #cond); fflush(stdout); } } while (0)

const int64_t kFreq = 10000000;  // ticks per second, as on Windows 10 and 11
const int64_t kMs = kFreq / 1000;
const int64_t kNever = INT64_MAX;

// The stand-in world of one wait
struct World
{
	int64_t now = 1234567;        // the clock
	int64_t stepTicks = kMs;      // one pass of the wait's loop: 1 ms (the real spin is microseconds; fewer passes here)
	int64_t sleepAt = kNever;     // the first clock read at or past this value finds the machine has slept sleepMs more
	int64_t sleepMs = 0;
	int sleeps = 0;               // how many more standstills (each sleepEveryMs after the last one)
	int64_t sleepEveryMs = 0;
	int64_t gpuDoneAt = kNever;   // the GPU answers S_OK from this clock value on
	HRESULT gpuAnswer = S_FALSE;  // before then (a failure code: the query fails)
	int64_t removedFrom = kNever; // the device's removed reason is DXGI_ERROR_DEVICE_RESET from this clock value on
	int reads = 0, looks = 0, removedReads = 0;
	char log[64][512];
	int lines = 0;
};
World* g_w = nullptr;

void LogLine(void*, const char* line)
{
	World& w = *g_w;
	if (w.lines < 64) strncpy(w.log[w.lines++], line, 511);
	printf("    log: %s\n", line);
}

bool Logged(const World& w, const char* part)
{
	for (int i = 0; i < w.lines; ++i)
		if (strstr(w.log[i], part)) return true;
	return false;
}

struct Case
{
	int64_t deadlineMs = 0;    // the frame's lockstep deadline from the wait's start (0: no lockstep wait for it)
	bool failAtOnce = false;
};

vpframe::CpuWaitResult Run(World& w, const Case& c, const char* what)
{
	printf("[ RUN  ] %s\n", what);
	g_w = &w;
	vpframe::ring::Logger log;
	log.fn = &LogLine;
	const int64_t f0 = w.now;
	const int64_t deadline = c.deadlineMs ? f0 + c.deadlineMs * kMs : 0;
	vpframe::CpuWaitResult r = vpframe::CpuWait(
		[&]() -> HRESULT { ++w.looks; return w.now >= w.gpuDoneAt ? S_OK : w.gpuAnswer; },
		[&]() -> HRESULT { ++w.removedReads; return w.now >= w.removedFrom ? DXGI_ERROR_DEVICE_RESET : S_OK; },
		[&]() -> int64_t {
			++w.reads;
			w.now += w.stepTicks;
			if (w.now >= w.sleepAt)
			{
				w.now += w.sleepMs * kMs;
				w.sleepAt = --w.sleeps > 0 ? w.now + w.sleepEveryMs * kMs : kNever;
			}
			return w.now;
		},
		f0, kFreq, deadline, 625, c.failAtOnce, log);
	printf("  end %d (0 done, 1 removed, 2 failed) after %.1f ms wall, %.1f ms counted of the limit %.1f ms, %u standstill(s), "
		"%d looks\n", r.end, (double)r.wallTicks / kMs, (double)r.countedTicks / kMs, (double)r.limitTicks / kMs, r.standstills,
		w.looks);
	return r;
}

void Done(const char* what, int before) { printf(g_failures == before ? "[  OK  ] %s\n" : "[ FAIL ] %s\n", what); fflush(stdout); }

double WallMs(const vpframe::CpuWaitResult& r) { return (double)r.wallTicks / kMs; }
double CountedMs(const vpframe::CpuWaitResult& r) { return (double)r.countedTicks / kMs; }

// ---- the wait as before, without a standstill (5167, 5235): unchanged ----

void no_lockstep_gpu_done()
{
	const char* t = "no_lockstep_gpu_done"; const int b = g_failures;
	World w; w.gpuDoneAt = w.now + 500 * kMs;
	Case c;
	const auto r = Run(w, c, t);
	CHECK(r.end == vpframe::kCpuWaitDone);
	CHECK(WallMs(r) >= 500.0 && WallMs(r) < 502.0);
	CHECK(!r.pastNoted && w.lines == 0);
	Done(t, b);
}

void no_lockstep_gpu_never_gives_up_at_2s()
{
	const char* t = "no_lockstep_gpu_never_gives_up_at_2s"; const int b = g_failures;
	World w;
	Case c;
	const auto r = Run(w, c, t);
	CHECK(r.end == vpframe::kCpuWaitFailed);
	CHECK(WallMs(r) > 2000.0 && WallMs(r) < 2002.0);
	CHECK(Logged(w, "ring sink: GPU wait for frame 625 failed (0x00000001) after 2001 ms"));
	Done(t, b);
}

void lockstep_slow_gpu_published_past_2s()
{
	const char* t = "lockstep_slow_gpu_published_past_2s"; const int b = g_failures;
	World w; w.gpuDoneAt = w.now + 2500 * kMs;
	Case c; c.deadlineMs = 30000;
	const auto r = Run(w, c, t);
	CHECK(r.end == vpframe::kCpuWaitDone);
	CHECK(r.pastNoted && Logged(w, "passed 2 s") && Logged(w, "GPU of frame 625 done after 2501 ms"));
	Done(t, b);
}

void lockstep_gpu_never_gives_up_at_the_deadline()
{
	const char* t = "lockstep_gpu_never_gives_up_at_the_deadline"; const int b = g_failures;
	World w;
	Case c; c.deadlineMs = 30000;
	const auto r = Run(w, c, t);
	CHECK(r.end == vpframe::kCpuWaitFailed);
	CHECK(WallMs(r) > 30000.0 && WallMs(r) < 30002.0);
	CHECK(Logged(w, "ring sink: GPU wait for frame 625 failed (0x00000001) after 30001 ms"));
	Done(t, b);
}

void removed_device_ends_within_100ms()
{
	const char* t = "removed_device_ends_within_100ms"; const int b = g_failures;
	World w; w.removedFrom = w.now + 300 * kMs;
	Case c; c.deadlineMs = 30000;
	const auto r = Run(w, c, t);
	CHECK(r.end == vpframe::kCpuWaitRemoved && r.removed == DXGI_ERROR_DEVICE_RESET);
	CHECK(WallMs(r) >= 300.0 && WallMs(r) <= 401.0);
	CHECK(Logged(w, "the device is removed (0x887A0007)"));
	Done(t, b);
}

void test_switch_fails_at_the_first_look()
{
	const char* t = "test_switch_fails_at_the_first_look"; const int b = g_failures;
	World w; w.gpuDoneAt = w.now;
	Case c; c.deadlineMs = 30000; c.failAtOnce = true;
	const auto r = Run(w, c, t);
	CHECK(r.end == vpframe::kCpuWaitFailed && w.looks == 0);
	CHECK(Logged(w, "failed (0x00000001) after 1 ms"));
	Done(t, b);
}

void failed_query_fails_at_once()
{
	const char* t = "failed_query_fails_at_once"; const int b = g_failures;
	World w; w.gpuAnswer = E_FAIL;
	Case c; c.deadlineMs = 30000;
	const auto r = Run(w, c, t);
	CHECK(r.end == vpframe::kCpuWaitFailed && w.looks == 1);
	CHECK(Logged(w, "failed (0x80004005) after 1 ms"));
	Done(t, b);
}

// ---- a standstill inside the wait (ticket 5927) ----

// The ticket's case: under exact lockstep, the machine sleeps for a minute inside the wait; the GPU finishes 50 ms after
// waking. Before 5927 the first look after waking found the deadline (publish + 30 s) passed: the frame was given up.
void lockstep_sleep_inside_the_wait_frame_kept()
{
	const char* t = "lockstep_sleep_inside_the_wait_frame_kept"; const int b = g_failures;
	World w; w.sleepAt = w.now + 300 * kMs; w.sleepMs = 60000; w.sleeps = 1;
	w.gpuDoneAt = w.now + (300 + 60000 + 50) * kMs;
	Case c; c.deadlineMs = 30000;
	const auto r = Run(w, c, t);
	CHECK(r.end == vpframe::kCpuWaitDone);
	CHECK(r.standstills == 1 && CountedMs(r) < 2000.0);
	CHECK(!Logged(w, "failed"));
	CHECK(Logged(w, "was not run for 60.0 s"));
	Done(t, b);
}

// Without lockstep (2 s limit): an hour's sleep inside the wait, the GPU done 100 ms after waking.
void sleep_inside_the_2s_wait_frame_kept()
{
	const char* t = "sleep_inside_the_2s_wait_frame_kept"; const int b = g_failures;
	World w; w.sleepAt = w.now + 300 * kMs; w.sleepMs = 3600000; w.sleeps = 1;
	w.gpuDoneAt = w.now + (300 + 3600000 + 100) * kMs;
	Case c;
	const auto r = Run(w, c, t);
	CHECK(r.end == vpframe::kCpuWaitDone);
	CHECK(r.standstills == 1);
	CHECK(!Logged(w, "failed"));
	Done(t, b);
}

// The case that ended a game before 5927: a slow GPU (VMware SVGA 3D class, K55) that needs 2.5 s for the frame after
// waking. Before, the frame was given up at the first look and every redraw got only 2 s (the deadline was past): the
// composite's no-frame rule then ended the game. Now the deadline is counted in running time and the frame is kept.
void lockstep_sleep_then_slow_gpu_frame_kept()
{
	const char* t = "lockstep_sleep_then_slow_gpu_frame_kept"; const int b = g_failures;
	World w; w.sleepAt = w.now + 1000 * kMs; w.sleepMs = 60000; w.sleeps = 1;
	w.gpuDoneAt = w.now + (1000 + 60000 + 2500) * kMs;
	Case c; c.deadlineMs = 30000;
	const auto r = Run(w, c, t);
	CHECK(r.end == vpframe::kCpuWaitDone);
	CHECK(r.standstills == 1 && r.pastNoted);
	CHECK(CountedMs(r) > 4400.0 && CountedMs(r) < 4600.0);   // 1 s + 1 s for the sleep + 2.5 s
	Done(t, b);
}

// A GPU that never finishes still gives the frame up: after the deadline in running time (the sleep counts 1 s).
void lockstep_sleep_gpu_never_gives_up_after_running_time()
{
	const char* t = "lockstep_sleep_gpu_never_gives_up_after_running_time"; const int b = g_failures;
	World w; w.sleepAt = w.now + 1000 * kMs; w.sleepMs = 3600000; w.sleeps = 1;
	Case c; c.deadlineMs = 30000;
	const auto r = Run(w, c, t);
	CHECK(r.end == vpframe::kCpuWaitFailed);
	CHECK(r.standstills == 1);
	CHECK(CountedMs(r) > 30000.0 && CountedMs(r) < 30002.0);
	CHECK(WallMs(r) > 3600000.0 + 29000.0 && WallMs(r) < 3600000.0 + 29005.0);
	CHECK(Logged(w, "ring sink: GPU wait for frame 625 failed (0x00000001) after 3629"));
	CHECK(Logged(w, "30001 ms of running time"));
	Done(t, b);
}

// The same without lockstep: 2 s of running time.
void sleep_gpu_never_gives_up_after_2s_running()
{
	const char* t = "sleep_gpu_never_gives_up_after_2s_running"; const int b = g_failures;
	World w; w.sleepAt = w.now + 300 * kMs; w.sleepMs = 3600000; w.sleeps = 1;
	Case c;
	const auto r = Run(w, c, t);
	CHECK(r.end == vpframe::kCpuWaitFailed);
	CHECK(CountedMs(r) > 2000.0 && CountedMs(r) < 2002.0);
	CHECK(WallMs(r) > 3600000.0 + 1000.0 && WallMs(r) < 3600000.0 + 1005.0);
	Done(t, b);
}

// Standstills back to back (every pass after the first 500 ms finds 10 s more on the clock: a debugger stepping, a VM
// paused and resumed over and over): each counts 1 s, so a GPU that never finishes is still given up after the limit in
// running time, at the latest after limit / 1 s standstills.
void repeated_standstills_still_bounded()
{
	const char* t = "repeated_standstills_still_bounded"; const int b = g_failures;
	World w; w.sleepAt = w.now + 500 * kMs; w.sleepMs = 10000; w.sleeps = 1000; w.sleepEveryMs = 0;
	Case c; c.deadlineMs = 30000;
	const auto r = Run(w, c, t);
	CHECK(r.end == vpframe::kCpuWaitFailed);
	CHECK(CountedMs(r) > 30000.0 && CountedMs(r) <= 31001.0);   // the last standstill's 1 s may pass the limit
	CHECK(r.standstills >= 29 && r.standstills <= 31);
	CHECK(WallMs(r) < 31 * 10001.0 + 1000.0);
	Done(t, b);
}

// A device removed while the machine slept (a driver reset on resume): found at the first look after waking (5235).
void removed_during_the_sleep_found_at_waking()
{
	const char* t = "removed_during_the_sleep_found_at_waking"; const int b = g_failures;
	World w; w.sleepAt = w.now + 300 * kMs; w.sleepMs = 60000; w.sleeps = 1; w.removedFrom = w.now + 1000 * kMs;
	Case c; c.deadlineMs = 30000;
	const auto r = Run(w, c, t);
	CHECK(r.end == vpframe::kCpuWaitRemoved);
	CHECK(WallMs(r) >= 60300.0 && WallMs(r) < 60302.0);
	Done(t, b);
}

// A frame whose deadline had passed before its wait began (a standstill between the publish and the wait, outside it):
// the 2 s limit, as before 5927 (not changed: research route-s-outer-bound.md 10.6).
void deadline_already_past_keeps_2s()
{
	const char* t = "deadline_already_past_keeps_2s"; const int b = g_failures;
	World w;
	Case c;
	c.deadlineMs = -5000;   // passed 5 s before the wait began
	const auto r = Run(w, c, t);
	CHECK(r.end == vpframe::kCpuWaitFailed && r.limitTicks == 2000 * kMs);
	Done(t, b);
}

}  // namespace

int main()
{
	no_lockstep_gpu_done();
	no_lockstep_gpu_never_gives_up_at_2s();
	lockstep_slow_gpu_published_past_2s();
	lockstep_gpu_never_gives_up_at_the_deadline();
	removed_device_ends_within_100ms();
	test_switch_fails_at_the_first_look();
	failed_query_fails_at_once();
	lockstep_sleep_inside_the_wait_frame_kept();
	sleep_inside_the_2s_wait_frame_kept();
	lockstep_sleep_then_slow_gpu_frame_kept();
	lockstep_sleep_gpu_never_gives_up_after_running_time();
	sleep_gpu_never_gives_up_after_2s_running();
	repeated_standstills_still_bounded();
	removed_during_the_sleep_found_at_waking();
	deadline_already_past_keeps_2s();
	printf("%d failure(s)\n", g_failures);
	return g_failures ? 1 : 0;
}
