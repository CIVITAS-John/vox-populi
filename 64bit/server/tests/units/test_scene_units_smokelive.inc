// test_scene_units_smokelive.inc - ticket 5980 (epic 0455; research/05-graphics-composition/extras-units.md 4989.6): a unit
// extra's own particles (AircraftDamageSmoke) switched on and off in the running game. Written 2026-12-22 for this repository
// (GPL-3.0-or-later). Included by test_scene_units.cpp after test_scene_units_live.inc (CombatGame) and
// test_scene_units_smoke.inc (SmokeStandIn).

// The stand-in takes the revision's value where the module does: in configure
struct LiveSmoke : SmokeStandIn
{
	bool value = false;
	LiveSmoke() { wants = false; }
	void configure(const Vp64Opt::Options&, bool) override { wants = value; }
};

const char kSmokeOn[] = "units: extras particles (4989): on, ART_DEF_VEFFECT_TRAIL_PLANE_DEATH_02 drawn by the server";
const char kSmokeNoStream[] = "LOUD: units: extras particles (4989): no trigger stream (ServerCombat = 0): ART_DEF_VEFFECT_TRAIL_PLANE_DEATH_02 is not drawn";

struct SmokeGame : CombatGame
{
	LiveSmoke* x = nullptr;
	SmokeGame() { env = TestEnvCombat(false, false, true); }   // with the geometry's columns: the effect routes open
	bool start()
	{
		if(!open(false))
			return false;
		attach({1001});
		return true;
	}
	void attach(std::set<int32_t> ids)
	{
		x = new LiveSmoke();
		x->ids = std::move(ids);
		h->probe->attachExtras(std::unique_ptr<UnitsExtras>(x), Vp64Opt::Options(), true);
	}
	void option(bool on)   // as Scene::applyLiveOptions: any change of a unit extra's value calls it
	{
		x->value = on;
		h->u->liveOptions(UnitsOptions(), Vp64Opt::Options(), true, false, true);
	}
	void frames(int n)   // as Scene::draw
	{
		for(int k = 0; k < n; ++k)
		{
			draw();
			if(h->u->extraParticles())
				h->u->drawParticles(g_ctx, v.t.rtv, v.t.dsv, v.t.w, v.t.h, v.cam);
		}
	}
	srveffects::SrvParticleScene* scene()
	{
		srveffects::TriggerStream* ts = h->probe->triggerStream();
		return ts ? ts->extraParticles() : nullptr;
	}
	size_t all() { return scene() ? scene()->set().instances().size() : 0; }
	size_t emitting()
	{
		size_t n = 0;
		if(scene())
			for(const auto& i : scene()->set().instances())
				n += i.second.stopping || i.second.stopDeferred ? 0 : 1;
		return n;
	}
	bool dieOut()
	{
		for(int k = 0; k < 600 && all(); ++k)
			frames(1);
		return all() == 0;
	}
};

