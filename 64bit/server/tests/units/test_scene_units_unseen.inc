// test_scene_units_unseen.inc - ticket 5806 (route-s-outer-bound.md 14): the strategic view. While a fight is open the units'
// frame is closed without a picture (SceneUnits::closeUnseen), so that the fight goes on as on the map. Written 2026-12-19 for
// this repository (GPL-3.0-or-later). Included by test_scene_units.cpp after the framestep cases; the unseen_* rows of kCases.

// Two fights of one AI turn (1001 strikes 2001 twice, both live; the second waits for the first), 30 frames a second. `hidden`
// says of each frame, counted from the first fight's record, whether the strategic view is open in it.
struct UnseenRun
{
	std::vector<std::string> ends;   // the two end lines
	std::vector<int> endFrames;
	int closed = 0;                  // frames closed without a picture
	bool badWord = false;            // the section's unseen frame is not the one just closed, or moved in a drawn frame
	bool badWant = false;            // fightWaits was wrong before the records, with a fight open, or after the ends
	double ms = 0;
};
bool RunUnseenFights(const UnitsOptions& uo, const std::function<bool(int)>& hidden, UnseenRun& out)
{
	FightEndScene s(GivenUpEnv(), uo);
	EXPECT(s.h.probe->precheckPassed());
	s.h.port.units = {Rec(0, 1001, 7, 22, 1, cu::kFlagVisible, 0, 100, 1), Rec(1, 2001, 7, 23, 4, cu::kFlagVisible, 0, 100, 2)};
	s.h.u->feed(BatchOf({Ev(1, SrvFeed::kUnitCreated, 0, 1001, 7, 0, 22), Ev(2, SrvFeed::kUnitCreated, 1, 2001, 7, 0, 23)}));
	s.h.u->setDevice(g_dev);
	for(int k = 0; k < 40; ++k)
		s.draw();
	GivenUpShell shell;
	if(!uo.triggerSection.empty())
	{
		EXPECT(shell.open(uo.triggerSection));
		s.draw();
	}
	out.badWant = s.h.u->fightWaits();
	const uint16_t aiTurn = (uint16_t)((kFightFlags & ~(SrvFeed::kCombatAttackerAdvances | SrvFeed::kCombatActiveTurn)) |
	                                   SrvFeed::kCombatDefenderRetaliates);
	s.h.port.units = {Rec(0, 1001, 7, 22, 1, cu::kFlagVisible, 20, 100, 8), Rec(1, 2001, 7, 23, 4, cu::kFlagVisible, 70, 100, 7)};
	SrvFeed::Batch b = BatchOf({});
	AddCombat(b, 3, 0, 1001, 1, 2001, aiTurn, 4301, 10, 40);
	b.events.push_back(Ev(4, SrvFeed::kUnitSetDamage, 1, 2001, 40, 0));
	b.events.push_back(Ev(5, SrvFeed::kUnitSetDamage, 0, 1001, 10, 0));
	AddCombat(b, 6, 0, 1001, 1, 2001, aiTurn, 4302, 20, 70);
	b.events.push_back(Ev(7, SrvFeed::kUnitSetDamage, 1, 2001, 70, 0));
	b.events.push_back(Ev(8, SrvFeed::kUnitSetDamage, 0, 1001, 20, 0));
	s.h.u->feed(b);
	for(int n = 0; n < 900 && out.ends.size() < 2; ++n)
	{
		out.badWant = out.badWant || !s.h.u->fightWaits();
		const int64_t before = shell.p ? VPTRIG_SERVER(shell.p)->unseenFrameId : 0;
		if(hidden(n))
		{
			s.cam.nowMs = s.h.t;   // the pass's clock, as the host gives it (the fixture's, which draw() leaves to the scene)
			const double t0 = srvrender::QpcToMs(srvrender::Qpc());
			EXPECT(s.h.u->closeUnseen(s.cam, &s.g));
			out.ms += srvrender::QpcToMs(srvrender::Qpc()) - t0;
			s.cam.nowMs = -1;
			out.badWord = out.badWord || (shell.p && VPTRIG_SERVER(shell.p)->unseenFrameId != s.cam.frameId);
			s.h.t += 1000.0 / 30.0;
			s.cam.frameId++;
			out.closed++;
		}
		else
		{
			s.draw();
			out.badWord = out.badWord || (shell.p && VPTRIG_SERVER(shell.p)->unseenFrameId != before);
		}
		const std::string e = s.logLine(out.ends.empty() ? "fight end (5117): seq 3 " : "fight end (5117): seq 6 ");
		if(!e.empty())
		{
			out.ends.push_back(e);
			out.endFrames.push_back(n);
		}
	}
	out.badWant = out.badWant || s.h.u->fightWaits();
	for(int k = 0; k < 20; ++k)   // the ends of what they started, on the map
		s.draw();
	return true;
}

