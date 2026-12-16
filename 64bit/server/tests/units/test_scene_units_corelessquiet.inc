// test_scene_units_corelessquiet.inc - ticket 5506 (route S): the F9 end of AnimFeed's coreless walk (ticket 5219) counted
// in time, not drawn frames, as ticket 5150 made the core's F9 count it. Written 2026-12-12 for this repository
// (GPL-3.0-or-later). Included by test_scene_units.cpp after test_scene_units_walkquiet.inc (it uses MergeRig, AddMove,
// AddCombat, kFightFlags, Rec, BatchOf, Mark, Pos and EXPECT); its cases are the corelessquiet_* rows of kCases.
//
// The shape is 5219's walkopen_second_walk_quiet (test_scene_units_walkopen.inc): A (0, 1001) walks (W1), attacks D
// (1, 2001) (c1), walks again (W2) and attacks D again (c2), all in one drain. The core's one walk ends at W1's EXE arrival;
// the feed opens W2 at c1's end, with no core walk (a coreless walk). The EXE then posts W2's positions and no arrival, so
// F9 on those positions ends W2 (corelessQuiet) and c2 starts. Main's rule counts kWalkQuietFrames (30) drawn frames after
// the newest position, so the same walk ends after 0.108 s at 3.5 ms a frame (286 drawn frames a second, the AI phase's
// rate in 5139's live run [L], research/05-graphics-composition/unit-server-scene.md 17.9) and after 0.99 s at 32 ms; the
// EXE's own pauses inside a walk are 0.164 s (a leg's first position) and 0.1-0.4 s (an embark pause) [L, 17.9.1].
// The failing-first rows (corelessquiet_fast, _slow, _pause_fast) use only main's interfaces: built with
// CORELESSQUIET_FF defined over main's srv_units_anim.{h,cpp} they fail; the rows that name the switch are left out then.

