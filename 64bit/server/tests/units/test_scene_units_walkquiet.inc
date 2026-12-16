// test_scene_units_walkquiet.inc - ticket 5150 (epic 0042, W329): F9's walk end counted in time, not drawn frames.
// Included by test_scene_units.cpp after test_scene_units_moveend.inc (it uses that file's AfterWalkRig, MH_KINDS, NoTurns).
// Feed level: UnitsCore + AnimFeed in mode exe as the EXE and the DLL send the records, closed at a FAST frame clock: about
// 286 drawn frames a second (3.5 ms a frame), the AI phase's rate in 5139's live fog3 run (units 1s drawn_frames 1728 ->
// 2014; research/05-graphics-composition/unit-combat-server.md 18.77 (2c)) [L]. The EXE's own pauses are in time: its
// first walk position came 0.164 s after the walk's dispatch in that run (SerialEventUnitMoveToHexes 6.894 s,
// LocalMachineUnitPositionChanged 7.058 s, an_p_F5P-r1.txt) [L], and its walk pauses on an embark plot for 0.1-0.4 s
// (unit-server-scene.md 17.7.6) [L]. At 286 drawn frames a second main's 30-frame bound (kWalkQuietFrames) is about
// 0.105 s, so F9 ends such a walk while the EXE still plays it: the figures stand and the unit snaps to its plot.
// The cases here use only main's interfaces (the frame clock is the build's tMs), so on main they fail: the failing-first
// run.

// One close of the rig at a frame step of dtMs (AfterWalkRig::step's body, which steps 33 ms).
static std::string WqStep(AfterWalkRig& r, double dtMs, const SrvFeed::Batch* b = nullptr)
{
	r.t += dtMs;
	r.fr++;
	if(b)
		r.core.onBatch(*b, r.t);
	r.core.build(nullptr, nullptr, r.t, r.bf, r.fr);
	r.af.close(r.core, r.t, r.fr, r.f, r.pl);
	return Kinds(r.f);
}

static const double kWqFastMs = 1000.0 / 286.0;   // 5139's AI-phase drawn frame rate [L]

