// test_scene_units_loadretry.inc - ticket 5986 (epic 0455; research/05-graphics-composition/extras-units.md 4989.7): what failed and
// says "off for this load" is tried again at the next load inside the game, whose unit database (and so the trigger stream) stays.
// Written 2026-12-23 for this repository (GPL-3.0-or-later). Included by test_scene_units.cpp after test_scene_units_smokelive.inc
// (SmokeGame). The failure is a real one: the scene reads the EXE's programs from a copy of its own, which is moved away.

struct ExeCopy
{
	std::wstring path, gone;
	ExeCopy()
	{
		wchar_t tmp[MAX_PATH];
		GetTempPathW(MAX_PATH, tmp);
		path = std::wstring(tmp) + L"c5_5986_" + std::to_wstring(GetCurrentProcessId()) + L".bin";
		gone = path + L".away";
		remove();
	}
	~ExeCopy() { remove(); }
	void remove()
	{
		DeleteFileW(path.c_str());
		DeleteFileW(gone.c_str());
	}
	bool make() { return CopyFileW(c5r::gamefs::fromUtf8(g_exe).c_str(), path.c_str(), FALSE) != 0; }
	bool away() { return MoveFileW(path.c_str(), gone.c_str()) != 0; }
	bool back() { return MoveFileW(gone.c_str(), path.c_str()) != 0; }
	EnvOpener in(EnvOpener base) const
	{
		const std::wstring p = path;
		return [base, p](const std::wstring& db, Env& out, std::string& why) {
			if(!base(db, out, why))
				return false;
			out.exe = p;
			return true;
		};
	}
};

const char kRetryLine[] = "units: a load begins: tried again after a failure in the load before: ";

// A load inside the game with the same database: the stream and its scenes stay
void LoadInside(CombatGame& g)
{
	const int gen = (int)++g.h->port.gen;
	g.h->u->feed(BatchOf({Ev(g.seq, SrvFeed::kLoadBegin, gen, 0), Ev(g.seq + 1, SrvFeed::kUnitCreated, 0, 1001, 7, 0, g.mover),
	                      Ev(g.seq + 2, SrvFeed::kUnitCreated, 1, 2001, 7, 0, 23)}));
	g.seq += 3;
	g.h->u->poll();
}

// A batch that is no load
void EventInside(CombatGame& g)
{
	g.damage += 1;
	g.units();
	g.h->u->feed(BatchOf({Ev(g.seq, SrvFeed::kUnitSetDamage, 1, 2001, g.damage, 0)}));
	g.seq += 1;
	g.h->u->poll();
}

// The extras' particles: not opened, one line; the cause gone, still off for the rest of the load; the next load tries again and
// fails again with one more line; the load after it draws; a load with nothing marked says and changes nothing
bool CaseLoadRetryExtras()
{
	const char kOff[] = "LOUD: units: extras particles (4989) not drawn, off for this load";
	ExeCopy e;
	EXPECT(e.make());
	SmokeGame g;
	g.env = e.in(g.env);
	EXPECT(g.start());
	EXPECT(g.on());
	g.shell.arm();
	g.frames(3);
	const srveffects::TriggerStream* const stream = g.h->probe->triggerStream();
	// the switch opens the drawing renderer again, which reads the EXE too: first a frame with nothing that smokes
	g.x->ids.clear();
	g.option(true);
	EXPECT(g.scene());
	g.frames(3);
	EXPECT(LogCount("UnitRefused") == 0 && LogCount(kOff) == 0);
	EXPECT(e.away());
	g.x->ids = {1001};
	g.frames(30);
	EXPECT(LogCount("UnitRefused") == 0 && LogCount(kOff) == 1 && g.scene()->counters().draws == 0);
	EXPECT(e.back());
	EventInside(g);
	g.frames(30);
	EXPECT(LogCount(kOff) == 1 && LogCount(kRetryLine) == 0 && g.scene()->counters().draws == 0 && g.emitting() == 0);
	EXPECT(e.away());
	LoadInside(g);
	EXPECT(LogCount(kRetryLine) == 1);
	g.frames(60);
	EXPECT(LogCount(kOff) == 2 && g.scene()->counters().draws == 0);   // tried once, marked again with one line
	EXPECT(e.back());
	EventInside(g);
	g.frames(30);
	EXPECT(LogCount(kOff) == 2 && LogCount(kRetryLine) == 1 && g.scene()->counters().draws == 0);
	LoadInside(g);
	double longest = 0;
	for(int k = 0; k < 60; ++k)
	{
		const int64_t t0 = srvrender::Qpc();
		g.frames(1);
		longest = (std::max)(longest, srvrender::QpcToMs(srvrender::Qpc() - t0));
	}
	printf("load_retry_extras: the longest frame after the load %.1f ms (the EXE's programs read, opened and made)\n", longest);
	EXPECT(LogCount(kOff) == 2 && LogCount(kRetryLine) == 2 && g.scene()->counters().draws > 0 && g.emitting() == 1);
	const uint64_t draws = g.scene()->counters().draws;
	LoadInside(g);
	g.frames(30);
	EXPECT(LogCount(kRetryLine) == 2 && g.scene()->counters().draws > draws && g.scene()->counters().drawFailed == 0);
	EXPECT(g.h->probe->triggerStream() == stream);   // none of the loads opened the stream again
	std::string why;
	EXPECT(!g.h->u->failed(why));
	return true;
}