// The same two fights on the map throughout; with the view opened in the middle of the first one and closed in the second; with
// it open from before the first record on; in and out of it every 7 frames. Each time the trigger records (every sound, effect
// and end with its frame) are the same, byte for byte, and so are the end lines: no time is lost, gained or counted twice.
bool CaseUnseenSameRecords()
{
	char tmp[MAX_PATH] = "";
	GetTempPathA(MAX_PATH, tmp);
	const std::function<bool(int)> hidden[] = {[](int) { return false; }, [](int n) { return n >= 30 && n < 150; }, [](int) { return true; },
	                                           [](int n) { return n / 7 % 2 == 1; }};
	std::string want;
	UnseenRun first;
	for(size_t i = 0; i < sizeof(hidden) / sizeof(hidden[0]); ++i)
	{
		UnitsOptions uo;
		uo.triggerLog = std::string(tmp) + "c5_5806_" + std::to_string(GetCurrentProcessId()) + ".log";
		g_log.clear();
		UnseenRun r;
		EXPECT(RunUnseenFights(uo, hidden[i], r));
		std::string got;
		if(FILE* f = fopen(uo.triggerLog.c_str(), "rb"))
		{
			char buf[65536];
			size_t k;
			while((k = fread(buf, 1, sizeof(buf), f)) > 0)
				got.append(buf, k);
			fclose(f);
		}
		DeleteFileA(uo.triggerLog.c_str());
		printf("unseen_same_records %zu: %d frames without a picture (%.2f ms each), %zu bytes of records\n", i, r.closed,
		       r.closed ? r.ms / r.closed : 0.0, got.size());
		for(const std::string& e : r.ends)
			printf("  %s\n", e.c_str());
		EXPECT(r.ends.size() == 2 && r.ends[0].find("Natural") != std::string::npos && r.ends[1].find("Natural") != std::string::npos);
		EXPECT(!r.badWant);
		if(i == 0)
		{
			want = got;
			first = r;
			EXPECT(got.size() > VPTRIG_RECORD_BYTES && r.closed == 0);
			continue;
		}
		EXPECT(r.closed > 60 && r.endFrames == first.endFrames && r.ends == first.ends && got == want);
	}
	return true;
}

// The section's word: each frame closed without a picture writes its id, a drawn frame leaves it, so it only grows. An attack
// not shown to the player (the visualise flag clear) asks for no frame, and no frame is closed without a height grid.
bool CaseUnseenWord()
{
	UnitsOptions uo;
	uo.triggerSection = L"Local\\VpTest5806-" + std::to_wstring(GetCurrentProcessId());
	g_log.clear();
	UnseenRun r;
	EXPECT(RunUnseenFights(uo, [](int n) { return n / 20 % 2 == 1; }, r));
	EXPECT(r.ends.size() == 2 && r.closed > 60 && !r.badWord && !r.badWant);
	FightEndScene s(GivenUpEnv(), uo);
	s.h.port.units = {Rec(0, 1001, 7, 22, 1, cu::kFlagVisible, 0, 100, 1), Rec(1, 2001, 7, 23, 4, cu::kFlagVisible, 0, 100, 2)};
	s.h.u->feed(BatchOf({Ev(1, SrvFeed::kUnitCreated, 0, 1001, 7, 0, 22), Ev(2, SrvFeed::kUnitCreated, 1, 2001, 7, 0, 23)}));
	s.h.u->setDevice(g_dev);
	for(int k = 0; k < 3; ++k)
		s.draw();
	SrvFeed::Batch b = BatchOf({});
	AddCombat(b, 3, 0, 1001, 1, 2001, (uint16_t)(kFightFlags & ~SrvFeed::kCombatVisualize), 4303, 10, 40);
	s.h.u->feed(b);
	EXPECT(!s.h.u->fightWaits());
	EXPECT(!s.h.u->closeUnseen(s.cam, nullptr));
	return true;
}
