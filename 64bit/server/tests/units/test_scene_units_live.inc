// test_scene_units_live.inc - ticket 5730 (research/06-tooling-and-workflows/live-options.md 6.4): the unit scene parked while
// ServerUnits is 0 and opened again in the running game (SceneUnits::park, unpark, skipScene). The hand-over between the EXE
// and the server is tested without the module (test_units_mode.cpp, the live_* cases). Included by test_scene_units.cpp.
// Written 2026-12-18 for this repository (GPL-3.0-or-later).

struct LiveView
{
	Target t;
	c5r::heightfield::HeightGrid g;
	UnitsCamera cam;
	LiveView() : g(Grid())
	{
		float cx = 0, cy = 0;
		(void)cu::plotCentre(g, 2, 2, cx, cy);
		cam = LookAt(cx, cy);
	}
	size_t draw(Host& h, double tMs)
	{
		h.t = tMs;
		cam.frameId++;
		t.clear();
		h.u->drawScene(g_ctx, t.rtv, t.dsv, t.w, t.h, cam, &g);
		return t.covered();
	}
};

bool SameFigures(const BuiltFrame& a, const BuiltFrame& b, int id)
{
	const cu::UnitInput *ua = UnitOf(a, id), *ub = UnitOf(b, id);
	if(!ua || !ub || ua->facing != ub->facing || ua->figures.size() != ub->figures.size() || ua->figures.empty())
		return false;
	for(size_t i = 0; i < ua->figures.size(); ++i)
		if(ua->figures[i].figure != ub->figures[i].figure || ua->figures[i].clip != ub->figures[i].clip || ua->figures[i].t != ub->figures[i].t)
			return false;
	return true;
}

// A start with ServerUnits = 0: the parked host takes the table and the seeds and opens nothing; switched on it draws what a
// host that was on from the start draws
bool CaseLiveStartParked()
{
	Host a(TestEnv(false)), b(TestEnv(false));
	b.u->park();
	b.u->park();   // twice: once
	const size_t started = LogCount("pre-check started on a worker thread");
	b.u->poll();
	b.u->poll();
	EXPECT(LogCount("pre-check started on a worker thread") == started && !b.probe->precheckRunning() && !b.probe->precheckPassed());
	EXPECT(LogCount("units: parked (ServerUnits = 0)") == 1);
	a.u->poll();
	a.probe->waitPrecheck();
	EXPECT(a.probe->precheckPassed());
	a.u->setDevice(g_dev);
	b.u->setDevice(g_dev);
	FeedWarrior(a);
	FeedWarrior(b);
	EXPECT(!b.u->ready() && b.u->fightsHeld() == 0);
	char line[4096];
	b.u->secondLine(line, sizeof(line));
	EXPECT(strstr(line, "units parked 1s: table=1 ") != nullptr && strstr(line, " batches=1 events=1 ") != nullptr);
	// switched on: the database is checked first, as at a load
	b.u->unpark(UnitsOptions());
	EXPECT(!b.u->ready() && LogCount("units: switched on in the running game: the database is checked first") == 1);
	b.u->poll();
	b.probe->waitPrecheck();
	EXPECT(b.probe->precheckPassed() && LogCount("pre-check started on a worker thread") == started + 2);
	LiveView va, vb;
	const size_t ca = va.draw(a, 1000), cb = vb.draw(b, 1000);
	EXPECT(ca > 50 && ca == cb && b.u->ready());
	uint32_t sa = 0, sb = 1;   // after a frame: a creation waits for its group's end before it has a seed (srv_units_seed.h Advance)
	EXPECT(a.probe->core().seedOf(0, 1001, sa) && b.probe->core().seedOf(0, 1001, sb) && sa == sb);
	EXPECT(SameFigures(a.probe->lastBuilt(), b.probe->lastBuilt(), 1001));
	b.u->secondLine(line, sizeof(line));
	EXPECT(strstr(line, "units 1s") != nullptr && strstr(line, "parked") == nullptr);
	b.u->totalsLine(line, sizeof(line));
	EXPECT(LogCount("units parked totals: table=1 ") == 1);   // a line of its own
	a.u->totalsLine(line, sizeof(line));
	EXPECT(LogCount("units parked totals:") == 1);            // none for a host that was never parked
	return true;
}

// Off and on again: the controller and the drawing renderer go, the feed is followed, the pre-check is not run again
bool CaseLiveParkAgain()
{
	Host h(TestEnv(false));
	h.u->poll();
	h.probe->waitPrecheck();
	EXPECT(h.probe->precheckPassed());
	h.u->setDevice(g_dev);
	FeedWarrior(h);
	LiveView v;
	EXPECT(v.draw(h, 1000) > 50 && h.u->ready() && h.probe->animRunner());
	const size_t started = LogCount("pre-check started on a worker thread"), loud = LogCount("LOUD");
	h.u->park();
	EXPECT(!h.u->ready() && !h.probe->animRunner() && h.probe->precheckPassed());
	// a second warrior comes while the game draws the units
	h.port.units.push_back(Rec(0, 1002, 7, 23, 2, cu::kFlagVisible, 0, 100, 2));
	h.u->feed(BatchOf({Ev(2, SrvFeed::kUnitCreated, 0, 1002, 7, 0, 23)}));
	h.u->poll();
	for(int round = 1; round <= 2; ++round)
	{
		h.u->unpark(UnitsOptions());
		EXPECT(LogCount("the database of before, checked already") == (size_t)round && !h.u->ready());
		h.u->poll();
		for(int k = 0; k < 4000 && !h.probe->animRunner(); ++k)   // ticket 5801: the controller's tables are read on the live worker
		{
			Sleep(5);
			h.u->poll();
		}
		EXPECT(h.probe->animRunner() && !h.u->ready());
		EXPECT(LogCount("pre-check started on a worker thread") == started && h.probe->precheckPassed());
		// the opening: frames are begun and not drawn, which is enough to be ready
		const uint64_t passes = h.probe->passDraws();
		for(int k = 0; k < 200 && !h.u->ready(); ++k)
		{
			h.t += 20;
			v.cam.frameId++;
			h.u->beginFrame(v.cam, &v.g);
			h.u->skipScene();
			if(!h.u->ready())
				Sleep(20);   // the drawing renderer opens on its worker
		}
		EXPECT(h.u->ready() && h.probe->passDraws() == passes);
		EXPECT(v.draw(h, h.t + 20) > 50 && UnitOf(h.probe->lastBuilt(), 1001) && UnitOf(h.probe->lastBuilt(), 1002));
		EXPECT(h.probe->passDraws() == passes + 1);
		EXPECT(h.probe->core().counters().byStatus[(int)Status::kAnimFailed] == 0);
		h.u->park();
	}
	std::string why;
	EXPECT(!h.u->failed(why) && LogCount("LOUD") == loud);
	return true;
}

