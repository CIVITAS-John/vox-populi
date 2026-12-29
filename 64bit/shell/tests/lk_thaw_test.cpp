// lk_thaw_test.cpp - a standstill between the composite's publish and the ring sink's GPU wait (ticket 5931).
// The product's code on both sides, no GPU, no real time: test_lk_thaw.py cuts the composite's LkWritePublish and LkExactWait
// out of shell_composite.cpp (lk_thaw_cut.inc) and the CPU-sync wait of RingSink::end() out of ring_sink.cpp
// (lk_thaw_end.inc); LockstepDeadline and CpuWait come from the whole ring_sink.cpp, compiled in (LK_THAW_RING_SINK, as
// test_cpu_wait_clock.cpp does, ticket 5927). Two threads take strict turns on one stand-in
// clock (1 ms a turn), so every run is the same. A standstill is a jump of that clock at a set point: both sides find it.
// The stand-in server follows srv_render_host.cpp: it draws F, waits for its GPU, draws F again when the sink gave it up
// (5167), and its busy watch (0922) says busy after 500 ms away from the render loop.
// Built and run by shell/tests/test_lk_thaw.py. Exit 0 = every check passed; the failed cases are named "[ FAIL ]".
#ifndef _CRT_SECURE_NO_WARNINGS
#define _CRT_SECURE_NO_WARNINGS
#endif
#include LK_THAW_RING_SINK
#include "../composite/lk_hung.h"
#include <stdio.h>
#include <stdarg.h>
#include <string.h>
#include <algorithm>
#include <functional>
#include <thread>
#include <mutex>
#include <condition_variable>

static int g_failures, g_caseFailures;
#define CHECK(cond) do { if (!(cond)) { ++g_caseFailures; printf("  line %d: CHECK failed: %s\n", __LINE__, #cond); fflush(stdout); } } while (0)

static const int64_t kFreq = 10000000, kMs = kFreq / 1000;
static const int kHungMs = 30000, kCapMs = 300000;

// ---- the stand-in clock and the turns ----
static int64_t g_now;              // the clock (ticks)
static int64_t g_stood;            // ticks of it that nobody ran
static int64_t Ran() { return g_now - g_stood; }   // the machine's running time
static void StandStill(int64_t ms) { g_now += ms * kMs; g_stood += ms * kMs; }

static std::mutex g_mx;
static std::condition_variable g_cv;
static int g_turn;                 // 0 the composite, 1 the server
static bool g_over;                // the case is over: the server leaves
struct Over {};                    // thrown on the server's thread to leave it
static void Give(int to)
{
	std::unique_lock<std::mutex> l(g_mx);
	g_turn = to;
	g_cv.notify_all();
	g_cv.wait(l, [&] { return g_turn == 1 - to || g_over; });
	if (g_over && to == 0) throw Over();
}

static char* g_section;            // the frame section (zero-filled)
static int64_t g_newest;           // the source's newest frame id

// ---- what the cut-out composite code needs ----
namespace comp
{
static LARGE_INTEGER g_freq;
static struct { int lockstepExact, hungMs, busyCapMs; uint32_t boundUs; } g_cfg;
static void* g_fs;
static HANDLE g_fsCam;
struct LkPub { int64_t f, qpc; };
static LkPub g_lkPubTab[256];
static int64_t g_lkUvQpc, g_lkUvDeadline;
struct StandInSource { int64_t newest() { return g_newest; } };
static StandInSource g_source, *g_src = &g_source;
enum { LKX_READY = lkhung::READY, LKX_DEAD = lkhung::DEAD };
static int64_t g_lkxBusyWaits, g_lkxFreezes, g_lkxOldHb;
static int g_lkxFreezeLogs, g_lkxOldHbLogs;
static uint32_t g_lkxDeadLogged = ~0u, g_lkxProcPid = 1;
static int g_qpcReads;             // the added cost of a normal frame would show here
static int g_deadlineLines;

static int64_t Qpc() { ++g_qpcReads; return g_now; }
static double QpcToMs(int64_t d) { return (double)d * 1000.0 / (double)kFreq; }
static void Log(const char* fmt, ...)
{
	char b[600];
	va_list a; va_start(a, fmt); vsnprintf(b, sizeof(b), fmt, a); va_end(a);
	if (strstr(b, "ticket 5931")) ++g_deadlineLines;
	printf("    composite: %s\n", b);
}
static bool LkxServerDead(uint32_t, int64_t& hb, const char*& why) { hb = VPFRAME_SERVER(g_fs)->heartbeatQpc; why = ""; return false; }
// The wait's sleep: the clock goes on by 1 ms and the server has its turn
static std::function<void()> g_afterMove;   // once, when the deadline in the block has just been moved, before the server's turn
static int64_t g_published;                 // the deadline as published
static DWORD StandInWait()
{
	if (g_afterMove && VPFRAME_PUBLISH(g_fs)->deadlineQpc != g_published) { auto f = g_afterMove; g_afterMove = nullptr; f(); }
	g_now += kMs;
	Give(1);
	return WAIT_TIMEOUT;
}

#define SetEvent(h) ((void)(h))
#define SetWaitableTimer(...) TRUE
#define WaitForMultipleObjects(...) StandInWait()
#include "lk_thaw_cut.inc"
#undef SetEvent
#undef SetWaitableTimer
#undef WaitForMultipleObjects
}  // namespace comp

