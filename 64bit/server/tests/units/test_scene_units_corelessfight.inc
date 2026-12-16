// test_scene_units_corelessfight.inc - ticket 5515 (route S): AnimFeed's coreless walk (ticket 5219) with a combat behind it
// ends at ticket 5150's fight bound (kWalkFightQuietMs, 100 ms after the newest position), read through the core's
// fightBehind (UnitsCore::fightBehindSince), instead of 5506's 500 ms. Written 2026-12-12 for this repository
// (GPL-3.0-or-later). Included by test_scene_units.cpp after test_scene_units_corelessquiet.inc (it uses corelessquiet::Run
// and its Arm and C2 shapes, and EXPECT); its cases are the corelessfight_* rows of kCases.
//
// The shape is 5506's (5219's walkopen_second_walk_quiet): A walks (W1), attacks D (c1), walks again (W2) and attacks D again
// (c2) in one drain; the core's walk ends at W1's arrival, the feed opens W2 at c1's end as a coreless walk, the EXE posts
// W2's positions and no arrival, and F9 ends W2, after which c2 starts. c2 waits behind W2 (5066 (a)), and the EXE starts
// RunCombatSim right after the walk's last position [L, 5139], so the core's F9 ends such a walk 100 ms after its last
// position (5150, research/05-graphics-composition/unit-server-scene.md 17.9); 5506 left the coreless walk at 500 ms.
// The failing-first rows (corelessfight_fast, _slow) use only main's interfaces: built with CORELESSFIGHT_FF defined over
// main's srv_units_{anim,core}.{h,cpp} they fail (main: 143 and 16 closes); the guards (_none, _defend) pass there too; the
// rows that name the switch are left out then.

namespace corelessfight
{
// the close at which the quiet time (k closes x dtMs after the newest position's close) first exceeds boundMs
static int EndAtMs(double boundMs, double dtMs) { return (int)(boundMs / dtMs) + 1; }
}  // namespace corelessfight

// (1) failing-first: at 3.5 ms a frame W2, with c2 behind it, ends 100 ms after its newest position (29 closes, 101.5 ms),
// not after 500 ms (143 closes, 5506)
bool CaseCorelessFightFast()
{
	using namespace corelessquiet;
	using corelessfight::EndAtMs;
	const Result r = Run(3.5, 0, 400, kDefault);
	if(!g_fail.empty())
		return false;
	if(r.endK != EndAtMs(kWalkFightQuietMs, 3.5))
	{
		g_fail = "line " + std::to_string(__LINE__) + ": at 3.5 ms a frame the coreless walk with a combat behind it ended after " +
		         std::to_string(r.endK) + " closes (" + std::to_string(r.endK * 3.5) + " ms), expected " +
		         std::to_string(EndAtMs(kWalkFightQuietMs, 3.5)) + " (100 ms, 5150's fight bound)";
		return false;
	}
	EXPECT(r.quiet == 1 && r.arrived == 0 && r.walks == 1 && r.c2);
#ifndef CORELESSFIGHT_FF
	EXPECT(r.byFight == 1);
#endif
	return true;
}

// (2) failing-first: at 32 ms a frame the same walk ends after 4 closes (128 ms), not after 16 (512 ms)
bool CaseCorelessFightSlow()
{
	using namespace corelessquiet;
	using corelessfight::EndAtMs;
	const Result r = Run(32.0, 0, 100, kDefault);
	if(!g_fail.empty())
		return false;
	if(r.endK != EndAtMs(kWalkFightQuietMs, 32.0))
	{
		g_fail = "line " + std::to_string(__LINE__) + ": at 32 ms a frame the coreless walk with a combat behind it ended after " +
		         std::to_string(r.endK) + " closes (" + std::to_string(r.endK * 32.0) + " ms), expected " +
		         std::to_string(EndAtMs(kWalkFightQuietMs, 32.0)) + " (128 ms)";
		return false;
	}
	EXPECT(r.quiet == 1 && r.arrived == 0 && r.c2);
	return true;
}

