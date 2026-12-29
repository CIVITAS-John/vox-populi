// test_scene_units_leaderscreen.inc - ticket 5819 (route-s-outer-bound.md 15): a leader's screen. The EXE runs no world update while it
// is up and its fights stand; with a fight open the units' clock stands too (UnitsCamera::noWorld, UnitsStandClock) and goes on
// where it was. Written 2026-12-19 for this repository (GPL-3.0-or-later). Included by test_scene_units.cpp after the unseen
// cases (FightEndScene, GivenUpShell, AddCombat); the stand_* rows of kCases.

// The target's picture as one number (FNV-1a over its pixels), and whether anything is drawn in it.
uint64_t PictureHash(Target& t)
{
	D3D11_TEXTURE2D_DESC d;
	t.rt->GetDesc(&d);
	d.Usage = D3D11_USAGE_STAGING;
	d.BindFlags = 0;
	d.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
	ID3D11Texture2D* s = nullptr;
	if(FAILED(g_dev->CreateTexture2D(&d, nullptr, &s)))
		return 0;
	g_ctx->CopyResource(s, t.rt);
	D3D11_MAPPED_SUBRESOURCE m;
	uint64_t h = 1469598103934665603ull;
	if(SUCCEEDED(g_ctx->Map(s, 0, D3D11_MAP_READ, 0, &m)))
	{
		for(uint32_t y = 0; y < t.h; ++y)
			for(uint32_t x = 0; x < t.w; ++x)
			{
				uint32_t px;
				memcpy(&px, (const uint8_t*)m.pData + y * m.RowPitch + x * 4, 4);
				h = (h ^ px) * 1099511628211ull;
			}
		g_ctx->Unmap(s, 0);
	}
	s->Release();
	return h;
}