// (1) the failing-first case, the gap between two legs (ticket 5225's walk): after leg 1's arrival and the one position
// the EXE posts with it, the EXE's leg 2 starts 0.164 s later (its first-position delay, 5139 [L]). At 286 drawn frames a
// second that is 47 frames. Main: F9 ends the walk after 31 of them ('no position for 31 drawn frames', the 5139 line):
// arrive, the unit at its plot, and leg 2's positions then move a standing unit. Expected: the walk stays open through
// the gap, leg 2 walks, its arrival gives the arrive.
bool CaseWalkQuietLegGapFast()
{
	AfterWalkRig r(true, true);
	r.af.setMoveWaitsFirstPos(true);   // the product's default
	r.port.units[0] = Rec(0, 1001, 7, 25, 1, cu::kFlagVisible, 0, 100, 3);
	SrvFeed::Batch m1 = MoveBatch(2, 0, 1001, 25);
	MH_KINDS(WqStep(r, kWqFastMs, &m1), "");
	SrvFeed::Batch p1 = BatchOf({Mark(3, 1, 1), Pos(4, 0, 1001, 150, 140, 2)});
	MH_KINDS(WqStep(r, kWqFastMs, &p1), "move:1001");
	r.port.units[0] = Rec(0, 1001, 7, 27, 2, cu::kFlagVisible, 0, 100, 5);
	SrvFeed::Batch m2 = MoveBatch(5, 0, 1001, 27);
	MH_KINDS(WqStep(r, kWqFastMs, &m2), "move:1001");
	SrvFeed::Batch p2 = BatchOf({Mark(6, 2, 1), Pos(7, 0, 1001, 160, 140, 2)});
	WqStep(r, kWqFastMs, &p2);
	// leg 1's arrival and the EXE's one position after it, in the same frame
	SrvFeed::Batch a1 = BatchOf({Mark(8, 3, 2), Pos(9, 0, 1001, 170, 140, 2, true), Pos(10, 0, 1001, 170, 140, 2)});
	MH_KINDS(NoTurns(WqStep(r, kWqFastMs, &a1)), "");
	EXPECT(r.core.walking(0, 1001) && r.core.walkHasPos(0, 1001) && r.core.posCounters().legEnds == 1);
	// the gap: 0.164 s with no position
	const int gapFrames = (int)(164.0 / kWqFastMs) + 1;   // 47
	std::string seen;
	for(int k = 0; k < gapFrames; ++k)
		seen += NoTurns(WqStep(r, kWqFastMs)) + ";";
	g_fail.clear();
	if(seen.find("arrive") != std::string::npos || !r.core.walking(0, 1001) || r.core.posCounters().quietEnds != 0)
	{
		g_fail = "line " + std::to_string(__LINE__) + ": F9 ended the walk in the EXE's 0.164 s gap between its legs at 286 drawn "
		         "frames a second (quiet ends " + std::to_string(r.core.posCounters().quietEnds) + ", walking " +
		         (r.core.walking(0, 1001) ? "yes" : "no") + ")";
		return false;
	}
	// leg 2's positions, then its arrival
	for(int k = 0; k < 4; ++k)
	{
		SrvFeed::Batch p = BatchOf({Mark((uint32_t)(11 + 2 * k), 4 + k, 1), Pos((uint32_t)(12 + 2 * k), 0, 1001, 175.0f + 5 * k, 140, 2)});
		WqStep(r, kWqFastMs, &p);
		EXPECT(r.core.walking(0, 1001));
	}
	SrvFeed::Batch a2 = BatchOf({Mark(19, 8, 1), Pos(20, 0, 1001, 190, 140, 2, true)});
	MH_KINDS(NoTurns(WqStep(r, kWqFastMs, &a2)), "arrive:1001");
	const PosCounters& pc = r.core.posCounters();
	EXPECT(!r.core.walking(0, 1001) && pc.arrived == 1 && pc.arrivalsIdle == 0 && pc.quietEnds == 0 && pc.noWalk == 0);
	return true;
}

// (2) the failing-first case, a pause inside one walk: the EXE's walk stands on a plot for 0.40 s with no position (the
// longest embark pause, 17.7.6), then walks on to its arrival. At 286 drawn frames a second that is 115 frames. Main: F9
// ends the walk after 31 of them. Expected: the walk stays open; the arrival gives the arrive.
bool CaseWalkQuietPauseFast()
{
	AfterWalkRig r(true, true);
	r.af.setMoveWaitsFirstPos(true);
	r.port.units[0] = Rec(0, 1001, 7, 25, 1, cu::kFlagVisible, 0, 100, 3);
	SrvFeed::Batch m1 = MoveBatch(2, 0, 1001, 25);
	MH_KINDS(WqStep(r, kWqFastMs, &m1), "");
	uint32_t seq = 3;
	int exeFrame = 1;
	for(int k = 0; k < 6; ++k)
	{
		SrvFeed::Batch p = BatchOf({Mark(seq, exeFrame, 1), Pos(seq + 1, 0, 1001, 150.0f + 2 * k, 140, 2)});
		seq += 2;
		exeFrame++;
		const std::string got = WqStep(r, kWqFastMs, &p);
		if(k == 0)
			MH_KINDS(got, "move:1001");
	}
	EXPECT(r.core.walking(0, 1001) && r.core.walkHasPos(0, 1001));
	const int pauseFrames = (int)(400.0 / kWqFastMs) + 1;   // 115
	std::string seen;
	for(int k = 0; k < pauseFrames; ++k)
		seen += NoTurns(WqStep(r, kWqFastMs)) + ";";
	g_fail.clear();
	if(seen.find("arrive") != std::string::npos || !r.core.walking(0, 1001) || r.core.posCounters().quietEnds != 0)
	{
		g_fail = "line " + std::to_string(__LINE__) + ": F9 ended the walk in the EXE's 0.40 s pause at 286 drawn frames a second "
		         "(quiet ends " + std::to_string(r.core.posCounters().quietEnds) + ", walking " +
		         (r.core.walking(0, 1001) ? "yes" : "no") + ")";
		return false;
	}
	for(int k = 0; k < 4; ++k)
	{
		SrvFeed::Batch p = BatchOf({Mark(seq, exeFrame, 1), Pos(seq + 1, 0, 1001, 165.0f + 2 * k, 140, 2)});
		seq += 2;
		exeFrame++;
		WqStep(r, kWqFastMs, &p);
		EXPECT(r.core.walking(0, 1001));
	}
	SrvFeed::Batch a = BatchOf({Mark(seq, exeFrame, 1), Pos(seq + 1, 0, 1001, 180, 140, 2, true)});
	MH_KINDS(NoTurns(WqStep(r, kWqFastMs, &a)), "arrive:1001");
	const PosCounters& pc = r.core.posCounters();
	EXPECT(!r.core.walking(0, 1001) && pc.arrived == 1 && pc.arrivalsIdle == 0 && pc.quietEnds == 0);
	return true;
}

