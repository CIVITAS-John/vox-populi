// test_scene_units_smoke.inc - ticket 4989 (epic 0455, AircraftDamageSmoke; research/05-graphics-composition/
// extras-units.md 4989): a unit extra's own particles (UnitOverride::smoke) through UnitsHost as the product calls it,
// with render_particles = 0. Written 2026-12-08 for this repository (GPL-3.0-or-later). Included by test_scene_units.cpp
// after test_scene_units_particles.inc (its TestEnvCombat, Target, LookAt, Grid); its cases are the extras_smoke rows of
// kCases.

// A stand-in for the extras module (this test does not link server/src/extras/units/): it smokes the units named in `ids`
// (UnitOverride::smoke) and asks for `effect` while `wants`
struct SmokeStandIn : UnitsExtras
{
	std::set<int32_t> ids;
	bool wants = true;
	std::string effect = "ART_DEF_VEFFECT_TRAIL_PLANE_DEATH_02";   // srvextras::kDamageSmokeEffect
	void setLog(UnitsExtrasLogFn, void*) override {}
	void configure(const Vp64Opt::Options&, bool) override {}
	bool anyOn() const override { return true; }
	size_t inEffect() const override { return 1; }
	void onBatch(const SrvFeed::Batch&) override {}
	void beginFrame(const UnitExtrasFrame&) override {}
	void unit(const UnitExtraUnit& u, UnitOverride& io) override { io.smoke = u.rec && ids.count(u.rec->id) != 0; }
	bool animating() const override { return false; }
	void countsText(char* out, size_t n) const override
	{
		if(n)
			out[0] = 0;
	}
	bool wantsParticles() const override { return wants; }
	const char* particleEffect() const override { return wants ? effect.c_str() : nullptr; }
};

