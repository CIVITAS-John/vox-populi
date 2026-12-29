// test_scene_units_fogattack.inc - ticket 5129 (epic 0042, fork #36): an attacker the active team does not see (another
// team's unit on fogged plots) moves next to a visible defender, attacks, kills it and advances onto its plot in one drain
// (mode exe, the fog filter on). Written 2026-12-02 for this repository (GPL-3.0-or-later). Included by
// test_scene_units.cpp after test_scene_units_walkopen.inc (MotionRig, AddCombat, AddMove, kFightFlags, Pos, Mark,
// Centroid, Dist) inside its anonymous namespace; its cases are the fogattack_* rows of kCases.
//
// The DLL's order for such a unit (CvUnit::move -> setXY: a step whose old and new plots the human does not see is a
// SetPosition, GameplayUnitTeleported, kind 13; a step onto a seen plot is a queued kind 12; UnitAttackWithMove publishes
// the queued moves before CvUnitCombat::Attack; VP resolves the kill at once and the winner's advance onto the defender's
// plot, seen, is a kind 12 in the same drain). Plots (Grid()'s 10 x 8): S = 21 the start, 22, M = 23 the attack plot (all
// three fogged), W = 24 the defender's (seen). Player 1 (team 1) attacks player 0 (team 0, the active team).
//
// Measured: the attacker's drawn figure centroid at its fight's start (against M and W), after the fight's end its
// largest distance from W and its smallest distance to S (a figure group drawn back on the start plot), and the largest
// step between two drawn frames after the end. Stock: the EXE's queue keeps the teleports, the combat and the advance in
// order, so the fight is fought from M and the advance walks M -> W (5066's rule for a seen walk, 18.42).
//
// Ticket 5138 (W230, 2026-12-02): adopted into server/tests/units/ from server/evidence/0042/5129/fogattack_tests.patch with
// the rows 5138 makes pass; MotionRig's fog filter keeps a unit a running fight names (UnitsOptions::fightKeepsFogged), and
// each run also counts the fight's frames, those with the attacker drawn and those the filter kept it in. Widened to an
// open walk (lead-0042 #27884, MC #27887, on 5139's live run): the fogwalk_* rows (a walk out of the fog, 5139's fog3
// shape) and foghop_hidden (a fog-to-fog teleport the keep must not show, 5139's fog4 shape).

struct FogAttackNumbers
{
	std::string name;
	float startM = -1, startW = -1;      // fight start centroid to M and to W
	float afterMaxW = 0;                 // after the end: the largest centroid distance from W
	float afterMinS = 1e9f;              // after the end: the smallest centroid distance to S
	float snap = 0;                      // after the end: the largest centroid step between two drawn frames
	int afterFrames = 0, afterDrawn = 0; // frames after the end, and those with figures
	bool started = false, ended = false;
	// ticket 5138: the frames from the one after the hold first names the attacker to its fight's end (the end's frame not
	// counted), those in which it has figures, and those in which the fog filter kept a unit for a fight
	int fightFrames = 0, fightDrawn = 0, keptFrames = 0;
	int afterKept = 0;                   // ticket 5138: frames after the end in which the fog filter kept a unit for a fight
	float fightMaxS = -1;                // ticket 5138: the drawn centroid's largest distance to S in those frames
};