// ServerCombat = 1 (the shipped default), the option off at the start. The switch opens the scene in the stream that is open;
// a second revision with the option on opens nothing again; off stops it; on again draws; a load inside the game with the same
// database (its generation stays) keeps it
bool CaseLiveSmoke()
{
	SmokeGame g;
	EXPECT(g.start());
	EXPECT(g.on());
	g.shell.arm();
	g.frames(3);
	EXPECT(g.shell.taken() == VPTRIG_TAKEN_YES && !g.scene() && LogCount("4989") == 0);
	const srveffects::TriggerStream* const stream = g.h->probe->triggerStream();
	const uint32_t generation = g.shell.s()->generation;
	const int64_t t0 = srvrender::Qpc();
	g.option(true);
	printf("live_smoke: the switch on %.1f ms\n", srvrender::QpcToMs(srvrender::Qpc() - t0));
	EXPECT(LogCount(kSmokeOn) == 1 && g.scene());
	EXPECT(g.h->probe->triggerStream() == stream && !g.h->u->triggersWait());
	g.frames(60);
	EXPECT(g.scene()->counters().draws > 0 && g.scene()->counters().quads > 0 && g.scene()->counters().drawFailed == 0);
	EXPECT(g.emitting() == 1 && g.all() == 1);
	// on twice
	const srveffects::SrvParticleScene* const first = g.scene();
	g.option(true);
	g.frames(5);
	EXPECT(LogCount(kSmokeOn) == 1 && g.scene() == first && g.emitting() == 1 && g.all() == 1);
	// off, on again while the unit smokes: at once, and with frames between
	g.option(false);
	g.option(true);
	g.frames(5);
	EXPECT(g.emitting() == 1 && g.all() == 1);
	g.option(false);
	g.frames(2);
	EXPECT(!g.h->u->extraParticles() && g.emitting() == 0);
	g.option(true);
	g.frames(5);
	EXPECT(g.emitting() == 1);
	for(int k = 0; k < 600 && g.all() > 1; ++k)   // the stopped trail dies out beside the new one
		g.frames(1);
	EXPECT(g.emitting() == 1 && g.all() == 1);
	// off: nothing is left
	g.option(false);
	EXPECT(g.dieOut());
	g.frames(10);
	EXPECT(g.all() == 0);
	// on, then a load inside the game
	g.option(true);
	g.frames(30);
	EXPECT(g.emitting() == 1);
	g.h->port.gen = 2;
	g.h->u->feed(BatchOf({Ev(g.seq, SrvFeed::kLoadBegin, 2, 0), Ev(g.seq + 1, SrvFeed::kUnitCreated, 0, 1001, 7, 0, g.mover),
	                      Ev(g.seq + 2, SrvFeed::kUnitCreated, 1, 2001, 7, 0, 23)}));
	g.seq += 3;
	g.h->u->poll();
	const uint64_t draws = g.scene()->counters().draws;
	g.frames(60);
	EXPECT(g.scene() && g.scene()->counters().draws > draws && g.emitting() == 1);
	EXPECT(g.h->probe->triggerStream() == stream && g.shell.s()->generation == generation && g.shell.taken() == VPTRIG_TAKEN_YES);
	EXPECT(LogCount("pre-check started on a worker thread") == 1);   // the load opened no database
	// the next fight has its records
	EXPECT(g.recorded());
	EXPECT(LogCount("LOUD: units: extras particles") == 0);
	std::string why;
	EXPECT(!g.h->u->failed(why));
	return true;
}

// Switched on first, the load after it: the order of the live run that found the fault (5674, 2026-12-22 17:58)
bool CaseLiveSmokeLoad()
{
	SmokeGame g;
	EXPECT(g.start());
	EXPECT(g.on());
	g.shell.arm();
	g.frames(3);
	g.option(true);
	g.h->port.gen = 2;
	g.h->u->feed(BatchOf({Ev(g.seq, SrvFeed::kLoadBegin, 2, 0), Ev(g.seq + 1, SrvFeed::kUnitCreated, 0, 1001, 7, 0, g.mover)}));
	g.seq += 2;
	g.h->u->poll();
	g.frames(60);
	EXPECT(LogCount(kSmokeOn) == 1 && g.scene() && g.scene()->counters().draws > 0 && g.emitting() == 1);
	return true;
}

// ServerCombat = 0: one LOUD line per switch on, nothing drawn, no failure; ServerCombat switched on later, the option already
// on, opens the smoke with its stream; a switch while that stream's data is read says nothing, and the stream opens with it
bool CaseLiveSmokeNoStream()
{
	SmokeGame g;
	EXPECT(g.start());
	g.option(true);
	EXPECT(LogCount(kSmokeNoStream) == 1 && LogCount("4989") == 1);
	g.option(true);   // another extra's revision
	g.frames(20);
	EXPECT(LogCount("4989") == 1 && !g.scene());
	g.option(false);
	g.frames(3);
	g.option(true);
	EXPECT(LogCount(kSmokeNoStream) == 2);
	EXPECT(g.on());   // ServerCombat = 1, later
	EXPECT(LogCount(kSmokeOn) == 1);
	g.shell.arm();
	g.frames(60);
	EXPECT(g.scene() && g.scene()->counters().draws > 0 && g.emitting() == 1);
	std::string why;
	EXPECT(!g.h->u->failed(why));

	SmokeGame r;
	r.base += L"_r";
	EXPECT(r.start());
	r.h->u->setTriggers(r.base);
	EXPECT(!r.h->probe->triggerStream());
	const size_t lines = LogCount("4989");
	r.option(true);
	EXPECT(LogCount("4989") == lines);
	EXPECT(r.on());
	EXPECT(LogCount(kSmokeOn) == 2 && LogCount("4989") == lines + 1 && r.scene());
	return true;
}