namespace corelessquiet
{
struct Result
{
	int endK = -1;               // the closes after the newest position's close when corelessQuiet counted the end (-1 never)
	uint64_t quiet = 0, arrived = 0, walks = 0;
	uint64_t byFight = 0;        // ticket 5515: AnimCounters::corelessQuietByFight (0 in the failing-first builds)
	bool c2 = false;            // the combat behind W2 started
	bool quietInPause = false;   // (pause shape) F9 ended W2 inside the EXE's pause
};

enum Arm { kDefault = -1, kOff = 0, kOn = 1 };

// Ticket 5515: what comes after W2 in the drain (c2's shape). kC2Attack: A attacks D (c2 waits behind W2: 5150's fight bound
// under AnimFeed::setCorelessFightQuiet); kC2None: no c2 (c1, before W2, is A's newest attack); kC2Defend: D attacks A (A
// is not the attacker); kC2AttackLater: A attacks D in a drain of its own after W2 was opened (the core took W1's arrival
// and walks nothing when it takes c2).
enum C2 { kC2Attack = 0, kC2None = 1, kC2Defend = 2, kC2AttackLater = 3 };

// dtMs: the frame step from the burst on. pauseFrames > 0: W2's positions, a pause of that many frames with no position,
// then one more position and the arrival. backAt > 0 (no pause): at that close after the newest position the clock goes back
// 10 s (idsBack false) or the frame ids go back by 1000 (idsBack true). fightArm (ticket 5515): setCorelessFightQuiet's arm;
// c2: the C2 shape. 5506's rows pass fightArm kOff: they time the 500 ms bound with c2 behind W2.
static Result Run(double dtMs, int pauseFrames, int maxFrames, int arm, int backAt = 0, bool idsBack = false, int fightArm = kDefault,
                  int c2 = kC2Attack)
{
	Result res;
	g_log.clear();
	MergeRig r;
#ifndef CORELESSQUIET_FF
	if(!r.af.corelessQuietByTime())
	{
		g_fail = "line " + std::to_string(__LINE__) + ": setCorelessQuietByTime is not on by default";
		return res;
	}
	if(arm != kDefault)
		r.af.setCorelessQuietByTime(arm == kOn);
#ifndef CORELESSFIGHT_FF
	if(!r.af.corelessFightQuiet())
	{
		g_fail = "line " + std::to_string(__LINE__) + ": setCorelessFightQuiet is not on by default";
		return res;
	}
	if(fightArm != kDefault)
		r.af.setCorelessFightQuiet(fightArm == kOn);
#else
	(void)fightArm;
#endif
#else
	(void)arm;
	(void)fightArm;
#endif
	r.dt = dtMs;
	const uint16_t fl = kFightFlags & ~SrvFeed::kCombatAttackerAdvances;
	r.port.units[0] = Rec(0, 1001, 7, 34, 0, cu::kFlagVisible, 0, 100, r.seq);
	const uint32_t w1 = r.seq, c1 = r.seq + 1, w2 = r.seq + 2;
	uint32_t c2s = r.seq + 3;   // kC2AttackLater: the seq given in its own batch below
	r.fp.length[c1] = 3;
	r.fp.length[c2s] = 2;
	{
		SrvFeed::Batch b = BatchOf({});
		AddMove(b, w1, 0, 1001, {33});
		AddCombat(b, c1, 0, 1001, 1, 2001, fl, 950 + c1, 0, 10);
		AddMove(b, w2, 0, 1001, {34});
		if(c2 == kC2Attack)
			AddCombat(b, c2s, 0, 1001, 1, 2001, fl, 950 + c2s, 0, 20);
		else if(c2 == kC2Defend)
			AddCombat(b, c2s, 1, 2001, 0, 1001, fl, 950 + c2s, 0, 20);
		r.seq += 4;
		r.step(&b);
	}
	// the EXE walks W1 and arrives: the core's walk ends
	r.pos(100, 100);
	r.pos(105, 108);
	r.pos(110, 117, true);
	if(r.core.walksOpen() != 0)
	{
		g_fail = "line " + std::to_string(__LINE__) + ": the core's walk did not end at W1's arrival";
		return res;
	}
	const auto has = [&](const std::vector<uint32_t>& v, uint32_t s) { return std::find(v.begin(), v.end(), s) != v.end(); };
	for(int k = 0; k < 30 && !has(r.fp.ended, c1); ++k)
		r.step();
	r.step();
	if(!has(r.fp.ended, c1) || r.af.walksOpen() != 1 || r.af.counters().corelessWalks != 1)
	{
		g_fail = "line " + std::to_string(__LINE__) + ": c1 did not end or W2 was not opened as a coreless walk";
		return res;
	}
	if(c2 == kC2AttackLater)
	{
		// ticket 5515: c2 in a drain of its own, taken while the core walks nothing (W2 is coreless)
		c2s = r.seq++;
		r.fp.length[c2s] = 2;
		SrvFeed::Batch b = BatchOf({});
		AddCombat(b, c2s, 0, 1001, 1, 2001, fl, 950 + c2s, 0, 20);
		r.step(&b);
	}
	// the EXE walks W2 with no arrival
	r.pos(120, 117);
	r.pos(125, 117);
	if(pauseFrames > 0)
	{
		for(int k = 0; k < pauseFrames; ++k)
		{
			r.step();
			if(r.af.counters().corelessQuiet)
				res.quietInPause = true;
		}
		r.pos(128, 117);
		r.pos(130, 117, true);
		for(int k = 0; k < 10 && !has(r.fp.started, c2s); ++k)
			r.step();
	}
	else
	{
		r.pos(130, 117);   // the newest position: its close reads 0 quiet
		for(int k = 1; k <= maxFrames; ++k)
		{
			if(k == backAt)
			{
				if(idsBack)
					r.id -= 1000;
				else
					r.t -= 10000;
			}
			r.step();
			if(r.af.counters().corelessQuiet)
			{
				res.endK = k;
				break;
			}
		}
		for(int k = 0; k < 10 && !has(r.fp.started, c2s); ++k)
			r.step();
	}
	const AnimCounters& ac = r.af.counters();
	res.quiet = ac.corelessQuiet;
	res.arrived = ac.corelessArrived;
	res.walks = ac.corelessWalks;
#if !defined(CORELESSQUIET_FF) && !defined(CORELESSFIGHT_FF)
	res.byFight = ac.corelessQuietByFight;
#endif
	res.c2 = has(r.fp.started, c2s);
	printf("corelessquiet: dt %.1f ms, pause %d, back %d%s, arm %d, fight arm %d, c2 shape %d: ended after %d closes (%.1f ms); "
	       "coreless walks %llu arrived %llu quiet %llu (by fight %llu); c2 started %s\n",
	       dtMs, pauseFrames, backAt, idsBack ? " (ids)" : "", arm, fightArm, c2, res.endK, res.endK * dtMs,
	       (unsigned long long)res.walks, (unsigned long long)res.arrived, (unsigned long long)res.quiet,
	       (unsigned long long)res.byFight, res.c2 ? "yes" : "no");
	return res;
}

// kWalkQuietMs (500) with no position: the close at which the quiet time first exceeds it, at a frame step of dtMs
static int EndAt(double dtMs) { return (int)(500.0 / dtMs) + 1; }
}  // namespace corelessquiet