// exe: how the EXE posts positions of the attacker (what it does for a fogged unit's teleports is not measured [I]):
//   0  none for the teleports; after the fight's end it walks M -> W (20 frames) and arrives
//   1  the teleports shown at once (one position at M the frame after the drain); after the end the walk M -> W
//   2  as 0, with an EXE root on S from before the action (the unit stood drawn on S once)
//   3  none for the teleports; after the end the walk S -> W (its visual left on S)
//   4  S seen (the unit drawn on S with its EXE root there; the DLL's step S -> 22 is a queued kind 12 that the fogged
//      step 22 -> M's SetPosition clears, so one teleport to M); the teleport shown at M the frame after the drain
//   5  as 4, the teleport not shown (no position until the walk M -> W after the end)
//   6  S fogged, an EXE root on S from before the action, the teleport shown at M the frame after the drain (the EXE
//      dispatches its queue after the DLL's Update: the fight's hold has already frozen the view by then)
// keep (ticket 5138): MotionRig::fightKeepsFogged, UnitsOptions::fightKeepsFogged (the product's default on); false: the
// fog filter as before 5138
// holdEnd (ticket 5137): UnitsCore::setFightEndsTeleportHold (the product's default on); false: main's rule (the combat leaves
// the teleport hold at the stale EXE root)
// ownTarget (ticket 5596): AnimRunner::setStrikerOwnTarget (CombatParams::striker_own_target, the default on); false:
// main's striker rule
bool FogAttack(int exe, const char* name, FogAttackNumbers& n, bool keep = true, bool holdEnd = true, bool ownTarget = true)
{
	n.name = name;
	MotionRig r;
	g_log.clear();
	r.rush = false;
	r.posExe = true;
	r.fightKeepsFogged = keep;
	if(!r.open())
	{
		printf("fogattack: open: %s\n", r.why.c_str());
		return false;
	}
	r.core.setFightEndsTeleportHold(holdEnd);
	r.runner.setStrikerOwnTarget(ownTarget);
	r.af.setFightAfterWalk(true);   // the product's default (render_units_fight_after_walk 1)
	r.runner.setUnplacedFromTable(true);   // the product's default (render_units_unplaced_from_table 1, 5079)
	r.fog.assign(80, 0);
	const bool sSeen = exe == 4 || exe == 5;
	r.fog[22] = r.fog[23] = 1;   // seen, not visible
	r.fog[21] = sSeen ? 0 : 1;
	r.port.units = {Rec(1, 1001, 7, 21, 1, cu::kFlagVisible, 0, 100, 1), Rec(0, 2001, 7, 24, 4, cu::kFlagVisible, 0, 100, 2)};
	r.core.onBatch(BatchOf({Ev(1, SrvFeed::kUnitCreated, 1, 1001, 7, 0, 21), Ev(2, SrvFeed::kUnitCreated, 0, 2001, 7, 0, 24)}), r.t);
	uint32_t seq = 3;
	float sx = 0, sy = 0, mx = 0, my = 0, wx = 0, wy = 0;
	EXPECT(cu::plotCentre(r.g, 1, 2, sx, sy).ok() && cu::plotCentre(r.g, 3, 2, mx, my).ok() && cu::plotCentre(r.g, 4, 2, wx, wy).ok());
	auto pos = [&](float x, float y, bool arrival) {
		SrvFeed::Batch b = BatchOf({Mark(seq, (int)r.id, 1), Pos(seq + 1, 1, 1001, x, y, 0, arrival)});
		seq += 2;
		r.core.onBatch(b, r.t);
	};
	if(exe == 2 || exe == 6 || sSeen)
		pos(sx, sy, false);   // a position, not an arrival (an arrival drops the root: the unit at its plot)
	for(int k = 0; k < 3; ++k)
		EXPECT(r.frame());
	EXPECT(r.figs(1, 1001).empty() != sSeen);   // fogged: not drawn before the action; seen: drawn on S
	const uint32_t fightSeq = seq + 2;
	{
		r.port.units = {Rec(1, 1001, 7, 24, 1, cu::kFlagVisible, 10, 100, seq + 7)};   // 2001 is gone, 1001 on W
		SrvFeed::Batch b = BatchOf({Ev(seq, SrvFeed::kUnitTeleported, 1, 1001, sSeen ? 23 : 22), Ev(seq + 1, SrvFeed::kUnitTeleported, 1, 1001, 23)});
		AddCombat(b, seq + 2, 1, 1001, 0, 2001, (uint16_t)(kFightFlags | SrvFeed::kCombatDefenderRetaliates), 4251, 10, 100);
		b.events.push_back(Ev(seq + 3, SrvFeed::kUnitSetDamage, 0, 2001, 100, 0));
		b.events.push_back(Ev(seq + 4, SrvFeed::kUnitDestroyedInCombat, 0, 2001));
		b.events.push_back(Ev(seq + 5, SrvFeed::kUnitDestroyed, 0, 2001));
		b.events.push_back(Ev(seq + 6, SrvFeed::kUnitSetDamage, 1, 1001, 10, 0));
		AddMove(b, seq + 7, 1, 1001, {24});
		seq += 8;
		r.core.onBatch(b, r.t);
	}
	int endFrame = -1, walk = -1, namedFrame = -1;
	const int walkFrames = exe == 3 ? 45 : 20;
	const float ax = exe == 3 ? sx : mx, ay = exe == 3 ? sy : my;
	std::pair<float, float> prev(0.0f, 0.0f);
	bool havePrev = false;
	const bool trace = getenv("FOGATTACK_TRACE") != nullptr;
	for(int frame = 0; frame < 30 * 30; ++frame)
	{
		if((exe == 1 || exe == 4 || exe == 6) && frame == 1)
			pos(mx, my, false);
		if(walk >= 0 && walk <= walkFrames)
		{
			const float a = (float)walk / (float)walkFrames;
			pos(ax + (wx - ax) * a, ay + (wy - ay) * a, walk == walkFrames);
			walk++;
		}
		EXPECT(r.frame());
		const auto a = r.figs(1, 1001);
		const std::pair<float, float> c = Centroid(a);
		bool endedHere = false;
		for(const FightEndRecord& e : r.af.lastFightEnds())
			endedHere = endedHere || e.end.seq == fightSeq;
		double mt = 0;
		bool me = false;
		const bool hasMotion = r.runner.motionOf(1, 1001, mt, me);
		if(trace && frame < 400)
		{
			int listed = 0, lx = -1, ly = -1, root = 0;
			for(const cu::UnitInput& u : r.bf.copies[1].units)
				if(u.player == 1 && u.id == 1001)
				{
					listed = 1;
					lx = u.plot_x;
					ly = u.plot_y;
					root = u.has_root ? 1 : 0;
				}
			printf("fogattack trace %s frame %d: figures %zu centroid S %.1f M %.1f W %.1f; named %d kept %d motion %d; listed %d "
			       "plot (%d, %d) root %d\n",
			       name, frame, a.size(), a.empty() ? -1.0f : Dist(c, sx, sy), a.empty() ? -1.0f : Dist(c, mx, my),
			       a.empty() ? -1.0f : Dist(c, wx, wy), (int)r.af.hold().named(1, 1001), (int)r.af.keptForReturn(1, 1001),
			       (int)hasMotion, listed, lx, ly, root);
		}
		if(!n.started && hasMotion && !me && r.af.hold().named(1, 1001) && !a.empty())
		{
			n.started = true;
			n.startM = Dist(c, mx, my);
			n.startW = Dist(c, wx, wy);
		}
		// ticket 5138: the fight's frames from the one after the hold first names the attacker (the drain's frame: the
		// filter ran before the close that began the hold) to the one before its end
		const bool counting = namedFrame >= 0 && frame > namedFrame;
		if(namedFrame < 0 && r.af.hold().named(1, 1001))
			namedFrame = frame;
		if(endFrame < 0 && !endedHere && counting)
		{
			n.fightFrames++;
			if(!a.empty())
			{
				n.fightDrawn++;
				n.fightMaxS = (std::max)(n.fightMaxS, Dist(c, sx, sy));
			}
			if(r.fogLast.kept)
				n.keptFrames++;
		}
		if(endedHere && endFrame < 0)
		{
			n.ended = true;
			endFrame = frame;
			walk = 0;   // the EXE dispatches the advance after the fight's OwnerEnd
			continue;
		}
		if(endFrame >= 0)
		{
			n.afterFrames++;
			if(r.fogLast.kept)
				n.afterKept++;
			if(!a.empty())
			{
				n.afterDrawn++;
				n.afterMaxW = (std::max)(n.afterMaxW, Dist(c, wx, wy));
				n.afterMinS = (std::min)(n.afterMinS, Dist(c, sx, sy));
				if(havePrev)
					n.snap = (std::max)(n.snap, Dist(c, prev.first, prev.second));
				prev = c;
				havePrev = true;
			}
			if(frame - endFrame > walkFrames + 120)
				break;
		}
	}
	printf("fogattack %-22s start: %6.1f from M, %6.1f from W; after the end: farthest %6.1f from W, nearest %6.1f to S, "
	       "step %6.1f, drawn %d of %d frames; from table %llu\n",
	       name, n.startM, n.startW, n.afterMaxW, n.afterMinS, n.snap, n.afterDrawn, n.afterFrames,
	       (unsigned long long)r.runner.motionCounters().sidesFromTable);
	printf("fogattack %-22s fight (5138, keep %d): drawn %d of %d frames, fog kept %d frames (%d after the end), farthest drawn "
	       "%.1f from S\n",
	       name, keep ? 1 : 0, n.fightDrawn, n.fightFrames, n.keptFrames, n.afterKept, n.fightMaxS);
	printf("fogattack %-22s holds (5137, hold end %d): teleport holds begun %llu, ended by a combat %llu, by a position %llu\n", name,
	       holdEnd ? 1 : 0, (unsigned long long)r.core.posCounters().teleHolds, (unsigned long long)r.core.posCounters().teleByFight,
	       (unsigned long long)r.core.posCounters().teleByPos);
	if(trace)
		for(const std::string& l : g_log)
			if(l.find("positions:") != std::string::npos || l.find("F9") != std::string::npos)
				printf("fogattack log %s: %s\n", name, l.c_str());
	return true;
}

