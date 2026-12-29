// srv_units_scene.cpp - the server's unit scene behind SceneUnits (epic 0375, issue 4454). Contract: srv_units_scene.h,
// srv_units_core.h. Written 2026-11-15 for this repository (GPL-3.0-or-later). Design: unit-server-scene.md 3.3, 7-10.
//
// Threads: the render thread calls every SceneUnits method; the pre-check runs on its own std::thread with its own
// CPU-only UnitRenderer and its own environment (the module is not thread-safe, pose.h), joined in poll(). Ticket 0711:
// beginBody may run on a frame-jobs worker while the job owns the module (m_owner; the render thread calls nothing here
// between the fork and the join, R2); its lines are collected and written at the join (R6).
#include "srv_units_core.h"
#include "srv_units_anim.h"   // issue 4456: the controller
#include "effects/srv_trigger_stream.h"   // ticket 4722: the trigger stream
#include "effects/srv_particle_scene.h"   // ticket 4790: the particles drawn after the units

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <deque>
#include <functional>
#include <set>
#include <thread>
#include <tuple>

#include "srv_render_common.h"
#include "srv_frame_jobs.h"         // ticket 0711 (J1): FrameJobOwner, FrameJobResult
#include "srv_residency_source.h"   // srvrender::ModFolders (read only; 0365's file)
#include "../feed/srv_feed_server.h"   // SrvFeed::GetCounters2 (issue 4460: the table file)
#include "srv_scene_sources.h"         // FeedSource (issue 4457 / 4456: the recording port)
#include "srv_live_worker.h"          // ticket 5801
#include "srv_render_scene.h"          // issue 4755: RenderUnitsPositionsOption, SceneOptions::kUnitsPositionsExe
#include "c5r/units/draw.h"   // issue 4468: loadStringDatabases (the clip durations read ahead)
#include "c5r/units/scene_file.h"
#include "c5r/fow/fow.h"   // issue 4463: PlotState (setPlotStates' values)
#include "c5r/effects/model_effect_draw.h"   // ticket 4791: the model effects drawn after the units
#include "c5r/shaders/shadersection.h"       // ticket 4791: the FX programs by digest
#include "srv_options.h"      // issue 4981: SrvOptions() for the unit extras (every program linking the render units has it)

namespace srvunits {

namespace cu = c5r::units;

// Issue 4981: the unit extras' factory (server/src/extras/units/ registers it at static initialisation)
static UnitsExtrasFactory g_unitsExtrasFactory = nullptr;
void RegisterUnitsExtrasFactory(UnitsExtrasFactory f) { g_unitsExtrasFactory = f; }
std::unique_ptr<UnitsExtras> MakeUnitsExtras() { return g_unitsExtrasFactory ? g_unitsExtrasFactory() : nullptr; }

namespace {

std::string Utf8(const std::wstring& w)
{
	if(w.empty())
		return std::string();
	const int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), nullptr, 0, nullptr, nullptr);
	std::string s((size_t)(n > 0 ? n : 0), '\0');
	if(n > 0)
		WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), &s[0], n, nullptr, nullptr);
	return s;
}

// Ticket 5054 (research unit-combat-server.md 18.27): the TEST keys' files (render_test_units_dump, _table, _anim) are
// written by this worker, never on the render thread (a file create on a stalled disk held W70's render thread 11 s).
// At most kMaxPending files wait; past that a file is skipped (the caller counts it and says the episode once). A job's
// failure comes back to the render thread (collect) with its kind, to be said as before.
class TestFiles
{
public:
	typedef std::function<bool(std::string& why)> Job;
	static constexpr size_t kMaxPending = 64;
	~TestFiles()
	{
		if(!m_thread)
			return;
		AcquireSRWLockExclusive(&m_s->lock);
		m_s->stop = true;
		ReleaseSRWLockExclusive(&m_s->lock);
		SetEvent(m_s->wake);
		// at most 5 s; a worker still stuck on the disk keeps its state (leaked, the process is ending or the scene closing)
		if(WaitForSingleObject(m_thread, 5000) == WAIT_OBJECT_0)
		{
			CloseHandle(m_s->wake);
			delete m_s;
		}
		CloseHandle(m_thread);
	}
	// false: not queued (kMaxPending files wait already, or no worker)
	bool post(int kind, Job job)
	{
		if(!m_thread && !start())
			return false;
		AcquireSRWLockExclusive(&m_s->lock);
		const bool ok = m_s->q.size() < kMaxPending;
		if(ok)
		{
			m_s->q.push_back(std::make_pair(kind, std::move(job)));
			m_s->posted++;
		}
		ReleaseSRWLockExclusive(&m_s->lock);
		if(ok)
			SetEvent(m_s->wake);
		return ok;
	}
	// every file queued so far written (at most ms; the tests' probe)
	bool wait(DWORD ms)
	{
		if(!m_thread)
			return true;
		const ULONGLONG end = GetTickCount64() + ms;
		AcquireSRWLockExclusive(&m_s->lock);
		const unsigned long long target = m_s->posted;
		bool ok = true;
		while(m_s->done < target)
		{
			const ULONGLONG now = GetTickCount64();
			if(now >= end)
			{
				ok = false;
				break;
			}
			SleepConditionVariableSRW(&m_s->written, &m_s->lock, (DWORD)(end - now), 0);
		}
		ReleaseSRWLockExclusive(&m_s->lock);
		return ok;
	}
	void collect(std::vector<std::pair<int, std::string>>& fails)
	{
		fails.clear();
		if(!m_thread)
			return;
		AcquireSRWLockExclusive(&m_s->lock);
		fails.swap(m_s->fails);
		ReleaseSRWLockExclusive(&m_s->lock);
	}

private:
	struct State
	{
		SRWLOCK lock = SRWLOCK_INIT;
		CONDITION_VARIABLE written = CONDITION_VARIABLE_INIT;
		unsigned long long posted = 0, done = 0;
		HANDLE wake = nullptr;
		std::deque<std::pair<int, Job>> q;
		std::vector<std::pair<int, std::string>> fails;
		bool stop = false;
	};
	State* m_s = nullptr;
	HANDLE m_thread = nullptr;
	bool start()
	{
		if(!m_s)
		{
			m_s = new State();
			m_s->wake = CreateEventW(nullptr, FALSE, FALSE, nullptr);
		}
		if(!m_s->wake)
			return false;
		m_thread = CreateThread(nullptr, 0, &TestFiles::run, m_s, 0, nullptr);
		return m_thread != nullptr;
	}
	static DWORD WINAPI run(void* pv)
	{
		State* s = (State*)pv;
		for(;;)
		{
			WaitForSingleObject(s->wake, 200);
			for(;;)
			{
				std::pair<int, Job> j;
				AcquireSRWLockExclusive(&s->lock);
				const bool stop = s->stop, have = !s->q.empty();
				if(have)
				{
					j = std::move(s->q.front());
					s->q.pop_front();
				}
				ReleaseSRWLockExclusive(&s->lock);
				if(!have)
				{
					if(stop)
						return 0;
					break;
				}
				std::string why;
				const bool ok = j.second(why);
				AcquireSRWLockExclusive(&s->lock);
				if(!ok)
					s->fails.push_back(std::make_pair(j.first, why));
				s->done++;
				ReleaseSRWLockExclusive(&s->lock);
				WakeAllConditionVariable(&s->written);
			}
		}
	}
};

// The pre-check of one database on its own thread (note 3.3, decision 10): open a CPU-only renderer, precheck().
struct PrecheckRun
{
	std::thread th;
	std::atomic<bool> done{false};
	uint32_t gen = 0;
	std::wstring db;
	std::string envWhy;               // the environment could not open (database unreadable, install)
	c5r::Status openSt, st;           // UnitRenderer::open, precheck
	std::vector<cu::UnitTypeStatus> out;
	double ms = 0;
	// issue 4468 (unit-server-scene.md 6.1): with the controller on, after a passed pre-check, the duration of every clip
	// of every art row it reached, read here (off the render thread) as the controller's graph factory reads one, for
	// AnimRunner::seedClipDurations: the controller's start then reads no clip file on the render thread
	bool anim = false;
	c5r::unitanim::ClipGraphFactory::Durations durations;
	size_t durRows = 0, durFailed = 0;
	size_t durCached = 0, durRead = 0;   // issue 0441: taken from the pre-check's clip cache / read here
	double durMs = 0;
	std::string durWhy;
	// ticket 0704: the environment, kept after the run (the renderer that used it is gone): the host hands it to the drawing
	// renderer's worker (OpenRun) instead of opening a second one (0.7-2.8 s live, unit-renderer.md 15.3)
	std::unique_ptr<Env> env;
	void run(EnvOpener opener)
	{
		const int64_t t0 = srvrender::Qpc();
		try
		{
			env.reset(new Env());
			std::string why;
			if(!opener(db, *env, why))
			{
				envWhy = why.empty() ? "the environment did not open" : why;
				env.reset();
			}
			else
			{
				cu::UnitRenderer r;
				openSt = r.open(nullptr, env->gf, *env->db, env->exe, env->install);
				if(openSt.ok())
					st = r.precheck(out);
				// ticket 5080: precheck() keeps the load's status of an entry, not the art row's; the resolver's ArtRowDefault
				// warning (a missing art row drawn with the Spearman's, art.cpp) is put back for evaluate() to name the type
				if(openSt.ok() && st.ok())
					for(cu::UnitTypeStatus& e : out)
					{
						if(!e.status.ok())
							continue;
						std::string row;
						const cu::UnitStatus rs = r.art().art_row(e.unit_type, e.art_style, e.era, row);
						for(const std::string& w : rs.warnings)
							if(w.compare(0, 14, "ArtRowDefault:") == 0)
								e.status.warnings.push_back(w);
					}
				ms = srvrender::QpcToMs(srvrender::Qpc() - t0);
				if(anim && openSt.ok() && st.ok())
					readDurations(*env, r);
			}
		}
		catch(const std::exception& e)
		{
			envWhy = std::string("exception: ") + e.what();
			env.reset();
		}
		catch(...)
		{
			envWhy = "exception";
			env.reset();
		}
		if(ms <= 0)
			ms = srvrender::QpcToMs(srvrender::Qpc() - t0);
		done = true;
	}
	void readDurations(Env& env, cu::UnitRenderer& r)
	{
		const int64_t d0 = srvrender::Qpc();
		cu::GameFilesProvider prov(env.gf);
		c5m::StringDatabase strings;
		const cu::UnitStatus ss = cu::loadStringDatabases(env.gf.names(), prov, strings);
		if(!ss.ok())
			durWhy = "the unit string databases: " + ss.str();
		else
		{
			std::set<std::string> rows;
			for(const cu::UnitTypeStatus& t : out)
				if(!t.art_row.empty())
					rows.insert(t.art_row);
			std::vector<std::string> clips;
			for(const std::string& row : rows)
			{
				cu::UnitArt art;
				if(!r.art().resolve(row, art).ok())
					continue;
				durRows++;
				for(const cu::MemberArt& m : art.members)
					for(const c5m::ResolvedAnimation& a : m.files.animations)
						clips.push_back(a.file.name);
			}
			// issue 0441: first the durations the pre-check's own clip cache already read (its bindAll bound every shipped
			// clip of every row it checked, from the same files: animation 0's duration, the value the second read gives,
			// byte-equal by test), then a read of only the clips it lacks (missing, failed to bind, no positive duration)
			if(const cu::ModulePose* mp = dynamic_cast<const cu::ModulePose*>(r.poseSource()))
				durCached = c5r::unitanim::ClipGraphFactory::takeFromCache(mp->cache(), clips, durations);
			c5r::unitanim::ClipGraphFactory::readDurations(cu::clipLoaderFromProvider(prov, &strings), clips, durations);
			durRead = durations.size() - durCached;
			for(const auto& kv : durations)
				durFailed += kv.second.first > 0 ? 0 : 1;
		}
		durMs = srvrender::QpcToMs(srvrender::Qpc() - d0);
	}
};

// Ticket 5801 (live-options.md 6.16): what the units need before their pre-check, or the controller alone: the environment
// (the install's index, the database), the lookups, the art resolver, the controller. At a load it runs on the render thread,
// behind the load's screen, as before 5801; at a switch in the running game on the live worker. The render thread takes the
// result in takeBase().
// The database (MC-B's point 1): `env` is this job's own, with a connection of its own, and goes to the render thread whole
// with the result. With hostGf (the controller alone: a switch back on) the connection is opened here for this job alone and
// closed at its end, the host's own is not touched, and the resolver is only bound to the controller, which does not ask it
// before its first frame (Controller::open, ResolverArtSource).
struct BaseJob : srvrender::LiveWorker::Job
{
	// in
	std::wstring db;
	uint32_t gen = 0;
	EnvOpener opener;
	bool live = false, anim = false;
	const c5r::gamefs::GameFiles* hostGf = nullptr;   // outlive the job: UnitsHost::endReads before they go
	cu::ArtResolver* hostResolver = nullptr;
	std::function<std::unique_ptr<c5m::TableSource>(std::string&)> dbAgain;
	// out, in the order of their use (destroyed the other way round)
	std::unique_ptr<Env> env;
	std::unique_ptr<cu::GameFilesProvider> provider;
	std::unique_ptr<cu::ArtResolver> resolver;
	Lookups look;
	std::unique_ptr<AnimRunner> runner;
	std::string why;
	Status st = Status::kPrecheckFailed;
	double ms = 0;
	void run() override
	{
		const int64_t t0 = srvrender::Qpc();
		read();
		ms = srvrender::QpcToMs(srvrender::Qpc() - t0);
	}

private:
	void read()
	{
		if(live && srvrender::LiveReadTestHook())
			srvrender::LiveReadTestHook()("units");
		std::unique_ptr<c5m::TableSource> own;
		c5m::TableSource* tables = nullptr;
		if(hostGf)
		{
			own = ReadAgain(db, opener, dbAgain, why);
			if(!own)
				return;
			tables = own.get();
		}
		else
		{
			env.reset(new Env());
			if(!opener(db, *env, why))
			{
				env.reset();
				why = "pre-check: the unit database " + Utf8(db) + " cannot be opened: " + why;
				return;
			}
			if(cancelled())
				return;
			if(!look.load(*env->db, why))
			{
				why = "pre-check: the unit database " + Utf8(db) + ": " + why;
				return;
			}
			provider.reset(new cu::GameFilesProvider(env->gf));
			resolver.reset(new cu::ArtResolver());
			const cu::UnitStatus rs = resolver->open(*env->db, *provider);
			if(!rs.ok())
			{
				why = "pre-check: the art tables: " + rs.str();
				return;
			}
			tables = env->db.get();
		}
		if(!anim || cancelled())
			return;
		std::unique_ptr<AnimRunner> r(new AnimRunner());
		if(r->open(hostGf ? *hostGf : env->gf, *tables, hostResolver ? *hostResolver : *resolver, why))
			runner = std::move(r);
		else
		{
			why = "the unit animation controller cannot open on " + Utf8(db) + ": " + why;
			st = Status::kAnimUnavailable;
		}
	}

public:
	// A connection of its own to `db`. Null: why.
	static std::unique_ptr<c5m::TableSource> ReadAgain(const std::wstring& db, const EnvOpener& opener,
	                                                   const std::function<std::unique_ptr<c5m::TableSource>(std::string&)>& again, std::string& why)
	{
		if(again)
			return again(why);
		Env e;   // a test's opener: a whole second environment, of which the database stays
		if(!opener(db, e, why))
			return nullptr;
		return std::move(e.db);
	}
};

// Ticket 5801: what the trigger stream reads (readTriggerStreamData), on the live worker, with a database connection and a
// file provider of its own over the host's files.
struct TriggerDataJob : srvrender::LiveWorker::Job
{
	std::wstring db;
	EnvOpener opener;
	std::function<std::unique_ptr<c5m::TableSource>(std::string&)> dbAgain;
	srveffects::TriggerStreamConfig cfg;             // files: the host's (UnitsHost::endReads before they go)
	std::unique_ptr<srveffects::TriggerStreamData> data;   // null: not read (why)
	std::string why;
	int64_t postedQpc = srvrender::Qpc();
	double ms = 0;
	void run() override
	{
		const int64_t t0 = srvrender::Qpc();
		if(srvrender::LiveReadTestHook())
			srvrender::LiveReadTestHook()("triggers");
		std::unique_ptr<c5m::TableSource> own = BaseJob::ReadAgain(db, opener, dbAgain, why);
		if(own)
		{
			cu::GameFilesProvider files(*cfg.files);
			cfg.provider = &files;
			std::unique_ptr<srveffects::TriggerStreamData> d(new srveffects::TriggerStreamData());
			if(srveffects::readTriggerStreamData(cfg, *own, &cancelFlag(), *d, why))
				data = std::move(d);
			cfg.provider = nullptr;
		}
		ms = srvrender::QpcToMs(srvrender::Qpc() - t0);
	}
};

// Ticket 0704 (unit-renderer.md 15; pan-coherence.md 5.8): the drawing renderer opened on its own thread with the passed
// pre-check's environment (else one opened here: after a device change), on the render device (an ID3D11Device is free-threaded: the server's device is not created
// D3D11_CREATE_DEVICE_SINGLETHREADED, srv_render_host.cpp), then the art rows of the table's units loaded (L0 and L1 of
// UnitRenderer::loadUnit: the art, the models, the textures) and uploaded (ModelCache::upload), so that the render thread's
// first units frame finds the renderer open and its rows cached: the 140-600 ms the open and the first prepare cost on the
// render thread after a load (one Present of that length under D242) run here, before the first map frame that draws units.
// The renderer and the environment are touched only by this thread until `done`; the render thread joins before it reads
// anything. The renderer keeps pointers into the files it was opened on (its GameFilesProvider), so the host keeps this
// object as long as it keeps the renderer.
// Ticket 5105 (unit-combat-server.md 14.10): the renderer is opened on the host's own GameFiles (`hostFiles`, the render
// thread's environment: GameFiles is read-only after its open, every read const, so the two threads share it) and takes from
// `env` only its database, which UnitRenderer::open alone reads; the worker frees `env` right after the open, before
// the rows load (so their allocations reuse its pages). Before 5105 the renderer pointed into `env`'s own files and the host kept the pre-check's whole environment
// for the renderer's life: about 50-60 MB of private bytes on the huge save (offline, 14.10).
struct OpenRun
{
	std::thread th;
	std::atomic<bool> done{false};
	std::atomic<bool> cancel{false};   // set by the render thread: the rows not yet loaded are skipped (a new database, device)
	ID3D11Device* dev = nullptr;       // AddRef'd by startOpen, released by the destructor
	std::wstring db;
	uint32_t gen = 0;
	// one unit per distinct (unit type, art style, era) of the table at the start, with its owner's art
	std::vector<std::pair<cu::UnitInput, cu::PlayerInput>> warm;
	size_t tableUnits = 0;
	size_t warmEmbarked = 0;           // ticket 5347: the warm list's embarked rows (by their embarked art row)
	std::unique_ptr<Env> env;          // given by startOpen (the passed pre-check's), else opened here
	bool envReused = false;
	const c5r::gamefs::GameFiles* hostFiles = nullptr;   // ticket 5105: the host's files (null: env's, as before 5105)
	bool releaseAfterUpload = false;   // ticket 5105: ModelCache::setReleaseAfterUpload of the renderer
	std::unique_ptr<cu::UnitRenderer> r;
	std::string envWhy;
	c5r::Status openSt, uploadSt;
	size_t rowsOk = 0, rowsFailed = 0, rowsSkipped = 0;
	double envMs = 0, openMs = 0, rowsMs = 0, uploadMs = 0, ms = 0;
	int64_t startQpc = 0;
	// Ticket 5298 (unit-controller.md 22): the controller (`warmAnim`, AnimRunner) and its pose module (`warmPose`,
	// AnimRunner::poseModule), both null unless the controller has not started yet, warmed here after the upload from each
	// loaded row: the controller's members of the row's art (Controller::warmMembers: the logic files parsed, every state's
	// graph bound once) and the pose module at each member's default clip (ModulePose::rows with no clip: the pose model and
	// the idle clip bound into its caches), so that the controller's first frame after a load (the table's creates) and
	// prepare's pose step in it neither parse, bind nor read those files on the render thread. The render thread does not
	// touch either until this run is taken (the feed takes nothing and the controller runs nothing before its first frame,
	// a drawn frame; the pose source reaches the drawing renderer in openDraw, after the take) and joins this run before
	// the runner goes (a new database resets m_openRun first; ~UnitsHost joins it). Both warms fill memos of pure
	// functions (test_controller_drawn.cpp warmed_controller_byte_equal, test_pose.cpp warmed_module_answers_as_cold):
	// what is drawn does not change.
	AnimRunner* warmAnim = nullptr;
	cu::ModulePose* warmPose = nullptr;
	size_t warmMembers = 0, warmBinds = 0, warmRequests = 0, warmFailed = 0, warmClips = 0;
	double warmCtlMs = 0, warmMs = 0;
	// Ticket 5347 (unit-controller.md 23): with warmPose, also the clips of each member's start states (Controller::
	// startClips: the states a figure can hold when the first drawn frame takes its programs) bound per mesh
	// (ModulePose::warmClip), so that prepare's pose step at that frame binds none of them on the render thread. TEST
	// ENV C5_RENDER_UNITS_START_CLIPS=0 (LOUD line) leaves them to their first use, as after 5298. Counted: clips named
	// over the rows' members, warmClip calls, failed ones, clip binds they made, and their time.
	bool warmStartClips = true;
	size_t warmStartNamed = 0, warmStartRequests = 0, warmStartFailed = 0, warmStartBinds = 0;
	double warmStartMs = 0;
	// 22.4 (oldpc 2026-12-07: 53 ms of the controller's first frame left after the warms above): the loaded rows' art as
	// this renderer's resolver resolved it (Ok rows only), adopted by the controller's resolver (UnitsHost::m_resolver, the
	// same database path and generation, the same install) when the run is taken, so that the creates' resolves read no
	// .fxsxml on the render thread (ArtResolver::adopt; test_art_cache.cpp adopted_rows_equal)
	std::vector<std::tuple<std::string, cu::UnitStatus, std::shared_ptr<const cu::UnitArt>>> warmArt;
	std::set<std::string> warmArtRows;
	~OpenRun()
	{
		if(th.joinable())
			th.join();
		r.reset();   // before env: the renderer points into it
		env.reset();
		if(dev)
			dev->Release();
	}
	void run(EnvOpener opener)
	{
		const int64_t t0 = srvrender::Qpc();
		try
		{
			std::string why;
			envReused = env != nullptr;
			if(!env)
			{
				env.reset(new Env());
				if(!opener(db, *env, why))
				{
					envWhy = why.empty() ? "the environment did not open" : why;
					env.reset();
				}
			}
			if(env)
			{
				const int64_t t1 = srvrender::Qpc();
				envMs = srvrender::QpcToMs(t1 - t0);
				r.reset(new cu::UnitRenderer());
				openSt = r->open(dev, hostFiles ? *hostFiles : env->gf, *env->db, env->exe, env->install);
				const int64_t t2 = srvrender::Qpc();
				openMs = srvrender::QpcToMs(t2 - t1);
				if(openSt.ok() && r->models())
					r->models()->setReleaseAfterUpload(releaseAfterUpload);   // ticket 5105
				if(hostFiles)   // ticket 5105: open() was the database's only reader; freed here, before the rows load into the heap
					env.reset();
				if(openSt.ok())
				{
					for(const auto& w : warm)
					{
						if(cancel)
						{
							rowsSkipped++;
							continue;
						}
						cu::UnitArt art;
						std::vector<const cu::UnitModel*> models;
						// the same call prepare makes per unit (rowOf + the row cache); a failed row is cached with its status,
						// as prepare would cache it, and counted here only
						if(r->loadUnit(w.first, &w.second, art, models).ok())
							rowsOk++;
						else
							rowsFailed++;
					}
					const int64_t t3 = srvrender::Qpc();
					rowsMs = srvrender::QpcToMs(t3 - t2);
					if(!cancel && r->models())
						uploadSt = r->models()->upload(dev);
					const int64_t t4 = srvrender::Qpc();
					uploadMs = srvrender::QpcToMs(t4 - t3);
					if(warmAnim && warmPose)   // ticket 5298: the controller and its pose module from the loaded rows (cached now)
					{
						const size_t b0 = warmPose->cache().stats().binds;
						const size_t wb0 = warmAnim->controller().bindStats().warm_binds;
						for(const auto& w : warm)
						{
							if(cancel)
								break;
							cu::UnitArt art;
							std::vector<const cu::UnitModel*> models;
							if(!r->loadUnit(w.first, &w.second, art, models).ok())
								continue;
							const int64_t c0 = srvrender::Qpc();
							{   // 22.4: the row's resolution as this renderer's resolver holds it, for the controller's resolver
								std::shared_ptr<const cu::UnitArt> sa;
								const cu::UnitStatus as = r->art().resolve_shared(art.art_row, sa);
								if(as.ok() && sa && warmArtRows.insert(art.art_row).second)
									warmArt.emplace_back(art.art_row, as, sa);
							}
							warmMembers += warmAnim->warmMembers(art);
							// ticket 5347 (unit-controller.md 23): the clips of the states a figure of this art can hold at its
							// first drawn frame (Controller::startClips), bound below per mesh as that frame's programs bind them
							std::vector<std::vector<std::string>> startClips;
							if(warmStartClips)
								warmAnim->startClips(art, startClips);
							warmCtlMs += srvrender::QpcToMs(srvrender::Qpc() - c0);
							for(size_t m = 0; m < art.members.size() && m < models.size(); ++m)
							{
								const cu::UnitModel* um = models[m];
								if(!um)
									continue;
								for(const cu::ModelMesh& mesh : um->meshes)
								{
									if(mesh.material == cu::Material::Static && mesh.bones == 0)
										continue;   // prepare's rule: no pose for such a mesh
									cu::PoseRequest rq;
									rq.unit = &w.first;
									rq.member = &art.members[m];
									rq.model = um;
									rq.mesh = &mesh;
									rq.scale = art.members[m].scale;
									cu::Float4 rows[cu::kPaletteBones * 3];
									warmRequests++;
									if(!warmPose->rows(rq, rows).ok())
										warmFailed++;   // prepare meets the same status at the unit's first frame, as before
									if(m < startClips.size())   // ticket 5347
									{
										const int64_t s0 = srvrender::Qpc();
										const size_t sb0 = warmPose->cache().stats().binds;
										for(const std::string& clip : startClips[m])
										{
											warmStartRequests++;
											if(!warmPose->warmClip(rq, clip).ok())
												warmStartFailed++;   // the first use meets the same status, as before
										}
										warmStartBinds += warmPose->cache().stats().binds - sb0;
										warmStartMs += srvrender::QpcToMs(srvrender::Qpc() - s0);
									}
								}
							}
							for(const auto& sc : startClips)
								warmStartNamed += sc.size();
						}
						warmClips = warmPose->cache().stats().binds - b0;
						warmBinds = warmAnim->controller().bindStats().warm_binds - wb0;
						warmMs = srvrender::QpcToMs(srvrender::Qpc() - t4);
					}
				}
			}
		}
		catch(const std::exception& e)
		{
			envWhy = std::string("exception: ") + e.what();
			r.reset();
		}
		catch(...)
		{
			envWhy = "exception";
			r.reset();
		}
		ms = srvrender::QpcToMs(srvrender::Qpc() - t0);
		done = true;
	}
};