// A step the clock can hold exactly: the units' clock after a screen is then the same number as without one, to the last bit.
const double kStandStep = 31.25;
// Two fights of one AI turn as in RunUnseenFights, 32 frames a second, with a third unit that appears (and fades in) at map
// frame 45, after a screen before that frame. screen(n): how many frames of a leader's screen come before map frame n (counted from the fights' records on), stepMs
// apart (the first of them one normal frame after the map frame before it).
struct StandRun
{
	std::vector<VPTrigRecord> recs;   // every trigger record, its frame the map frame's number
	std::vector<uint64_t> pics;       // the picture of every map frame
	std::vector<std::string> ends;    // the two end lines without their frame numbers
	std::vector<int> endAt;           // the map frame each came after
	int screens = 0, inScreen = 0;    // frames of a leader's screen; records written in one
	int64_t standUs = 0, fightUs = 0, fightUsInScreen = 0;
	double inMs = 0;
	bool kill = false;   // in: the second fight kills the defender, whose removal comes in the same batch
};
bool RunStandFights(const std::function<int(int)>& screen, double stepMs, StandRun& out,
                    const std::function<void(FightEndScene&, int)>& atFrame = nullptr)
{
	UnitsOptions uo;
	static int s_n = 0;
	uo.triggerSection = L"Local\\VpTest5819-" + std::to_wstring(GetCurrentProcessId()) + L"-" + std::to_wstring(++s_n);
	g_log.clear();
	FightEndScene s(GivenUpEnv(), uo);
	EXPECT(s.h.probe->precheckPassed());
	s.h.port.units = {Rec(0, 1001, 7, 22, 1, cu::kFlagVisible, 0, 100, 1), Rec(1, 2001, 7, 23, 4, cu::kFlagVisible, 0, 100, 2)};
	s.h.u->feed(BatchOf({Ev(1, SrvFeed::kUnitCreated, 0, 1001, 7, 0, 22), Ev(2, SrvFeed::kUnitCreated, 1, 2001, 7, 0, 23)}));
	s.h.u->setDevice(g_dev);
	for(int k = 0; k < 40; ++k)
		s.draw();
	GivenUpShell shell;
	EXPECT(shell.open(uo.triggerSection));
	s.draw();
	const uint16_t aiTurn = (uint16_t)((kFightFlags & ~(SrvFeed::kCombatAttackerAdvances | SrvFeed::kCombatActiveTurn)) |
	                                   SrvFeed::kCombatDefenderRetaliates);
	s.h.port.units = {Rec(0, 1001, 7, 22, 1, cu::kFlagVisible, 20, 100, 8), Rec(1, 2001, 7, 23, 4, cu::kFlagVisible, 70, 100, 7)};
	if(out.kill)
		s.h.port.units.pop_back();
	SrvFeed::Batch b = BatchOf({});
	AddCombat(b, 3, 0, 1001, 1, 2001, aiTurn, 4301, 10, 40);
	b.events.push_back(Ev(4, SrvFeed::kUnitSetDamage, 1, 2001, 40, 0));
	b.events.push_back(Ev(5, SrvFeed::kUnitSetDamage, 0, 1001, 10, 0));
	AddCombat(b, 6, 0, 1001, 1, 2001, aiTurn, 4302, 20, out.kill ? 100 : 70);
	b.events.push_back(Ev(7, SrvFeed::kUnitSetDamage, 1, 2001, out.kill ? 100 : 70, 0));
	b.events.push_back(Ev(8, SrvFeed::kUnitSetDamage, 0, 1001, 20, 0));
	if(out.kill)
	{
		b.events.push_back(Ev(9, SrvFeed::kUnitDestroyedInCombat, 1, 2001));
		b.events.push_back(Ev(10, SrvFeed::kUnitDestroyed, 1, 2001));
	}
	s.h.u->feed(b);
	s.h.t = ceil(s.h.t);
	const auto draw = [&s](double ms) {
		const double t = s.h.t;
		s.draw();
		s.h.t = t + ms;
	};
	std::map<int64_t, int> mapFrame;   // the frame id of each map frame -> its number
	const auto ends = [&](int n) {
		const std::string e = s.logLine(out.ends.empty() ? "fight end (5117): seq 3 " : "fight end (5117): seq 6 ");
		if(!e.empty() && out.ends.size() < 2)
		{
			out.ends.push_back(e.substr(0, e.find(" (frames")));
			out.endAt.push_back(n);
		}
	};
	for(int n = 0; n < 900 && out.ends.size() < 2; ++n)
	{
		const int k = screen(n);
		if(k)
		{
			s.cam.noWorld = true;
			const int64_t us = VPTrigFightTime(shell.p);
			const double t0 = srvrender::QpcToMs(srvrender::Qpc());
			for(int i = 0; i < k; ++i)
			{
				draw(i + 1 < k ? stepMs : kStandStep);
				ends(-1 - n);
			}
			out.inMs += srvrender::QpcToMs(srvrender::Qpc()) - t0;
			s.cam.noWorld = false;
			out.screens += k;
			out.fightUsInScreen += VPTrigFightTime(shell.p) - us;
		}
		if(n == 45)
		{
			s.h.port.units.push_back(Rec(0, 1003, 7, 32, 3, cu::kFlagVisible, 0, 100, 12));
			s.h.u->feed(BatchOf({Ev(11, SrvFeed::kUnitCreated, 0, 1003, 7, 0, 32), Ev(12, SrvFeed::kUnitVisibility, 0, 1003, 1, FloatBits(0.5f))}));
		}
		if(atFrame)
			atFrame(s, n);
		mapFrame[s.cam.frameId] = n;
		draw(kStandStep);
		out.pics.push_back(PictureHash(s.t));
		ends(n);
	}
	for(int k = 0; k < 20; ++k)
	{
		mapFrame[s.cam.frameId] = 1000 + k;
		draw(kStandStep);
		out.pics.push_back(PictureHash(s.t));
	}
	out.fightUs = VPTrigFightTime(shell.p);
	out.standUs = VPTrigStandTime(shell.p);
	const uint64_t last = (uint64_t)VPTrigLoad64(&VPTRIG_SERVER(shell.p)->writeSeq);
	EXPECT(last > 0 && last < VPTRIG_CAPACITY);
	for(uint64_t q = 1; q <= last; ++q)
	{
		VPTrigRecord r;
		memcpy(&r, (const void*)VPTRIG_SLOT(shell.p, q), sizeof(r));
		const auto at = mapFrame.find(r.frameId);
		if(at == mapFrame.end() && r.frameId >= mapFrame.begin()->first)
			out.inScreen++;
		else if(at != mapFrame.end())
		{
			r.frameId = at->second;
			out.recs.push_back(r);
		}
	}
	return true;
}
// LOUD lines, but for the one these small test databases always give (they have no Terrains table).
size_t LoudLines()
{
	return LogCount("LOUD") - LogCount("the plots' tags not read");
}
bool SameRecords(const StandRun& a, const StandRun& b)
{
	return a.recs.size() == b.recs.size() && !a.recs.empty() && memcmp(&a.recs[0], &b.recs[0], a.recs.size() * sizeof(VPTrigRecord)) == 0;
}
size_t SamePictures(const StandRun& a, const StandRun& b)   // the number of the first that differs, or the size
{
	size_t i = 0;
	while(i < a.pics.size() && i < b.pics.size() && a.pics[i] == b.pics[i])
		++i;
	return i;
}

