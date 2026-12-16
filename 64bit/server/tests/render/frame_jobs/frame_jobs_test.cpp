// frame_jobs_test.cpp - tests of the frame-jobs pool (ticket 0711, J1; server/src/render/srv_frame_jobs.{h,cpp}).
// Written 2026-11-23 for this repository (GPL-3.0-or-later).
//
//   frame_jobs_test.exe              every in-process test; last line "frame_jobs_test: OK" and exit 0, else
//                                    "frame_jobs_test: FAILED: <n> checks" and exit 1
//   frame_jobs_test.exe --child X    one negative case for test_frame_jobs.py (its exit code and stderr are the result):
//       owner-fatal       R2 with fatal checks: the render thread calls a module a job owns -> exit 0xF1, a LOUD line
//       owner-counted     R2 without fatal checks: the call is refused, counted, LOUD on stderr, exit 0
//       join-thread       a join on another thread than the fork, fatal checks -> exit 0xF1
//       writer-fatal      MC #12834: a second thread claims a FrameJobsOneWriter another holds, fatal checks -> exit 0xF1
//       frozen-fatal      ticket 5250: FrameJobsReportViolation (the units' frozen caches) with fatal checks -> exit 0xF1
//
// Ticket 5250 (2026-12-06): the pure range (FrameJob::range, R5 as amended, R10) and render_frame_jobs_help: the key; a
// range of 0, 1, 3, 4, many items; a late help ticket runs nothing; the lowest throwing index is reported; the close waits
// for a helper inside an item; stop() during a range; outside its job; outputs byte-equal to the serial loop with help 0,
// join, all and all + jitter (FTZ/DAZ set after the pool started, so the helpers' MXCSR is checked).
//
// Ticket 5570 (2026-12-13, epic 0686, the Architect's design 3 rules W4 and W8): the helping join (named queued jobs run on
// the joining thread in queue order, once; a help after a worker's claim runs nothing; no help when the join would not
// wait; design 3's frame shape under jitter: every job once per frame, outputs serial) and the thread-local log collector
// for RNote (srv_render_common.h: two jobs' lines reach the log after their joins in flush order; a throwing job loses
// nothing; a helped job collects; nesting; the cap). This program also compiles srv_render_common.cpp from then on.
//
// Ticket 0922 (2026-11-29): the busy watch (BusyWatch, FrameJobsProgressWord) and the TEST ONLY stall
// (FrameJobsArmTestStall, server.cfg test_frame_job_stall): a 2-s stall inside a job, worker and inline, progress 1|0;
// the render thread spinning or asleep; a ticking loop never busy (about 12 s of the run).
//
// What each test proves is named at its head with the rule (R1-R9 of the Architect's frame-jobs advice, section 4).
#include "srv_frame_jobs.h"
#include "srv_render_common.h"   // ticket 5570: the log collector (W8)
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <algorithm>
#include <map>
#include <mutex>
#include <stdexcept>
#include <xmmintrin.h>

using namespace srvrender;

static int g_fails = 0;
static int g_checks = 0;