// (3) the ticket's own shape, a guard: a walk out of the fog whose first EXE position comes 0.164 s after the kind 12 at
// 286 drawn frames a second. Its game turn is known, so since ticket 0974 the bound before the first position counts game
// turns, never frames: main keeps this walk too (5139's F9 line said 'no position', the bound after a first position,
// not 'no first position'). Passes on main and on the branch.
bool CaseWalkQuietFirstPosFast()
{
	AfterWalkRig r(true, true);
	r.af.setMoveWaitsFirstPos(true);
	r.port.units[0] = Rec(0, 1001, 7, 25, 1, cu::kFlagVisible, 0, 100, 3);
	SrvFeed::Batch m1 = MoveBatch(2, 0, 1001, 25);
	MH_KINDS(WqStep(r, kWqFastMs, &m1), "");
	const int delayFrames = (int)(164.0 / kWqFastMs) + 1;   // 47
	std::string seen;
	for(int k = 0; k < delayFrames; ++k)
		seen += NoTurns(WqStep(r, kWqFastMs)) + ";";
	EXPECT(seen.find("arrive") == std::string::npos && r.core.walking(0, 1001) && !r.core.walkHasPos(0, 1001));
	SrvFeed::Batch p1 = BatchOf({Mark(3, 1, 1), Pos(4, 0, 1001, 150, 140, 2)});
	MH_KINDS(WqStep(r, kWqFastMs, &p1), "move:1001");
	SrvFeed::Batch a = BatchOf({Mark(5, 2, 1), Pos(6, 0, 1001, 160, 140, 2, true)});
	MH_KINDS(NoTurns(WqStep(r, kWqFastMs, &a)), "arrive:1001");
	EXPECT(r.core.posCounters().quietEnds == 0 && r.core.posCounters().arrived == 1);
	return true;
}

