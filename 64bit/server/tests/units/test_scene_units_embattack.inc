// test_scene_units_embattack.inc - ticket 5463 (epic 0042, a player report on VP 5.5.1): an embarked land unit ordered to
// attack a land unit two plots away (a walk over the water, then the attack, in one drain) wins and is drawn as land figures
// on the water. Written 2026-12-10 for this repository (GPL-3.0-or-later). Included by test_scene_units.cpp after
// test_scene_units_heldembark.inc (MotionRig, TestEnvEmbark, AddCombat, AddMove, kFightFlags, Pos, Mark, Centroid, Dist)
// inside its anonymous namespace; its cases are the embattack_* rows of kCases.
//
// The DLL's order (research unit-combat-server.md 18.109, read at the x64 pin 623567bc1): UnitAttackWithMove publishes the
// queued water steps (kind 12, A..B), CvUnitCombat::Attack posts the combat (kind 25) and resolves it at once (the
// defender's damage, death and removal), and the winner's advance UnitMove(T) -> CvUnit::move calls disembark(pOldPlot = B),
// which posts GameplayUnitEmbark(false) (kind 21, plot B) BEFORE setXY, then the advance's kind 12 [T]. The table at the
// drain's end has the attacker on T, not embarked. Stock's EXE plays queue B in that order: the boat walks A..B, fights,
// swaps its model at B and walks B -> T.
//
// Plots (Grid()'s 10 x 8, 64 world units apart): A = 21 (the start, water), M = 22, B = 23 (water, beside T), T = 24 (the
// defender's, land). Player 0 (the active team) attacks player 1. 1001 is a Warrior: 12 figures as land, 2 as the galley
// (TestEnvEmbark), so a drawn figure count above 2 is the land row.
//
// Variants:
//   'd' the report's order: 1001 embarked on A walks A -> M -> B, attacks 2001 on T, kills it, disembarks and advances;
//   'j' the adjacent attack: 1001 embarked on B attacks from there (no walk before the combat);
//   'l' the land control: 1001 not embarked on A (no kind 21), the same walk and fight.
// exePos: the EXE's position records of 1001. true: the walk A..B from 2 frames after the drain (20 frames) and its
// arrival on B; after the fight's end the advance B -> T (20 frames) and its arrival on T (as fogattack's: the EXE
// dispatches the advance after the fight's OwnerEnd). false (ticket 5470: was "none until the fight's end", a walk with no
// EXE record at all, which no hold can ever end: a fight behind it never starts, main's land control row included): no
// position before the walk's arrival record, which comes on B 22 frames after the drain with B's position; then the
// advance as for true.
//
// Measured: per frame the figure count and centroid of 1001; the frames in which land figures (count above 2) stand
// nearer to A, M or B than to T ("land on the water"), split into before the fight's start, in the fight and after its end;
// the frame of the first land figures and the centroid's distances to B and T then; the frame of the walk's arrival
// record on B; the fight's start frame and its centroid's distances to A, B and T; the centroid's distance to T 60
// frames after the advance's arrival; AnimFeed's movesDropped, fightWalkHeld and afterWalkReleased.

struct EmbAttackNumbers
{
	std::string name;
	int drainFrame = -1;          // the frame after the drain's batch (frame 0 of the loop)
	int firstLand = -1;           // the first loop frame with land figures (-1 never)
	float firstLandB = -1, firstLandT = -1;   // ticket 5470: that frame's centroid distances to B and T
	int arrival = -1;             // ticket 5470: the loop frame of the walk's arrival record on B (-1 none: the adjacent row)
	int fightStart = -1, fightEnd = -1;   // loop frames
	float startA = -1, startB = -1, startT = -1;   // the fight's first frame: centroid distances
	int landWaterBefore = 0, landWaterFight = 0, landWaterAfter = 0;   // land figures nearer a water plot than T
	int boatFight = 0;            // fight frames drawn with the boat (2 figures)
	float fightMaxT = 0;          // the centroid's largest distance from T in the fight
	float finalT = -1;            // 60 frames after the advance's arrival: the centroid's distance to T
	int finalFigs = 0;
	float finalT300 = -1, finalB300 = -1;   // 300 frames after the arrival: the centroid's distances to T and B
	uint64_t movesDropped = 0, fightWalkHeld = 0, afterWalkReleased = 0, creates = 0;
	// ticket 5470: AnimFeed's swap counters (printed on a line of their own, 'embattack5470 ...', so that the off row's
	// 'embattack <row> ...' lines can be compared byte for byte with main's)
	uint64_t swapsMarked = 0, swapsHeldWalk = 0, swapsHeldFight = 0, swapsApplied = 0, swapFollowSkipped = 0;
};