#define CHECK(cond)                                                                                                   \
	do                                                                                                                \
	{                                                                                                                 \
		++g_checks;                                                                                                   \
		if(!(cond))                                                                                                   \
		{                                                                                                             \
			++g_fails;                                                                                                \
			fprintf(stderr, "CHECK FAILED %s:%d: %s\n", __FILE__, __LINE__, #cond);                                 \
		}                                                                                                             \
	} while(0)

// ---- A stand-in for the units' begin: a stateful module the job owns (memo with eviction, float arithmetic) ----
// Each frame mutates the memo, reads a camera and a clock handed by value (R1), and produces an output hash. The same
// call sequence on any thread must give the same hashes (R5), under the forking thread's MXCSR (R7).
struct Module
{
	FrameJobOwner owner{"test-module"};
	std::map<uint32_t, float> memo;   // grows and evicts like the pose memo
	uint64_t outHash = 0;
	std::vector<float> rows;

	void begin(int frame, float cam, double clockMs)
	{
		rows.assign(512, 0.0f);
		for(int i = 0; i < 512; ++i)
		{
			const uint32_t key = (uint32_t)((frame * 7 + i * 13) % 977);
			std::map<uint32_t, float>::iterator it = memo.find(key);
			float v;
			if(it != memo.end())
				v = it->second;
			else
			{
				// a denormal on purpose: under FTZ/DAZ it is flushed, without it it is kept (R7's check)
				v = 1.0e-39f * (float)(key + 1) * (0.5f + cam);
				memo[key] = v;
			}
			const float x = v * 1.0e3f + (float)clockMs * 1.0e-9f + cam;
			rows[i] = (i & 1) ? v * 0.75f : x;   // odd rows keep the denormal itself (0 under FTZ/DAZ)
		}
		while(memo.size() > 600)   // eviction order depends on the call sequence
			memo.erase(memo.begin());
		uint64_t h = 1469598103934665603ull;
		for(float f : rows)
		{
			uint32_t u;
			memcpy(&u, &f, 4);
			h = (h ^ u) * 1099511628211ull;
		}
		h = (h ^ memo.size()) * 1099511628211ull;
		outHash = h;
	}
};

static void SpinUs(int us)
{
	LARGE_INTEGER f, t0, t;
	QueryPerformanceFrequency(&f);
	QueryPerformanceCounter(&t0);
	do
		QueryPerformanceCounter(&t);
	while((t.QuadPart - t0.QuadPart) * 1000000 < (LONGLONG)us * f.QuadPart);
}

static std::vector<uint64_t> RunSeries(int workers, bool jitter, int frames, unsigned mxcsr, FrameJobs::Counts* counts)
{
	const unsigned old = _mm_getcsr();
	_mm_setcsr(mxcsr);
	std::vector<uint64_t> out;
	Module m;
	if(workers < 0)
	{
		for(int f = 0; f < frames; ++f)
		{
			m.begin(f, 0.25f * (float)(f % 9), 1000.0 + 16.6 * f);
			out.push_back(m.outHash);
		}
		_mm_setcsr(old);
		return out;
	}
	FrameJobs pool;
	FrameJobs::Options o;
	o.workers = workers;
	o.jitter = jitter;
	std::string why;
	CHECK(pool.start(o, why));
	FrameJob job("test-begin");
	for(int f = 0; f < frames; ++f)
	{
		const float cam = 0.25f * (float)(f % 9);
		const double clock = 1000.0 + 16.6 * f;   // R9: one clock value per frame, by value
		Module* mp = &m;
		pool.fork(job, [mp, f, cam, clock](FrameJob&) { mp->begin(f, cam, clock); }, {&m.owner});
		CHECK(m.owner.owned());
		if(workers > 0 && !jitter)
			SpinUs(300);   // the render thread's own work in the window (slot, predraw, the head): the worker claims
		const FrameJobResult& r = pool.join(job);
		CHECK(r.ran);
		CHECK(!m.owner.owned());
		out.push_back(m.outHash);
	}
	if(counts)
		*counts = pool.counts();
	pool.stop();
	_mm_setcsr(old);
	return out;
}

// R4, R5, R7, R8: serial, jobs 0, 1, 2 and 2 + jitter give the same per-frame hashes under FTZ|DAZ set by the render thread
static void TestDeterminism()
{
	const unsigned ftz = (_mm_getcsr() | _MM_FLUSH_ZERO_ON | 0x0040u /* DAZ */);
	const int frames = 400;
	const std::vector<uint64_t> serial = RunSeries(-1, false, frames, ftz, nullptr);
	FrameJobs::Counts c0, c1, c2, cj;
	const std::vector<uint64_t> j0 = RunSeries(0, false, frames, ftz, &c0);
	const std::vector<uint64_t> j1 = RunSeries(1, false, frames, ftz, &c1);
	const std::vector<uint64_t> j2 = RunSeries(2, false, frames, ftz, &c2);
	const std::vector<uint64_t> jj = RunSeries(2, true, 150, ftz, &cj);
	CHECK(j0 == serial);
	CHECK(j1 == serial);
	CHECK(j2 == serial);
	CHECK(jj.size() == 150 && std::equal(jj.begin(), jj.end(), serial.begin()));
	CHECK(c0.forks == (uint64_t)frames && c0.inlineRuns == (uint64_t)frames && c0.workerRuns == 0);
	CHECK(c1.forks == (uint64_t)frames && c1.inlineRuns + c1.workerRuns == (uint64_t)frames);
	CHECK(cj.inlineRuns + cj.workerRuns == 150);
	printf("determinism: jobs 1: %llu worker, %llu inline; jobs 2: %llu worker, %llu inline; jobs 2 + jitter: %llu worker, %llu inline\n",
	       (unsigned long long)c1.workerRuns, (unsigned long long)c1.inlineRuns, (unsigned long long)c2.workerRuns,
	       (unsigned long long)c2.inlineRuns, (unsigned long long)cj.workerRuns, (unsigned long long)cj.inlineRuns);
	// with a window of 300 us (the pass's is 1.7-2.5 ms) the workers take most jobs (the worker path is what jobs 1 proves)
	CHECK(c1.workerRuns > (uint64_t)frames / 2);
	CHECK(c2.workerRuns > (uint64_t)frames / 2);
	// the jitter takes both paths (R8's proof exercises the claim at the join as well as the worker's)
	CHECK(cj.workerRuns > 0);
	CHECK(cj.inlineRuns > 0);
	// sensitivity: the same series without FTZ/DAZ differs, so the equality above did depend on the MXCSR reaching the job
	const unsigned plain = (_mm_getcsr() & ~(unsigned)(_MM_FLUSH_ZERO_ON | 0x0040u));
	const std::vector<uint64_t> noftz = RunSeries(-1, false, 50, plain, nullptr);
	CHECK(!std::equal(noftz.begin(), noftz.end(), serial.begin()));
}

// R7: the job on a worker sees the forking thread's MXCSR (set after the pool started), and the worker gets its own back
static void TestMxcsr()
{
	const unsigned old = _mm_getcsr();
	FrameJobs pool;
	FrameJobs::Options o;
	o.workers = 1;
	std::string why;
	CHECK(pool.start(o, why));
	const unsigned want = (old & ~(unsigned)_MM_ROUND_MASK) | _MM_ROUND_TOWARD_ZERO | _MM_FLUSH_ZERO_ON | 0x0040u;
	_mm_setcsr(want);
	int workerSeen = 0;
	for(int i = 0; i < 50; ++i)
	{
		FrameJob job("mxcsr");
		unsigned seen = 0;
		DWORD tid = 0;
		pool.fork(job, [&seen, &tid](FrameJob&) {
			seen = _mm_getcsr();
			tid = GetCurrentThreadId();
		});
		Sleep(i % 3);
		const FrameJobResult& r = pool.join(job);
		CHECK((seen & 0xFFC0u) == (want & 0xFFC0u));   // the control bits (the flags below 0x40 are sticky status)
		if(!r.inlineRun)
		{
			CHECK(tid != GetCurrentThreadId());
			workerSeen++;
		}
	}
	_mm_setcsr(old);
	// the worker restores its own MXCSR after a job: a job forked under the default runs under the default
	FrameJob job("mxcsr-back");
	unsigned seen = 0;
	pool.fork(job, [&seen](FrameJob&) { seen = _mm_getcsr(); });
	Sleep(2);
	pool.join(job);
	CHECK((seen & 0xFFC0u) == (old & 0xFFC0u));
	printf("mxcsr: %d of 50 jobs ran on the worker\n", workerSeen);
}

// R6: lines logged in the job come back at the join, in order; nothing is lost when the worker runs it
static void TestLines()
{
	FrameJobs pool;
	FrameJobs::Options o;
	o.workers = 2;
	std::string why;
	CHECK(pool.start(o, why));
	for(int k = 0; k < 20; ++k)
	{
		FrameJob job("lines");
		pool.fork(job, [k](FrameJob& j) {
			for(int i = 0; i < 5; ++i)
				j.log("line " + std::to_string(k) + "." + std::to_string(i));
		});
		const FrameJobResult& r = pool.join(job);
		CHECK(r.lines.size() == 5);
		for(int i = 0; i < 5 && i < (int)r.lines.size(); ++i)
			CHECK(r.lines[i] == "line " + std::to_string(k) + "." + std::to_string(i));
		CHECK(!r.failed);
	}
}

// R3: a throwing job is joined, reported LOUD in its lines, counted; the pool goes on
static void TestThrow()
{
	FrameJobs pool;
	FrameJobs::Options o;
	o.workers = 1;
	std::string why;
	CHECK(pool.start(o, why));
	FrameJobOwner ow("throwing-module");
	FrameJob job("thrower");
	pool.fork(job, [](FrameJob& j) {
		j.log("before");
		throw std::runtime_error("boom");
	}, {&ow});
	const FrameJobResult& r = pool.join(job);
	CHECK(r.ran && r.failed);
	CHECK(r.lines.size() == 2 && r.lines[0] == "before" && r.lines[1].find("LOUD") == 0 && r.lines[1].find("boom") != std::string::npos);
	CHECK(!ow.owned());
	CHECK(pool.counts().failures == 1);
	int ran = 0;
	pool.fork(job, [&ran](FrameJob&) { ran++; });
	CHECK(!pool.join(job).failed);
	CHECK(ran == 1);
}

// R3: join is idempotent; a job never forked returns ran = false; a job destroyed while forked is joined (runs once); a
// fork of an un-joined job joins it first (misuse counted); a pool destroyed with a forked job joins it
static void TestAlwaysJoined()
{
	FrameJobs pool;
	FrameJobs::Options o;
	o.workers = 1;
	std::string why;
	CHECK(pool.start(o, why));
	{
		FrameJob never("never");
		CHECK(!pool.join(never).ran);
	}
	int runs = 0;
	{
		FrameJob scoped("scoped");
		pool.fork(scoped, [&runs](FrameJob&) {
			Sleep(3);
			runs++;
		});
	}   // ~FrameJob joins
	CHECK(runs == 1);
	{
		FrameJob twice("twice");
		pool.fork(twice, [&runs](FrameJob&) { runs++; });
		pool.join(twice);
		const FrameJobResult& r2 = pool.join(twice);
		CHECK(r2.ran);
		CHECK(runs == 2);
	}
	{
		FrameJob again("again");
		pool.fork(again, [&runs](FrameJob&) { runs++; });
		pool.fork(again, [&runs](FrameJob&) { runs += 10; });   // joins the first one, LOUD
		pool.join(again);
		CHECK(runs == 13);
		CHECK(pool.counts().misuses == 1);
	}
	{
		// the scope guard on an error path
		FrameJob guarded("guarded");
		bool done = false;
		{
			FrameJobJoinGuard g(pool, guarded);
			pool.fork(guarded, [&done](FrameJob&) { done = true; });
		}
		CHECK(done && !guarded.forked());
	}
	{
		// a pool destroyed with a job still forked and queued: the job runs inline in the destructor
		int late = 0;
		FrameJob j("late");
		{
			FrameJobs p0;
			FrameJobs::Options o0;
			o0.workers = 0;
			CHECK(p0.start(o0, why));
			p0.fork(j, [&late](FrameJob&) { late++; });
		}
		CHECK(late == 1 && !j.forked());
	}
	{
		// stop with a job queued: its join runs it inline
		FrameJobs p1;
		FrameJobs::Options o1;
		o1.workers = 1;
		CHECK(p1.start(o1, why));
		FrameJob blocker("blocker"), queued("queued");
		std::atomic<int> gate{0};
		p1.fork(blocker, [&gate](FrameJob&) {
			while(gate.load() == 0)
				Sleep(1);
		});
		Sleep(5);   // the worker claims the blocker
		p1.fork(queued, [](FrameJob&) {});
		gate.store(1);
		p1.stop();
		CHECK(p1.join(blocker).ran);
		const FrameJobResult& rq = p1.join(queued);
		CHECK(rq.ran);
	}
	FrameJobsTakeLoudLines();
}

// R2 and R4: while queued (not claimed) the render thread may not call the module; during an inline run at the join the
// render thread is the runner and may; during a worker's run the render thread may not; after the join it may.
static void TestOwnerChecks()
{
	FrameJobsSetOwnerChecksFatal(false);
	const uint64_t v0 = FrameJobsOwnerViolations();
	FrameJobs pool;
	FrameJobs::Options o;
	o.workers = 0;
	std::string why;
	CHECK(pool.start(o, why));
	FrameJobOwner ow("units");
	FrameJob job("owner");
	bool innerOk = false;
	FrameJobOwner* owp = &ow;
	pool.fork(job, [owp, &innerOk](FrameJob&) { innerOk = owp->mayCall("inside the job"); }, {&ow});
	CHECK(!ow.mayCall("UnitsHost::drawPass (test, queued)"));   // a violation, counted
	pool.join(job);
	CHECK(innerOk);   // the inline runner may call its own module
	CHECK(ow.mayCall("UnitsHost::drawPass (test, after the join)"));
	CHECK(FrameJobsOwnerViolations() == v0 + 1);
	// a worker runs it: the render thread is refused while it runs
	FrameJobs p1;
	FrameJobs::Options o1;
	o1.workers = 1;
	CHECK(p1.start(o1, why));
	std::atomic<int> started{0}, release{0};
	p1.fork(job, [&started, &release](FrameJob&) {
		started.store(1);
		while(release.load() == 0)
			Sleep(1);
	}, {&ow});
	for(int i = 0; i < 2000 && started.load() == 0; ++i)
		Sleep(1);
	CHECK(started.load() == 1);
	CHECK(!ow.mayCall("UnitsHost::drawPass (test, worker running)"));
	release.store(1);
	p1.join(job);
	CHECK(ow.mayCall("after"));
	CHECK(FrameJobsOwnerViolations() == v0 + 2);
	const std::vector<std::string> loud = FrameJobsTakeLoudLines();
	CHECK(loud.size() == 2 && loud[0].find("LOUD: frame jobs: UnitsHost::drawPass") == 0);
}

// R1/R3 timing counters: a worker's run shows join_wait, an inline run shows job_ms and no wait
static void TestCounters()
{
	FrameJobs pool;
	FrameJobs::Options o;
	o.workers = 1;
	std::string why;
	CHECK(pool.start(o, why));
	FrameJob job("timed");
	int workerCases = 0;
	for(int i = 0; i < 10; ++i)
	{
		pool.fork(job, [](FrameJob&) { Sleep(40); });
		Sleep(3);   // up to one timer tick (15.6 ms): the worker's run still has 20 ms or more to go
		const FrameJobResult& r = pool.join(job);
		CHECK(r.jobMs >= 30.0);
		if(r.inlineRun)
			CHECK(r.joinWaitMs == 0.0);
		else
		{
			workerCases++;
			CHECK(r.joinWaitMs >= 5.0);
		}
	}
	CHECK(workerCases > 0);
	FrameJobs p0;
	FrameJobs::Options o0;
	CHECK(p0.start(o0, why));
	p0.fork(job, [](FrameJob&) { Sleep(5); });
	const FrameJobResult& r0 = p0.join(job);
	CHECK(r0.inlineRun && r0.joinWaitMs == 0.0 && r0.jobMs >= 3.0);
}

// render_frame_jobs = auto | 0 | N, and its refusals (the negative cases)
static void TestKey()
{
	int w = -1;
	std::string why;
	CHECK(ParseFrameJobsKey("auto", 1, w, why) && w == 0);
	CHECK(ParseFrameJobsKey("auto", 2, w, why) && w == 0);
	CHECK(ParseFrameJobsKey("auto", 3, w, why) && w == kFrameJobsAutoWorkers);
	CHECK(ParseFrameJobsKey("auto", 32, w, why) && w == kFrameJobsAutoWorkers);
	CHECK(ParseFrameJobsKey("0", 8, w, why) && w == 0);
	CHECK(ParseFrameJobsKey("1", 8, w, why) && w == 1);
	CHECK(ParseFrameJobsKey("8", 8, w, why) && w == 8);
	const char* bad[] = {"", "-1", "9", "x", "2x", " 1", "1 ", "AUTO", "100", "1.5"};
	for(const char* b : bad)
	{
		w = 77;
		why.clear();
		CHECK(!ParseFrameJobsKey(b, 8, w, why));
		CHECK(w == 77 && !why.empty());
	}
	CHECK(FrameJobsLogicalCores() >= 1);
}

// many short jobs under ASan: the job objects are freed right after their joins (a worker touching a job after kDone, or
// a join returning before the worker let go, shows here as a use after free)
static void TestChurn()
{
	FrameJobs pool;
	FrameJobs::Options o;
	o.workers = 2;
	o.jitter = false;
	std::string why;
	CHECK(pool.start(o, why));
	uint64_t sum = 0;
	for(int i = 0; i < 3000; ++i)
	{
		FrameJob* j = new FrameJob("churn");
		std::vector<int>* data = new std::vector<int>(64, i);
		pool.fork(*j, [data](FrameJob& self) {
			int s = 0;
			for(int v : *data)
				s += v;
			self.log(std::to_string(s));
		});
		const FrameJobResult& r = pool.join(*j);
		sum += (uint64_t)atoi(r.lines.empty() ? "0" : r.lines[0].c_str());
		delete j;
		delete data;
	}
	uint64_t want = 0;
	for(int i = 0; i < 3000; ++i)
		want += (uint64_t)(64 * i);
	CHECK(sum == want);
}

// MC #12834: route S's trigger section has one writer at a time. The render thread writes (the head), forks a job that
// writes (the controller's frame) and joins: the fork and join hand the writer over, never a violation, with workers 0, 1
// and 2 and the jitter. Two threads writing at once: the second claim is a violation (counted, LOUD), and the first
// holder keeps it; a nested claim by the holder is not one.
static void TestOneWriter()
{
	FrameJobsSetOwnerChecksFatal(false);
	FrameJobsTakeLoudLines();
	FrameJobsOneWriter w("the test section");
	const int arms[4][2] = {{0, 0}, {1, 0}, {2, 0}, {2, 1}};
	for(const auto& arm : arms)
	{
		FrameJobs pool;
		FrameJobs::Options o;
		o.workers = arm[0];
		o.jitter = arm[1] != 0;
		std::string why;
		CHECK(pool.start(o, why));
		FrameJob job("writer");
		uint64_t written = 0;
		for(int f = 0; f < (arm[1] ? 40 : 300); ++f)
		{
			{
				FrameJobsOneWriter::Scope s(w, "head");
				written++;
			}
			FrameJobsOneWriter* wp = &w;
			uint64_t* np = &written;
			pool.fork(job, [wp, np](FrameJob&) {
				FrameJobsOneWriter::Scope s(*wp, "body");
				FrameJobsOneWriter::Scope nested(*wp, "body, nested");
				SpinUs(50);
				(*np)++;
			});
			SpinUs(100);
			pool.join(job);
		}
		CHECK(w.violations() == 0);
		CHECK(written == (uint64_t)(arm[1] ? 80 : 600));
	}
	std::atomic<int> held{0}, release{0};
	std::thread a([&]() {
		FrameJobsOneWriter::Scope s(w, "thread a");
		held.store(1);
		while(release.load() == 0)
			Sleep(1);
	});
	for(int i = 0; i < 2000 && held.load() == 0; ++i)
		Sleep(1);
	CHECK(held.load() == 1);
	CHECK(!w.claim("thread b, at once"));   // the second writer
	CHECK(w.violations() == 1);
	release.store(1);
	a.join();
	CHECK(w.claim("after"));
	w.release();
	CHECK(w.violations() == 1);
	const std::vector<std::string> loud = FrameJobsTakeLoudLines();
	CHECK(loud.size() == 1 && loud[0].find("LOUD: frame jobs: thread b, at once writes the test section while thread") == 0);
}

// R7's companion (2026-11-24): a worker runs at the priority of the thread that started the pool (the render thread's
// ABOVE_NORMAL), and the job runs on the worker (not inline)
static void TestPriority()
{
	const int old = GetThreadPriority(GetCurrentThread());
	SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_ABOVE_NORMAL);
	{
		FrameJobs pool;
		FrameJobs::Options o;
		o.workers = 1;
		std::string why;
		CHECK(pool.start(o, why));
		FrameJob job("priority");
		int seen = -99;
		DWORD tid = 0;
		std::atomic<int> started{0};
		pool.fork(job, [&seen, &tid, &started](FrameJob&) {
			seen = GetThreadPriority(GetCurrentThread());
			tid = GetCurrentThreadId();
			started.store(1);
		});
		for(int i = 0; i < 2000 && started.load() == 0; ++i)
			Sleep(1);
		pool.join(job);
		CHECK(tid != 0 && tid != GetCurrentThreadId());
		CHECK(seen == THREAD_PRIORITY_ABOVE_NORMAL);
	}
	SetThreadPriority(GetCurrentThread(), old);
}