// (3b) the failing-first case of the second item (lead-0042 #40923), main's interfaces only: one drain in which 1001 walks
// 23 -> 24 -> 25, attacks 2001 on 26, and advances onto 26 (kind 12 after the combat: 5151's moveAfterFight). The EXE posts
// the walk's positions (the last at x 160), then none: stock posts no arrival before RunCombatSim (5139's timeline [L]),
// so F9 ends this walk. Main: F9's end clears the root, the unit snaps to its record's plot 26, the advance's end, in the
// frame before its fight (the snap 5151 fixed for an arrival). Expected: the root stays at the walk's last position.
bool CaseWalkQuietAdvanceRoot()
{
	g_log.clear();
	FakePort port;
	port.units = {Rec(0, 1001, 7, 23, 1, cu::kFlagVisible, 0, 100, 1), Rec(1, 2001, 7, 26, 4, cu::kFlagVisible, 0, 100, 2)};
	port.players = {Player(0, 3, 5, 0), Player(1, 3, 5, 0)};
	UnitsCore core(port, Log);
	core.setDatabase(TestLookups(), nullptr);
	core.setPositionsExe(true);
	core.onBatch(BatchOf({Ev(1, SrvFeed::kUnitCreated, 0, 1001, 7, 0, 23), Ev(2, SrvFeed::kUnitCreated, 1, 2001, 7, 0, 26)}), 0);
	BuiltFrame bf;
	double t = 1000;
	int64_t fr = 10;
	core.build(nullptr, nullptr, t, bf, fr);
	uint32_t seq = 3;
	{
		port.units[0] = Rec(0, 1001, 7, 26, 1, cu::kFlagVisible, 0, 100, seq);
		SrvFeed::Batch b = BatchOf({});
		AddMove(b, seq++, 0, 1001, {24, 25});
		AddCombat(b, seq++, 0, 1001, 1, 2001, kFightFlags, 4300, 10, 100);
		AddMove(b, seq++, 0, 1001, {26});
		core.onBatch(b, t);
	}
	for(int k = 0; k < 6; ++k)
	{
		core.onBatch(BatchOf({Mark(seq, k + 1, 1), Pos(seq + 1, 0, 1001, 150.0f + 2 * k, 140, 2)}), t);
		seq += 2;
		t += 16.0;
		core.build(nullptr, nullptr, t, bf, ++fr);
	}
	int ended = -1;
	for(int k = 1; k <= 200 && ended < 0; ++k)
	{
		t += 16.0;
		core.build(nullptr, nullptr, t, bf, ++fr);
		if(!core.walking(0, 1001))
			ended = k;
	}
	float x = 0, y = 0, z = 0;
	const bool root = core.rootOf(0, 1001, x, y, z);
	const cu::UnitInput* u = UnitOf(bf, 1001);
	g_fail.clear();
	if(ended < 0 || !root || x != 160.0f || !u || !u->has_root)
	{
		g_fail = "line " + std::to_string(__LINE__) + ": F9 ended the walk after " + std::to_string(ended) + " frames with " +
		         (root ? "a root at x " + std::to_string(x) : std::string("no root (the unit at its record's plot 26, the advance's end)")) +
		         ", expected the root kept at the walk's last position (x 160)";
		return false;
	}
	return true;
}

// ---- after the PLAN (#40908, accepted by lead-0042 #40916): the rule in time, its fight bound, its keep and its off arm.
// WALKQUIET_FF (the failing-first build on main's code, server/evidence/0042/5150/allb5150.sh phase ff) leaves them out:
// they use the rule's interfaces.
#ifndef WALKQUIET_FF
// A UnitsCore in mode exe (no controller): 1001 (player 0) on 23 walks 23 -> 24 -> 25; with `fight` the same drain has its
// combat on 2001 (player 1, on 26) behind the walk, and with `advance` the winner's advance (kind 12 onto 26) after it. The
// EXE posts `posFrames` positions, one a frame (x 150, 152, ...), then none; the core's frames step dtMs (stepAt: that
// frame steps stepMs instead, a stall). Frame steps here are exact binary values (3.5, 16, 32 ms: 285.7, 62.5 and 31.25
// frames a second) so that no end falls on a rounding tie. Gives the frames after the last position's frame at which F9
// ended the walk (-1: still open after maxFrames), the core's counters, whether the root stayed at the last position, and
// the F9 log line.
struct WqEnd
{
	int ended = -1;
	PosCounters pc;
	bool root = false;
	std::string line;
};
static WqEnd WqQuietEnd(double dtMs, bool byTime, bool fight, bool advance, bool keepAdvance = true, int stepAt = -1,
                        double stepMs = 0)
{
	WqEnd out;
	const int posFrames = 6, maxFrames = 400;
	g_log.clear();
	FakePort port;
	port.units = {Rec(0, 1001, 7, 23, 1, cu::kFlagVisible, 0, 100, 1), Rec(1, 2001, 7, 26, 4, cu::kFlagVisible, 0, 100, 2)};
	port.players = {Player(0, 3, 5, 0), Player(1, 3, 5, 0)};
	UnitsCore core(port, Log);
	core.setDatabase(TestLookups(), nullptr);
	core.setPositionsExe(true);
	core.setWalkQuietByTime(byTime);
	core.setArrivalKeepsAdvance(keepAdvance);
	core.onBatch(BatchOf({Ev(1, SrvFeed::kUnitCreated, 0, 1001, 7, 0, 23), Ev(2, SrvFeed::kUnitCreated, 1, 2001, 7, 0, 26)}), 0);
	BuiltFrame bf;
	double t = 1000;
	int64_t fr = 10;
	core.build(nullptr, nullptr, t, bf, fr);
	uint32_t seq = 3;
	{
		port.units[0] = Rec(0, 1001, 7, advance ? 26 : 25, 1, cu::kFlagVisible, 0, 100, seq);
		SrvFeed::Batch b = BatchOf({});
		AddMove(b, seq++, 0, 1001, {24, 25});
		if(fight)
			AddCombat(b, seq++, 0, 1001, 1, 2001, kFightFlags, 4300, 10, 100);
		if(advance)
			AddMove(b, seq++, 0, 1001, {26});
		core.onBatch(b, t);
	}
	float lastX = 0;
	for(int k = 0; k < posFrames; ++k)
	{
		lastX = 150.0f + 2 * k;
		core.onBatch(BatchOf({Mark(seq, k + 1, 1), Pos(seq + 1, 0, 1001, lastX, 140, 2)}), t);
		seq += 2;
		t += dtMs;
		core.build(nullptr, nullptr, t, bf, ++fr);
	}
	for(int k = 1; k <= maxFrames && out.ended < 0; ++k)
	{
		t += k == stepAt ? stepMs : dtMs;
		core.build(nullptr, nullptr, t, bf, ++fr);
		if(!core.walking(0, 1001))
			out.ended = k;
	}
	out.pc = core.posCounters();
	float x = 0, y = 0, z = 0;
	out.root = core.rootOf(0, 1001, x, y, z) && x == lastX;
	for(const std::string& l : g_log)
		if(l.find("F9") != std::string::npos)
			out.line = l;
	return out;
}