// Issue 4457 / 4456: the scene's port: the table copies through the host's recording feed when one is given
// (useFeedSource), the unit database always from the port the scene was made with.
struct SwitchPort : FeedPort
{
	FeedPort& base;
	srvrender::FeedSource* src = nullptr;
	explicit SwitchPort(FeedPort& b) : base(b) {}
	void copyUnits(std::vector<SrvFeed::UnitRecord>& out, uint32_t& gen) override
	{
		if(src)
			src->copyUnits(out, gen);
		else
			base.copyUnits(out, gen);
	}
	void copyPlayers(std::vector<SrvFeed::PlayerRecord>& out) override
	{
		if(src)
			src->copyPlayers(out);
		else
			base.copyPlayers(out);
	}
	bool unitDatabase(std::wstring& path, uint32_t& gen) override { return base.unitDatabase(path, gen); }
};

class UnitsHost : public SceneUnits, public UnitsHostProbe
{
public:
	UnitsHost(const UnitsOptions& o, FeedPort& port, EnvOpener env, LogFn log, ClockFn clock)
	    : m_opt(o), m_port(port), m_switch(port), m_open(std::move(env)), m_log(std::move(log)), m_clock(std::move(clock)),
	      // ticket 0711 (R6): the core's lines go through say(), so that those of a frame job's beginBody are collected
	      m_core(m_switch, m_log ? LogFn([this](const char* line) { say(line); }) : LogFn())
	{
		m_core.setPositionsExe(m_opt.positionsExe);   // issue 4755
		if(m_opt.anim)
			m_core.setAnimFeed(&m_animFeed);
		// ticket 5105, TEST ONLY: the before arms of one build (C5_RENDER_UNITS_KEEP_CPU_COPIES=1: the drawing renderer keeps
		// its textures' and meshes' CPU copies; C5_RENDER_UNITS_DRAW_OWN_ENV=1: the worker's renderer reads the pre-check's
		// files and the host keeps that environment, as 0704 built it)
		char v[8] = {};
		if(GetEnvironmentVariableA("C5_RENDER_UNITS_KEEP_CPU_COPIES", v, sizeof(v)) && v[0] == '1')
		{
			m_releaseAfterUpload = false;
			say("LOUD: units: TEST ENV C5_RENDER_UNITS_KEEP_CPU_COPIES=1: the drawing renderer keeps its CPU copies after the upload "
			    "(ticket 5105's before arm)");
		}
		v[0] = 0;
		if(GetEnvironmentVariableA("C5_RENDER_UNITS_DRAW_OWN_ENV", v, sizeof(v)) && v[0] == '1')
		{
			m_drawOwnEnv = true;
			say("LOUD: units: TEST ENV C5_RENDER_UNITS_DRAW_OWN_ENV=1: the worker's renderer reads the pre-check's files, the host "
			    "keeps that environment (ticket 5105's before arm)");
		}
		// ticket 5298, TEST ONLY: C5_RENDER_UNITS_POSE_WARM=0: the worker leaves the controller's pose module cold (before 5298)
		v[0] = 0;
		if(GetEnvironmentVariableA("C5_RENDER_UNITS_POSE_WARM", v, sizeof(v)) && v[0] == '0')
		{
			m_poseWarm = false;
			say("LOUD: units: TEST ENV C5_RENDER_UNITS_POSE_WARM=0: the drawing renderer's worker does not warm the controller's "
			    "pose module (ticket 5298's before arm)");
		}
		// ticket 5347, TEST ONLY: C5_RENDER_UNITS_START_CLIPS=0: the worker does not bind the start states' clips (after 5298)
		v[0] = 0;
		if(GetEnvironmentVariableA("C5_RENDER_UNITS_START_CLIPS", v, sizeof(v)) && v[0] == '0')
		{
			m_startClipsWarm = false;
			say("LOUD: units: TEST ENV C5_RENDER_UNITS_START_CLIPS=0: the drawing renderer's worker does not bind the clips of the "
			    "controller's start states (ticket 5347's before arm)");
		}
		// ticket 5138, TEST ONLY: the OFF arm of the fog filter's fight keep (C5_RENDER_UNITS_FIGHT_FOG=0: as before 5138)
		v[0] = 0;
		if(GetEnvironmentVariableA("C5_RENDER_UNITS_FIGHT_FOG", v, sizeof(v)) && v[0] == '0')
		{
			m_opt.fightKeepsFogged = false;
			say("LOUD: units: TEST ENV C5_RENDER_UNITS_FIGHT_FOG=0: the fog filter hides a unit a running fight or an open walk "
			    "names on a plot the active team does not see (ticket 5138's off arm, the filter as before 5138)");
		}
		// ticket 5137, TEST ONLY: the OFF arm of the fight's end of a teleport hold (C5_RENDER_UNITS_FIGHT_HOLD_END=0: main's
		// rule, the fight laid out from the held root)
		v[0] = 0;
		if(GetEnvironmentVariableA("C5_RENDER_UNITS_FIGHT_HOLD_END", v, sizeof(v)) && v[0] == '0')
		{
			m_opt.fightEndsTeleportHold = false;
			say("LOUD: units: TEST ENV C5_RENDER_UNITS_FIGHT_HOLD_END=0: a combat naming a unit a teleport holds leaves the hold "
			    "at the held root (ticket 5137's off arm, the rule before 5137)");
		}
		m_core.setFightEndsTeleportHold(m_opt.fightEndsTeleportHold);   // ticket 5137
	}
	~UnitsHost() override
	{
		endReads();   // ticket 5801
		if(m_pre && m_pre->th.joinable())
			m_pre->th.join();
		if(m_openRun)
		{
			m_openRun->cancel = true;   // ticket 0704: joined by its destructor (the rows not yet loaded are skipped)
			m_openRun.reset();          // ticket 5298: joined here, before m_anim (declared after it) goes: the run may warm its pose module
		}
	}

	// ---- SceneUnits ----
	// Ticket 0711 (R2): every entry point below asks the owner flag first; while a frame job runs beginBody, a call from any
	// other thread is a violation (counted, LOUD, fatal in test runs: srv_frame_jobs.h FrameJobOwner)
	void setDevice(ID3D11Device* dev) override
	{
		m_owner.mayCall("UnitsHost::setDevice");
		if(dev == m_dev)
			return;
		dropPlans();
		dropDraw();   // the drawing renderer's GPU objects go with the device; re-opened at the next draw
		m_fx.reset();   // ticket 4791: the model effects' GPU objects too (made again on the next instance)
		m_fxFailed = false;
		if(m_trig && m_trig->particles())   // ticket 4790: the particles' GPU objects go with the device (made at the next draw)
			m_trig->particles()->setDevice(dev);
		m_particlesFailed = false;
		if(m_trig && m_trig->extraParticles())   // ticket 4989: the extras' particles the same way
			m_trig->extraParticles()->setDevice(dev);
		m_xParticlesFailed = false;
		if(m_openRun)
			m_openRun->cancel = true;   // ticket 0704: a worker's open on the old device ends early; openDraw drops it and starts again
		m_dev = dev;
	}
	// issue 4457 / 4456: the drain's clock (the recorder's when recording: feed.bin's drainMs), else read here
	bool feed(const SrvFeed::Batch& b, double drainMs) override
	{
		m_owner.mayCall("UnitsHost::feed");
		srvrender::FrameJobsOneWriter::Scope trigWrite(m_trigWriter, "UnitsHost::feed");   // MC #12834
		const double at = m_stand.of(drainMs >= 0 ? drainMs : now());   // ticket 5819: the units' clock
		for(const SrvFeed::Event& e : b.events)
			if(e.kind == SrvFeed::kLoadBegin)
				retryAtLoad();   // ticket 5986
		if(!m_parked)
			return m_core.onBatch(b, at);
		// ticket 5730 (D255): what the table and the seeds cost with ServerUnits = 0, counted per game turn (secondLine)
		for(const SrvFeed::Event& e : b.events)
			if(e.turn > m_parkTurn)
			{
				if(m_parkTurn >= 0)
				{
					m_parkLastEvents = m_parkTurnEvents;
					m_parkLastMs = m_parkTurnMs;
					m_parkMaxMs = (std::max)(m_parkMaxMs, m_parkTurnMs);
				}
				m_parkTurn = e.turn;
				m_parkTurnEvents = 0;
				m_parkTurnMs = 0;
			}
		const uint64_t before = m_core.counters().unitEvents;
		const double t0 = srvrender::QpcToMs(srvrender::Qpc());
		const bool changed = m_core.onBatch(b, at);
		const double ms = srvrender::QpcToMs(srvrender::Qpc()) - t0;
		m_parkMs += ms;
		m_parkTurnMs += ms;
		m_parkEvents += m_core.counters().unitEvents - before;
		m_parkTurnEvents += m_core.counters().unitEvents - before;
		m_parkBatches++;
		return changed;
	}
	void park() override;                          // ticket 5730
	void unpark(const UnitsOptions& o) override;
	size_t fightsHeld() const override
	{
		m_owner.mayCall("UnitsHost::fightsHeld");
		const FightClock* fc = m_animFeed.fights();
		return (fc ? fc->playing() + fc->queued() : 0) + m_animFeed.combatsWaiting();   // ticket 5731: also those not begun yet
	}
	void setTriggers(const std::wstring& section) override;   // ticket 5731
	void setLiveWorker(std::shared_ptr<srvrender::LiveWorker> w) override   // ticket 5801
	{
		m_owner.mayCall("UnitsHost::setLiveWorker");
		endReads();
		m_worker = std::move(w);
	}
	bool takeOpened() override
	{
		const bool o = m_opened;
		m_opened = false;
		return o;
	}
	bool readsForSwitch() const override { return m_base || m_dataJob; }
	bool triggersWait() const override
	{
		m_owner.mayCall("UnitsHost::triggersWait");
		return m_trigWaits || m_trigReads;   // ticket 5801: not read yet
	}
	void skipScene() override
	{
		m_owner.mayCall("UnitsHost::skipScene");
		if(!m_frameBegun)
			return;
		m_frameBegun = false;       // its plans are used once, as in drawScene
		m_lastFrameOk = m_frameOk;
	}
	// the unit database in force; false: none yet
	bool database(std::wstring& db, uint32_t& gen)
	{
		if(m_opt.dbOverride.empty())
			return m_port.unitDatabase(db, gen);
		db = m_opt.dbOverride;
		gen = 1;
		return true;
	}
	void useFeedSource(srvrender::FeedSource* src) override
	{
		m_owner.mayCall("UnitsHost::useFeedSource");
		m_switch.src = src;
		say(src ? "units: the scene's table copies go through the recording feed (feed.bin records 3 and 6 of caller 1)"
		        : "units: the scene's table copies go to the live feed");
	}
	void poll() override
	{
		m_owner.mayCall("UnitsHost::poll");
		srvrender::FrameJobsOneWriter::Scope trigWrite(m_trigWriter, "UnitsHost::poll");   // MC #12834: the stream made or dropped
		if(m_parked)   // ticket 5730: no database is opened, a pre-check's end waits for the next switch on
			return;
		std::wstring db;
		uint32_t gen = 0;
		const bool have = database(db, gen);
		if(have && (!m_haveDb || gen != m_dbGen))
			startDatabase(db, gen);
		liveReads();   // ticket 5801: nothing without a switch
		if(m_pre && m_pre->done)
			evaluate();
	}
	void setPlotStates(const uint8_t* states, size_t n, uint32_t width, uint32_t height, uint32_t gen) override   // issue 4463
	{
		m_owner.mayCall("UnitsHost::setPlotStates");
		if(!states || !n)
		{
			m_havePlotStates = false;
			handParticleFog();   // ticket 4790: no fog known (FOWMask: visible)
			return;
		}
		if(m_havePlotStates && gen == m_plotStatesGen && width == m_plotStatesW && height == m_plotStatesH && n == m_plotStates.size())
			return;
		m_plotStates.assign(states, states + n);
		m_plotStatesW = width;
		m_plotStatesH = height;
		m_plotStatesGen = gen;
		m_havePlotStates = true;
		handParticleFog();   // ticket 4790: the table moved or changed
	}
	void setPlotTable(const SrvFeed::PlotRecord* plots, size_t n, uint32_t width, uint32_t height, uint32_t gen) override   // 5052 (T)
	{
		m_owner.mayCall("UnitsHost::setPlotTable");
		if(!m_opt.triggerTerrain)
			return;   // the knob off: nothing kept (the scene as before)
		m_plotTable.set(plots, n, width, height, gen);
	}
	// 5052 (T): the trigger stream's UnitTerrainFn: the unit's plot (its record) in the copy above, the tag by stock's rule.
	// False (the stream's DIRT, counted terrainStandIn and plotNoTable): no table, no record, a plot outside the table.
	bool unitPlotTag(int32_t player, int32_t unit, std::string& out)
	{
		int32_t terrain = -1, feature = -1;
		if(!m_trig || !m_plotTable.unitPlot(m_core, player, unit, terrain, feature))
			return false;
		return m_trig->plotTag(terrain, feature, out);
	}
	void drawScene(ID3D11DeviceContext* ctx, ID3D11RenderTargetView* rtv, ID3D11DepthStencilView* dsv, uint32_t w, uint32_t h,
	               const UnitsCamera& cam, const c5r::heightfield::HeightGrid* grid) override;
	void beginFrame(const UnitsCamera& cam, const c5r::heightfield::HeightGrid* grid) override;
	bool beginHead(const UnitsCamera& cam, const c5r::heightfield::HeightGrid* grid) override;   // ticket 0711
	bool fightWaits() const override { return m_trig && m_anim && m_animFeed.fightWaits(); }   // ticket 5806
	bool closeUnseen(const UnitsCamera& cam, const c5r::heightfield::HeightGrid* grid) override;
	void beginBody(std::vector<std::string>* lines) override;                                     // ticket 0711
	void beginJoined(const srvrender::FrameJobResult& r) override;                                 // ticket 0711
	srvrender::FrameJobOwner* jobOwner() override { return &m_owner; }                             // ticket 0711 (R2)
	void drawReflection(ID3D11DeviceContext* ctx, ID3D11RenderTargetView* rtv, ID3D11DepthStencilView* dsv, uint32_t size,
	                    const float* shadowMatrix1) override;
	bool drawMask(ID3D11DeviceContext* ctx, ID3D11RenderTargetView* rtv, uint32_t w, uint32_t h, const float* shadowMatrix0) override;   // 4785
	bool ready() const override
	{
		m_owner.mayCall("UnitsHost::ready");
		return m_passed && !m_failed && m_draw && m_draw->isOpen() && m_core.tableTaken() && m_lastFrameOk && !m_parked &&
		       !m_waitMark;   // ticket 5730: after a switch on the EXE's positions are waited for (positionWaitStep)
	}
	bool failed(std::string& why) const override
	{
		m_owner.mayCall("UnitsHost::failed");
		if(m_failed)
			why = m_failWhy;
		return m_failed;
	}
	bool animating() const override   // 4981: an extra's motion
	{
		m_owner.mayCall("UnitsHost::animating");
		return m_built.fading || (m_extras && m_extras->animating());
	}
	void secondLine(char* out, size_t n) override
	{
		m_owner.mayCall("UnitsHost::secondLine");
		if(!m_opt.tableFile.empty())
			writeTable();   // issue 4460: TEST ONLY (render_test_units_table)
		if(m_parked)   // ticket 5730 (D255)
		{
			parkedText("units parked 1s:", out, n);
			return;
		}
		if(!m_opt.animFile.empty() && m_animRecord.dirty() && m_animRecord.frames() != m_animPostedFrames)   // issue 4456: TEST ONLY (render_test_units_anim)
		{
			// ticket 5054: a copy of the record, written by the TEST files' worker
			std::shared_ptr<AnimRecord> rec = std::make_shared<AnimRecord>(m_animRecord);
			const std::wstring path = m_opt.animFile;
			if(testPost(3, [rec, path](std::string& why) { return rec->write(path, why); }))
				m_animPostedFrames = m_animRecord.frames();
		}
		testCollect();
		if(++m_secondLines % 60 == 0 && m_draw && m_draw->models())   // ticket 5105: what the drawing renderer keeps, once a minute
		{
			const cu::ModelCache::CpuBytes cb = m_draw->models()->cpuBytes();
			char ml[400];
			snprintf(ml, sizeof(ml),
			         "units mem 60s: rows=%zu models=%zu meshes=%zu textures=%zu gpu_textures=%zu vertex_mb=%.1f index_mb=%.1f "
			         "texture_file_mb=%.1f texture_payload_mb=%.1f release_after_upload=%d draw_env=%s",
			         m_draw->cachedRows(), cb.models, cb.meshes, cb.textures, cb.gpuTextures, cb.vertexBytes / 1048576.0,
			         cb.indexBytes / 1048576.0, cb.textureFileBytes / 1048576.0, cb.texturePayloadBytes / 1048576.0,
			         m_draw->models()->releaseAfterUpload() ? 1 : 0,
			         m_drawRun ? (m_drawRun->env ? "worker" : "host") : "host");
			say(ml);
		}
		const CoreCounters& c = m_core.counters();
		snprintf(out, n,
		         "units 1s: ready=%d precheck=%s table=%zu listed=%zu culled=%zu not_drawn=%zu drawn_frames=%lld pass_draws=%llu "
		         "not_ready_frames=%lld refused=%llu colour_unknown=%llu out_of_step=%llu fog_hidden=%zu fog=%s anim_drawn=%zu anim_quiet=%zu "
		         "anim_ms_max=%.1f frame_ms_max=%.1f slow_frames=%llu anim_unread=%llu anim_revived=%llu anim_not_formed=%llu "
		         "anim_recreated=%llu anim_rereads=%llu",
		         ready() ? 1 : 0, precheckState(), m_core.tableSize(), m_built.listed, m_built.culled, m_built.notDrawn,
		         (long long)m_drawnFrames, (unsigned long long)m_passDraws, (long long)m_notReadyFrames,
		         (unsigned long long)c.byStatus[(int)Status::kUnitRefused], (unsigned long long)c.byStatus[(int)Status::kColourUnknown],
		         (unsigned long long)c.byStatus[(int)Status::kAllocatorOutOfStep], m_fogHidden, m_fogState, m_animDrawn, m_animQuiet,
		         m_animMsMax, m_frameMsMax, (unsigned long long)m_slowFrames, m_animUnread, m_animRevived,
		         (unsigned long long)m_animFeed.counters().createsNotFormed, (unsigned long long)m_animFeed.counters().recreated,
		         (unsigned long long)m_animFeed.counters().rereads);   // issue 4739
		m_animMsMax = 0;   // issue 4468: the maxima are per line (per second)
		m_frameMsMax = 0;
		// issue 4755: the position source and its counts (since the start)
		const size_t used = strlen(out);
		if(used < n)
		{
			const PosCounters& p = m_core.posCounters();
			snprintf(out + used, n - used,
			         " pos=%s positions=%llu arrivals=%llu walks=%llu open=%zu arrived=%llu quiet_ends=%llu place_ends=%llu before_move=%llu "
			         "pos_bad=%llu pos_unknown=%llu exe_frame=%llu",
			         m_opt.positionsExe ? "exe" : "own", (unsigned long long)p.positions, (unsigned long long)p.arrivals,
			         (unsigned long long)p.walks, m_core.walksOpen(), (unsigned long long)p.arrived, (unsigned long long)p.quietEnds,
			         (unsigned long long)p.placeEnds, (unsigned long long)p.beforeMove, (unsigned long long)p.bad,
			         (unsigned long long)p.unknownUnit, (unsigned long long)p.lastExeFrame);
			const size_t usedW = strlen(out);
			if(m_waitMark && usedW < n)   // ticket 5730: only while it holds the switch on back
				snprintf(out + usedW, n - usedW, " position_wait_frames=%lld", (long long)m_waitFrames);
		}
		// ticket 0707: the second's begun frames and the MEAN of beginFrame's parts per begun frame (ms): build + fog filter,
		// the controller (with route S's poll), prepare, the whole begin
		const size_t used3 = strlen(out);
		if(used3 < n)
		{
			const double bn = m_beginSecN > 0 ? (double)m_beginSecN : 1.0;
			snprintf(out + used3, n - used3, " begun=%lld begin_ms=%.3f/%.3f/%.3f/%.3f", (long long)m_beginSecN, m_beginSecSum[0] / bn,
			         m_beginSecSum[1] / bn, m_beginSecSum[2] / bn, m_beginSecSum[3] / bn);
		}
		m_beginSecN = 0;
		for(double& s : m_beginSecSum)
			s = 0;
		// ticket 0711 (J1): the second's begins that ran as a frame job (jobs), the mean of the job's own time (job_ms, on
		// whichever thread ran it), the render thread's wait for a worker's run at the join (join_wait_ms mean/max) and the
		// jobs no worker had claimed at the join, run there by the render thread (inline, R4)
		const size_t used4 = strlen(out);
		if(used4 < n)
		{
			const double jn = m_jobSecN > 0 ? (double)m_jobSecN : 1.0;
			snprintf(out + used4, n - used4, " jobs=%lld job_ms=%.3f join_wait_ms=%.3f/%.3f inline=%lld", (long long)m_jobSecN,
			         m_jobSecMs / jn, m_jobSecWait / jn, m_jobSecWaitMax, (long long)m_jobSecInline);
		}
		// ticket 5250 (U2 step 2): the evaluation's pure range: items by claimer (the job's thread, the render thread at the
		// join, a pool worker), the render thread's mean time in items per job (join_help_ms; join_wait_ms stays its sleep)
		// and the closes' waits for a helper inside an item (range_close_ms mean per range / max)
		const size_t used5 = strlen(out);
		if(used5 < n)
		{
			const double jn = m_jobSecN > 0 ? (double)m_jobSecN : 1.0;
			const double rn = m_jobSecRanges > 0 ? (double)m_jobSecRanges : 1.0;
			snprintf(out + used5, n - used5, " range_items=%llu/%llu/%llu join_help_ms=%.3f range_close_ms=%.3f/%.3f",
			         (unsigned long long)m_jobSecRangeItems[0], (unsigned long long)m_jobSecRangeItems[1],
			         (unsigned long long)m_jobSecRangeItems[2], m_jobSecHelpMs / jn, m_jobSecCloseMs / rn, m_jobSecCloseMax);
		}
		m_jobSecN = m_jobSecInline = 0;
		m_jobSecMs = m_jobSecWait = m_jobSecWaitMax = 0;
		m_jobSecRangeItems[0] = m_jobSecRangeItems[1] = m_jobSecRangeItems[2] = 0;
		m_jobSecRanges = 0;
		m_jobSecHelpMs = m_jobSecCloseMs = m_jobSecCloseMax = 0;
		// ticket 5117 (4): the controller's dead-entry repairs since it opened (5102), the units' last field (the extras'
		// " | x" part follows when an extra runs)
		const size_t used6 = strlen(out);
		if(used6 < n)
			snprintf(out + used6, n - used6, " anim_dead_entry=%zu", m_anim ? m_anim->deadEntryRepairs() : (size_t)0);
		trigLine("units trigger 1s", true);   // ticket 4728
		extrasText(out, n);   // issue 4981
	}
	void totalsLine(char* out, size_t n) override
	{
		m_owner.mayCall("UnitsHost::totalsLine");
		if(m_parkBatches)   // ticket 5730: a line of its own, only when the scene was parked
		{
			char pl[512];
			parkedText("units parked totals:", pl, sizeof(pl));
			say(pl);
		}
		const CoreCounters& c = m_core.counters();
		const SeedCounters sc = m_core.seedCounters();
		std::string st;
		for(int i = 0; i < (int)Status::kCount; ++i)
			st += std::string(" ") + statusName((Status)i) + "=" + std::to_string(c.byStatus[i]);
		snprintf(out, n,
		         "units totals: ready=%d precheck=%s entries=%zu precheck_ms=%.0f batches=%llu unit_events=%llu table_copies=%llu frames=%llu "
		         "listed=%llu culled=%llu drawn_units=%llu pass_draws=%llu not_ready_frames=%lld no_grid_frames=%lld dumps=%llu | seeds "
		         "created=%llu freed=%llu held=%llu episodes=%llu | anim %s frames=%llu events=%llu creates=%llu removes=%llu held=%zu "
		         "not_held=%llu arrive_no_facing=%llu not_formed=%llu work_stops=%llu work_unknown=%llu redraws=%llu player_changes=%llu resyncs=%llu start_frame=%lld | "
		         "fog hidden_units=%llu unfiltered_frames=%lld |%s",
		         ready() ? 1 : 0, precheckState(), m_preEntries, m_preMs, (unsigned long long)c.batches, (unsigned long long)c.unitEvents,
		         (unsigned long long)c.tableCopies, (unsigned long long)c.frames, (unsigned long long)c.listed, (unsigned long long)c.culled,
		         (unsigned long long)c.drawnUnits, (unsigned long long)m_passDraws, (long long)m_notReadyFrames, (long long)m_noGridFrames,
		         (unsigned long long)m_dumps, (unsigned long long)sc.created, (unsigned long long)sc.freed, (unsigned long long)sc.heldRemovals,
		         (unsigned long long)sc.outOfStepEpisodes, !m_opt.anim ? "off" : m_anim && m_anim->isOpen() ? "on" : "not-open",
		         (unsigned long long)m_animFeed.counters().frames, (unsigned long long)m_animFeed.counters().events,
		         (unsigned long long)m_animFeed.counters().creates, (unsigned long long)m_animFeed.counters().removes, m_animFeed.held(),
		         (unsigned long long)m_animFeed.counters().droppedNotHeld,
		         (unsigned long long)m_animFeed.counters().arrivesNoFacing,   // ticket 5165
		         (unsigned long long)m_animFeed.counters().createsNotFormed,
		         (unsigned long long)m_animFeed.counters().workStops, (unsigned long long)m_animFeed.counters().workUnknown,
		         (unsigned long long)m_animFeed.counters().redraws, (unsigned long long)m_animFeed.counters().playerChanges,
		         (unsigned long long)m_animFeed.counters().resyncs, (long long)m_animStartFrame, (unsigned long long)m_fogHiddenTotal,
		         (long long)m_fogUnfilteredFrames, st.c_str());
		// issue 4755: the positions' totals (compact: the line is near the log's line body)
		const size_t used = strlen(out);
		if(used < n)
		{
			const PosCounters& p = m_core.posCounters();
			const AnimCounters& ac = m_animFeed.counters();
			snprintf(out + used, n - used,
			         " | pos %s p=%llu a=%llu in=%llu out=%llu w=%llu mv=%llu arr=%llu idle=%llu quiet=%llu place=%llu rm=%llu load=%llu "
			         "f7=%llu unk=%llu bad=%llu ooo=%llu own=%llu hold=%llu first_max=%lld first_over2=%llu marks=%llu arrives=%llu deferred=%llu",
			         m_opt.positionsExe ? "exe" : "own", (unsigned long long)p.positions, (unsigned long long)p.arrivals,
			         (unsigned long long)p.inWalk, (unsigned long long)p.noWalk, (unsigned long long)p.walks, (unsigned long long)p.moves,
			         (unsigned long long)p.arrived, (unsigned long long)p.arrivalsIdle, (unsigned long long)p.quietEnds,
			         (unsigned long long)p.placeEnds, (unsigned long long)p.removeEnds, (unsigned long long)p.loadEnds,
			         (unsigned long long)p.beforeMove, (unsigned long long)p.unknownUnit, (unsigned long long)p.bad,
			         (unsigned long long)p.outOfOrder, (unsigned long long)p.ignoredOwn, (unsigned long long)p.holdFrames,
			         (long long)p.firstPosFramesMax, (unsigned long long)p.firstPosOver2, (unsigned long long)p.frameMarks,
			         (unsigned long long)ac.arrives, (unsigned long long)ac.arrivesDeferred);
			// ticket 5802: walks under way at a switch to 1 (only once there were some: else the line as before). The core's
			// candidates / late walks / expired over the process; the feed's start walks and late moves since the last switch on
			const size_t used8 = strlen(out);
			if((p.lateCands || ac.startWalks || ac.startWalksSkipped) && used8 < n)
				snprintf(out + used8, n - used8, " late=%llu/%llu/%llu start_walks=%llu/%llu/%llu late_moves=%llu",
				         (unsigned long long)p.lateCands, (unsigned long long)p.lateWalks, (unsigned long long)p.lateExpired,
				         (unsigned long long)ac.startWalks, (unsigned long long)ac.startWalksHeld,
				         (unsigned long long)ac.startWalksSkipped, (unsigned long long)ac.lateMoves);
			// ticket 5065: the hold behind walks (only while its table holds a kind: off, the line as before 5065)
			const size_t used2 = strlen(out);
			if(m_animFeed.holdsAnyAfterWalk() && used2 < n)
				snprintf(out + used2, n - used2, " after_walk=%llu/%llu/%llu", (unsigned long long)ac.afterWalkHeld,
				         (unsigned long long)ac.afterWalkReleased, (unsigned long long)ac.afterWalkNoWalk);
			// ticket 5066 (a): the mover's combats behind walks (only while the table holds kind 25: off, the line as before)
			const size_t used3 = strlen(out);
			if(m_animFeed.holdsAfterWalk(SrvFeed::kUnitCombat) && used3 < n)
				snprintf(out + used3, n - used3, " fight_walk=%llu/%llu/%llu", (unsigned long long)ac.fightWalkHeld,
				         (unsigned long long)ac.fightWalkBehind, (unsigned long long)ac.fightWalkDropped);
		}
		{
			// ticket 5222: the route's work given again after a marked walk's arrive (unit-controller.md 21)
			const size_t used5 = strlen(out);
			if(used5 < n)
				snprintf(out + used5, n - used5, " route_work=%llu", (unsigned long long)m_animFeed.counters().routeWorkAgain);
			// ticket 5461 F1: the kept work given after a create from the table (the start after a load, a resync)
			const size_t used5b = strlen(out);
			if(used5b < n)
				snprintf(out + used5b, n - used5b, " work_restored=%llu", (unsigned long long)m_animFeed.counters().workRestored);
			// ticket 5465 F2: the activate holds: opened / ops held / ended by the clip's end / no clip / the bound / by an event
			const size_t used5c = strlen(out);
			if(used5c < n)
			{
				const AnimCounters& a5465 = m_animFeed.counters();
				snprintf(out + used5c, n - used5c, " activate=%llu/%llu/%llu/%llu/%llu/%llu", (unsigned long long)a5465.activateHolds,
				         (unsigned long long)a5465.activateHeldOps, (unsigned long long)a5465.activateEnded,
				         (unsigned long long)a5465.activateNoClip, (unsigned long long)a5465.activateBound,
				         (unsigned long long)a5465.activateByEvent);
			}
			// ticket 5237: the figures' stops with the EXE's root (only while on: off, the line as before)
			const size_t used6 = strlen(out);
			if(m_core.walkStops() && m_opt.positionsExe && used6 < n)
			{
				const PosCounters& p = m_core.posCounters();
				const AnimCounters& ac = m_animFeed.counters();
				snprintf(out + used6, n - used6, " stops=%llu/%llu/%llu stands=%llu/%llu/%llu/%llu stop_frames=%llu/%llu/%llu",
				         (unsigned long long)p.rootStops, (unsigned long long)p.rootStopsLeg, (unsigned long long)p.rootResumes,
				         (unsigned long long)ac.stands, (unsigned long long)ac.standsDropped, (unsigned long long)ac.resumes,
				         (unsigned long long)ac.arrivesStood, (unsigned long long)p.stopArrivals,
				         (unsigned long long)p.stopFramesSum, (unsigned long long)p.stopFramesMax);
			}
			// ticket 5256: 5219's coreless walks opened / ended by an arrival / by F9's quiet rule / adopted by a core walk
			// (mode exe with AnimFeed::setCorelessWalkEnds on, its default; else the line as before)
			const size_t used7 = strlen(out);
			if(m_animFeed.corelessWalkEnds() && m_opt.positionsExe && used7 < n)
			{
				const AnimCounters& ac = m_animFeed.counters();
				snprintf(out + used7, n - used7, " coreless=%llu/%llu/%llu/%llu", (unsigned long long)ac.corelessWalks,
				         (unsigned long long)ac.corelessArrived, (unsigned long long)ac.corelessQuiet,
				         (unsigned long long)ac.corelessAdopted);
			}
		}
		if(m_animFeed.airCap() > 0 && m_animFeed.fights())   // ticket 4988: only with the cap on (off: the line as before)
		{
			const size_t used4 = strlen(out);
			if(used4 < n)
				snprintf(out + used4, n - used4, " air_cap=%gs/%llu", m_animFeed.airCap(),
				         (unsigned long long)m_animFeed.fights()->counters().airCapped);
		}
		const size_t used2 = strlen(out);   // ticket 0711: the begins run as frame jobs, and those run inline at the join
		if(used2 < n)
			snprintf(out + used2, n - used2, " | jobs %lld inline=%lld", (long long)m_jobsTotal, (long long)m_jobsInlineTotal);
		const size_t used5 = strlen(out);   // ticket 5138: only when a fight kept a fogged unit (else the line as before)
		if(m_fogKeptTotal && used5 < n)
			snprintf(out + used5, n - used5, " fog_fight_kept=%llu", (unsigned long long)m_fogKeptTotal);
		trigLine("units trigger totals", false);   // ticket 4728
		// issue 4981, ticket 5273: the extras' part, a line of its own (on this line it was cut at the render log's line body,
		// unit-combat-server.md 18.96); only with a module attached (none: no line)
		if(m_extras && m_extras->anyOn())   // ticket 5670: kept with none in effect: no line then, as before
		{
			char xl[2048] = "units extras totals:";
			extrasText(xl, sizeof(xl));
			say(xl);
		}
	}
	// ticket 4728: the trigger stream's records and the effect routes, a line of its own (changedOnly: the 1 s line's, only
	// when a count moved)
	void trigLine(const char* head, bool changedOnly)
	{
		if(!m_trig || !m_trig->emitter())
			return;
		const srveffects::EmitterCounters& e = m_trig->emitter()->counters();
		const srveffects::GeometryCounters* g = m_trig->geometry() ? &m_trig->geometry()->counters() : nullptr;
		char tl[768];   // 5364: was 640 (the render log's line body is 4,096)
		// 4783 (W33 #8801, MC #8807 (3)): late = the late combat results taken / applied through the ring (to a record not
		// yet added + to a fight of the clock) / for no fight held; oz = fights' OwnerEnds still without an event id;
		// 4732: tail = records sent in a victory tail (R7's unit-owned form, owner 0 and fightSeq 0: sounds and effects)
		// 5256: late_rec / late_fight = applied's two parts apart (applied= stays their sum: 16.10's L and the scripts read it)
		const AnimCounters& ac = m_animFeed.counters();
		snprintf(tl, sizeof tl, "fights=%llu ss=%llu es=%llu em=%llu est=%llu oe=%llu redraws=%llu back=%llu routes=%d planned=%llu "
		         "bones=%llu/%llu late=%llu applied=%llu late_nofight=%llu late_rec=%llu late_fight=%llu oz=%llu tail=%llu tier=%llu",
		         (unsigned long long)e.fights, (unsigned long long)e.kinds[VPTRIG_SOUND_START], (unsigned long long)e.kinds[VPTRIG_EFFECT_START],
		         (unsigned long long)e.kinds[VPTRIG_EFFECT_MOVE], (unsigned long long)e.kinds[VPTRIG_EFFECT_STOP],
		         (unsigned long long)e.kinds[VPTRIG_OWNER_END], (unsigned long long)e.redraws, (unsigned long long)e.framesBack,
		         m_trig->routes() ? 1 : 0, (unsigned long long)(g ? g->planned : 0), (unsigned long long)(g ? g->boneOk : 0),
		         (unsigned long long)(g ? g->boneAsks : 0), (unsigned long long)ac.lateResults,
		         (unsigned long long)(ac.lateToRecord + ac.lateToFight), (unsigned long long)ac.lateNoFight,
		         (unsigned long long)ac.lateToRecord, (unsigned long long)ac.lateToFight, (unsigned long long)ac.ownerZeroEnds, (unsigned long long)e.victoryTail,
		         (unsigned long long)e.droppedTier);   // 4737: Sound triggers the tier gate kept back
		if(m_anim)   // ticket 4742: units still moved after their fight's end (the walk home inside the fight left a gap)
		{
			const size_t used = strlen(tl);
			if(used < sizeof tl)
				snprintf(tl + used, sizeof tl - used, " resid=%llu/%llu", (unsigned long long)m_anim->motionCounters().residualWalks,
				         (unsigned long long)m_anim->motionCounters().returns);
		}
		if(m_opt.triggerStrikerWeapon || m_opt.triggerTerrain)   // ticket 5052: only with a knob on (the line as before off)
		{
			const srveffects::NameCounters nc = m_trig->nameCounters();
			const size_t used = strlen(tl);
			if(used < sizeof tl)
				snprintf(tl + used, sizeof tl - used, " sw=%llu/%llu/%llu terr=%llu/%llu/%llu/%llu",
				         (unsigned long long)nc.strikerNamed, (unsigned long long)nc.strikerCity,
				         (unsigned long long)nc.strikerNoWeapon, (unsigned long long)nc.plotFeature,
				         (unsigned long long)nc.plotTerrain, (unsigned long long)nc.plotDirt, (unsigned long long)nc.plotNoTable);
		}
		if(m_opt.triggerStrikerWeapon && m_opt.triggerCityEra)   // ticket 5058: the city-era names (absent off)
		{
			const size_t used = strlen(tl);
			if(used < sizeof tl)
				snprintf(tl + used, sizeof tl - used, " ce=%llu", (unsigned long long)m_trig->nameCounters().strikerCityEra);
		}
		if(m_opt.triggerProjectilePose && m_trig->routes())   // ticket 5064: held starts posed / scaled, launch yaws (absent off)
		{
			const srveffects::RouteCounters& rc = m_trig->routes()->counters();
			const size_t used = strlen(tl);
			if(used < sizeof tl)
				snprintf(tl + used, sizeof tl - used, " pp=%llu/%llu/%llu/%llu yaw=%llu/%llu", (unsigned long long)rc.heldBoneTransform,
				         (unsigned long long)rc.heldNoBoneTransform, (unsigned long long)rc.heldScaleMember,
				         (unsigned long long)rc.heldScaleUnknown, (unsigned long long)(g ? g->planYawUnknown : 0),
				         (unsigned long long)(g ? g->planYawToTarget : 0));
		}
		if(m_opt.triggerCityVolley && m_trig->routes() && m_trig->routes()->counters().cityLaunches)   // ticket 0742: city
			// shots at launch / flown / not / landings flown; only once a city has shot (absent off)
		{
			const srveffects::RouteCounters& rc = m_trig->routes()->counters();
			const size_t used = strlen(tl);
			if(used < sizeof tl)
				snprintf(tl + used, sizeof tl - used, " cv=%llu/%llu/%llu/%llu", (unsigned long long)rc.cityLaunches,
				         (unsigned long long)rc.cityLaunchFlights, (unsigned long long)rc.cityLaunchNotFlown,
				         (unsigned long long)rc.hitCityVolleyFlown);
			// ticket 5063 (W190): why a city shot was not flown at its launch (planHitEffect's reason), each reason once,
			// ten at most; plain lines, only once a launch was refused (absent while every shot flies)
			if(rc.cityLaunchNotFlown)
				for(const auto& kv : rc.why)
					if(kv.first.compare(0, 12, "city launch:") == 0 && m_cityLaunchWhy.size() < 10 && m_cityLaunchWhy.insert(kv.first).second)
						say("units: city shot not flown at its launch (0742, 5063): " + kv.first + " (" + std::to_string(kv.second) +
						    " so far)");
		}
		if(m_trig->routes())   // ticket 5364 (5358, effects-server.md 6.1): applied one-shot hits put at hitHeight / kept at the
			// core's z; the line's last field (absent while the routes are closed)
		{
			const srveffects::RouteCounters& rc = m_trig->routes()->counters();
			const size_t used = strlen(tl);
			if(used < sizeof tl)
				snprintf(tl + used, sizeof tl - used, " hh=%llu/%llu", (unsigned long long)rc.hitOnGround,
				         (unsigned long long)rc.hitHeightKept);
		}
		if(changedOnly && m_trigLast == tl)
			return;
		m_trigLast = tl;
		say(std::string(head) + ": " + tl);
	}
	std::string m_trigLast;   // ticket 4728
	std::set<std::string> m_cityLaunchWhy;   // ticket 5063 (W190): the city launch refusals said so far