// Ticket 5424 (epic 0042, 2026-12-10; effects-server.md 7.3): 4794's TEST ONLY switches VP64_TEST_PARTICLE_STATS and
// VP64_TEST_PARTICLE_NODRAW are 4790's scene's only. The extras' scene beside it never opens the stats file and draws as
// without NODRAW. Three runs of one smoking unit, each 60 frames from the smoke's first frame: (1) both unset,
// render_particles 0; (2) both set, render_particles 0 (no 4790 scene): no file, the extras' draws and quads equal (1)'s;
// (3) both set, render_particles 1 with one particle-only VisEffect in 4790's scene: that scene honours both (its stats
// file with one header, its own I line and none of the smoke's; nothing drawn), the extras' scene as in (1). Fails while
// every SrvParticleScene reads the two variables. Called from CaseExtrasSmoke (its row in kCases).
namespace t5424 {
struct Run
{
	bool xStats = true, xNoDraw = true, pScene = false, pStats = false, pNoDraw = false, pStarted = false, existed = false;
	uint64_t xDraws = 0, xQuads = 0, xStatsLines = 0, pDraws = 0, pStatsLines = 0;
	std::string file;
	size_t xSwitchLines = 0, pSwitchLines = 0;   // the trace lines 'particle stats (4794)' of each scene
};

static bool RunOne(bool particles, const char* statsPath, Run& r)
{
	char tmp[MAX_PATH];
	GetTempPathA(MAX_PATH, tmp);
	UnitsOptions uo;
	uo.triggerLog = std::string(tmp) + "c5_5424_" + std::to_string(GetCurrentProcessId()) + ".log";
	uo.install = c5r::gamefs::fromUtf8(g_game);
	uo.particles = particles;
	const size_t logAt = g_log.size();
	t4794::EnvGuard env(statsPath, statsPath != nullptr);   // both set, or both unset
	if(statsPath)
		DeleteFileA(statsPath);
	{
		Host h(TestEnvCombat(false, false, true), uo);
		SmokeStandIn* x = new SmokeStandIn();
		x->ids = {1001};
		h.probe->attachExtras(std::unique_ptr<UnitsExtras>(x), Vp64Opt::Options(), true);
		h.u->poll();
		h.probe->waitPrecheck();
		EXPECT(h.probe->precheckPassed());
		Target t;
		const c5r::heightfield::HeightGrid g = Grid();
		float cx = 0, cy = 0;
		cu::plotCentre(g, 2, 2, cx, cy);
		UnitsCamera cam = LookAt(cx, cy);
		auto frame = [&]() {   // as Scene::draw
			t.clear();
			h.u->drawScene(g_ctx, t.rtv, t.dsv, t.w, t.h, cam, &g);
			h.u->drawParticles(g_ctx, t.rtv, t.dsv, t.w, t.h, cam);
			h.t += 1000.0 / 30.0;
			cam.frameId++;
		};
		h.port.units = {Rec(0, 1001, 7, 22, 1, cu::kFlagVisible, 60, 100, 1)};
		h.u->feed(BatchOf({Ev(1, SrvFeed::kUnitCreated, 0, 1001, 7, 0, 22)}));
		h.u->setDevice(g_dev);
		frame();
		srveffects::TriggerStream* ts = h.probe->triggerStream();
		EXPECT(ts);
		srveffects::SrvParticleScene* xs = ts->extraParticles();
		srveffects::SrvParticleScene* p = ts->particles();
		r.pScene = p != nullptr;
		EXPECT(xs);
		r.xStats = xs->statsOn();
		r.xNoDraw = xs->noDraw();
		if(p)
		{
			r.pStats = p->statsOn();
			r.pNoDraw = p->noDraw();
			c5r::effects::ParticleEffectStart s;
			s.handle = 0x54240001u;
			s.effect = "ART_DEF_VEFFECT_CANNON_SMOKE";
			s.world.m[12] = cx;
			s.world.m[13] = cy;
			s.duration = 1.0f;
			s.seed = 7;
			r.pStarted = p->start(s) == c5r::effects::ParticleEffectSet::Result::Started;
		}
		for(int i = 0; i < 90 && xs->set().instances().empty(); ++i)   // until the unit is prepared and smokes
			frame();
		EXPECT(!xs->set().instances().empty());
		for(int i = 0; i < 60; ++i)
			frame();
		r.xDraws = xs->counters().draws;
		r.xQuads = xs->counters().quads;
		r.xStatsLines = xs->statsLines();
		if(p)
		{
			r.pDraws = p->counters().draws;
			r.pStatsLines = p->statsLines();
		}
	}
	DeleteFileA(uo.triggerLog.c_str());
	for(size_t i = logAt; i < g_log.size(); ++i)
		if(g_log[i].find("particle stats (4794)") != std::string::npos)
			++(g_log[i].find("extras particles (4989)") != std::string::npos ? r.xSwitchLines : r.pSwitchLines);
	if(statsPath)
	{
		FILE* f = fopen(statsPath, "rb");
		r.existed = f != nullptr;
		if(f)
		{
			char buf[4096];
			size_t n;
			while((n = fread(buf, 1, sizeof(buf), f)) > 0)
				r.file.append(buf, n);
			fclose(f);
		}
		DeleteFileA(statsPath);
	}
	return true;
}
}  // namespace t5424