static const double kWqFast2Ms = 3.5, kWq60Ms = 16.0, kWq30Ms = 32.0;

// the frames after the last position's frame until the quiet time passes boundMs at dtMs a frame (each step capped)
static int WqFramesFor(double boundMs, double dtMs)
{
	double q = 0;
	int k = 0;
	while(q <= boundMs)
	{
		q += (std::min)(dtMs, kWalkQuietDtCapMs);
		++k;
	}
	return k;
}

#define WQ_ENDED(e, want, what)                                                                                            \
	do                                                                                                                     \
	{                                                                                                                      \
		const int want_ = (want);                                                                                          \
		if((e).ended != want_)                                                                                             \
		{                                                                                                                  \
			g_fail = "line " + std::to_string(__LINE__) + ": " + std::string(what) + ": F9 ended the walk " +              \
			         std::to_string((e).ended) + " frames after its last position, expected " + std::to_string(want_) +    \
			         " (" + (e).line + ")";                                                                                \
			return false;                                                                                              \
		}                                                                                                                  \
	} while(0)

// (4) the bound after a position is the same TIME at any frame rate: kWalkQuietMs (143 frames at 3.5 ms, 32 at 16 ms, 16
// at 32 ms); the F9 line gives the time and the frames
bool CaseWalkQuietEndsInTime()
{
	const double rates[3] = {kWqFast2Ms, kWq60Ms, kWq30Ms};
	for(double dt : rates)
	{
		const WqEnd e = WqQuietEnd(dt, true, false, false);
		WQ_ENDED(e, WqFramesFor(kWalkQuietMs, dt), "no fight, step " + std::to_string(dt) + " ms");
		EXPECT(e.pc.quietEnds == 1 && e.pc.quietByFight == 0 && !e.root);
		EXPECT(e.line.find("ended by the rule: no position for 5") != std::string::npos && e.line.find(" ms (") != std::string::npos);
	}
	return true;
}