// MotionRig opened on TestEnvEmbark's database (the galley row) instead of TestEnvCombat's.
struct EmbAttackRig : MotionRig
{
	bool openEmbark()
	{
		if(posExe)
			core.setPositionsExe(true);
		if(!TestEnvEmbark()(L"", env, why))
			return false;
		prov = new cu::GameFilesProvider(env.gf);
		const cu::UnitStatus rs = res.open(*env.db, *prov);
		if(!rs.ok())
		{
			why = "art: " + rs.str();
			return false;
		}
		Lookups l;
		if(!l.load(*env.db, why))
			return false;
		core.setDatabase(l, &res);
		if(!runner.open(env.gf, *env.db, res, why))
			return false;
		af.setBuilds(runner.builds());
		af.setRunner(&runner);
		core.setAnimFeed(&af);
		const c5r::Status ds = draw.open(nullptr, env.gf, *env.db, env.exe, env.install);
		if(!ds.ok())
		{
			why = "draw: " + ds.str();
			return false;
		}
		draw.setPoseSource(runner.pose());
		cu::PlacementSource* ps = runner.fightPlacement(env.gf, env.install);
		if(!ps)
		{
			why = "fightPlacement: " + runner.motionWhy();
			return false;
		}
		draw.setPlacementSource(ps);
		port.players = {Player(0, 3, 5, 0), Player(1, 3, 5, 0)};
		ok = true;
		return true;
	}
};

