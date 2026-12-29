// models_early_cases.h - models_test.cpp's cases of the early open of the model library (ticket 5948, srv_models_early.h;
// research/05-graphics-composition/fog-of-war.md 5.4). Included once by models_test.cpp, after its stand-ins.
// Written 2026-12-22 for this repository (GPL-3.0-or-later).
#pragma once

#include "landmarks/srv_model_tables.h"
#include "landmarks/srv_models_early.h"
#include <atomic>
#include <mutex>
#include <stdexcept>

// What the stand-in layers of these cases do and what they saw; the product's code makes them through the factory
struct EarlyScript
{
	double workMs = 0;             // one open's work, in steps of 5 ms with the layer's watch between them (the product: a file)
	ModelLayer::Tables tables = ModelLayer::kSame;
	bool differInside = false;     // tablesDiffer()'s answer
	int failFirst = 0;             // the first n opens fail
	bool throwFirst = false, dieFirst = false;
	std::atomic<int> opens{0}, ended{0}, stopped{0}, compares{0}, inside{0};
	std::atomic<int> prio0{99}, prio1{99};   // the worker's priority: the last seen before and after the load was given
	std::atomic<bool> loadGiven{false};
	std::mutex mx;
	std::vector<std::wstring> dbs;   // the database of each open
	static EarlyScript* cur;
};
EarlyScript* EarlyScript::cur = nullptr;

struct EarlyLayer : FakeLayer
{
	std::function<bool()> watch;
	size_t asked = 0;
	EarlyLayer() { keys = {Info(1, KeyFamily::CityBlock, KeySource::CitySet, false), Info(3, KeyFamily::Landmark, KeySource::LandmarkRow, false)}; }
	void setWatch(std::function<bool()> w) override { watch = std::move(w); }
	size_t tablesAsked() const override { return asked; }
	bool tablesDiffer(const std::wstring&, std::string& what) const override
	{
		EarlyScript::cur->inside++;
		what = "Buildings";
		return EarlyScript::cur->differInside;
	}
	Tables tablesAt(const std::wstring& db, std::string& what) override
	{
		EarlyScript::cur->compares++;
		CHECK(db == L"load.db");
		what = "Features";
		return EarlyScript::cur->tables;
	}
	c5r::Status open(const ModelsOptions&, const std::wstring& db) override
	{
		EarlyScript& s = *EarlyScript::cur;
		const int n = ++s.opens;
		{
			std::lock_guard<std::mutex> lk(s.mx);
			s.dbs.push_back(db);
		}
		if(n == 1 && s.dieFirst)
			ExitThread(0);
		if(n == 1 && s.throwFirst)
			throw std::runtime_error("thrown by the test");
		asked = 4;
		for(double t = 0; t < s.workMs; t += 5)
		{
			(s.loadGiven ? s.prio1 : s.prio0) = GetThreadPriority(GetCurrentThread());
			if(watch && watch())
			{
				s.stopped++;
				s.ended++;
				return c5r::Status::fail(c5r::Err::Io, "stopped");
			}
			const int64_t b = srvrender::Qpc();   // work, not sleep: the module measures the worker's progress by its cycles
			while(srvrender::QpcToMs(srvrender::Qpc() - b) < 5.0)
				YieldProcessor();
		}
		s.ended++;
		return n <= s.failFirst ? c5r::Status::fail(c5r::Err::NotFound, "refused by the test") : c5r::Status::Ok();
	}
};
static std::unique_ptr<ModelLayer> MakeEarlyLayer() { return std::unique_ptr<ModelLayer>(new EarlyLayer()); }