// Ticket 5138: the attacker drawn in every frame its fight runs (from the frame after the drain's to the end), the fog
// filter's keep in no frame after the end. nopos and walk_from_s need the keep (their scene plot is the fogged held plot S;
// fogged: kept every fight frame); the other arms never need it (kept 0: the filter as before 5138). Ticket 5137: seen_nopos
// and root_s need it too (the combat ends the teleport hold, so their scene plot is the advance's walk-start M, fogged, not
// the record's seen plot W beside a held root; their numbers are those of main for seen_nopos).
bool FogAttackDrawnInFight(const FogAttackNumbers& n, bool needsKeep)
{
	EXPECT(n.started && n.ended);
	EXPECT(n.fightFrames > 0 && n.fightDrawn == n.fightFrames);
	EXPECT(needsKeep ? n.keptFrames == n.fightFrames : n.keptFrames == 0);
	EXPECT(n.afterKept == 0);
	return true;
}
// Stock's picture (5129): the fight from M (the attacker's start in M's slots), then the walk from where the figures stand
// onto W; never back on S (S is 192 world units from W, M 64). With 5138's measure above.
bool FogAttackCase5138(int exe, const char* name, bool needsKeep)
{
	FogAttackNumbers n;
	if(!FogAttack(exe, name, n))
		return false;
	EXPECT(FogAttackDrawnInFight(n, needsKeep));
	EXPECT(n.startM < 24.0f);
	if(exe == 3)
	{
		// the EXE walks its unit S -> W after the end (the arm's premise: its visual left on S): the figures go from where
		// they fought (M) into that walk's roots, no snap; the stock "never back on S" check does not apply to this arm
		EXPECT(n.snap < 16.0f && n.afterDrawn == n.afterFrames);
		return true;
	}
	EXPECT(n.afterMaxW < 80.0f && n.afterMinS > 100.0f && n.snap < 16.0f);
	return true;
}
// 5129's rows with 5138's measure (root_s and root_s_late, exe 2 and 6, are ticket 5137's rows below: they fight from S
// until its fix)
bool CaseFogAttackNoPos() { return FogAttackCase5138(0, "fogattack_nopos", true); }
bool CaseFogAttackTelePos() { return FogAttackCase5138(1, "fogattack_telepos", false); }
bool CaseFogAttackWalkFromS() { return FogAttackCase5138(3, "fogattack_walk_from_s", true); }
bool CaseFogAttackSeenTelePos() { return FogAttackCase5138(4, "fogattack_seen_telepos", false); }
// seen_nopos (the AiSkipVisualDrain shape of a seen unit, its teleport shown only after the end): on main it was listed by its
// seen record plot W with the held root on S (5138: kept 0); since 5137 the fog filter's keep draws it from M in every fight
// frame, with main's numbers (start 0.2 from M, after the end 62.7 / 129.3, drawn 174 of 174; ff-cases.txt)
bool CaseFogAttackSeenNoPos() { return FogAttackCase5138(5, "fogattack_seen_nopos", true); }
// Ticket 5137 (W315, 2026-12-10, fork #36): the report's shape, an EXE root left on the fogged S. Stock fights from M (the
// EXE dispatches the teleports before the combat in its queue [I]); main fights from the held root S (5129: start 126.7
// from M). root_s: no EXE position for the teleports before the end, so after 5137's fix (the hold ends at M with no root)
// its scene plot is the advance's walk-start M, fogged: the keep draws it (needsKeep true, as nopos); root_s_late: the
// EXE's position at M the frame after the drain makes it listed by its seen record plot W (no keep).
bool CaseFogAttackRootS() { return FogAttackCase5138(2, "fogattack_root_s", true); }
bool CaseFogAttackRootSLate() { return FogAttackCase5138(6, "fogattack_root_s_late", false); }
// Ticket 5137's off arm (UnitsCore::setFightEndsTeleportHold(false) = main): both rows fight from S with main's numbers of the
// failing-first run (server/evidence/0042/5137/ff-cases.txt, 2026-12-10 15:51, main 5715aa33e's code): the fight starts on S
// (126.7 from M) and is not kept; after the end root_s 62.7 from W / 129.3 to S, root_s_late 189.1 / 3.4 (back on S)
bool CaseFogAttackRootSOff()
{
	FogAttackNumbers a, b;
	// 5596 (W357c, 2026-12-15): both arms with main's striker rule as well (setStrikerOwnTarget(false)). With 5596's rule the
	// strikers close to their own target's reach from the held root S, about 190 units out, and this fight (340 frames on
	// main) reaches the 12 s limit (360 frames, AnimFailed); the arm stands for main's hold rule, which no player reaches
	// (the hold end is the product's default), so it keeps main's numbers
	if(!FogAttack(2, "fogattack_root_s_off", a, true, false, false) ||
	   !FogAttack(6, "fogattack_root_s_late_off", b, true, false, false))
		return false;
	for(const FogAttackNumbers* n : {&a, &b})
		EXPECT(n->started && n->ended && std::fabs(n->startM - 126.7f) < 0.1f && n->keptFrames == 0);
	EXPECT(std::fabs(a.afterMaxW - 62.7f) < 0.1f && std::fabs(a.afterMinS - 129.3f) < 0.1f);
	EXPECT(std::fabs(b.afterMaxW - 189.1f) < 0.1f && std::fabs(b.afterMinS - 3.4f) < 0.1f);
	return true;
}