// ---- ticket 0922: the busy watch and the TEST ONLY stall ----------------------------------------------------------
// The publisher stand-in records what the host (srv_render_host.cpp BusyPublish) would write (vp_frame.h busy fields and the heartbeat).
struct BusyRecord
{
	std::mutex mu;
	int busySamples = 0, beats = 0, ends = 0, calls = 0;
	bool lastBusy = false;
	uint64_t firstProgress = 0, lastProgress = 0;
	DWORD lastThread = 0;
};

static void RecordPublish(void* ctx, int64_t, bool busy, uint64_t progress, bool moved)
{
	BusyRecord* r = static_cast<BusyRecord*>(ctx);
	std::lock_guard<std::mutex> lk(r->mu);
	r->calls++;
	if(busy)
	{
		if(r->busySamples == 0)
			r->firstProgress = progress;
		r->busySamples++;
		if(moved)
			r->beats++;
	}
	else
		r->ends++;
	r->lastBusy = busy;
	r->lastProgress = progress;
	r->lastThread = GetCurrentThreadId();
}

static int64_t QpcNow()
{
	LARGE_INTEGER c;
	QueryPerformanceCounter(&c);
	return c.QuadPart;
}

// A job that stalls 2,000 ms inside its run (the TEST ONLY stall: the path server.cfg test_frame_job_stall takes), the
// render thread blocked in the join, the watch at the product's timing (after 500 ms, every 100 ms).
// progress: the stall reports progress every 50 ms (a working server: the word moves in nearly every sample, a heartbeat
// each) or sleeps in one piece (a frozen server: the word never moves, no heartbeat).
static void TestBusyWatchJob(int workers, bool progress)
{
	FrameJobs pool;
	FrameJobs::Options o;
	o.workers = workers;
	std::string why;
	CHECK(pool.start(o, why));
	BusyRecord rec;
	BusyWatch watch;
	BusyWatchOptions bo;   // the product's 500 / 100 ms (vp_frame.h VPFRAME_BUSY_AFTER_MS / _EVERY_MS)
	CHECK(watch.start(&RecordPublish, &rec, bo, why));
	CHECK(!watch.renderTick(QpcNow()).ended);   // registers this thread (the render thread)
	const uint64_t stalls0 = FrameJobsTestStalls();
	FrameJobsArmTestStall(2000, progress, 0);
	FrameJob job("busy");
	int ran = 0;
	pool.fork(job, [&ran](FrameJob&) { ran++; });
	if(workers)
		Sleep(100);   // the worker claims it (the stall is inside the run): the render thread then waits in the join
	const FrameJobResult& r = pool.join(job);
	CHECK(ran == 1 && r.ran);
	CHECK(r.inlineRun == (workers == 0));
	CHECK(FrameJobsTestStalls() == stalls0 + 1);
	CHECK(r.jobMs >= 1900.0);   // the stall is inside the job's own time
	CHECK(watch.busy());        // still busy: the loop has not ticked since
	BusyEpisode ep;
	{
		std::lock_guard<std::mutex> lk(rec.mu);
		printf("busy watch, %d workers, progress %d: busy samples %d, heartbeats %d (inline %d)\n", workers, progress ? 1 : 0,
		       rec.busySamples, rec.beats, r.inlineRun ? 1 : 0);
		// (job time - 500) / 100 samples, +-3 for the sampler's phase and timer slack (Sleep(50) slices take 50-63 ms)
		const int expect = (int)((r.jobMs - 500.0) / 100.0);
		CHECK(rec.busySamples >= expect - 3 && rec.busySamples <= expect + 3);
		CHECK(rec.lastBusy);
		CHECK(rec.ends == 0);
		if(progress)
		{
			CHECK(rec.beats >= rec.busySamples - 2);   // the first sample is the baseline; slices of 50 ms < 100 ms
			CHECK(rec.lastProgress != rec.firstProgress);
		}
		else
		{
			CHECK(rec.beats == 0);
			CHECK(rec.lastProgress == rec.firstProgress);
		}
	}
	ep = watch.renderTick(QpcNow());
	CHECK(ep.ended);
	CHECK(ep.ms >= 1900.0 && ep.ms < 4000.0);
	CHECK(ep.samples >= 12);
	if(progress)
		CHECK(ep.longestFrozenMs < 400.0);
	else
		CHECK(ep.moved == 0 && ep.longestFrozenMs >= 1200.0);
	CHECK(!watch.busy());
	CHECK(watch.episodes() == 1);
	{
		std::lock_guard<std::mutex> lk(rec.mu);
		CHECK(rec.ends == 1 && !rec.lastBusy);
		CHECK(rec.lastThread == GetCurrentThreadId());   // the episode's end is published by the render thread
	}
	watch.stop();
}