// A module as the server's start configures it, the layers made by the factory
struct EarlyRig
{
	EarlyScript s;
	ProductCompositor pc;
	VPShellMode block;
	std::unique_ptr<ModelsScene> m;
	explicit EarlyRig(bool on = true)
	{
		EarlyScript::cur = &s;
		RegisterModelLayerFactory(&MakeEarlyLayer);
		m = MakeModelsScene();
		ModelsOptions o;
		o.cities = o.landmarks = on;
		o.installMs = 3000;
		o.noFrameMs = 300;
		o.holdMs = 600;
		o.openStallMs = 5000;
		memset((void*)&block, 0, sizeof(block));
		m->configure(o);
		m->attachMode(&block);
		m->setDevice((ID3D11Device*)(uintptr_t)1);
	}
	~EarlyRig()
	{
		m.reset();
		RegisterModelLayerFactory(nullptr);
	}
	bool begin() { return EarlyOpenBegin(L"early.db", EarlyDbCheck()); }
	bool wait(const std::function<bool()>& f, double ms = 10000)
	{
		for(const int64_t q = srvrender::Qpc(); srvrender::QpcToMs(srvrender::Qpc() - q) < ms;)
		{
			if(f())
				return true;
			Sleep(1);
		}
		return f();
	}
	// the load: its database and frames until both classes are the server's; the time it took
	double load(double limitMs = 15000)
	{
		s.loadGiven = true;
		m->setExePid(pc.pid);
		m->setDatabase(L"load.db", 1);
		return LoopUntil(*m, pc, block, limitMs);
	}
	bool live()
	{
		std::string why;
		const bool bad = m->failed(why);
		if(bad)
			printf("  %s\n", why.c_str());
		return !bad && block.word == (VPMODE_CITIES | VPMODE_LANDMARKS);
	}
	bool dbsAre(const std::vector<std::wstring>& v)
	{
		std::lock_guard<std::mutex> lk(s.mx);
		return s.dbs == v;
	}
};

static void CaseEarlyBegunBeforeLoad()
{
	{
		EarlyRig r;
		CHECK(EarlyOpenWanted() && r.begin());
		CHECK(!EarlyOpenWanted() && !r.begin());   // once per server
		CHECK(r.wait([&] { return r.s.ended == 1; }));   // open, with no load and no poll of the module
		CHECK(r.dbsAre({L"early.db"}));
		SceneLoop(*r.m, nullptr, 20);   // the menu: nothing goes to the renderer before a load
		CHECK(!r.m->counters().layerOpen && r.block.word == 0);
		r.load();
		CHECK(r.live() && r.s.opens == 1 && r.s.compares == 1);   // same tables: no second open
		// a second load in the same server (another map): the same library, nothing opened or compared again
		r.m->onLoadBegin(srvrender::Qpc());
		CHECK(r.block.word == 0);
		r.m->setDatabase(L"load2.db", 2);
		LoopUntil(*r.m, r.pc, r.block, 10000);
		CHECK(r.live() && r.s.opens == 1 && r.s.compares == 1 && !EarlyOpenWanted() && !r.begin());
	}
	// both options off at the start: no early open
	{
		EarlyRig r(false);
		CHECK(!EarlyOpenWanted() && !r.begin() && r.s.opens == 0);
	}
}

static void CaseEarlyTablesChange()
{
	{   // another table differs: opened again, exactly once, from the load's database
		EarlyRig r;
		r.s.tables = ModelLayer::kOther;
		CHECK(r.begin() && r.wait([&] { return r.s.ended == 1; }));
		r.load();
		CHECK(r.live() && r.s.opens == 2 && r.s.compares == 1 && r.dbsAre({L"early.db", L"load.db"}));
	}
	{   // the feature ids alone: read again by the layer, no second open
		EarlyRig r;
		r.s.tables = ModelLayer::kRefreshed;
		CHECK(r.begin() && r.wait([&] { return r.s.ended == 1; }));
		r.load();
		CHECK(r.live() && r.s.opens == 1 && r.s.compares == 1);
	}
}

static void CaseEarlyStop()
{
	{   // the server ends during the open
		EarlyRig r;
		r.s.workMs = 20000;
		CHECK(r.begin() && r.wait([&] { return r.s.opens == 1; }));
		Sleep(50);
		const int64_t q = srvrender::Qpc();
		EarlyOpenStop();
		const double call = srvrender::QpcToMs(srvrender::Qpc() - q);
		CHECK(r.wait([&] { return r.s.ended == 1; }, 2000) && r.s.stopped == 1);
		printf("  the stop call %.2f ms, the open's end %.1f ms after it\n", call, srvrender::QpcToMs(srvrender::Qpc() - q));
		CHECK(call < 50);
	}
	{   // the module goes during the open: its destructor joins a worker that stops
		std::unique_ptr<EarlyRig> r(new EarlyRig());
		r->s.workMs = 20000;
		CHECK(r->begin() && r->wait([&] { return r->s.opens == 1; }));
		const int64_t q = srvrender::Qpc();
		r->m.reset();
		CHECK(srvrender::QpcToMs(srvrender::Qpc() - q) < 2000 && r->s.stopped == 1);
	}
	{   // a stop after a load took the open: not a failure of the module (that would end the server with exit 5)
		EarlyRig r;
		r.s.workMs = 400;
		CHECK(r.begin());
		r.s.loadGiven = true;
		r.m->setExePid(r.pc.pid);
		r.m->setDatabase(L"load.db", 1);
		SceneLoop(*r.m, &r.pc, 3);
		EarlyOpenStop();
		LoopUntil(*r.m, r.pc, r.block, 10000);
		CHECK(r.live() && r.s.stopped == 0);
	}
}