// (5) the fight's bound: the attacker's combat waits behind its walk (5066 (a)) and the EXE starts RunCombatSim right
// after the walk's last position (5139's stock timeline [L]), so F9's end is the fight's start: kWalkFightQuietMs. At 3.5
// ms a frame it ends after 29 frames (main: 31); at 16 ms after 7 (112 ms; main: 31 frames, 0.50 s): never later than main
bool CaseWalkQuietFight()
{
	const double rates[2] = {kWqFast2Ms, kWq60Ms};
	for(double dt : rates)
	{
		const WqEnd on = WqQuietEnd(dt, true, true, false);
		WQ_ENDED(on, WqFramesFor(kWalkFightQuietMs, dt), "fight, step " + std::to_string(dt) + " ms");
		EXPECT(on.pc.quietEnds == 1 && on.pc.quietByFight == 1 && on.line.find("its combat waits behind it") != std::string::npos);
		const WqEnd off = WqQuietEnd(dt, false, true, false);
		WQ_ENDED(off, (int)kWalkQuietFrames + 1, "fight, off, step " + std::to_string(dt) + " ms");
		EXPECT(on.ended <= off.ended && off.pc.quietByFight == 0);
	}
	return true;
}

// (6) a stall (one frame of 2 s: a load, a hitch, a minimised window; the EXE posts nothing while it draws nothing) counts
// as one step of kWalkQuietDtCapMs, so it does not end the walk on the frame after it
bool CaseWalkQuietStall()
{
	const WqEnd e = WqQuietEnd(kWq60Ms, true, false, false, true, 1, 2000.0);
	WQ_ENDED(e, 1 + WqFramesFor(kWalkQuietMs - kWalkQuietDtCapMs, kWq60Ms), "a 2 s stall");   // 1 + 26
	const WqEnd off = WqQuietEnd(kWq60Ms, false, false, false, true, 1, 2000.0);
	WQ_ENDED(off, (int)kWalkQuietFrames + 1, "a 2 s stall, off");
	return true;
}

// (7) F9's end of a walk whose advance waits behind its fight (5151's moveAfterFight) keeps the root at the walk's last
// position, as 5151's arrival does: stock posts no arrival before RunCombatSim, so live this end, not an arrival, ends that
// walk. 5151's switch off, or 5150's, snaps to the record's plot (the advance's end) as on main
bool CaseWalkQuietKeepsAdvance()
{
	const WqEnd on = WqQuietEnd(kWq60Ms, true, true, true);
	EXPECT(on.ended > 0 && on.pc.quietByFight == 1 && on.pc.quietKeptForAdvance == 1 && on.root);
	EXPECT(LogCount("whose advance waits behind its fight: the root kept at (160.0, 140.0)") == 1);
	const WqEnd noKeep = WqQuietEnd(kWq60Ms, true, true, true, false);
	EXPECT(noKeep.ended > 0 && noKeep.pc.quietKeptForAdvance == 0 && !noKeep.root);
	const WqEnd off = WqQuietEnd(kWq60Ms, false, true, true);
	EXPECT(off.ended == (int)kWalkQuietFrames + 1 && off.pc.quietKeptForAdvance == 0 && !off.root);
	return true;
}

// (8) the switch off: main's frame bounds byte for byte (an end at main's frame 31 with main's line at any rate); a new
// core's default is on
bool CaseWalkQuietOff()
{
	{
		FakePort port;
		UnitsCore d(port, Log);
		EXPECT(d.walkQuietByTime());   // (an OFF build fails here, its first line)
	}
	const WqEnd e = WqQuietEnd(kWqFast2Ms, false, false, false);
	WQ_ENDED(e, (int)kWalkQuietFrames + 1, "off at 3.5 ms a frame");
	EXPECT(e.pc.quietEnds == 1 && e.line.find("ended by the rule: no position for 31 drawn frames at frame") != std::string::npos &&
	       e.line.find(" ms") == std::string::npos);
	const WqEnd e30 = WqQuietEnd(kWq30Ms, false, false, false);
	WQ_ENDED(e30, (int)kWalkQuietFrames + 1, "off at 32 ms a frame");
	return true;
}
#endif   // WALKQUIET_FF