// The screen opens when the fights' records are in and none has begun, for 60 s and for 9 min; in the middle of the first
// fight for 5 s; eighteen short ones one after the other. Each time nothing happens behind it, and then every record and every
// picture of the map is the same as without it, byte for byte: no time is lost, gained or caught up, for the fights, the
// figures that stand and the one that fades in.
bool CaseStandSame()
{
	struct Shape
	{
		const char* name;
		std::function<int(int)> screen;
		double stepMs;
		double us;   // what the section must tell
	};
	const double f = kStandStep;
	const Shape shapes[] = {{"none", [](int) { return 0; }, f, 0},
	                        {"60 s from the start", [](int n) { return n == 1 ? 1920 : 0; }, f, 60000e3},
	                        {"9 min from the start", [](int n) { return n == 1 ? 540 : 0; }, 1000, (f + 539 * 1000.0) * 1e3},
	                        {"left after 0.3 s", [](int n) { return n == 1 ? 10 : 0; }, f, 10 * f * 1e3},
	                        {"5 s in the first fight", [](int n) { return n == 45 ? 160 : 0; }, f, 5000e3},
	                        {"in and out", [](int n) { return n % 7 == 3 && n < 126 ? 5 : 0; }, f, 18 * 5 * f * 1e3}};
	StandRun first;
	for(const Shape& sh : shapes)
	{
		StandRun r;
		EXPECT(RunStandFights(sh.screen, sh.stepMs, r));
		const size_t same = r.screens ? SamePictures(first, r) : r.pics.size();
		printf("stand_same %s: %d frames of a screen (%.2f ms each), %zu records, %d in a screen, %zu of %zu pictures the same, stood %.3f s\n",
		       sh.name, r.screens, r.screens ? r.inMs / r.screens : 0.0, r.recs.size(), r.inScreen, same, r.pics.size(), r.standUs / 1e6);
		for(const std::string& e : r.ends)
			printf("  %s\n", e.c_str());
		EXPECT(r.ends.size() == 2 && r.ends[0].find("Natural") != std::string::npos && r.ends[1].find("Natural") != std::string::npos);
		EXPECT(fabs((double)r.standUs - sh.us) < 2000.0);   // whole microseconds, frame by frame
		EXPECT(LoudLines() == 0);
		if(!r.screens)
		{
			first = r;
			size_t changes = 0;
			for(size_t i = 1; i < r.pics.size(); ++i)
				changes += r.pics[i] != r.pics[i - 1];
			EXPECT(r.recs.size() > 4 && changes > r.pics.size() / 2);   // the pictures show the motion
			continue;
		}
		EXPECT(r.inScreen == 0 && r.fightUsInScreen == 0);
		EXPECT(r.ends == first.ends && r.endAt == first.endAt && r.fightUs == first.fightUs);
		EXPECT(SameRecords(first, r));
		EXPECT(same == first.pics.size() && r.pics.size() == first.pics.size());
		int lines = 0;
		for(const std::string& l : g_log)
			lines += l.find("the fights stood for") != std::string::npos;
		EXPECT(lines == (sh.screen(3) ? 18 : 1));
	}
	return true;
}

// A unit that dies behind the screen: the second fight kills it and its removal comes with it, then the screen opens, before the
// fights or in the second one: it dies after the screen as without one, the same records and pictures.
bool CaseStandKill()
{
	StandRun base;
	base.kill = true;
	EXPECT(RunStandFights([](int) { return 0; }, kStandStep, base));
	EXPECT(base.ends.size() == 2);
	for(const int at : {1, base.endAt[0] + 40})
	{
		StandRun r;
		r.kill = true;
		EXPECT(RunStandFights([at](int n) { return n == at ? 960 : 0; }, kStandStep, r));
		const size_t same = SamePictures(base, r);
		printf("stand_kill: a screen of 30 s before map frame %d: %zu records, %d in the screen, %zu of %zu pictures the same\n", at,
		       r.recs.size(), r.inScreen, same, r.pics.size());
		EXPECT(r.inScreen == 0 && r.fightUsInScreen == 0 && r.ends == base.ends && r.endAt == base.endAt && LoudLines() == 0);
		EXPECT(SameRecords(base, r) && same == base.pics.size() && r.pics.size() == base.pics.size());
	}
	return true;
}