// swapWaits: AnimFeed::setSwapWaitsBehind (ticket 5470; true is the product's default, false the rule before 5470).
bool EmbAttack(char variant, bool exePos, const char* name, EmbAttackNumbers& n, bool swapWaits = true)
{
	n.name = name;
	EmbAttackRig r;
	g_log.clear();
	r.rush = false;
	r.posExe = true;
	if(!r.openEmbark())
	{
		printf("embattack: open: %s\n", r.why.c_str());
		return false;
	}
	r.af.setFightAfterWalk(true);          // the product's default (render_units_fight_after_walk 1)
	r.af.setSwapWaitsBehind(swapWaits);    // ticket 5470
	r.runner.setUnplacedFromTable(true);   // the product's default (5079)
	const bool land = variant == 'l', adjacent = variant == 'j';
	const int start = adjacent ? 23 : 21;
	const uint8_t vis = cu::kFlagVisible, emb = land ? 0 : cu::kFlagEmbarked;
	r.port.units = {Rec(0, 1001, 7, start, 1, (uint8_t)(vis | emb), 0, 100, 1), Rec(1, 2001, 7, 24, 4, vis, 0, 100, 2)};
	r.core.onBatch(BatchOf({Ev(1, SrvFeed::kUnitCreated, 0, 1001, 7, 0, start), Ev(2, SrvFeed::kUnitCreated, 1, 2001, 7, 0, 24)}), r.t);
	uint32_t seq = 3;
	float ax = 0, ay = 0, mx = 0, my = 0, bx = 0, by = 0, tx = 0, ty = 0;
	EXPECT(cu::plotCentre(r.g, 1, 2, ax, ay).ok() && cu::plotCentre(r.g, 2, 2, mx, my).ok() && cu::plotCentre(r.g, 3, 2, bx, by).ok() &&
	       cu::plotCentre(r.g, 4, 2, tx, ty).ok());
	auto pos = [&](float x, float y, bool arrival) {
		SrvFeed::Batch b = BatchOf({Mark(seq, (int)r.id, 1), Pos(seq + 1, 0, 1001, x, y, 0, arrival)});
		seq += 2;
		r.core.onBatch(b, r.t);
	};
	for(int k = 0; k < 3; ++k)
		EXPECT(r.frame());
	const size_t figs0 = r.figs(0, 1001).size();
	printf("embattack %-16s before: %zu figures of 1001 (%s)\n", name, figs0, land ? "land" : "embarked");
	const uint32_t fightSeq = adjacent ? seq : seq + 1;
	{
		r.port.units = {Rec(0, 1001, 7, 24, 1, vis, 10, 100, seq + 8)};   // 2001 is gone, 1001 on T, not embarked
		SrvFeed::Batch b = BatchOf({});
		if(!adjacent)
			AddMove(b, seq++, 0, 1001, {22, 23});   // the water walk A..B, published before the attack
		AddCombat(b, seq++, 0, 1001, 1, 2001, (uint16_t)(kFightFlags | SrvFeed::kCombatDefenderRetaliates), 4263, 10, 100);
		b.events.push_back(Ev(seq++, SrvFeed::kUnitSetDamage, 1, 2001, 100, 0));
		b.events.push_back(Ev(seq++, SrvFeed::kUnitDestroyedInCombat, 1, 2001));
		b.events.push_back(Ev(seq++, SrvFeed::kUnitDestroyed, 1, 2001));
		b.events.push_back(Ev(seq++, SrvFeed::kUnitSetDamage, 0, 1001, 10, 0));
		if(!land)
			b.events.push_back(Ev(seq++, SrvFeed::kUnitEmbark, 0, 1001, 0, 0, 23));   // disembark(pOldPlot = B), before setXY
		AddMove(b, seq++, 0, 1001, {24});   // the advance
		r.core.onBatch(b, r.t);
	}
	// the EXE's walk A..B: its first position 2 frames after the drain's (the EXE dispatches queue B after the DLL's
	// update; 0974 / 5176 measured first positions within a few drawn frames)
	const int walkAt = !adjacent ? 2 : -1;
	int walk = 0;
	int adv = -1;                                // the EXE's advance B -> T, after the fight's end
	const int walkFrames = 20;
	int advArrived = -1;
	const bool trace = getenv("EMBATTACK_TRACE") != nullptr;
	for(int frame = 0; frame < 30 * 30; ++frame)
	{
		if(walkAt >= 0 && frame >= walkAt && walk <= walkFrames)
		{
			const float a = (float)walk / (float)walkFrames;
			if(exePos || walk == walkFrames)   // ticket 5470: false: the arrival record alone
				pos(ax + (bx - ax) * a, ay + (by - ay) * a, walk == walkFrames);
			if(walk == walkFrames)
				n.arrival = frame;
			walk++;
		}
		if(adv >= 0 && adv <= walkFrames)
		{
			const float a = (float)adv / (float)walkFrames;
			pos(bx + (tx - bx) * a, by + (ty - by) * a, adv == walkFrames);
			if(adv == walkFrames)
				advArrived = frame;
			adv++;
		}
		EXPECT(r.frame());
		const auto f = r.figs(0, 1001);
		const std::pair<float, float> c = Centroid(f);
		const bool landFigs = f.size() > 2;
		const float dA = f.empty() ? -1 : Dist(c, ax, ay), dM = f.empty() ? -1 : Dist(c, mx, my),
		            dB = f.empty() ? -1 : Dist(c, bx, by), dT = f.empty() ? -1 : Dist(c, tx, ty);
		const bool onWater = !f.empty() && (std::min)((std::min)(dA, dM), dB) < dT;
		bool endedHere = false;
		for(const FightEndRecord& e : r.af.lastFightEnds())
			endedHere = endedHere || e.end.seq == fightSeq;
		double mt = 0;
		bool me = false;
		const bool hasMotion = r.runner.motionOf(0, 1001, mt, me);
		const bool named = r.af.hold().named(0, 1001);
		if(trace && frame < 900 && (frame < 40 || frame % 10 == 0))
		{
			int listed = 0, lx = -1, ly = -1, root = 0;
			for(const cu::UnitInput& u : r.bf.copies[1].units)
				if(u.player == 0 && u.id == 1001)
				{
					listed = (u.flags & cu::kFlagEmbarked) ? 2 : 1;
					lx = u.plot_x;
					ly = u.plot_y;
					root = u.has_root ? 1 : 0;
				}
			printf("embattack trace %s frame %d: figures %zu centroid A %.1f B %.1f T %.1f; named %d motion %d; listed %d (2 embarked) "
			       "plot (%d, %d) root %d\n",
			       name, frame, f.size(), dA, dB, dT, (int)named, (int)hasMotion, listed, lx, ly, root);
		}
		if(n.firstLand < 0 && landFigs && !land)
		{
			n.firstLand = frame;
			n.firstLandB = dB;
			n.firstLandT = dT;
		}
		if(n.fightStart < 0 && hasMotion && !me && named && !f.empty())
		{
			n.fightStart = frame;
			n.startA = dA;
			n.startB = dB;
			n.startT = dT;
		}
		if(endedHere && n.fightEnd < 0)
		{
			n.fightEnd = frame;
			adv = 0;   // the EXE dispatches the advance after the fight's OwnerEnd
		}
		const bool inFight = n.fightStart >= 0 && n.fightEnd < 0;
		if(landFigs && onWater)
			(n.fightStart < 0 ? n.landWaterBefore : inFight ? n.landWaterFight : n.landWaterAfter)++;
		if(inFight)
		{
			n.boatFight += (!f.empty() && !landFigs) ? 1 : 0;
			n.fightMaxT = (std::max)(n.fightMaxT, dT);
		}
		if(advArrived >= 0 && frame - advArrived == 60)
		{
			n.finalT = dT;
			n.finalFigs = (int)f.size();
		}
		if(advArrived >= 0 && frame - advArrived >= 300)
		{
			n.finalT300 = dT;   // 10 s after the arrival: whether the figures ever reach T
			n.finalB300 = dB;
			break;
		}
	}
	const AnimCounters& ac = r.af.counters();
	n.movesDropped = ac.movesDropped;
	n.fightWalkHeld = ac.fightWalkHeld;
	n.afterWalkReleased = ac.afterWalkReleased;
	n.creates = ac.creates;
	n.swapsMarked = ac.swapsMarked;
	n.swapsHeldWalk = ac.swapsHeldWalk;
	n.swapsHeldFight = ac.swapsHeldFight;
	n.swapsApplied = ac.swapsApplied;
	n.swapFollowSkipped = ac.swapFollowSkipped;
	printf("embattack %-16s first land figures at frame %d; fight frames %d..%d, start %6.1f from A, %6.1f from B, %6.1f from T; "
	       "largest in the fight %6.1f from T; boat in the fight %d frames\n",
	       name, n.firstLand, n.fightStart, n.fightEnd, n.startA, n.startB, n.startT, n.fightMaxT, n.boatFight);
	printf("embattack %-16s walk arrival on B at frame %d; first land figures %6.1f from B, %6.1f from T (ticket 5470)\n", name,
	       n.arrival, n.firstLandB, n.firstLandT);
	printf("embattack %-16s land figures on the water: %d frames before the fight, %d in it, %d after its end; final %6.1f from T "
	       "with %d figures (300 frames after the arrival: %6.1f from T, %6.1f from B); movesDropped %llu fightWalkHeld %llu "
	       "afterWalkReleased %llu creates %llu\n",
	       name, n.landWaterBefore, n.landWaterFight, n.landWaterAfter, n.finalT, n.finalFigs, n.finalT300, n.finalB300,
	       (unsigned long long)n.movesDropped,
	       (unsigned long long)n.fightWalkHeld, (unsigned long long)n.afterWalkReleased, (unsigned long long)n.creates);
	printf("embattack5470 %-16s swap waits %d: swapsMarked %llu swapsHeldWalk %llu swapsHeldFight %llu swapsApplied %llu "
	       "swapFollowSkipped %llu\n",
	       name, (int)swapWaits, (unsigned long long)n.swapsMarked, (unsigned long long)n.swapsHeldWalk,
	       (unsigned long long)n.swapsHeldFight, (unsigned long long)n.swapsApplied, (unsigned long long)n.swapFollowSkipped);
	if(trace)
		for(const std::string& l : g_log)
			if(l.find("positions:") != std::string::npos || l.find("(5118)") != std::string::npos || l.find("UnitRefused") != std::string::npos)
				printf("embattack log %s: %s\n", name, l.c_str());
	return true;
}