// Off while the pre-check runs, on again before and after its end; a parked host goes with its pre-check running
bool CaseLiveParkPrecheck()
{
	for(int polls = 0; polls < 2; ++polls)
	{
		const size_t started = LogCount("pre-check started on a worker thread");
		Host h(TestEnv(false));
		h.u->setDevice(g_dev);
		h.u->poll();
		h.u->park();
		FeedWarrior(h);
		if(polls)
			for(int k = 0; k < 20; ++k)
			{
				h.u->poll();
				Sleep(5);
			}
		EXPECT(!h.probe->precheckPassed());   // its end is taken at the switch on only
		h.u->unpark(UnitsOptions());
		EXPECT(LogCount("the database of before, its pre-check still runs") == (size_t)polls + 1);
		h.probe->waitPrecheck();
		EXPECT(h.probe->precheckPassed() && LogCount("pre-check started on a worker thread") == started + 1);
		LiveView v;
		EXPECT(v.draw(h, 1000) > 50 && h.u->ready());
	}
	Host gone(TestEnv(false));
	gone.u->poll();
	gone.u->park();
	return true;
}

// With the EXE's positions (the bridge marks only frames in which a unit moved): a mark after the switch on makes the server
// ready at once; without one, 2 s and 30 of the game's frames, both
bool OpenWaiting(Host& h, LiveView& v)   // switched on, everything ready but the positions, one frame begun
{
	h.u->park();
	FeedWarrior(h);
	UnitsOptions o;
	o.positionsExe = true;
	h.u->unpark(o);
	h.u->poll();
	h.probe->waitPrecheck();
	EXPECT(h.probe->precheckPassed());
	h.u->setDevice(g_dev);
	EXPECT(v.draw(h, 1000) > 50 && !h.u->ready());
	return true;
}

bool CaseLiveWaitsForPositions()
{
	const size_t still = LogCount("positions: no unit moved in "), marked = LogCount("positions: first position mark after ");
	char line[4096];
	{   // a unit walks: ready at its first mark
		Host h(TestEnv(false));
		LiveView v;
		if(!OpenWaiting(h, v))
			return false;
		h.u->secondLine(line, sizeof(line));
		EXPECT(strstr(line, " position_wait_frames=1") != nullptr);
		h.u->feed(BatchOf({Mark(2, 1, 0)}));
		EXPECT(v.draw(h, 1033) > 50 && h.u->ready());
		h.u->secondLine(line, sizeof(line));
		EXPECT(strstr(line, "position_wait_frames") == nullptr);
		EXPECT(LogCount("positions: first position mark after 33 ms, 2 frames") == marked + 1 && LogCount("positions: no unit moved in ") == still);
	}
	{   // the mark late, then one in every frame
		Host h(TestEnv(false));
		LiveView v;
		if(!OpenWaiting(h, v))
			return false;
		for(int k = 1; k <= 20; ++k)
			EXPECT(v.draw(h, 1000 + 33 * k) > 50 && !h.u->ready());
		for(uint32_t k = 21; k <= 80; ++k)
		{
			h.u->feed(BatchOf({Pos(2 * k, 0, 1001, 10.0f + k, 20.0f, 3.0f), Mark(2 * k + 1, (int)k, 1)}));
			v.draw(h, 1000 + 33 * k);
			EXPECT(h.u->ready());
		}
		EXPECT(LogCount("positions: first position mark after ") == marked + 2 && LogCount("positions: no unit moved in ") == still);
	}
	{   // nothing moves: 2 s at 60 frames a second, then the game's units where the records have them
		Host h(TestEnv(false));
		LiveView v;
		if(!OpenWaiting(h, v))
			return false;
		for(int k = 1; k < 120; ++k)
		{
			v.draw(h, 1000 + 2000.0 * k / 120);
			EXPECT(!h.u->ready());
		}
		EXPECT(v.draw(h, 3000) > 50 && h.u->ready() && UnitOf(h.probe->lastBuilt(), 1001));
		EXPECT(LogCount("positions: no unit moved in 2000 ms, 121 frames") == still + 1);
		// a second switch waits again
		h.u->park();
		UnitsOptions o;
		o.positionsExe = true;
		h.u->unpark(o);
		for(int k = 0; k < 200 && LogCount("positions: no unit moved in ") == still + 1; ++k)
		{
			h.u->poll();
			v.draw(h, h.t + 20);
			if(k < 100)
				EXPECT(!h.u->ready());
			Sleep(5);   // the drawing renderer opens on its worker
		}
		EXPECT(LogCount("positions: no unit moved in 2000 ms, 101 frames") == 1 && LogCount("positions: no unit moved in ") == still + 2);
	}
	{   // a standstill of the game: the time alone does not end it, nor the same frame begun again
		Host h(TestEnv(false));
		LiveView v;
		if(!OpenWaiting(h, v))
			return false;
		for(int k = 1; k < 29; ++k)
		{
			v.draw(h, 1000 + 700.0 * k);
			EXPECT(!h.u->ready());
		}
		v.cam.frameId--;
		v.draw(h, 1000 + 700.0 * 29);
		EXPECT(!h.u->ready());
		EXPECT(v.draw(h, 1000 + 700.0 * 30) > 50 && h.u->ready());
		EXPECT(LogCount("positions: no unit moved in ") == still + 3 && LogCount("ms, 30 frames") >= 1);
	}
	return true;
}

// ---- ticket 5731 (live-options.md 6.6): ServerCombat switched in the running game, on the product's path (AnimFeed,
// FightClock, AnimRunner, TriggerStream with its section), the test in the shell's place: it answers route S's question
struct ShellSide
{
	HANDLE map = nullptr;
	void* p = nullptr;
	~ShellSide()
	{
		if(p)
			UnmapViewOfFile(p);
		if(map)
			CloseHandle(map);
	}
	bool open(const std::wstring& base)
	{
		map = OpenFileMappingW(FILE_MAP_ALL_ACCESS, FALSE, (base + VPTRIG_SECTION_SUFFIX).c_str());
		p = map ? MapViewOfFile(map, FILE_MAP_ALL_ACCESS, 0, 0, VPTRIG_SECTION_BYTES) : nullptr;
		return p != nullptr;
	}
	const VPTrigServer* s() const { return VPTRIG_SERVER(p); }
	uint64_t records() const { return (uint64_t)VPTrigLoad64(&s()->writeSeq); }
	uint32_t taken() const { return s()->routeSTaken; }
	void arm() { VPTrigPublishRouteS(p, s()->generation, VPTRIG_ROUTES_ARMED, 0x707u, 1u); }
};

