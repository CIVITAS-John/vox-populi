// srv_frame_jobs.cpp - frame jobs (ticket 0711, J1). Rules and what each part enforces: srv_frame_jobs.h.
// Written 2026-11-23 for this repository (GPL-3.0-or-later).
#include "srv_frame_jobs.h"
#include <stdio.h>
#include <algorithm>
#include <exception>
#include <xmmintrin.h>

namespace srvrender {

namespace {

double NowMs()
{
	static const double kMsPerTick = []() {
		LARGE_INTEGER f;
		QueryPerformanceFrequency(&f);
		return 1000.0 / (double)f.QuadPart;
	}();
	LARGE_INTEGER c;
	QueryPerformanceCounter(&c);
	return (double)c.QuadPart * kMsPerTick;
}

std::atomic<bool> g_ownerFatal{false};
std::atomic<uint64_t> g_ownerViolations{0};

// ticket 0922: the progress word's parts
std::atomic<uint64_t> g_jobProgress{0};   // FrameJob::progress steps

struct WorkThread
{
	DWORD id;
	HANDLE h;   // THREAD_QUERY_LIMITED_INFORMATION (QueryThreadCycleTime)
	int refs;
};

std::mutex& WorkMu()
{
	static std::mutex mu;
	return mu;
}

std::vector<WorkThread>& WorkThreads()
{
	static std::vector<WorkThread> v;
	return v;
}

// TEST ONLY stall (FrameJobsArmTestStall)
std::atomic<uint32_t> g_stallMs{0};
std::atomic<bool> g_stallProgress{false};
std::atomic<int64_t> g_stallCountdown{-1};   // job runs left before the stall; -1 disarmed
std::atomic<uint64_t> g_stalls{0};

void MaybeTestStall()
{
	if(g_stallCountdown.load(std::memory_order_relaxed) < 0)
		return;
	if(g_stallCountdown.fetch_sub(1) != 0)
		return;   // not this run (or another thread took the stall)
	const uint32_t ms = g_stallMs.exchange(0);
	if(!ms)
		return;
	if(g_stallProgress.load())
	{
		for(uint32_t done = 0; done < ms; done += 50)
		{
			Sleep((std::min)(50u, ms - done));
			FrameJob::progress(1);
		}
	}
	else
		Sleep(ms);
	g_stalls.fetch_add(1);
}

std::mutex& LoudMu()
{
	static std::mutex mu;
	return mu;
}

std::vector<std::string>& LoudLines()
{
	static std::vector<std::string> lines;
	return lines;
}

// A LOUD line: stderr at once, kept for the host's log (at most 256 kept between two takes). Fatal: the process ends here.
void Loud(const std::string& line, bool fatal)
{
	fprintf(stderr, "%s\n", line.c_str());
	fflush(stderr);
	{
		std::lock_guard<std::mutex> lk(LoudMu());
		if(LoudLines().size() < 256)
			LoudLines().push_back(line);
	}
	if(fatal)
	{
		fprintf(stderr, "LOUD: frame jobs: FATAL (owner checks are fatal in this run); exit code %d\n", kFrameJobsFatalExit);
		fflush(stderr);
		fflush(stdout);
		TerminateProcess(GetCurrentProcess(), (UINT)kFrameJobsFatalExit);
	}
}

uint32_t XorShift(uint32_t& s)
{
	if(s == 0)
		s = 0x9E3779B9u;
	s ^= s << 13;
	s ^= s >> 17;
	s ^= s << 5;
	return s;
}

thread_local FrameJob* t_current = nullptr;   // ticket 5250: the job this thread runs (FrameJob::current)

}  // namespace

bool ParseFrameJobsHelpKey(const std::string& value, unsigned physicalCores, int& help, std::string& why)
{
	if(value == "auto")
	{
		help = physicalCores <= kFrameJobsHelpAutoAllAbove ? kFrameJobsHelpJoin : kFrameJobsHelpAll;
		return true;
	}
	if(value == "0")
		help = kFrameJobsHelpNone;
	else if(value == "join")
		help = kFrameJobsHelpJoin;
	else if(value == "all")
		help = kFrameJobsHelpAll;
	else
	{
		why = "auto, 0, join or all";
		return false;
	}
	return true;
}

const char* FrameJobsHelpName(int help)
{
	return help == kFrameJobsHelpJoin ? "join" : help == kFrameJobsHelpAll ? "all" : "0";
}

unsigned FrameJobsPhysicalCores()
{
	DWORD len = 0;
	GetLogicalProcessorInformationEx(RelationProcessorCore, nullptr, &len);
	if(!len)
		return 1;
	std::vector<char> buf(len);
	if(!GetLogicalProcessorInformationEx(RelationProcessorCore, reinterpret_cast<PSYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX>(buf.data()), &len))
		return 1;
	unsigned n = 0;
	for(DWORD off = 0; off < len;)
	{
		const SYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX* p = reinterpret_cast<const SYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX*>(buf.data() + off);
		if(!p->Size)
			break;
		if(p->Relationship == RelationProcessorCore)
			++n;
		off += p->Size;
	}
	return n ? n : 1u;
}

void FrameJobsReportViolation(const std::string& line)
{
	g_ownerViolations.fetch_add(1);
	Loud(line, g_ownerFatal.load());
}

bool ParseFrameJobsKey(const std::string& value, unsigned logicalCores, int& workers, std::string& why)
{
	if(value == "auto")
	{
		workers = logicalCores <= 2 ? 0 : kFrameJobsAutoWorkers;
		return true;
	}
	if(value.empty() || value.size() > 2)
	{
		why = "auto, 0 or a number of workers 1.." + std::to_string(kFrameJobsMaxWorkers);
		return false;
	}
	int n = 0;
	for(char c : value)
	{
		if(c < '0' || c > '9')
		{
			why = "auto, 0 or a number of workers 1.." + std::to_string(kFrameJobsMaxWorkers);
			return false;
		}
		n = n * 10 + (c - '0');
	}
	if(n > kFrameJobsMaxWorkers)
	{
		why = "at most " + std::to_string(kFrameJobsMaxWorkers) + " workers";
		return false;
	}
	workers = n;
	return true;
}

unsigned FrameJobsLogicalCores()
{
	const DWORD n = GetActiveProcessorCount(ALL_PROCESSOR_GROUPS);
	return n ? (unsigned)n : 1u;
}

void FrameJob::progress(uint32_t n)
{
	g_jobProgress.fetch_add(n, std::memory_order_relaxed);
}

void FrameJobsAddWorkThread(DWORD threadId)
{
	std::lock_guard<std::mutex> lk(WorkMu());
	for(WorkThread& w : WorkThreads())
		if(w.id == threadId)
		{
			w.refs++;
			return;
		}
	HANDLE h = OpenThread(THREAD_QUERY_LIMITED_INFORMATION, FALSE, threadId);
	if(h)
		WorkThreads().push_back(WorkThread{threadId, h, 1});
}

void FrameJobsRemoveWorkThread(DWORD threadId)
{
	std::lock_guard<std::mutex> lk(WorkMu());
	std::vector<WorkThread>& v = WorkThreads();
	for(size_t i = 0; i < v.size(); ++i)
		if(v[i].id == threadId)
		{
			if(--v[i].refs == 0)
			{
				CloseHandle(v[i].h);
				v.erase(v.begin() + (ptrdiff_t)i);
			}
			return;
		}
}

uint64_t FrameJobsProgressWord()
{
	uint64_t sum = g_jobProgress.load(std::memory_order_relaxed);
	std::lock_guard<std::mutex> lk(WorkMu());
	for(const WorkThread& w : WorkThreads())
	{
		ULONG64 c = 0;
		if(QueryThreadCycleTime(w.h, &c))
			sum += (uint64_t)c;
	}
	return sum;
}

void FrameJobsArmTestStall(uint32_t ms, bool progress, uint32_t afterRuns)
{
	g_stallCountdown.store(-1);
	g_stallProgress.store(progress);
	g_stallMs.store(ms);
	if(ms)
		g_stallCountdown.store((int64_t)afterRuns);
}

uint64_t FrameJobsTestStalls()
{
	return g_stalls.load();
}

void FrameJobsSetOwnerChecksFatal(bool fatal)
{
	g_ownerFatal.store(fatal);
}

bool FrameJobsOwnerChecksFatal()
{
	return g_ownerFatal.load();
}

uint64_t FrameJobsOwnerViolations()
{
	return g_ownerViolations.load();
}

std::vector<std::string> FrameJobsTakeLoudLines()
{
	std::lock_guard<std::mutex> lk(LoudMu());
	std::vector<std::string> out;
	out.swap(LoudLines());
	return out;
}

bool FrameJobOwner::mayCall(const char* what) const
{
	if(m_owned.load(std::memory_order_acquire) == 0)
		return true;
	if(m_runner.load(std::memory_order_acquire) == GetCurrentThreadId())
		return true;   // the owning job itself (a worker, or the render thread running it inline)
	g_ownerViolations.fetch_add(1);
	Loud(std::string("LOUD: frame jobs: ") + (what ? what : "?") + " called while a frame job owns the module " + m_module +
	         " (R2; ticket 0711)",
	     g_ownerFatal.load());
	return false;
}

bool FrameJobsOneWriter::claim(const char* where)
{
	const DWORD self = GetCurrentThreadId();
	DWORD expected = 0;
	if(m_thread.compare_exchange_strong(expected, self, std::memory_order_acq_rel) || expected == self)
	{
		m_depth++;
		return true;
	}
	m_violations.fetch_add(1);
	g_ownerViolations.fetch_add(1);
	Loud(std::string("LOUD: frame jobs: ") + (where ? where : "?") + " writes " + m_what + " while thread " + std::to_string(expected) +
	         " writes it (one writer at a time; MC #12834, ticket 0711)",
	     g_ownerFatal.load());
	return false;
}

void FrameJobsOneWriter::release()
{
	if(--m_depth == 0)
		m_thread.store(0, std::memory_order_release);
}

FrameJob::~FrameJob()
{
	if(m_pool)
		m_pool->join(*this);   // R3
}

FrameJobs::~FrameJobs()
{
	stop();
	std::vector<FrameJob*> left;
	{
		std::lock_guard<std::mutex> lk(m_mu);
		left = m_forked;
	}
	for(FrameJob* j : left)
		join(*j);   // R3: a forked job is never left behind (it runs inline here)
}

bool FrameJobs::start(const Options& o, std::string& why)
{
	stop();
	m_opt = o;
	m_quit = false;
	m_forkRng = o.seed ^ 0xA5A5A5A5u;
	const int n = (std::max)(0, (std::min)(o.workers, kFrameJobsMaxWorkers));
	const unsigned mxcsr = _mm_getcsr();   // R7
	int priority = GetThreadPriority(GetCurrentThread());   // the starter's (the render thread: ABOVE_NORMAL)
	if(priority == THREAD_PRIORITY_ERROR_RETURN)
		priority = THREAD_PRIORITY_NORMAL;
	for(int i = 0; i < n; ++i)
	{
		try
		{
			m_threads.emplace_back(&FrameJobs::workerMain, this, i, mxcsr, priority);
		}
		catch(const std::exception& e)
		{
			why = "frame jobs: worker " + std::to_string(i) + " not started (" + e.what() + "); " + std::to_string(m_threads.size()) +
			      " workers, every other job runs inline at its join";
			std::lock_guard<std::mutex> lk(m_mu);
			m_running = (int)m_threads.size();
			return false;
		}
	}
	std::lock_guard<std::mutex> lk(m_mu);
	m_running = (int)m_threads.size();
	return true;
}

void FrameJobs::stop()
{
	{
		std::lock_guard<std::mutex> lk(m_mu);
		m_quit = true;
		m_running = 0;   // ticket 5250: no new help ticket from here (a range open now finishes with its registered helpers)
	}
	m_cvWork.notify_all();
	for(std::thread& t : m_threads)
		if(t.joinable())
			t.join();
	m_threads.clear();
	std::lock_guard<std::mutex> lk(m_mu);
	m_queue.clear();   // the jobs stay forked (state kQueued): their joins claim them and run them inline
	m_help.clear();    // ticket 5250: tickets nobody took (their ranges are run by their jobs' threads and the joins)
	m_quit = false;
}

void FrameJobs::jitterSleep(uint32_t& state)
{
	const uint32_t ms = XorShift(state) % (uint32_t)(kFrameJobsJitterMaxMs + 1);
	Sleep(ms);
}

void FrameJobs::fork(FrameJob& job, std::function<void(FrameJob&)> fn, std::initializer_list<FrameJobOwner*> owners)
{
	if(job.m_pool)
	{
		{
			std::lock_guard<std::mutex> lk(m_mu);
			m_counts.misuses++;
		}
		Loud(std::string("LOUD: frame jobs: job ") + job.m_name + " forked again before its join; joined first (R3; ticket 0711)", false);
		join(job);
	}
	job.m_fn = std::move(fn);
	job.m_lines.clear();
	job.m_result = FrameJobResult();
	job.m_threw = false;
	job.m_threwWhat.clear();
	job.m_jobMs = 0;
	job.m_rangeStats = FrameJobResult();   // ticket 5250
	job.m_runThread = 0;
	job.m_helped = false;   // ticket 5570
	job.m_ownerCount = 0;
	for(FrameJobOwner* ow : owners)
	{
		if(!ow)
			continue;
		if(job.m_ownerCount == 4)
		{
			Loud(std::string("LOUD: frame jobs: job ") + job.m_name + " names more than 4 owners; the rest are not checked", false);
			break;
		}
		job.m_owners[job.m_ownerCount++] = ow;
		ow->m_runner.store(0, std::memory_order_release);
		ow->m_owned.fetch_add(1, std::memory_order_acq_rel);   // R2: from here until the join
	}
	job.m_mxcsr = _mm_getcsr();   // R7
	job.m_forkThread = GetCurrentThreadId();
	job.m_pool = this;
	{
		std::lock_guard<std::mutex> lk(m_mu);
		job.m_state = FrameJob::kQueued;
		m_forked.push_back(&job);
		if(!m_threads.empty())
			m_queue.push_back(&job);
		m_counts.forks++;
	}
	if(!m_threads.empty())
		m_cvWork.notify_one();
	if(m_opt.jitter)
		jitterSleep(m_forkRng);   // R8: TEST only; changes when, never what
}

void FrameJobs::runFn(FrameJob& job)
{
	const DWORD self = GetCurrentThreadId();
	for(int i = 0; i < job.m_ownerCount; ++i)
		job.m_owners[i]->m_runner.store(self, std::memory_order_release);
	const double t0 = NowMs();
	MaybeTestStall();   // ticket 0922: TEST ONLY (disarmed: one relaxed load)
	FrameJob* const outer = t_current;   // ticket 5250: FrameJob::current() inside the function
	t_current = &job;
	job.m_runThread = self;
	struct Restore
	{
		FrameJob* outer;
		FrameJob& job;
		Restore(FrameJob* o, FrameJob& j) : outer(o), job(j) {}
		~Restore()
		{
			t_current = outer;
			job.m_runThread = 0;
		}
		Restore(const Restore&) = delete;
		Restore& operator=(const Restore&) = delete;
	} restore(outer, job);
	try
	{
		if(job.m_fn)
			job.m_fn(job);
	}
	catch(const std::exception& e)
	{
		job.m_threw = true;
		job.m_threwWhat = e.what();
	}
	catch(...)
	{
		job.m_threw = true;
		job.m_threwWhat = "an exception that is not a std::exception";
	}
	job.m_jobMs = NowMs() - t0;
	for(int i = 0; i < job.m_ownerCount; ++i)
		job.m_owners[i]->m_runner.store(0, std::memory_order_release);
}

void FrameJobs::workerMain(int index, unsigned mxcsr, int priority)
{
	_mm_setcsr(mxcsr);   // R7: the pool's starter's
	SetThreadPriority(GetCurrentThread(), priority);   // and its priority (ticket 0711, 2026-11-24)
	typedef HRESULT(WINAPI * SetDesc)(HANDLE, PCWSTR);
	if(SetDesc f = (SetDesc)(void*)GetProcAddress(GetModuleHandleW(L"kernel32.dll"), "SetThreadDescription"))
	{
		wchar_t name[32];
		swprintf(name, 32, L"vp-frame-job-%d", index);
		f(GetCurrentThread(), name);
	}
	FrameJobsAddWorkThread(GetCurrentThreadId());   // ticket 0922: its cycles count in the progress word
	uint32_t rng = m_opt.seed * 2654435761u + (uint32_t)index * 40503u + 1u;
	std::unique_lock<std::mutex> lk(m_mu);
	for(;;)
	{
		m_cvWork.wait(lk, [this]() { return m_quit || !m_queue.empty() || !m_help.empty(); });
		if(m_quit)
			break;   // queued jobs stay for their joins (R4)
		if(m_queue.empty())
		{
			// ticket 5250: a help ticket (a job is always taken first). The range is found again by its number under the
			// lock after any sleep: a ticket whose range closed meanwhile runs nothing (R10)
			const uint64_t gen = m_help.front().gen;
			m_help.pop_front();
			if(m_opt.testHelperDelayMs || m_opt.jitter)
			{
				lk.unlock();
				if(m_opt.testHelperDelayMs)
					Sleep(m_opt.testHelperDelayMs);
				if(m_opt.jitter)
					jitterSleep(rng);   // R8: before the helper registers
				lk.lock();
				if(m_quit)
					break;
			}
			FrameJob* j = openRange(gen);
			const size_t slot = j ? freeSlot(j->m_range) : kFrameJobsRangeSlots;
			if(!j || slot >= kFrameJobsRangeSlots || j->m_range.stop.load() || j->m_range.next.load() >= j->m_range.n)
			{
				m_counts.helpLate++;
				continue;
			}
			FrameJob::Range& r = j->m_range;
			r.helpers++;
			r.slotsUsed |= 1u << slot;
			m_counts.workerHelps++;
			lk.unlock();
			const unsigned own = _mm_getcsr();
			_mm_setcsr(j->m_mxcsr);   // R7: the job's
			const size_t ran = j->claimItems(slot, m_opt.jitter ? &rng : nullptr);
			_mm_setcsr(own);
			lk.lock();
			j->m_rangeStats.rangeItems[2] += ran;
			r.slotsUsed &= ~(1u << slot);
			r.helpers--;   // after this (and the lock's release) the worker does not touch the job
			m_cvRange.notify_all();
			continue;
		}
		if(m_opt.jitter)
		{
			lk.unlock();
			jitterSleep(rng);   // R8: lets the joining thread claim first now and then
			lk.lock();
			if(m_quit)
				break;
			if(m_queue.empty())
				continue;
		}
		FrameJob* job = m_queue.front();
		m_queue.pop_front();
		job->m_state = FrameJob::kRunning;   // R4: claimed by this worker, under the lock
		m_counts.workerRuns++;
		lk.unlock();
		const unsigned own = _mm_getcsr();
		_mm_setcsr(job->m_mxcsr);   // R7: the forking thread's
		runFn(*job);
		_mm_setcsr(own);
		lk.lock();
		job->m_state = FrameJob::kDone;   // after this the worker does not touch the job
		m_cvDone.notify_all();
	}
	lk.unlock();
	FrameJobsRemoveWorkThread(GetCurrentThreadId());
}

const FrameJobResult& FrameJobs::join(FrameJob& job)
{
	return joinImpl(job, nullptr, 0);
}

const FrameJobResult& FrameJobs::join(FrameJob& job, std::initializer_list<FrameJob*> helpWith)
{
	return joinImpl(job, helpWith.begin(), helpWith.size());
}

uint32_t FrameJobs::helpQueued(FrameJob& job, FrameJob* const* helpWith, size_t helpCount, double& ms)
{
	// ticket 5570 (W4). One job per round: the claim is under m_mu, as a worker's (R4), so a job is run once, by a worker
	// or here; the queue is read again each round (a worker may have claimed the next one meanwhile)
	uint32_t ran = 0;
	for(;;)
	{
		FrameJob* h = nullptr;
		{
			std::unique_lock<std::mutex> lk(m_mu);
			if(job.m_state != FrameJob::kRunning)
				break;   // queued (R4 runs it here, no wait) or done: no wait, no help
			if(m_opt.jitter)
			{
				lk.unlock();
				jitterSleep(m_forkRng);   // R8 (ticket 5570): before each help, so a worker's claim comes first now and then
				lk.lock();
				if(job.m_state != FrameJob::kRunning)
					break;
			}
			size_t pos = 0;
			for(size_t q = 0; q < m_queue.size() && !h; ++q)
			{
				FrameJob* const cand = m_queue[q];
				if(cand == &job || cand->m_state != FrameJob::kQueued)
					continue;
				for(size_t k = 0; k < helpCount && !h; ++k)
					if(helpWith[k] == cand)
					{
						h = cand;
						pos = q;
					}
			}
			if(!h)
				break;   // nothing named is queued any more
			m_queue.erase(m_queue.begin() + (ptrdiff_t)pos);   // the first named job in queue order
			h->m_state = FrameJob::kRunning;   // claimed by this thread, under the lock (R4)
			h->m_helped = true;
			m_counts.helpedRuns++;
			if(ran == 0)
				m_counts.helpingJoins++;
		}
		const double h0 = NowMs();
		const unsigned own = _mm_getcsr();
		_mm_setcsr(h->m_mxcsr);   // R7: the job's (its fork's)
		runFn(*h);   // owners' runner: this thread (R2); a throw is kept for the job's own join (W7)
		_mm_setcsr(own);
		ms += NowMs() - h0;
		++ran;
		std::lock_guard<std::mutex> lk(m_mu);
		h->m_state = FrameJob::kDone;   // its own join reads it (and the job's results) under this lock
	}
	return ran;
}

const FrameJobResult& FrameJobs::joinImpl(FrameJob& job, FrameJob* const* helpWith, size_t helpCount)
{
	if(!job.m_pool)
		return job.m_result;
	if(job.m_pool != this)
	{
		{
			std::lock_guard<std::mutex> lk(m_mu);
			m_counts.misuses++;
		}
		Loud(std::string("LOUD: frame jobs: job ") + job.m_name + " joined through another pool (ticket 0711)", g_ownerFatal.load());
		return job.m_pool->joinImpl(job, helpWith, helpCount);
	}
	if(GetCurrentThreadId() != job.m_forkThread)
	{
		{
			std::lock_guard<std::mutex> lk(m_mu);
			m_counts.misuses++;
		}
		Loud(std::string("LOUD: frame jobs: job ") + job.m_name + " joined on another thread than its fork (ticket 0711)",
		     g_ownerFatal.load());
	}
	// ticket 5570 (W4): before any wait, the named jobs still queued run here (their time is not this join's wait)
	double helpMs = 0;
	const uint32_t helpedN = helpCount ? helpQueued(job, helpWith, helpCount, helpMs) : 0;
	const double t0 = NowMs();
	bool here = false;
	double helped = 0;   // ticket 5250: this thread's time in the job's range items (not asleep)
	{
		std::unique_lock<std::mutex> lk(m_mu);
		if(job.m_state == FrameJob::kQueued)
		{
			// R4: no worker has claimed it: this thread does
			std::deque<FrameJob*>::iterator it = std::find(m_queue.begin(), m_queue.end(), &job);
			if(it != m_queue.end())
				m_queue.erase(it);
			job.m_state = FrameJob::kRunning;
			m_counts.inlineRuns++;
			here = true;
		}
		else
		{
			// R3: no timeout. Ticket 5250: woken also by the opening of the job's range; then this thread takes items
			// until none is left and waits again (for the job's end: its emit and tail)
			for(;;)
			{
				m_cvDone.wait(lk, [this, &job]() { return job.m_state == FrameJob::kDone || joinMayHelp(job); });
				if(job.m_state == FrameJob::kDone)
					break;
				if(m_opt.jitter)
				{
					lk.unlock();
					jitterSleep(m_forkRng);   // R8: before the helper registers
					lk.lock();
					if(job.m_state == FrameJob::kDone)
						break;
					if(!joinMayHelp(job))
						continue;
				}
				FrameJob::Range& r = job.m_range;
				const size_t slot = freeSlot(r);
				r.helpers++;
				r.slotsUsed |= 1u << slot;
				m_counts.joinHelps++;
				lk.unlock();
				const double h0 = NowMs();
				const unsigned own = _mm_getcsr();
				_mm_setcsr(job.m_mxcsr);   // R7: the job's (the fork's; this thread's unless it changed since)
				const size_t ran = job.claimItems(slot, m_opt.jitter ? &m_forkRng : nullptr);
				_mm_setcsr(own);
				const double hms = NowMs() - h0;
				helped += hms;
				lk.lock();
				job.m_rangeStats.rangeItems[1] += ran;
				job.m_rangeStats.joinHelpMs += hms;
				r.slotsUsed &= ~(1u << slot);
				r.helpers--;
				m_cvRange.notify_all();
			}
		}
	}
	const double waited = here || job.m_helped ? 0.0 : (std::max)(0.0, NowMs() - t0 - helped);
	if(here)
		runFn(job);   // the forking thread's MXCSR is this thread's
	FrameJobResult r;
	r.ran = true;
	r.inlineRun = here;
	r.jobMs = job.m_jobMs;
	r.joinWaitMs = waited;
	r.ranges = job.m_rangeStats.ranges;   // ticket 5250 (every helper has left: R10, and the job has ended)
	for(int k = 0; k < 3; ++k)
		r.rangeItems[k] = job.m_rangeStats.rangeItems[k];
	r.joinHelpMs = job.m_rangeStats.joinHelpMs;
	r.rangeCloseMs = job.m_rangeStats.rangeCloseMs;
	r.rangeCloseMaxMs = job.m_rangeStats.rangeCloseMaxMs;
	r.helpedRun = job.m_helped;   // ticket 5570 (W4); m_helped was written under m_mu before the state this join read
	r.helpedJobs = helpedN;
	r.helpJobsMs = helpMs;
	r.lines.swap(job.m_lines);
	if(job.m_threw)
	{
		r.failed = true;
		r.lines.push_back(std::string("LOUD: frame jobs: job ") + job.m_name + " threw: " + job.m_threwWhat + " (ticket 0711)");
	}
	for(int i = 0; i < job.m_ownerCount; ++i)
	{
		job.m_owners[i]->m_runner.store(0, std::memory_order_release);
		job.m_owners[i]->m_owned.fetch_sub(1, std::memory_order_acq_rel);   // R2: the render thread may call again
		job.m_owners[i] = nullptr;
	}
	job.m_ownerCount = 0;
	{
		std::lock_guard<std::mutex> lk(m_mu);
		job.m_state = FrameJob::kIdle;
		std::vector<FrameJob*>::iterator it = std::find(m_forked.begin(), m_forked.end(), &job);
		if(it != m_forked.end())
			m_forked.erase(it);
		if(job.m_threw)
			m_counts.failures++;
	}
	job.m_fn = nullptr;   // the closure's captures are released on the render thread
	job.m_pool = nullptr;
	job.m_result = std::move(r);
	return job.m_result;
}

FrameJobs::Counts FrameJobs::counts() const
{
	std::lock_guard<std::mutex> lk(m_mu);
	return m_counts;
}

// ---- ticket 5250: the pure range (R5 as amended, R10; srv_frame_jobs.h) ------------------------------------------------

size_t FrameJobs::freeSlot(const FrameJob::Range& r)
{
	for(size_t s = 1; s < kFrameJobsRangeSlots; ++s)
		if(!(r.slotsUsed & (1u << s)))
			return s;
	return kFrameJobsRangeSlots;
}

bool FrameJobs::joinMayHelp(const FrameJob& job) const
{
	const FrameJob::Range& r = job.m_range;
	return m_opt.help >= kFrameJobsHelpJoin && r.open && !r.stop.load() && r.next.load() < r.n &&
	       freeSlot(r) < kFrameJobsRangeSlots;
}

FrameJob* FrameJobs::openRange(uint64_t gen) const
{
	for(FrameJob* j : m_ranges)
		if(j->m_range.open && j->m_range.gen == gen)
			return j;
	return nullptr;
}

FrameJob* FrameJob::current()
{
	return t_current;
}

void FrameJob::runRange(size_t n, const RangeFn& fn)
{
	if(FrameJob* j = t_current)
	{
		j->range(n, fn);
		return;
	}
	for(size_t i = 0; i < n; ++i)
		fn(i, 0);
}

size_t FrameJob::claimItems(size_t slot, uint32_t* jitterRng)
{
	Range& r = m_range;
	size_t ran = 0;
	for(;;)
	{
		if(r.stop.load(std::memory_order_relaxed))
			break;
		const size_t i = r.next.fetch_add(1, std::memory_order_relaxed);
		if(i >= r.n)
			break;
		try
		{
			(*r.fn)(i, slot);
		}
		catch(...)
		{
			// every index below i was claimed before it and runs to its end, so the lowest failing index is always found
			std::lock_guard<std::mutex> lk(m_pool->m_mu);
			if(!r.failure || i < r.failIndex)
			{
				r.failIndex = i;
				r.failure = std::current_exception();
			}
			r.stop.store(true);
		}
		++ran;
		if(jitterRng && XorShift(*jitterRng) % 4 == 0)
			Sleep(XorShift(*jitterRng) % 3);   // R8: now and then between two of a helper's items
	}
	return ran;
}

void FrameJob::range(size_t n, const RangeFn& fn)
{
	FrameJobs* const pool = m_pool;
	const DWORD self = GetCurrentThreadId();
	if(t_current != this || !pool || m_runThread != self)
	{
		if(pool)
		{
			std::lock_guard<std::mutex> lk(pool->m_mu);
			pool->m_counts.misuses++;
		}
		Loud(std::string("LOUD: frame jobs: job ") + m_name + " range() called outside its function; run as a plain loop (R10; ticket 5250)",
		     g_ownerFatal.load());
		for(size_t i = 0; i < n; ++i)
			fn(i, 0);
		return;
	}
	const int help = pool->m_opt.help;
	const bool joinCan = help >= kFrameJobsHelpJoin && self != m_forkThread;   // inline at the join: the render thread is here
	bool workerCan = false;
	if(help >= kFrameJobsHelpAll && n >= kFrameJobsRangeMinItems)
	{
		std::lock_guard<std::mutex> lk(pool->m_mu);
		workerCan = pool->m_running > 0 && !pool->m_quit;
	}
	if(n < kFrameJobsRangeMinItems || (!joinCan && !workerCan))
	{
		for(size_t i = 0; i < n; ++i)
			fn(i, 0);   // the reference: today's loop on the job's thread
		std::lock_guard<std::mutex> lk(pool->m_mu);
		m_rangeStats.rangeItems[0] += n;
		return;
	}
	Range& r = m_range;
	{
		std::lock_guard<std::mutex> lk(pool->m_mu);
		workerCan = workerCan && pool->m_running > 0 && !pool->m_quit;   // stop() may have run since
		r.fn = &fn;
		r.n = n;
		r.next.store(0);
		r.stop.store(false);
		r.gen = ++pool->m_rangeGen;
		r.open = true;
		r.helpers = 0;
		r.slotsUsed = 1u;   // slot 0: this thread
		r.failIndex = 0;
		r.failure = nullptr;
		pool->m_ranges.push_back(this);
		pool->m_counts.ranges++;
		m_rangeStats.ranges++;
		if(workerCan)
		{
			pool->m_help.push_back(FrameJobs::HelpTicket{r.gen});
			pool->m_counts.helpTickets++;
		}
	}
	if(joinCan)
		pool->m_cvDone.notify_all();   // the render thread asleep at the join wakes and helps
	if(workerCan)
		pool->m_cvWork.notify_one();
	const size_t mine = claimItems(0, nullptr);
	// the close (R10): no new helper from here; wait for those inside an item
	const double c0 = NowMs();
	std::exception_ptr failure;
	{
		std::unique_lock<std::mutex> lk(pool->m_mu);
		r.open = false;
		std::vector<FrameJob*>::iterator it = std::find(pool->m_ranges.begin(), pool->m_ranges.end(), this);
		if(it != pool->m_ranges.end())
			pool->m_ranges.erase(it);
		const uint64_t gen = r.gen;
		pool->m_help.erase(std::remove_if(pool->m_help.begin(), pool->m_help.end(),
		                                  [gen](const FrameJobs::HelpTicket& t) { return t.gen == gen; }),
		                   pool->m_help.end());
		pool->m_cvRange.wait(lk, [&r]() { return r.helpers == 0; });
		const double closeMs = NowMs() - c0;
		m_rangeStats.rangeItems[0] += mine;
		m_rangeStats.rangeCloseMs += closeMs;
		m_rangeStats.rangeCloseMaxMs = (std::max)(m_rangeStats.rangeCloseMaxMs, closeMs);
		failure = r.failure;
		r.failure = nullptr;
		r.fn = nullptr;
	}
	if(failure)
		std::rethrow_exception(failure);
}

// ---- ticket 0922: BusyWatch ---------------------------------------------------------------------------------------

bool BusyWatch::start(Publish fn, void* ctx, const BusyWatchOptions& o, std::string& why)
{
	stop();
	LARGE_INTEGER f;
	QueryPerformanceFrequency(&f);
	m_qpcFreq = f.QuadPart;
	m_opt = o;
	if(m_opt.everyMs < 10)
		m_opt.everyMs = 10;
	m_fn = fn;
	m_ctx = ctx;
	m_lastTick.store(0);
	m_busy.store(false);
	m_stop = CreateEventW(nullptr, TRUE, FALSE, nullptr);
	if(!m_stop)
	{
		why = "busy watch: no event (error " + std::to_string(GetLastError()) + "): no busy is published";
		return false;
	}
	m_thread = CreateThread(nullptr, 64 * 1024, &BusyWatch::threadMain, this, 0, nullptr);
	if(!m_thread)
	{
		why = "busy watch: thread not started (error " + std::to_string(GetLastError()) + "): no busy is published";
		CloseHandle(m_stop);
		m_stop = nullptr;
		return false;
	}
	return true;
}

void BusyWatch::stop()
{
	if(m_thread)
	{
		SetEvent(m_stop);
		WaitForSingleObject(m_thread, INFINITE);
		CloseHandle(m_thread);
		m_thread = nullptr;
	}
	if(m_stop)
	{
		CloseHandle(m_stop);
		m_stop = nullptr;
	}
	AcquireSRWLockExclusive(&m_lock);
	if(m_tickThreadId)
		FrameJobsRemoveWorkThread(m_tickThreadId);
	m_tickThreadId = 0;
	m_busy.store(false);
	m_lastTick.store(0);
	ReleaseSRWLockExclusive(&m_lock);
}

DWORD WINAPI BusyWatch::threadMain(void* self)
{
	BusyWatch* w = static_cast<BusyWatch*>(self);
	typedef HRESULT(WINAPI * SetDesc)(HANDLE, PCWSTR);
	if(SetDesc f = (SetDesc)(void*)GetProcAddress(GetModuleHandleW(L"kernel32.dll"), "SetThreadDescription"))
		f(GetCurrentThread(), L"vp-busy-watch");
	// above the render thread's ABOVE_NORMAL: a CPU-bound render path must not starve the sample (it costs microseconds)
	SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_HIGHEST);
	while(WaitForSingleObject(w->m_stop, w->m_opt.everyMs) == WAIT_TIMEOUT)
	{
		LARGE_INTEGER c;
		QueryPerformanceCounter(&c);
		w->sample(c.QuadPart);
	}
	return 0;
}