// The render thread itself away (no job): working (it spins: its cycles count) and frozen (one sleep).
static void TestBusyWatchRenderThread()
{
	for(int working = 0; working < 2; ++working)
	{
		BusyRecord rec;
		BusyWatch watch;
		BusyWatchOptions bo;
		std::string why;
		CHECK(watch.start(&RecordPublish, &rec, bo, why));
		watch.renderTick(QpcNow());
		if(working)
			SpinUs(1500 * 1000);
		else
			Sleep(1500);
		const BusyEpisode ep = watch.renderTick(QpcNow());
		CHECK(ep.ended);
		std::lock_guard<std::mutex> lk(rec.mu);
		printf("busy watch, render thread %s: busy samples %d, heartbeats %d\n", working ? "spinning" : "asleep", rec.busySamples,
		       rec.beats);
		CHECK(rec.busySamples >= 7 && rec.busySamples <= 12);
		if(working)
			CHECK(rec.beats >= rec.busySamples - 2);
		else
			CHECK(rec.beats == 0);
		watch.stop();
	}
}

// A loop that ticks every 50 ms is never busy; one that never ticked (before the render loop) is not either.
static void TestBusyWatchQuiet()
{
	BusyRecord rec;
	BusyWatch watch;
	BusyWatchOptions bo;
	std::string why;
	CHECK(watch.start(&RecordPublish, &rec, bo, why));
	Sleep(800);   // no tick yet
	for(int i = 0; i < 24; ++i)
	{
		CHECK(!watch.renderTick(QpcNow()).ended);
		Sleep(50);
	}
	watch.stop();
	std::lock_guard<std::mutex> lk(rec.mu);
	CHECK(rec.calls == 0);
	CHECK(watch.episodes() == 0);
}

// The stall is taken by the job run afterRuns + 1, once; disarmed costs nothing; FrameJob::progress moves the word.
static void TestStallArming()
{
	FrameJobs pool;
	FrameJobs::Options o;
	o.workers = 1;
	std::string why;
	CHECK(pool.start(o, why));
	const uint64_t s0 = FrameJobsTestStalls();
	FrameJobsArmTestStall(300, false, 3);
	FrameJob job("arm");
	double ms[6] = {};
	for(int i = 0; i < 6; ++i)
	{
		pool.fork(job, [](FrameJob&) {});
		ms[i] = pool.join(job).jobMs;
	}
	CHECK(ms[0] < 200 && ms[1] < 200 && ms[2] < 200);
	CHECK(ms[3] >= 250);
	CHECK(ms[4] < 200 && ms[5] < 200);
	CHECK(FrameJobsTestStalls() == s0 + 1);
	FrameJobsArmTestStall(0, false, 0);   // disarm (nothing armed now)
	const uint64_t w0 = FrameJobsProgressWord();
	FrameJob::progress(5);
	CHECK(FrameJobsProgressWord() != w0);
}

// ---- ticket 5250: the pure range (R5 as amended, R10; srv_frame_jobs.h) -------------------------------------------------

// render_frame_jobs_help: auto by physical cores (join at 4 or fewer, all above), 0, join, all; nothing else
static void TestHelpKey()
{
	int h = -1;
	std::string why;
	CHECK(ParseFrameJobsHelpKey("auto", 1, h, why) && h == kFrameJobsHelpJoin);
	CHECK(ParseFrameJobsHelpKey("auto", 4, h, why) && h == kFrameJobsHelpJoin);
	CHECK(ParseFrameJobsHelpKey("auto", 5, h, why) && h == kFrameJobsHelpAll);
	CHECK(ParseFrameJobsHelpKey("auto", 16, h, why) && h == kFrameJobsHelpAll);
	CHECK(ParseFrameJobsHelpKey("0", 8, h, why) && h == kFrameJobsHelpNone);
	CHECK(ParseFrameJobsHelpKey("join", 8, h, why) && h == kFrameJobsHelpJoin);
	CHECK(ParseFrameJobsHelpKey("all", 2, h, why) && h == kFrameJobsHelpAll);
	const char* bad[] = {"", "1", "2", "none", "JOIN", "All", "join ", " all", "auto0", "-1"};
	for(const char* b : bad)
	{
		h = 77;
		why.clear();
		CHECK(!ParseFrameJobsHelpKey(b, 8, h, why));
		CHECK(h == 77 && !why.empty());
	}
	CHECK(!strcmp(FrameJobsHelpName(kFrameJobsHelpNone), "0") && !strcmp(FrameJobsHelpName(kFrameJobsHelpJoin), "join") &&
	      !strcmp(FrameJobsHelpName(kFrameJobsHelpAll), "all"));
	const unsigned pc = FrameJobsPhysicalCores();
	CHECK(pc >= 1 && pc <= FrameJobsLogicalCores());
	printf("help key: this machine %u physical, %u logical cores: auto = %s\n", pc, FrameJobsLogicalCores(),
	       FrameJobsHelpName(pc <= kFrameJobsHelpAutoAllAbove ? kFrameJobsHelpJoin : kFrameJobsHelpAll));
}

// The items' shared bookkeeping: each item run exactly once, slots in range and never two calls on one slot at once
struct RangeBook
{
	std::vector<int> runs;   // per item (written only by the item's own call)
	std::atomic<int> inUse[kFrameJobsRangeSlots];
	std::atomic<int> bySlot[kFrameJobsRangeSlots];
	std::atomic<int> clashes{0};
	std::atomic<int> badSlots{0};
	std::vector<float> scratch[kFrameJobsRangeSlots];   // the claimer's scratch (capacity kept)
	explicit RangeBook(size_t n) : runs(n, 0)
	{
		for(size_t s = 0; s < kFrameJobsRangeSlots; ++s)
		{
			inUse[s].store(0);
			bySlot[s].store(0);
		}
	}
	bool enter(size_t slot)
	{
		if(slot >= kFrameJobsRangeSlots)
		{
			badSlots++;
			return false;
		}
		if(inUse[slot].exchange(1))
			clashes++;
		bySlot[slot]++;
		return true;
	}
	void leave(size_t slot) { inUse[slot].store(0); }
	bool once() const
	{
		for(int r : runs)
			if(r != 1)
				return false;
		return true;
	}
};

// A pure item: float arithmetic with denormals (so the MXCSR matters, R7) into out[i] through the claimer's scratch
static void PureItem(size_t i, size_t slot, int frame, float cam, std::vector<float>& out, RangeBook& b, int spinUs)
{
	if(!b.enter(slot))
		return;
	std::vector<float>& s = b.scratch[slot];
	s.resize(24);
	float acc = 0;
	for(size_t k = 0; k < 24; ++k)
	{
		s[k] = 1.0e-39f * (float)(i * 24 + k + 1) * (0.5f + cam) + (float)frame * 1.0e-41f;
		acc = acc * 0.75f + s[k];
	}
	out[i] = acc + (float)i * 1.0e-3f;   // the denormal sums: flushed under FTZ/DAZ, kept without
	if(spinUs)
		SpinUs(spinUs);
	b.runs[i]++;
	b.leave(slot);
}

static uint64_t HashFloats(const std::vector<float>& v)
{
	uint64_t h = 1469598103934665603ull;
	for(float f : v)
	{
		uint32_t u;
		memcpy(&u, &f, 4);
		h = (h ^ u) * 1099511628211ull;
	}
	return h;
}

struct RangeSeriesOut
{
	std::vector<uint64_t> hashes;
	uint64_t items[3] = {0, 0, 0};
	uint32_t ranges = 0;
	double closeMax = 0;
	FrameJobs::Counts counts;
	bool allOnce = true;
	int clashes = 0, badSlots = 0;
};

