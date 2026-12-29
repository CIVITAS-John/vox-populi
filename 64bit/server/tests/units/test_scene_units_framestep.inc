// test_scene_units_framestep.inc - ticket 5798 (route-s-outer-bound.md 13): a frame gives the fights, the figures and their
// effects at most 0.2 s, as the EXE's world timer does. Written 2026-12-19 for this repository (GPL-3.0-or-later). Included by
// test_scene_units.cpp after the given-up cases, whose helpers it uses; the framestep_* rows of kCases.

// The feed: the frame it closes after a gap has at most 0.2 s; shorter gaps are whole, to the bit.
bool CaseFrameStepFeed()
{
	FightRig r;
	r.start();
	for(double gap : {1000.0 / 60.0, 100.0, 200.0, 500.0, 2000.0, 20000.0})
	{
		r.frame();
		const double before = r.t - 1000.0 / 30.0;   // the frame just closed
		r.t = before + gap;
		const double whole = (r.t - before) / 1000.0;
		r.frame();
		EXPECT(r.f.dt == (whole < 0.2 ? whole : 0.2));
	}
	// the air cap (4988) hears of the whole gap: 3 s of it at 1 frame a second are three frames, not 15
	FightRig a;
	a.af.setAirCap(3.0);
	a.start();
	a.fp.air.insert(4);
	a.fp.length[4] = 1000;
	a.killAndAdvance(kFightFlags);
	a.frame();
	int n = 0;
	while(a.fp.started.empty() && n++ < 5)
		a.frame();
	EXPECT(a.fp.started == std::vector<uint32_t>{4});
	for(n = 0; a.fp.ended.empty() && n < 50; ++n)
	{
		a.t += 1000.0 - 1000.0 / 30.0;
		a.frame();
	}
	printf("framestep_feed: an air cap of 3 s at 1 frame a second: ended in frame %d\n", n);
	EXPECT(n == 3);
	return true;
}

// The fight of the two cases below: 1001 strikes 2001, both live. Frames of stepMs; in frame gapAt of the fight one of gapMs
// (-1: none). The frames until the fight has ended, and its end line.
struct FrameStepRun
{
	int frames = 0;
	std::string end;
	bool heldAfterGap = false;
	int64_t fightUs = -1;   // the section's fight time gained over the gap frame (R11)
};
bool RunFrameStepFight(const UnitsOptions& uo, double stepMs, int gapAt, double gapMs, FrameStepRun& out)
{
	FightEndScene s(GivenUpEnv(), uo);
	EXPECT(s.h.probe->precheckPassed());
	const auto draw = [&s](double ms) {
		s.draw();
		s.h.t += ms - 1000.0 / 30.0;   // draw's own step replaced
	};
	s.h.port.units = {Rec(0, 1001, 7, 22, 1, cu::kFlagVisible, 0, 100, 1), Rec(1, 2001, 7, 23, 4, cu::kFlagVisible, 0, 100, 2)};
	s.h.u->feed(BatchOf({Ev(1, SrvFeed::kUnitCreated, 0, 1001, 7, 0, 22), Ev(2, SrvFeed::kUnitCreated, 1, 2001, 7, 0, 23)}));
	s.h.u->setDevice(g_dev);
	for(int k = 0; k < 40; ++k)
		draw(stepMs);
	GivenUpShell shell;
	if(!uo.triggerSection.empty())
	{
		EXPECT(shell.open(uo.triggerSection));
		draw(stepMs);
	}
	s.h.port.units = {Rec(0, 1001, 7, 22, 1, cu::kFlagVisible, 10, 100, 5), Rec(1, 2001, 7, 23, 4, cu::kFlagVisible, 40, 100, 4)};
	SrvFeed::Batch b = BatchOf({});
	AddCombat(b, 3, 0, 1001, 1, 2001,
	          (uint16_t)((kFightFlags & ~SrvFeed::kCombatAttackerAdvances) | SrvFeed::kCombatDefenderRetaliates), 4242, 10, 40);
	b.events.push_back(Ev(4, SrvFeed::kUnitSetDamage, 1, 2001, 40, 0));
	b.events.push_back(Ev(5, SrvFeed::kUnitSetDamage, 0, 1001, 10, 0));
	s.h.u->feed(b);
	for(; out.frames < 60 * 20 && s.logLine("fight end (5117): seq 3 ").empty(); ++out.frames)
	{
		if(out.frames == gapAt)
			s.h.t += gapMs - stepMs;   // this frame comes gapMs after the last one
#ifdef VPTRIG_FIGHT_TIME
		const int64_t us0 = shell.p ? VPTrigFightTime(shell.p) : -1;
		draw(stepMs);
		if(out.frames == gapAt)
		{
			out.heldAfterGap = s.h.probe->core().heldInFight(0, 1001);
			out.fightUs = shell.p ? VPTrigFightTime(shell.p) - us0 : -1;
		}
#else
		draw(stepMs);
#endif
	}
	out.end = s.logLine("fight end (5117): seq 3 ");
	for(int k = 0; k < 20; ++k)   // the ends of what it started
		draw(stepMs);
	return true;
}