// Ticket 5137, the core alone (no controller, no fog): an EXE root on S = 21, two teleports S -> 22 -> M = 23 (held at the
// root), a combat naming the unit, the advance M -> W = 24 (kind 12) in one drain; arm `late`: the kind 12 comes before the
// combat (a walk opened while held). On: the hold ends at the combat (teleByFight 1), the unit has no root and is listed at
// M (3, 2), the walk's start; off (main): listed at its stale root (100, 200).
bool CaseTeleportFightWalkFrom()
{
	for(int arm = 0; arm < 4; ++arm)
	{
		const bool on = arm < 2, walkFirst = (arm & 1) != 0;
		FakePort port;
		port.units = {Rec(0, 1001, 7, 21, 4, cu::kFlagVisible, 0, 100, 1), Rec(1, 2001, 7, 24, 4, cu::kFlagVisible, 0, 100, 2)};
		port.players = {Player(0, 3, 5, 0), Player(1, 3, 5, 0)};
		UnitsCore core(port, Log);
		core.setDatabase(TestLookups(), nullptr);
		core.setPositionsExe(true);
		core.setFightEndsTeleportHold(on);
		core.onBatch(BatchOf({Ev(1, SrvFeed::kUnitCreated, 0, 1001, 7), Ev(2, SrvFeed::kUnitCreated, 1, 2001, 7)}), 0);
		BuiltFrame bf;
		core.build(nullptr, nullptr, 0, bf, 10);
		core.onBatch(BatchOf({Mark(3, 300, 1), Pos(4, 0, 1001, 100, 200, 2)}), 10);
		core.build(nullptr, nullptr, 10, bf, 11);
		const cu::UnitInput* u = UnitOf(bf, 1001);
		EXPECT(u && u->has_root && u->root_x == 100);
		port.units = {Rec(0, 1001, 7, 24, 4, cu::kFlagVisible, 10, 100, 9)};   // 2001 gone, 1001 on W
		SrvFeed::Batch b = BatchOf({Ev(5, SrvFeed::kUnitTeleported, 0, 1001, 22), Ev(6, SrvFeed::kUnitTeleported, 0, 1001, 23)});
		if(walkFirst)
			AddMove(b, 7, 0, 1001, {23, 24});
		AddCombat(b, 8, 0, 1001, 1, 2001, kFightFlags, 4251, 10, 100);
		b.events.push_back(Ev(9, SrvFeed::kUnitDestroyed, 1, 2001));
		if(!walkFirst)
			AddMove(b, 10, 0, 1001, {23, 24});
		core.onBatch(b, 20);
		core.build(nullptr, nullptr, 20, bf, 12);
		u = UnitOf(bf, 1001);
		const PosCounters& p = core.posCounters();
		printf("teleport_fight_walk_from (on %d, walk first %d): root %d (%.0f, %.0f) plot (%d, %d) walking %d; holds %llu, ended by a "
		       "combat %llu\n",
		       on ? 1 : 0, walkFirst ? 1 : 0, u && u->has_root ? 1 : 0, u ? u->root_x : -1.0f, u ? u->root_y : -1.0f, u ? u->plot_x : -1,
		       u ? u->plot_y : -1, core.walking(0, 1001) ? 1 : 0, (unsigned long long)p.teleHolds, (unsigned long long)p.teleByFight);
		EXPECT(u && core.walking(0, 1001) && p.teleHolds == 1);
		if(on)
			EXPECT(!u->has_root && u->plot_x == 3 && u->plot_y == 2 && p.teleByFight == 1);
		else
			EXPECT(u->has_root && u->root_x == 100 && u->root_y == 200 && p.teleByFight == 0);
		// the EXE's walk: its first position M -> W, then its arrival on W (24 = (4, 2)): the unit at W, no hold left
		core.onBatch(BatchOf({Mark(11, 301, 1), Pos(12, 0, 1001, 230, 200, 2)}), 30);
		core.onBatch(BatchOf({Mark(13, 302, 1), Pos(14, 0, 1001, 0, 0, 0, true)}), 40);
		core.build(nullptr, nullptr, 40, bf, 13);
		u = UnitOf(bf, 1001);
		EXPECT(u && !u->has_root && u->plot_x == 4 && u->plot_y == 2 && !core.walking(0, 1001));
	}
	return true;
}
// Ticket 5151, the core alone (no controller, no fog): a walk 21 -> 22 -> M = 23 (kind 12), a combat naming the walker, its
// advance onto W = 24 (kind 12, the record's plot) in one drain, then the walk's EXE arrival. Arms: 0 an in-walk position at
// (300, 200) and the arrival there; 1 that position and the bridge's arrival with no position (0, 0); 2 no position and the
// arrival (0, 0) (no root); 3 as 0 with setArrivalKeepsAdvance(false); 4 as 0 with no kind 12 after the combat (no advance).
// On (0, 1): the root kept at (300, 200), arrivalsKeptForAdvance 1; arm 2: the snap (no root, listed at W (4, 2)),
// arrivalsSnappedNoPos 1; arms 3 and 4: the snap as before 5151, no counter.
bool CaseArrivalKeepsAdvance()
{
	for(int arm = 0; arm < 5; ++arm)
	{
		FakePort port;
		port.units = {Rec(0, 1001, 7, 21, 4, cu::kFlagVisible, 0, 100, 1), Rec(1, 2001, 7, 24, 4, cu::kFlagVisible, 0, 100, 2)};
		port.players = {Player(0, 3, 5, 0), Player(1, 3, 5, 0)};
		UnitsCore core(port, Log);
		core.setDatabase(TestLookups(), nullptr);
		core.setPositionsExe(true);
		EXPECT(core.arrivalKeepsAdvance());   // the default
		core.setArrivalKeepsAdvance(arm != 3);
		core.onBatch(BatchOf({Ev(1, SrvFeed::kUnitCreated, 0, 1001, 7), Ev(2, SrvFeed::kUnitCreated, 1, 2001, 7)}), 0);
		BuiltFrame bf;
		core.build(nullptr, nullptr, 0, bf, 10);
		port.units = {Rec(0, 1001, 7, arm == 4 ? 23 : 24, 4, cu::kFlagVisible, 10, 100, 9)};   // 2001 gone; 1001 on W (M: no advance)
		SrvFeed::Batch b = BatchOf({});
		AddMove(b, 3, 0, 1001, {22, 23});
		AddCombat(b, 4, 0, 1001, 1, 2001, kFightFlags, 4251, 10, 100);
		b.events.push_back(Ev(5, SrvFeed::kUnitDestroyed, 1, 2001));
		if(arm != 4)
			AddMove(b, 6, 0, 1001, {24});
		core.onBatch(b, 10);
		core.build(nullptr, nullptr, 10, bf, 11);
		EXPECT(core.walking(0, 1001));
		if(arm != 2)
			core.onBatch(BatchOf({Mark(7, 300, 1), Pos(8, 0, 1001, 300, 200, 2)}), 20);
		const bool noPos = arm == 1 || arm == 2;
		core.onBatch(BatchOf({Mark(9, 301, 1), Pos(10, 0, 1001, noPos ? 0.0f : 300.0f, noPos ? 0.0f : 200.0f, noPos ? 0.0f : 2.0f, true)}), 30);
		core.build(nullptr, nullptr, 30, bf, 12);
		const cu::UnitInput* u = UnitOf(bf, 1001);
		const PosCounters& p = core.posCounters();
		printf("arrival_keeps_advance (arm %d): walking %d root %d (%.0f, %.0f) plot (%d, %d); kept %llu, snapped with no position %llu\n", arm,
		       core.walking(0, 1001) ? 1 : 0, u && u->has_root ? 1 : 0, u ? u->root_x : -1.0f, u ? u->root_y : -1.0f, u ? u->plot_x : -1,
		       u ? u->plot_y : -1, (unsigned long long)p.arrivalsKeptForAdvance, (unsigned long long)p.arrivalsSnappedNoPos);
		EXPECT(u && !core.walking(0, 1001) && p.arrived == 1);
		if(arm == 0 || arm == 1)
			EXPECT(u->has_root && u->root_x == 300 && u->root_y == 200 && p.arrivalsKeptForAdvance == 1 && p.arrivalsSnappedNoPos == 0);
		else if(arm == 2)
			EXPECT(!u->has_root && u->plot_x == 4 && u->plot_y == 2 && p.arrivalsKeptForAdvance == 0 && p.arrivalsSnappedNoPos == 1);
		else
			EXPECT(!u->has_root && p.arrivalsKeptForAdvance == 0 && p.arrivalsSnappedNoPos == 0);
		if(arm == 0)
		{
			// the advance after the fight: the EXE's positions M -> W (no walk open) and its arrival on W: the unit at W
			core.onBatch(BatchOf({Mark(11, 302, 1), Pos(12, 0, 1001, 330, 200, 2)}), 40);
			core.onBatch(BatchOf({Mark(13, 303, 1), Pos(14, 0, 1001, 0, 0, 0, true)}), 50);
			core.build(nullptr, nullptr, 50, bf, 13);
			u = UnitOf(bf, 1001);
			EXPECT(u && !u->has_root && u->plot_x == 4 && u->plot_y == 2 && p.arrivalsIdle == 1 && p.arrivalsKeptForAdvance == 1);
		}
	}
	return true;
}