// Frames of one job that opens a range of n(frame) items (0..40, so also fewer than 4) after a serial head, half through
// FrameJob::runRange (the units' seam), half through job.range. workers < 0: the serial reference (a plain loop, no pool).
// The MXCSR (FTZ|DAZ) is set AFTER the pool started, so a helper that did not take the job's would differ (R7).
static RangeSeriesOut RangeSeries(int workers, int help, bool jitter, int frames, uint32_t seed)
{
	RangeSeriesOut o;
	const unsigned old = _mm_getcsr();
	FrameJobs pool;
	if(workers >= 0)
	{
		FrameJobs::Options opt;
		opt.workers = workers;
		opt.help = help;
		opt.jitter = jitter;
		opt.seed = seed;
		std::string why;
		CHECK(pool.start(opt, why));
	}
	_mm_setcsr(old | _MM_FLUSH_ZERO_ON | 0x0040u /* DAZ */);
	FrameJob job("test-range");
	for(int f = 0; f < frames; ++f)
	{
		const size_t n = (size_t)((f * 7 + 3) % 41);
		const float cam = 0.125f * (float)(f % 5);
		std::vector<float> out(n, -1.0f);
		RangeBook book(n);
		const int spin = jitter ? 0 : 15;
		const FrameJob::RangeFn item = [&out, &book, f, cam, spin](size_t i, size_t slot) { PureItem(i, slot, f, cam, out, book, spin); };
		if(workers < 0)
		{
			for(size_t i = 0; i < n; ++i)
				item(i, 0);
		}
		else
		{
			const bool viaSeam = (f & 1) != 0;
			pool.fork(job, [&item, n, viaSeam, jitter](FrameJob& j) {
				if(!jitter)
					SpinUs(250);   // the job's serial head (build, controller, resolve): the render thread reaches the join
				if(viaSeam)
					FrameJob::runRange(n, item);
				else
					j.range(n, item);
			});
			if(!jitter)
				SpinUs(150);   // the render thread's own work before the join (the worker claims the job meanwhile)
			const FrameJobResult& r = pool.join(job);
			CHECK(r.ran && !r.failed);
			CHECK(r.rangeItems[0] + r.rangeItems[1] + r.rangeItems[2] == n);
			CHECK(r.ranges <= 1 && (n >= kFrameJobsRangeMinItems || r.ranges == 0));
			for(int k = 0; k < 3; ++k)
				o.items[k] += r.rangeItems[k];
			o.ranges += r.ranges;
			o.closeMax = (std::max)(o.closeMax, r.rangeCloseMaxMs);
		}
		o.allOnce = o.allOnce && book.once();
		o.clashes += book.clashes.load();
		o.badSlots += book.badSlots.load();
		o.hashes.push_back(HashFloats(out));
	}
	if(workers >= 0)
	{
		o.counts = pool.counts();
		pool.stop();
	}
	_mm_setcsr(old);
	return o;
}

// R5 as amended, R7, R8, R10: the range's outputs are the same bytes as the serial loop's with help 0, join, all and all
// with the jitter (several seeds), each item exactly once, slots never shared; the claimers really took items
static void TestRangeDeterminism()
{
	const int frames = 160;
	const RangeSeriesOut serial = RangeSeries(-1, 0, false, frames, 0);
	const RangeSeriesOut h0 = RangeSeries(2, kFrameJobsHelpNone, false, frames, 1);
	const RangeSeriesOut hj = RangeSeries(2, kFrameJobsHelpJoin, false, frames, 2);
	const RangeSeriesOut ha = RangeSeries(2, kFrameJobsHelpAll, false, frames, 3);
	const RangeSeriesOut* all[] = {&h0, &hj, &ha};
	for(const RangeSeriesOut* s : all)
	{
		CHECK(s->hashes == serial.hashes);
		CHECK(s->allOnce && s->clashes == 0 && s->badSlots == 0);
	}
	uint64_t jitterJoin = 0, jitterWorker = 0;
	for(uint32_t seed = 11; seed < 15; ++seed)
	{
		const RangeSeriesOut hx = RangeSeries(2, kFrameJobsHelpAll, true, 60, seed);
		CHECK(hx.hashes.size() == 60 && std::equal(hx.hashes.begin(), hx.hashes.end(), serial.hashes.begin()));
		CHECK(hx.allOnce && hx.clashes == 0 && hx.badSlots == 0);
		jitterJoin += hx.items[1];
		jitterWorker += hx.items[2];
	}
	// sensitivity: without FTZ/DAZ the outputs differ (so a helper without the job's MXCSR would be caught)
	{
		const size_t n = (size_t)((3 * 7 + 3) % 41);   // frame 3's items
		std::vector<float> out(n, -1.0f);
		RangeBook book(n);
		for(size_t i = 0; i < n; ++i)
			PureItem(i, 0, 3, 0.125f * 3.0f, out, book, 0);   // this thread's MXCSR: no FTZ/DAZ
		CHECK(HashFloats(out) != serial.hashes[3]);
	}
	CHECK(h0.ranges == 0 && h0.items[1] == 0 && h0.items[2] == 0);   // help 0: the reference loop, no range opened
	CHECK(hj.ranges > 0 && hj.items[2] == 0);                         // join: never a worker ...
	CHECK(hj.items[1] > 0);                                           // ... and the joining thread took items
	CHECK(ha.items[1] + ha.items[2] > 0);
	CHECK(jitterJoin > 0 && jitterWorker > 0);                        // the jitter took both helpers' paths
	CHECK(hj.counts.helpTickets == 0 && ha.counts.helpTickets > 0);
	printf("range determinism: %d frames byte-equal; items job/join/worker: help 0 %llu/%llu/%llu, join %llu/%llu/%llu, all "
	       "%llu/%llu/%llu; all + jitter (4 seeds x 60 frames): join %llu, worker %llu; tickets %llu, late %llu; close max %.3f ms "
	       "(all)\n",
	       frames, (unsigned long long)h0.items[0], (unsigned long long)h0.items[1], (unsigned long long)h0.items[2],
	       (unsigned long long)hj.items[0], (unsigned long long)hj.items[1], (unsigned long long)hj.items[2],
	       (unsigned long long)ha.items[0], (unsigned long long)ha.items[1], (unsigned long long)ha.items[2],
	       (unsigned long long)jitterJoin, (unsigned long long)jitterWorker, (unsigned long long)ha.counts.helpTickets,
	       (unsigned long long)ha.counts.helpLate, ha.closeMax);
}

// A range of 0, 1, 3 (no range), 4 and many items: every item once, the job's numbers add up
static void TestRangeSizes()
{
	FrameJobs pool;
	FrameJobs::Options o;
	o.workers = 2;
	o.help = kFrameJobsHelpAll;
	std::string why;
	CHECK(pool.start(o, why));
	const size_t sizes[] = {0, 1, 3, 4, 5, 17, 1000};
	for(size_t n : sizes)
	{
		std::vector<float> out(n, 0.0f);
		RangeBook book(n);
		FrameJob job("sizes");
		const FrameJob::RangeFn item = [&out, &book](size_t i, size_t slot) { PureItem(i, slot, 1, 0.5f, out, book, 3); };
		pool.fork(job, [&item, n](FrameJob& j) { j.range(n, item); });
		SpinUs(100);
		const FrameJobResult& r = pool.join(job);
		CHECK(r.ran && !r.failed);
		CHECK(book.once() && book.clashes.load() == 0);
		CHECK(r.rangeItems[0] + r.rangeItems[1] + r.rangeItems[2] == n);
		CHECK(r.ranges == (n >= kFrameJobsRangeMinItems ? 1u : 0u));
		if(n < kFrameJobsRangeMinItems)
			CHECK(r.rangeItems[0] == n && book.bySlot[0].load() == (int)n);   // a plain loop on the job's thread
	}
}

// R10: a help ticket taken after the range closed runs nothing (counted late)
static void TestRangeLateHelper()
{
	FrameJobs pool;
	FrameJobs::Options o;
	o.workers = 2;
	o.help = kFrameJobsHelpAll;
	o.testHelperDelayMs = 40;   // the worker holds the ticket this long before it registers
	std::string why;
	CHECK(pool.start(o, why));
	std::vector<float> out(12, 0.0f);
	RangeBook book(12);
	FrameJob job("late");
	// 2 ms an item: the idle worker takes the ticket at once (and then waits 40 ms); the job's thread and the joining
	// thread end the range in about 12 ms
	const FrameJob::RangeFn item = [&out, &book](size_t i, size_t slot) { PureItem(i, slot, 2, 0.5f, out, book, 2000); };
	pool.fork(job, [&item](FrameJob& j) { j.range(12, item); });
	const FrameJobResult& r = pool.join(job);
	CHECK(r.ran && r.ranges == 1 && r.rangeItems[2] == 0);
	Sleep(150);   // the worker's delay ends: it finds the range closed
	const FrameJobs::Counts c = pool.counts();
	CHECK(c.helpTickets == 1 && c.helpLate == 1 && c.workerHelps == 0);
	CHECK(book.once());
	printf("range late helper: tickets %llu, late %llu, worker helps %llu\n", (unsigned long long)c.helpTickets,
	       (unsigned long long)c.helpLate, (unsigned long long)c.workerHelps);
}

// An item that throws stops the range; the job's thread rethrows the failure of the LOWEST index, whatever the timing
static void TestRangeThrow()
{
	FrameJobs pool;
	FrameJobs::Options o;
	o.workers = 2;
	o.help = kFrameJobsHelpAll;
	o.jitter = true;
	std::string why;
	CHECK(pool.start(o, why));
	int lowest = 0, runs = 0;
	for(int k = 0; k < 30; ++k)
	{
		std::string caught;
		FrameJob job("thrower-range");
		pool.fork(job, [&caught](FrameJob& j) {
			try
			{
				j.range(32, [](size_t i, size_t) {
					SpinUs(30);
					if(i == 9 || i == 21 || i == 30)
						throw std::runtime_error("item " + std::to_string(i));
				});
			}
			catch(const std::runtime_error& e)
			{
				caught = e.what();
			}
		});
		const FrameJobResult& r = pool.join(job);
		CHECK(r.ran && !r.failed);
		++runs;
		if(caught == "item 9")
			++lowest;
	}
	CHECK(lowest == runs);
	// uncaught in the job: the job fails with it (its LOUD line); a plain loop (3 items) throws its first
	FrameJob job("thrower-range-2");
	pool.fork(job, [](FrameJob& j) {
		j.range(40, [](size_t i, size_t) {
			if(i == 4 || i == 33)
				throw std::runtime_error("range item " + std::to_string(i));
		});
	});
	const FrameJobResult& r2 = pool.join(job);
	CHECK(r2.failed && !r2.lines.empty() && r2.lines.back().find("range item 4") != std::string::npos);
	std::string small;
	pool.fork(job, [&small](FrameJob& j) {
		try
		{
			j.range(3, [](size_t i, size_t) {
				if(i >= 1)
					throw std::runtime_error("small " + std::to_string(i));
			});
		}
		catch(const std::exception& e)
		{
			small = e.what();
		}
	});
	CHECK(!pool.join(job).failed && small == "small 1");
	printf("range throw: %d of %d runs reported item 9 (items 9, 21, 30 throw)\n", lowest, runs);
}