// ---- the stand-in server ----
struct Case
{
	int64_t drawMs = 5;            // the scene's draw before the GPU wait
	int64_t gpuMs = 10;            // the GPU's time for one frame, in running time (-1: never finishes)
	int64_t frozenFromMs = -1;     // from this running time on the server runs no more (-1: never)
	int64_t insertMs = 10;         // the EXE's time from the publish to the insertion
	std::function<void()> atPublish;     // right after the publish
	std::function<void(int64_t)> inWait; // each turn of the exact wait, with the running ms since the publish
	std::function<void()> afterMove;     // once: between the composite's store of a new deadline and the server's next turn
	int betweenReadsOfWait = 0;          // the sink's n-th GPU wait: a minute's standstill between end()'s two first reads (the
	                                     // clock and the deadline, in either order), and the composite's turn before the second
};
struct Result
{
	int verdict;
	double ranMs, ranInWaitMs;     // running time from the publish / the wait's start to the verdict
	int64_t firstDeadline, lastDeadline;
	int givenUp;                   // redraws the sink gave up
	bool blockSame;                // the publish block is byte for byte the one published
	int qpcReads;
};

static int64_t g_ran0;
static int g_givenUp;
static const Case* g_c;

static void ServerLog(void*, const char* line) { printf("    server: %s\n", line); }

struct Watch   // the render loop's tick and the busy watch
{
	int64_t tick = 0, sample = 0;
	void Tick() { VPFrameServer* s = VPFRAME_SERVER(g_section); tick = Ran(); s->busy = 0; s->heartbeatQpc = g_now; }
	void Turn()
	{
		VPFrameServer* s = VPFRAME_SERVER(g_section);
		Give(0);
		while (g_c->frozenFromMs >= 0 && Ran() - g_ran0 >= g_c->frozenFromMs * kMs) Give(0);
		if (Ran() - sample < VPFRAME_BUSY_EVERY_MS * kMs) return;
		sample = Ran();
		if (sample - tick < VPFRAME_BUSY_AFTER_MS * kMs) return;
		s->busyProgress = s->busyProgress + 1;
		s->busy = 1;
		s->heartbeatQpc = g_now;
	}
};

// The CPU-sync wait of RingSink::end(), cut out of ring_sink.cpp, around a stand-in device
static Watch* g_watch;
namespace vpframe { namespace cutend {
namespace ring { using vpframe::ring::Logger; static int64_t QpcFreq() { return kFreq; } }
static int64_t g_gpu0;             // the frame's submission, in running time
static int g_reads;                // end()'s reads of the clock and of the deadline in this wait
static int g_waits;
static void BeforeRead()
{
	if (++g_reads != 2 || !g_c->betweenReadsOfWait || g_waits != g_c->betweenReadsOfWait) return;
	StandStill(60000);
	for (int i = 0; i < 3; ++i) g_watch->Turn();   // the composite wakes first and moves the deadline
}
static int64_t Qpc() { BeforeRead(); if (g_reads > 2) g_watch->Turn(); return g_now; }
static int64_t LockstepDeadline(void* sec, int64_t id) { BeforeRead(); return vpframe::LockstepDeadline(sec, id); }
struct StandInContext
{
	void End(int) { g_reads = 0; ++g_waits; }
	void Flush() { g_gpu0 = Ran(); }
	HRESULT GetData(int, void*, int, int) { return g_c->gpuMs >= 0 && Ran() - g_gpu0 >= g_c->gpuMs * kMs ? S_OK : S_FALSE; }
};
struct StandInSink
{
	StandInContext ctx, *m_ctx = &ctx;
	int m_doneQuery = 0;
	uint32_t m_sync = VPSYNC_CPU, m_testCpuWaitMs = 0;
	int64_t m_cpuWaits = 0, m_testCpuWaitAt = 0, m_testLostAt = 0;
	bool m_testLost = false, m_testSkipCpuWait = false;
	void* m_sec = g_section;
	ring::Logger m_log;
	void abandon() {}
	bool deviceLost() { return false; }
	HRESULT removedReason() { return S_OK; }
	SinkStatus end(const FrameInfo& f)
	{
#include "lk_thaw_end.inc"
		return SinkStatus::Ok;
	}
};
} }  // namespace vpframe::cutend