unsigned long LiveObjects()
{
	g_ctx->ClearState();   // what is still bound lives on; every pass sets its own state
	g_ctx->Flush();
	g_dev->AddRef();
	return g_dev->Release();
}

// The extras' particles refused at their start (the other way to the same mark)
bool CaseLoadRetryRefused()
{
	const char kRefused[] = "the extras' particles are off for this load";
	SmokeGame g;
	EXPECT(g.start());
	EXPECT(g.on());
	g.shell.arm();
	g.option(true);
	EXPECT(g.scene());
	const std::string effect = g.x->effect;
	g.x->effect = "ART_DEF_VEFFECT_NO_SUCH_EFFECT_5986";
	g.frames(20);
	EXPECT(LogCount(kRefused) == 1 && g.all() == 0);
	g.x->effect = effect;
	EventInside(g);
	g.frames(20);
	EXPECT(LogCount(kRefused) == 1 && g.all() == 0);
	LoadInside(g);
	g.frames(60);
	EXPECT(LogCount(kRefused) == 1 && LogCount(kRetryLine) == 1 && g.emitting() == 1 && g.scene()->counters().draws > 0);
	// the scene has its GPU objects now: every further failure and load gives them back and makes them once. A live object of the
	// device holds a reference on it, so the device's count shows them
	unsigned long given[4] = {}, drawn[4] = {};
	for(int c = 0; c < 4; ++c)
	{
		g.option(false);
		g.frames(2);
		g.x->effect = "ART_DEF_VEFFECT_NO_SUCH_EFFECT_5986";
		g.option(true);
		g.frames(3);
		EXPECT(LogCount(kRefused) == (size_t)c + 2);
		g.x->effect = effect;
		LoadInside(g);
		given[c] = LiveObjects();
		const uint64_t draws = g.scene()->counters().draws;
		g.frames(60);
		EXPECT(g.scene()->counters().draws > draws);
		drawn[c] = LiveObjects();
	}
	printf("load_retry_refused: the device's references after each load, before the draw %lu %lu %lu %lu, drawn %lu %lu %lu %lu\n", given[0], given[1],
	       given[2], given[3], drawn[0], drawn[1], drawn[2], drawn[3]);
	EXPECT(drawn[1] > given[1] + 20);   // the count sees the scene's objects (programs, layouts, states, buffers, textures)
	const unsigned long made = drawn[1] - given[1];
	EXPECT(given[3] < given[1] + made / 4 && drawn[3] < drawn[1] + made / 4);   // two more failed loads leave none behind
	EXPECT(g.scene()->counters().drawFailed == 0);
	return true;
}