// The investigation's rows (ticket 5463) printed their numbers and passed when the run completed (the fight started and
// ended and the advance arrived). Ticket 5470 turns the embarked rows into rows with stock's expectation (fix draft
// server/evidence/5463/fix-ticket-draft.txt, acceptance 1 and 2): the boat walks A..B, fights from B, swaps its model at
// B after the fight and walks B -> T. Half a plot (32 world units) is the bound for "on" a plot. The land control row
// keeps the completion test only (its numbers are main's: unchanged).
const float kEmbHalfPlot = 32.0f;

bool EmbAttackCase(char variant, bool exePos, const char* name)
{
	EmbAttackNumbers n;
	if(!EmbAttack(variant, exePos, name, n))
		return false;
	EXPECT(n.fightStart >= 0 && n.fightEnd > n.fightStart && n.finalT >= 0);
	if(variant == 'l')
		return true;
	// no land figures on the water before the fight's end; the first land figures come at (or after) the fight's end
	EXPECT(n.landWaterBefore == 0);
	EXPECT(n.landWaterFight == 0);
	EXPECT(n.firstLand >= n.fightEnd);
	// the fight: after the walk's arrival on B (the distance rows), from B, the attacker drawn with the boat in every frame
	if(variant == 'd')
		EXPECT(n.arrival >= 0 && n.fightStart >= n.arrival);
	EXPECT(n.startB >= 0 && n.startB <= kEmbHalfPlot);
	EXPECT(n.boatFight == n.fightEnd - n.fightStart);
	// after the fight: the land figures appear at B and walk to T
	EXPECT(n.firstLandB >= 0 && n.firstLandB <= kEmbHalfPlot);
	EXPECT(n.finalT <= kEmbHalfPlot && n.finalFigs > 2);
	// ticket 5470's path: one marked swap, kept behind the walk (distance rows) and by the fights' hold, applied once
	EXPECT(n.swapsMarked == 1 && n.swapsApplied == 1 && n.swapsHeldFight == 1);
	EXPECT(n.swapsHeldWalk == (variant == 'd' ? 1u : 0u));
	return true;
}