static void Server(int64_t F)
{
	{ std::unique_lock<std::mutex> l(g_mx); g_cv.wait(l, [] { return g_turn == 1 || g_over; }); if (g_over) return; }
	Watch w;
	g_watch = &w;
	vpframe::cutend::g_waits = 0;
	vpframe::cutend::StandInSink sink;
	sink.m_log.fn = &ServerLog;
	vpframe::FrameInfo info;
	info.frameId = F;
	try
	{
		for (;;)
		{
			w.Tick();
			for (const int64_t d0 = Ran(); Ran() - d0 < g_c->drawMs * kMs;) w.Turn();
			const vpframe::SinkStatus st = sink.end(info);
			w.Tick();
			if (st == vpframe::SinkStatus::Ok) { g_newest = F; for (;;) w.Turn(); }
			++g_givenUp;
			for (int i = 0; i < 20; ++i) w.Turn();   // the loop between two draws: the composite's 10-ms checks see "not busy"
		}
	}
	catch (const Over&) {}
}

static Result Run(const char* name, const Case& c)
{
	printf("[ RUN  ] %s\n", name);
	const int64_t F = 625;
	static uint64_t section[VPFRAME_SECTION_BYTES / 8];
	memset(section, 0, sizeof(section));
	g_section = (char*)section;
	g_now = 1234567890; g_stood = 0; g_newest = F - 1; g_turn = 0; g_over = false; g_c = &c; g_givenUp = 0; g_ran0 = Ran();
	comp::g_freq.QuadPart = kFreq; comp::g_fs = section; comp::g_fsCam = nullptr;
	comp::g_cfg.lockstepExact = 1; comp::g_cfg.hungMs = kHungMs; comp::g_cfg.busyCapMs = kCapMs; comp::g_cfg.boundUs = 0;
	comp::g_deadlineLines = 0;
	VPFrameServer* s = VPFRAME_SERVER(section);
	s->busyAbi = VPFRAME_BUSY_ABI; s->heartbeatQpc = g_now;
	std::thread server(Server, F);

	Result r = {};
	comp::LkWritePublish(F, VPPUB_UPDATEVIEWS, true, comp::g_lkUvQpc, comp::g_lkUvDeadline);
	VPFramePublish first;
	memcpy(&first, VPFRAME_PUBLISH(section), sizeof(first));
	comp::g_published = first.deadlineQpc;
	comp::g_afterMove = c.afterMove;
	if (c.atPublish) c.atPublish();
	for (int64_t i = 0; i < c.insertMs; ++i) { g_now += kMs; Give(1); }
	const int64_t wait0 = Ran();
	double stallMs = 0, hbAgeMs = 0;
	comp::g_qpcReads = 0;
	r.verdict = comp::LkExactWait([&] { if (c.inWait) c.inWait((Ran() - g_ran0) / kMs); return g_newest >= F; }, (HANDLE)nullptr,
		(HANDLE)1, stallMs, hbAgeMs);
	r.qpcReads = comp::g_qpcReads;
	r.ranMs = (double)(Ran() - g_ran0) / kMs;
	r.ranInWaitMs = (double)(Ran() - wait0) / kMs;
	{ std::lock_guard<std::mutex> l(g_mx); g_over = true; g_cv.notify_all(); }
	server.join();
	r.firstDeadline = first.deadlineQpc;
	r.lastDeadline = VPFRAME_PUBLISH(section)->deadlineQpc;
	r.givenUp = g_givenUp;
	r.blockSame = !memcmp(&first, VPFRAME_PUBLISH(section), sizeof(first));
	CHECK(first.deadlineQpc == first.publishQpc + (int64_t)kHungMs * kMs && first.lockstep == 1 && first.frameId == F);
	// whatever moved the deadline: nothing else in the block changed, and the composite's own copy agrees
	first.deadlineQpc = r.lastDeadline;
	CHECK(!memcmp(&first, VPFRAME_PUBLISH(section), sizeof(first)));
	CHECK(comp::g_lkUvDeadline == r.lastDeadline);
	printf("  verdict %d (0 ready, 2 heartbeat, 3 no progress, 4 busy cap) after %.0f ms of running time, %.0f ms of them in the wait; "
		"%d draw(s) given up; deadline moved by %.0f ms\n", r.verdict, r.ranMs, r.ranInWaitMs, r.givenUp,
		(double)(r.lastDeadline - r.firstDeadline) / kMs);
	return r;
}