static bool CaseExtrasSwitches5424()
{
	char tmp[MAX_PATH];
	GetTempPathA(MAX_PATH, tmp);
	const std::string path = std::string(tmp) + "c5_5424_stats_" + std::to_string(GetCurrentProcessId()) + ".tsv";
	t5424::Run off, set0, set1;
	if(!t5424::RunOne(false, nullptr, off) || !t5424::RunOne(false, path.c_str(), set0) ||
	   !t5424::RunOne(true, path.c_str(), set1))
		return false;
	size_t heads = 0, ownI = 0, otherI = 0, lines = 0;
	for(const std::string& l : t4794::Lines(set1.file))
	{
		++lines;
		heads += l[0] == '#' ? 1 : 0;
		if(l[0] == 'I')
			++(l.find("\t54240001\tART_DEF_VEFFECT_CANNON_SMOKE\t") != std::string::npos ? ownI : otherI);
	}
	const t5424::Run* const runs[3] = {&off, &set0, &set1};
	const char* const names[3] = {"unset, key 0", "set, key 0", "set, key 1"};
	for(int i = 0; i < 3; ++i)
		printf("extras_switches_5424 (%s): extras stats %d, nodraw %d, draws %llu, quads %llu, stats lines %llu, switch lines "
		       "%zu; 4790 scene %d, stats %d, nodraw %d, draws %llu, stats lines %llu, switch lines %zu; file %d\n",
		       names[i], runs[i]->xStats ? 1 : 0, runs[i]->xNoDraw ? 1 : 0, (unsigned long long)runs[i]->xDraws,
		       (unsigned long long)runs[i]->xQuads, (unsigned long long)runs[i]->xStatsLines, runs[i]->xSwitchLines,
		       runs[i]->pScene ? 1 : 0, runs[i]->pStats ? 1 : 0, runs[i]->pNoDraw ? 1 : 0,
		       (unsigned long long)runs[i]->pDraws, (unsigned long long)runs[i]->pStatsLines, runs[i]->pSwitchLines,
		       runs[i]->existed ? 1 : 0);
	printf("extras_switches_5424 file (set, key 1): lines %zu, headers %zu, 4790's I lines %zu, other I lines %zu\n", lines,
	       heads, ownI, otherI);
	// (1) the reference: the smoke draws, nothing of the switches
	EXPECT(off.xDraws > 0 && off.xQuads > 0 && !off.xStats && !off.xNoDraw && !off.pScene);
	// (2) the extras' scene alone: neither switch
	EXPECT(!set0.pScene && !set0.xStats && !set0.xNoDraw && !set0.existed && set0.xStatsLines == 0);
	EXPECT(set0.xDraws == off.xDraws && set0.xQuads == off.xQuads);
	// (3) both scenes: 4790's honours both, the extras' neither
	EXPECT(set1.pScene && set1.pStarted && set1.pStats && set1.pNoDraw && set1.pDraws == 0 && set1.pStatsLines > 0);
	EXPECT(!set1.xStats && !set1.xNoDraw && set1.xStatsLines == 0 && set1.xSwitchLines == 0 && set1.pSwitchLines == 2);
	EXPECT(set1.xDraws == off.xDraws && set1.xQuads == off.xQuads);
	EXPECT(set1.existed && heads == 1 && ownI == 1 && otherI == 0 && lines == set1.pStatsLines);
	return true;
}