// R10: the close waits for a helper inside an item (range_close_ms); when range() returns, every item has ended
static void TestRangeCloseWaits()
{
	FrameJobs pool;
	FrameJobs::Options o;
	o.workers = 1;
	o.help = kFrameJobsHelpJoin;
	std::string why;
	CHECK(pool.start(o, why));
	bool seen = false;
	for(int attempt = 0; attempt < 8 && !seen; ++attempt)
	{
		std::atomic<int> ended[8];
		for(std::atomic<int>& e : ended)
			e.store(0);
		bool allEnded = false;
		FrameJob job("close");
		pool.fork(job, [&ended, &allEnded](FrameJob& j) {
			SpinUs(3000);   // the render thread is asleep at the join when the range opens
			j.range(8, [&ended](size_t i, size_t slot) {
				if(slot != 0)
					Sleep(40);   // a helper inside its item while the job's thread runs out of items
				else
					SpinUs(300);
				ended[i].store(1);
			});
			allEnded = true;
			for(std::atomic<int>& e : ended)
				allEnded = allEnded && e.load() == 1;
		});
		SpinUs(300);
		const FrameJobResult& r = pool.join(job);
		CHECK(r.ran && !r.failed && allEnded);
		if(r.rangeItems[1] > 0 && !r.inlineRun)
		{
			seen = true;
			CHECK(r.rangeCloseMaxMs > 10.0);   // it waited for the helper's 40-ms item
			CHECK(r.joinHelpMs >= 35.0);       // the joining thread's time in items ...
			CHECK(r.joinWaitMs < r.jobMs);     // ... is not counted as asleep
			printf("range close waits: close %.1f ms (max %.1f), join help %.1f ms, join wait %.1f ms, job %.1f ms\n",
			       r.rangeCloseMs, r.rangeCloseMaxMs, r.joinHelpMs, r.joinWaitMs, r.jobMs);
		}
	}
	CHECK(seen);
}

// stop() while a range is open: the range ends with its registered helpers, every item once; afterwards the pool has no
// worker, the next job runs inline at its join and its range is a plain loop (no helper possible)
static void TestRangeStop()
{
	FrameJobs pool;
	FrameJobs::Options o;
	o.workers = 2;
	o.help = kFrameJobsHelpAll;
	std::string why;
	CHECK(pool.start(o, why));
	std::vector<int> runs(64, 0);
	FrameJob job("stopped");
	pool.fork(job, [&runs](FrameJob& j) {
		j.range(64, [&runs](size_t i, size_t) {
			Sleep(1);
			runs[i]++;
		});
	});
	Sleep(10);
	pool.stop();   // joins the workers: the job's worker ends its range and its job, a helper its items
	CHECK(pool.workers() == 0);
	const FrameJobResult& r = pool.join(job);
	CHECK(r.ran && !r.failed && r.rangeItems[0] + r.rangeItems[1] + r.rangeItems[2] == 64);
	bool once = true;
	for(int x : runs)
		once = once && x == 1;
	CHECK(once);
	std::vector<int> runs2(16, 0);
	pool.fork(job, [&runs2](FrameJob& j) { j.range(16, [&runs2](size_t i, size_t slot) { runs2[i] += slot == 0 ? 1 : 100; }); });
	const FrameJobResult& r2 = pool.join(job);
	CHECK(r2.inlineRun && r2.ranges == 0 && r2.rangeItems[0] == 16);
	once = true;
	for(int x : runs2)
		once = once && x == 1;
	CHECK(once);
}

// FrameJob::runRange outside a job is the plain loop (slot 0); range() on a job from outside its function is a misuse
// (counted, LOUD) and runs as a plain loop
static void TestRangeOutsideJob()
{
	FrameJobsSetOwnerChecksFatal(false);
	std::vector<int> a(9, 0);
	FrameJob::runRange(9, [&a](size_t i, size_t slot) { a[i] += slot == 0 ? 1 : 100; });
	CHECK(std::count(a.begin(), a.end(), 1) == 9);
	CHECK(FrameJob::current() == nullptr);
	FrameJobs pool;
	FrameJobs::Options o;
	o.workers = 1;
	o.help = kFrameJobsHelpAll;
	std::string why;
	CHECK(pool.start(o, why));
	FrameJob job("outside");
	FrameJob* seen = nullptr;
	pool.fork(job, [&seen](FrameJob&) {
		Sleep(30);
		seen = FrameJob::current();
	});
	const uint64_t m0 = pool.counts().misuses;
	std::vector<int> b(9, 0);
	job.range(9, [&b](size_t i, size_t slot) { b[i] += slot == 0 ? 1 : 100; });   // the render thread, not the job's function
	CHECK(std::count(b.begin(), b.end(), 1) == 9);
	CHECK(pool.counts().misuses == m0 + 1);
	pool.join(job);
	CHECK(seen == &job);
	FrameJobsTakeLoudLines();
}

// ---- ticket 5570 (W4): the helping join (the Architect's design 3, architect-2026-12-12-record-on-worker.md section 4) ----

// Spins (with short sleeps) until f reaches want, at most ms; false on timeout (a failing-first build must not hang).
static bool WaitFlag(const std::atomic<int>& f, int want, int ms = 3000)
{
	for(int waited = 0; f.load() < want; ++waited)
	{
		if(waited >= ms)
			return false;
		Sleep(1);
	}
	return true;
}

// W4: a join that would wait (its job runs on a worker) runs the named queued jobs on the joining thread first, in the
// pool's queue order (not the list's), each exactly once, under the owners' rule (the helped job may call its own module);
// only then it waits. The helped jobs' own joins do not wait and say helpedRun; their lines come at their joins.
static void TestHelpingJoin()
{
	FrameJobs pool;
	FrameJobs::Options o;
	o.workers = 1;
	std::string why;
	CHECK(pool.start(o, why));
	const DWORD self = GetCurrentThreadId();
	FrameJobOwner owU("test-U"), owT("test-T"), owE("test-E");
	FrameJob u("U"), t("T"), e("E");
	std::atomic<int> uStarted{0}, release{0}, runsT{0}, runsE{0}, runsU{0};
	std::atomic<DWORD> thU{0}, thT{0}, thE{0};
	std::string order;
	bool tMay = false, eMay = false;
	pool.fork(u, [&](FrameJob&) {
		runsU++;
		thU = GetCurrentThreadId();
		uStarted = 1;
		WaitFlag(release, 1);   // ends once the help has run both (else after 3 s: the failing-first stub)
	}, {&owU});
	CHECK(WaitFlag(uStarted, 1));   // the one worker runs U: E and T stay queued
	pool.fork(e, [&](FrameJob& j) {
		runsE++;
		thE = GetCurrentThreadId();
		order += 'E';
		eMay = owE.mayCall("E's own module (test)");
		j.log("e line");
	}, {&owE});
	pool.fork(t, [&](FrameJob& j) {
		runsT++;
		thT = GetCurrentThreadId();
		order += 'T';
		tMay = owT.mayCall("T's own module (test)");
		j.log("t line");
		if(runsE.load() == 1)
			release = 1;
	}, {&owT});
	const uint64_t v0 = FrameJobsOwnerViolations();
	const FrameJobResult& ru = pool.join(u, {&t, &e});   // the list's order is T, E; the queue's is E, T
	CHECK(ru.ran && !ru.inlineRun && !ru.helpedRun);
	CHECK(ru.helpedJobs == 2);
	CHECK(ru.helpJobsMs >= 0.0);
	CHECK(runsU == 1 && thU.load() != self);
	CHECK(runsE == 1 && runsT == 1);
	CHECK(thE.load() == self && thT.load() == self);
	CHECK(order == "ET");
	CHECK(tMay && eMay);
	CHECK(FrameJobsOwnerViolations() == v0);
	CHECK(owT.owned() && owE.owned());   // owned until their own joins
	CHECK(!owU.owned());
	const FrameJobResult& rt = pool.join(t);
	CHECK(rt.ran && rt.helpedRun && !rt.inlineRun && rt.joinWaitMs == 0.0 && rt.helpedJobs == 0);
	CHECK(rt.lines.size() == 1 && rt.lines[0] == "t line");
	CHECK(!owT.owned());
	const FrameJobResult& re = pool.join(e);
	CHECK(re.ran && re.helpedRun && !re.inlineRun && re.joinWaitMs == 0.0);
	CHECK(re.lines.size() == 1 && re.lines[0] == "e line");
	CHECK(!owE.owned());
	CHECK(runsE == 1 && runsT == 1 && runsU == 1);   // a helped job is not run again by its join
	const FrameJobs::Counts c = pool.counts();
	CHECK(c.forks == 3 && c.workerRuns == 1 && c.inlineRuns == 0);
	CHECK(c.helpedRuns == 2 && c.helpingJoins == 1);
	// the next fork of a helped job is a fresh job: no helpedRun from the frame before
	pool.fork(t, [](FrameJob&) {});
	const FrameJobResult& rt2 = pool.join(t);
	CHECK(rt2.ran && !rt2.helpedRun);
}