	// ---- UnitsHostProbe ----
	UnitsCore& core() override { return m_core; }
	const BuiltFrame& lastBuilt() const override { return m_built; }
	bool precheckRunning() const override { return m_pre != nullptr || m_base != nullptr; }
	bool precheckPassed() const override { return m_passed; }
	void waitPrecheck() override
	{
		while(m_base)   // ticket 5801: a switch on: what the pre-check comes after
		{
			if(m_base->done())
				takeBase();
			else
				Sleep(1);
		}
		if(m_pre && m_pre->th.joinable())
			m_pre->th.join();
		if(m_pre)
			evaluate();
	}
	size_t precheckEntries() const override { return m_preEntries; }
	uint64_t passDraws() const override { return m_passDraws; }
	uint64_t dumpsWritten() const override { return m_dumps; }
	uint64_t prepares() const override { return m_prepares; }
	uint64_t reflectionDraws() const override { return m_reflectionDraws; }
	uint64_t maskDraws() const override { return m_maskDraws; }   // ticket 4785
	void attachExtras(std::unique_ptr<UnitsExtras> x, const Vp64Opt::Options& o, bool unitsAreOurs) override   // issue 4981
	{
		m_core.setExtras(nullptr);
		m_extras.reset();
		if(!x)
		{
			say("units: extras: module not linked (the scene as before)");
			return;
		}
		x->setLog(&ExtrasLog, this);
		x->configure(o, unitsAreOurs);
		const size_t n = x->inEffect();
		say("units: extras: module linked, " + std::to_string(n) + " in effect: " +
		    (n ? "attached" : "kept for their history only (the scene as before; ticket 5670)"));
		// ticket 5670: kept with none in effect too: every use is behind anyOn() (UnitsCore, extrasText) except track(), which
		// keeps the history a live switch-on needs (SceneUnits::liveOptions)
		m_extras = std::move(x);
		m_core.setExtras(m_extras.get());
		if(!n)
			return;   // each extra that will not run said why in configure
		if(m_draw && m_extras->wantsPlacement())   // issue 4983 (d): the placement source is chosen when the renderer opens
			dropDraw();                            // (re-opened at the next draw, as after a device loss)
	}
	UnitsExtras* extras() const override { return m_extras.get(); }
	// ticket 5670 (srv_units_scene.h SceneUnits::liveOptions)
	void liveOptions(const UnitsOptions& o, const Vp64Opt::Options& opts, bool unitsAreOurs, bool fight, bool extras) override
	{
		if(fight)
		{
			m_liveQuick = o.quickCombat;
			m_liveAirMax = o.airAnimMax;
			m_liveHitless = o.hitlessCityStrike;
			m_liveFightDue = true;
			m_liveFightWaitSaid = false;
			liveFightStep();
		}
		if(extras)
		{
			const bool particles = extraParticles();
			if(m_extras)   // the module of the start, with every extra's history (UnitsExtras::track): configured again
			{
				m_extras->configure(opts, unitsAreOurs);
				say("units: extras: configured again from the live values, " + std::to_string(m_extras->inEffect()) +
				    " in effect (ticket 5670)");
			}
			else
				attachExtras(MakeUnitsExtras(), opts, unitsAreOurs);   // a program without the module: as at a start
			if(!particles && extraParticles())
				openExtraParticles();   // ticket 5980
			if(m_draw)
				dropDraw();   // the placement source is chosen when the renderer opens: opened again at the next draw (as after a
			                  // device loss), so every standing unit is placed by the extras in force
			say(std::string("units: live: the unit extras in force from the next frame (") +
			    (m_extras && m_extras->anyOn() ? "some in effect" : "none in effect") + "); every unit placed again (ticket 5670)");
		}
	}
	// ticket 5670: the fight options wait while a fight plays (every frame's begin and at the change)
	void liveFightStep()
	{
		if(!m_liveFightDue)
			return;
		const FightClock* fc = m_animFeed.fights();
		if(fc && fc->playing())
		{
			// a fight's clip and its sound triggers are chosen with the values at its start (combat route S): never changed
			// under a fight that plays. Fights that never leave a frame free would hold the change; that is said LOUD once
			// after 60 s (review R6), and the change still waits (a frame with none playing ends every AI turn)
			const double t = m_stand.of(now());
			if(!m_liveFightWaitSaid)
			{
				say("units: live: the fight options wait until the " + std::to_string(fc->playing()) +
				    " fight(s) playing now end (ticket 5670)");
				m_liveFightWaitSince = t;
				m_liveFightWaitLoud = false;
			}
			m_liveFightWaitSaid = true;
			if(!m_liveFightWaitLoud && t - m_liveFightWaitSince > 60000.0)
			{
				m_liveFightWaitLoud = true;
				say("units: live: LOUD: the fight options have waited 60 s for a frame with no fight playing; they act at the "
				    "first such frame (ticket 5670)");
			}
			return;
		}
		m_liveFightDue = false;
		m_opt.quickCombat = m_liveQuick;
		m_opt.airAnimMax = m_liveAirMax;
		m_opt.hitlessCityStrike = m_liveHitless;
		if(m_anim)   // the load's set-up (setQuickCombat, setHitlessCityStrike, setAirCap) with the new values
		{
			m_anim->setQuickCombat(m_opt.quickCombat == 1 ? c5r::unitanim::QuickCombatV2() : c5r::unitanim::QuickCombat());
			m_anim->setHitlessCityStrike(m_opt.hitlessCityStrike);
		}
		const int airCap = m_opt.airAnimMax >= 1 && m_opt.airAnimMax <= 20 ? m_opt.airAnimMax : 0;
		m_animFeed.setAirCap((double)airCap);
		say("units: live: fight options in force from the next fight: quick combat " + std::string(m_opt.quickCombat == 1 ? "V2" : "off") +
		    ", air fight cap " + (airCap ? std::to_string(airCap) + " s" : std::string("off")) + ", hitless city strike " +
		    (m_opt.hitlessCityStrike ? "lands" : "holds (stock)") + " (ticket 5670)");
	}
	int m_liveQuick = 0, m_liveAirMax = 0;
	bool m_liveHitless = true, m_liveFightDue = false, m_liveFightWaitSaid = false, m_liveFightWaitLoud = false;
	double m_liveFightWaitSince = 0;
	const AnimRunner* animRunner() const override { return m_anim.get(); }   // ticket 5062
	srveffects::TriggerStream* triggerStream() override { return m_trig.get(); }   // ticket 5062 (W107)

private:
	static void ExtrasLog(void* ctx, const char* line) { static_cast<UnitsHost*>(ctx)->say(line); }
	std::unique_ptr<UnitsExtras> m_extras;   // issue 4981 (declared before m_core, so destroyed after it: the core points at it)
	void extrasText(char* out, size_t n)      // issue 4981: the seam's counts and the module's, appended to a line (the 1 s
	                                          // units line; ticket 5273: the 'units extras totals:' line)
	{
		if(!m_extras || !m_extras->anyOn())   // ticket 5670: the module is kept with none in effect: the line as before
			return;
		const size_t used = strlen(out);
		if(used + 1 >= n)
			return;
		const CoreCounters& c = m_core.counters();
		snprintf(out + used, n - used, " | x shown=%llu show_refused=%llu root=%llu heading=%llu scaled=%llu foot=%llu held=%llu bad=%llu",
		         (unsigned long long)c.xShown, (unsigned long long)c.xShowRefused, (unsigned long long)c.xRoot,
		         (unsigned long long)c.xHeading, (unsigned long long)c.xScaled, (unsigned long long)c.xFoot, (unsigned long long)c.xHeld,
		         (unsigned long long)c.xBad);
		const size_t used2 = strlen(out);
		if(used2 + 1 < n)
			m_extras->countsText(out + used2, n - used2);
	}
	double now() const { return m_clock ? m_clock() : srvrender::QpcToMs(srvrender::Qpc()); }
	const char* precheckState() const
	{
		return m_failed ? "FAILED" : m_passed ? "passed" : m_pre || m_base ? "running" : m_haveDb ? "none" : "no-database";
	}
	void say(const std::string& s)
	{
		// ticket 0711 (R6): inside a frame job's beginBody the line is collected (written at the join, in order)
		if(m_bodyLines && GetCurrentThreadId() == m_bodyThread)
		{
			m_bodyLines->push_back(s);
			return;
		}
		if(m_log)
			m_log(s.c_str());
	}
	void fail(const std::string& why, Status st = Status::kPrecheckFailed)
	{
		m_core.note(st, "fatal", "%s", why.c_str());
		if(!m_failed)
		{
			m_failed = true;
			m_failWhy = "units: " + why;
			m_trigReads = m_trigAhead = false;   // ticket 5801: no switch stays on its way
		}
	}
	void startDatabase(const std::wstring& db, uint32_t gen);
	bool startBase(const std::wstring& db, uint32_t gen, bool controllerOnly);   // ticket 5801: false: run and taken here, failed
	bool takeBase();   // ticket 5801: BaseJob's result into the scene; false: failed (fail() said it)
	void adoptAnim(std::unique_ptr<AnimRunner> r, bool live);   // ticket 5730: the controller into the scene, and its trigger stream
	// ---- ticket 5801 (live-options.md 6.16): the reads of a switch in the running game ----
	std::shared_ptr<srvrender::LiveWorker> m_worker;   // the scene's; made here at the first read where none was given
	std::shared_ptr<BaseJob> m_base;                   // the base that is being read, or is read and not taken
	const char m_wholeBase = 0;                        // its address: the worker's owner of a base that is not the controller alone
	std::shared_ptr<TriggerDataJob> m_dataJob;         // the same for the trigger stream's data
	std::unique_ptr<srveffects::TriggerStreamData> m_trigData;   // read, for this database: kept until the next one
	bool m_liveBase = false;    // the next base is for a switch in the running game: off the render thread
	bool m_trigAhead = false;   // the units come with their fights: their data is read once the pre-check has passed
	bool m_trigReads = false;   // ServerCombat = 1 waits for m_dataJob
	bool m_opened = false;      // takeOpened()
	srvrender::LiveWorker& worker()
	{
		if(!m_worker)
			m_worker = std::make_shared<srvrender::LiveWorker>();
		return *m_worker;
	}
	void endReads()   // the reads end, and nothing of the worker points into this object or its files any more
	{
		if(m_worker)   // also for a job that was dropped and still runs (park)
			m_worker->finishAll(&m_wholeBase);
		endHostReads();
	}
	// Waits only for the jobs that point into the environment in force. A whole base has everything of its own, so a dropped
	// one is cancelled and ends on the worker: waiting for its step (the install's index) held the render thread at a switch
	// on, off and on again. Only m_base is ever taken (takeBase), so a dropped one never comes into force, however late it ends.
	void endHostReads()
	{
		if(m_worker)
		{
			m_worker->drop(&m_wholeBase);
			m_worker->finishAll(this);
		}
		m_base.reset();
		m_dataJob.reset();
		m_trigReads = false;
	}
	srveffects::TriggerStreamConfig triggerConfig() const;
	void readTriggers();   // m_dataJob, unless the data is there or on its way
	void liveReads();      // poll(): what the worker has read is taken
	void openTriggersLive();
	// ticket 5730: the cost while parked: turn = the last whole game turn (its batches' unit events and render-thread time);
	// table_mb = the unit records held (the seeds, the player rows and the extras' history are not in it)
	void parkedText(const char* head, char* out, size_t n) const
	{
		snprintf(out, n,
		         "%s table=%zu table_mb=%.3f batches=%llu events=%llu feed_ms=%.3f | turn=%d last_turn_events=%llu last_turn_ms=%.3f "
		         "max_turn_ms=%.3f",
		         head, m_core.tableSize(), m_core.table().capacity() * sizeof(SrvFeed::UnitRecord) / 1048576.0,
		         (unsigned long long)m_parkBatches, (unsigned long long)m_parkEvents, m_parkMs, m_parkTurn,
		         (unsigned long long)m_parkLastEvents, m_parkLastMs, m_parkMaxMs);
	}
	void openTriggers(bool live);                         // ticket 5731: openAnim's last part, and setTriggers
	void takeTriggers(std::vector<std::string>& lines);   // ticket 5731 (beginHead)
	bool m_trigWaits = false;                             // ticket 5731: m_trig's question is not decided, its tap not given
	// ticket 5730: the wait for the EXE's positions after a switch on. The bridge sends a frame mark only in a frame with a
	// position, and the EXE gives a position only while a unit moves: a mark ends the wait at once, and so does its absence
	// over kPosWaitMs and kPosWaitFrames of the game's frames (both: a standstill of the game is not a standstill of the
	// units). A unit that stands is where its record says, as after a load.
	static constexpr double kPosWaitMs = 2000.0;
	static constexpr int64_t kPosWaitFrames = 30;
	void positionWaitStep(int64_t frame);   // beginHead
	bool m_parked = false, m_waitMark = false;
	uint64_t m_marksAtUnpark = 0;
	int64_t m_waitFrames = 0, m_waitFrame = -1;
	double m_waitT0 = 0;
	c5r::unitanim::ClipGraphFactory::Durations m_clipDurations;   // the passed pre-check's, for openAnim at a switch on
	int32_t m_parkTurn = -1;
	uint64_t m_parkBatches = 0, m_parkEvents = 0, m_parkTurnEvents = 0, m_parkLastEvents = 0;
	double m_parkMs = 0, m_parkTurnMs = 0, m_parkLastMs = 0, m_parkMaxMs = 0;
	void evaluate();
	void writeTable();
	bool openDraw();
	void dump(int64_t frameId, const BuiltFrame& built);
	void dropPlans()   // the plans point into the drawing renderer's model cache
	{
		for(int c = 0; c < 3; ++c)
		{
			m_plans[c].clear();
			m_planOk[c] = false;
		}
		m_frameBegun = false;
	}
	void dropDraw()   // ticket 0704: the renderer, then the worker's environment it points into (null when opened here)
	{
		m_draw.reset();
		m_drawRun.reset();
	}
	bool startOpen();      // ticket 0704: the worker's open of the drawing renderer (openAsync)
	bool takeOpen();       // ticket 0704: its result into m_draw once done; false: not (yet) open
	bool drawPass(ID3D11DeviceContext* ctx, int c, cu::PassKind kind, ID3D11RenderTargetView* rtv, ID3D11DepthStencilView* dsv, uint32_t w,
	              uint32_t h, const float* viewProj);