// On: the trigger stream (open by a log, render_particles 0) opens the extras' scene for the extra's effect (no divert:
// particles() stays null); a smoking unit at the plot the camera looks at gets one instance, which the frames draw
// (draws > 0, quads > 0, the counters line); when the unit stops smoking its instance stops and dies out. Fails while
// nothing makes or draws the extras' scene.
bool CaseExtrasSmoke()
{
	char tmp[MAX_PATH];
	GetTempPathA(MAX_PATH, tmp);
	UnitsOptions uo;
	uo.triggerLog = std::string(tmp) + "c5_4989_" + std::to_string(GetCurrentProcessId()) + ".log";
	uo.install = c5r::gamefs::fromUtf8(g_game);
	uo.particles = false;   // render_particles at its default: only the extra's own instances
	srveffects::ParticleSceneCounters k;
	uint64_t frames = 0, liveAfterStop = 1;
	int steadyLines = -1;
	size_t stopLines = 0;
	bool stopLineStops = false;
	bool scene = false, stream = false, divert = true, wants = false;
	std::string loud;
	{
		Host h(TestEnvCombat(false, false, true), uo);
		SmokeStandIn* x = new SmokeStandIn();
		x->ids = {1001};
		h.probe->attachExtras(std::unique_ptr<UnitsExtras>(x), Vp64Opt::Options(), true);
		wants = h.u->extraParticles();
		h.u->poll();
		h.probe->waitPrecheck();
		EXPECT(h.probe->precheckPassed());
		Target t;
		const c5r::heightfield::HeightGrid g = Grid();
		float cx = 0, cy = 0;
		cu::plotCentre(g, 2, 2, cx, cy);
		UnitsCamera cam = LookAt(cx, cy);
		auto frame = [&]() {   // as Scene::draw: the units' scene pass, then the particles (srv_render_scene.cpp's gate)
			t.clear();
			h.u->drawScene(g_ctx, t.rtv, t.dsv, t.w, t.h, cam, &g);
			if(uo.particles || h.u->extraParticles())
				h.u->drawParticles(g_ctx, t.rtv, t.dsv, t.w, t.h, cam);
			h.t += 1000.0 / 30.0;
			cam.frameId++;
			frames++;
		};
		h.port.units = {Rec(0, 1001, 7, 22, 1, cu::kFlagVisible, 60, 100, 1)};
		h.u->feed(BatchOf({Ev(1, SrvFeed::kUnitCreated, 0, 1001, 7, 0, 22)}));
		h.u->setDevice(g_dev);
		frame();
		srveffects::TriggerStream* ts = h.probe->triggerStream();
		stream = ts != nullptr;
		EXPECT(ts);
		divert = ts->particles() != nullptr;
		srveffects::SrvParticleScene* p = ts->extraParticles();
		scene = p != nullptr;
		for(int i = 0; i < 90 && p && p->counters().draws == 0; ++i)
			frame();
		if(p)
			k = p->counters();
		// 12 s of steady smoking (moves, draws and quads grow every frame): no new counters line (lead-0042 #36449 (1))
		const size_t linesSteady0 = LogCount("units: extras particles (4989): smoking");
		for(const double t0 = h.t; p && h.t - t0 < 12000.0;)
			frame();
		steadyLines = static_cast<int>(LogCount("units: extras particles (4989): smoking") - linesSteady0);
		// the unit stops smoking: its instance stops, its particles die out, the set empties
		x->ids.clear();
		for(int i = 0; i < 300 && p && !p->set().instances().empty(); ++i)
			frame();
		liveAfterStop = p ? p->set().instances().size() : 1;
		// the stop is a change of the smoking set: a counters line with 'smoking 0' and 'stops 1' follows within 10 s (live
		// look 2026-12-09: a stop's size -1 and stops +1 summed to the same signature, so the line never came)
		for(const double t0 = h.t; p && h.t - t0 < 11000.0 && LogCount("smoking 0, starts 1, moves") == 0;)
			frame();
		stopLines = LogCount("units: extras particles (4989): smoking 0, starts 1, moves");
		stopLineStops = LogCount("units: extras particles (4989): smoking 0, starts 1, moves") > 0 &&
		                LogCount(", stops 1, refused 0,") > 0;
		for(const std::string& l : g_log)
			if(l.find("LOUD") != std::string::npos && l.find("4989") != std::string::npos)
				loud = l;
	}
	DeleteFileA(uo.triggerLog.c_str());
	printf("extras_smoke: wants %d, stream %d, divert %d, scene %d, frames %llu: draws %llu, quads %llu, draw failed %llu, "
	       "live after the stop %zu%s%s\n",
	       wants ? 1 : 0, stream ? 1 : 0, divert ? 1 : 0, scene ? 1 : 0, (unsigned long long)frames,
	       (unsigned long long)k.draws, (unsigned long long)k.quads, (unsigned long long)k.drawFailed, (size_t)liveAfterStop,
	       loud.empty() ? "" : "\n  ", loud.c_str());
	EXPECT(wants && stream && !divert && scene);
	EXPECT(LogCount("units: extras particles (4989): on, ART_DEF_VEFFECT_TRAIL_PLANE_DEATH_02 drawn by the server") == 1);
	EXPECT(LogCount("units: particles (4790)") == 0);   // render_particles 0: nothing of 4790's route
	EXPECT(loud.empty());
	EXPECT(k.draws > 0 && k.quads > 0 && k.drawFailed == 0);
	EXPECT(liveAfterStop == 0);
	EXPECT(LogCount("units: extras particles (4989): smoking") >= 1);
	printf("extras_smoke: counters lines in 12 s of steady smoking %d (0 expected)\n", steadyLines);
	EXPECT(steadyLines == 0);
	printf("extras_smoke: counters lines after the stop with 'smoking 0, starts 1' %zu (1 expected), 'stops 1' %d\n", stopLines,
	       stopLineStops ? 1 : 0);
	EXPECT(stopLines == 1 && stopLineStops);
	return CaseExtrasSwitches5424();   // ticket 5424: the extras' scene and 4794's TEST ONLY switches
}