struct CombatGame
{
	EnvOpener env = TestEnvCombat();   // ticket 5801: a case may watch it
	std::wstring base = L"c5_5731_" + std::to_wstring(GetCurrentProcessId());
	std::unique_ptr<Host> h;
	LiveView v;
	ShellSide shell;
	uint32_t seq = 3;
	int damage = 0, mover = 22;   // the defender's damage; the attacker's plot
	ca::CombatArtTables loaded;

	bool open(bool exe)
	{
		UnitsOptions o;
		o.positionsExe = exe;
		o.install = c5r::gamefs::fromUtf8(g_game);
		h.reset(new Host(env, o));
		h->port.players = {Player(0, 3, 5, 0), Player(1, 3, 5, 0)};
		h->u->poll();
		h->probe->waitPrecheck();
		units();
		h->u->feed(BatchOf({Ev(1, SrvFeed::kUnitCreated, 0, 1001, 7, 0, mover), Ev(2, SrvFeed::kUnitCreated, 1, 2001, 7, 0, 23)}));
		h->u->setDevice(g_dev);
		draw(3);
		if(!h->probe->precheckPassed() || !h->probe->animRunner())
			return false;
		loaded = h->probe->animRunner()->combatTables();
		return !loaded.empty();
	}
	void units()
	{
		h->port.units = {Rec(0, 1001, 7, mover, 1, cu::kFlagVisible, 0, 100, (int)seq), Rec(1, 2001, 7, 23, 4, cu::kFlagVisible, damage, 100, (int)seq)};
	}
	void draw(int n = 1)
	{
		for(int k = 0; k < n; ++k)
			v.draw(*h, h->t + 1000.0 / 30.0);
	}
	void fight()
	{
		damage += 10;
		units();
		SrvFeed::Batch b = BatchOf({});
		AddCombat(b, seq, 0, 1001, 1, 2001, (uint16_t)(kFightFlags & ~SrvFeed::kCombatAttackerAdvances), 4600 + seq, 0, damage);
		b.events.push_back(Ev(seq + 1, SrvFeed::kUnitSetDamage, 1, 2001, damage, 0));
		seq += 2;
		h->u->feed(b);
	}
	bool untilFree()   // the fights held now, to their end
	{
		for(int k = 0; k < 30 * 40 && h->u->fightsHeld(); ++k)
			draw();
		return h->u->fightsHeld() == 0;
	}
	// on: the stream opens; the tap writes into the fights' tables at every fight, as the effects' projectile speeds do
	// (srv_trigger_stream.cpp): a row of its own, so that the case needs no ranged art
	bool on()
	{
		h->u->setTriggers(base);
		for(int k = 0; k < 12000 && !h->probe->triggerStream(); ++k)   // ticket 5801: its data is read on the live worker
		{
			Sleep(5);
			h->u->poll();
		}
		srveffects::TriggerStream* ts = h->probe->triggerStream();
		if(!ts || !ts->tap() || !h->u->triggersWait())
			return false;
		const auto art = ts->tap()->onFightArt;
		ts->tap()->onFightArt = [art](const Fight& f, ca::Controller& c, ca::ArtSource& a, ca::CombatArtTables& t) {
			if(art)
				art(f, c, a, t);
			t["TICKET_5731"].weapons.resize(1);
		};
		return shell.p || shell.open(base);
	}
	bool off()
	{
		h->u->setTriggers(std::wstring());
		return !h->probe->triggerStream() && !h->u->triggersWait() && shell.s()->magic == 0;
	}
	bool tablesWritten() const { return h->probe->animRunner()->combatTables().count("TICKET_5731") != 0; }
	bool tablesLoaded() const
	{
		const ca::CombatArtTables& now = h->probe->animRunner()->combatTables();
		if(now.size() != loaded.size())
			return false;
		for(const auto& r : loaded)
		{
			const auto it = now.find(r.first);
			if(it == now.end() || it->second.weapons.size() != r.second.weapons.size())
				return false;
			for(size_t i = 0; i < r.second.weapons.size(); ++i)
				if(it->second.weapons[i].speed != r.second.weapons[i].speed)
					return false;
		}
		return true;
	}
	// The question stays undecided and no record is written while a fight from before is held, although the shell has
	// answered; taken in the first frame after it
	bool takenAfterTheFight()
	{
		const uint64_t none = shell.records();
		bool early = h->u->fightsHeld() == 0;
		for(int k = 0; k < 30 * 40 && h->u->fightsHeld(); ++k)
		{
			draw();
			early = early || (h->u->fightsHeld() && shell.taken() != VPTRIG_TAKEN_UNDECIDED) || shell.records() != none;
		}
		draw(2);
		return !early && shell.taken() == VPTRIG_TAKEN_YES && !h->u->triggersWait();
	}
	// The next fight: its records come, its start names the tap
	bool recorded()
	{
		const uint64_t before = shell.records();
		fight();
		draw(3);
		return untilFree() && shell.records() > before && shell.taken() == VPTRIG_TAKEN_YES && tablesWritten();
	}
};

// Off and on twice: a fight that runs across the switch on, then one fed just before the first begin, has no record and is
// not taken for NO ANSWER; the next one is recorded; after an off the fights' tables are the database's again
bool CaseLiveCombat()
{
	CombatGame g;
	EXPECT(g.open(false));
	EXPECT(!g.h->probe->triggerStream() && !g.h->u->triggersWait());
	for(int round = 0; round < 2; ++round)
	{
		if(round == 0)
		{
			g.fight();   // runs across the switch
			g.draw(5);
			EXPECT(g.h->u->fightsHeld() > 0);
			EXPECT(g.on());
			g.draw(5);   // the shell has not answered yet
			EXPECT(g.shell.taken() == VPTRIG_TAKEN_UNDECIDED);
			g.shell.arm();
		}
		else
		{
			EXPECT(g.on());
			g.shell.arm();
			g.fight();   // fed, not begun: no frame has closed its batch
			EXPECT(g.h->u->fightsHeld() > 0);
		}
		EXPECT(g.takenAfterTheFight());
		EXPECT(g.tablesLoaded());   // the fight from before never reached the tap
		EXPECT(g.recorded());
		EXPECT(g.off() && g.tablesLoaded());
		g.fight();   // with the option off: no stream, no record
		g.draw(3);
		EXPECT(g.untilFree() && g.tablesLoaded());
	}
	EXPECT(LogCount("units: live: route S is on from this frame") == 2);
	std::string why;
	EXPECT(!g.h->u->failed(why));
	return true;
}