	UnitsOptions m_opt;
	FeedPort& m_port;
	SwitchPort m_switch;
	EnvOpener m_open;
	LogFn m_log;
	ClockFn m_clock;
	UnitsCore m_core;
	ID3D11Device* m_dev = nullptr;
	// the database (render thread): its environment, lookups and the art resolver of the era-change test
	bool m_haveDb = false;
	uint32_t m_dbGen = 0;
	std::wstring m_dbPath;
	std::unique_ptr<Env> m_env;
	std::unique_ptr<cu::GameFilesProvider> m_provider;
	std::unique_ptr<cu::ArtResolver> m_resolver;
	// the pre-check
	std::unique_ptr<PrecheckRun> m_pre;
	bool m_passed = false, m_failed = false;
	std::string m_failWhy;
	size_t m_preEntries = 0;
	double m_preMs = 0;
	// drawing
	std::unique_ptr<cu::PlacementSource> m_extrasInnerPlace;   // issue 4983 (d): the module's own placement under the extras'
	                                                           // decorator when the controller gives none (before m_draw:
	                                                           // destroyed after the renderer that points at it)
	// ticket 0704: the worker's open (running or done, not yet taken), and the taken one's environment (before m_draw:
	// destroyed after the renderer that points into it; null when the renderer was opened on the render thread)
	std::unique_ptr<OpenRun> m_openRun, m_drawRun;
	std::unique_ptr<Env> m_preEnv;                // ticket 0704: the passed pre-check's environment, for the next OpenRun
	std::map<int32_t, std::string> m_unitTypes;   // ticket 0704: Lookups::units (index -> Units.Type) for the warm list
	int64_t m_openWaitFrames = 0;                 // ticket 0704: frames not drawn while the worker opened (this open)
	uint64_t m_openRuns = 0, m_openStale = 0;     // ticket 0704: worker opens started, dropped (another device or database)
	bool m_openAsyncFailed = false;               // ticket 0704: the worker thread could not start: opened here from then on
	// ticket 5105 (unit-combat-server.md 14.10): the drawing renderer frees its CPU copies after the upload
	// (ModelCache::setReleaseAfterUpload), and the worker's renderer reads the host's files (its environment freed at the
	// take); each has a TEST switch restoring the behaviour before 5105 (the before arm of one build, read at construction)
	bool m_releaseAfterUpload = true;
	bool m_drawOwnEnv = false;
	// ticket 5298: the worker warms the controller's pose module (OpenRun::warmPose); TEST ENV C5_RENDER_UNITS_POSE_WARM=0
	// is the before arm of one build (read at construction)
	bool m_poseWarm = true;
	// ticket 5347: with m_poseWarm, the worker also binds the start states' clips (OpenRun::warmStartClips); TEST ENV
	// C5_RENDER_UNITS_START_CLIPS=0 is the before arm of one build (read at construction)
	bool m_startClipsWarm = true;
	uint64_t m_secondLines = 0;                 // ticket 5105: the units mem line every 60th second line
	std::unique_ptr<cu::UnitRenderer> m_draw;
	BuiltFrame m_built;
	bool m_lastFrameOk = false;
	int64_t m_drawnFrames = 0, m_notReadyFrames = 0, m_noGridFrames = 0;
	uint64_t m_passDraws = 0, m_dumps = 0;
	std::string m_lastDumpText;
	bool m_dumpCapLogged = false;
	// issue 4455: the frame begun by beginFrame (its plans per wrap copy, used by the reflection and the scene pass)
	cu::FramePlan m_plans[3];
	bool m_planOk[3] = {false, false, false};
	bool m_frameBegun = false, m_frameOk = true;
	UnitsCamera m_cam;
	float m_waterZ = 0;
	uint64_t m_prepares = 0, m_reflectionDraws = 0;
	std::unique_ptr<srveffects::TriggerStream> m_trig;   // ticket 4722 (before m_anim: the runner holds its tap)
	// ticket 4791: the model effects' renderer (render_model_effects; made on the first instance), what it refused
	std::unique_ptr<c5r::effects::ModelEffectRenderer> m_fx;
	std::set<std::string> m_fxRefused;
	bool m_fxFailed = false;
	uint64_t m_fxDraws = 0;
	void drawModelEffects(ID3D11DeviceContext* ctx, const cu::PassDesc& pass);
	// ticket 4790 stage 2: the particles (render_particles): the fog handed to the trigger stream for FOWMask, the draw
	// after drawScene, the route off for the load after a failure (said once)
	void handParticleFog()
	{
		if(m_trig && m_opt.particles)
			m_trig->setParticleFog(m_havePlotStates ? m_plotStates.data() : nullptr, m_havePlotStates ? m_plotStates.size() : 0,
			                       m_plotStatesW, m_plotStatesH);
	}
	void drawParticles(ID3D11DeviceContext* ctx, ID3D11RenderTargetView* rtv, ID3D11DepthStencilView* dsv, uint32_t w,
	                   uint32_t h, const UnitsCamera& cam) override;
	bool extraParticles() const override { return m_extras && m_extras->wantsParticles(); }   // ticket 4989
	bool m_particlesOpened = false, m_particlesFailed = false;
	// 4790 stage 4 (W286, the first live look's draws 0): drawScene clears m_frameBegun (its plans are used once), so the
	// particles' gate is this flag instead: set by drawScene on a frame it began, taken (cleared) by drawParticles
	bool m_particleFrame = false;
	// 4790 stage 4 (W284): drawParticles calls that reached the scene's draw, and those that returned early with live
	// instances (no device or no units frame drawn since the last call); read by the counters line on the body's thread
	std::atomic<uint64_t> m_particleDrawCalls{0}, m_particleDrawSkipped{0};
	// ticket 4989 (AircraftDamageSmoke): the unit extras' particle instances in the trigger stream's extras scene: one per
	// smoking unit (BuiltFrame::smoke), started, moved to its drawn figure each built frame, stopped when the unit no longer
	// smokes or is not drawn (its particles die out); the scene's Fork programs opened at its first draw, a failure said
	// once (LOUD) and the extras' particles off for the load
	struct SmokeInstance
	{
		uint32_t handle = 0;
	};
	std::map<int64_t, SmokeInstance> m_smoke;
	uint32_t m_smokeNextHandle = 1;
	bool m_xParticlesOpened = false, m_xParticlesFailed = false;
	uint64_t m_smokeStarts = 0, m_smokeMoves = 0, m_smokeStops = 0, m_smokeRefused = 0, m_smokeNoFigure = 0;
	double m_smokeLineMs = -1;
	uint64_t m_smokeLineSum = 0;
	void openExtraParticles();       // ticket 5980: liveOptions, an extra that wants particles switched on
	void retryAtLoad();              // ticket 5986: feed, a load begins
	void sayExtraParticlesNoStream();
	void sayExtraParticles(const std::string& effect);
	void smokeFrame(double t);
	void drawExtraParticles(ID3D11DeviceContext* ctx, ID3D11RenderTargetView* rtv, ID3D11DepthStencilView* dsv, uint32_t w,
	                        uint32_t h, const UnitsCamera& cam, bool unitsFrame);

	uint64_t m_maskDraws = 0;   // ticket 4785: mask-pass draw() calls that returned Ok
	bool m_testOffsetSaid = false;   // ticket 4785: render_test_units_offset said once

	// issue 4456: the controller (unit-server-scene.md 6): its input from the feed, the runner, the TEST ONLY record
	AnimFeed m_animFeed;
	std::unique_ptr<AnimRunner> m_anim;
	AnimRecord m_animRecord;
	bool m_animFileFailLogged = false;
	int64_t m_animStartFrame = -1;
	void animFrame(double t, int64_t frameId);
	// issue 4468: the frame's drawn set given to the controller, its last counts and time, the slow frames' timings
	std::set<c5r::unitanim::Controller::UnitKey> m_drawnSet;
	size_t m_animDrawn = 0, m_animQuiet = 0;
	unsigned long long m_animUnread = 0, m_animRevived = 0;   // issue 0439: since the start (Controller::ApplyCounts)
	double m_animMs = 0, m_animMsMax = 0, m_frameMsMax = 0;
	uint64_t m_slowFrames = 0;
	double m_beginMs[4] = {0, 0, 0, 0};   // the last beginFrame: build + fog, the controller, prepare, total
	double m_beginSecSum[4] = {0, 0, 0, 0};   // ticket 0707: the sums of m_beginMs over the second's begun frames
	int64_t m_beginSecN = 0;
	// ticket 0711 (J1): beginHead's inputs for beginBody, by value (R1); the body's line sink while it runs (R6); the module's
	// owner flag (R2); the jobs of the second (beginJoined) and since the start
	UnitsCamera m_bodyCam;
	std::vector<uint32_t> m_bodyGivenUp;   // ticket 5794: the shell's let-go fights, read by the head, taken by the body
	const c5r::heightfield::HeightGrid* m_bodyGrid = nullptr;
	double m_bodyT = 0;
	bool m_bodyStand = false;   // ticket 5819: the fights stand in this frame
	UnitsStandClock m_stand;
	int64_t m_standFrames = 0, m_standFirst = 0;
	double m_standMs = 0;
	bool m_standOverSaid = false;
	void standLine(const UnitsCamera& cam);
	std::vector<std::string>* m_bodyLines = nullptr;
	DWORD m_bodyThread = 0;
	srvrender::FrameJobOwner m_owner{"units"};
	// MC #12834: route S's trigger section has one writer thread at a time; its writer paths in this host claim it
	srvrender::FrameJobsOneWriter m_trigWriter{"route S's trigger section"};
	int64_t m_jobSecN = 0, m_jobSecInline = 0, m_jobsTotal = 0, m_jobsInlineTotal = 0;
	double m_jobSecMs = 0, m_jobSecWait = 0, m_jobSecWaitMax = 0;
	// ticket 5250: the second's range numbers (beginJoined): items by claimer (job, join, worker), ranges, the joining
	// thread's time in items, the closes' waits for helpers (sum and longest)
	uint64_t m_jobSecRangeItems[3] = {0, 0, 0};
	uint64_t m_jobSecRanges = 0;
	double m_jobSecHelpMs = 0, m_jobSecCloseMs = 0, m_jobSecCloseMax = 0;
	// issue 4460: the table file's last written state
	uint64_t m_tableKey = ~0ull, m_tableWrites = 0;
	bool m_tableFailLogged = false;
	// ticket 5054: the TEST files' writer (kinds: 1 dump, 2 table, 3 anim), the files it skipped in the episode not yet said
	TestFiles m_testFiles;
	uint64_t m_testSkipped = 0, m_testSkippedTotal = 0;
	size_t m_animPostedFrames = 0;
	bool testPost(int kind, TestFiles::Job job);
	void testCollect();
	bool waitTestFiles() override
	{
		const bool ok = m_testFiles.wait(10000);
		testCollect();
		return ok;
	}
	// issue 4463: the active team's fog per plot (setPlotStates) and the drawn-list filter by it
	std::vector<uint8_t> m_plotStates;
	uint32_t m_plotStatesW = 0, m_plotStatesH = 0, m_plotStatesGen = 0;
	bool m_havePlotStates = false;
	// ticket 5052 (T): each plot's terrain and feature (setPlotTable, only with UnitsOptions::triggerTerrain)
	PlotTerrainCopy m_plotTable;
	size_t m_fogHidden = 0;               // units the last frame did not list for the fog (unique keys)
	uint64_t m_fogHiddenTotal = 0;        // unit-frames
	int64_t m_fogUnfilteredFrames = 0;    // frames without a filter (no states, no active team, another grid)
	const char* m_fogState = "none";      // the last frame's: "on", "none" (no states), "no-team", "grid"
	std::set<std::string> m_fogSaid;
	std::set<int64_t> m_fogKeep;          // ticket 5138: the frame's FightKeysOf (fightKeepsFogged)
	std::set<int64_t> m_fogWalking;       // ticket 5138: the units walking at the last FightKeysOf
	uint64_t m_fogKeptTotal = 0;          // ticket 5138: unit-frames kept for a fight on an unseen plot
	void filterByFog();
};

}  // namespace (issue 4470: the fog filter's two functions are srvunits', declared in srv_units_scene.h)

// Issue 4470: 4463's filter as one function (srv_units_scene.h), moved here unchanged from UnitsHost::filterByFog.
// Ticket 5138: keep (null: as before) lists units that stay whatever their plot's state.
FogFilterResult FilterByFog(BuiltFrame& built, const std::vector<SrvFeed::PlayerRecord>& players, uint32_t feedWidth,
                            const uint8_t* states, size_t n, uint32_t width, uint32_t height, const std::set<int64_t>* keep)
{
	static_assert((int)c5r::fow::PlotState::Visible == 0, "setPlotStates documents 0 = visible");
	FogFilterResult r;
	int activeTeam = -1;
	for(const SrvFeed::PlayerRecord& p : players)
		if(p.player >= 0)
		{
			activeTeam = p.activeTeam;
			break;
		}
	if(!states || !n)
	{
		r.state = "none";
		r.why = "units: no plot states from the fog scene: other players' units are listed on every plot";   // unit-server-scene.md 12.1
	}
	else if(activeTeam < 0)
	{
		r.state = "no-team";
		r.why = "units: the player rows name no active team: other players' units are listed on every plot";
	}
	else if(width != feedWidth || (size_t)width * height != n)
	{
		r.state = "grid";
		r.why = "units: the fog's plot states are not of the feed's grid: other players' units are listed on every plot";
	}
	if(r.why)
		return r;
	r.state = "on";
	std::set<int64_t> hidden, kept;
	for(cu::UnitScene& sc : built.copies)
	{
		std::vector<cu::UnitInput>& v = sc.units;
		v.erase(std::remove_if(v.begin(), v.end(),
		                       [&](const cu::UnitInput& u) {
			                       const bool row = u.player >= 0 && u.player < (int32_t)players.size() &&
			                                        players[(size_t)u.player].player == u.player;
			                       if(row && players[(size_t)u.player].team == activeTeam)
				                       return false;
			                       const size_t i = (size_t)u.plot_y * width + (size_t)u.plot_x;
			                       const bool seen = u.plot_x >= 0 && u.plot_y >= 0 && (uint32_t)u.plot_x < width && i < n && states[i] == 0;
			                       if(!seen && keep && keep->count(UnitKeyOf(u.player, u.id)))
			                       {
				                       kept.insert(UnitKeyOf(u.player, u.id));   // ticket 5138: FightKeysOf names it
				                       return false;
			                       }
			                       if(!seen)
				                       hidden.insert(UnitKeyOf(u.player, u.id));
			                       return !seen;
		                       }),
		        v.end());
		std::vector<cu::PlayerInput>& ps = sc.players;
		ps.erase(std::remove_if(ps.begin(), ps.end(),
		                        [&](const cu::PlayerInput& p) {
			                        for(const cu::UnitInput& u : v)
				                        if(u.player == p.player)
					                        return false;
			                        return true;
		                        }),
		         ps.end());
	}
	r.hidden = hidden.size();
	r.kept = kept.size();
	built.listed -= (std::min)(built.listed, hidden.size());
	return r;
}

// Ticket 5138: srv_units_scene.h FightKeysOf (a fight names it, or its walk was open at the last call and is now)
void FightKeysOf(const UnitsCore& core, const BuiltFrame& built, std::set<int64_t>& out, std::set<int64_t>& walking)
{
	out.clear();
	std::set<int64_t> now;
	for(const cu::UnitScene& sc : built.copies)
		for(const cu::UnitInput& u : sc.units)
		{
			const int64_t k = UnitKeyOf(u.player, u.id);
			const bool walks = core.walking(u.player, u.id);
			if(walks)
				now.insert(k);
			if(core.heldInFight(u.player, u.id) || (walks && walking.count(k)))
				out.insert(k);
		}
	walking.swap(now);
}

bool FogStatesOfTable(const std::vector<SrvFeed::PlotRecord>& table, uint32_t width, uint32_t height, std::vector<uint8_t>& states)
{
	if(table.empty() || (uint64_t)width * height != table.size())
		return false;
	states.resize(table.size());
	for(size_t i = 0; i < table.size(); ++i)
		states[i] = (uint8_t)c5r::fow::stateFromFowBits(table[i].fow);
	return true;
}

// ticket 5052 (T): srv_units_scene.h PlotTerrainCopy
bool PlotTerrainCopy::set(const SrvFeed::PlotRecord* plots, size_t n, uint32_t width, uint32_t height, uint32_t key)
{
	if(!plots || !n || (uint64_t)width * height != n)
	{
		m_have = false;
		return false;
	}
	if(m_have && key == m_key && width == m_w && n == m_tf.size() / 2)
		return false;
	m_tf.resize(n * 2);
	for(size_t i = 0; i < n; ++i)
	{
		m_tf[2 * i] = plots[i].terrain;
		m_tf[2 * i + 1] = plots[i].feature;
	}
	m_w = width;
	m_key = key;
	m_have = true;
	m_copies++;
	return true;
}

bool PlotTerrainCopy::unitPlot(const UnitsCore& core, int32_t player, int32_t unit, int32_t& terrain, int32_t& feature) const
{
	if(!m_have)
		return false;
	SrvFeed::UnitRecord r;
	if(!core.record(player, unit, r) || r.plot < 0 || (size_t)r.plot >= m_tf.size() / 2 || (core.width() != 0 && core.width() != m_w))
		return false;
	terrain = m_tf[2 * (size_t)r.plot];
	feature = m_tf[2 * (size_t)r.plot + 1];
	return true;
}