// The off arm (MotionRig::fightKeepsFogged false = UnitsOptions::fightKeepsFogged false = the filter before 5138): main's
// picture of 5129's fogattack_main.txt: nopos's and walk_from_s's attacker not drawn in any frame of its fight, after the
// end the same numbers as main (nopos 62.7 / 129.3 / 3.2, walk_from_s 190.7 / 2.2 / 4.3); telepos as with the keep.
bool CaseFogAttackOff()
{
	FogAttackNumbers a, b, c;
	if(!FogAttack(0, "fogattack_nopos_off", a, false) || !FogAttack(3, "fogattack_walk_from_s_off", b, false) ||
	   !FogAttack(1, "fogattack_telepos_off", c, false))
		return false;
	EXPECT(!a.started && a.ended && a.fightFrames > 0 && a.fightDrawn == 0 && a.keptFrames == 0);
	EXPECT(!b.started && b.ended && b.fightFrames > 0 && b.fightDrawn == 0 && b.keptFrames == 0);
	EXPECT(std::fabs(a.afterMaxW - 62.7f) < 0.1f && std::fabs(a.afterMinS - 129.3f) < 0.1f && std::fabs(a.snap - 3.2f) < 0.1f);
	EXPECT(std::fabs(b.afterMaxW - 190.7f) < 0.1f && std::fabs(b.afterMinS - 2.2f) < 0.1f && std::fabs(b.snap - 4.3f) < 0.1f);
	EXPECT(FogAttackDrawnInFight(c, false) && c.startM < 24.0f);
	return true;
}