bool CaseEmbAttackDistance() { return EmbAttackCase('d', true, "embattack_distance"); }
bool CaseEmbAttackDistanceNoPos() { return EmbAttackCase('d', false, "embattack_dist_nopos"); }
bool CaseEmbAttackAdjacent() { return EmbAttackCase('j', true, "embattack_adjacent"); }
bool CaseEmbAttackLand() { return EmbAttackCase('l', true, "embattack_land"); }

// Ticket 5470 (lead-0042 #39844): the marked attacker is removed (kind 14, a later batch) while its swap waits behind its
// walk (no EXE record of the walk ever comes). Its wait is forgotten at the removal (swapsDropped, nothing left in
// m_swapWaiting, also after the queue it waited in has played out), and a later table-follow swap (4739) of another unit
// (3001, embarked in the table with no event) still happens.
bool CaseEmbAttackGone()
{
	EmbAttackRig r;
	g_log.clear();
	r.rush = false;
	r.posExe = true;
	if(!r.openEmbark())
	{
		printf("embattack_gone: open: %s\n", r.why.c_str());
		return false;
	}
	r.af.setFightAfterWalk(true);
	r.runner.setUnplacedFromTable(true);
	const uint8_t vis = cu::kFlagVisible, emb = cu::kFlagEmbarked;
	r.port.units = {Rec(0, 1001, 7, 21, 1, (uint8_t)(vis | emb), 0, 100, 1), Rec(0, 3001, 7, 40, 1, vis, 0, 100, 3),
	                Rec(1, 2001, 7, 24, 4, vis, 0, 100, 2)};
	r.core.onBatch(BatchOf({Ev(1, SrvFeed::kUnitCreated, 0, 1001, 7, 0, 21), Ev(2, SrvFeed::kUnitCreated, 1, 2001, 7, 0, 24),
	                        Ev(3, SrvFeed::kUnitCreated, 0, 3001, 7, 0, 40)}),
	               r.t);
	for(int k = 0; k < 3; ++k)
		EXPECT(r.frame());
	uint32_t seq = 4;
	{
		r.port.units = {Rec(0, 1001, 7, 24, 1, vis, 10, 100, seq + 8), Rec(0, 3001, 7, 40, 1, vis, 0, 100, 3)};
		SrvFeed::Batch b = BatchOf({});
		AddMove(b, seq++, 0, 1001, {22, 23});
		AddCombat(b, seq++, 0, 1001, 1, 2001, (uint16_t)(kFightFlags | SrvFeed::kCombatDefenderRetaliates), 4263, 10, 100);
		b.events.push_back(Ev(seq++, SrvFeed::kUnitSetDamage, 1, 2001, 100, 0));
		b.events.push_back(Ev(seq++, SrvFeed::kUnitDestroyedInCombat, 1, 2001));
		b.events.push_back(Ev(seq++, SrvFeed::kUnitDestroyed, 1, 2001));
		b.events.push_back(Ev(seq++, SrvFeed::kUnitSetDamage, 0, 1001, 10, 0));
		b.events.push_back(Ev(seq++, SrvFeed::kUnitEmbark, 0, 1001, 0, 0, 23));
		AddMove(b, seq++, 0, 1001, {24});
		r.core.onBatch(b, r.t);
	}
	for(int k = 0; k < 5; ++k)
		EXPECT(r.frame());
	const AnimCounters& c = r.af.counters();
	printf("embattack_gone: before the removal: swapsWaiting %zu swapsMarked %llu swapsHeldWalk %llu\n", r.af.swapsWaiting(),
	       (unsigned long long)c.swapsMarked, (unsigned long long)c.swapsHeldWalk);
	EXPECT(r.af.swapsWaiting() == 1 && c.swapsMarked == 1 && c.swapsHeldWalk == 1);
	// the attacker's removal (the walk never had an EXE record)
	r.port.units = {Rec(0, 3001, 7, 40, 1, vis, 0, 100, 3)};
	r.core.onBatch(BatchOf({Ev(seq++, SrvFeed::kUnitDestroyed, 0, 1001)}), r.t);
	for(int k = 0; k < 3; ++k)
		EXPECT(r.frame());
	printf("embattack_gone: after the removal: swapsWaiting %zu swapsDropped %llu\n", r.af.swapsWaiting(),
	       (unsigned long long)c.swapsDropped);
	EXPECT(r.af.swapsWaiting() == 0 && c.swapsDropped == 1);
	for(int k = 0; k < 300; ++k)   // what waited behind the walk plays out (the combat of a removed attacker, its ops)
		EXPECT(r.frame());
	EXPECT(r.af.swapsWaiting() == 0);
	// another unit's table follow: 3001 embarked in the table with no Embark event, touched by a damage event
	const uint64_t rereads0 = c.rereads, skipped0 = c.swapFollowSkipped;
	r.port.units = {Rec(0, 3001, 7, 40, 1, (uint8_t)(vis | emb), 5, 100, seq + 1)};
	r.core.onBatch(BatchOf({Ev(seq + 1, SrvFeed::kUnitSetDamage, 0, 3001, 5, 0)}), r.t);
	++seq;
	for(int k = 0; k < 3; ++k)
		EXPECT(r.frame());
	printf("embattack_gone: 3001's table follow: rereads %llu -> %llu, swapFollowSkipped %llu -> %llu, swapsStale %llu, "
	       "swapsApplied %llu\n",
	       (unsigned long long)rereads0, (unsigned long long)c.rereads, (unsigned long long)skipped0,
	       (unsigned long long)c.swapFollowSkipped, (unsigned long long)c.swapsStale, (unsigned long long)c.swapsApplied);
	EXPECT(c.rereads == rereads0 + 1);
	EXPECT(c.swapFollowSkipped == skipped0 && c.swapsStale == 0);
	return true;
}

// Ticket 5470's off row: setSwapWaitsBehind(false) is the rule before 5470. The three embarked rows run with the switch off
// and print their 'embattack <row> ...' lines under the same names, which the GAP compares byte for byte with the lines of
// the failing-first run on main's code (allb5470.sh phase dev). Here: they complete, nothing is marked, and the land
// figures come at the drain's close as on main.
bool CaseEmbAttackOff()
{
	const struct
	{
		char variant;
		bool exePos;
		const char* name;
	} rows[] = {{'d', true, "embattack_distance"}, {'d', false, "embattack_dist_nopos"}, {'j', true, "embattack_adjacent"}};
	for(const auto& row : rows)
	{
		EmbAttackNumbers n;
		if(!EmbAttack(row.variant, row.exePos, row.name, n, false))
			return false;
		EXPECT(n.fightStart >= 0 && n.fightEnd > n.fightStart && n.finalT >= 0);
		EXPECT(n.firstLand == 0);
		EXPECT(n.swapsMarked == 0 && n.swapsApplied == 0 && n.swapsHeldWalk == 0 && n.swapsHeldFight == 0 &&
		       n.swapFollowSkipped == 0);
	}
	return true;
}
