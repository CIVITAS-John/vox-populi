// srv_models_poll_job.h - ticket 5708: the model module's poll (the model tap reader's poll and the layer's accept of the
// new tap frame) as a frame job of the scene's pool. Written 2026-12-17 for this repository (GPL-3.0-or-later).
//
// Why (research/08-performance/server-models-frame-cost.md 6.1): with ServerCities or ServerLandmarks on, the server's
// prepare pass (woken by <base>.Tap, ticket 0713) runs the module's poll on the render thread; its accept takes 0.9 ms a
// frame on oldpc (1.5 ms on the laptop). The EXE publishes its next camera 0.9 ms after its present on oldpc, while that
// pass still runs, so the camera's pass starts on average 0.78 ms late (the "wake" of split5532). Forked as a job, the poll
// runs on a pool worker; the render thread is free for the camera at once and joins the job before the module's first use
// in the drawing pass (beginFrame, before the water's reflection and the models stage). The camera's pass meanwhile runs
// decide, the slot, the draw head, the fog and the terrain.
//
// What this class does: one job slot, its log collector (W8) and its counters. The scene (srv_render_scene.cpp) decides
// where it forks and joins; the rules it keeps there (6.2 of the research file):
//   - every call into the module from the render thread joins first (Scene::modelsJoined; the only fork site is the
//     poll), so no thread ever enters the module while the job owns it (R2 by construction: one accessor);
//   - the join applies the job's result (the poll's "changed" sets the scene dirty) and writes the job's log lines after
//     the join, in their order (R6 through LogCollectScope);
//   - a job that threw is reported at its join (the poll's exception, rethrown by the scene as before: the render loop
//     ends with it);
//   - a second fork while one is in flight joins it first (at the fork site, counted);
//   - with 0 pool workers the scene does not fork: the poll stays where it was (no reordering without a gain).
// The pool's rules R1-R9 (srv_frame_jobs.h) hold except one, by design: the job is forked by one pass (the prepare pass)
// and joined by the next (the camera's pass), not inside one pass. R3 still holds (always joined, before any use; the
// scene's destructor and releaseDevice join it); R1 holds (the closure captures the module pointer and one clock value).
// No D3D here: the class depends on the pool and the log collector only, so its tests build without c5render.
#pragma once
#include "srv_frame_jobs.h"
#include "srv_render_common.h"

#include <algorithm>
#include <functional>
#include <string>
#include <vector>

namespace srvrender {

class ModelsPollJob
{
public:
	// Where a join happened (the 1 s line's at_* counters): the fork site (a job still in flight at the next poll), decide (a
	// redraw of the camera already drawn: the poll's "changed" decides it), beginFrame (the drawing pass's first use: the
	// one that should take them all), the 1 s lines, idle (the module's library preparation outside the job), and any other
	// call into the module (configure, device, load, feed, tests).
	enum Site
	{
		kAtFork = 0,
		kAtDecide = 1,
		kAtBegin = 2,
		kAtLine = 3,
		kAtIdle = 4,
		kAtOther = 5,
		kSites = 6
	};
	static const char* siteName(int s)
	{
		static const char* const k[kSites] = {"fork", "decide", "begin", "line", "idle", "other"};
		return s >= 0 && s < kSites ? k[s] : "?";
	}
	struct Counts
	{
		uint64_t forks = 0, joins = 0, inlineRuns = 0, workerRuns = 0, failures = 0, changed = 0;
		uint64_t at[kSites] = {0, 0, 0, 0, 0, 0};
		double waitMs = 0, waitMaxMs = 0;   // the render thread's wait at the joins (asleep; 0 for an inline run)
		double jobMs = 0, jobMaxMs = 0;     // the jobs' own time, on whichever thread ran them
		void add(const FrameJobResult& r, int site, bool chg)
		{
			joins++;
			if(site >= 0 && site < kSites)
				at[site]++;
			if(r.inlineRun || r.helpedRun)
				inlineRuns++;
			else if(r.ran)
				workerRuns++;
			if(r.failed)
				failures++;
			if(chg)
				changed++;
			waitMs += r.joinWaitMs;
			waitMaxMs = (std::max)(waitMaxMs, r.joinWaitMs);
			jobMs += r.jobMs;
			jobMaxMs = (std::max)(jobMaxMs, r.jobMs);
		}
	};
	// What a join hands back to the scene.
	struct Joined
	{
		bool joined = false;    // a job was in flight and is joined now
		bool changed = false;   // the poll's result (the scene sets itself dirty)
		bool failed = false;    // the job threw
		std::string why;        // the pool's line of the failure
	};