static void CaseEarlyLoadMeanwhile()
{
	double fresh = 0;
	{   // today's way, for the comparison: no early open
		EarlyRig r;
		r.s.workMs = 1500;
		fresh = r.load();
		CHECK(r.live() && r.s.opens == 1 && r.dbsAre({L"load.db"}));
	}
	double same = 0, differs = 0;
	{   // the load comes when the open has just begun: it takes that one over, at normal priority
		EarlyRig r;
		r.s.workMs = 1500;
		CHECK(r.begin() && r.wait([&] { return r.s.prio0 == THREAD_PRIORITY_BELOW_NORMAL; }));
		same = r.load();
		CHECK(r.live() && r.s.opens == 1 && r.s.compares == 1 && r.s.inside == 1);
		CHECK(r.s.prio1 == THREAD_PRIORITY_NORMAL);
	}
	{   // and its tables differ: seen inside the open, which ends there; the load does not wait for the rest of it
		EarlyRig r;
		r.s.workMs = 1500;
		r.s.differInside = true;
		CHECK(r.begin() && r.wait([&] { return r.s.prio0 == THREAD_PRIORITY_BELOW_NORMAL; }));
		differs = r.load();
		CHECK(r.live() && r.s.opens == 2 && r.s.stopped == 1 && r.s.compares == 0 && r.dbsAre({L"early.db", L"load.db"}));
	}
	printf("  from the load to both bits: fresh open %.0f ms, taken over %.0f ms, other tables %.0f ms\n", fresh, same, differs);
	CHECK(same <= fresh + 300 && differs <= fresh + 300);   // 300 ms: the identity set's publishing step is 500 ms wide at most
}

static void CaseEarlyFailures()
{
	{   // the early open fails: the load opens as before
		EarlyRig r;
		r.s.failFirst = 1;
		CHECK(r.begin() && r.wait([&] { return r.s.ended == 1; }));
		SceneLoop(*r.m, nullptr, 5);
		std::string why;
		CHECK(!r.m->failed(why));   // no fault of the module in the menu
		r.load();
		CHECK(r.live() && r.s.opens == 2 && r.s.compares == 0 && r.dbsAre({L"early.db", L"load.db"}));
	}
	{   // it fails, and so does the load's: the module's own failure, as before
		EarlyRig r;
		r.s.failFirst = 2;
		CHECK(r.begin() && r.wait([&] { return r.s.ended == 1; }));
		r.load(5000);
		std::string why;
		CHECK(r.m->failed(why) && why.find("cannot open") != std::string::npos && why.find("refused by the test") != std::string::npos && r.s.opens == 2);
	}
	{   // an exception
		EarlyRig r;
		r.s.throwFirst = true;
		CHECK(r.begin());
		r.wait([&] { return r.s.opens == 1; });
		r.load();
		CHECK(r.live() && r.s.opens == 2);
	}
	{   // a worker that is gone without a result
		EarlyRig r;
		r.s.dieFirst = true;
		CHECK(r.begin() && r.wait([&] { return r.s.opens == 1; }));
		Sleep(200);
		r.load();
		CHECK(r.live() && r.s.opens == 2);
	}
	{   // the database copy is not whole: not opened from it
		EarlyRig r;
		std::atomic<int> checks{0};
		CHECK(EarlyOpenBegin(L"early.db", [&](const std::wstring& p, std::string& why) {
			checks++;
			why = "quick_check: a page is missing";
			return p != L"early.db";
		}));
		CHECK(r.wait([&] { return checks == 1; }));
		r.load();
		CHECK(r.live() && r.s.opens == 1 && r.dbsAre({L"load.db"}));
		r.m.reset();
	}
	{   // the check of the copy throws: the same, and the process lives
		EarlyRig r;
		std::atomic<int> checks{0};
		CHECK(EarlyOpenBegin(L"early.db", [&](const std::wstring&, std::string&) -> bool {
			checks++;
			throw std::runtime_error("thrown by the test");
		}));
		CHECK(r.wait([&] { return checks == 1; }));
		r.load();
		CHECK(r.live() && r.s.opens == 1 && r.dbsAre({L"load.db"}));
		r.m.reset();
	}
	{   // the diagnostic switch
		SetEnvironmentVariableA("C5_RENDER_MODELS_EARLY_OPEN", "0");
		EarlyRig r;
		CHECK(!EarlyOpenWanted() && !r.begin());
		SetEnvironmentVariableA("C5_RENDER_MODELS_EARLY_OPEN", nullptr);
		CHECK(EarlyOpenWanted());
	}
}