static void Test(const char* name, const std::function<void(const char*)>& body)
{
	g_caseFailures = 0;
	body(name);
	printf(g_caseFailures ? "[ FAIL ] %s\n" : "[  OK  ] %s\n", name);
	fflush(stdout);
	g_failures += g_caseFailures ? 1 : 0;
}

// A standstill of sleepMs at the first turn of the exact wait at or after atMs of running time, then every everyMs again
static std::function<void(int64_t)> SleepInWait(int64_t atMs, int64_t sleepMs, int64_t everyMs = 0)
{
	int64_t next = atMs;
	return [=](int64_t ran) mutable {
		if (next < 0 || ran < next) return;
		next = everyMs ? next + everyMs : -1;
		StandStill(sleepMs);
	};
}

// A GPU that never finishes, or a server that runs no more: found after lockstep_hung_ms of the composite's running time,
// plus at most one more try of the sink (2 s) and the busy watch's half second
static void CheckHungInTime(const Result& r)
{
	CHECK(r.verdict == lkhung::HUNG_NOPROG || r.verdict == lkhung::HUNG_HB);
	CHECK(r.ranInWaitMs >= kHungMs - 1000.0 && r.ranInWaitMs <= kHungMs + 3000.0);
}

int main()
{
	// ---- no standstill: as before ----
	Test("normal_frame_block_untouched", [](const char* n) {
		Case c;
		const Result r = Run(n, c);
		CHECK(r.verdict == lkhung::READY && r.blockSame && comp::g_deadlineLines == 0);
		printf("  %d clock reads in the wait over %.0f ms\n", r.qpcReads, r.ranInWaitMs);
		CHECK(r.qpcReads == 1 + (int)r.ranInWaitMs);   // one at the start, one a pass: no added read
	});
	Test("slow_gpu_no_standstill", [](const char* n) {
		Case c; c.gpuMs = 2500;
		const Result r = Run(n, c);
		CHECK(r.verdict == lkhung::READY && r.givenUp == 0 && r.blockSame);
	});
	Test("standstill_under_1s_block_untouched", [](const char* n) {
		Case c; c.gpuMs = 2500; c.atPublish = [] { StandStill(900); };
		const Result r = Run(n, c);
		CHECK(r.verdict == lkhung::READY && r.givenUp == 0 && r.blockSame);
	});
	Test("gpu_never_no_standstill_hung", [](const char* n) {
		Case c; c.gpuMs = -1;
		const Result r = Run(n, c);
		CheckHungInTime(r);
		CHECK(r.blockSame);
	});
	// ---- a standstill between the publish and the GPU wait, a GPU of 2.5 s a frame ----
	Test("sleep_after_publish_slow_gpu", [](const char* n) {
		Case c; c.gpuMs = 2500; c.atPublish = [] { StandStill(60000); };
		const Result r = Run(n, c);
		CHECK(r.verdict == lkhung::READY);
		CHECK(r.givenUp <= 1);   // the server may read the old deadline before the insertion moves it
	});
	Test("sleep_after_publish_long_draw_slow_gpu", [](const char* n) {
		Case c; c.gpuMs = 2500; c.drawMs = 100; c.atPublish = [] { StandStill(60000); };
		const Result r = Run(n, c);
		CHECK(r.verdict == lkhung::READY && r.givenUp == 0);
	});
	Test("sleep_in_exact_wait_while_the_server_draws_slow_gpu", [](const char* n) {
		Case c; c.gpuMs = 2500; c.drawMs = 100; c.inWait = SleepInWait(50, 60000);
		const Result r = Run(n, c);
		CHECK(r.verdict == lkhung::READY && r.givenUp <= 1);
	});
	Test("sleep_after_publish_and_in_the_wait_slow_gpu", [](const char* n) {
		Case c; c.gpuMs = 2500; c.drawMs = 100; c.atPublish = [] { StandStill(60000); }; c.inWait = SleepInWait(50, 3600000);
		const Result r = Run(n, c);
		CHECK(r.verdict == lkhung::READY && r.givenUp <= 1);
	});
	Test("second_sleep_between_the_move_and_the_servers_read_slow_gpu", [](const char* n) {
		Case c; c.gpuMs = 2500; c.drawMs = 100; c.inWait = SleepInWait(50, 60000); c.afterMove = [] { StandStill(60000); };
		const Result r = Run(n, c);
		CHECK(r.verdict == lkhung::READY && r.givenUp <= 1);
		CHECK(r.lastDeadline - r.firstDeadline >= 120000 * kMs);   // moved for both standstills
	});
	Test("second_sleep_then_the_server_reads_before_the_next_move_slow_gpu", [](const char* n) {
		// the draw ends in the very turn after the first move: the server reads a deadline the second standstill has used up
		Case c; c.gpuMs = 2500; c.drawMs = 50; c.inWait = SleepInWait(50, 60000); c.afterMove = [] { StandStill(60000); };
		const Result r = Run(n, c);
		CHECK(r.verdict == lkhung::READY && r.givenUp == 1);   // 1: the case was hit; its redraw reads the second move
	});
	Test("sleep_between_the_reads_of_the_wait_slow_gpu", [](const char* n) {
		Case c; c.gpuMs = 2500; c.drawMs = 100; c.betweenReadsOfWait = 1;
		const Result r = Run(n, c);
		CHECK(r.verdict == lkhung::READY && r.givenUp <= 1);
	});
	Test("sleep_inside_the_gpu_wait_slow_gpu", [](const char* n) {   // ticket 5927's own case
		Case c; c.gpuMs = 2500; c.inWait = SleepInWait(1000, 60000);
		const Result r = Run(n, c);
		CHECK(r.verdict == lkhung::READY && r.givenUp == 0);
	});
	Test("sleep_after_publish_fast_gpu", [](const char* n) {
		Case c; c.atPublish = [] { StandStill(60000); };
		const Result r = Run(n, c);
		CHECK(r.verdict == lkhung::READY && r.givenUp == 0);
	});
	// ---- a hung server is found in the same time, wherever the standstill was ----
	Test("sleep_after_publish_gpu_never_hung", [](const char* n) {
		Case c; c.gpuMs = -1; c.atPublish = [] { StandStill(60000); };
		CheckHungInTime(Run(n, c));
	});
	Test("sleep_late_in_the_wait_gpu_never_hung", [](const char* n) {   // thaw + 30 s would end it at 50 s
		Case c; c.gpuMs = -1; c.inWait = SleepInWait(20000, 60000);
		CheckHungInTime(Run(n, c));
	});
	Test("sleep_every_5s_gpu_never_hung", [](const char* n) {
		Case c; c.gpuMs = -1; c.inWait = SleepInWait(5000, 60000, 5000);
		CheckHungInTime(Run(n, c));
	});
	Test("two_sleeps_gpu_never_hung", [](const char* n) {
		Case c; c.gpuMs = -1; c.drawMs = 100; c.inWait = SleepInWait(50, 60000); c.afterMove = [] { StandStill(60000); };
		CheckHungInTime(Run(n, c));
	});
	Test("sleep_between_the_reads_of_the_wait_gpu_never_hung", [](const char* n) {   // the clock read first: 90 s of limit
		Case c; c.gpuMs = -1; c.drawMs = 100; c.betweenReadsOfWait = 1;
		CheckHungInTime(Run(n, c));
	});
	Test("sleep_after_publish_server_frozen_hung", [](const char* n) {
		Case c; c.frozenFromMs = 3; c.atPublish = [] { StandStill(60000); };
		const Result r = Run(n, c);
		CheckHungInTime(r);
		CHECK(r.verdict == lkhung::HUNG_HB);
	});
	printf("%d case(s) failed\n", g_failures);
	return g_failures ? 1 : 0;
}