// W4 with R4's claim: a help that comes after a worker's claim runs nothing (the job runs once, on its worker, and its join
// waits for it as always); a join that would not wait helps nobody (its job queued: R4 runs it here; its job already done).
static void TestHelpAfterClaim()
{
	const DWORD self = GetCurrentThreadId();
	{
		FrameJobs pool;
		FrameJobs::Options o;
		o.workers = 2;
		std::string why;
		CHECK(pool.start(o, why));
		FrameJob u("U"), x("X"), t("T");
		std::atomic<int> uStarted{0}, xStarted{0}, release{0}, runsX{0}, runsT{0};
		std::atomic<DWORD> thX{0}, thT{0};
		pool.fork(u, [&](FrameJob&) {
			uStarted = 1;
			WaitFlag(release, 1);
		});
		CHECK(WaitFlag(uStarted, 1));
		pool.fork(x, [&](FrameJob&) {
			runsX++;
			thX = GetCurrentThreadId();
			xStarted = 1;
			WaitFlag(release, 1);
		});
		CHECK(WaitFlag(xStarted, 1));   // the second worker has claimed X
		pool.fork(t, [&](FrameJob&) {   // both workers busy: T stays queued
			runsT++;
			thT = GetCurrentThreadId();
			release = 1;
		});
		const FrameJobResult& ru = pool.join(u, {&x, &t});
		CHECK(ru.ran && !ru.inlineRun && ru.helpedJobs == 1);
		CHECK(runsT == 1 && thT.load() == self);
		const FrameJobResult& rx = pool.join(x);
		CHECK(rx.ran && !rx.helpedRun && !rx.inlineRun);
		CHECK(runsX == 1 && thX.load() != self);
		CHECK(pool.join(t).helpedRun);
		const FrameJobs::Counts c = pool.counts();
		CHECK(c.workerRuns == 2 && c.helpedRuns == 1 && c.helpingJoins == 1);
	}
	{
		// no workers: the join claims its own job (R4) and helps nobody; the named job runs at its own join
		FrameJobs pool;
		FrameJobs::Options o;
		o.workers = 0;
		std::string why;
		CHECK(pool.start(o, why));
		FrameJob u("U"), t("T");
		int runsT = 0;
		pool.fork(u, [](FrameJob&) {});
		pool.fork(t, [&runsT](FrameJob&) { runsT++; });
		const FrameJobResult& ru = pool.join(u, {&t});
		CHECK(ru.inlineRun && ru.helpedJobs == 0 && runsT == 0);
		const FrameJobResult& rt = pool.join(t);
		CHECK(rt.inlineRun && !rt.helpedRun && runsT == 1);
		CHECK(pool.counts().helpedRuns == 0);
	}
	{
		// U already done on the worker: the join does not wait, so it helps nobody
		FrameJobs pool;
		FrameJobs::Options o;
		o.workers = 1;
		std::string why;
		CHECK(pool.start(o, why));
		FrameJob u("U"), b("B"), t("T");
		std::atomic<int> uDone{0}, bStarted{0}, release{0};
		int runsT = 0;
		pool.fork(u, [&](FrameJob&) { uDone = 1; });
		CHECK(WaitFlag(uDone, 1));
		Sleep(20);   // the worker marks U done under the lock right after the function
		pool.fork(b, [&](FrameJob&) {
			bStarted = 1;
			WaitFlag(release, 1);
		});
		CHECK(WaitFlag(bStarted, 1));
		pool.fork(t, [&runsT](FrameJob&) { runsT++; });   // queued behind the busy worker
		const FrameJobResult& ru = pool.join(u, {&t});
		CHECK(ru.ran && !ru.inlineRun && ru.helpedJobs == 0 && runsT == 0);
		release = 1;
		pool.join(b);
		const FrameJobResult& rt = pool.join(t);
		CHECK(rt.ran && !rt.helpedRun && runsT == 1);
	}
}

// W4 under the jitter of R8 (sleeps at each fork, before each claim and before each help): design 3's frame shape (U the
// units' job; T and E forked at the record point; M after T's join), every join that may wait helping the named jobs. Over
// many frames every job runs exactly once per frame (none lost, none twice) and its output is the serial one, whichever
// path ran it; the worker and the helped paths both occur (U's length varies by frame, 0.5-8 ms, so that the units' join
// finds U still running on some frames; with 1 worker T and E then wait in the queue behind it). Returns the helped runs.
static uint64_t TestHelpJitter(int workers, uint32_t seed)
{
	const int frames = 200;
	enum
	{
		kU,
		kT,
		kE,
		kM,
		kJobs
	};
	std::vector<std::atomic<int>> runs((size_t)frames * kJobs);
	for(std::atomic<int>& r : runs)
		r = 0;
	std::vector<uint64_t> out((size_t)frames * kJobs, 0), serial((size_t)frames * kJobs, 0);
	auto work = [](int frame, int job) {
		uint64_t h = 1469598103934665603ull ^ (uint64_t)(frame * 31 + job);
		for(int i = 0; i < 200; ++i)
			h = (h ^ (uint64_t)i) * 1099511628211ull;
		return h;
	};
	for(int f = 0; f < frames; ++f)
		for(int j = 0; j < kJobs; ++j)
			serial[(size_t)f * kJobs + j] = work(f, j);
	FrameJobs pool;
	FrameJobs::Options o;
	o.workers = workers;
	o.jitter = true;
	o.seed = seed;
	std::string why;
	CHECK(pool.start(o, why));
	FrameJob jU("U"), jT("T"), jE("E"), jM("M");
	FrameJob* const jobs[kJobs] = {&jU, &jT, &jE, &jM};
	uint64_t paths[3] = {0, 0, 0};   // worker, inline at its own join, helped
	auto forkJob = [&](int f, int j, int spinUs) {
		pool.fork(*jobs[j], [&, f, j, spinUs](FrameJob&) {
			runs[(size_t)f * kJobs + j]++;
			SpinUs(spinUs);
			out[(size_t)f * kJobs + j] = work(f, j);
		});
	};
	auto note = [&](const FrameJobResult& r) { paths[r.helpedRun ? 2 : r.inlineRun ? 1 : 0]++; };
	for(int f = 0; f < frames; ++f)
	{
		forkJob(f, kU, 500 + 2500 * (f % 4));
		forkJob(f, kT, 300);
		forkJob(f, kE, 600);
		note(pool.join(jU, {&jT, &jE}));
		note(pool.join(jT, {&jE}));
		forkJob(f, kM, 400);
		note(pool.join(jM, {&jE}));
		note(pool.join(jE));
	}
	int bad = 0;
	for(size_t i = 0; i < runs.size(); ++i)
		if(runs[i].load() != 1)
			++bad;
	CHECK(bad == 0);
	CHECK(out == serial);
	const FrameJobs::Counts c = pool.counts();
	CHECK(c.forks == (uint64_t)frames * kJobs);
	CHECK(c.workerRuns + c.inlineRuns + c.helpedRuns == (uint64_t)frames * kJobs);
	CHECK(paths[0] == c.workerRuns && paths[1] == c.inlineRuns && paths[2] == c.helpedRuns);
	CHECK(c.workerRuns > 0);
	printf("help jitter: %d workers, %d frames, worker %llu, inline %llu, helped %llu, helping joins %llu\n", workers, frames,
	       (unsigned long long)c.workerRuns, (unsigned long long)c.inlineRuns, (unsigned long long)c.helpedRuns,
	       (unsigned long long)c.helpingJoins);
	return c.helpedRuns;
}

// ---- ticket 5570 (W8): the thread-local log collector for RNote (srv_render_common.h) ---------------------------------

static std::mutex g_capMu;
static std::vector<std::string> g_cap;   // the host's callback: RNote lines as server.log would get them ("render: ...")

static void Capture(const char* line)
{
	std::lock_guard<std::mutex> lk(g_capMu);
	g_cap.push_back(line);
}

static std::vector<std::string> Captured()
{
	std::lock_guard<std::mutex> lk(g_capMu);
	return g_cap;
}