// The takeover at every moment around the worker's end, with polls without a pause: an early open that ends well, and one that
// fails, just while the load's first polls run
static void CaseEarlyTakeover()
{
	int during = 0, after = 0;
	for(int i = 0; i < 120; ++i)
	{
		EarlyRig r;
		r.s.workMs = 5;
		r.s.failFirst = i & 1;
		CHECK(r.begin());
		while(!r.s.opens)
			YieldProcessor();
		const int64_t q = srvrender::Qpc();   // 0 to 9 ms into an open of 5
		while(srvrender::QpcToMs(srvrender::Qpc() - q) < (i / 2 % 30) * 0.3)
			YieldProcessor();
		(r.s.ended ? after : during)++;
		r.m->setDatabase(L"load.db", 1);
		std::string why;
		const int64_t w = srvrender::Qpc();
		while(!r.m->counters().layerOpen && !r.m->failed(why) && srvrender::QpcToMs(srvrender::Qpc() - w) < 5000)
			r.m->poll(srvrender::Qpc());
		CHECK(!r.m->failed(why) && r.m->counters().layerOpen);
		CHECK(r.s.opens == 1 + (i & 1) && r.s.compares == 1 - (i & 1));
		if(!why.empty())
			printf("  %d: %s\n", i, why.c_str());
	}
	printf("  the load came while the open ran %d times, after it %d times\n", during, after);
	CHECK(during > 0 && after > 0);
}

static void CaseEarlyRecordedTables()
{
	c5m::TsvTables a, same, ids, order, value, null, missing;
	c5m::Error e;
	const char* const eras = "Type\tLook\nERA_A\tx\nERA_B\t\\N\n";
	const char* const feat = "ID\tType\n0\tFEATURE_ICE\n1\tFEATURE_JUNGLE\n";
	CHECK(a.add("Eras", eras, &e) && a.add("Features", feat, &e));
	CHECK(same.add("Eras", eras, &e) && same.add("Features", feat, &e) && same.add("Other", "X\n1\n", &e));
	CHECK(ids.add("Eras", eras, &e) && ids.add("Features", "ID\tType\n0\tFEATURE_ICE\n2\tFEATURE_JUNGLE\n", &e));
	CHECK(order.add("Eras", "Type\tLook\nERA_B\t\\N\nERA_A\tx\n", &e) && order.add("Features", feat, &e));
	CHECK(value.add("Eras", "Type\tLook\nERA_A\tx\nERA_B\ty\n", &e) && value.add("Features", feat, &e));
	CHECK(null.add("Eras", "Type\tLook\nERA_A\tx\nERA_B\t\n", &e) && null.add("Features", feat, &e));   // "" is not NULL
	CHECK(missing.add("Eras", eras, &e));
	RecordedTables r;
	std::vector<c5m::DbRow> rows, plain;
	CHECK(!r.rows("Eras", {"Type"}, rows, &e));   // bound to nothing
	r.bind(&a);
	CHECK(r.rows("Eras", {"Type", "Look"}, rows, &e) && a.rows("Eras", {"Type", "Look"}, plain, &e) && rows.size() == 2 && plain.size() == 2 &&
	      rows[0][0].text == plain[0][0].text && rows[1][1].null);
	CHECK(r.rows("Features", {"ID", "Type"}, rows, &e) && r.queries().size() == 2);
	CHECK(r.differing(same).empty() && r.differing(a).empty());
	const auto names = [&](c5m::TableSource& t) { return RecordedTables::names(r.differing(t)); };
	CHECK(names(ids) == "Features" && names(order) == "Eras" && names(value) == "Eras" && names(null) == "Eras" && names(missing) == "Features");
	// a query that failed is a dependency too: the table appearing is a difference
	CHECK(!r.rows("Other", {"X"}, rows, &e) && names(same) == "Other" && r.differing(a).empty());
	r.bind(&a);
	CHECK(r.queries().empty());
}