// Ticket 5138 (W231's live fog3 shape, 5139 READY (2b)/(2c) [L]): S = 21 unseen, P1 = 22, M = 23 and W = 24 seen. The
// attacker's step out of the fog is a seen step, so the DLL publishes ONE kind-12 walk S -> 22 -> 23 (no teleport), then
// the combat at W (kill) and the advance onto W (kind 12) in the same drain. The fight waits behind the open walk (5066
// (a), fight after walk on). The EXE: its first walk position `firstPos` frames after the drain (live: 0.16 s), then one
// per frame along S -> M for 30 frames and an arrival; after the fight's OwnerEnd the advance M -> W (20 frames). Stock
// draws the attacker from the walk's start, in its fight and on its advance (W231 2b).
struct FogWalkNumbers
{
	int frames = 0, drawn = 0;          // the frames from the one after the drain to the advance's arrival, those drawn
	int firstDrawn = -1;                // the first of them with the attacker drawn (0 = the frame after the drain)
	int walkKept = 0, fightKept = 0;    // frames the fog filter kept a unit while it walked / while a fight named it
	bool ended = false;
	float startS = -1;                  // the first drawn centroid's distance to S
	float snap = 0;                     // the largest centroid step between two drawn frames
	int snapFrame = -1;                 // the frame of that step
	int fightStart = -1, endFrame = -1; // the frame the hold first names the attacker, the fight's end frame
	// ticket 5151: the walk's arrival (the frame of its arrival record, firstPos + 30) and the advance after the fight
	int arrivalFrame = -1;
	float arrivalStep = 0;              // the largest centroid step in the arrival's frame and the two after it
	bool started = false;
	float startM = -1, startW = -1;     // the fight's start centroid (its first frame with a fight motion) to M and to W
	float endStep = 0;                  // the largest centroid step in the fight's end frame and the two after it
	float afterFirstM = -1;             // after the end: the first drawn centroid's distance to M (the advance's start)
	float afterSnap = 0;                // after the end: the largest centroid step between two drawn frames
	float afterMaxW = 0;                // after the end: the largest centroid distance from W
	float lastW = -1;                   // the last drawn centroid's distance to W (the advance's end)
	uint64_t keptArrivals = 0, snappedNoPos = 0;   // PosCounters::arrivalsKeptForAdvance / arrivalsSnappedNoPos at the run's end
};
// keepAdvance (ticket 5151): UnitsCore::setArrivalKeepsAdvance (the product's default on); false: the rule before 5151
bool FogWalk(int firstPos, const char* name, FogWalkNumbers& n, bool keep = true, bool keepAdvance = true)
{
	MotionRig r;
	g_log.clear();
	r.posExe = true;
	r.fightKeepsFogged = keep;
	if(!r.open())
	{
		printf("fogwalk: open: %s\n", r.why.c_str());
		return false;
	}
	EXPECT(r.core.arrivalKeepsAdvance());   // the default
	r.core.setArrivalKeepsAdvance(keepAdvance);
	r.af.setFightAfterWalk(true);
	r.runner.setUnplacedFromTable(true);
	r.fog.assign(80, 0);
	r.fog[21] = 1;   // S seen, not visible; 22, 23, 24 visible
	r.port.units = {Rec(1, 1001, 7, 21, 1, cu::kFlagVisible, 0, 100, 1), Rec(0, 2001, 7, 24, 4, cu::kFlagVisible, 0, 100, 2)};
	r.core.onBatch(BatchOf({Ev(1, SrvFeed::kUnitCreated, 1, 1001, 7, 0, 21), Ev(2, SrvFeed::kUnitCreated, 0, 2001, 7, 0, 24)}), r.t);
	uint32_t seq = 3;
	float sx = 0, sy = 0, mx = 0, my = 0, wx = 0, wy = 0;
	EXPECT(cu::plotCentre(r.g, 1, 2, sx, sy).ok() && cu::plotCentre(r.g, 3, 2, mx, my).ok() && cu::plotCentre(r.g, 4, 2, wx, wy).ok());
	auto pos = [&](float x, float y, bool arrival) {
		SrvFeed::Batch b = BatchOf({Mark(seq, (int)r.id, 1), Pos(seq + 1, 1, 1001, x, y, 0, arrival)});
		seq += 2;
		r.core.onBatch(b, r.t);
	};
	for(int k = 0; k < 3; ++k)
		EXPECT(r.frame());
	EXPECT(r.figs(1, 1001).empty());   // on S, unseen: not drawn before the action
	const uint32_t fightSeq = seq + 1;
	{
		r.port.units = {Rec(1, 1001, 7, 24, 1, cu::kFlagVisible, 10, 100, seq + 6)};
		SrvFeed::Batch b;
		AddMove(b, seq, 1, 1001, {22, 23});
		AddCombat(b, seq + 1, 1, 1001, 0, 2001, (uint16_t)(kFightFlags | SrvFeed::kCombatDefenderRetaliates), 4251, 10, 100);
		b.events.push_back(Ev(seq + 2, SrvFeed::kUnitSetDamage, 0, 2001, 100, 0));
		b.events.push_back(Ev(seq + 3, SrvFeed::kUnitDestroyedInCombat, 0, 2001));
		b.events.push_back(Ev(seq + 4, SrvFeed::kUnitDestroyed, 0, 2001));
		b.events.push_back(Ev(seq + 5, SrvFeed::kUnitSetDamage, 1, 1001, 10, 0));
		AddMove(b, seq + 6, 1, 1001, {24});
		seq += 7;
		r.core.onBatch(b, r.t);
	}
	const int walkFrames = 30, advFrames = 20;
	int walk = -1, adv = -1, endFrame = -1;
	std::pair<float, float> prev(0.0f, 0.0f);
	bool havePrev = false;
	n.arrivalFrame = firstPos + walkFrames;
	for(int frame = 0; frame < 30 * 30; ++frame)
	{
		if(frame == firstPos)
			walk = 0;
		if(walk >= 0 && walk <= walkFrames)
		{
			const float a = (float)walk / (float)walkFrames;
			pos(sx + (mx - sx) * a, sy + (my - sy) * a, walk == walkFrames);
			walk++;
		}
		if(adv >= 0 && adv <= advFrames)
		{
			const float a = (float)adv / (float)advFrames;
			pos(mx + (wx - mx) * a, my + (wy - my) * a, adv == advFrames);
			adv++;
		}
		EXPECT(r.frame());
		const auto a = r.figs(1, 1001);
		bool endedHere = false;
		for(const FightEndRecord& e : r.af.lastFightEnds())
			endedHere = endedHere || e.end.seq == fightSeq;
		if(endedHere && endFrame < 0)
		{
			n.ended = true;
			endFrame = frame;
			n.endFrame = frame;
			adv = 0;
		}
		n.frames++;
		if(r.fogLast.kept)
			(r.af.hold().named(1, 1001) ? n.fightKept : n.walkKept)++;
		double mt = 0;
		bool me = false;
		const bool hasMotion = r.runner.motionOf(1, 1001, mt, me);
		if(!a.empty())
		{
			const std::pair<float, float> c = Centroid(a);
			n.drawn++;
			if(n.firstDrawn < 0)
			{
				n.firstDrawn = frame;
				n.startS = Dist(c, sx, sy);
			}
			const float step = havePrev ? Dist(c, prev.first, prev.second) : 0.0f;
			if(havePrev && step > n.snap)
			{
				n.snap = step;
				n.snapFrame = frame;
			}
			// ticket 5151: the walk's arrival, the fight's start and the advance after the fight's end
			if(frame >= n.arrivalFrame && frame <= n.arrivalFrame + 2)
				n.arrivalStep = (std::max)(n.arrivalStep, step);
			if(endFrame >= 0 && frame >= endFrame && frame <= endFrame + 2)
				n.endStep = (std::max)(n.endStep, step);
			if(!n.started && hasMotion && !me && r.af.hold().named(1, 1001))
			{
				n.started = true;
				n.startM = Dist(c, mx, my);
				n.startW = Dist(c, wx, wy);
			}
			if(endFrame >= 0 && frame > endFrame)
			{
				if(n.afterFirstM < 0)
					n.afterFirstM = Dist(c, mx, my);
				else
					n.afterSnap = (std::max)(n.afterSnap, step);
				n.lastW = Dist(c, wx, wy);
				n.afterMaxW = (std::max)(n.afterMaxW, n.lastW);
			}
			prev = c;
			havePrev = true;
		}
		if(n.fightStart < 0 && r.af.hold().named(1, 1001))
			n.fightStart = frame;
		if(adv > advFrames + 30)
			break;
	}
	printf("fogwalk %-20s (keep %d, first position at frame %d): drawn %d of %d frames, first drawn at frame %d (%.1f from S), "
	       "kept walking %d, in the fight %d, largest step %.1f at frame %d, fight named at frame %d, ended at frame %d\n",
	       name, keep ? 1 : 0, firstPos, n.drawn, n.frames, n.firstDrawn, n.startS, n.walkKept, n.fightKept, n.snap, n.snapFrame,
	       n.fightStart, n.endFrame);
	n.keptArrivals = r.core.posCounters().arrivalsKeptForAdvance;
	n.snappedNoPos = r.core.posCounters().arrivalsSnappedNoPos;
	printf("fogwalk %-20s (5151) arrival at frame %d: largest step %.1f in its frame and the two after; fight start %.1f from M, %.1f "
	       "from W; at the end: largest step %.1f; after the end: first drawn %.1f from M, farthest %.1f from W, largest step %.1f, "
	       "last drawn %.1f from W; arrivals kept %llu, snapped with no position %llu\n",
	       name, n.arrivalFrame, n.arrivalStep, n.startM, n.startW, n.endStep, n.afterFirstM, n.afterMaxW, n.afterSnap, n.lastW,
	       (unsigned long long)n.keptArrivals, (unsigned long long)n.snappedNoPos);
	return true;
}