// Mode exe: a combat that waits behind its unit's open walk (ticket 5066) is not in the fight clock and counts all the same
bool CaseLiveCombatWalk()
{
	CombatGame g;
	EXPECT(g.open(true));
	float ax = 0, ay = 0, bx = 0, by = 0;
	EXPECT(cu::plotCentre(g.v.g, 2, 2, ax, ay).ok() && cu::plotCentre(g.v.g, 2, 3, bx, by).ok());
	auto pos = [&](float a, bool arrival) {
		g.h->u->feed(BatchOf({Mark(g.seq, (int)g.v.cam.frameId, 1), Pos(g.seq + 1, 0, 1001, ax + (bx - ax) * a, ay + (by - ay) * a, 0, arrival)}));
		g.seq += 2;
	};
	pos(0, false);
	g.draw(2);
	g.mover = 32;
	g.units();
	SrvFeed::Batch b = BatchOf({});
	AddMove(b, g.seq++, 0, 1001, {32});
	g.h->u->feed(b);
	for(int k = 1; k <= 5; ++k)
	{
		pos(0.1f * (float)k, false);
		g.draw();
	}
	g.fight();
	g.draw();   // its batch has closed: it waits behind the walk
	EXPECT(g.h->u->fightsHeld() > 0);
	EXPECT(g.on());
	g.shell.arm();
	for(int k = 6; k <= 9; ++k)
	{
		pos(0.1f * (float)k, false);
		g.draw();
		EXPECT(g.h->u->fightsHeld() > 0 && g.shell.taken() == VPTRIG_TAKEN_UNDECIDED);
	}
	pos(1, true);
	EXPECT(g.takenAfterTheFight());
	EXPECT(g.recorded());
	EXPECT(g.off() && g.tablesLoaded());
	return true;
}

// ---- ticket 5801 (live-options.md 6.16): what a switch reads is read off the render thread. A stand-in environment: every
// open and every query notes its thread, a query may be slow or fail. The cases use nothing 5801 added, so the first three
// run on the code before it and fail there.
struct ReadWatch
{
	const DWORD render = GetCurrentThreadId();
	std::atomic<int> opensHere{0}, opensThere{0}, rowsHere{0}, rowsThere{0};   // here: on the render thread
	std::atomic<int> slowMs{0};      // every query
	std::atomic<int> slowOpenMs{0};  // every open, as the install's index on a slow disk
	std::atomic<bool> fail{false};   // every open
	void clear() { opensHere = opensThere = rowsHere = rowsThere = 0; }
	// the bases of the live worker (its thread: the first that opens off the render thread), numbered from 1
	std::atomic<DWORD> worker{0};
	std::atomic<int> bases{0}, inOpen{0};
	std::mutex m;
	std::set<int> alive;        // their databases not yet freed
	size_t aliveMax = 0;
	std::set<int> aliveNow()
	{
		std::lock_guard<std::mutex> l(m);
		return alive;
	}
};

class WatchedTables : public c5m::TableSource
{
public:
	WatchedTables(std::unique_ptr<c5m::TableSource> t, std::shared_ptr<ReadWatch> w, int base) : t_(std::move(t)), w_(std::move(w)), base_(base)
	{
		if(!base_)
			return;
		std::lock_guard<std::mutex> l(w_->m);
		w_->alive.insert(base_);
		w_->aliveMax = (std::max)(w_->aliveMax, w_->alive.size());
	}
	~WatchedTables() override
	{
		if(!base_)
			return;
		std::lock_guard<std::mutex> l(w_->m);
		w_->alive.erase(base_);
	}
	bool rows(const std::string& table, const std::vector<std::string>& columns, std::vector<c5m::DbRow>& out, c5m::Error* err) override
	{
		(GetCurrentThreadId() == w_->render ? w_->rowsHere : w_->rowsThere)++;
		if(w_->slowMs)
			Sleep((DWORD)w_->slowMs);
		return t_->rows(table, columns, out, err);
	}

private:
	std::unique_ptr<c5m::TableSource> t_;
	std::shared_ptr<ReadWatch> w_;
	const int base_;   // 0: not the live worker's
};

EnvOpener Watched(EnvOpener inner, std::shared_ptr<ReadWatch> w)
{
	return [=](const std::wstring& db, Env& out, std::string& why) {
		const int slow = w->slowOpenMs;   // before the counts: a case changes it for the next open once this one is counted
		const DWORD me = GetCurrentThreadId();
		(me == w->render ? w->opensHere : w->opensThere)++;
		DWORD none = 0;
		const bool live = me != w->render && (w->worker.compare_exchange_strong(none, me) || none == me);
		w->inOpen++;
		const int base = live ? ++w->bases : 0;
		struct Out
		{
			ReadWatch* w;
			~Out() { w->inOpen--; }
		} leave{w.get()};
		if(w->fail)
		{
			why = "test: the database is locked";
			return false;
		}
		if(slow)
			Sleep((DWORD)slow);
		if(!inner(db, out, why))
			return false;
		out.db.reset(new WatchedTables(std::move(out.db), w, base));
		return true;
	};
}

// The longest step of the render thread, for the cases that say "no frame waits"
struct Longest
{
	double ms = 0;
	template <class F> void step(F f)
	{
		const int64_t t = srvrender::Qpc();
		f();
		ms = (std::max)(ms, srvrender::QpcToMs(srvrender::Qpc() - t));
	}
};

const int kSlowQueryMs = 250;     // the stream asks more than ten: over 2.5 s on the thread that reads
const double kNoWaitMs = 1500;    // far above any step that reads nothing (ASan too), below a read of all queries