// (3) guard: no combat after W2 (c1, A's newest attack, came before W2's kind 12): 5506's 500 ms (143 closes at 3.5 ms)
bool CaseCorelessFightNone()
{
	using namespace corelessquiet;
	using corelessfight::EndAtMs;
	const Result r = Run(3.5, 0, 400, kDefault, 0, false, kDefault, kC2None);
	if(!g_fail.empty())
		return false;
	EXPECT(r.endK == EndAtMs(kWalkQuietMs, 3.5) && r.quiet == 1 && r.arrived == 0 && r.byFight == 0);
	return true;
}

// (4) guard: the combat after W2 names A as its defender (D attacks): not A's fight behind its walk, 500 ms
bool CaseCorelessFightDefend()
{
	using namespace corelessquiet;
	using corelessfight::EndAtMs;
	const Result r = Run(3.5, 0, 400, kDefault, 0, false, kDefault, kC2Defend);
	if(!g_fail.empty())
		return false;
	EXPECT(r.endK == EndAtMs(kWalkQuietMs, 3.5) && r.quiet == 1 && r.arrived == 0 && r.byFight == 0);
	return true;
}

#ifndef CORELESSFIGHT_FF
// (5) c2 in a drain of its own after W2 opened: the core takes it with no walk of A open (fightBehindSince keeps it past the
// walk's end), 100 ms
bool CaseCorelessFightLater()
{
	using namespace corelessquiet;
	using corelessfight::EndAtMs;
	const Result r = Run(3.5, 0, 400, kDefault, 0, false, kDefault, kC2AttackLater);
	if(!g_fail.empty())
		return false;
	EXPECT(r.endK == EndAtMs(kWalkFightQuietMs, 3.5) && r.quiet == 1 && r.byFight == 1 && r.c2);
	return true;
}

// (6) the price, as in the core (17.9.4): a 0.40 s pause in W2's positions with c2 behind it is cut at 100 ms (F9 ends the
// walk in the pause and c2 starts); 5506's 500 ms kept it (corelessquiet_pause_fast)
bool CaseCorelessFightPauseCut()
{
	using namespace corelessquiet;
	const Result r = Run(3.5, 115, 0, kDefault);
	if(!g_fail.empty())
		return false;
	EXPECT(r.quietInPause && r.quiet == 1 && r.arrived == 0 && r.byFight == 1 && r.c2);
	return true;
}

// (7) off (setCorelessFightQuiet(false)): 5506's rule byte for byte, 500 ms with c2 behind W2 (143 closes at 3.5 ms, 16 at
// 32 ms); the frame rule (setCorelessQuietByTime(false)) is 31 closes with the fight switch on or off; on by hand equals the
// default
bool CaseCorelessFightOff()
{
	using namespace corelessquiet;
	using corelessfight::EndAtMs;
	const Result f = Run(3.5, 0, 400, kDefault, 0, false, kOff);
	if(!g_fail.empty())
		return false;
	EXPECT(f.endK == EndAtMs(kWalkQuietMs, 3.5) && f.quiet == 1 && f.byFight == 0 && f.c2);
	const Result s = Run(32.0, 0, 100, kDefault, 0, false, kOff);
	if(!g_fail.empty())
		return false;
	EXPECT(s.endK == EndAtMs(kWalkQuietMs, 32.0) && s.byFight == 0);
	const Result fr = Run(3.5, 0, 400, kOff, 0, false, kDefault);
	if(!g_fail.empty())
		return false;
	EXPECT(fr.endK == (int)kWalkQuietFrames + 1 && fr.byFight == 0);
	const Result fro = Run(3.5, 0, 400, kOff, 0, false, kOff);
	if(!g_fail.empty())
		return false;
	EXPECT(fro.endK == (int)kWalkQuietFrames + 1);
	const Result o = Run(3.5, 0, 400, kDefault, 0, false, kOn);
	if(!g_fail.empty())
		return false;
	EXPECT(o.endK == EndAtMs(kWalkFightQuietMs, 3.5) && o.byFight == 1);
	return true;
}
#endif