// Stock's picture of fog3 (W231 2b [L]): drawn from the walk's start, on S, and in every frame after. The keep counts a walk
// from the frame after its kind 12 (FightKeysOf), so the attacker shows from frame 1 (the drain's frame 0 hides it, one
// frame, as for a fight), kept until its first EXE position moves its root onto a seen plot (frames 1 .. firstPos - 1).
// Ticket 5151 (5138's draft (2)): before 5151 the walk's arrival snapped the root to the record's plot, W after the in-drain
// advance, a 68.3-unit step at the arrival's frame in both arms, before the fight that waited behind the walk. Stock: the
// fight starts where the walk arrived (M), and the advance walks M -> W after the fight's end. Checked: no step over 16
// units in the arrival's frame and the two after it, the fight's start within 24 of M, after the end no centroid farther
// than 80 from W (M is 64 from W, S 192), no step over 16, the last drawn within 24 of W (fogattack's measures; one plot is
// 64; a walk step here is 4.3, an advance step 3.2).
bool FogWalkCase(int firstPos, const char* name)
{
	FogWalkNumbers n;
	if(!FogWalk(firstPos, name, n))
		return false;
	EXPECT(n.ended);
	EXPECT(n.firstDrawn == 1 && n.drawn == n.frames - 1 && n.startS < 24.0f);
	EXPECT(n.walkKept == firstPos - 1 && n.fightKept == 0);
	EXPECT(n.arrivalStep < 16.0f);
	EXPECT(n.started && n.startM < 24.0f);
	EXPECT(n.endStep < 16.0f);   // 5151's fix: no jump back from W to M at the fight's end either
	EXPECT(n.afterFirstM >= 0.0f && n.afterMaxW < 80.0f && n.afterSnap < 16.0f && n.lastW >= 0.0f && n.lastW < 24.0f);
	EXPECT(n.keptArrivals == 1 && n.snappedNoPos == 0);
	return true;
}
bool CaseFogWalkOut() { return FogWalkCase(5, "fogwalk_out"); }             // the first position 5 frames after the drain
bool CaseFogWalkOutLate() { return FogWalkCase(40, "fogwalk_out_late"); }   // 40 frames (the EXE slow to dispatch)
// Ticket 5151's off arm (UnitsCore::setArrivalKeepsAdvance(false) = the rule before 5151): both rows give the base's numbers
// of the failing-first run exactly (server/evidence/0042/5151/ff-cases.txt, 2026-12-10 19:38 EST, task-0042-lead114's code):
// the arrival's step 68.3 (at frame 35 / 70), the fight laid out from W (start 65.3 from M, 2.2 from W), named at frame
// 36 / 71, ended at 238 / 273; after the end first drawn 2.2 from M, farthest 62.7 from W, step 3.2, last 2.2 from W.
// Ticket 5497 (2026-12-11): since 5186 (CombatParams::type2_phase2_turn, default on; unit-combat-server.md 18.108) the
// fight ends at 232 / 269. Both sides stand on W here, so 5186's bearing is read from a 0.17-unit offset of the attacker's
// figure centroid from the defender's centre (theta 39.3 degrees, phase 2 to 0.344 s, was the fixed 0.665 s); with the
// switch off the build gives 238 / 273 again (server/evidence/0042/5497/). Every other number of this arm is unchanged.
// Ticket 5964 (2026-12-23; CombatParams::wave_front_nearer, default on; 18.103): the fight ends at 212 / 249. Both sides stand on
// W, so the front test decides who strikes; with that switch alone off the build gives 232 / 269 and every number above again.
// In both rows all survivors are home at the End. The late row stays as it was. In the first the clock of that frame is 1e-14 s
// before the End (5.8333333333333233 against 5.833333333333333; the late row's is after its own), so the figures do not count as
// home yet (FightMotion::offsets, t <= end), and in the next frame this arm's root is on M: they run to meet it on its way
// back instead of jumping 64 units, first drawn 63.6 from M, never farther than 21.2 from W.
bool CaseFogWalkOutOff5151()
{
	FogWalkNumbers a, b;
	if(!FogWalk(5, "fogwalk_out_off5151", a, true, false) || !FogWalk(40, "fogwalk_out_late_off5151", b, true, false))
		return false;
	auto approx = [](float v, float want) { return std::fabs(v - want) < 0.1f; };
	for(const FogWalkNumbers* n : {&a, &b})
	{
		EXPECT(n->ended && n->started && n->firstDrawn == 1 && n->drawn == 899 && n->frames == 900 && n->fightKept == 0);
		EXPECT(approx(n->snap, 68.3f) && n->snapFrame == n->arrivalFrame && approx(n->arrivalStep, 68.3f));
		EXPECT(approx(n->startM, 65.3f) && approx(n->startW, 2.2f));
		EXPECT(approx(n->afterSnap, 3.2f) && approx(n->lastW, 2.2f));
		EXPECT(n->keptArrivals == 0 && n->snappedNoPos == 0);
	}
	// a difference of 1e-14 s decides between these two (above): another compiler may take the other one, the numbers before 5964
	EXPECT((approx(a.afterFirstM, 63.6f) && approx(a.afterMaxW, 21.2f) && approx(a.endStep, 1.7f)) ||
	       (approx(a.afterFirstM, 2.2f) && approx(a.afterMaxW, 62.7f) && approx(a.endStep, 64.0f)));
	EXPECT(approx(b.afterFirstM, 2.2f) && approx(b.afterMaxW, 62.7f) && approx(b.endStep, 64.0f));
	EXPECT(a.walkKept == 4 && a.arrivalFrame == 35 && a.fightStart == 36 && a.endFrame == 212);   // 232 before 5964, 238 before 5186
	EXPECT(b.walkKept == 39 && b.arrivalFrame == 70 && b.fightStart == 71 && b.endFrame == 249);  // 269 before 5964, 273 before 5186
	return true;
}
// The off arm (the filter before 5138 = main): hidden until the walk's first EXE position, never kept
bool CaseFogWalkOff()
{
	FogWalkNumbers a, b;
	if(!FogWalk(5, "fogwalk_out_off", a, false) || !FogWalk(40, "fogwalk_out_late_off", b, false))
		return false;
	EXPECT(a.ended && a.firstDrawn == 5 && a.walkKept == 0 && a.fightKept == 0);
	EXPECT(b.ended && b.firstDrawn == 40 && b.walkKept == 0 && b.fightKept == 0);
	return true;
}