uint64_t BusyWatch::progressNow()
{
	return FrameJobsProgressWord();
}

void BusyWatch::sample(int64_t nowQpc)
{
	if(!m_qpcFreq)
	{
		LARGE_INTEGER f;
		QueryPerformanceFrequency(&f);
		m_qpcFreq = f.QuadPart;
	}
	const int64_t after = (int64_t)m_opt.afterMs * m_qpcFreq / 1000;
	const int64_t t = m_lastTick.load();
	if(!t || nowQpc - t < after)
		return;   // the loop ticks (or never ticked: before the render loop): nothing to say
	AcquireSRWLockExclusive(&m_lock);
	const int64_t t2 = m_lastTick.load();
	if(t2 && nowQpc - t2 >= after)
	{
		const uint64_t p = progressNow();
		bool moved = false;
		if(!m_busy.load())
		{
			// the episode's first sample: the baseline (no heartbeat: a server frozen since its last tick ages as before)
			m_busy.store(true);
			m_since = t2;
			m_lastMoveQpc = nowQpc;   // longestFrozenMs counts from here (the silence before is the watch's afterMs)
			m_ep = BusyEpisode();
		}
		else
		{
			moved = p != m_lastProgress;
			if(moved)
			{
				m_ep.moved++;
				m_lastMoveQpc = nowQpc;
			}
		}
		m_ep.samples++;
		const double frozenMs = (double)(nowQpc - m_lastMoveQpc) * 1000.0 / (double)m_qpcFreq;
		if(frozenMs > m_ep.longestFrozenMs)
			m_ep.longestFrozenMs = frozenMs;
		m_lastProgress = p;
		if(m_fn)
			m_fn(m_ctx, nowQpc, true, p, moved);
	}
	ReleaseSRWLockExclusive(&m_lock);
}

BusyEpisode BusyWatch::renderTick(int64_t nowQpc)
{
	BusyEpisode out;
	const DWORD self = GetCurrentThreadId();
	m_lastTick.store(nowQpc);   // seq_cst: a sample either sees this tick or has set busy before the load below
	if(self != m_tickThreadId || m_busy.load())
	{
		AcquireSRWLockExclusive(&m_lock);
		if(self != m_tickThreadId)
		{
			if(m_tickThreadId)
				FrameJobsRemoveWorkThread(m_tickThreadId);
			FrameJobsAddWorkThread(self);
			m_tickThreadId = self;
		}
		if(m_busy.load())
		{
			m_busy.store(false);
			m_episodes.fetch_add(1);
			out = m_ep;
			out.ended = true;
			out.ms = m_qpcFreq ? (double)(nowQpc - m_since) * 1000.0 / (double)m_qpcFreq : 0.0;
			if(m_fn)
				m_fn(m_ctx, nowQpc, false, m_lastProgress, false);
		}
		ReleaseSRWLockExclusive(&m_lock);
	}
	return out;
}

}  // namespace srvrender