namespace {

// Issue 4463 (unit-server-scene.md 12.1 [L]): the EXE does not draw another team's unit on a plot the active team does
// not see (after a load the DLL sends such units no Visibility call, note 2.5 (a)). After build, before the module sees
// the frame. Issue 4470: the rule is FilterByFog (srv_units_scene.h), which unitfeed calls too; this keeps the counters
// and says each reason for an unfiltered frame once.
// Ticket 5138: with UnitsOptions::fightKeepsFogged (on) a unit a queued or playing fight names, or whose walk is open,
// stays listed (FightKeysOf).
void UnitsHost::filterByFog()
{
	if(m_opt.fightKeepsFogged)
		FightKeysOf(m_core, m_built, m_fogKeep, m_fogWalking);
	const FogFilterResult r = FilterByFog(m_built, m_core.players(), m_core.width(), m_havePlotStates ? m_plotStates.data() : nullptr,
	                                      m_havePlotStates ? m_plotStates.size() : 0, m_plotStatesW, m_plotStatesH,
	                                      m_opt.fightKeepsFogged ? &m_fogKeep : nullptr);
	m_fogState = r.state;
	m_fogHidden = r.hidden;
	if(r.why)
	{
		m_fogUnfilteredFrames++;
		if(m_fogSaid.insert(r.why).second)
			say(r.why);
		return;
	}
	m_fogHiddenTotal += r.hidden;
	if(r.kept && m_fogKeptTotal == 0)   // ticket 5138: once (off, or no such unit: the log as before)
		say("units: fog: a unit a running fight names or whose walk is open is listed on a plot the active team does not "
		    "see (ticket 5138; counted fog_fight_kept in the totals)");
	m_fogKeptTotal += r.kept;
}

// Issue 4460 (TEST ONLY, render_test_units_table=FILE): the unit table as the scene holds it (after the last batch), each
// unit's seed, the player rows and the feed's events per kind 11-33, written when the scene's last seq, table generation
// or the batch count with player rows changed (checked once a second); FILE.tmp then a replacing rename, so a reader
// never sees half a file. Lines: "# c5-units-table 1", "state gen G last_seq S units N batches B time_ms T",
// "kinds k:n ..." (SrvFeed::GetCounters2 perKind 11..33), "P player team alive flags colour civilization era artStyle state",
// "U owner id unitType plot facing flags damage maxHP domain era artStyle seq seed" (seed -1: none held).
void UnitsHost::writeTable()
{
	// the seeds held count too: a drain's creations get their seeds at the next drawn frame (the allocator's Advance), so
	// a file written before the first frame would otherwise keep seed -1 until the next batch (live run 2026-11-16)
	uint64_t seeded = 0;
	for(const SrvFeed::UnitRecord& u : m_core.table())
	{
		uint32_t s = 0;
		seeded += m_core.seedOf(u.owner, u.id, s) ? 1 : 0;
	}
	const uint64_t key = ((uint64_t)m_core.lastSeq() << 32) ^ ((uint64_t)m_core.tableGen() << 20) ^ m_core.counters().tableCopies ^
	                     ((uint64_t)m_core.counters().batches << 40) ^ (seeded << 52);
	if(key == m_tableKey)
		return;
	// ticket 5054: the text here, the file by the TEST files' worker
	std::string text;
	char b[256];
	const SrvFeed::Counters2 c2 = SrvFeed::GetCounters2();
	text += "# c5-units-table 1\n";
	snprintf(b, sizeof(b), "state gen %u last_seq %u units %zu batches %llu time_ms %.0f\n", m_core.tableGen(), m_core.lastSeq(),
	         m_core.tableSize(), (unsigned long long)m_core.counters().batches, now());
	text += b;
	text += "kinds";
	for(int k = 11; k <= 33; ++k)
	{
		snprintf(b, sizeof(b), " %d:%llu", k, (unsigned long long)c2.perKind[k]);
		text += b;
	}
	text += "\n";
	for(const SrvFeed::PlayerRecord& p : m_core.players())
		if(p.player >= 0)
		{
			snprintf(b, sizeof(b), "P %d %d %u %u %d %d %d %d %u\n", p.player, p.team, p.alive, p.flags, p.colour, p.civilization, p.era,
			         p.artStyle, p.state);
			text += b;
		}
	for(const SrvFeed::UnitRecord& u : m_core.table())
	{
		uint32_t seed = 0;
		const bool hs = m_core.seedOf(u.owner, u.id, seed);
		snprintf(b, sizeof(b), "U %d %d %d %d %d %u %d %d %d %d %d %u %lld\n", u.owner, u.id, u.unitType, u.plot, u.facing, u.flags, u.damage,
		         u.maxHP, u.domain, u.era, u.artStyle, u.seq, hs ? (long long)seed : -1ll);
		text += b;
	}
	const std::wstring path = m_opt.tableFile;
	const bool posted = testPost(2, [path, text](std::string& why) {
		const std::wstring tmp = path + L".tmp";
		FILE* f = _wfopen(tmp.c_str(), L"wb");
		if(!f)
		{
			why = "cannot write " + Utf8(tmp);
			return false;
		}
		const bool wrote = fwrite(text.data(), 1, text.size(), f) == text.size();
		const bool ok = fclose(f) == 0 && wrote;
		if(!ok || !MoveFileExW(tmp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING))
		{
			why = "cannot replace " + Utf8(path);
			return false;
		}
		return true;
	});
	if(!posted)
		return;   // skipped (counted): the next second tries again
	m_tableKey = key;
	m_tableWrites++;
}

void UnitsHost::startDatabase(const std::wstring& db, uint32_t gen)
{
	const bool live = m_liveBase;
	m_liveBase = false;
	if(live)
		endHostReads();   // ticket 5801: their files and their database go
	else
		endReads();
	m_trigData.reset();
	if(m_pre && m_pre->th.joinable())
		m_pre->th.join();   // a newer database while one is checked: the old check ends first (rare: a mod change)
	m_pre.reset();
	m_haveDb = true;
	m_dbGen = gen;
	m_dbPath = db;
	m_passed = false;
	dropPlans();
	dropDraw();
	if(m_openRun)   // ticket 0704: a worker's open of the old database: its rows not yet loaded skipped, joined, dropped
	{
		m_openRun->cancel = true;
		m_openRun.reset();
		m_openStale++;
	}
	m_preEnv.reset();
	m_unitTypes.clear();
	m_liveBase = live;
	if(!live)
		m_trigAhead = false;   // ticket 5801: a load while a switch on was under way: its stream opens with the load's base
	if(!live)
		say("units: database " + Utf8(db) + " (generation " + std::to_string(gen) + "): pre-check started on a worker thread");
	else
		say("units: live: database " + Utf8(db) + " (generation " + std::to_string(gen) + "): opened on the live worker, then checked "
		    "(ticket 5801)");
	startBase(db, gen, false);
	m_liveBase = false;
}

// Ticket 5801: the base (BaseJob) of a database, or with controllerOnly the controller alone on the database of before. Off the
// render thread for a switch in the running game (m_liveBase); else here, and taken at once.
bool UnitsHost::startBase(const std::wstring& db, uint32_t gen, bool controllerOnly)
{
	m_base = std::make_shared<BaseJob>();
	m_base->db = db;
	m_base->gen = gen;
	m_base->opener = m_open;
	m_base->live = m_liveBase;
	m_base->anim = m_opt.anim;
	if(controllerOnly)
	{
		m_base->hostGf = &m_env->gf;
		m_base->hostResolver = m_resolver.get();
		m_base->dbAgain = m_env->dbAgain;
	}
	if(m_base->live)
	{
		worker().post(controllerOnly ? static_cast<const void*>(this) : &m_wholeBase, m_base);
		return true;
	}
	m_base->runHere();
	return takeBase();
}

// The result comes into force here, on the render thread, in one step: until then the scene is the one of before the switch.
bool UnitsHost::takeBase()
{
	const std::shared_ptr<BaseJob> b = std::move(m_base);
	m_base.reset();
	if(!b->threw().empty())
	{
		fail("the unit scene's base: " + b->threw());
		return false;
	}
	if(b->env)   // a new database (else the controller alone). Kept also where a later step failed, as before 5801
	{
		m_env = std::move(b->env);
		if(b->resolver)
		{
			m_provider = std::move(b->provider);
			m_resolver = std::move(b->resolver);
		}
	}
	if(!b->why.empty())
	{
		if(!b->hostGf)
			m_core.setDatabase(Lookups(), nullptr);   // not the resolver of before, which may be gone with its environment
		fail(b->why, b->st);
		return false;
	}
	if(!b->hostGf)
	{
		m_core.setDatabase(b->look, m_resolver.get());
		m_unitTypes = b->look.units;   // ticket 0704
		m_clipDurations.clear();   // ticket 5730: the old database's
	}
	const double t0 = srvrender::QpcToMs(srvrender::Qpc());
	adoptAnim(std::move(b->runner), b->live);
	if(b->hostGf && m_anim && !m_clipDurations.empty())
		m_anim->seedClipDurations(m_clipDurations);   // issue 4468: no clip file is read on the render thread
	if(b->live)
	{
		m_opened = true;
		char line[256];
		snprintf(line, sizeof(line), "units: live: %s read on the live worker in %.1f ms, taken in %.1f ms (ticket 5801)",
		         b->hostGf ? "the controller's tables" : "the database, the art tables and the controller's tables", b->ms,
		         srvrender::QpcToMs(srvrender::Qpc()) - t0);
		say(line);
	}
	if(b->hostGf)
		return true;
	if(b->live)
		say("units: database " + Utf8(b->db) + " (generation " + std::to_string(b->gen) + "): pre-check started on a worker thread");
	m_pre.reset(new PrecheckRun());
	m_pre->gen = b->gen;
	m_pre->db = b->db;
	m_pre->anim = m_anim != nullptr;   // issue 4468: the clip durations read ahead for the controller
	PrecheckRun* p = m_pre.get();
	EnvOpener op = m_open;
	p->th = std::thread([p, op]() { p->run(op); });
	return true;
}

// The controller (open on the environment in force; null: render_units_anim 0) and the trigger stream: at a database and,
// ticket 5730, at a switch on that finds the database of before.
void UnitsHost::adoptAnim(std::unique_ptr<AnimRunner> r, bool live)
{
	// issue 4456: the controller on this database (a new generation, a load: it starts again at the next drawn frame)
	m_anim.reset();
	{
		// ticket 5461 (civilian-work-pose.md 5): the load's setup (its kept work) was taken before this database was seen
		// (live: setup drained at 44.94 s, this call at 45.04 s); the new feed keeps it. kLoadBegin still clears it.
		std::map<int64_t, int32_t> kept = m_animFeed.takeWorkKept();
		m_animFeed = AnimFeed();
		m_animFeed.keepWorkFrom(std::move(kept));
	}
	m_animFeed.setPositionsExe(m_opt.positionsExe);   // issue 4755: the new feed takes the position source again
	m_animFeed.setOrdersAfterWalk(m_opt.ordersAfterWalk);   // ticket 5065 (rule A)
	m_animFeed.setFightAfterWalk(m_opt.fightAfterWalk);     // ticket 5066 (rule A; (a) holds combats only with a fight player)
	m_animStartFrame = -1;
	if(r)
	{
		m_animFeed.setBuilds(r->builds());
		m_animFeed.setRunner(r.get());   // issue 4774: the fights run on this controller
		r->setChargeAny(m_opt.chargeAny);   // ticket 4737 (rule A)
		r->setTurnFirst(m_opt.turnFirst);   // ticket 4735 (rule A)
		r->setFightDrawnFigures(m_opt.fightDrawnFigures);   // ticket 4744 (rule A)
		r->setReformFirst(m_opt.reformFirst);               // tickets 4745 + 4747 (rule A)
		r->setWalkHome(m_opt.walkHome);                     // ticket 4742 (rule A)
		r->setCityInPlace(m_opt.cityInPlace);               // ticket 4748 (rule A)
		r->setReadyAfterMove(m_opt.readyAfterMove);         // ticket 4746 (rule A)
		r->setDefendFromStance(m_opt.defendFromStance);     // ticket 4750 (rule A)
		r->setReformEndsAtArrival(m_opt.reformEndsAtArrival);   // ticket 5050 (rule A)
		r->setAttackFromStance(m_opt.attackFromStance);     // ticket 5050 (rule A)
		r->setRushRideThrough(m_opt.rushRideThrough);       // ticket 5057 (rule A)
		r->setDefenderWaitsFirstLanding(m_opt.defenderWaitsFirstLanding);   // ticket 5057 (rule A)
		r->setDeathByVariant(m_opt.deathByVariant);         // ticket 5053 (rule A)
		r->setEndAfterDying(m_opt.endAfterDying);           // ticket 5053 (rule A)
		r->setMeleeReach(m_opt.meleeReach);                 // ticket 0743 (rule A)
		r->setDefenderStep(m_opt.defenderStep);             // ticket 5061 (rule A)
		r->setVictoryNeedsWord(m_opt.victoryNeedsWord);     // ticket 5059 (rule A)
		r->setType2Phase2(m_opt.type2Phase2);               // ticket 5067 S1 (rule A)
		r->setCityShot(m_opt.triggerCityShot);              // ticket 5062 (rule A)
		r->setWalkHomeNearest(m_opt.walkHomeNearest);       // ticket 5069 (rule A)
		r->setType2FootEndAfterDying(m_opt.type2FootEndAfterDying);   // ticket 0849 (rule A)
		r->setRushDefenderMakesWay(m_opt.rushDefenderMakesWay);       // ticket 5073 (rule A)
		r->setRiderStandByShuffle(m_opt.riderStandByShuffle);         // ticket 5077 (rule A)
		r->setHitlessCityStrike(m_opt.hitlessCityStrike);             // ticket 5159 (rule A)
		r->useCore(&m_core);                                // ticket 5062: the city owner's era
		r->setAttackerStep(m_opt.attackerStep);             // ticket 5068 (rule A)
		r->setAttackerStepHold(m_opt.attackerStepHold);     // ticket 0883 (rule A)
		r->setFightAcrossSeam(m_opt.fightAcrossSeam);       // ticket 5978
		r->setAnswererHolds(m_opt.answererHolds);           // ticket 0886 (rule A)
		r->setStrikerOwnTarget(m_opt.strikerOwnTarget);     // ticket 5596 (wired by 5655; no host key)
		r->setUnplacedFromTable(m_opt.unplacedFromTable);   // ticket 5079 (rule A)
		r->setCityAnswer(m_opt.triggerCityAnswer);          // ticket 5063 (rule A)
		if(m_opt.triggerCityShot)   // ticket 5062: once per load, not LOUD (absent off: the log as before)
			say("units: city shot (5062): " + std::to_string(r->cityBombardTags()) + " era tags");
		if(m_opt.triggerCityAnswer)   // ticket 5063: once per load, not LOUD (off: the log as before)
			say("units: city answer (5063): on, " + std::to_string(r->cityBombardTags()) + " era tags");
		if(!r->combatStrikeRule().empty())   // 4783 (W33, C1; MC #8906): which strike rule this load uses, once, not LOUD
			say("units: combat tables: " + r->combatStrikeRule());
		if(m_opt.quickCombat == 1)   // ticket 0796: V2 (off: the runner's default, every fight at real time)
		{
			r->setQuickCombat(c5r::unitanim::QuickCombatV2());
			say("units: quick combat (0796): V2");
		}
		// ticket 4988: the air fights' cap (0: none, the clock as before; a value outside 0..20: none)
		const int airCap = m_opt.airAnimMax >= 1 && m_opt.airAnimMax <= 20 ? m_opt.airAnimMax : 0;
		m_animFeed.setAirCap((double)airCap);
		if(airCap)
			say("units: air fight cap (4988): " + std::to_string(airCap) + " s");
		m_anim = std::move(r);
		if(live && !m_opt.triggerSection.empty())   // ticket 5801: asked for before the controller was there (no compositor)
			openTriggersLive();
		else
			openTriggers(false);
	}
}

// The trigger stream on the controller in force and this database: at a load, whose fights all come after it (live false),
// and, ticket 5731, at a switch of ServerCombat in the running game (setTriggers). No stream where none is asked for.
void UnitsHost::openTriggers(bool live)
{
	AnimRunner* const r = m_anim.get();
	std::string why;
	m_trigWaits = false;
	if(r)
	{
		r->setTriggerTap(nullptr);   // ticket 5731: before its stream goes
		m_trig.reset();   // ticket 4722: the trigger stream on this database (a new generation: the shell ends the old owners)
		m_smoke.clear();   // ticket 4989: the extras' particle instances went with the old stream
		m_xParticlesOpened = m_xParticlesFailed = false;
		if(m_extras && m_extras->wantsParticles() && m_opt.triggerSection.empty() && m_opt.triggerLog.empty())
			sayExtraParticlesNoStream();
		if(!m_opt.triggerSection.empty() || !m_opt.triggerLog.empty())
		{
			srveffects::TriggerStreamConfig tc = triggerConfig();
			tc.provider = m_provider.get();
			tc.strings = r->strings();
			tc.strikerWeapon = m_opt.triggerStrikerWeapon;   // ticket 5052 (rule A, W)
			tc.strikerMelee = m_opt.triggerStrikerMelee;     // ticket 5055 (rule A): in effect only with strikerWeapon
			tc.cityEra = m_opt.triggerCityEra;               // ticket 5058 (rule A)
			tc.routes.projectilePose = m_opt.triggerProjectilePose;   // ticket 5064 (rule A)
			tc.routes.projectileChildScale = m_opt.triggerProjectileChildScale;   // ticket 5095 (rule A)
			tc.routes.projectileEndOne = m_opt.triggerProjectileEndOne;   // ticket 5106 (rule A)
			tc.routes.cityVolley = m_opt.triggerCityVolley;           // ticket 0742 (rule A)
			tc.props = m_opt.props;                                   // ticket 0795 (fallback B)
			tc.modelEffects = m_opt.modelEffects;                     // ticket 4791 (render_model_effects, default 0)
			tc.particles = m_opt.particles;                           // ticket 4790 (render_particles, default 0)
			if(m_extras && m_extras->wantsParticles() && m_extras->particleEffect())   // ticket 4989: an extra's own particles
				tc.extraParticleEffect = m_extras->particleEffect();
			m_trig.reset(new srveffects::TriggerStream());
			if(m_trig->open(tc, *m_env->db, why, live ? m_trigData.get() : nullptr))   // ticket 5801: live: nothing is read here
			{
				m_trig->useCore(&m_core);
				if(m_trig->geometry())
					m_trig->geometry()->setFightAcrossSeam(m_opt.fightAcrossSeam);   // ticket 5978
				if(m_opt.triggerTerrain)   // ticket 5052 (T): $(TERRAIN) from the unit's plot in setPlotTable's copy
				{
					m_trig->setUnitTerrain([this](int32_t player, int32_t unit, std::string& tag) { return unitPlotTag(player, unit, tag); });
					if(!m_trig->plotTagsWhy().empty())
						// 5052 part D (W89): no longer "TEST KEY": the key is on by default (MC #11356), so this LOUD line
						// reports a fault of the product's default (the database's Terrains / Features rows), not a test.
						say("LOUD: units: the plots' tags not read (render_test_units_trigger_terrain, every plot DIRT): " +
						    m_trig->plotTagsWhy());
				}
				if(m_opt.triggerStrikerWeapon || m_opt.triggerTerrain)   // ticket 5052: once per load, not LOUD
					say(std::string("units: trigger names (5052): striker_weapon ") + (m_opt.triggerStrikerWeapon ? "1" : "0") +
					    ", terrain " + (m_opt.triggerTerrain ? "1" : "0") +
					    (m_trig->strikerMelee() ? ", striker_melee 1 (5055)" : "") +   // 5055: only when in effect (the line as before off)
					    (m_trig->cityEra() ? ", city_era 1 (5058)" : ""));          // 5058: only when in effect (the line as before off)
				m_trigWaits = live && m_trig->section();   // ticket 5731: the tap later, in takeTriggers
				if(!m_trigWaits)
					r->setTriggerTap(m_trig->tap());
				if(!m_trig->routes())   // ticket 4728
					say("LOUD: units: the effect routes did not open (sounds only, no combat effect is sent): " + m_trig->effectsWhy());
				if(tc.modelEffects)   // ticket 4791: once per load
					say(m_trig->modelEffects() ? std::string("units: model effects (4791): on, the server draws the model-only VisEffects")
					                           : "LOUD: units: render_model_effects=1 but no model effect is drawn: " + m_trig->modelEffectsWhy());
				if(tc.particles)   // ticket 4790: once per load
				{
					say(m_trig->particles() ? std::string("units: particles (4790): on, the server draws the particle-only VisEffects")
					                        : "LOUD: units: render_particles=1 but no particle is drawn: " + m_trig->particlesWhy());
					handParticleFog();
				}
				if(!tc.extraParticleEffect.empty())   // ticket 4989: once per load
					sayExtraParticles(tc.extraParticleEffect);
			}
			else
			{
				say("LOUD: units: the trigger stream cannot open (no combat sound or effect is sent): " + why);
				m_trig.reset();
			}
		}
	}
}

void UnitsHost::sayExtraParticlesNoStream()
{
	say("LOUD: units: extras particles (4989): no trigger stream (ServerCombat = 0): " +
	    std::string(m_extras->particleEffect() ? m_extras->particleEffect() : "the effect") + " is not drawn: it needs ServerCombat = 1");
}

void UnitsHost::sayExtraParticles(const std::string& effect)
{
	say(m_trig->extraParticles() ? "units: extras particles (4989): on, " + effect + " drawn by the server"
	                             : "LOUD: units: extras particles (4989): " + effect + " is not drawn: " + m_trig->extraParticlesWhy());
}

// Ticket 5980: an extra that wants particles came into effect in the running game. The stream opens once per database, and a
// load inside the game with an unchanged database opens nothing again (UnitDatabaseAtLoad keeps the generation), so waiting for
// a load meant waiting for the next start of the game. Only the extras' scene is made: the stream, its tap, route S and the
// fights that run stay as they are.
void UnitsHost::openExtraParticles()
{
	if(!m_anim)
		return;   // no controller yet: its opening opens the stream with the extras' scene
	if(!m_trig)
	{
		// with a section the stream is on its way (openTriggersLive) or could not open, which openTriggers has said
		if(m_opt.triggerSection.empty() && m_opt.triggerLog.empty())
			sayExtraParticlesNoStream();
		return;
	}
	if(m_trig->extraParticles())
		return;   // on before with this stream: the scene was kept
	srvrender::FrameJobsOneWriter::Scope trigWrite(m_trigWriter, "UnitsHost::openExtraParticles");
	const std::string effect = m_extras->particleEffect();
	m_smoke.clear();
	m_xParticlesOpened = m_xParticlesFailed = false;
	m_trig->openExtraParticles(effect);
	sayExtraParticles(effect);
}

// Ticket 5986: what failed is off "for this load", and a load inside the game with an unchanged database opens no stream again,
// so its beginning takes the marks back. The render thread's, before the frame's job is forked (feed asks the owner). A cause
// that lasts costs one more try and one more LOUD line per load. The particles' GPU objects are made anew: a creation that
// failed half way is not gone on with. An effect refused by name (m_fxRefused) stays out: its art is the same after a load.
void UnitsHost::retryAtLoad()
{
	std::string what;
	auto take = [&what](bool& mark, const char* name) {
		if(!mark)
			return false;
		mark = false;
		what += (what.empty() ? "" : ", ") + std::string(name);
		return true;
	};
	take(m_fxFailed, "model effects (4791)");   // its renderer went with the failure
	if(take(m_particlesFailed, "particles (4790)") && m_trig && m_trig->particles())
		m_trig->particles()->setDevice(nullptr);   // the next draw gives it the device
	if(take(m_xParticlesFailed, "extras particles (4989)") && m_trig && m_trig->extraParticles())
		m_trig->extraParticles()->setDevice(nullptr);
	if(!what.empty())
		say("units: a load begins: tried again after a failure in the load before: " + what);
}

// ---- ticket 5731 (srv_units_scene.h SceneUnits::setTriggers): ServerCombat switched in the running game ----
void UnitsHost::setTriggers(const std::wstring& section)
{
	m_owner.mayCall("UnitsHost::setTriggers");
	if(m_parked || section == m_opt.triggerSection)
		return;
	m_opt.triggerSection = section;
	if(!m_anim)
	{
		m_trigReads = m_base && !section.empty();   // ticket 5801
		return;   // no controller yet: its opening opens the stream, as at a load
	}
	srvrender::FrameJobsOneWriter::Scope trigWrite(m_trigWriter, "UnitsHost::setTriggers");
	// what draws from the old stream: made again at the first draw with the new one, as after a load
	m_fx.reset();
	m_fxRefused.clear();
	m_fxFailed = m_particlesOpened = m_particlesFailed = m_particleFrame = false;
	m_trigReads = false;
	if(!section.empty())
	{
		openTriggersLive();
		return;
	}
	const double t0 = srvrender::QpcToMs(srvrender::Qpc());
	openTriggers(true);
	if(section.empty())
		m_anim->restoreCombatTables();   // the effects' projectile speeds go with the stream
	char ms[32];
	snprintf(ms, sizeof(ms), "%.1f ms", srvrender::QpcToMs(srvrender::Qpc()) - t0);
	say("units: live: the trigger stream is closed (ServerCombat = 0): the game plays its fights' sounds and effects from the next "
		    "fight (" + std::string(ms) + "; ticket 5731)");
}

// ---- ticket 5801: the trigger stream's data read on the live worker ----
// The parts of the configuration that the read and the open must agree on
srveffects::TriggerStreamConfig UnitsHost::triggerConfig() const
{
	srveffects::TriggerStreamConfig tc;
	tc.section = m_opt.triggerSection;
	tc.logPath = m_opt.triggerLog;
	tc.install = m_opt.install;
	tc.params.tierGate = m_opt.triggerTierGate;   // ticket 4737
	tc.files = &m_env->gf;   // ticket 4728: the effect routes (the install's effects, the bones' .gr2)
	tc.plotTerrain = m_opt.triggerTerrain;   // ticket 5052 (rule A, T)
	return tc;
}

void UnitsHost::readTriggers()
{
	if(m_trigData || m_dataJob || !m_env)
		return;
	m_dataJob = std::make_shared<TriggerDataJob>();
	m_dataJob->db = m_dbPath;
	m_dataJob->opener = m_open;
	m_dataJob->dbAgain = m_env->dbAgain;
	m_dataJob->cfg = triggerConfig();
	worker().post(this, m_dataJob);
}

// The switch on: at once with the data that was read before, else when the worker has read it. Until then no stream is open and
// no question is asked of the shell, so the game plays every fight, and one that began then is the game's to its end.
void UnitsHost::openTriggersLive()
{
	if(m_passed)
		readTriggers();
	else
		m_trigAhead = true;   // after the pre-check (liveReads)
	if(!m_trigData)
	{
		m_trigReads = true;
		say("units: live: ServerCombat = 1: the trigger stream's data is read on the live worker; until it is there the game plays its "
		    "fights (ticket 5801)");
		return;
	}
	m_trigReads = false;
	const double t0 = srvrender::QpcToMs(srvrender::Qpc());
	openTriggers(true);
	m_opened = true;
	if(m_trigWaits)
	{
		char ms[32];
		snprintf(ms, sizeof(ms), "%.1f ms", srvrender::QpcToMs(srvrender::Qpc()) - t0);
		say("units: live: the trigger stream is open (ServerCombat = 1): route S is asked for and taken at a moment without a fight; "
		    "until then the game plays its fights (" + std::string(ms) + "; ticket 5731)");
	}
	if(!m_trig)   // it could not open (openTriggers said why): the next switch reads anew
		m_trigData.reset();
	else if(m_trigData->rows.missed())
		say("LOUD: units: live: " + std::to_string(m_trigData->rows.missed()) + " queries of the trigger stream went to the database on the "
		    "render thread: they are missing in readTriggerStreamData (ticket 5801)");
}

// Once per poll, on the render thread (poll() holds m_trigWriter): what the live worker has read comes into force. A read that
// failed leaves nothing on its way: one LOUD line, no data is kept, the fights stay the game's, and the next switch on reads again.
void UnitsHost::liveReads()
{
	if(m_base && m_base->done())
		takeBase();
	if(m_dataJob && m_dataJob->done())
	{
		const std::shared_ptr<TriggerDataJob> j = std::move(m_dataJob);
		m_dataJob.reset();
		const double waited = srvrender::QpcToMs(srvrender::Qpc() - j->postedQpc);
		if(j->data)
		{
			m_trigData = std::move(j->data);
			char line[320];
			snprintf(line, sizeof(line),
			         "units: live: the trigger stream's data was read on the live worker in %.1f ms (tables %.1f, sound scripts %.1f, effects "
			         "%.1f; %zu scripts), %.0f ms after it was asked for; it is kept for the next switch (ticket 5801)",
			         j->ms, m_trigData->rowsMs, m_trigData->scriptsMs, m_trigData->effectsMs, m_trigData->scripts->size(), waited);
			say(line);
			if(m_trigReads)
				openTriggersLive();
		}
		else
		{
			m_trigReads = false;
			say("LOUD: units: live: the trigger stream's data could not be read (" + (j->threw().empty() ? j->why : j->threw()) +
			    "): ServerCombat = 1 is not in effect, the game goes on playing its fights; the next switch tries again (ticket 5801)");
		}
	}
	if(m_trigAhead && m_passed && !m_base)   // beside no other read of ours: the pre-check is over
	{
		m_trigAhead = false;
		readTriggers();
	}
}

// Ticket 5731: the shell's answer for a stream opened in the running game. Read only while no fight is held, and the tap
// given in the same step: the shell holds the game's fights from the moment it sees TAKEN, so every fight it can hold is one
// whose start the tap sees; a fight from before has no record, so it is never taken for NO ANSWER.
void UnitsHost::takeTriggers(std::vector<std::string>& lines)
{
	if(fightsHeld())
		return;
	m_trig->pollRouteS(lines);
	const uint32_t taken = m_trig->section()->routeSTaken();
	if(taken == VPTRIG_TAKEN_UNDECIDED)
		return;
	m_trigWaits = false;
	if(taken == VPTRIG_TAKEN_YES && m_anim)
	{
		m_anim->setTriggerTap(m_trig->tap());
		lines.push_back("units: live: route S is on from this frame (ServerCombat = 1; ticket 5731)");
	}
	else
		lines.push_back("LOUD: units: live: ServerCombat = 1 does nothing before the next start of the game: the shell has route S off "
		                "for this process (the route S lines of vpproxy.log say why); the game plays its fights");
}

// ---- ticket 5730 (srv_units_scene.h SceneUnits::park): ServerUnits switched in the running game ----
void UnitsHost::park()
{
	m_owner.mayCall("UnitsHost::park");
	if(m_parked)
		return;
	srvrender::FrameJobsOneWriter::Scope trigWrite(m_trigWriter, "UnitsHost::park");
	dropPlans();
	if(m_openRun)   // joined before the controller goes: the run may warm its pose module (ticket 5298)
	{
		m_openRun->cancel = true;
		m_openRun.reset();
		m_openStale++;
	}
	dropDraw();
	if(m_base)   // ticket 5801: switched back while it was read: it is thrown away, and the next switch on begins again
	{
		m_base->cancel();
		if(!m_base->hostGf)
			m_haveDb = false;
		m_base.reset();
	}
	m_liveBase = m_trigAhead = m_trigReads = false;   // data that is being read goes on and is kept for the next switch
	m_anim.reset();
	{   // the feed as before a start: it keeps only the work (ticket 5461) until a controller starts from the table
		std::map<int64_t, int32_t> kept = m_animFeed.takeWorkKept();
		m_animFeed = AnimFeed();
		m_animFeed.keepWorkFrom(std::move(kept));
	}
	m_animStartFrame = -1;
	m_trig.reset();
	m_trigWaits = false;
	m_opt.triggerSection.clear();   // ticket 5731: the units first at a switch on, then their fights (setTriggers)
	m_smoke.clear();
	m_fx.reset();
	m_fxFailed = false;
	m_particlesOpened = m_particlesFailed = m_xParticlesOpened = m_xParticlesFailed = m_particleFrame = false;
	m_built = BuiltFrame();
	m_drawnSet.clear();
	m_lastFrameOk = false;
	m_waitMark = false;
	m_opt.positionsExe = false;
	m_core.setPositionsExe(false);   // no position kept: a unit stands at its plot's centre at the next switch on, as at a load
	m_parked = true;
	m_parkTurnEvents = 0;
	m_parkTurnMs = 0;
	// a pre-check that runs goes on on its thread and is taken at the next switch on (unpark, poll)
	say("units: parked (ServerUnits = 0): the unit table, the figures' seeds and the civilians' work follow the feed; no controller, "
	    "no drawing renderer, the game draws its units (pre-check " + std::string(precheckState()) + "; ticket 5730)");
}

void UnitsHost::unpark(const UnitsOptions& o)
{
	m_owner.mayCall("UnitsHost::unpark");
	if(!m_parked)
		return;
	m_parked = false;
	m_opt.passes = o.passes;
	m_opt.positionsExe = o.positionsExe;
	m_core.setPositionsExe(m_opt.positionsExe);
	m_waitMark = m_opt.positionsExe;
	m_marksAtUnpark = m_core.posCounters().frameMarks;
	m_waitFrames = 0;
	m_waitFrame = -1;
	std::wstring db;
	uint32_t gen = 0;
	const bool same = database(db, gen) && m_haveDb && gen == m_dbGen && m_env && m_resolver;
	say("units: switched on in the running game: " +
	    std::string(same && m_passed ? "the database of before, checked already: the controller and the drawing renderer open"
	                : same          ? "the database of before, its pre-check still runs"
	                                : "the database is checked first, as at a load") +
	    "; the game draws its units until the server is ready (ticket 5730)");
	m_liveBase = true;   // ticket 5801: the render thread reads nothing for this switch
	m_trigAhead = !o.triggerSection.empty();
	if(!same)
		return;   // poll() starts the database of now
	startBase(db, gen, true);
	m_liveBase = false;
}

// Once a frame, from the first frame after a switch on, whatever else is not ready yet. A unit whose walk began before the
// bridge listens (its listeners go in at a Lua call into the DLL, at most every 250 ms) can end the wait unseen: it is then
// drawn where the records have it until its first position. Never twice and never by neither side: the bit decides that.
void UnitsHost::positionWaitStep(int64_t frame)
{
	if(!m_waitMark)
		return;
	if(m_waitFrames == 0)
		m_waitT0 = m_bodyT;
	if(m_waitFrames == 0 || frame != m_waitFrame)
		m_waitFrames++;
	m_waitFrame = frame;
	const double ms = m_bodyT - m_waitT0;
	const bool mark = m_core.posCounters().frameMarks != m_marksAtUnpark;
	if(!mark && !(ms >= kPosWaitMs && m_waitFrames >= kPosWaitFrames))
		return;
	m_waitMark = false;
	char line[256];
	if(mark)
		snprintf(line, sizeof(line), "units: live: positions: first position mark after %.0f ms, %lld frames: the units can be taken over "
		         "(ticket 5730)", ms, (long long)m_waitFrames);
	else
		snprintf(line, sizeof(line), "units: live: positions: no unit moved in %.0f ms, %lld frames: the units can be taken over, each on "
		         "its plot (ticket 5730)", ms, (long long)m_waitFrames);
	say(line);
}

void UnitsHost::evaluate()
{
	if(!m_pre)
		return;
	if(m_pre->th.joinable())
		m_pre->th.join();
	std::unique_ptr<PrecheckRun> p = std::move(m_pre);
	m_preMs = p->ms;
	m_preEntries = p->out.size();
	if(!p->envWhy.empty())
	{
		fail("pre-check: database " + Utf8(p->db) + " unreadable: " + p->envWhy);
		return;
	}
	if(!p->openSt.ok())
	{
		fail("pre-check: the unit module did not open: " + p->openSt.str());
		return;
	}
	if(!p->st.ok())
	{
		fail("pre-check: " + p->st.str());
		return;
	}
	size_t bad = 0, warn = 0;
	std::map<std::string, size_t> warnKinds;   // issue 4460: per warning kind (TextureFallback, ClipMissingInInstall)
	std::string first;
	// Ticket 5080 (fork #23, fork23-crash-at-game-start.md 8): a type whose DATABASE has no art for it is a state the 32-bit
	// game starts with too (a mod clash that kept Vox Populi's art rows out). It does not end the game; it is named (one LOUD
	// line, the full list after it) and drawn as the EXE draws it: a missing art row with the Spearman's art (the resolver's
	// ArtRowDefault warning, the entry Ok); a row without its member rows (NoMembers; not tried in stock) or a type without
	// any art (NoArtRow: no Spearman row either) not at all (prepare refuses them: UnitRefused, once per type).
	// Ticket 5859 (D377, 2026-12-20; fork23-crash-at-game-start.md 9): every other failure of one row (a model, .fxsxml,
	// texture or clip a mod names that is not there or cannot be read, an unknown layout, ...) no longer ends the game: the
	// row is left out (prepare refuses its units, as it refuses any unit whose row failed: UnitRefused, once per type and
	// code; the controller skips them the same way), named in one LOUD line and listed. D125's route stays for a broken
	// install or reader: every row with art failed, or at least kBrokenMin rows and more than half of the rows with art.
	size_t noArtEntries = 0;   // entries not Ok for a database gap (NoArtRow, NoMembers)
	std::vector<std::pair<const cu::UnitTypeStatus*, std::string>> noArt;   // per type its first entry and what it shows
	std::set<std::string> noArtSeen;
	std::vector<const cu::UnitTypeStatus*> broken;   // ticket 5859: the failed entries that are no database gap, in order
	const std::string kDefault = "ArtRowDefault:";
	for(const cu::UnitTypeStatus& s : p->out)
	{
		if(!s.status.ok() && (s.status.code == cu::UnitCode::NoArtRow || s.status.code == cu::UnitCode::NoMembers))
		{
			++noArtEntries;
			if(noArtSeen.insert(s.unit_type).second)
				noArt.push_back(std::make_pair(&s, "not drawn: " + s.status.str()));
			continue;
		}
		if(!s.status.ok())
		{
			if(!bad)
				first = s.unit_type + " (" + s.art_row + ", style '" + s.art_style + "', era '" + s.era + "'): " + s.status.str();
			++bad;
			broken.push_back(&s);
		}
		for(const std::string& w : s.status.warnings)
		{
			if(w.compare(0, kDefault.size(), kDefault) == 0)
			{
				if(noArtSeen.insert(s.unit_type).second)
					noArt.push_back(std::make_pair(&s, w));
				continue;
			}
			++warn;
			warnKinds[w.substr(0, w.find(':'))]++;
			// ticket 5215 (D377): a clip the server cannot decode is dropped from that unit, LOUD; the game goes on
			const bool dropped = w.compare(0, 16, "ClipUndecodable:") == 0;
			say(std::string(dropped ? "LOUD: units: pre-check: a unit clip cannot be decoded and is dropped (the unit draws its other clips): "
			                        : "units: pre-check warning (the unit is drawn): ") + s.art_row + ": " + w);
		}
	}
	std::string kinds;
	for(const auto& kv : warnKinds)
		kinds += (kinds.empty() ? " (" : ", ") + kv.first + " " + std::to_string(kv.second);
	if(!kinds.empty())
		kinds += ")";
	// ticket 5859: the bound of a broken install or reader (see above); below it the failed rows are left out
	const size_t kBrokenMin = 8;
	const size_t withArt = p->out.size() - noArtEntries;   // the entries the database has art for (Ok or failed)
	const bool everyBroken = bad && bad == withArt;
	const bool mostBroken = bad >= kBrokenMin && 2 * bad > withArt;
	const bool leaveOut = bad && !everyBroken && !mostBroken;
	char line[512];
	std::string noArtPart;
	if(!noArt.empty())
		noArtPart = ", " + std::to_string(noArt.size()) + " types without art in the database (" + std::to_string(noArtEntries) +
		            " rows not drawn)";
	snprintf(line, sizeof(line), "units: pre-check of generation %u: %zu art rows, %zu failed%s%s, %zu warnings%s, %.0f ms", p->gen,
	         p->out.size(), bad, leaveOut ? " and left out" : "", noArtPart.c_str(), warn, kinds.c_str(), p->ms);
	say(line);
	if(!noArt.empty())   // ticket 5080: the LOUD line first (it is what a report's reader finds), then every type
	{
		const size_t kNamed = 5;
		std::string named;
		for(size_t i = 0; i < noArt.size() && i < kNamed; ++i)
			named += (i ? "; " : "") + noArt[i].first->unit_type + " (" + noArt[i].second + ")";
		if(noArt.size() > kNamed)
			named += "; and " + std::to_string(noArt.size() - kNamed) + " more";
		say("LOUD: units: pre-check: " + std::to_string(noArt.size()) +
		    " unit types have no art in the game's database; the game goes on and draws them as the 32-bit game does (a missing art "
		    "row with the Spearman's art): " + named + "; all listed below. Likely cause: an active mod clashes with Vox Populi's unit "
		    "art (a mod made for another VP version, or one that fails to load with it); Logs/Database.log names the failing statement");
		for(const auto& e : noArt)
			say("units: pre-check: no art in the database: " + e.first->unit_type + " style '" + e.first->art_style + "' era '" + e.first->era +
			    "': " + e.second);
	}
	auto rowText = [](const cu::UnitTypeStatus& s) {
		return s.unit_type + " (" + s.art_row + ", style '" + s.art_style + "', era '" + s.era + "'): " + s.status.str();
	};
	if(bad && !leaveOut)   // D125's route: the rows named (the first 20) as before 5859, then the end
	{
		for(size_t i = 0; i < broken.size() && i < 20; ++i)
			say("units: pre-check: " + broken[i]->unit_type + " " + broken[i]->art_row + " style '" + broken[i]->art_style + "' era '" +
			    broken[i]->era + "': " + broken[i]->status.str());
		fail("pre-check: " + std::to_string(bad) + " of " + std::to_string(p->out.size()) + " art rows failed: " + first + "; " +
		     (everyBroken ? std::string("every art row the database has failed")
		                  : "at least " + std::to_string(kBrokenMin) + " and more than half of the " + std::to_string(withArt) +
		                        " art rows the database has failed") +
		     ": a broken install or reader, not one bad row (ticket 5859)");
		return;
	}
	if(leaveOut)   // ticket 5859 (D377): one LOUD line (what a report's reader finds), then every row
	{
		const size_t kNamed = 5;
		std::string named;
		for(size_t i = 0; i < broken.size() && i < kNamed; ++i)
			named += (i ? "; " : "") + rowText(*broken[i]);
		if(broken.size() > kNamed)
			named += "; and " + std::to_string(broken.size() - kNamed) + " more";
		say("LOUD: units: pre-check: " + std::to_string(bad) + " art rows failed and are left out (their units are not drawn); the game "
		    "goes on and draws every other unit: " + named + "; all listed below. Likely cause: an active mod's unit art names a file "
		    "that is in neither the install nor the mods' folders, or one that cannot be read (ticket 5859)");
		for(const cu::UnitTypeStatus* s : broken)
			say("units: pre-check: left out: " + s->unit_type + " " + s->art_row + " style '" + s->art_style + "' era '" + s->era + "': " +
			    s->status.str());
	}
	if(p->out.empty())
	{
		fail("pre-check: no art row reached (the database has no unit type with art)");
		return;
	}
	if(noArtEntries == p->out.size())   // ticket 5080: art for no type at all is a broken read, not a mod clash
	{
		fail("pre-check: no art row reached: all " + std::to_string(noArt.size()) + " unit types lack art in the database (first: " +
		     noArt[0].first->unit_type + ": " + noArt[0].first->status.str() + ")");
		return;
	}
	if(!m_anim && p->anim && m_opt.anim)   // ticket 5801: the controller of a switch on is still being read
		m_clipDurations = std::move(p->durations);
	else if(m_anim && p->anim)   // issue 4468: the controller's start reads no clip file on the render thread
	{
		const size_t taken = m_anim->seedClipDurations(p->durations);
		char dl[512];
		snprintf(dl, sizeof(dl),
		         "units: the controller's clip durations read ahead on the pre-check's thread: %zu clips of %zu art rows (%zu without a "
		         "duration; %zu from the pre-check's clip cache, %zu read), %.0f ms; %zu taken%s%s",
		         p->durations.size(), p->durRows, p->durFailed, p->durCached, p->durRead, p->durMs, taken,
		         p->durWhy.empty() ? "" : "; not read: ", p->durWhy.c_str());
		say(dl);
		m_clipDurations = std::move(p->durations);   // ticket 5730: for a controller made again by a switch on
	}
	m_passed = true;
	if(m_opt.openAsync)   // ticket 0704: the worker's open takes the pre-check's environment (no second open)
		m_preEnv = std::move(p->env);
}

bool UnitsHost::openDraw()
{
	if(m_draw && m_draw->isOpen())
		return true;
	if(!m_env || !m_dev)
		return false;
	if(m_opt.openAsync && !m_openAsyncFailed)   // ticket 0704: opened on a worker thread; until then the frame is not drawn
	{
		if(!takeOpen())
			return false;
	}
	else
	{
		m_draw.reset(new cu::UnitRenderer());
		const c5r::Status s = m_draw->open(m_dev, m_env->gf, *m_env->db, m_env->exe, m_env->install);
		if(!s.ok())
		{
			m_draw.reset();
			fail("the unit module did not open on the render device: " + s.str());
			return false;
		}
		if(m_draw->models())
			m_draw->models()->setReleaseAfterUpload(m_releaseAfterUpload);   // ticket 5105 (the worker's open sets it there)
	}
	m_draw->setPoseSource(m_anim ? m_anim->pose() : nullptr);   // issue 4456: the controller's programs (null: the module's)
	cu::PlacementSource* place = m_anim ? m_anim->fightPlacement(m_env->gf, m_env->install) : nullptr;   // issue 4724: a fight's figure motion over the module's placement (null: the module's own)
	if(m_extras && m_extras->wantsPlacement())   // issue 4983 (d): an extra that places figures itself, over that source
	{
		if(!place)
		{
			c5r::Status ps;
			m_extrasInnerPlace = cu::makeModulePlacement(m_env->gf, m_env->install, &ps);
			place = m_extrasInnerPlace.get();
		}
		cu::PlacementSource* over = place ? m_extras->placementOver(place) : nullptr;
		if(over)
			place = over;
		else
			say("LOUD: units: extras: the placement decorator was not made: the figures are placed as before");
	}
	m_draw->setPlacementSource(place);
	// ticket 5250 (U2 step 2): prepare's evaluation is the frame job's declared pure range (srv_frame_jobs.h, R5 as amended
	// and R10): inside the units' job FrameJob::range, whose items the render thread at the join and, with
	// render_frame_jobs_help=all, an idle worker also take; outside a job (no pool) the plain loop on this thread. The frozen
	// check (units.h FrozenCaches) is armed in runs whose owner checks are fatal (the TEST keys of the frame jobs).
	m_draw->setEvaluateRunner([](size_t n, const cu::UnitRenderer::EvaluateFn& fn) { srvrender::FrameJob::runRange(n, fn); });
	if(srvrender::FrameJobsOwnerChecksFatal())
		m_draw->frozenCaches().arm([](const std::string& line) { srvrender::FrameJobsReportViolation(line); });
	else
		m_draw->frozenCaches().disarm();
	say(m_anim ? "units: the drawing renderer is open on the render device, figures from the controller"
	           : "units: the drawing renderer is open on the render device, figures at the module's default clip (render_units_anim=0)");
	return true;
}

// Ticket 0704: the worker's open. The warm list is the table as the render thread holds it now: one unit per distinct (Units.Type,
// art style, era) of the units whose owner's art resolves (UnitsCore::playerArt, the rule buildList uses). An embarked unit's
// row (EmbarkedRow) and a unit created after this point are not in it: prepare loads such a row at its first frame, as before.
bool UnitsHost::startOpen()
{
	std::unique_ptr<OpenRun> run(new OpenRun());
	run->dev = m_dev;
	m_dev->AddRef();
	run->db = m_dbPath;
	run->gen = m_dbGen;
	run->tableUnits = m_core.tableSize();
	std::set<std::string> seen;
	std::map<int32_t, PlayerArt> arts;
	for(const SrvFeed::UnitRecord& u : m_core.table())
	{
		auto t = m_unitTypes.find(u.unitType);
		if(t == m_unitTypes.end())
			continue;
		const int32_t owner = (int32_t)u.owner;
		auto a = arts.find(owner);
		if(a == arts.end())
			a = arts.emplace(owner, m_core.playerArt(owner)).first;
		const PlayerArt& pa = a->second;
		if(!pa.have || !pa.artOk)
			continue;
		// ticket 5347 (unit-controller.md 23): an embarked unit by its embarked row (UnitsCore::embarkedRowOf, the row the
		// build and the controller's input give it), so that its art, model, members and clips are warmed too; a unit whose
		// embarked row the feed cannot decide is left out (as the build leaves it out)
		std::string embRow;
		if(u.flags & cu::kFlagEmbarked)
		{
			std::string why;
			if(!m_core.embarkedRowOf(u, embRow, why))
				continue;
			run->warmEmbarked += seen.count("\n\n\n" + embRow) ? 0 : 1;
		}
		if(!seen.insert(embRow.empty() ? t->second + '\n' + pa.in.art_style + '\n' + pa.in.era : "\n\n\n" + embRow).second)
			continue;
		cu::UnitInput ui;
		ui.player = owner;
		ui.id = u.id;
		ui.unit_type = t->second;
		ui.art_row = embRow;   // ticket 5347: "" for a land unit (the module resolves it from the owner's era and style)
		run->warm.emplace_back(ui, pa.in);
	}
	run->env = std::move(m_preEnv);   // the passed pre-check's (null after a device change: the worker opens one)
	run->hostFiles = m_drawOwnEnv ? nullptr : &m_env->gf;   // ticket 5105: m_env outlives the run (joined before a new one)
	run->releaseAfterUpload = m_releaseAfterUpload;          // ticket 5105
	// ticket 5298: the controller and its pose module, warmed by the worker (OpenRun::warmAnim, warmPose), only while the
	// controller has not started (its feed takes nothing until then; after a start a later open, a device change, leaves
	// them to the render thread as before)
	if(m_anim && m_poseWarm && !m_animFeed.started() && m_anim->poseModule())
	{
		m_anim->pose()->watchFrozen(nullptr);   // the frozen check of a dropped renderer must not be reached from the worker
		run->warmAnim = m_anim.get();
		run->warmPose = m_anim->poseModule();
		run->warmStartClips = m_startClipsWarm;   // ticket 5347
	}
	run->startQpc = srvrender::Qpc();
	OpenRun* p = run.get();
	EnvOpener op = m_open;
	try
	{
		p->th = std::thread([p, op]() { p->run(op); });
	}
	catch(const std::exception& e)
	{
		m_openAsyncFailed = true;
		say(std::string("LOUD: units: the drawing renderer's worker thread did not start (") + e.what() +
		    "): it opens on the render thread from now on (ticket 0704)");
		return false;   // run's destructor releases the device
	}
	m_openRuns++;
	m_openWaitFrames = 0;
	char line[256];
	snprintf(line, sizeof(line),
	         "units: the drawing renderer opens on a worker thread (ticket 0704): %zu art keys of the table's %zu units loaded first "
	         "(%zu of them embarked rows, ticket 5347)",
	         p->warm.size(), p->tableUnits, p->warmEmbarked);
	say(line);
	m_openRun = std::move(run);
	return true;
}

// Ticket 0704: true once the worker's renderer is in m_draw (then openDraw sets its sources as for an open here). A result for
// another device or database is dropped and the open starts again; a failure is D125's, as the open here.
bool UnitsHost::takeOpen()
{
	if(!m_openRun)
	{
		startOpen();
		return false;   // never taken in the frame that started it
	}
	if(!m_openRun->done)
	{
		m_openWaitFrames++;
		return false;
	}
	std::unique_ptr<OpenRun> run = std::move(m_openRun);
	if(run->th.joinable())
		run->th.join();
	const double sinceStart = srvrender::QpcToMs(srvrender::Qpc() - run->startQpc);
	if(run->dev != m_dev || run->gen != m_dbGen || run->db != m_dbPath || run->cancel)
	{
		m_openStale++;
		say("units: the worker's open of the drawing renderer was for another device or database: dropped, opened again (ticket 0704)");
		run.reset();
		startOpen();
		return false;
	}
	if(!run->envWhy.empty())
	{
		fail("the unit module's environment did not open on the drawing renderer's worker thread: " + run->envWhy);
		return false;
	}
	if(!run->openSt.ok())
	{
		fail("the unit module did not open on the render device: " + run->openSt.str());
		return false;
	}
	if(!run->uploadSt.ok())   // not fatal: the scene pass's draw uploads what is not uploaded, and fails the frame as before
		say("LOUD: units: the worker's upload of the loaded art rows failed (the scene pass uploads them): " + run->uploadSt.str());
	m_draw = std::move(run->r);
	const bool envFreed = run->hostFiles != nullptr;
	if(envFreed)
		run->env.reset();   // ticket 5105: freed by the worker after open() already (the renderer reads the host's files)
	const cu::ModelCache::CpuBytes cb = m_draw->models() ? m_draw->models()->cpuBytes() : cu::ModelCache::CpuBytes();
	char line[640];
	snprintf(line, sizeof(line),
	         "units: the drawing renderer was opened on a worker thread (ticket 0704): environment %s%.0f ms, open %.0f ms, %zu art "
	         "keys loaded (%zu failed, %zu skipped) in %.0f ms, upload %.0f ms; worker %.0f ms, taken %.0f ms after its start, %lld "
	         "frames not drawn meanwhile; %zu art rows cached; %s; CPU copies kept %.1f MB (ticket 5105)",
	         run->envReused ? "the pre-check's " : "", run->envMs, run->openMs, run->rowsOk, run->rowsFailed, run->rowsSkipped, run->rowsMs, run->uploadMs, run->ms, sinceStart,
	         (long long)m_openWaitFrames, m_draw->cachedRows(),
	         envFreed ? "on the host's files, the worker's environment freed" : "on the worker's environment, kept (TEST: own env)",
	         (cb.vertexBytes + cb.indexBytes + cb.textureFileBytes + cb.texturePayloadBytes) / 1048576.0);
	say(line);
	if(run->warmPose)   // ticket 5298
	{
		const cu::ClipCache::Stats& cs = run->warmPose->cache().stats();
		snprintf(line, sizeof(line),
		         "units: the controller warmed on the worker (ticket 5298): %zu members bound, %zu graph prototypes bound, %.0f ms; "
		         "its pose module: %zu requests at the default clip (%zu failed), %zu clips bound; %.0f ms in all; the module's cache "
		         "%zu entries, %.1f MB",
		         run->warmMembers, run->warmBinds, run->warmCtlMs, run->warmRequests, run->warmFailed, run->warmClips - run->warmStartBinds,
		         run->warmMs - run->warmStartMs, cs.entries, cs.bytes / 1048576.0);
		say(line);
		// ticket 5347 (unit-controller.md 23): the start states' clips (counted apart from the default clips above)
		snprintf(line, sizeof(line),
		         "units: the start states' clips warmed on the worker (ticket 5347): %s%zu clips named over the rows' members, %zu "
		         "bind requests (%zu failed), %zu clips bound, %.0f ms",
		         run->warmStartClips ? "" : "OFF (TEST ENV C5_RENDER_UNITS_START_CLIPS=0); ", run->warmStartNamed,
		         run->warmStartRequests, run->warmStartFailed, run->warmStartBinds, run->warmStartMs);
		say(line);
		// 22.4: the controller's resolver takes the worker's rows (this database and generation, checked above; the
		// controller not started: its first create resolves after this)
		size_t adopted = 0;
		if(m_resolver && run->warmAnim == m_anim.get() && !m_animFeed.started())
			for(const auto& w : run->warmArt)
				adopted += m_resolver->adopt(std::get<0>(w), std::get<1>(w), std::get<2>(w)) ? 1 : 0;
		snprintf(line, sizeof(line), "units: the controller's art resolver took %zu of the worker's %zu art rows (ticket 5298)",
		         adopted, run->warmArt.size());
		say(line);
	}
	m_drawRun = std::move(run);
	return true;
}

// Ticket 6050 (TEST ONLY, unit-combat-server.md 18.150): the dump's scene is every unit drawn in this frame, in any of the
// three wrap copies, each once. Was copies[1] alone (the wrap copy 0), so a unit the camera saw only across the seam (in
// copy -1 or +1: 6044's S6044d, a seam attacker with the camera on the defender's side) had no line. Copy 1 first, as it
// was (the same text whenever every unit is there), then copy 0's and copy 2's units not yet listed, with their players;
// a unit in several copies keeps copy 1's record, else the first copy's (HoldView::remember's rule). The line does not
// say the copy: the root and plot are the unit's own, as in the scene the drawing renderer is given.
cu::UnitScene DumpSceneOf(const BuiltFrame& built)
{
	cu::UnitScene sc = built.copies[1];
	std::set<std::pair<int32_t, int32_t>> units;
	std::set<int32_t> players;
	for(const cu::UnitInput& u : sc.units)
		units.insert(std::make_pair(u.player, u.id));
	for(const cu::PlayerInput& p : sc.players)
		players.insert(p.player);
	for(int c : {0, 2})
	{
		const cu::UnitScene& o = built.copies[c];
		for(const cu::UnitInput& u : o.units)
			if(units.insert(std::make_pair(u.player, u.id)).second)
			{
				sc.units.push_back(u);
				if(!players.count(u.player))
					for(const cu::PlayerInput& p : o.players)
						if(p.player == u.player)
						{
							sc.players.push_back(p);
							players.insert(p.player);
							break;
						}
			}
	}
	return sc;
}

void UnitsHost::dump(int64_t frameId, const BuiltFrame& built)
{
	if(m_opt.dumpDir.empty())
		return;
	const cu::UnitScene sc = DumpSceneOf(built);
	std::string text;
	const cu::SceneFileStatus ws = cu::writeScene(sc, text);
	if(!ws.ok())
	{
		say("LOUD: units: dump of frame " + std::to_string(frameId) + " refused by the .c5units writer: " + ws.str());
		return;
	}
	if(text == m_lastDumpText)
		return;
	if((int64_t)m_dumps >= (int64_t)m_opt.dumpMax)
	{
		if(!m_dumpCapLogged)
			say("LOUD: units: render_test_units_dump: " + std::to_string(m_opt.dumpMax) + " files written, no more");
		m_dumpCapLogged = true;
		return;
	}
	// ticket 5054: written by the TEST files' worker (W70's 11 s render-thread stall was this file's create on a stalled C:)
	const std::wstring path = m_opt.dumpDir + L"\\frame_" + std::to_wstring(frameId) + L".c5units";
	if(!testPost(1, [path, text](std::string& why) {
		   FILE* f = _wfopen(path.c_str(), L"wb");
		   const bool wrote = f && fwrite(text.data(), 1, text.size(), f) == text.size();
		   const bool ok = f && fclose(f) == 0 && wrote;
		   if(!ok)
			   why = "dump " + Utf8(path) + " not written";
		   return ok;
	   }))
		return;   // skipped (counted); the next frame's differing scene is dumped
	m_lastDumpText = text;
	m_dumps++;
}

bool UnitsHost::testPost(int kind, TestFiles::Job job)
{
	if(!m_testFiles.post(kind, std::move(job)))
	{
		m_testSkipped++;
		m_testSkippedTotal++;
		return false;
	}
	if(m_testSkipped)
	{
		say("LOUD: units: TEST files: " + std::to_string(m_testSkipped) + " files not written, the writer was behind (" +
		    std::to_string(TestFiles::kMaxPending) + " pending; " + std::to_string(m_testSkippedTotal) + " in all; ticket 5054)");
		m_testSkipped = 0;
	}
	return true;
}

void UnitsHost::testCollect()
{
	std::vector<std::pair<int, std::string>> fails;
	m_testFiles.collect(fails);
	for(const std::pair<int, std::string>& f : fails)
	{
		if(f.first == 1)
			say("LOUD: units: " + f.second);
		else if(f.first == 2 && !m_tableFailLogged)
		{
			m_tableFailLogged = true;
			say("LOUD: units: TEST KEY render_test_units_table: " + f.second);
		}
		else if(f.first == 3 && !m_animFileFailLogged)
		{
			m_animFileFailLogged = true;
			say("LOUD: units: TEST KEY render_test_units_anim: " + Utf8(m_opt.animFile) + " not written: " + f.second);
		}
	}
}

void UnitsHost::beginFrame(const UnitsCamera& cam, const c5r::heightfield::HeightGrid* grid)
{
	m_owner.mayCall("UnitsHost::beginFrame");
	if(beginHead(cam, grid))
		beginBody(nullptr);
}

// Ticket 0711 (J1): the serial head of the begin, on the render thread (the Architect's section 5): the frame stamp, the
// readiness checks, the drawing renderer's open (0704's take of the worker's open), route S's grid and poll (IPC, R6).
// Route S's poll ran after the build and the fog filter before 0711; it reads only the shell's answer in the trigger section
// and the build reads nothing it writes, so the move changes the order of the log lines, not a value (pan-coherence.md 5.16).
bool UnitsHost::beginHead(const UnitsCamera& cam, const c5r::heightfield::HeightGrid* grid)
{
	m_owner.mayCall("UnitsHost::beginHead");
	if(m_parked)
		return false;   // ticket 5730 (the scene asks for no frame of a parked scene)
	liveFightStep();   // ticket 5670: fight options of a live change, once no fight plays
	m_frameBegun = false;
	m_frameOk = true;
	m_bodyT = m_stand.take(cam.nowMs >= 0 ? cam.nowMs : now(), cam.noWorld, fightWaits());   // R1: the one clock value of the begin, read here
	m_bodyStand = m_stand.step() > 0;
	standLine(cam);
	m_core.noteFrame(cam.frameId, m_bodyT);   // issue 4755: every frame stamps (F9's clock, ticket 5150: in time), also one not built (unitfeed builds each)
	positionWaitStep(cam.frameId);   // ticket 5730
	if(m_failed || !m_passed || m_base || !m_core.haveDatabase())   // m_base: ticket 5801, no controller yet
	{
		m_notReadyFrames++;
		m_lastFrameOk = false;
		return false;
	}
	if(!grid)
	{
		m_noGridFrames++;
		return false;
	}
	if(!openDraw())
	{
		m_notReadyFrames++;
		m_lastFrameOk = false;
		return false;
	}
	if(m_trig)
	{
		srvrender::FrameJobsOneWriter::Scope trigWrite(m_trigWriter, "UnitsHost::beginHead");   // MC #12834
		m_trig->setGrid(grid);   // ticket 4722: the units' plot centres of this frame
		m_trig->standTime(m_stand.step());   // ticket 5819 (R13)
		std::vector<std::string> lines;   // ticket 4783 (R9): route S taken only when the shell answers ARMED; one line each
		if(m_trigWaits)
			takeTriggers(lines);   // ticket 5731
		else
			m_trig->pollRouteS(lines);
		for(const std::string& l : lines)
			say(l);
	}
	if(m_trig && m_anim)   // ticket 5794: the fights the shell let go (R10), read here and given to the feed by the body (R5)
	{
		std::vector<std::string> given;
		m_trig->takeGivenUp(m_bodyGivenUp, given);
		for(const std::string& l : given)
			say(l);
	}
	m_bodyCam = cam;
	m_bodyGrid = grid;
	return true;
}

// Ticket 5819: one plain line when a stretch ends in which fights stood, one when a stretch is over its bound.
void UnitsHost::standLine(const UnitsCamera& cam)
{
	if(m_stand.stretch() >= UnitsStandClock::kStandMaxMs && !m_standOverSaid)
	{
		m_standOverSaid = true;
		say("units: a leader's screen is up for " + std::to_string((int)(m_stand.stretch() / 60000)) +
		    " minutes with a fight open: the fights go on unseen (ticket 5819)");
	}
	if(m_stand.step() > 0)
	{
		if(!m_standFrames++)
			m_standFirst = cam.frameId;
		m_standMs = m_stand.stretch();
	}
	if(cam.noWorld || !m_standFrames)
		return;
	char line[200];
	snprintf(line, sizeof(line), "units: a leader's screen with a fight open: the fights stood for %.1f s, %lld frames from %lld, and go on (ticket 5819)",
	         m_standMs / 1000.0, (long long)m_standFrames, (long long)m_standFirst);
	say(line);
	m_standFrames = 0;
	m_standOverSaid = false;
}

// Ticket 5806: the same begin as a drawn frame's, so one clock and one order of records; its plans are used by no pass.
bool UnitsHost::closeUnseen(const UnitsCamera& cam, const c5r::heightfield::HeightGrid* grid)
{
	m_owner.mayCall("UnitsHost::closeUnseen");
	if(!beginHead(cam, grid))
		return false;
	beginBody(nullptr);
	const bool closed = m_frameBegun;
	m_frameBegun = false;
	if(closed && m_trig)
	{
		srvrender::FrameJobsOneWriter::Scope trigWrite(m_trigWriter, "UnitsHost::closeUnseen");
		m_trig->unseenFrame(cam.frameId);
	}
	return closed;
}

// Ticket 0711 (J1): the rest of the begin, in beginFrame's order (R5), on whichever thread runs the frame job. It reads
// what beginHead stored (the camera and the clock by value, the grid the render thread does not write before the join)
// and the module it owns. Route S's trigger records of the controller's frame go to the trigger section from here
// (the shell reads them after the frame's slot is READY, which the host marks after the join: 4722's R1 holds).
void UnitsHost::beginBody(std::vector<std::string>* lines)
{
	struct Sink
	{
		UnitsHost& h;
		Sink(UnitsHost& host, std::vector<std::string>* l) : h(host)
		{
			h.m_bodyLines = l;
			h.m_bodyThread = l ? GetCurrentThreadId() : 0;
		}
		~Sink()
		{
			h.m_bodyLines = nullptr;
			h.m_bodyThread = 0;
		}
	} sink(*this, lines);
	// MC #12834: the controller's frame writes route S's records into the trigger section from here (the job's thread)
	srvrender::FrameJobsOneWriter::Scope trigWrite(m_trigWriter, "UnitsHost::beginBody");
	const UnitsCamera& cam = m_bodyCam;
	const c5r::heightfield::HeightGrid* grid = m_bodyGrid;
	const double t = m_bodyT;
	const double b0 = srvrender::QpcToMs(srvrender::Qpc());   // issue 4468: the slow frames' timings
	const CullCamera cc = CullOf(cam);   // issue 4457 / 4456: one function, unitfeed calls it too
	m_core.build(&cc, grid, t, m_built);   // issue 4755: the frame id noted above is F9's clock
	filterByFog();   // issue 4463: other teams' units on plots the active team does not see
	const double b1 = srvrender::QpcToMs(srvrender::Qpc());
	m_animMs = 0;
	if(m_anim)
	{
		m_anim->setGrid(grid);   // issue 4724: the fights' start positions on this frame's height field
		animFrame(t, cam.frameId);
		if(m_failed)
		{
			m_lastFrameOk = false;
			return;
		}
	}
	const double b2 = srvrender::QpcToMs(srvrender::Qpc());
	for(int c = 0; c < 3; ++c)
	{
		m_plans[c].clear();
		m_planOk[c] = false;
		const cu::UnitScene& sc = m_built.copies[c];
		if(sc.units.empty())
			continue;
		const c5r::Status s = m_draw->prepare(sc, grid, m_plans[c]);
		m_prepares++;
		if(!s.ok())
		{
			m_core.frameFailed("prepare (wrap copy " + std::to_string(c - 1) + "): " + s.str());
			m_frameOk = false;
			continue;
		}
		m_core.afterPrepare(sc, m_plans[c]);
		ApplyUnitXforms(m_plans[c], m_built.xforms);   // issue 4981: the extras' turn and scale (nothing without an entry)
		m_planOk[c] = m_plans[c].drawn() != 0;
	}
	if(m_trig && m_anim)   // ticket 0795: the props at the drawn figures, records of this frame before its slot is READY (R1)
	{
		std::vector<std::string> pl;
		m_trig->propsFrame(m_plans, m_planOk, 3, m_anim->controller(), m_built.xforms, t, pl);
		for(const std::string& l : pl)
			say(l);
	}
	if(m_trig)   // ticket 4791: the model effects' ages by this frame's clock (nothing while render_model_effects is 0)
		m_trig->modelEffectsFrame(t);
	if(m_trig && m_trig->extraParticles())   // ticket 4989: the extras' smoke at this frame's figures, then its tick
	{
		smokeFrame(t);
		m_trig->extraParticlesFrame(t);
	}
	std::vector<std::string> particleLines;   // ticket 4790 stage 4: the counters line (empty: no heap)
	if(m_trig && m_opt.particles)   // ticket 4790: the particles by this frame's clock (nothing while render_particles is 0)
		m_trig->particlesFrame(t, &particleLines);
	for(const std::string& l : particleLines)
		say(l + "; host draw calls " + std::to_string(m_particleDrawCalls.load()) + ", skipped " +
		    std::to_string(m_particleDrawSkipped.load()) + ", opened " + (m_particlesOpened ? "1" : "0"));
	const double b3 = srvrender::QpcToMs(srvrender::Qpc());
	m_beginMs[0] = b1 - b0;
	m_beginMs[1] = b2 - b1;
	m_beginMs[2] = b3 - b2;
	m_beginMs[3] = b3 - b0;
	for(int i = 0; i < 4; ++i)
		m_beginSecSum[i] += m_beginMs[i];   // ticket 0707: the `units 1s` line's begin_ms means
	m_beginSecN++;
	m_animMsMax = (std::max)(m_animMsMax, b2 - b1);
	m_cam = cam;
	m_waterZ = grid->waterZ;
	m_frameBegun = true;
}

// Ticket 0711: after the join, on the render thread: the body's lines in their order (R6), then the job's numbers
void UnitsHost::beginJoined(const srvrender::FrameJobResult& r)
{
	m_owner.mayCall("UnitsHost::beginJoined");
	for(const std::string& l : r.lines)
		say(l);
	if(!r.ran)
		return;
	m_jobSecN++;
	m_jobsTotal++;
	m_jobSecMs += r.jobMs;
	m_jobSecWait += r.joinWaitMs;
	m_jobSecWaitMax = (std::max)(m_jobSecWaitMax, r.joinWaitMs);
	for(int k = 0; k < 3; ++k)   // ticket 5250: the evaluation's range
		m_jobSecRangeItems[k] += r.rangeItems[k];
	m_jobSecRanges += r.ranges;
	m_jobSecHelpMs += r.joinHelpMs;
	m_jobSecCloseMs += r.rangeCloseMs;
	m_jobSecCloseMax = (std::max)(m_jobSecCloseMax, r.rangeCloseMaxMs);
	if(r.inlineRun)
	{
		m_jobSecInline++;
		m_jobsInlineTotal++;
	}
}

// Issue 4456 (decision 6): one controller frame per drawn frame of the scene, after build (the allocator's Advance, so the
// creates carry their seeds): the feed's events since the last frame and the step of the frame clock; the programs go to
// the drawing renderer through ControllerPose, the single-sample ones also into the frame's figure lines (the dump).
void UnitsHost::animFrame(double t, int64_t frameId)
{
	const bool first = !m_animFeed.started();
	if(first)
	{
		m_animFeed.start();
		m_animStartFrame = frameId;
		say("units: the controller starts at frame " + std::to_string(frameId) + " with the table's " + std::to_string(m_core.tableSize()) +
		    " units (render_units_anim=1)");
	}
	const double t0 = srvrender::QpcToMs(srvrender::Qpc());
	c5r::unitanim::TimelineFrame f;
	std::vector<c5r::units::PlayerInput> players;
	if(!m_bodyGivenUp.empty())   // ticket 5794
	{
		m_animFeed.giveUpFights(m_bodyGivenUp);
		m_bodyGivenUp.clear();
	}
	m_animFeed.setStand(m_bodyStand);   // ticket 5819
	m_animFeed.close(m_core, t, frameId, f, players);
	if(first && m_opt.positionsExe && m_core.walksOpen())
	{
		// ticket 5802: walks under way at the controller's start (a switch of ServerUnits to 1 while units walk)
		const AnimCounters& ac = m_animFeed.counters();
		say("units: the controller starts with " + std::to_string(m_core.walksOpen()) + " walk(s) under way: moves given " +
		    std::to_string(ac.startWalks - ac.startWalksHeld) + ", kept for the walk's first position " +
		    std::to_string(ac.startWalksHeld) + ", not given " + std::to_string(ac.startWalksSkipped) + " (ticket 5802)");
	}
	if(m_trig)
		m_trig->fightTime(f.dt);   // ticket 5798 (R11): what the fight clock took of this frame, for the shell's bounds
	for(const std::string& l : m_animFeed.lastFightEndLines())   // ticket 5117 (1): every fight's end, plain (not LOUD)
		say(l);
	const double t1 = srvrender::QpcToMs(srvrender::Qpc());
	// issue 4468 (unit-controller.md 18): the drawn set, every wrap copy's listed units after the cull and the fog filter;
	// only the drawn units take their clock and steps (issue 0450, unit-controller.md 18.1: the EXE does not advance a unit it does
	// not draw; a culled or fogged unit holds its clock) and only they get programs
	m_drawnSet.clear();
	for(const cu::UnitScene& sc : m_built.copies)
		for(const cu::UnitInput& u : sc.units)
			m_drawnSet.insert(std::make_pair(u.player, u.id));
	std::string why;
	if(!m_anim->apply(f, players, m_core, m_opt.animAll ? nullptr : &m_drawnSet, why))
	{
		fail("the unit animation controller refused frame " + std::to_string(frameId) + ": " + why, Status::kAnimUnavailable);
		return;
	}
	for(const std::string& l : m_anim->takeCityLines())   // ticket 5062: a city strike without its city's plot, not LOUD
		say(l);
	for(const std::string& l : m_anim->takeDeadEntryLines())   // ticket 5117 (4), 5102: a dead entry repaired, once per kind
		say(l);
	for(const std::string& l : m_anim->takeWalkLines())   // 0685 (diagnostic, C5_RENDER_UNITS_WALK_LOG=1): with the QPC time
	{
		char q[48];
		snprintf(q, sizeof(q), " | qpc_ms %.3f", srvrender::QpcToMs(srvrender::Qpc()));
		say(l + q);
	}
	const double t2 = srvrender::QpcToMs(srvrender::Qpc());
	const c5r::unitanim::Controller::ApplyCounts& ac = m_anim->controller().lastApply();
	m_animDrawn = ac.drawn;
	m_animQuiet = ac.quiet;
	m_animUnread += ac.unread_requests;
	m_animRevived += ac.revived;
	m_animMs = t2 - t0;
	if(!m_opt.animFile.empty())
		m_animRecord.add(f, players);
	for(cu::UnitScene& sc : m_built.copies)
		m_anim->fillFigures(sc);
	m_anim->mergeWalkTurns(m_built);   // 0685: walking units turn over time (4981's turn, ApplyUnitXforms after prepare)
	if(first)
	{
		const double t3 = srvrender::QpcToMs(srvrender::Qpc());
		const c5r::unitanim::Controller::BindStats& bs = m_anim->controller().bindStats();   // ticket 5298
		// ticket 5347 (unit-controller.md 23.1): the frame's parts: the runner's apply (before, the controller, after) and the
		// controller's own (the events with the creates and their art, members and first state entries; the units' settle and
		// steps; collect), then the figure lines and the walk turns; all on the render thread
		const AnimRunner::ApplyTimes& at = m_anim->lastTimes();
		const c5r::unitanim::Controller::FrameTimes& ft = m_anim->controller().lastTimes();
		char line[900];
		snprintf(line, sizeof(line),
		         "units: the controller's first frame %lld: %zu units held (%zu events), %zu drawn, %zu not drawn; the feed's close %.1f ms, "
		         "the controller %.1f ms; clip files read on the render thread %zu; graph binds %zu, fresh instances %zu (ticket 5298); "
		         "parts (ticket 5347): runner before %.2f, controller apply %.2f [events %.2f: %zu creates %.2f = art %.2f + members %.2f + "
		         "first states %.2f; units %.2f; collect %.2f], runner after %.2f, the drawn set and lines %.2f, figures and walk turns %.2f ms",
		         (long long)frameId, m_animFeed.held(), f.events.size(), ac.drawn, ac.quiet, t1 - t0, t2 - t1, m_anim->clipLazyReads(),
		         bs.binds, bs.fresh, at.pre_ms, at.ctl_ms, ft.events_ms, ft.creates, ft.creates_ms, ft.create_art_ms, ft.create_members_ms,
		         ft.create_enter_ms, ft.units_ms, ft.collect_ms, at.post_ms, (t2 - t1) - (at.pre_ms + at.ctl_ms + at.post_ms), t3 - t2);
		say(line);
	}
}

bool UnitsHost::drawPass(ID3D11DeviceContext* ctx, int c, cu::PassKind kind, ID3D11RenderTargetView* rtv, ID3D11DepthStencilView* dsv,
                         uint32_t w, uint32_t h, const float* viewProj)
{
	cu::PassCamera pc;
	if(!passCamera(m_cam, c - 1, m_waterZ, pc))
	{
		m_core.frameFailed("the frame's camera is not finite or its view not invertible");
		m_frameOk = false;
		return false;
	}
	if(viewProj)
	{
		// the reflection pass: ShadowMatrix1 moved by k W for wrap copy k (row 3 += k W row 0), as the scene pass's matrix
		const float s = (float)(c - 1) * m_cam.wrapPeriod;
		for(int r = 0; r < 4; ++r)
			pc.viewProj[r] = {viewProj[r * 4 + 0] + (r == 3 ? s * viewProj[0] : 0.0f), viewProj[r * 4 + 1] + (r == 3 ? s * viewProj[1] : 0.0f),
			                  viewProj[r * 4 + 2] + (r == 3 ? s * viewProj[2] : 0.0f), viewProj[r * 4 + 3] + (r == 3 ? s * viewProj[3] : 0.0f)};
	}
	if(m_opt.testOffset[0] != 0 || m_opt.testOffset[1] != 0)
	{
		// ticket 4785, TEST ONLY (render_test_units_offset): the units moved by (dx, dy): row 3 += dx row 0 + dy row 1 (row vectors)
		cu::Float4* v = pc.viewProj;
		const float dx = m_opt.testOffset[0], dy = m_opt.testOffset[1];
		v[3].x += dx * v[0].x + dy * v[1].x;
		v[3].y += dx * v[0].y + dy * v[1].y;
		v[3].z += dx * v[0].z + dy * v[1].z;
		v[3].w += dx * v[0].w + dy * v[1].w;
		if(!m_testOffsetSaid)
		{
			m_testOffsetSaid = true;
			char line[200];
			snprintf(line, sizeof(line), "LOUD: units: TEST KEY render_test_units_offset=%.1f,%.1f: every server unit is drawn moved", dx, dy);
			say(line);
		}
	}
	cu::PassSet ps;
	cu::PassDesc d;
	d.kind = kind;
	d.rtv = rtv;
	d.dsv = dsv;
	d.viewport.TopLeftX = 0;
	d.viewport.TopLeftY = 0;
	d.viewport.Width = (float)w;
	d.viewport.Height = (float)h;
	d.viewport.MinDepth = 0;
	d.viewport.MaxDepth = 1;
	d.cb1 = cu::makeCb1(pc);
	ps.passes.push_back(d);
	// the module binds VS / PS only; the terrain's hull and domain shaders may still be bound (the reflection pass runs
	// right after the terrain, and the scene pass after it when the water did not draw)
	ctx->HSSetShader(nullptr, nullptr, 0);
	ctx->DSSetShader(nullptr, nullptr, 0);
	ctx->GSSetShader(nullptr, nullptr, 0);
	const c5r::Status s = m_draw->draw(ctx, m_plans[c], ps);
	if(!s.ok())
	{
		m_core.frameFailed(std::string(cu::passName(kind)) + " pass (wrap copy " + std::to_string(c - 1) + "): " + s.str());
		m_frameOk = false;
		return false;
	}
	if(kind == cu::PassKind::Scene && m_trig && m_trig->modelEffects())   // ticket 4791: after the units, against their depth
		drawModelEffects(ctx, ps.passes[0]);
	return true;
}

// Ticket 4791 (effects-formats.md 17): the model-only VisEffects of the trigger stream's set, drawn in the scene pass
// after the units of this wrap copy, with the EXE's FX programs (found in the EXE by digest). The renderer opens on the
// first frame with an instance; an effect's models and maps load on its first instance. A failure is said once (LOUD)
// and the effect, or the whole route, is not drawn; the frame never waits on anything else (D242).
void UnitsHost::drawModelEffects(ID3D11DeviceContext* ctx, const cu::PassDesc& pass)
{
	const c5r::effects::ModelEffectSet* set = m_trig->modelEffects();
	if(!set || set->instances().empty() || m_fxFailed || !m_dev || !m_provider)
		return;
	if(!m_fx)
	{
		m_fx.reset(new c5r::effects::ModelEffectRenderer(*m_provider, m_anim ? m_anim->strings() : nullptr));
		c5r::shaders::ShaderSection sec;
		c5r::Status s = sec.open(m_env->exe);
		if(s.ok())
			s = m_fx->openPrograms(sec);
		if(s.ok())
			s = m_fx->create(m_dev);
		if(!s.ok())
		{
			say("LOUD: units: model effects (4791) not drawn: the FX programs did not open: " + s.str());
			m_fx.reset();
			m_fxFailed = true;
			return;
		}
	}
	bool added = false;
	for(const auto& kv : set->instances())
	{
		const std::string& e = kv.second.effect;
		if(m_fx->art(e) || m_fxRefused.count(e))
			continue;
		std::string why;
		if(m_fx->addEffect(m_trig->effectLibrary(), e, &why))
			added = true;
		else
		{
			m_fxRefused.insert(e);
			say("LOUD: units: model effect " + e + " (4791) not drawn: " + why);
		}
	}
	if(added)
	{
		const c5r::Status s = m_fx->create(m_dev);
		if(!s.ok())
		{
			say("LOUD: units: model effects (4791) not drawn: " + s.str());
			m_fx.reset();
			m_fxFailed = true;
			return;
		}
	}
	c5r::effects::FxDrawStats st;
	const c5r::Status s = m_fx->draw(ctx, *set, pass, &st);
	if(!s.ok())
	{
		say("LOUD: units: model effects (4791) draw failed, the route is off for this load: " + s.str());
		m_fx.reset();
		m_fxFailed = true;
		return;
	}
	m_fxDraws += st.draws;
}

// Ticket 4790 stage 2 (effects-server.md 5.13.1): the trigger stream's particle-only VisEffects with the EXE's Fork
// programs (found in the EXE by digest at the first frame with an instance), after every wrap copy of the units, the
// three copies sorted together (SrvParticleScene::draw), into the scene pass's colour and against its depth. A failure
// is said once (LOUD) and the route is off for the load; the frame never waits on anything else (D242).
void UnitsHost::drawParticles(ID3D11DeviceContext* ctx, ID3D11RenderTargetView* rtv, ID3D11DepthStencilView* dsv, uint32_t w,
                              uint32_t h, const UnitsCamera& cam)
{
	m_owner.mayCall("UnitsHost::drawParticles");
	// W286: the units' frame of this draw (drawScene set it; m_frameBegun is already false here), taken once
	const bool unitsFrame = m_particleFrame;
	m_particleFrame = false;
	drawExtraParticles(ctx, rtv, dsv, w, h, cam, unitsFrame);   // ticket 4989 (nothing without the extras' scene)
	srveffects::SrvParticleScene* p = m_trig ? m_trig->particles() : nullptr;
	if(p)   // W287: the ended instances' TEST ONLY lines (render_particles is a TEST ONLY key), said before any return
		for(const std::string& l : p->takeTraceLines())
			say("units: particles (4790) TEST ONLY: " + l);
	if(!p || m_particlesFailed || p->set().instances().empty())
		return;
	if(!m_dev || !unitsFrame)
	{
		++m_particleDrawSkipped;
		return;
	}
	if(!m_particlesOpened)
	{
		std::string why;
		if(!p->open(m_env->exe, &why))
		{
			say("LOUD: units: particles (4790) not drawn, the route is off for this load: " + why);
			m_particlesFailed = true;
			return;
		}
		m_particlesOpened = true;
	}
	p->setDevice(m_dev);
	srveffects::ParticleCamera pc;
	memcpy(pc.view, cam.view, sizeof(pc.view));
	memcpy(pc.proj, cam.proj, sizeof(pc.proj));
	pc.wrapPeriod = cam.wrapPeriod;
	ctx->HSSetShader(nullptr, nullptr, 0);
	ctx->DSSetShader(nullptr, nullptr, 0);
	ctx->GSSetShader(nullptr, nullptr, 0);
	++m_particleDrawCalls;
	const c5r::Status s = p->draw(ctx, rtv, dsv, w, h, pc);
	if(!s.ok())
	{
		say("LOUD: units: particles (4790) draw failed, the route is off for this load: " + s.str());
		m_particlesFailed = true;
	}
}

// Ticket 4989 (AircraftDamageSmoke; research/05 extras-units.md 4989): the smoking units' instances in the trigger stream's
// extras particle scene, at their drawn figure: the first living figure's placement, turned, scaled and lifted as
// ApplyUnitXforms moves the unit's bones (an extra's flight); a unit a fight holds at its fight pose (FightGeometry::figure:
// the ground, the member's ZOffset and the flight's height). The record's scale is the member's Scale, as a trigger effect's
// (TriggerEmitter::effect). A unit not drawn in any wrap copy this frame (culled, fogged, not prepared) stops smoking; its
// particles die out. A refused start is said once (LOUD) and the extras' particles are off for the load (D118).
void UnitsHost::smokeFrame(double t)
{
	srveffects::SrvParticleScene* x = m_trig ? m_trig->extraParticles() : nullptr;
	const char* fx = m_extras ? m_extras->particleEffect() : nullptr;
	if(!x)
		return;
	struct Want
	{
		c5r::effects::M4 world;
		float scale = 1;
	};
	std::map<int64_t, Want> want;
	if(fx && !m_xParticlesFailed && !m_built.smoke.empty())
	{
		const std::set<int64_t> keys(m_built.smoke.begin(), m_built.smoke.end());
		srveffects::FightGeometry* geo = m_trig->geometry();
		static const int kCopyOrder[3] = {1, 0, 2};   // the middle copy first; every copy's plan is in base coordinates
		for(int c : kCopyOrder)
			for(const cu::UnitPlan& up : m_plans[c].units)
			{
				const int64_t key = UnitKeyOf(up.player, up.id);
				if(!keys.count(key) || want.count(key))
					continue;
				if(!up.status.ok() || up.placement.placed.empty())
				{
					++m_smokeNoFigure;
					continue;
				}
				const cu::FigurePlacement& f0 = up.placement.placed.front();
				float pos[3] = {f0.x, f0.y, f0.z};
				float yaw = f0.yaw, scale = 1;
				if(up.art)
				{
					uint32_t fig = 0;   // the member of figure f0.figure (members in order, each `count` figures)
					for(const cu::MemberArt& m : up.art->members)
					{
						const uint32_t n = m.count > 0 ? (uint32_t)m.count : 0u;
						if((uint32_t)f0.figure < fig + n)
						{
							if(std::isfinite(m.scale) && m.scale > 0)
								scale = m.scale;
							break;
						}
						fig += n;
					}
				}
				if(m_core.heldInFight(up.player, up.id))
				{
					float fp[3];
					if(!geo || !geo->figure(up.player, up.id, f0.figure, fp))
					{
						++m_smokeNoFigure;
						continue;
					}
					pos[0] = fp[0];
					pos[1] = fp[1];
					pos[2] = fp[2];
				}
				else
				{
					auto xi = m_built.xforms.find(key);
					if(xi != m_built.xforms.end())   // ApplyUnitXforms' map of the figure's origin
					{
						const UnitXform& xf = xi->second;
						double zs = 0;
						for(const cu::FigurePlacement& f : up.placement.placed)
							zs += f.z;
						const float P[3] = {up.placement.rootX, up.placement.rootY, (float)(zs / (double)up.placement.placed.size())};
						const float d = xf.heading ? xf.yaw - up.placement.yaw : 0.0f, s = xf.scale;
						const float cd = std::cos(d), sd = std::sin(d);
						const float vx = pos[0] - P[0], vy = pos[1] - P[1], vz = pos[2] - P[2];
						pos[0] = P[0] + s * (cd * vx - sd * vy);
						pos[1] = P[1] + s * (sd * vx + cd * vy);
						pos[2] = P[2] + s * vz + xf.lift;
						yaw += d;
					}
				}
				if(!std::isfinite(pos[0]) || !std::isfinite(pos[1]) || !std::isfinite(pos[2]) || !std::isfinite(yaw))
				{
					++m_smokeNoFigure;
					continue;
				}
				Want& wv = want[key];
				const float cy = std::cos(yaw), sy = std::sin(yaw);
				float* m = wv.world.m;   // row vectors: x, y, z axes, then the translation
				m[0] = cy, m[1] = sy, m[2] = 0, m[3] = 0;
				m[4] = -sy, m[5] = cy, m[6] = 0, m[7] = 0;
				m[8] = 0, m[9] = 0, m[10] = 1, m[11] = 0;
				m[12] = pos[0], m[13] = pos[1], m[14] = pos[2], m[15] = 1;
				wv.scale = scale;
			}
	}
	for(auto it = m_smoke.begin(); it != m_smoke.end();)   // no longer smoking or not drawn: the emission stops
	{
		if(want.count(it->first))
		{
			++it;
			continue;
		}
		x->stop(it->second.handle);
		++m_smokeStops;
		it = m_smoke.erase(it);
	}
	using R = c5r::effects::ParticleEffectSet::Result;
	for(const auto& wv : want)
	{
		auto it = m_smoke.find(wv.first);
		if(it != m_smoke.end())
		{
			x->move(it->second.handle, wv.second.world, c5r::effects::PlotSight::Visible);   // drawn, so seen
			++m_smokeMoves;
			continue;
		}
		c5r::effects::ParticleEffectStart s;
		s.handle = m_smokeNextHandle++;
		if(!s.handle)
			s.handle = m_smokeNextHandle++;
		s.effect = fx;
		s.world = wv.second.world;
		s.scale = wv.second.scale;
		s.lasting = true;   // emits until the unit stops smoking
		s.sight = c5r::effects::PlotSight::Visible;
		s.seed = (uint64_t)wv.first * 2654435761ull + s.handle;
		const R r = x->start(s);
		if(r == R::Started || r == R::Extended)
		{
			m_smoke[wv.first].handle = s.handle;
			++m_smokeStarts;
			continue;
		}
		++m_smokeRefused;
		say(std::string("LOUD: units: extras particles (4989): ") + fx + " not started (" +
		    (r == R::NoArt ? "no art" : r == R::Hidden ? "hidden" : "refused") + "): the extras' particles are off for this load");
		m_xParticlesFailed = true;
		for(auto& kv : m_smoke)
			x->stop(kv.second.handle);
		m_smoke.clear();
		break;
	}
	// the counters line: at most every 10 s, and only when the set of smoking units changed (a start, a stop, a refusal, a
	// unit with no figure): moves, draws and quads grow every frame while anything smokes and are printed, never a cause
	// (lead-0042 #36449 (1): a player option, no line every 10 s in play)
	const srveffects::ParticleSceneCounters& k = x->counters();
	// the signature: the event counters only (each only grows); with the set's size in it a stop (size -1, stops +1) summed to
	// the same value and its line never came (live look 2026-12-09)
	const uint64_t sum = m_smokeStarts + m_smokeStops + m_smokeRefused + m_smokeNoFigure;
	if(sum == m_smokeLineSum || (m_smokeLineMs >= 0 && t - m_smokeLineMs < 10000.0))
		return;
	m_smokeLineSum = sum;
	m_smokeLineMs = t;
	char b[400];
	snprintf(b, sizeof(b),
	         "units: extras particles (4989): smoking %zu, starts %llu, moves %llu, stops %llu, refused %llu, no figure %llu, "
	         "draws %llu, quads %llu, live %zu",
	         m_smoke.size(), (unsigned long long)m_smokeStarts, (unsigned long long)m_smokeMoves,
	         (unsigned long long)m_smokeStops, (unsigned long long)m_smokeRefused, (unsigned long long)m_smokeNoFigure,
	         (unsigned long long)k.draws, (unsigned long long)k.quads, x->set().instances().size());
	say(b);
}

void UnitsHost::drawExtraParticles(ID3D11DeviceContext* ctx, ID3D11RenderTargetView* rtv, ID3D11DepthStencilView* dsv,
                                   uint32_t w, uint32_t h, const UnitsCamera& cam, bool unitsFrame)
{
	srveffects::SrvParticleScene* x = m_trig ? m_trig->extraParticles() : nullptr;
	if(!x)
		return;
	if(m_opt.particles)   // the per-instance TEST ONLY lines only under the TEST ONLY key render_particles
		for(const std::string& l : x->takeTraceLines())
			say("units: extras particles (4989) TEST ONLY: " + l);
	else
		x->takeTraceLines();
	if(m_xParticlesFailed || x->set().instances().empty() || !m_dev || !unitsFrame)
		return;
	if(!m_xParticlesOpened)
	{
		std::string why;
		if(!x->open(m_env->exe, &why))
		{
			say("LOUD: units: extras particles (4989) not drawn, off for this load: " + why);
			m_xParticlesFailed = true;
			return;
		}
		m_xParticlesOpened = true;
	}
	x->setDevice(m_dev);
	srveffects::ParticleCamera pc;
	memcpy(pc.view, cam.view, sizeof(pc.view));
	memcpy(pc.proj, cam.proj, sizeof(pc.proj));
	pc.wrapPeriod = cam.wrapPeriod;
	ctx->HSSetShader(nullptr, nullptr, 0);
	ctx->DSSetShader(nullptr, nullptr, 0);
	ctx->GSSetShader(nullptr, nullptr, 0);
	const c5r::Status s = x->draw(ctx, rtv, dsv, w, h, pc);
	if(!s.ok())
	{
		say("LOUD: units: extras particles (4989) draw failed, off for this load: " + s.str());
		m_xParticlesFailed = true;
	}
}

void UnitsHost::drawReflection(ID3D11DeviceContext* ctx, ID3D11RenderTargetView* rtv, ID3D11DepthStencilView* dsv, uint32_t size,
                               const float* shadowMatrix1)
{
	m_owner.mayCall("UnitsHost::drawReflection");
	if(!m_frameBegun)
		return;
	if(!shadowMatrix1)
	{
		m_core.note(Status::kReflectionMatrixMissing, "sm1",
		            "render_units_passes=1 but the frame has no ShadowMatrix1 (no reflection camera given): no reflection pass, "
		            "the water's t4 holds no units this frame");
		return;
	}
	for(int c = 0; c < 3; ++c)
		if(m_planOk[c] && drawPass(ctx, c, cu::PassKind::Reflection, rtv, dsv, size, size, shadowMatrix1))
			m_reflectionDraws++;
}

// Ticket 4785 (unit-combat-server.md 9 and 13): the mask pass with the tapped ShadowMatrix0 moved by k W per wrap copy (as
// the reflection pass); no depth view (the EXE's mask draws have none)
bool UnitsHost::drawMask(ID3D11DeviceContext* ctx, ID3D11RenderTargetView* rtv, uint32_t w, uint32_t h, const float* shadowMatrix0)
{
	m_owner.mayCall("UnitsHost::drawMask");
	if(!m_frameBegun || !shadowMatrix0 || !rtv)
		return false;
	bool all = true;
	for(int c = 0; c < 3; ++c)
		if(m_planOk[c])
		{
			if(drawPass(ctx, c, cu::PassKind::ShadowMask, rtv, nullptr, w, h, shadowMatrix0))
				m_maskDraws++;
			else
				all = false;
		}
	return all;
}

void UnitsHost::drawScene(ID3D11DeviceContext* ctx, ID3D11RenderTargetView* rtv, ID3D11DepthStencilView* dsv, uint32_t w, uint32_t h,
                          const UnitsCamera& cam, const c5r::heightfield::HeightGrid* grid)
{
	m_owner.mayCall("UnitsHost::drawScene");
	if(!m_frameBegun)
		beginFrame(cam, grid);
	if(!m_frameBegun)
		return;
	m_frameBegun = false;   // the frame's plans are used once
	m_particleFrame = true;   // ticket 4790 stage 4 (W286): drawParticles, called next by the scene, draws on this frame
	const double d0 = srvrender::QpcToMs(srvrender::Qpc());
	for(int c = 0; c < 3; ++c)
		if(m_planOk[c] && drawPass(ctx, c, cu::PassKind::Scene, rtv, dsv, w, h, nullptr))
			m_passDraws++;
	m_lastFrameOk = m_frameOk;
	m_drawnFrames++;
	// issue 4468: a unit frame (beginFrame + the scene pass) over 250 ms is logged with its parts (the first 20, then counted)
	const double drawMs = srvrender::QpcToMs(srvrender::Qpc()) - d0;
	const double frameMs = m_beginMs[3] + drawMs;
	m_frameMsMax = (std::max)(m_frameMsMax, frameMs);
	// ticket 5298: the first drawn frame (the controller's first frame after a load) is logged with its parts at any length
	const bool slow = frameMs > 250.0;
	if((slow && ++m_slowFrames <= 20) || (!slow && m_drawnFrames == 1))
	{
		size_t listed = 0;
		for(const cu::UnitScene& sc : m_built.copies)
			listed += sc.units.size();
		// ticket 5298: the controller's pose module's clip cache so far (binds: clip files read and bound in prepare's pose step)
		const cu::ModulePose* pm = m_anim ? m_anim->poseModule() : nullptr;
		const cu::ClipCache::Stats cs = pm ? pm->cache().stats() : cu::ClipCache::Stats();
		char line[520];
		snprintf(line, sizeof(line),
		         "units: %s frame %lld (drawn frame %lld): %.1f ms = build and fog %.1f + the controller %.1f (%zu drawn, %zu not drawn) + "
		         "prepare %.1f (%zu listed, %zu art rows cached) + the scene pass %.1f%s; the pose module's clips so far: %zu bound in %.1f ms, "
		         "%zu hits (ticket 5298)",
		         slow ? "slow" : "first", (long long)m_cam.frameId, (long long)m_drawnFrames, frameMs, m_beginMs[0], m_beginMs[1], m_animDrawn, m_animQuiet, m_beginMs[2],
		         listed, m_draw ? m_draw->cachedRows() : (size_t)0, drawMs, slow && m_slowFrames == 20 ? " (the last such line; counted from now)" : "",
		         cs.binds, cs.bind_ms, cs.hits);
		say(line);
	}
	dump(m_cam.frameId, m_built);   // ticket 6050: every wrap copy's units
}

// server.exe's factory (HostStart with render_units=1, before the render thread's first drain): the scene, then the DLL
// side's unit writers on (decision 8; SrvFeed::SetUnitsEnabled, srv_feed.h), so that no unit event of the process is lost
std::unique_ptr<SceneUnits> MakeLive(const UnitsOptions& o)
{
	// issue 4755 (lead-0040's answer to queue #4007): the position source is the value ParseHostConfig read for
	// render_units_positions, the one SceneOpts also copies into SceneOptions::unitsPositions for the mode word's writer, so
	// the scene and the writer always agree (srv_render_host.cpp is not this ticket's file)
	UnitsOptions lo = o;
	lo.positionsExe = o.positionsExe || srvrender::RenderUnitsPositionsOption() == srvrender::SceneOptions::kUnitsPositionsExe;
	lo.openAsync = true;   // ticket 0704: the open and the first rows off the render thread
	{
		// ticket 0704, TEST ONLY: C5_RENDER_UNITS_OPEN_SYNC=1 opens on the render thread as before (the before arm of one build)
		char v[8] = {};
		if(GetEnvironmentVariableA("C5_RENDER_UNITS_OPEN_SYNC", v, sizeof(v)) && v[0] == '1')
		{
			lo.openAsync = false;
			srvrender::RNote("LOUD: units: TEST ENV C5_RENDER_UNITS_OPEN_SYNC=1: the drawing renderer opens on the render thread "
			                 "(ticket 0704's before arm)");
		}
	}
	std::unique_ptr<SceneUnits> u =
	    MakeSceneUnitsWith(lo, LiveFeedPort(), LiveEnvOpener(lo), [](const char* line) { srvrender::RNote("%s", line); }, ClockFn());
	if(lo.positionsExe)
		srvrender::RNote("units: position source exe (render_units_positions=exe): each unit's root at its newest EXE position record, "
		                 "move / arrive timed by the EXE's records (issue 4755)");
	// issue 4981: the unit extras (null without server/src/extras/units/: the scene as before); units are ours with ServerUnits = 1
	if(UnitsHostProbe* probe = dynamic_cast<UnitsHostProbe*>(u.get()))
		probe->attachExtras(MakeUnitsExtras(), SrvOptions(), SrvOptions().ServerUnits() == 1);
	SrvFeed::SetUnitsEnabled(true);
	return u;
}

struct Registrar
{
	Registrar() { RegisterSceneUnitsFactory(&MakeLive); }
} g_registrar;

}  // namespace