// Two fights with the option switched under each, against the same frames with revisions that leave it off: the trigger log is
// equal byte for byte (no record lost, doubled or moved) and every fight runs its length
bool SmokeFights(bool switches, std::string& log, std::vector<int>& lengths, size_t& onLines)
{
	char tmp[MAX_PATH];
	GetTempPathA(MAX_PATH, tmp);
	const std::string path = std::string(tmp) + "c5_5980_" + std::to_string(GetCurrentProcessId()) + (switches ? "b" : "a") + ".log";
	g_log.clear();
	{
		UnitsOptions o;
		o.install = c5r::gamefs::fromUtf8(g_game);
		o.triggerLog = path;   // the stream is open from the start
		SmokeGame g;
		g.h.reset(new Host(g.env, o));
		g.h->port.players = {Player(0, 3, 5, 0), Player(1, 3, 5, 0)};
		g.h->u->poll();
		g.h->probe->waitPrecheck();
		EXPECT(g.h->probe->precheckPassed());
		g.units();
		g.h->u->feed(BatchOf({Ev(1, SrvFeed::kUnitCreated, 0, 1001, 7, 0, 22), Ev(2, SrvFeed::kUnitCreated, 1, 2001, 7, 0, 23)}));
		g.h->u->setDevice(g_dev);
		g.attach({1001, 2001});
		g.frames(3);
		for(int f = 0; f < 2; ++f)
		{
			g.fight();
			int n = 0;
			for(; n < 30 * 40 && (n == 0 || g.h->u->fightsHeld()); ++n)
			{
				if(n == 10 || n == 25)
				{
					EXPECT(g.h->u->fightsHeld() > 0);
					g.option(switches && n == 10);
				}
				g.frames(1);
			}
			lengths.push_back(n);
		}
		EXPECT(g.h->u->fightsHeld() == 0);
		onLines = LogCount(kSmokeOn);
	}
	FILE* f = fopen(path.c_str(), "rb");
	EXPECT(f);
	char buf[4096];
	size_t n;
	while((n = fread(buf, 1, sizeof(buf), f)) > 0)
		log.append(buf, n);
	fclose(f);
	DeleteFileA(path.c_str());
	return true;
}

bool CaseLiveSmokeFight()
{
	std::string a, b;
	std::vector<int> la, lb;
	size_t onA = 0, onB = 0;
	if(!SmokeFights(false, a, la, onA) || !SmokeFights(true, b, lb, onB))
		return false;
	printf("live_smoke_fight: trigger log %zu and %zu bytes, fights of %d, %d and %d, %d frames, on lines %zu and %zu\n", a.size(), b.size(),
	       la[0], la[1], lb[0], lb[1], onA, onB);
	EXPECT(a.size() > 500 && a == b && la == lb);
	EXPECT(onA == 0 && onB == 1);
	return true;
}

// The option off throughout, with revisions of other extras and a fight: nothing of 4989 is made or said. The whole log and
// the trigger log's digest are printed, so that two builds can be compared line by line
bool CaseLiveSmokeOff()
{
	std::string log;
	std::vector<int> lengths;
	size_t on = 0;
	if(!SmokeFights(false, log, lengths, on))
		return false;
	EXPECT(on == 0 && LogCount("4989") == 0);
	uint64_t h = 1469598103934665603ull;
	for(const char c : log)
		h = (h ^ (uint8_t)c) * 1099511628211ull;
	printf("live_smoke_off: trigger log %zu bytes, fnv %016llx, fights of %d and %d frames\n", log.size(), (unsigned long long)h, lengths[0], lengths[1]);
	for(const std::string& l : g_log)
		printf("live_smoke_off: %s\n", l.c_str());
	return true;
}