// The fights' model effects (4791) and particles (4790), whose marks a load kept as well
bool CaseLoadRetryRoutes()
{
	const char kModels[] = "LOUD: units: model effects (4791) not drawn: the FX programs did not open";
	const char kParticles[] = "LOUD: units: particles (4790) not drawn, the route is off for this load";
	const char kUnknown[] = "LOUD: units: model effect ART_DEF_VEFFECT_NO_SUCH_EFFECT_5986 (4791) not drawn";
	ExeCopy e;
	EXPECT(e.make());
	char tmp[MAX_PATH];
	GetTempPathA(MAX_PATH, tmp);
	const std::string log = std::string(tmp) + "c5_5986_" + std::to_string(GetCurrentProcessId()) + ".log";
	{
		UnitsOptions o;
		o.install = c5r::gamefs::fromUtf8(g_game);
		o.triggerLog = log;   // the stream is open from the start
		o.modelEffects = true;
		o.particles = true;
		CombatGame g;
		g.h.reset(new Host(e.in(TestEnvCombat(false, false, true)), o));
		g.h->port.players = {Player(0, 3, 5, 0), Player(1, 3, 5, 0)};
		g.h->u->poll();
		g.h->probe->waitPrecheck();
		EXPECT(g.h->probe->precheckPassed());
		g.units();
		g.h->u->feed(BatchOf({Ev(1, SrvFeed::kUnitCreated, 0, 1001, 7, 0, 22), Ev(2, SrvFeed::kUnitCreated, 1, 2001, 7, 0, 23)}));
		g.h->u->setDevice(g_dev);
		auto frames = [&](int n) {
			for(int k = 0; k < n; ++k)
			{
				g.draw();
				g.h->u->drawParticles(g_ctx, g.v.t.rtv, g.v.t.dsv, g.v.t.w, g.v.t.h, g.v.cam);
			}
		};
		frames(3);
		srveffects::TriggerStream* const ts = g.h->probe->triggerStream();
		EXPECT(ts && ts->particles() && ts->modelEffects());
		srveffects::SrvParticleScene* const p = ts->particles();
		c5r::effects::ModelEffectSet* const models = const_cast<c5r::effects::ModelEffectSet*>(ts->modelEffects());
		float cx = 0, cy = 0;
		cu::plotCentre(g.v.g, 2, 2, cx, cy);
		uint32_t handle = 0x59860001u;
		auto start = [&]() {   // one of each: the particles drawn, the model effect named in a line once its route is open
			c5r::effects::ParticleEffectStart s;
			s.handle = handle++;
			s.effect = "ART_DEF_VEFFECT_CANNON_SMOKE";
			s.world.m[12] = cx;
			s.world.m[13] = cy;
			s.duration = 1.0f;
			s.seed = 7;
			c5r::effects::ModelEffectStart m;
			m.handle = handle++;
			m.effect = "ART_DEF_VEFFECT_NO_SUCH_EFFECT_5986";
			m.world = s.world;
			m.lasting = true;
			models->start(m);
			return p->start(s) == c5r::effects::ParticleEffectSet::Result::Started;
		};
		EXPECT(e.away());
		EXPECT(start());
		frames(20);
		EXPECT(LogCount(kModels) == 1 && LogCount(kParticles) == 1 && p->counters().draws == 0);
		EXPECT(e.back());
		EventInside(g);
		EXPECT(start());
		frames(20);
		EXPECT(LogCount(kModels) == 1 && LogCount(kParticles) == 1 && LogCount(kUnknown) == 0 && p->counters().draws == 0);
		EXPECT(e.away());
		LoadInside(g);
		EXPECT(start());
		frames(20);
		EXPECT(LogCount(kModels) == 2 && LogCount(kParticles) == 2 && LogCount(kRetryLine) == 1 && p->counters().draws == 0);
		EXPECT(e.back());
		LoadInside(g);
		EXPECT(start());
		frames(20);
		EXPECT(LogCount(kModels) == 2 && LogCount(kParticles) == 2 && LogCount(kRetryLine) == 2);
		EXPECT(LogCount(kUnknown) == 1 && p->counters().draws > 0 && p->counters().drawFailed == 0);
		EXPECT(g.h->probe->triggerStream() == ts);
		std::string why;
		EXPECT(!g.h->u->failed(why));
	}
	DeleteFileA(log.c_str());
	return true;
}