// W8: lines of two jobs on two workers are held on their threads while the jobs run (nothing reaches the log), and reach
// it after the joins, each job's in its own order, where the render thread flushes them; a line the render thread writes
// meanwhile goes out at once. A job that throws loses nothing it logged before the throw. A job helped onto the render
// thread (W4) collects too. Nested scopes restore the outer one; a flush inside a scope goes into that scope. The cap.
static void TestLogCollector()
{
	{
		std::lock_guard<std::mutex> lk(g_capMu);
		g_cap.clear();
	}
	LogOpen(nullptr, &Capture);   // no render.log: the host's callback only, written on the calling thread (no writer)
	const DWORD self = GetCurrentThreadId();
	{
		FrameJobs pool;
		FrameJobs::Options o;
		o.workers = 2;
		std::string why;
		CHECK(pool.start(o, why));
		FrameJob a("A"), b("B");
		LogCollector ca, cb;
		std::atomic<int> logged{0}, release{0};
		std::atomic<DWORD> tha{0}, thb{0};
		pool.fork(a, [&](FrameJob&) {
			LogCollectScope s(ca);
			tha = GetCurrentThreadId();
			for(int i = 0; i < 3; ++i)
				RNote("job A line %d", i);
			RLog("job A rlog");   // render.log only (none here): collected, flushed, not in the callback
			logged++;
			WaitFlag(release, 1);
		});
		pool.fork(b, [&](FrameJob&) {
			LogCollectScope s(cb);
			thb = GetCurrentThreadId();
			for(int i = 0; i < 3; ++i)
				RNote("job B line %d", i);
			logged++;
			WaitFlag(release, 1);
		});
		CHECK(WaitFlag(logged, 2));
		CHECK(tha.load() != self && thb.load() != self && tha.load() != thb.load());   // two workers, at once
		CHECK(Captured().empty());   // held on the jobs' threads
		CHECK(LogCollecting() == nullptr);   // the render thread has no scope
		RNote("render thread between");
		CHECK(Captured().size() == 1);
		release = 1;
		pool.join(b);   // B's join first: the order of the log is the flushes' order
		CHECK(Captured().size() == 1);   // joined, not flushed: still held
		CHECK(LogCollectFlush(cb) == 3);
		pool.join(a);
		CHECK(ca.lines.size() == 4 && !ca.lines.empty() && ca.lines[0].at.wYear != 0 && !ca.lines[3].note);
		CHECK(LogCollectFlush(ca) == 4);
		CHECK(ca.lines.empty() && cb.lines.empty());
		const std::vector<std::string> want = {"render: render thread between", "render: job B line 0", "render: job B line 1",
		                                       "render: job B line 2", "render: job A line 0", "render: job A line 1",
		                                       "render: job A line 2"};
		CHECK(Captured() == want);
	}
	{
		// a job that throws: what it logged before the throw is kept and flushed after the join
		{
			std::lock_guard<std::mutex> lk(g_capMu);
			g_cap.clear();
		}
		FrameJobs pool;
		FrameJobs::Options o;
		o.workers = 1;
		std::string why;
		CHECK(pool.start(o, why));
		FrameJob c("C");
		LogCollector cc;
		pool.fork(c, [&cc](FrameJob&) {
			LogCollectScope s(cc);
			RNote("job C before the throw");
			throw std::runtime_error("boom 5570");
		});
		const FrameJobResult& r = pool.join(c);
		CHECK(r.failed);
		CHECK(Captured().empty());
		CHECK(LogCollectFlush(cc) == 1);
		const std::vector<std::string> want = {"render: job C before the throw"};
		CHECK(Captured() == want);
		CHECK(LogCollecting() == nullptr);
	}
	{
		// W4 + W8: a job helped onto the render thread collects into its own collector, not into the log
		{
			std::lock_guard<std::mutex> lk(g_capMu);
			g_cap.clear();
		}
		FrameJobs pool;
		FrameJobs::Options o;
		o.workers = 1;
		std::string why;
		CHECK(pool.start(o, why));
		FrameJob u("U"), e("E");
		LogCollector ce;
		std::atomic<int> uStarted{0}, release{0};
		std::atomic<DWORD> the{0};
		pool.fork(u, [&](FrameJob&) {
			uStarted = 1;
			WaitFlag(release, 1);
		});
		CHECK(WaitFlag(uStarted, 1));
		pool.fork(e, [&](FrameJob&) {
			LogCollectScope s(ce);
			the = GetCurrentThreadId();
			RNote("job E helped");
			release = 1;
		});
		pool.join(u, {&e});
		CHECK(the.load() == self);
		CHECK(Captured().empty());
		CHECK(pool.join(e).helpedRun);
		CHECK(LogCollectFlush(ce) == 1);
		CHECK(Captured().size() == 1);
	}
	{
		// nesting on one thread: the inner scope restores the outer; a flush inside a scope goes into it
		{
			std::lock_guard<std::mutex> lk(g_capMu);
			g_cap.clear();
		}
		LogCollector outer;
		{
			LogCollectScope so(outer);
			CHECK(LogCollecting() == &outer);
			RNote("o1");
			LogCollector inner;
			{
				LogCollectScope si(inner);
				CHECK(LogCollecting() == &inner);
				RNote("i1");
			}
			CHECK(LogCollecting() == &outer);
			CHECK(LogCollectFlush(inner) == 1);   // into outer, after o1
			RNote("o2");
		}
		CHECK(LogCollecting() == nullptr);
		CHECK(Captured().empty());
		CHECK(LogCollectFlush(outer) == 3);
		const std::vector<std::string> want = {"render: o1", "render: i1", "render: o2"};
		CHECK(Captured() == want);
	}
	{
		// the cap: kLogCollectMaxLines kept, the rest counted and said in one LOUD line after them
		{
			std::lock_guard<std::mutex> lk(g_capMu);
			g_cap.clear();
		}
		LogCollector big;
		{
			LogCollectScope s(big);
			for(size_t i = 0; i < kLogCollectMaxLines + 4; ++i)
				RNote("cap %zu", i);
		}
		CHECK(big.lines.size() == kLogCollectMaxLines && big.dropped == 4);
		CHECK(LogCollectFlush(big) == kLogCollectMaxLines + 1);
		const std::vector<std::string> got = Captured();
		CHECK(got.size() == kLogCollectMaxLines + 1);
		CHECK(!got.empty() && got.back().find("LOUD") != std::string::npos && got.back().find(" 4 ") != std::string::npos);
		CHECK(got.size() > 1 && got[kLogCollectMaxLines - 1] == "render: cap " + std::to_string(kLogCollectMaxLines - 1));
		CHECK(big.dropped == 0 && big.lines.empty());
	}
	LogOpen(nullptr, nullptr);
}

static int Child(const char* which)
{
	if(!strcmp(which, "frozen-fatal"))
	{
		// ticket 5250: a user's own check (the units' frozen caches) reports through the pool: fatal with the checks on
		FrameJobsSetOwnerChecksFatal(true);
		FrameJobsReportViolation("LOUD: units: ModulePose::model (child) changes a cache frozen while a range is open (ticket 5250)");
		printf("child frozen-fatal: not fatal\n");
		return 2;
	}
	if(!strcmp(which, "writer-fatal"))
	{
		FrameJobsSetOwnerChecksFatal(true);
		FrameJobsOneWriter w("the child section");
		std::atomic<int> held{0};
		std::thread a([&]() {
			w.claim("child thread a");   // held until the process ends
			held.store(1);
			Sleep(INFINITE);
		});
		a.detach();
		while(held.load() == 0)
			Sleep(1);
		w.claim("child thread b");   // fatal: the process ends here
		printf("child writer-fatal: not fatal\n");
		return 2;
	}
	if(!strcmp(which, "owner-fatal") || !strcmp(which, "owner-counted"))
	{
		const bool fatal = !strcmp(which, "owner-fatal");
		FrameJobsSetOwnerChecksFatal(fatal);
		FrameJobs pool;
		FrameJobs::Options o;
		o.workers = 0;
		std::string why;
		pool.start(o, why);
		FrameJobOwner ow("units");
		FrameJob job("child");
		pool.fork(job, [](FrameJob&) {}, {&ow});
		const bool ok = ow.mayCall("UnitsHost::drawPass (child)");   // fatal: the process ends here
		pool.join(job);
		printf("child %s: mayCall %s, violations %llu\n", which, ok ? "allowed" : "refused", (unsigned long long)FrameJobsOwnerViolations());
		return ok ? 2 : 0;
	}
	if(!strcmp(which, "join-thread"))
	{
		FrameJobsSetOwnerChecksFatal(true);
		FrameJobs pool;
		FrameJobs::Options o;
		o.workers = 0;
		std::string why;
		pool.start(o, why);
		FrameJob job("child");
		pool.fork(job, [](FrameJob&) {});
		std::thread t([&pool, &job]() { pool.join(job); });   // fatal: the process ends here
		t.join();
		printf("child join-thread: not fatal\n");
		return 2;
	}
	fprintf(stderr, "frame_jobs_test: unknown child %s\n", which);
	return 64;
}

int main(int argc, char** argv)
{
	setvbuf(stdout, nullptr, _IONBF, 0);
	if(argc == 3 && !strcmp(argv[1], "--child"))
		return Child(argv[2]);
	if(argc != 1)
	{
		fprintf(stderr, "usage: frame_jobs_test.exe [--child owner-fatal|owner-counted|join-thread|writer-fatal|frozen-fatal]\n");
		return 64;
	}
	TestKey();
	TestLines();
	TestThrow();
	TestAlwaysJoined();
	TestOwnerChecks();
	TestOneWriter();
	TestPriority();
	TestMxcsr();
	TestCounters();
	TestChurn();
	TestDeterminism();
	TestHelpKey();              // ticket 5250
	TestRangeOutsideJob();
	TestRangeSizes();
	TestRangeLateHelper();
	TestRangeThrow();
	TestRangeCloseWaits();
	TestRangeStop();
	TestRangeDeterminism();
	TestHelpingJoin();          // ticket 5570 (W4, W8)
	TestHelpAfterClaim();
	{
		const uint64_t helped = TestHelpJitter(1, 0x5570) + TestHelpJitter(2, 0x5571);
		CHECK(helped > 0);   // the helped path occurred under jitter
	}
	TestLogCollector();
	TestStallArming();          // ticket 0922
	TestBusyWatchQuiet();
	TestBusyWatchRenderThread();
	TestBusyWatchJob(1, true);  // the worker path (0916's: the render thread waits in the join)
	TestBusyWatchJob(1, false);
	TestBusyWatchJob(0, true);  // the inline path (render_frame_jobs=0, 2-core machines)
	TestBusyWatchJob(0, false);
	if(g_fails)
	{
		printf("frame_jobs_test: FAILED: %d of %d checks\n", g_fails, g_checks);
		return 1;
	}
	printf("frame_jobs_test: OK (%d checks)\n", g_checks);
	return 0;
}