// Off: no extra wanting particles (none attached, or one that does not ask): no extras scene, no 4989 line, and the
// scene's gate (extraParticles) false; an effect that is not in the install: one LOUD line, no scene, no draw
bool CaseExtrasSmokeOff()
{
	char tmp[MAX_PATH];
	GetTempPathA(MAX_PATH, tmp);
	UnitsOptions uo;
	uo.triggerLog = std::string(tmp) + "c5_4989o_" + std::to_string(GetCurrentProcessId()) + ".log";
	uo.install = c5r::gamefs::fromUtf8(g_game);
	for(int arm = 0; arm < 3; ++arm)
	{
		g_log.clear();
		Host h(TestEnvCombat(false, false, true), uo);
		SmokeStandIn* x = nullptr;
		if(arm >= 1)
		{
			x = new SmokeStandIn();
			x->ids = {1001};
			x->wants = arm == 2;
			if(arm == 2)
				x->effect = "ART_DEF_VEFFECT_NOT_IN_ANY_INSTALL_4989";
			h.probe->attachExtras(std::unique_ptr<UnitsExtras>(x), Vp64Opt::Options(), true);
		}
		EXPECT(h.u->extraParticles() == (arm == 2));
		h.u->poll();
		h.probe->waitPrecheck();
		EXPECT(h.probe->precheckPassed());
		Target t;
		const c5r::heightfield::HeightGrid g = Grid();
		float cx = 0, cy = 0;
		cu::plotCentre(g, 2, 2, cx, cy);
		UnitsCamera cam = LookAt(cx, cy);
		h.port.units = {Rec(0, 1001, 7, 22, 1, cu::kFlagVisible, 60, 100, 1)};
		h.u->feed(BatchOf({Ev(1, SrvFeed::kUnitCreated, 0, 1001, 7, 0, 22)}));
		h.u->setDevice(g_dev);
		for(int i = 0; i < 5; ++i)
		{
			t.clear();
			h.u->drawScene(g_ctx, t.rtv, t.dsv, t.w, t.h, cam, &g);
			if(h.u->extraParticles())
				h.u->drawParticles(g_ctx, t.rtv, t.dsv, t.w, t.h, cam);
			h.t += 1000.0 / 30.0;
			cam.frameId++;
		}
		srveffects::TriggerStream* ts = h.probe->triggerStream();
		EXPECT(ts && !ts->extraParticles() && !ts->particles());
		if(arm < 2)
			EXPECT(LogCount("4989") == 0);
		else
			EXPECT(LogCount("LOUD: units: extras particles (4989): ART_DEF_VEFFECT_NOT_IN_ANY_INSTALL_4989 is not drawn:") == 1 &&
			       LogCount("4989") == 1);
	}
	DeleteFileA(uo.triggerLog.c_str());
	return true;
}
