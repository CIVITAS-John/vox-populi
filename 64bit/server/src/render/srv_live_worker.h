// srv_live_worker.h - ticket 5801 (research/06-tooling-and-workflows/live-options.md 6.16): the one thread on which a live
// switch of the options reads the install and the database, so that no frame waits for the disk. One job at a time, in the
// order they were posted; below normal priority, since the player plays meanwhile. The thread starts with the first job: a
// session without a switch has none. Hand-written for this repository. SPDX-License-Identifier: GPL-3.0-or-later
//
// The rules every job keeps:
//   - it owns what it writes until done() is true; then the render thread takes it, and the worker no longer touches it;
//   - the database through a connection of its own (the files under the run folder's db\ are opened read-only and immutable,
//     and written by nobody once their generation is published; SQLite is built SQLITE_THREADSAFE=1, deps/sqlite);
//   - the host's GameFiles is shared: it is read-only after its open and every read of it is const (ticket 5105);
//   - of Direct3D the ID3D11Device alone, which is free-threaded (ticket 0704). No job is given the immediate context, and
//     none asks the device for it: textures and meshes are created with their data, never filled afterwards.
#pragma once
#include <atomic>
#include <condition_variable>
#include <deque>
#include <exception>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <thread>

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

namespace srvrender {

// TEST ONLY: called by every reader of a live switch just before it reads (what: "units", "triggers", "overlays"), on the
// thread that reads. Nothing in the server sets it: only a test program that links this code can.
inline std::function<void(const char* what)>& LiveReadTestHook()
{
	static std::function<void(const char*)> hook;
	return hook;
}

class LiveWorker
{
public:
	class Job
	{
	public:
		virtual ~Job() {}
		virtual void run() = 0;   // looks at cancelled() between its steps; what it read is then thrown away
		bool done() const { return m_done.load(std::memory_order_acquire); }
		bool cancelled() const { return m_cancel.load(std::memory_order_relaxed); }
		void cancel() { m_cancel = true; }
		const std::string& threw() const { return m_threw; }   // after done(): run() ended by an exception
		void runHere()   // on this thread: a load, behind its screen, and where no thread can be started
		{
			try
			{
				if(!cancelled())
					run();
			}
			catch(const std::exception& e)
			{
				m_threw = std::string("exception: ") + e.what();
			}
			catch(...)
			{
				m_threw = "exception";
			}
			m_done.store(true, std::memory_order_release);
		}

	protected:
		const std::atomic<bool>& cancelFlag() const { return m_cancel; }

	private:
		std::atomic<bool> m_done{false}, m_cancel{false};
		std::string m_threw;
	};

	LiveWorker() {}
	LiveWorker(const LiveWorker&) = delete;
	LiveWorker& operator=(const LiveWorker&) = delete;
	~LiveWorker()
	{
		{
			std::lock_guard<std::mutex> l(m_mutex);
			m_stop = true;
			m_queue.clear();
			if(m_running)
				m_running->cancel();
		}
		m_wake.notify_all();
		if(m_thread.joinable())
			m_thread.join();
	}
	// owner: whose jobs finishAll() ends. A thread that cannot start: the job runs here, at once (as before 5801).
	void post(const void* owner, std::shared_ptr<Job> job)
	{
		{
			std::lock_guard<std::mutex> l(m_mutex);
			if(!m_thread.joinable())
			{
				try
				{
					m_thread = std::thread([this]() { loop(); });
				}
				catch(const std::exception&)
				{
				}
			}
			if(m_thread.joinable())
			{
				m_queue.push_back(Item{owner, job});
				job.reset();
			}
		}
		m_wake.notify_all();
		if(job)
			job->runHere();
	}
	// Cancels every job of owner without waiting: those not begun go at once, the one that runs ends on the worker and is
	// freed there (also by ~LiveWorker and finishAll). Only for jobs that point into nothing of their owner. So of jobs
	// dropped one after the other at most one is still ending.
	void drop(const void* owner)
	{
		std::lock_guard<std::mutex> l(m_mutex);
		eraseQueued(owner);
		if(m_running && m_runningOwner == owner)
			m_running->cancel();
	}
	// Cancels every job of owner and returns once none of them runs: what they point into may go. Waits for at most the
	// step a job is in (one file, or one database query).
	void finishAll(const void* owner)
	{
		std::unique_lock<std::mutex> l(m_mutex);
		eraseQueued(owner);
		if(!m_running || m_runningOwner != owner)
			return;
		const std::shared_ptr<Job> job = m_running;
		job->cancel();
		m_idle.wait(l, [&]() { return m_running != job; });
	}

private:
	struct Item
	{
		const void* owner;
		std::shared_ptr<Job> job;
	};
	void eraseQueued(const void* owner)   // m_mutex held
	{
		for(auto i = m_queue.begin(); i != m_queue.end();)
			i = i->owner == owner ? m_queue.erase(i) : i + 1;
	}
	void loop()
	{
		SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
		std::unique_lock<std::mutex> l(m_mutex);
		for(;;)
		{
			m_wake.wait(l, [this]() { return m_stop || !m_queue.empty(); });
			if(m_stop)
				return;
			Item it = std::move(m_queue.front());
			m_queue.pop_front();
			m_running = it.job;
			m_runningOwner = it.owner;
			l.unlock();
			it.job->runHere();
			l.lock();
			m_running.reset();
			m_idle.notify_all();
			l.unlock();
			it.job.reset();   // a job nobody took is freed here, not under the lock
			l.lock();
		}
	}
	std::mutex m_mutex;
	std::condition_variable m_wake, m_idle;
	std::deque<Item> m_queue;
	std::shared_ptr<Job> m_running;
	const void* m_runningOwner = nullptr;
	bool m_stop = false;
	std::thread m_thread;
};

}  // namespace srvrender