// ServerCombat 0 -> 1 with a slow database: frames go on, the fights stay the game's, the stream opens when its data is
// there; off and on again: no query at all
bool CaseLiveTriggerReads()
{
	const std::shared_ptr<ReadWatch> w = std::make_shared<ReadWatch>();
	CombatGame g;
	g.env = Watched(TestEnvCombat(), w);
	EXPECT(g.open(false));
	w->clear();
	w->slowMs = kSlowQueryMs;
	Longest longest;
	longest.step([&]() { g.h->u->setTriggers(g.base); });
	const double atSwitch = longest.ms;
	const bool waited = !g.h->probe->triggerStream();
	int frames = 0;
	for(; frames < 12000 && !g.h->probe->triggerStream(); ++frames)
	{
		longest.step([&]() { g.h->u->poll(); });
		longest.step([&]() { g.draw(); });
		if(!g.h->probe->triggerStream())
			EXPECT(g.h->u->triggersWait());
		Sleep(5);
	}
	w->slowMs = 0;
	printf("live_trigger_reads: the switch %.0f ms, the longest step %.0f ms, %d frames meanwhile; queries on the render thread %d, "
	       "on another %d\n", atSwitch, longest.ms, frames, (int)w->rowsHere, (int)w->rowsThere);
	EXPECT(g.h->probe->triggerStream() && g.h->u->triggersWait());
	EXPECT(w->rowsHere == 0 && w->opensHere == 0 && w->rowsThere > 5);
	EXPECT(waited && frames > 5 && longest.ms < kNoWaitMs);
	EXPECT(g.shell.open(g.base));
	// what it opened is a whole stream: the shell answers, the next fight has its records
	EXPECT(g.on());
	g.shell.arm();
	g.draw(2);
	EXPECT(g.shell.taken() == VPTRIG_TAKEN_YES && !g.h->u->triggersWait());
	EXPECT(g.recorded());
	EXPECT(g.off());
	// off and on again: the data of before
	w->clear();
	g.h->u->setTriggers(g.base);
	EXPECT(g.h->probe->triggerStream() && g.h->u->triggersWait());
	EXPECT(w->rowsHere == 0 && w->rowsThere == 0 && w->opensHere == 0 && w->opensThere == 0);
	EXPECT(LogCount("queries of the trigger stream went to the database") == 0);
	return true;
}

// The first ServerUnits 0 -> 1 of a game started with 0, and a later one: nothing is opened or asked on the render thread
bool CaseLiveFirstSwitch()
{
	const std::shared_ptr<ReadWatch> w = std::make_shared<ReadWatch>();
	UnitsOptions o;
	o.openAsync = true;   // as server.exe: the drawing renderer opens on its own worker (ticket 0704), else its open asks here
	Host h(Watched(TestEnv(false), w), o);
	h.u->park();
	h.u->setDevice(g_dev);
	FeedWarrior(h);
	LiveView v;
	for(int round = 0; round < 2; ++round)
	{
		w->clear();
		Longest longest;
		w->slowMs = round ? 100 : 0;   // round 0: the pre-check asks too, per unit
		longest.step([&]() { h.u->unpark(UnitsOptions()); });
		int frames = 0;
		for(; frames < 24000 && !h.u->ready(); ++frames)
		{
			longest.step([&]() { h.u->poll(); });
			longest.step([&]() {
				h.t += 20;
				v.cam.frameId++;
				h.u->beginFrame(v.cam, &v.g);
				h.u->skipScene();
			});
			Sleep(5);
		}
		w->slowMs = 0;
		printf("live_first_switch: round %d: the longest step %.0f ms, %d frames until ready; on the render thread %d opens, %d queries; "
		       "on others %d, %d\n", round, longest.ms, frames, (int)w->opensHere, (int)w->rowsHere, (int)w->opensThere, (int)w->rowsThere);
		std::string why;
		EXPECT(h.u->ready() && !h.u->failed(why) && h.probe->animRunner());
		EXPECT(v.draw(h, h.t + 20) > 50 && UnitOf(h.probe->lastBuilt(), 1001));
		EXPECT(w->opensHere == 0 && w->rowsHere == 0 && w->rowsThere > 0);
		h.u->park();
	}
	return true;
}

// On, off, on, off, on while everything is slow: one read of the stream's data at most runs and is kept, the last word
// counts, and no stream opens while the option is off
bool CaseLiveReadsTwice()
{
	const std::shared_ptr<ReadWatch> w = std::make_shared<ReadWatch>();
	CombatGame g;
	g.env = Watched(TestEnvCombat(), w);
	EXPECT(g.open(false));
	w->clear();
	w->slowMs = kSlowQueryMs;
	Longest longest;
	auto set = [&](bool on) {
		longest.step([&]() { g.h->u->setTriggers(on ? g.base : std::wstring()); });
		longest.step([&]() { g.h->u->poll(); });
		Sleep(50);
	};
	for(int k = 0; k < 5; ++k)
		set(k % 2 == 0);
	for(int k = 0; k < 12000 && !g.h->probe->triggerStream(); ++k)
	{
		longest.step([&]() { g.h->u->poll(); });
		Sleep(5);
	}
	EXPECT(g.h->probe->triggerStream() && g.h->u->triggersWait() && longest.ms < kNoWaitMs);
	EXPECT(w->opensThere == 1 && w->opensHere == 0 && w->rowsHere == 0);
	EXPECT(LogCount("the trigger stream's data was read on the live worker in") == 1);
	w->slowMs = 0;
	// the last word is off: read, kept, not opened
	CombatGame g2;
	g2.env = Watched(TestEnvCombat(), w);
	EXPECT(g.shell.open(g.base) && g.off());
	g2.base += L"_b";
	EXPECT(g2.open(false));
	w->slowMs = kSlowQueryMs;
	g2.h->u->setTriggers(g2.base);
	g2.h->u->setTriggers(std::wstring());
	EXPECT(!g2.h->u->triggersWait());
	for(int k = 0; k < 12000 && LogCount("the trigger stream's data was read on the live worker in") < 2; ++k)
	{
		g2.h->u->poll();
		EXPECT(!g2.h->probe->triggerStream());
		Sleep(5);
	}
	w->clear();
	g2.h->u->poll();
	EXPECT(!g2.h->probe->triggerStream() && !g2.h->u->triggersWait());
	g2.h->u->setTriggers(g2.base);
	EXPECT(g2.h->probe->triggerStream() && w->rowsHere == 0 && w->rowsThere == 0);
	return true;
}

// The units on, off, on, off, on while their database is slow: nothing is left over, the last one opens
bool CaseLiveUnitsTwice()
{
	const std::shared_ptr<ReadWatch> w = std::make_shared<ReadWatch>();
	Host h(Watched(TestEnv(false), w));
	h.u->park();
	h.u->setDevice(g_dev);
	FeedWarrior(h);
	w->slowMs = 60;
	w->slowOpenMs = 2500;   // a switch on again must not wait for the dropped read's open (it did until 2026-12-20)
	Longest longest;
	for(int k = 0; k < 4; ++k)
	{
		longest.step([&]() { k % 2 ? h.u->park() : h.u->unpark(UnitsOptions()); });
		for(int j = 0; j < 5; ++j)
		{
			longest.step([&]() { h.u->poll(); });
			Sleep(10);
		}
	}
	printf("live_units_twice: the longest step %.0f ms\n", longest.ms);
	EXPECT(!h.probe->precheckPassed());
	EXPECT(longest.ms < kNoWaitMs);
	w->slowMs = 0;
	w->slowOpenMs = 0;
	h.u->unpark(UnitsOptions());
	h.u->poll();
	h.probe->waitPrecheck();
	EXPECT(h.probe->precheckPassed() && h.probe->animRunner() && w->opensHere == 0);
	LiveView v;
	EXPECT(v.draw(h, 1000) > 50 && h.u->ready() && UnitOf(h.probe->lastBuilt(), 1001));
	return true;
}