// (1) failing-first: at 3.5 ms a frame W2 ends 500 ms after its newest position (143 closes), not after 31 closes (0.108 s)
bool CaseCorelessQuietFast()
{
	using namespace corelessquiet;
	const Result r = Run(3.5, 0, 400, kDefault, 0, false, kOff);   // 5515: the 500 ms bound (fight bound off)
	if(!g_fail.empty())
		return false;
	if(r.endK != EndAt(3.5))
	{
		g_fail = "line " + std::to_string(__LINE__) + ": at 3.5 ms a frame the coreless walk ended after " + std::to_string(r.endK) +
		         " closes (" + std::to_string(r.endK * 3.5) + " ms), expected " + std::to_string(EndAt(3.5)) + " (500 ms)";
		return false;
	}
	EXPECT(r.quiet == 1 && r.arrived == 0 && r.walks == 1 && r.c2);
	return true;
}

// (2) failing-first: at 32 ms a frame the same walk ends after 16 closes (512 ms), not after 31 (0.99 s): the same time as at
// 3.5 ms, not the same frame count
bool CaseCorelessQuietSlow()
{
	using namespace corelessquiet;
	const Result r = Run(32.0, 0, 100, kDefault, 0, false, kOff);
	if(!g_fail.empty())
		return false;
	if(r.endK != EndAt(32.0))
	{
		g_fail = "line " + std::to_string(__LINE__) + ": at 32 ms a frame the coreless walk ended after " + std::to_string(r.endK) +
		         " closes (" + std::to_string(r.endK * 32.0) + " ms), expected " + std::to_string(EndAt(32.0)) + " (512 ms)";
		return false;
	}
	EXPECT(r.quiet == 1 && r.arrived == 0 && r.c2);
	return true;
}

// (3) failing-first: a 0.40 s pause in W2's positions (the longest embark pause, 17.7.6 [L]) at 3.5 ms a frame (115 closes),
// then a position and the EXE's arrival: the arrival ends W2 (corelessArrived), F9 does not cut the pause
bool CaseCorelessQuietPauseFast()
{
	using namespace corelessquiet;
	const Result r = Run(3.5, 115, 0, kDefault, 0, false, kOff);
	if(!g_fail.empty())
		return false;
	if(r.quietInPause || r.quiet != 0)
	{
		g_fail = "line " + std::to_string(__LINE__) + ": F9 ended the coreless walk inside the EXE's 0.40 s pause at 3.5 ms a frame";
		return false;
	}
	EXPECT(r.arrived == 1 && r.c2);
	return true;
}