// Ticket 5138's negative case (W231's live fog4 shape, 5139 READY (2a) [L]): the attacker hops S -> P3 by a fog-to-fog
// teleport (kind 13, S = 21 and P3 = 23 both unseen, W = 24 seen with the defender) and stops there, no attack; the EXE
// posts a position at P3 `posAt` frames after the drain (live: 0.18-0.21 s). The human cannot see it: the keep must not
// show it (no walk is open, no fight names it): never drawn, never kept, with the keep on and off alike.
bool CaseFogHopHidden()
{
	for(int keep = 1; keep >= 0; --keep)
	{
		MotionRig r;
		g_log.clear();
		r.posExe = true;
		r.fightKeepsFogged = keep != 0;
		if(!r.open())
		{
			printf("foghop: open: %s\n", r.why.c_str());
			return false;
		}
		r.af.setFightAfterWalk(true);
		r.runner.setUnplacedFromTable(true);
		r.fog.assign(80, 0);
		r.fog[21] = r.fog[22] = r.fog[23] = 1;
		r.port.units = {Rec(1, 1001, 7, 21, 1, cu::kFlagVisible, 0, 100, 1), Rec(0, 2001, 7, 24, 4, cu::kFlagVisible, 0, 100, 2)};
		r.core.onBatch(BatchOf({Ev(1, SrvFeed::kUnitCreated, 1, 1001, 7, 0, 21), Ev(2, SrvFeed::kUnitCreated, 0, 2001, 7, 0, 24)}), r.t);
		uint32_t seq = 3;
		float px = 0, py = 0;
		EXPECT(cu::plotCentre(r.g, 3, 2, px, py).ok());
		for(int k = 0; k < 3; ++k)
			EXPECT(r.frame());
		r.port.units = {Rec(1, 1001, 7, 23, 1, cu::kFlagVisible, 0, 100, seq), Rec(0, 2001, 7, 24, 4, cu::kFlagVisible, 0, 100, 2)};
		r.core.onBatch(BatchOf({Ev(seq, SrvFeed::kUnitTeleported, 1, 1001, 23)}), r.t);
		seq++;
		int drawn = 0, kept = 0, defenderDrawn = 0;
		const int posAt = 6;
		for(int frame = 0; frame < 120; ++frame)
		{
			if(frame == posAt)
			{
				SrvFeed::Batch b = BatchOf({Mark(seq, (int)r.id, 1), Pos(seq + 1, 1, 1001, px, py, 0, false)});
				seq += 2;
				r.core.onBatch(b, r.t);
			}
			EXPECT(r.frame());
			drawn += r.figs(1, 1001).empty() ? 0 : 1;
			defenderDrawn += r.figs(0, 2001).empty() ? 0 : 1;
			kept += r.fogLast.kept ? 1 : 0;
		}
		printf("foghop (keep %d): the hopper drawn %d of 120 frames, kept %d; the seen defender drawn %d\n", keep, drawn, kept,
		       defenderDrawn);
		EXPECT(drawn == 0 && kept == 0 && defenderDrawn == 120);
	}
	return true;
}