// The units on, their first base in its slow open; false: the open never began
bool BaseBegun(Host& h, ReadWatch& w, int openMs)
{
	h.u->park();
	h.u->setDevice(g_dev);
	FeedWarrior(h);
	w.slowOpenMs = openMs;
	h.u->unpark(UnitsOptions());
	h.u->poll();
	for(int k = 0; k < 2000 && w.bases == 0; ++k)
		Sleep(5);
	w.slowOpenMs = 0;   // the next ones are fast
	return w.bases == 1 && w.inOpen == 1;
}

double PrivateMB()
{
	PROCESS_MEMORY_COUNTERS_EX c = {};
	K32GetProcessMemoryInfo(GetCurrentProcess(), reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&c), sizeof(c));
	return c.PrivateUsage / 1048576.0;
}

// Forty switches off and on while the first base is still in its open (MC-B 2026-12-20): no step waits, the dropped one that
// ends is the only one beside the newest, its data is freed and never in force, and the memory comes back
bool CaseLiveUnitsMany()
{
	double mb[2] = {};
	for(int many = 0; many < 2; ++many)   // 0: one switch on, for the memory alone
	{
		const std::shared_ptr<ReadWatch> w = std::make_shared<ReadWatch>();
		Host h(Watched(TestEnv(false), w));
		EXPECT(BaseBegun(h, *w, many ? 4000 : 0) || !many);
		Longest longest;
		for(int k = 0; many && k < 40; ++k)
		{
			longest.step([&]() { h.u->park(); });
			longest.step([&]() { h.u->unpark(UnitsOptions()); });
			longest.step([&]() { h.u->poll(); });
		}
		const int begun = w->bases;
		for(int k = 0; k < 12000 && !h.probe->animRunner(); ++k)
		{
			longest.step([&]() { h.u->poll(); });
			Sleep(5);
		}
		h.probe->waitPrecheck();
		EXPECT(h.probe->precheckPassed() && h.probe->animRunner());
		const std::set<int> alive = w->aliveNow();
		mb[many] = PrivateMB();
		printf("live_units_many: %d switches: the longest step %.0f ms, %d bases begun meanwhile, %d in all, at most %zu at once; %.0f MB at the end\n",
		       many ? 41 : 1, longest.ms, begun, (int)w->bases, w->aliveMax, mb[many]);
		EXPECT(longest.ms < kNoWaitMs);
		EXPECT(w->bases == (many ? 2 : 1) && w->aliveMax == 1);
		EXPECT(alive.size() == 1 && *alive.begin() == w->bases);   // the newest is the one in force
		EXPECT(w->opensHere == 0);
		LiveView v;
		EXPECT(v.draw(h, 1000) > 50 && h.u->ready() && UnitOf(h.probe->lastBuilt(), 1001));
		if(!many)
			continue;
		// a base that is read and not yet taken, thrown away by a switch off: it is freed on the render thread
		Host h2(Watched(TestEnv(false), w));
		w->worker = 0;
		w->bases = 0;
		h2.u->park();
		h2.u->unpark(UnitsOptions());
		h2.u->poll();
		for(int k = 0; k < 2000 && (w->bases == 0 || w->inOpen); ++k)
			Sleep(5);
		Sleep(3000);
		Longest off;
		off.step([&]() { h2.u->park(); });
		printf("live_units_many: a read base thrown away by a switch off: %.1f ms\n", off.ms);
		EXPECT(off.ms < kNoWaitMs);
	}
	return true;
}

// While a dropped base is still in its open: the units go (the end of the program, the exit to the menu), a game with another
// database comes while they are off, and one while they are on again (a load, on the render thread). The read ends first,
// nothing it uses is freed under it (ASan), and it is never the base in force
bool CaseLiveDroppedEnds()
{
	for(int again = 0; again < 2; ++again)
	{
		const std::shared_ptr<ReadWatch> w = std::make_shared<ReadWatch>();
		{
			Host h(Watched(TestEnv(false), w));
			EXPECT(BaseBegun(h, *w, 1500));
			h.u->park();
			if(again)   // the newest waits behind it: it is never begun
			{
				h.u->unpark(UnitsOptions());
				h.u->poll();
			}
			EXPECT(w->inOpen == 1);
		}
		EXPECT(w->inOpen == 0 && w->bases == 1 && w->aliveNow().empty());
	}
	for(int loadWhileOn = 0; loadWhileOn < 2; ++loadWhileOn)
	{
		const std::shared_ptr<ReadWatch> w = std::make_shared<ReadWatch>();
		Host h(Watched(TestEnv(false), w));
		EXPECT(BaseBegun(h, *w, 1500));
		h.u->park();
		if(loadWhileOn)
		{
			h.u->unpark(UnitsOptions());
			h.u->poll();
		}
		EXPECT(w->inOpen == 1);
		h.port.dbGen = 2;
		if(!loadWhileOn)
			h.u->unpark(UnitsOptions());
		h.u->poll();
		h.probe->waitPrecheck();
		EXPECT(h.probe->precheckPassed() && h.probe->animRunner());
		const std::set<int> alive = w->aliveNow();
		if(loadWhileOn)   // as at a load: opened here, behind its screen, after the old read has ended
			EXPECT(w->opensHere == 1 && w->bases == 1 && alive.empty());
		else
			EXPECT(w->opensHere == 0 && w->bases == 2 && alive.size() == 1 && *alive.begin() == 2);
		EXPECT(LogCount("(generation 2)") > 0);
		LiveView v;
		EXPECT(v.draw(h, 1000) > 50 && h.u->ready() && UnitOf(h.probe->lastBuilt(), 1001));
	}
	return true;
}