std::unique_ptr<SceneUnits> MakeSceneUnitsLive(const UnitsOptions& o) { return MakeLive(o); }   // issue 4755

EnvOpener LiveEnvOpener(const UnitsOptions& o)
{
	UnitsOptions opt = o;
	return [opt](const std::wstring& dbPath, Env& out, std::string& why) {
		c5r::gamefs::GameFiles::Options go;
		go.extraLooseRoots = opt.modsAuto ? srvrender::ModFolders() : opt.mods;
		const c5r::Status s = out.gf.open(opt.install, go);
		if(!s.ok())
		{
			why = "the install " + Utf8(opt.install) + ": " + s.str();
			return false;
		}
		if(!c5m::SqliteTables::available())
		{
			why = "winsqlite3.dll is not available";
			return false;
		}
		std::unique_ptr<c5m::SqliteTables> t(new c5m::SqliteTables());
		c5m::Error e;
		if(!t->open(Utf8(dbPath), &e))
		{
			why = "the database " + Utf8(dbPath) + ": " + e.what;
			return false;
		}
		out.db = std::move(t);
		const std::string path = Utf8(dbPath);
		out.dbAgain = [path](std::string& w) {   // ticket 5801
			std::unique_ptr<c5m::SqliteTables> again(new c5m::SqliteTables());
			c5m::Error ae;
			if(again->open(path, &ae))
				return std::unique_ptr<c5m::TableSource>(std::move(again));
			w = "the database " + path + ": " + ae.what;
			return std::unique_ptr<c5m::TableSource>();
		};
		out.exe = opt.exe;
		out.install = opt.install;
		return true;
	};
}

std::unique_ptr<SceneUnits> MakeSceneUnitsWith(const UnitsOptions& o, FeedPort& port, EnvOpener env, LogFn log, ClockFn clock)
{
	return std::unique_ptr<SceneUnits>(new UnitsHost(o, port, std::move(env), std::move(log), std::move(clock)));
}

}  // namespace srvunits