// The records come while the screen is up (the player's first strike of a war): no fight begins behind it, both are fought after.
bool CaseStandLateRecords()
{
	StandRun base, r;
	EXPECT(RunStandFights([](int) { return 0; }, kStandStep, base));
	EXPECT(RunStandFights([](int n) { return n == 0 ? 300 : 0; }, kStandStep, r));
	printf("stand_late_records: %zu and %zu records, %d in the screen; the fights end at map frame %d and %d, without it at %d and %d\n",
	       base.recs.size(), r.recs.size(), r.inScreen, r.endAt.empty() ? -1 : r.endAt[0], r.endAt.size() < 2 ? -1 : r.endAt[1],
	       base.endAt.empty() ? -1 : base.endAt[0], base.endAt.size() < 2 ? -1 : base.endAt[1]);
	// A fight begins the frame after its record and the screen's first frame has taken the records, so the first ends one map frame
	// sooner; the second one's length hangs on where the figures' idle motion is then: a frame more or less.
	EXPECT(r.inScreen == 0 && r.fightUsInScreen == 0 && LoudLines() == 0);
	EXPECT(r.endAt.size() == 2 && r.endAt[0] == base.endAt[0] - 1 && abs(r.endAt[1] - base.endAt[1]) <= 1 && r.ends[0] == base.ends[0]);
	EXPECT(r.ends[1].find("Natural") != std::string::npos);
	const auto ownerEnds = [](const StandRun& s) {
		return std::count_if(s.recs.begin(), s.recs.end(), [](const VPTrigRecord& q) { return q.kind == VPTRIG_OWNER_END; });
	};
	EXPECT(ownerEnds(r) == ownerEnds(base) && r.recs[0].kind == base.recs[0].kind && r.recs[0].frameId == base.recs[0].frameId - 1);
	return true;
}

// A screen left open: after 10 min the fights go on unseen, one plain line; the next screen stands again.
bool CaseStandBound()
{
	StandRun r;
	EXPECT(RunStandFights([](int n) { return n == 30 ? 3600 : 0; }, 1000, r));
	EXPECT(r.ends.size() == 2 && r.endAt[0] == -31 && r.endAt[1] == -31);   // both behind the screen
	EXPECT(r.standUs > 599e6 && r.standUs <= 601e6);
	EXPECT(LogCount("the fights go on unseen") == 1 && LoudLines() == 0);
	UnitsStandClock c;   // the clock alone: the bound is one stretch's, the time before stays
	double raw = 5000;
	EXPECT(c.take(raw, false, true) == 5000 && c.step() == 0);
	for(int i = 0; i < 700; ++i)
		c.take(raw += 1000, true, true);
	EXPECT(c.take(raw, true, true) == 5000 + 100000.0 && c.step() == 0);
	EXPECT(c.take(raw += 20, false, true) == 5000 + 100020.0);
	EXPECT(c.take(raw += 1000, true, true) == 5000 + 100020.0 && c.step() == 1000);
	EXPECT(c.take(raw - 500, true, true) <= 5000 + 100020.0 && c.step() == 0);   // a clock that goes back stands nobody
	return true;
}

// No fight: the units go on behind the screen as before (the clock, the word and the log untouched). And the fight options of a
// live change that wait for a fight wait for it behind the screen too, without a word after 60 s, and act once it has ended.
bool CaseStandOthers()
{
	UnitsOptions uo;
	uo.triggerSection = L"Local\\VpTest5819o-" + std::to_wstring(GetCurrentProcessId());
	g_log.clear();
	{
		FightEndScene s(GivenUpEnv(), uo);
		s.h.port.units = {Rec(0, 1001, 7, 22, 1, cu::kFlagVisible, 0, 100, 1)};
		s.h.u->feed(BatchOf({Ev(1, SrvFeed::kUnitCreated, 0, 1001, 7, 0, 22)}));
		s.h.u->setDevice(g_dev);
		for(int k = 0; k < 40; ++k)
			s.draw();
		GivenUpShell shell;
		EXPECT(shell.open(uo.triggerSection));
		s.draw();
		const int64_t us = VPTrigFightTime(shell.p);
		s.cam.noWorld = true;
		for(int k = 0; k < 60; ++k)
			s.draw();
		EXPECT(VPTrigStandTime(shell.p) == 0 && VPTrigFightTime(shell.p) - us > 1900000);
		s.cam.noWorld = false;
		s.draw();
		for(const std::string& l : g_log)
			EXPECT(l.find("leader's screen") == std::string::npos);
	}
	StandRun r;
	EXPECT(RunStandFights([](int n) { return n == 30 ? 90 : 0; }, 1000, r, [](FightEndScene& s, int n) {
		if(n != 20)
			return;
		UnitsOptions live;
		live.quickCombat = 1;
		s.h.u->liveOptions(live, SrvOptions(), true, true, false);
	}));
	size_t waits = 0, acts = 0, stood = 0;
	for(size_t i = 0; i < g_log.size(); ++i)
	{
		if(g_log[i].find("the fight options wait until") != std::string::npos)
			waits = i + 1;
		if(g_log[i].find("the fights stood for") != std::string::npos)
			stood = i + 1;
		if(g_log[i].find("fight options in force") != std::string::npos)
			acts = i + 1;
	}
	EXPECT(waits && stood > waits && acts > stood && LoudLines() == 0);
	EXPECT(r.ends.size() == 2 && r.inScreen == 0);
	return true;
}