// A read that fails: one LOUD line, nothing stays on its way, the game plays the fights; the next switch on reads again
bool CaseLiveReadsFail()
{
	const std::shared_ptr<ReadWatch> w = std::make_shared<ReadWatch>();
	CombatGame g;
	g.env = Watched(TestEnvCombat(), w);
	EXPECT(g.open(false));
	const size_t loud = LogCount("LOUD");
	w->fail = true;
	g.h->u->setTriggers(g.base);
	EXPECT(g.h->u->triggersWait());
	for(int k = 0; k < 2000 && g.h->u->triggersWait(); ++k)
	{
		g.h->u->poll();
		Sleep(5);
	}
	std::string why;
	EXPECT(!g.h->u->triggersWait() && !g.h->probe->triggerStream() && !g.h->u->failed(why));
	EXPECT(LogCount("LOUD") == loud + 1 && LogCount("the trigger stream's data could not be read (test: the database is locked): "
	                                                "ServerCombat = 1 is not in effect") == 1);
	g.fight();   // the units and their fights go on
	g.draw(3);
	EXPECT(g.untilFree());
	w->fail = false;
	g.h->u->setTriggers(std::wstring());
	EXPECT(g.on());
	g.shell.arm();
	g.draw(2);
	EXPECT(g.recorded());
	// the units' own: a base that fails is a unit scene that failed (the scene refuses the switch, ticket 5731)
	Host h(Watched(TestEnv(false), w));
	h.u->park();
	w->fail = true;
	h.u->unpark(UnitsOptions());
	for(int k = 0; k < 2000 && !h.u->failed(why); ++k)
	{
		h.u->poll();
		Sleep(5);
	}
	EXPECT(h.u->failed(why) && why.find("cannot be opened: test: the database is locked") != std::string::npos);
	EXPECT(!h.u->ready() && !h.probe->precheckRunning());
	h.u->park();
	return true;
}

// The game ends, a game is loaded, or the units go while the worker reads: the read ends first, what it points into goes after
bool CaseLiveReadsEnd()
{
	const std::shared_ptr<ReadWatch> w = std::make_shared<ReadWatch>();
	{
		CombatGame g;
		g.env = Watched(TestEnvCombat(), w);
		EXPECT(g.open(false));
		w->slowMs = 50;
		g.h->u->setTriggers(g.base);
		Sleep(60);
	}
	{
		Host h(Watched(TestEnv(false), w));
		h.u->park();
		h.u->unpark(UnitsOptions());
		h.u->poll();
		Sleep(60);
	}
	w->slowMs = 0;
	CombatGame g;   // a new database while the data of the old one is read: the stream opens with the new one's, as at a load
	g.env = Watched(TestEnvCombat(), w);
	g.base += L"_e";
	EXPECT(g.open(false));
	w->slowMs = 50;
	g.h->u->setTriggers(g.base);
	Sleep(60);
	w->slowMs = 0;
	g.h->port.dbGen = 2;
	g.h->u->poll();
	g.h->probe->waitPrecheck();
	EXPECT(g.h->probe->precheckPassed() && g.h->probe->triggerStream());
	EXPECT(LogCount("the trigger stream's data was read on the live worker in") == 0);
	// the units go while the data is read: it is kept for the next switch on
	w->slowMs = 50;
	g.h->u->setTriggers(std::wstring());
	g.h->u->setTriggers(g.base);
	g.h->u->park();
	w->slowMs = 0;
	g.h->u->poll();
	EXPECT(!g.h->probe->triggerStream() && !g.h->u->triggersWait());
	UnitsOptions o;
	o.install = c5r::gamefs::fromUtf8(g_game);
	o.triggerSection = g.base;
	g.h->u->unpark(o);
	for(int k = 0; k < 2000 && (!g.h->probe->animRunner() || LogCount("the trigger stream's data was read on the live worker in") == 0); ++k)
	{
		g.h->u->poll();
		Sleep(5);
	}
	EXPECT(g.h->probe->animRunner() && !g.h->probe->triggerStream());
	w->clear();
	g.h->u->setTriggers(g.base);
	EXPECT(g.h->probe->triggerStream() && w->rowsHere == 0 && w->rowsThere == 0);
	return true;
}

// ---- ticket 5802 (live-options.md 6.8.3): ServerUnits switched to 1 while a unit walks. The EXE's walk of one plot, 90
// frames of positions (3 s), the warrior from (2, 2) to (3, 2); per frame drawn after the server is ready, the clips its
// figures play. A unit the server takes over during its walk must run, not stand and slide along the EXE's root, and must
// stand again after the arrival. Variants:
//   under_way  the kind 12 and the first 9 positions while the units are the game's; the walk goes on across the switch
//   ordered    switched on, then the kind 12 right after it, before the controller starts (6.8.3's units-1-walk)
//   late_root  as under_way, but no position for 2.1 s after the switch (the server takes over at "no unit moved"), then the
//              walk's positions resume: its walk opens after the controller's start (AnimFeed::lateMove)
//   arrived    the walk and its arrival while the units are the game's; one more position after the switch: no walk
// fix false: UnitsCore::setLateWalks(false), main's rule (the off row: the figures stand in the first three).
struct LiveWalk
{
	size_t ready = 0, run = 0;   // frames before the arrival drawn by the server, and of those the frames with a run clip
	size_t lead = 0;             // of the drawn frames, those before the first with a run clip
	bool runAfter = true;        // the last frame (1 s after the arrival) still has a run clip (the arrive's stop is none)
	uint64_t lateWalks = 0;
	std::string first;           // the clips of the first frame drawn by the server
	double offRoot = 0;          // the farthest the drawn unit stood from the EXE's newest position, over the walk's frames
};

// A clip of the run itself (the warrior's 'warrior_run.gr2'), not the arrive's stop out of it ('warrior_stop_run.gr2')
bool Running(const std::string& clips)
{
	size_t at = 0;
	while(at < clips.size())
	{
		size_t end = clips.find(' ', at);
		if(end == std::string::npos)
			end = clips.size();
		const std::string c = clips.substr(at, end - at);
		if(c.find("run") != std::string::npos && c.find("stop") == std::string::npos)
			return true;
		at = end + 1;
	}
	return false;
}