	ModelsPollJob() {}
	ModelsPollJob(const ModelsPollJob&) = delete;
	ModelsPollJob& operator=(const ModelsPollJob&) = delete;
	// R3: a job in flight is joined here (its pool must still live: the scene declares the pool before this object)
	~ModelsPollJob()
	{
		if(m_inFlight && m_pool)
			join(*m_pool, kAtOther);
	}

	bool inFlight() const { return m_inFlight; }

	// Forks poll() (which returns the poll's "changed") on pool. A job still in flight is joined first (kAtFork) and its
	// result returned through `before` (the caller applies it as at any join). R1: poll's captures are its inputs.
	void fork(FrameJobs& pool, std::function<bool()> poll, Joined* before = nullptr)
	{
		if(m_inFlight)
		{
			const Joined j = join(pool, kAtFork);
			if(before)
				*before = j;
		}
		m_changed = false;
		m_inFlight = true;
		m_pool = &pool;
		total.forks++;
		sec.forks++;
		LogCollector* log = &m_log;
		bool* changed = &m_changed;
		pool.fork(m_job, [log, changed, poll](FrameJob&) {
			LogCollectScope scope(*log);   // W8: the module's RNote / RLog lines, written after the join in their order
			*changed = poll();
		});
	}

	// Joins the job in flight (nothing when none: joined false). Writes its log lines (and the pool's LOUD lines) after it.
	Joined join(FrameJobs& pool, int site)
	{
		Joined out;
		if(!m_inFlight)
			return out;
		m_inFlight = false;
		const FrameJobResult& r = pool.join(m_job);
		m_pool = nullptr;
		LogCollectFlush(m_log);
		for(const std::string& l : r.lines)
			RNote("%s", l.c_str());
		for(const std::string& l : FrameJobsTakeLoudLines())
			RNote("%s", l.c_str());
		out.joined = true;
		out.changed = !r.failed && m_changed;
		out.failed = r.failed;
		if(r.failed)
			out.why = r.lines.empty() ? std::string("?") : r.lines.back();
		total.add(r, site, out.changed);
		sec.add(r, site, out.changed);
		return out;
	}

	// The 1 s line's body (without a prefix) of the counters c.
	static std::string line(const Counts& c)
	{
		char b[512];
		_snprintf_s(b, sizeof(b), _TRUNCATE,
		            "forks=%llu joins=%llu worker=%llu inline=%llu failed=%llu changed=%llu wait_ms=%.2f wait_max_ms=%.2f "
		            "job_ms=%.2f job_max_ms=%.2f at_fork=%llu at_decide=%llu at_begin=%llu at_line=%llu at_idle=%llu at_other=%llu",
		            (unsigned long long)c.forks, (unsigned long long)c.joins, (unsigned long long)c.workerRuns,
		            (unsigned long long)c.inlineRuns, (unsigned long long)c.failures, (unsigned long long)c.changed, c.waitMs,
		            c.waitMaxMs, c.jobMs, c.jobMaxMs, (unsigned long long)c.at[kAtFork], (unsigned long long)c.at[kAtDecide],
		            (unsigned long long)c.at[kAtBegin], (unsigned long long)c.at[kAtLine], (unsigned long long)c.at[kAtIdle],
		            (unsigned long long)c.at[kAtOther]);
		return b;
	}

	Counts total, sec;   // since the start; since the last 1 s line (the scene clears sec after writing it)

private:
	// declared before the job slot, so that they outlive it (a slot destroyed while forked joins itself, R3)
	LogCollector m_log;
	bool m_changed = false;   // written by the job only between the fork and the join (handed over by the pool's mutex)
	FrameJobs* m_pool = nullptr;
	bool m_inFlight = false;
	FrameJob m_job{"models poll"};
};

}   // namespace srvrender