// (4) a stall: one 2 s frame after the newest position counts kWalkQuietDtCapMs (100 ms), so it does not end W2; the rest
// at 32 ms a frame: 100 + 13 x 32 = 516 ms, the end at the 14th close
bool CaseCorelessQuietStall()
{
	g_log.clear();
	MergeRig r;
	const uint16_t fl = kFightFlags & ~SrvFeed::kCombatAttackerAdvances;
#if !defined(CORELESSQUIET_FF) && !defined(CORELESSFIGHT_FF)
	r.af.setCorelessFightQuiet(false);   // ticket 5515: this case times the 500 ms bound (c2 waits behind W2)
#endif
	r.dt = 32.0;
	r.port.units[0] = Rec(0, 1001, 7, 34, 0, cu::kFlagVisible, 0, 100, r.seq);
	const uint32_t w1 = r.seq, c1 = r.seq + 1, w2 = r.seq + 2, c2 = r.seq + 3;
	r.fp.length[c1] = 3;
	r.fp.length[c2] = 2;
	{
		SrvFeed::Batch b = BatchOf({});
		AddMove(b, w1, 0, 1001, {33});
		AddCombat(b, c1, 0, 1001, 1, 2001, fl, 950 + c1, 0, 10);
		AddMove(b, w2, 0, 1001, {34});
		AddCombat(b, c2, 0, 1001, 1, 2001, fl, 950 + c2, 0, 20);
		r.seq += 4;
		r.step(&b);
	}
	r.pos(100, 100);
	r.pos(105, 108);
	r.pos(110, 117, true);
	const auto has = [&](const std::vector<uint32_t>& v, uint32_t s) { return std::find(v.begin(), v.end(), s) != v.end(); };
	for(int k = 0; k < 30 && !has(r.fp.ended, c1); ++k)
		r.step();
	r.step();
	EXPECT(has(r.fp.ended, c1) && r.af.walksOpen() == 1 && r.af.counters().corelessWalks == 1);
	r.pos(120, 117);
	r.pos(130, 117);
	r.dt = 2000.0;
	r.step();   // close 1: a 2 s step, counted 100 ms
	r.dt = 32.0;
	EXPECT(r.af.counters().corelessQuiet == 0);
	int endK = -1;
	for(int k = 2; k <= 40 && endK < 0; ++k)
	{
		r.step();
		if(r.af.counters().corelessQuiet)
			endK = k;
	}
	printf("corelessquiet_stall: a 2 s close then 32 ms closes: ended at close %d\n", endK);
#ifndef CORELESSQUIET_FF
	EXPECT(endK == 14);   // 100 + 12 x 32 = 484, 100 + 13 x 32 = 516 > 500
#else
	EXPECT(endK > 0);
#endif
	return true;
}

#ifndef CORELESSQUIET_FF
// (5) the clock goes back 10 s 100 closes after the newest position (3.5 ms a frame): every count starts again there, so
// W2 ends 143 closes after that close; the frame ids going back by 1000 do the same (the newest position's frame is then
// above every id: it counts from the restart)
bool CaseCorelessQuietClockBack()
{
	using namespace corelessquiet;
	const Result a = Run(3.5, 0, 400, kDefault, 100, false, kOff);
	if(!g_fail.empty())
		return false;
	EXPECT(a.endK == 100 + EndAt(3.5) && a.quiet == 1 && a.c2);
	const Result b = Run(3.5, 0, 400, kDefault, 100, true, kOff);
	if(!g_fail.empty())
		return false;
	EXPECT(b.endK == 100 + EndAt(3.5) && b.quiet == 1 && b.c2);
	return true;
}

// (6) off (setCorelessQuietByTime(false)): main's frame rule byte for byte, the end after 31 closes at 3.5 and at 32 ms, and
// the 0.40 s pause cut; on by hand equals the default
bool CaseCorelessQuietOff()
{
	using namespace corelessquiet;
	const Result f = Run(3.5, 0, 400, kOff);
	if(!g_fail.empty())
		return false;
	EXPECT(f.endK == (int)kWalkQuietFrames + 1 && f.quiet == 1 && f.c2);
	const Result s = Run(32.0, 0, 100, kOff);
	if(!g_fail.empty())
		return false;
	EXPECT(s.endK == (int)kWalkQuietFrames + 1 && s.quiet == 1 && s.c2);
	const Result p = Run(3.5, 115, 0, kOff);
	if(!g_fail.empty())
		return false;
	EXPECT(p.quietInPause && p.quiet == 1 && p.arrived == 0);
	const Result o = Run(3.5, 0, 400, kOn, 0, false, kOff);
	if(!g_fail.empty())
		return false;
	EXPECT(o.endK == EndAt(3.5));
	return true;
}
#endif