bool RunLiveWalk(const char* variant, bool fix, LiveWalk& w)
{
	const std::string v = variant;
	UnitsOptions o;
	o.positionsExe = true;
	Host h(TestEnv(false), o);
	h.u->poll();
	h.probe->waitPrecheck();
	EXPECT(h.probe->precheckPassed());
	h.u->setDevice(g_dev);
	FeedWarrior(h);
	h.probe->core().setLateWalks(fix);
	LiveView lv;
	for(int k = 0; k < 3; ++k)
		lv.draw(h, h.t + 33);
	EXPECT(h.u->ready());
	float ax = 0, ay = 0, bx = 0, by = 0;
	EXPECT(cu::plotCentre(lv.g, 2, 2, ax, ay).ok() && cu::plotCentre(lv.g, 3, 2, bx, by).ok());
	uint32_t seq = 10;
	const int steps = 90;
	auto pos = [&](int k) {   // the EXE's frame k of the walk: its mark and the warrior's position (the arrival at the end)
		const float a = (float)k / (float)steps;
		h.u->feed(BatchOf({Mark(seq, k, 1), Pos(seq + 1, 0, 1001, ax + (bx - ax) * a, ay + (by - ay) * a, 0, k == steps)}));
		seq += 2;
	};
	auto move = [&]() {
		h.port.units = {Rec(0, 1001, 7, 2 * 10 + 3, 1, cu::kFlagVisible, 0, 100, seq)};   // the DLL's record at once at (3, 2)
		h.u->feed(MoveBatch(seq++, 0, 1001, 23));
	};
	auto look = [&](int k) {   // one drawn frame; k: the walk's frame (steps + n: after the arrival; -1 none)
		// ticket 5801: what the worker has read comes into force in poll(), and the game's scene asks in every pass of the
		// render loop (Loop > TakeInputs > PollScene > Scene::poll, at the latest every 100 ms, also with no new frame, a
		// menu or the options screen open), before the pass draws. A case that only draws would never get its controller.
		h.u->poll();
		lv.draw(h, h.t + 33);
		if(!h.u->ready())
		{
			Sleep(100);   // the drawing renderer opens on its worker, in real time (ASan: over 2 s); the walk's frames do not wait for it
			return;
		}
		const BuiltFrame& bf = h.probe->lastBuilt();
		const std::string c = bf.copies[1].units.size() == 1 ? LowerClips(bf.copies[1].units[0]) : std::string("-");
		if(w.first.empty())
			w.first = c;
		if(k > 0 && k < steps)
		{
			w.ready++;
			if(bf.copies[1].units.size() == 1)   // no jump when the server takes over, however late the controller came
			{
				const cu::UnitInput& u = bf.copies[1].units[0];
				const float a = (float)k / (float)steps;
				const double dx = u.root_x - (ax + (bx - ax) * a), dy = u.root_y - (ay + (by - ay) * a);
				w.offRoot = (std::max)(w.offRoot, u.has_root ? std::sqrt(dx * dx + dy * dy) : 1e9);
			}
			w.run += Running(c) ? 1 : 0;
			if(!w.run)
				w.lead++;
		}
		w.runAfter = Running(c);
		if(getenv("LIVEWALK_TRACE") && (k < 0 || k >= steps - 3 || !Running(c)))
			printf("live_walk trace %s fix %d k %d: '%s'\n", variant, (int)fix, k, c.c_str());
	};
	h.u->park();
	int k = 1;
	if(v != "ordered")
	{
		move();
		for(; k < 10; ++k)
		{
			pos(k);
			lv.draw(h, h.t + 33);   // the game draws (a parked scene begins no frame)
		}
	}
	if(v == "arrived")
		for(; k <= steps; ++k)
			pos(k);
	UnitsOptions on;
	on.positionsExe = true;
	h.u->unpark(on);
	h.u->poll();
	if(v == "ordered")
		move();
	// ticket 5801: the controller is read on the live worker, in real time. A walk ordered meanwhile is open in the core and
	// gets its move at the controller's start; the rest of this walk comes once it is there
	for(int n = 0; n < 12000 && !h.probe->animRunner(); ++n)
	{
		h.u->poll();
		Sleep(5);
	}
	EXPECT(h.probe->animRunner());
	if(v == "late_root")
		for(int n = 0; n < 75; ++n)
			look(-1);   // 2.5 s without a position: the server takes over with the unit at its plot (3, 2)
	if(v == "arrived")
	{
		h.u->feed(BatchOf({Mark(seq, steps + 1, 1), Pos(seq + 1, 0, 1001, bx, by, 0, false)}));   // the EXE's one after it
		seq += 2;
		for(int n = 0; n < 60; ++n)
			look(steps + 1 + n);
	}
	else
	{
		for(; k <= steps; ++k)
		{
			pos(k);
			look(k);
		}
		for(int n = 1; n <= 30; ++n)
			look(steps + n);
	}
	w.lateWalks = h.probe->core().posCounters().lateWalks;
	if(getenv("LIVEWALK_TRACE"))
	{
		char line[8192];
		h.u->totalsLine(line, sizeof(line));
		printf("live_walk trace %s fix %d totals: %s\n", variant, (int)fix, line);
	}
	std::string why;
	EXPECT(!h.u->failed(why));
	EXPECT(h.probe->core().counters().byStatus[(int)Status::kAnimFailed] == 0);
	return true;
}

bool CaseLiveWalkAtSwitch()
{
	const char* variants[] = {"under_way", "ordered", "late_root", "arrived"};
	bool ok = true;
	for(const char* v : variants)
	{
		LiveWalk on, off;
		EXPECT(RunLiveWalk(v, true, on));
		EXPECT(RunLiveWalk(v, false, off));
		printf("live_walk_at_switch %s: fixed: %zu of %zu frames run (%zu before the first), after %d, late walks %llu, first '%s' | off: %zu of %zu run, after "
		       "%d, late walks %llu, first '%s'\n", v, on.run, on.ready, on.lead, (int)on.runAfter, (unsigned long long)on.lateWalks,
		       on.first.c_str(), off.run, off.ready, (int)off.runAfter, (unsigned long long)off.lateWalks, off.first.c_str());
		const std::string s = v;
		if(s == "arrived")
		{
			// no walk at the switch: the figures stand, with the fix as without it
			ok = ok && on.lateWalks == 0 && !on.runAfter && !Running(on.first) && !off.runAfter;
			continue;
		}
		// the server draws a good part of the walk; with the fix its figures run from at most 8 frames after its first drawn
		// frame (2026-12-19: 2 frames of the idle clips, then 4 of the blend into the run, whose frames list no clip) to the
		// arrival without a break, and stop after it (the arrive's stop clip); without it they never run (they stand and
		// slide: the fault)
		ok = ok && on.ready >= 20 && on.lead <= 8 && on.run + on.lead == on.ready && !on.runAfter;
		ok = ok && off.ready >= 20 && off.run == 0;
		printf("live_walk_at_switch %s: the drawn unit at most %.3f from the EXE's newest position\n", v, on.offRoot);
		ok = ok && on.offRoot < 0.5;   // a plot is about 60 wide
		ok = ok && (s == "ordered" ? on.lateWalks == 0 : on.lateWalks == 1) && off.lateWalks == 0;
	}
	EXPECT(ok);
	return true;
}