// Failing first. 20 s without a frame in a fight: it goes on where it stood, exactly as after a frame of 0.2 s at the same
// place (which is as long as without 5798), and the section's fight time grows by 0.2 s. Before 5798 it was over at once.
// Not "0.2 s sooner": a phase waits for the controller's answer of the frame before, so a long frame at a phase change costs
// up to its own length (the same fight takes 4.2 s of its time at 60 frames a second and 5.0 s at 5).
bool CaseFrameStepGap()
{
	UnitsOptions uo;
	uo.triggerSection = L"Local\\VpTest5798-" + std::to_wstring(GetCurrentProcessId());
	FrameStepRun whole;
	EXPECT(RunFrameStepFight(uo, 1000.0 / 30.0, -1, 0, whole));
	EXPECT(whole.end.find("Natural") != std::string::npos && whole.frames > 45);
	for(int at : {30, 60, 90})
	{
		FrameStepRun fifth, gap;
		g_log.clear();
		EXPECT(RunFrameStepFight(uo, 1000.0 / 30.0, at, 200, fifth));
		g_log.clear();
		EXPECT(RunFrameStepFight(uo, 1000.0 / 30.0, at, 20000, gap));
		printf("framestep_gap: frame %d: %d frames without a gap, %d with 0.2 s, %d with 20 s (fight time of that frame %lld us)\n  %s\n",
		       at, whole.frames, fifth.frames, gap.frames, (long long)gap.fightUs, gap.end.c_str());
		EXPECT(gap.end.find("Natural") != std::string::npos && gap.heldAfterGap);
		EXPECT(gap.frames == fifth.frames && gap.end == fifth.end);
		EXPECT(gap.frames > at + 1 && gap.frames <= whole.frames + 1);
		EXPECT(gap.fightUs >= 199999 && gap.fightUs <= 200001);
	}
	return true;
}

// The trigger records of that fight at 60, 30 and 5 frames a second (the sounds and effects as the shell gets them): nothing
// may change there. C5_5798_LOGS = a folder: the logs are kept in it (framestep_60.log, ...), and server/evidence/5798
// compares those of this build with those of one without 5798, byte for byte.
bool CaseFrameStepLog()
{
	char tmp[MAX_PATH] = "";
	GetTempPathA(MAX_PATH, tmp);
	const char* keep = getenv("C5_5798_LOGS");
	for(int fps : {60, 30, 5})
	{
		UnitsOptions uo;
		uo.triggerLog = keep ? std::string(keep) + "/framestep_" + std::to_string(fps) + ".log"
		                     : std::string(tmp) + "c5_5798_" + std::to_string(GetCurrentProcessId()) + ".log";
		g_log.clear();
		FrameStepRun r;
		EXPECT(RunFrameStepFight(uo, 1000.0 / fps, -1, 0, r));
		long size = 0;
		if(FILE* f = fopen(uo.triggerLog.c_str(), "rb"))
		{
			fseek(f, 0, SEEK_END);
			size = ftell(f);
			fclose(f);
		}
		printf("framestep_log: %d frames a second: %d frames, %ld bytes of records, %s\n", fps, r.frames, size, r.end.c_str());
		EXPECT(r.end.find("Natural") != std::string::npos && size > VPTRIG_RECORD_BYTES);
		if(!keep)
			DeleteFileA(uo.triggerLog.c_str());
	}
	return true;
}
