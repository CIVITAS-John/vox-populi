// test_scene_units_moveend.inc - ticket 5165 (epic 0042, W234): a plain move whose Arrive is dropped (fork #34's update:
// a unit running in place after a move with no fight; research/05-graphics-composition/unit-combat-server.md 18.82's last
// paragraph). Included by test_scene_units.cpp after test_scene_units_afterwalk.inc (it uses that file's AfterWalkRig).
// Feed level: UnitsCore + AnimFeed in mode exe as the EXE and the DLL send the records; the figures' last request is read
// through the controller's BasicBridge (Move 1400, Arrive 1000), the requests the controller writes on path 4.

// The last path-4 request BasicBridge gives unit `id` over the frames' events, 0 for none (a create, a place: the default
// state). Remove, Create and Place reset it (the controller replaces the unit: its figures restart in the default state).
struct LastRequest
{
	ca::BasicBridge bridge;
	int32_t value = 0;
	std::string kinds;   // every event of the unit, in order (the failure text shows them)
	void follow(const ca::TimelineFrame& f, int32_t id)
	{
		for(const ca::TimelineEvent& e : f.events)
		{
			if(e.id != id)
				continue;
			kinds += std::string(kinds.empty() ? "" : ",") + ca::eventKindName(e.kind);
			if(e.kind == ca::EventKind::Create || e.kind == ca::EventKind::Remove || e.kind == ca::EventKind::Place ||
			   e.kind == ca::EventKind::Reset || e.kind == ca::EventKind::Embark)
			{
				value = 0;
				continue;
			}
			std::vector<ca::Request> rq;
			cu::UnitInput u;
			if(bridge.requests(e, u, rq).ok())
				for(const ca::Request& r : rq)
					if(r.path == 4 && r.value != 0)
						value = r.value;
		}
	}
};

// (a) the arrival record comes for a held unit whose record has no facing 0-5 at that frame: the arrive must still end the
// move's run (the figures stand: 1000), the walk must close and the ops behind it must come back. Main drops it
// (droppedNotHeld): every figure stays on 1400 and the walk stays open.
bool CaseMoveEndArriveNoFacing()
{
	AfterWalkRig r(true, true);
	LastRequest lr;
	lr.follow(r.f, 1001);
	EXPECT(lr.kinds == "create");
	r.port.units[0] = Rec(0, 1001, 7, 25, 1, cu::kFlagVisible, 0, 100, 3);
	SrvFeed::Batch mw = MoveBatch(2, 0, 1001, 25, {Ev(3, SrvFeed::kUnitFortify, 0, 1001, 1)});
	EXPECT(r.step(&mw) == "move:1001");
	lr.follow(r.f, 1001);
	EXPECT(lr.value == 1400 && r.af.walkOpen(0, 1001) && r.af.afterWalkWaiting() == 1);
	SrvFeed::Batch p1 = BatchOf({Mark(4, 1, 1), Pos(5, 0, 1001, 150, 140, 2)});
	EXPECT(r.step(&p1).empty());
	// the record's facing leaves 0-5 before the arrival record is taken
	r.port.units[0] = Rec(0, 1001, 7, 25, -1, cu::kFlagVisible, 0, 100, 6);
	const uint64_t dropped = r.af.counters().droppedNotHeld;
	SrvFeed::Batch p2 = BatchOf({Ev(6, SrvFeed::kUnitShouldDimFlag, 0, 1001, 0), Mark(7, 2, 1), Pos(8, 0, 1001, 160, 140, 2, true)});
	const std::string atArrival = r.step(&p2);
	lr.follow(r.f, 1001);
	g_fail.clear();
	if(!(lr.value == 1000))
	{
		g_fail = "line " + std::to_string(__LINE__) + ": after the arrival frame the unit's last request is " + std::to_string(lr.value) +
		         " (events " + lr.kinds + "; droppedNotHeld +" + std::to_string(r.af.counters().droppedNotHeld - dropped) +
		         "; walk open " + (r.af.walkOpen(0, 1001) ? "yes" : "no") + "; waiting " + std::to_string(r.af.afterWalkWaiting()) + ")";
		return false;
	}
	// the stand is the arrive with the facing the unit was drawn with (the create's 4: no turn in this walk)
	EXPECT(atArrival == "arrive:1001" && r.f.events[0].a == 4);
	EXPECT(r.af.counters().droppedNotHeld == dropped && r.af.counters().arrivesNoFacing == 1);
	EXPECT(!r.af.walkOpen(0, 1001) && r.af.afterWalkWaiting() == 0);
	// the fortify the walk held comes first at the next close, as after any arrive (5065)
	EXPECT(r.step() == "fortify:1001");
	lr.follow(r.f, 1001);
	EXPECT(lr.kinds == "create,move,arrive,fortify" && lr.value == 1500);
	return true;
}

// (a') the switch off: the rule before 5165, byte for byte (dropped and counted, the figures on 1400, the walk left
// open and its fortify waiting behind it)
bool CaseMoveEndArriveNoFacingOff()
{
	AfterWalkRig r(true, true);
	EXPECT(r.af.moveEndStands());   // the default
	r.af.setMoveEndStands(false);
	LastRequest lr;
	lr.follow(r.f, 1001);
	r.port.units[0] = Rec(0, 1001, 7, 25, 1, cu::kFlagVisible, 0, 100, 3);
	SrvFeed::Batch mw = MoveBatch(2, 0, 1001, 25, {Ev(3, SrvFeed::kUnitFortify, 0, 1001, 1)});
	EXPECT(r.step(&mw) == "move:1001");
	lr.follow(r.f, 1001);
	SrvFeed::Batch p1 = BatchOf({Mark(4, 1, 1), Pos(5, 0, 1001, 150, 140, 2)});
	EXPECT(r.step(&p1).empty());
	r.port.units[0] = Rec(0, 1001, 7, 25, -1, cu::kFlagVisible, 0, 100, 6);
	const uint64_t dropped = r.af.counters().droppedNotHeld;
	SrvFeed::Batch p2 = BatchOf({Ev(6, SrvFeed::kUnitShouldDimFlag, 0, 1001, 0), Mark(7, 2, 1), Pos(8, 0, 1001, 160, 140, 2, true)});
	EXPECT(r.step(&p2).empty());
	for(int k = 0; k < 3; ++k)
		EXPECT(r.step().empty());
	lr.follow(r.f, 1001);
	EXPECT(lr.value == 1400 && lr.kinds == "create,move");
	EXPECT(r.af.counters().droppedNotHeld == dropped + 1 && r.af.counters().arrivesNoFacing == 0);
	EXPECT(r.af.walkOpen(0, 1001) && r.af.afterWalkWaiting() == 1);
	return true;
}

// (a'') no facing 0-5 left at all (the unit was created at facing 6, which the scene draws at the EXE's 1 rad, and the
// walk made no turn): the stand is `action idle` (1000, no facing), the walk closes
bool CaseMoveEndArriveNoFaceLeft()
{
	AfterWalkRig r(true, true);
	LastRequest lr;
	r.port.units[0] = Rec(0, 1001, 7, 23, 6, cu::kFlagVisible, 0, 100, 2);
	SrvFeed::Batch cr = BatchOf({Ev(2, SrvFeed::kUnitCreated, 0, 1001, 7, 0, 23)});
	EXPECT(r.step(&cr) == "remove:1001,create:1001");
	lr.follow(r.f, 1001);
	r.port.units[0] = Rec(0, 1001, 7, 25, 1, cu::kFlagVisible, 0, 100, 3);
	SrvFeed::Batch mw = MoveBatch(3, 0, 1001, 25);
	EXPECT(r.step(&mw) == "move:1001");
	lr.follow(r.f, 1001);
	EXPECT(lr.value == 1400);
	r.port.units[0] = Rec(0, 1001, 7, 25, -1, cu::kFlagVisible, 0, 100, 4);
	SrvFeed::Batch p2 = BatchOf({Ev(4, SrvFeed::kUnitShouldDimFlag, 0, 1001, 0), Mark(5, 1, 1), Pos(6, 0, 1001, 160, 140, 2, true)});
	EXPECT(r.step(&p2) == "action:1001" && r.f.events[0].action == ca::ActionKind::Idle);
	lr.follow(r.f, 1001);
	EXPECT(lr.value == 1000 && r.af.counters().arrivesNoFacing == 1 && !r.af.walkOpen(0, 1001));
	return true;
}

// (b) the arrival comes after the unit's record is gone (its removal in the same batch): nothing to stand, the removal
// takes the figures (main and the fix alike)
bool CaseMoveEndArriveGone()
{
	AfterWalkRig r(true, true);
	LastRequest lr;
	lr.follow(r.f, 1001);
	r.port.units[0] = Rec(0, 1001, 7, 25, 1, cu::kFlagVisible, 0, 100, 3);
	SrvFeed::Batch mw = MoveBatch(2, 0, 1001, 25);
	EXPECT(r.step(&mw) == "move:1001");
	lr.follow(r.f, 1001);
	r.port.units.clear();
	// the walk's arrive taken before the removal, in the same close (as F9's turn bound can end a walk just before the
	// unit leaves the table: positions_quiet_rule's 1002): no record at the close, so no stand, the removal follows
	r.af.arrive(0, 1001);
	const uint64_t dropped = r.af.counters().droppedNotHeld;
	SrvFeed::Batch rm = BatchOf({Ev(4, SrvFeed::kUnitDestroyed, 0, 1001)});
	EXPECT(r.step(&rm) == "remove:1001");
	lr.follow(r.f, 1001);
	EXPECT(lr.value == 0 && !r.af.walkOpen(0, 1001));
	EXPECT(r.af.counters().droppedNotHeld == dropped + 1 && r.af.counters().arrivesNoFacing == 0);
	EXPECT(r.step().empty());
	return true;
}

// (c) the plain walk: its arrival record ends the run with the arrive (1000); the reference the fix must equal
bool CaseMoveEndArrive()
{
	AfterWalkRig r(true, true);
	LastRequest lr;
	lr.follow(r.f, 1001);
	r.port.units[0] = Rec(0, 1001, 7, 25, 1, cu::kFlagVisible, 0, 100, 3);
	SrvFeed::Batch mw = MoveBatch(2, 0, 1001, 25);
	EXPECT(r.step(&mw) == "move:1001");
	lr.follow(r.f, 1001);
	SrvFeed::Batch p2 = BatchOf({Mark(4, 1, 1), Pos(5, 0, 1001, 160, 140, 2, true)});
	EXPECT(r.step(&p2) == "arrive:1001" && r.f.events[0].a == 1);
	lr.follow(r.f, 1001);
	EXPECT(lr.value == 1000 && lr.kinds == "create,move,arrive" && !r.af.walkOpen(0, 1001));
	return true;
}

// ---- ticket 5176 (fork #34; research unit-combat-server.md 18.89): in mode exe the move (1400) waits for the walk's first
// EXE position. The EXE's unit stands at its plot until the EXE plays the walk's queue-B record; on main the figures got
// the move at the kind 12 and ran on the spot until then (0974's R0: 11 of 1,144 AI walks waited over 120 drawn frames).
// The held move is given at the first position (or before a fight that names the unit); every other end of the walk
// before a position (the arrival or F9's ends, a place, a removal, a creation, a load) drops it, and that end comes as on
// main. Feed level, the 5065 rig; the switch is AnimFeed::setMoveWaitsFirstPos (default on, off: main).

// the frame's kinds against the expected text, with both in the failure
#define MH_KINDS(got, want)                                                                                                \
	do                                                                                                                     \
	{                                                                                                                      \
		const std::string got_ = (got);                                                                                    \
		if(got_ != (want))                                                                                                 \
		{                                                                                                                  \
			g_fail = "line " + std::to_string(__LINE__) + ": kinds '" + got_ + "', expected '" + std::string(want) + "'";  \
			return false;                                                                                                  \
		}                                                                                                                  \
	} while(0)

// (1) the failing-first case: a walk with no EXE position for 130 drawn frames (its game turn known: 0974's turn bound,
// no frame bound) gives no move; the figures keep the create's default state; the first position gives the move main
// gives (facing 1, path 2) in that close; the arrival gives the arrive
bool CaseMoveHeldFirstPos()
{
	AfterWalkRig r(true, true);
	r.af.setMoveWaitsFirstPos(true);   // the default (the rig turns it off for the older cases)
	LastRequest lr;
	lr.follow(r.f, 1001);
	r.port.units[0] = Rec(0, 1001, 7, 25, 1, cu::kFlagVisible, 0, 100, 3);
	SrvFeed::Batch mw = MoveBatch(2, 0, 1001, 25);
	MH_KINDS(r.step(&mw), "");
	EXPECT(r.af.walkOpen(0, 1001) && r.core.walking(0, 1001) && !r.core.walkHasPos(0, 1001));
	for(int k = 0; k < 130; ++k)
		MH_KINDS(r.step(), "");
	lr.follow(r.f, 1001);
	EXPECT(lr.value == 0 && lr.kinds == "create" && r.core.walking(0, 1001) && r.af.walkOpen(0, 1001));
	EXPECT(r.af.counters().movesHeld == 1 && r.af.movesWaiting() == 1 && r.af.counters().movesGiven == 0);
	SrvFeed::Batch p1 = BatchOf({Mark(4, 1, 1), Pos(5, 0, 1001, 150, 140, 2)});
	MH_KINDS(r.step(&p1), "move:1001");
	EXPECT(r.f.events[0].a == 1 && r.f.events[0].b == 2 && r.core.walkHasPos(0, 1001));
	EXPECT(r.af.counters().movesGiven == 1 && r.af.movesWaiting() == 0 && r.af.counters().movesDropped == 0);
	lr.follow(r.f, 1001);
	EXPECT(lr.value == 1400);
	SrvFeed::Batch p2 = BatchOf({Mark(6, 2, 1), Pos(7, 0, 1001, 160, 140, 2, true)});
	MH_KINDS(r.step(&p2), "arrive:1001");
	EXPECT(r.f.events[0].a == 1);
	lr.follow(r.f, 1001);
	EXPECT(lr.value == 1000 && lr.kinds == "create,move,arrive" && !r.af.walkOpen(0, 1001) && !r.core.walkHasPos(0, 1001));
	return true;
}

// (2) 0974's turn bound ends a walk the EXE never showed (a unit event of turn 3 after the kind 12 of turn 1): the held
// move is dropped, the arrive comes in that close as on main (no move in this frame to carry it behind)
bool CaseMoveHeldTurnBound()
{
	AfterWalkRig r(true, true);
	r.af.setMoveWaitsFirstPos(true);   // the default (the rig turns it off for the older cases)
	LastRequest lr;
	lr.follow(r.f, 1001);
	r.port.units[0] = Rec(0, 1001, 7, 25, 1, cu::kFlagVisible, 0, 100, 3);
	SrvFeed::Batch mw = MoveBatch(2, 0, 1001, 25);
	MH_KINDS(r.step(&mw), "");
	for(int k = 0; k < 5; ++k)
		MH_KINDS(r.step(), "");
	SrvFeed::Event late = Ev(3, SrvFeed::kUnitShouldDimFlag, 0, 1001, 0);
	late.turn = 3;
	SrvFeed::Batch tb = BatchOf({late});
	MH_KINDS(r.step(&tb), "arrive:1001");
	EXPECT(r.f.events[0].a == 1 && !r.core.walking(0, 1001) && !r.af.walkOpen(0, 1001));
	lr.follow(r.f, 1001);
	EXPECT(lr.value == 1000 && lr.kinds == "create,arrive");
	EXPECT(r.af.counters().movesHeld == 1 && r.af.counters().movesDropped == 1 && r.af.movesWaiting() == 0);
	MH_KINDS(r.step(), "");
	return true;
}

// (3) a place, a removal, a creation or a load while the move waits: the move is dropped, the end comes as on main
bool CaseMoveHeldEnds()
{
	for(int v = 0; v < 4; ++v)
	{
		AfterWalkRig r(true, true);
		r.af.setMoveWaitsFirstPos(true);   // the default (the rig turns it off for the older cases)
		LastRequest lr;
		lr.follow(r.f, 1001);
		r.port.units[0] = Rec(0, 1001, 7, 25, 1, cu::kFlagVisible, 0, 100, 3);
		SrvFeed::Batch mw = MoveBatch(2, 0, 1001, 25);
		MH_KINDS(r.step(&mw), "");
		MH_KINDS(r.step(), "");
		SrvFeed::Batch end;
		std::string want;
		if(v == 0)
		{
			r.port.units[0] = Rec(0, 1001, 7, 26, 1, cu::kFlagVisible, 0, 100, 4);
			end = BatchOf({Ev(3, SrvFeed::kUnitTeleported, 0, 1001, 26)});
			want = "place:1001";
		}
		else if(v == 1)
		{
			r.port.units.clear();
			end = BatchOf({Ev(3, SrvFeed::kUnitDestroyed, 0, 1001)});
			want = "remove:1001";
		}
		else if(v == 2)
		{
			r.port.units[0] = Rec(0, 1001, 7, 25, 1, cu::kFlagVisible, 0, 100, 4);
			end = BatchOf({Ev(3, SrvFeed::kUnitCreated, 0, 1001, 7, 0, 25)});
			want = "remove:1001,create:1001";
		}
		else
		{
			r.port.units.clear();
			end = BatchOf({Ev(3, SrvFeed::kLoadBegin, 1, 0)});
			want = "remove:1001";
		}
		MH_KINDS(r.step(&end), want);
		lr.follow(r.f, 1001);
		EXPECT(!r.af.walkOpen(0, 1001) && !r.core.walking(0, 1001));
		for(int k = 0; k < 3; ++k)
			MH_KINDS(r.step(), "");
		EXPECT(lr.kinds == "create," + want.substr(0, want.find(':')) + (v == 2 ? ",create" : ""));   // no move at all
		EXPECT(r.af.counters().movesHeld == 1 && r.af.counters().movesDropped == 1 && r.af.movesWaiting() == 0);
	}
	return true;
}

// (4) 5065's fortify behind the walk still waits for the walk's end: the move at the first position, the arrive at the
// arrival, the fortify at the next close
bool CaseMoveHeldFortify()
{
	AfterWalkRig r(true, true);
	r.af.setMoveWaitsFirstPos(true);   // the default (the rig turns it off for the older cases)
	LastRequest lr;
	lr.follow(r.f, 1001);
	r.port.units[0] = Rec(0, 1001, 7, 25, 1, cu::kFlagVisible, 0, 100, 3);
	SrvFeed::Batch mw = MoveBatch(2, 0, 1001, 25, {Ev(3, SrvFeed::kUnitFortify, 0, 1001, 1)});
	MH_KINDS(r.step(&mw), "");
	EXPECT(r.af.walkOpen(0, 1001) && r.af.afterWalkWaiting() == 1);
	MH_KINDS(r.step(), "");
	SrvFeed::Batch p1 = BatchOf({Mark(4, 1, 1), Pos(5, 0, 1001, 150, 140, 2)});
	MH_KINDS(r.step(&p1), "move:1001");
	lr.follow(r.f, 1001);
	EXPECT(r.af.afterWalkWaiting() == 1 && lr.value == 1400);
	SrvFeed::Batch p2 = BatchOf({Mark(6, 2, 1), Pos(7, 0, 1001, 160, 140, 2, true)});
	MH_KINDS(r.step(&p2), "arrive:1001");
	lr.follow(r.f, 1001);
	MH_KINDS(r.step(), "fortify:1001");
	lr.follow(r.f, 1001);
	EXPECT(lr.kinds == "create,move,arrive,fortify" && lr.value == 1500);
	return true;
}

// (6) a second kind 12 before the first position: both moves wait and come at the first position, in feed order
bool CaseMoveHeldTwoMoves()
{
	AfterWalkRig r(true, true);
	r.af.setMoveWaitsFirstPos(true);   // the default (the rig turns it off for the older cases)
	r.port.units[0] = Rec(0, 1001, 7, 25, 1, cu::kFlagVisible, 0, 100, 3);
	SrvFeed::Batch m1 = MoveBatch(2, 0, 1001, 25);
	MH_KINDS(r.step(&m1), "");
	r.port.units[0] = Rec(0, 1001, 7, 27, 2, cu::kFlagVisible, 0, 100, 4);
	SrvFeed::Batch m2 = MoveBatch(3, 0, 1001, 27);
	MH_KINDS(r.step(&m2), "");
	SrvFeed::Batch p1 = BatchOf({Mark(4, 1, 1), Pos(5, 0, 1001, 150, 140, 2)});
	MH_KINDS(r.step(&p1), "move:1001,move:1001");
	EXPECT(r.f.events[0].a == 1 && r.f.events[1].a == 2);   // each with the facing main gave it at its own kind 12
	return true;
}

// (9) mode own has no EXE positions: unchanged (the move and the arrive at once)
bool CaseMoveHeldModeOwn()
{
	AfterWalkRig r(false, true);
	r.af.setMoveWaitsFirstPos(true);   // the default (the rig turns it off for the older cases)
	r.port.units[0] = Rec(0, 1001, 7, 25, 1, cu::kFlagVisible, 0, 100, 3);
	SrvFeed::Batch mw = MoveBatch(2, 0, 1001, 25);
	MH_KINDS(r.step(&mw), "move:1001,arrive:1001");
	EXPECT(r.af.counters().movesHeld == 0);
	return true;
}

// (8) the switch off: main's rule byte for byte (the move at its kind 12: the figures run on the spot until the walk);
// a new feed has it on (the default)
bool CaseMoveHeldOff()
{
	EXPECT(AnimFeed().moveWaitsFirstPos());
	AfterWalkRig r(true, true);
	r.af.setMoveWaitsFirstPos(false);
	LastRequest lr;
	lr.follow(r.f, 1001);
	r.port.units[0] = Rec(0, 1001, 7, 25, 1, cu::kFlagVisible, 0, 100, 3);
	SrvFeed::Batch mw = MoveBatch(2, 0, 1001, 25);
	MH_KINDS(r.step(&mw), "move:1001");
	lr.follow(r.f, 1001);
	for(int k = 0; k < 130; ++k)
		MH_KINDS(r.step(), "");
	EXPECT(lr.value == 1400 && r.af.walkOpen(0, 1001));
	SrvFeed::Batch p1 = BatchOf({Mark(4, 1, 1), Pos(5, 0, 1001, 150, 140, 2)});
	MH_KINDS(r.step(&p1), "");
	SrvFeed::Batch p2 = BatchOf({Mark(6, 2, 1), Pos(7, 0, 1001, 160, 140, 2, true)});
	MH_KINDS(r.step(&p2), "arrive:1001");
	lr.follow(r.f, 1001);
	EXPECT(lr.value == 1000 && lr.kinds == "create,move,arrive");
	const AnimCounters& c = r.af.counters();
	EXPECT(c.movesHeld == 0 && c.movesGiven == 0 && c.movesByFight == 0 && c.movesDropped == 0 && r.af.movesWaiting() == 0);
	return true;
}

// (7) 5171's embark behind the walk: the kind 21 in the walk's batch waits in the core for the walk's arrival on its plot
// (no grid here: no reach test), the move for the walk's first position. Every close of the switch-on arm equals the
// switch-off arm's (main's) except that the move comes at the first position instead of the kind 12.
bool CaseMoveHeldEmbark()
{
	std::vector<std::string> arms[2];
	for(int on = 0; on < 2; ++on)
	{
		AfterWalkRig r(true, true);
		r.af.setMoveWaitsFirstPos(on != 0);
		EXPECT(r.core.holdWalkEmbarks());
		r.port.units[0] = Rec(0, 1001, 7, 25, 1, cu::kFlagVisible | cu::kFlagEmbarked, 0, 100, 3);
		SrvFeed::Batch mw = MoveBatch(2, 0, 1001, 25, {Ev(3, SrvFeed::kUnitEmbark, 0, 1001, 1, 0, 25)});
		arms[on].push_back(r.step(&mw));
		EXPECT(r.core.walkEmbarkUnits() == 1);
		arms[on].push_back(r.step());
		SrvFeed::Batch p1 = BatchOf({Mark(4, 1, 1), Pos(5, 0, 1001, 150, 140, 2)});
		arms[on].push_back(r.step(&p1));
		SrvFeed::Batch p2 = BatchOf({Mark(6, 2, 1), Pos(7, 0, 1001, 160, 140, 2, true)});
		arms[on].push_back(r.step(&p2));
		for(int k = 0; k < 3; ++k)
			arms[on].push_back(r.step());
		EXPECT(r.core.walkEmbarkUnits() == 0 && !r.af.walkOpen(0, 1001) && r.af.movesWaiting() == 0);
	}
	std::string off, on;
	for(size_t k = 0; k < arms[0].size(); ++k)
	{
		off += arms[0][k] + ";";
		on += arms[1][k] + ";";
	}
	// main: the move at the kind 12's close (0); with the fix it comes with the first position (close 2)
	EXPECT(arms[0][0] == "move:1001" && arms[1][0].empty());
	EXPECT(arms[1][2] == (arms[0][2].empty() ? std::string("move:1001") : "move:1001," + arms[0][2]));
	g_fail.clear();
	for(size_t k = 3; k < arms[0].size(); ++k)
		if(arms[0][k] != arms[1][k])
		{
			g_fail = "line " + std::to_string(__LINE__) + ": close " + std::to_string(k) + " differs: off '" + off + "' on '" + on + "'";
			return false;
		}
	EXPECT(arms[0][1] == arms[1][1]);
	return true;
}

// (6b) a later event of the unit that no hold keeps gives the kept move first (the controller sees main's order): a
// damage two closes after the kind 12; and with 5065 off, the work posted with the move (main: move, then work)
bool CaseMoveHeldOrder()
{
	{
		AfterWalkRig r(true, true);
		r.af.setMoveWaitsFirstPos(true);   // the default (the rig turns it off for the older cases)
		r.port.units[0] = Rec(0, 1001, 7, 25, 1, cu::kFlagVisible, 0, 100, 3);
		SrvFeed::Batch mw = MoveBatch(2, 0, 1001, 25);
		MH_KINDS(r.step(&mw), "");
		MH_KINDS(r.step(), "");
		SrvFeed::Batch dm = BatchOf({Ev(3, SrvFeed::kUnitSetDamage, 0, 1001, 20, 0)});
		MH_KINDS(r.step(&dm), "move:1001,damage:1001");
		EXPECT(r.af.counters().movesByOrder == 1 && r.af.movesWaiting() == 0 && r.af.walkOpen(0, 1001));
		SrvFeed::Batch p2 = BatchOf({Mark(6, 2, 1), Pos(7, 0, 1001, 160, 140, 2, true)});
		MH_KINDS(r.step(&p2), "arrive:1001");
	}
	{
		AfterWalkRig r(true, false);   // 5065 off: the work is not held behind the walk
		r.af.setMoveWaitsFirstPos(true);
		r.port.units[0] = Rec(0, 1001, 7, 25, 1, cu::kFlagVisible, 0, 100, 3);
		SrvFeed::Batch mw = MoveBatch(2, 0, 1001, 25, {Ev(3, SrvFeed::kUnitWork, 0, 1001, 0)});
		MH_KINDS(r.step(&mw), "move:1001,action:1001");
		EXPECT(r.af.counters().movesHeld == 1 && r.af.counters().movesByOrder == 1);
	}
	return true;
}

// (1b) the drawn facing while the move waits (WalkRig: the frame as AnimRunner::apply makes it, WalkFacings::holdWalks):
// the unit keeps the facing it had (east, 1), not the record's end facing (north-east, 0), as the EXE's unit stands until
// its walk; the arrival gives the record's facing back. Without the hold of the facing it would face 0 at once.
bool CaseMoveHeldFacing()
{
	WalkRig r(1, true, true);
	EXPECT(Kinds(r.f) == "create:1001" && r.drawn() == 1 && r.af.moveWaitsFirstPos());
	r.move(25, 0);
	MH_KINDS(Kinds(r.f), "");
	EXPECT(r.drawn() == 1 && r.wf.walking() == 1 && r.af.movesWaiting() == 1);
	for(int k = 0; k < 10; ++k)
		r.step();
	EXPECT(r.drawn() == 1 && r.wf.walking() == 1);
	r.pos(100, 100);   // the first position: the move, the facing still 1
	MH_KINDS(Kinds(r.f), "move:1001");
	EXPECT(r.drawn() == 1 && r.wf.walking() == 1 && r.af.movesWaiting() == 0);
	r.pos(110, 100);
	r.pos(110, 100, true);   // the arrival
	MH_KINDS(Kinds(r.f), "arrive:1001");
	EXPECT(r.drawn() == 0 && r.wf.walking() == 0);
	// a walk dropped by a teleport: the place's facing, not walking
	r.move(26, 2);
	EXPECT(Kinds(r.f).empty() && r.drawn() == 0 && r.wf.walking() == 1);
	r.teleport(27);
	MH_KINDS(Kinds(r.f), "place:1001");
	EXPECT(r.drawn() == 2 && r.wf.walking() == 0 && r.af.counters().movesDropped == 1);
	return true;
}

// (5) a fight names a unit whose move waits (2001 has walked with no EXE position yet when 1001 attacks it): the move is
// given before the fight takes the figures, in the combat's close (main gave it at the kind 12, then the fight)
bool CaseMoveHeldFight()
{
	MergeRig r;
	r.af.setMoveWaitsFirstPos(true);   // the default (the rig turns it off for the older cases)
	r.port.units[1] = Rec(1, 2001, 7, 25, 4, cu::kFlagVisible, 0, 100, r.seq);
	SrvFeed::Batch m = BatchOf({});
	AddMove(m, r.seq++, 1, 2001, {25});
	r.step(&m);
	MH_KINDS(Kinds(r.f), "");
	EXPECT(r.af.movesWaiting() == 1 && r.af.walkOpen(1, 2001));
	r.step();
	MH_KINDS(Kinds(r.f), "");
	r.port.units[1] = Rec(1, 2001, 7, 25, 4, cu::kFlagVisible, 30, 100, r.seq + 1);
	SrvFeed::Batch c = BatchOf({});
	const uint32_t cs = r.seq;
	r.fp.length[cs] = 2;
	AddCombat(c, cs, 0, 1001, 1, 2001, kFightFlags & ~SrvFeed::kCombatAttackerAdvances, 950 + cs, 0, 30);
	c.events.push_back(Ev(r.seq + 1, SrvFeed::kUnitSetDamage, 1, 2001, 30, 0));
	r.seq += 2;
	r.step(&c);
	const std::string k = Kinds(r.f);
	g_fail.clear();
	if(k.rfind("move:2001", 0) != 0)
	{
		g_fail = "line " + std::to_string(__LINE__) + ": the combat's close gave '" + k + "', expected the kept move first";
		return false;
	}
	EXPECT(r.af.counters().movesHeld == 1 && r.af.counters().movesByFight == 1 && r.af.movesWaiting() == 0);
	EXPECT(r.af.hold().named(1, 2001));
	return true;
}

// ---- ticket 5225 (the owner's playtest of 0.1b7; research unit-server-scene.md 23): a move order given while the unit still
// walks. The DLL posts a second kind 12 at once (the unit is already at its first destination in the game); the EXE plays
// each kind 12 as its own walk and posts one arrival record at the end of each. On main the first walk's arrival ended the
// server's one walk (arrive, 1000; the root snapped to the table's plot, the second walk's end), so the second walk's EXE
// positions moved a standing unit: the glide. With the fix the first arrival ends that leg only and the run goes on to the
// last leg's arrival. Feed level, the 5065 rig, the product's 5176 switch on; the switch is UnitsCore::setWalkLegs (default
// on, off: main).

// a frame's kinds (Kinds' "kind:id,..." or LastRequest's "kind,...") without the walk's turns (4772's facing samples,
// which these cases do not test)
std::string NoTurns(const std::string& k)
{
	std::string out, item;
	size_t i = 0;
	while(i <= k.size())
	{
		const size_t j = k.find(',', i);
		item = k.substr(i, j == std::string::npos ? std::string::npos : j - i);
		if(item.rfind("turn", 0) != 0 && !item.empty())
			out += (out.empty() ? "" : ",") + item;
		if(j == std::string::npos)
			break;
		i = j + 1;
	}
	return out;
}

// The rig's unit walks plot 23 -> 25 (leg 1, facing 1), gets the second order 25 -> 27 (facing 2) after its first position,
// and the EXE plays leg 1 to its arrival, then leg 2. `afterArrival1` is the close of leg 1's arrival.
struct LegsRig
{
	AfterWalkRig r{true, true};
	LastRequest lr;
	std::string afterArrival1;
	bool rootAt(float x) const
	{
		float rx, ry, rz;
		return r.core.rootOf(0, 1001, rx, ry, rz) && rx == x;
	}
	bool leg1(bool legs)
	{
		if(!legs)
			r.core.setWalkLegs(false);   // on: the build's default (an OFF build runs main's rule here: the failing-first run)
		r.af.setMoveWaitsFirstPos(true);   // the product's default (the rig turns it off for the older cases)
		lr.follow(r.f, 1001);
		r.port.units[0] = Rec(0, 1001, 7, 25, 1, cu::kFlagVisible, 0, 100, 3);
		SrvFeed::Batch m1 = MoveBatch(2, 0, 1001, 25);
		MH_KINDS(r.step(&m1), "");
		SrvFeed::Batch p1 = BatchOf({Mark(3, 1, 1), Pos(4, 0, 1001, 150, 140, 2)});
		MH_KINDS(r.step(&p1), "move:1001");
		lr.follow(r.f, 1001);
		// the second order: the DLL's unit is already on 25 and walks on to 27 (its record's facing 2)
		r.port.units[0] = Rec(0, 1001, 7, 27, 2, cu::kFlagVisible, 0, 100, 5);
		SrvFeed::Batch m2 = MoveBatch(5, 0, 1001, 27);
		MH_KINDS(r.step(&m2), "move:1001");   // the walk has positions: given at once (a second 1400)
		lr.follow(r.f, 1001);
		SrvFeed::Batch p2 = BatchOf({Mark(6, 2, 1), Pos(7, 0, 1001, 160, 140, 2)});
		r.step(&p2);
		lr.follow(r.f, 1001);
		// leg 1's arrival (UnitMoveQueueChanged false at 25), the EXE's last position of leg 1 in the same frame
		SrvFeed::Batch a1 = BatchOf({Mark(8, 3, 2), Pos(9, 0, 1001, 170, 140, 2, true), Pos(10, 0, 1001, 170, 140, 2)});
		afterArrival1 = r.step(&a1);
		lr.follow(r.f, 1001);
		return true;
	}
};

// (1) the failing-first case: the run goes on through leg 2; the arrive comes only with leg 2's arrival
bool CaseLegsSecondOrder()
{
	LegsRig g;
	if(!g.leg1(true))
		return false;
	g_fail.clear();
	if(!(g.afterArrival1.empty() && g.lr.value == 1400 && g.r.core.walking(0, 1001)))
	{
		g_fail = "line " + std::to_string(__LINE__) + ": leg 1's arrival gave '" + g.afterArrival1 + "', the last request " +
		         std::to_string(g.lr.value) + ", walking " + (g.r.core.walking(0, 1001) ? "yes" : "no") + " (events " + g.lr.kinds + ")";
		return false;
	}
	EXPECT(g.rootAt(170) && g.r.af.walkOpen(0, 1001));   // the root kept: no snap to 27
	EXPECT(g.r.core.posCounters().legEnds == 1 && g.r.core.posCounters().arrived == 0 && g.r.core.posCounters().arrivalsIdle == 0);
	// the gap: the EXE has not started leg 2 yet; the figures keep running where the EXE has the unit
	MH_KINDS(g.r.step(), "");
	MH_KINDS(g.r.step(), "");
	EXPECT(g.rootAt(170) && g.r.core.walking(0, 1001));
	// leg 2's positions: the unit walks (1400) while the root follows them
	for(int k = 0; k < 4; ++k)
	{
		SrvFeed::Batch p = BatchOf({Mark((uint32_t)(11 + 2 * k), 4 + k, 1), Pos((uint32_t)(12 + 2 * k), 0, 1001, 175.0f + 5 * k, 140, 2)});
		g.r.step(&p);
		g.lr.follow(g.r.f, 1001);
		EXPECT(g.lr.value == 1400 && g.r.core.walking(0, 1001) && g.r.core.walkHasPos(0, 1001) && g.rootAt(175.0f + 5 * k));
	}
	EXPECT(g.r.core.posCounters().noWalk == 0);
	// leg 2's arrival: the arrive with the record's facing (2), the walk closed, the unit at its plot
	SrvFeed::Batch a2 = BatchOf({Mark(19, 8, 1), Pos(20, 0, 1001, 190, 140, 2, true)});
	MH_KINDS(g.r.step(&a2), "arrive:1001");
	EXPECT(g.r.f.events[0].a == 2);
	g.lr.follow(g.r.f, 1001);
	EXPECT(g.lr.value == 1000 && NoTurns(g.lr.kinds) == "create,move,move,arrive" && !g.r.core.walking(0, 1001) &&
	       !g.r.af.walkOpen(0, 1001));
	const PosCounters& pc = g.r.core.posCounters();
	EXPECT(pc.walks == 1 && pc.moves == 2 && pc.arrivals == 2 && pc.arrived == 1 && pc.arrivalsIdle == 0 && pc.legEnds == 1);
	// leg 2's first position is not the walk's: F7's first-position counts keep leg 1's (one frame after its kind 12)
	EXPECT(pc.firstPosOver2 == 0 && pc.firstPosFramesMax == 1);
	return true;
}

// (2) the switch off: main's rule byte for byte (leg 1's arrival ends the walk: arrive, the root snapped; leg 2's positions
// move a standing unit; leg 2's arrival is idle)
bool CaseLegsOff()
{
	{
		LegsRig d;
		EXPECT(d.r.core.walkLegs());   // a new core's default is on (an OFF build fails here, its first line)
	}
	LegsRig g;
	if(!g.leg1(false))
		return false;
	MH_KINDS(g.afterArrival1, "arrive:1001");
	EXPECT(g.lr.value == 1000 && !g.r.core.walking(0, 1001));
	SrvFeed::Batch p = BatchOf({Mark(11, 4, 1), Pos(12, 0, 1001, 175, 140, 2)});
	MH_KINDS(g.r.step(&p), "");
	g.lr.follow(g.r.f, 1001);
	EXPECT(g.lr.value == 1000 && g.rootAt(175) && !g.r.core.walking(0, 1001));   // the glide
	SrvFeed::Batch a2 = BatchOf({Mark(13, 5, 1), Pos(14, 0, 1001, 190, 140, 2, true)});
	MH_KINDS(g.r.step(&a2), "");
	const PosCounters& pc = g.r.core.posCounters();
	EXPECT(pc.arrived == 1 && pc.arrivalsIdle == 1 && pc.legEnds == 0 && pc.noWalk == 2);   // the EXE's position after leg 1's
	                                                                                        // arrival, and leg 2's
	return true;
}

// (3) a leg that never starts (no position after leg 1's arrival): F9 ends the walk within drawn frames although the game
// turn is known (the leg's gap counts F9's clock, not 0974's game turns): kWalkStartQuietMs with no position after the
// arrival, kWalkQuietMs (ticket 5150: in time; were kWalkStartQuietFrames / kWalkQuietFrames frames) when the EXE's one position after its arrival record came (as it does, unit-feed-contract.md
// F7); then the arrive, the unit at its plot, and no run in place for turns
bool CaseLegsGapBound()
{
	for(int trailing = 0; trailing < 2; ++trailing)
	{
		AfterWalkRig r(true, true);
		r.af.setMoveWaitsFirstPos(true);
		r.port.units[0] = Rec(0, 1001, 7, 25, 1, cu::kFlagVisible, 0, 100, 3);
		SrvFeed::Batch m1 = MoveBatch(2, 0, 1001, 25);
		r.step(&m1);
		SrvFeed::Batch p1 = BatchOf({Mark(3, 1, 1), Pos(4, 0, 1001, 150, 140, 2)});
		MH_KINDS(r.step(&p1), "move:1001");
		r.port.units[0] = Rec(0, 1001, 7, 27, 2, cu::kFlagVisible, 0, 100, 5);
		SrvFeed::Batch m2 = MoveBatch(5, 0, 1001, 27);
		MH_KINDS(r.step(&m2), "move:1001");
		SrvFeed::Batch a1 = BatchOf({Mark(8, 3, 2), Pos(9, 0, 1001, 170, 140, 2, true)});
		if(trailing)
			a1.events.push_back(Pos(10, 0, 1001, 170, 140, 2));
		MH_KINDS(NoTurns(r.step(&a1)), "");
		EXPECT(r.core.walking(0, 1001) && r.core.walkHasPos(0, 1001) == (trailing != 0));
		// ticket 5150: the bounds in time; the rig steps 33 ms a close (was: kWalkQuietFrames / kWalkStartQuietFrames closes)
		const int64_t bound = (int64_t)((trailing ? kWalkQuietMs : kWalkStartQuietMs) / 33.0);
		int ended = -1;
		for(int k = 0; k < (int)kWalkStartQuietFrames + 5 && ended < 0; ++k)
			if(r.step() == "arrive:1001")
				ended = k;
		g_fail.clear();
		if(ended < (int)bound - 2 || ended > (int)bound + 2)
		{
			g_fail = "line " + std::to_string(__LINE__) + ": trailing " + std::to_string(trailing) + ": the gap ended at close " +
			         std::to_string(ended) + ", expected about " + std::to_string(bound);
			return false;
		}
		EXPECT(!r.core.walking(0, 1001) && r.core.posCounters().quietEnds == 1);
		SrvFeed::Batch a2 = BatchOf({Mark(30, 200, 1), Pos(31, 0, 1001, 190, 140, 2, true)});
		MH_KINDS(r.step(&a2), "");   // a late arrival afterwards is idle, as after any F9 end
		EXPECT(r.core.posCounters().arrivalsIdle == 1);
	}
	return true;
}

// (4) both kind 12s before the walk's first position (an AI unit's two moves in one drain): 5176 keeps both moves to the
// first position; leg 1's arrival ends that leg only; leg 2 walks; its arrival ends the walk
bool CaseLegsSameBatch()
{
	AfterWalkRig r(true, true);
	r.af.setMoveWaitsFirstPos(true);
	LastRequest lr;
	lr.follow(r.f, 1001);
	r.port.units[0] = Rec(0, 1001, 7, 27, 2, cu::kFlagVisible, 0, 100, 3);
	SrvFeed::Batch m = MoveBatch(2, 0, 1001, 25);
	SrvFeed::Event e2 = Ev(3, SrvFeed::kUnitMoved, 0, 1001, 1, 2);
	m.events.push_back(e2);
	SrvFeed::PathEntry pe;
	pe.seq = 3;
	pe.first = 2;
	pe.length = 2;
	m.paths.push_back(pe);
	m.pathPlots.push_back(26);
	m.pathPlots.push_back(27);
	MH_KINDS(r.step(&m), "");
	SrvFeed::Batch p1 = BatchOf({Mark(4, 1, 1), Pos(5, 0, 1001, 150, 140, 2)});
	MH_KINDS(r.step(&p1), "move:1001,move:1001");
	lr.follow(r.f, 1001);
	SrvFeed::Batch a1 = BatchOf({Mark(6, 2, 1), Pos(7, 0, 1001, 170, 140, 2, true)});
	MH_KINDS(NoTurns(r.step(&a1)), "");
	lr.follow(r.f, 1001);
	SrvFeed::Batch p2 = BatchOf({Mark(8, 3, 1), Pos(9, 0, 1001, 180, 140, 2)});
	r.step(&p2);
	lr.follow(r.f, 1001);
	EXPECT(lr.value == 1400 && r.core.walking(0, 1001) && r.core.walkHasPos(0, 1001));
	SrvFeed::Batch a2 = BatchOf({Mark(10, 4, 1), Pos(11, 0, 1001, 190, 140, 2, true)});
	MH_KINDS(r.step(&a2), "arrive:1001");
	lr.follow(r.f, 1001);
	EXPECT(lr.value == 1000 && !r.core.walking(0, 1001) && r.core.posCounters().legEnds == 1 && r.core.posCounters().arrivalsIdle == 0);
	return true;
}

// (5) a fortify given after the second order waits behind the whole walk (5065), not behind leg 1: the EXE's queue plays it
// after leg 2
bool CaseLegsFortify()
{
	LegsRig g;
	if(!g.leg1(true))
		return false;
	SrvFeed::Batch fo = BatchOf({Ev(11, SrvFeed::kUnitFortify, 0, 1001, 1)});
	MH_KINDS(g.r.step(&fo), "");
	EXPECT(g.r.af.afterWalkWaiting() == 1);
	SrvFeed::Batch p = BatchOf({Mark(12, 4, 1), Pos(13, 0, 1001, 180, 140, 2)});
	MH_KINDS(g.r.step(&p), "");
	EXPECT(g.r.af.afterWalkWaiting() == 1);
	SrvFeed::Batch a2 = BatchOf({Mark(14, 5, 1), Pos(15, 0, 1001, 190, 140, 2, true)});
	MH_KINDS(g.r.step(&a2), "arrive:1001");
	MH_KINDS(g.r.step(), "fortify:1001");
	return true;
}

// (5b) with the grid's geometry (as the server's frames have it): the count's legs are checked against where the arrival
// is. Arm 0: the second order's walk (leg 1 arrives on plot 25's centre, the table holds 27): a leg end as in (1). Arm 1:
// the EXE played both kind 12s as one walk (0687's recorded run: one arrival for two kind 12s), its one arrival on the
// table's plot 27: the walk ends there (arrive), counted legsMerged, and no run in place after it
bool CaseLegsMergedAtPlot()
{
	const c5r::heightfield::HeightGrid g = Grid();
	float c25x = 0, c25y = 0, c27x = 0, c27y = 0;
	EXPECT(cu::plotCentre(g, 5, 2, c25x, c25y).ok() && cu::plotCentre(g, 7, 2, c27x, c27y).ok());
	for(int arm = 0; arm < 2; ++arm)
	{
		AfterWalkRig r(true, true);
		r.af.setMoveWaitsFirstPos(true);
		r.core.build(nullptr, &g, r.t, r.bf, r.fr);   // the geometry (the rig's steps build without a grid; it is kept)
		LastRequest lr;
		lr.follow(r.f, 1001);
		r.port.units[0] = Rec(0, 1001, 7, 27, 2, cu::kFlagVisible, 0, 100, 3);
		SrvFeed::Batch m = MoveBatch(2, 0, 1001, 25);
		SrvFeed::Event e2 = Ev(3, SrvFeed::kUnitMoved, 0, 1001, 1, 2);
		m.events.push_back(e2);
		SrvFeed::PathEntry pe;
		pe.seq = 3;
		pe.first = 2;
		pe.length = 2;
		m.paths.push_back(pe);
		m.pathPlots.push_back(26);
		m.pathPlots.push_back(27);
		MH_KINDS(r.step(&m), "");
		SrvFeed::Batch p1 = BatchOf({Mark(4, 1, 1), Pos(5, 0, 1001, c25x - 40, c25y, 2)});
		MH_KINDS(r.step(&p1), "move:1001,move:1001");
		lr.follow(r.f, 1001);
		const float ax = arm == 0 ? c25x : c27x + 0.5f, ay = arm == 0 ? c25y : c27y;
		SrvFeed::Batch a1 = BatchOf({Mark(6, 2, 2), Pos(7, 0, 1001, ax, ay, 2, true), Pos(8, 0, 1001, ax, ay, 2)});
		const std::string k = r.step(&a1);
		lr.follow(r.f, 1001);
		const PosCounters& pc = r.core.posCounters();
		if(arm == 0)
		{
			MH_KINDS(k.find("arrive") == std::string::npos ? std::string() : k, "");   // a walk turn may come, no arrive
			EXPECT(lr.value == 1400 && r.core.walking(0, 1001) && pc.legEnds == 1 && pc.legsMerged == 0);
		}
		else
		{
			MH_KINDS(k.find("arrive:1001") != std::string::npos ? std::string("arrive") : k, "arrive");
			EXPECT(lr.value == 1000 && !r.core.walking(0, 1001) && pc.legEnds == 0 && pc.legsMerged == 1 && pc.arrived == 1);
			for(int f = 0; f < 40; ++f)
				MH_KINDS(r.step(), "");   // nothing more: no F9 end of a walk left open
			EXPECT(pc.quietEnds == 0);
		}
	}
	return true;
}

// (6) other ends of a walk with a leg still to play end it as on main and reset the count: a teleport between the legs,
// then a fresh walk whose single arrival ends it
bool CaseLegsTeleportResets()
{
	LegsRig g;
	if(!g.leg1(true))
		return false;
	g.r.port.units[0] = Rec(0, 1001, 7, 30, 3, cu::kFlagVisible, 0, 100, 12);
	SrvFeed::Batch tp = BatchOf({Ev(11, SrvFeed::kUnitTeleported, 0, 1001, 30)});
	MH_KINDS(g.r.step(&tp), "place:1001");
	EXPECT(!g.r.core.walking(0, 1001));
	g.r.port.units[0] = Rec(0, 1001, 7, 32, 1, cu::kFlagVisible, 0, 100, 13);
	SrvFeed::Batch m = MoveBatch(13, 0, 1001, 32);
	g.r.step(&m);
	SrvFeed::Batch p = BatchOf({Mark(14, 9, 1), Pos(15, 0, 1001, 200, 140, 2)});
	g.r.step(&p);
	SrvFeed::Batch a = BatchOf({Mark(16, 10, 1), Pos(17, 0, 1001, 210, 140, 2, true)});
	const std::string k = g.r.step(&a);
	EXPECT(k.find("arrive:1001") != std::string::npos && !g.r.core.walking(0, 1001));
	return true;
}

// ---- ticket 5237 (research unit-server-scene.md 23.7): the figures stop when the EXE's root stops. Stock's root stands about
// 14 EXE frames at a walk's end before the arrival record (5225's stock arm [L]); the arrive came only with that record, so
// the figures ran on. UnitsCore::setWalkStops (default on; off: main): kRootStillPositions positions within kRootStillUnits
// of the one before, each in an EXE frame of its own, after the leg's root moved, give the arrive at once; the walk stays
// open until its arrival record, which then gives no second arrive event. Feed level, the 5065 rig, 5176's switch on (the
// product). Each batch is one EXE frame: its frame mark, then its positions.
struct StopRig
{
	AfterWalkRig r{true, true};
	LastRequest lr;
	uint32_t seq = 3;
	int frame = 1;
	std::string last;   // the last close's kinds without the walk's turns
	explicit StopRig(bool stops = true)
	{
		if(!stops)
			r.core.setWalkStops(false);
		r.af.setMoveWaitsFirstPos(true);   // the product's default
		lr.follow(r.f, 1001);
		r.port.units[0] = Rec(0, 1001, 7, 25, 1, cu::kFlagVisible, 0, 100, 3);
		SrvFeed::Batch m1 = MoveBatch(2, 0, 1001, 25);
		take(&m1);
	}
	std::string take(const SrvFeed::Batch* b)
	{
		last = NoTurns(r.step(b));
		lr.follow(r.f, 1001);
		return last;
	}
	// one EXE frame with the unit's positions at x (several: the EXE posted them in one frame); arrival: the first is the
	// arrival record
	std::string frameAt(std::vector<float> xs, bool arrival = false)
	{
		std::vector<SrvFeed::Event> ev = {Mark(seq++, frame++, (int)xs.size())};
		for(size_t i = 0; i < xs.size(); ++i)
			ev.push_back(Pos(seq++, 0, 1001, xs[i], 140, 2, arrival && i == 0));
		SrvFeed::Batch b = BatchOf(ev);
		return take(&b);
	}
	std::string order(int to, int facing)   // a kind 12 of the DLL (the second order) with the record's new plot and facing
	{
		r.port.units[0] = Rec(0, 1001, 7, to, facing, cu::kFlagVisible, 0, 100, seq);
		SrvFeed::Batch m = MoveBatch(seq++, 0, 1001, to);
		return take(&m);
	}
	int arriveFacing() const   // the facing of the last close's arrive event (-1 none)
	{
		for(const ca::TimelineEvent& e : r.f.events)
			if(e.kind == ca::EventKind::Arrive && e.id == 1001)
				return e.a;
		return -1;
	}
	bool walk3()   // the walk's first three positions, 150, 160, 170 (one per frame): the figures run
	{
		if(frameAt({150}) != "move:1001" || frameAt({160}) != "" || frameAt({170}) != "")
			return false;
		return lr.value == 1400;
	}
};

// (1) the failing-first case: one walk to plot 25; its root stands at 170 from the 4th frame; the arrive comes with the
// second standing position, 13 drawn frames before the arrival record, which ends the walk with no second arrive
bool CaseStopWalkEnd()
{
	StopRig g;
	EXPECT(g.walk3());
	MH_KINDS(g.frameAt({170}), "");   // the first standing position: not yet
	EXPECT(g.lr.value == 1400 && !g.r.core.stood(0, 1001));
	g_fail.clear();
	if(g.frameAt({170}) != "arrive:1001")
	{
		g_fail = "line " + std::to_string(__LINE__) + ": the second standing position gave '" + g.last + "', the last request " +
		         std::to_string(g.lr.value) + " (events " + g.lr.kinds + "): the figures run on until the arrival record";
		return false;
	}
	EXPECT(g.arriveFacing() == 1 && g.lr.value == 1000);
	EXPECT(g.r.core.stood(0, 1001) && g.r.core.walking(0, 1001) && g.r.af.walkOpen(0, 1001));   // the walk stays open
	for(int k = 0; k < 12; ++k)
		MH_KINDS(g.frameAt({170}), "");
	MH_KINDS(g.frameAt({170}, true), "");   // the arrival record: the walk ends, its arrive event was the stand's
	EXPECT(!g.r.core.walking(0, 1001) && !g.r.af.walkOpen(0, 1001) && g.lr.value == 1000);
	EXPECT(NoTurns(g.lr.kinds) == "create,move,arrive");
	const PosCounters& pc = g.r.core.posCounters();
	EXPECT(pc.rootStops == 1 && pc.rootStopsLeg == 0 && pc.rootResumes == 0 && pc.arrived == 1 && pc.arrivalsIdle == 0);
	EXPECT(pc.stopArrivals == 1 && pc.stopFramesMax == 13 && pc.stopFramesSum == 13);
	const AnimCounters& ac = g.r.af.counters();
	EXPECT(ac.stands == 1 && ac.arrivesStood == 1 && ac.arrives == 1 && ac.resumes == 0 && ac.standsDropped == 0);
	return true;
}

// (2) a second position in the same EXE frame (the same frame mark) is not a standing frame: the stop needs two frames
bool CaseStopSameFrame()
{
	StopRig g;
	EXPECT(g.walk3());
	MH_KINDS(g.frameAt({180, 180}), "");   // a step, then the same root again in that frame: no standing frame yet
	MH_KINDS(g.frameAt({180}), "");        // the first standing frame
	EXPECT(g.lr.value == 1400 && !g.r.core.stood(0, 1001));
	MH_KINDS(g.frameAt({180}), "arrive:1001");   // the second
	EXPECT(g.r.core.posCounters().rootStops == 1);
	return true;
}

// (3) the re-ordered walk (5225): leg 1 stands (the facing the walk has now, 1, not the record's 2 of leg 2's end), its
// arrival ends the leg only, leg 2's first step gives the move again, leg 2 stands (facing 2) and its arrival ends the walk
bool CaseStopLegs()
{
	StopRig g;
	EXPECT(g.walk3());
	MH_KINDS(g.order(27, 2), "move:1001");   // given while leg 1 walks (a second 1400)
	MH_KINDS(g.frameAt({170}), "");
	MH_KINDS(g.frameAt({170}), "arrive:1001");
	EXPECT(g.arriveFacing() == 1 && g.lr.value == 1000 && g.r.core.posCounters().rootStopsLeg == 1);
	for(int k = 0; k < 3; ++k)
		MH_KINDS(g.frameAt({170}), "");
	MH_KINDS(g.frameAt({170, 170}, true), "");   // leg 1's arrival and the EXE's position after it: a leg end, no arrive
	EXPECT(g.r.core.walking(0, 1001) && g.r.core.posCounters().legEnds == 1 && g.lr.value == 1000);
	MH_KINDS(g.frameAt({170}), "");              // leg 2 not moving yet: the figures still stand
	MH_KINDS(g.frameAt({175}), "move:1001");     // leg 2's first step: the run again
	EXPECT(g.lr.value == 1400 && !g.r.core.stood(0, 1001));
	for(float x : {180.0f, 185.0f, 190.0f})
		MH_KINDS(g.frameAt({x}), "");
	MH_KINDS(g.frameAt({190}), "");
	MH_KINDS(g.frameAt({190}), "arrive:1001");
	EXPECT(g.arriveFacing() == 2 && g.lr.value == 1000);
	MH_KINDS(g.frameAt({190}, true), "");
	EXPECT(!g.r.core.walking(0, 1001) && NoTurns(g.lr.kinds) == "create,move,move,arrive,move,arrive");
	const PosCounters& pc = g.r.core.posCounters();
	EXPECT(pc.rootStops == 2 && pc.rootStopsLeg == 1 && pc.rootResumes == 1 && pc.arrived == 1 && pc.legEnds == 1);
	EXPECT(pc.stopArrivals == 2 && pc.stopFramesMax == 4);
	const AnimCounters& ac = g.r.af.counters();
	EXPECT(ac.stands == 2 && ac.resumes == 1 && ac.arrivesStood == 1 && ac.arrives == 1);
	return true;
}

// (4) the second order given while the root stands: its move waits (no run in place) until leg 2's first step gives it
bool CaseStopOrderWhileStood()
{
	StopRig g;
	EXPECT(g.walk3());
	MH_KINDS(g.frameAt({170}), "");
	MH_KINDS(g.frameAt({170}), "arrive:1001");
	MH_KINDS(g.order(27, 2), "");
	EXPECT(g.lr.value == 1000 && g.r.af.counters().movesWhileStood == 1 && g.r.af.movesWaiting() == 1);
	MH_KINDS(g.frameAt({170}), "");
	MH_KINDS(g.frameAt({170, 170}, true), "");   // leg 1's arrival: the leg ends (two kind 12s), the figures stand
	MH_KINDS(g.frameAt({170}), "");
	EXPECT(g.lr.value == 1000 && g.r.af.movesWaiting() == 1);
	MH_KINDS(g.frameAt({175}), "move:1001");     // the kept move, once
	EXPECT(g.lr.value == 1400 && g.r.af.movesWaiting() == 0 && g.r.af.counters().resumes == 1);
	for(float x : {180.0f, 190.0f, 190.0f})
		g.frameAt({x});
	MH_KINDS(g.frameAt({190}), "arrive:1001");
	MH_KINDS(g.frameAt({190}, true), "");
	EXPECT(!g.r.core.walking(0, 1001) && NoTurns(g.lr.kinds) == "create,move,arrive,move,arrive");
	return true;
}

// (5) 5065: a fortify given during the walk waits for the arrival record, not for the stop
bool CaseStopFortify()
{
	StopRig g;
	EXPECT(g.walk3());
	SrvFeed::Batch fo = BatchOf({Ev(g.seq++, SrvFeed::kUnitFortify, 0, 1001, 1)});
	MH_KINDS(g.take(&fo), "");
	EXPECT(g.r.af.afterWalkWaiting() == 1);
	MH_KINDS(g.frameAt({170}), "");
	MH_KINDS(g.frameAt({170}), "arrive:1001");
	EXPECT(g.r.af.afterWalkWaiting() == 1);
	MH_KINDS(g.frameAt({170}), "");
	EXPECT(g.r.af.afterWalkWaiting() == 1);
	MH_KINDS(g.frameAt({170}, true), "");
	MH_KINDS(g.take(nullptr), "fortify:1001");
	return true;
}

// (6) a pause inside one leg (the root stands, then moves on with no arrival: an embark's pause, 5171): the run again at the
// first step, and the walk's arrival gives its arrive as on main (the walk did not stand at its end)
bool CaseStopPauseResume()
{
	StopRig g;
	EXPECT(g.walk3());
	MH_KINDS(g.frameAt({170}), "");
	MH_KINDS(g.frameAt({170}), "arrive:1001");
	MH_KINDS(g.frameAt({180}), "move:1001");
	EXPECT(g.lr.value == 1400 && g.r.core.walking(0, 1001));
	MH_KINDS(g.frameAt({190}), "");
	MH_KINDS(g.frameAt({195}, true), "arrive:1001");
	const AnimCounters& ac = g.r.af.counters();
	EXPECT(ac.stands == 1 && ac.resumes == 1 && ac.arrivesStood == 0 && g.r.core.posCounters().rootResumes == 1);
	return true;
}

// (7) the switch off: main's rule byte for byte (the figures run until the arrival record)
bool CaseStopOff()
{
	{
		StopRig d;
		EXPECT(d.r.core.walkStops());   // a new core's default is on (an OFF build fails here, its first line)
	}
	StopRig g(false);
	EXPECT(g.walk3());
	for(int k = 0; k < 14; ++k)
		MH_KINDS(g.frameAt({170}), "");
	EXPECT(g.lr.value == 1400);
	MH_KINDS(g.frameAt({170}, true), "arrive:1001");
	EXPECT(g.r.core.posCounters().rootStops == 0 && g.r.af.counters().stands == 0);
	return true;
}

// ---- ticket 5249 (fork #61, boats on 0.1b7; research unit-server-scene.md 23.9): the drawn heading through the second
// leg. 5225's legs case end to end with the drawn side: UnitsCore + AnimFeed as above, and the WalkFacings the runner
// keeps, fed in AnimRunner::apply's order (follow the frame's events, track the root buildList draws, advance by the
// frame's dt at the default TurnFacingRate). Leg 1 walks east; the second order's record (the DLL's unit already at leg
// 2's end) has the end facing 2 (south-east); leg 2 walks one plot east, then one south-east. On 0.1b7's rule
// (setWalkLegs(false)) leg 1's arrival gave the arrive with that END facing, so the unit turned to south-east standing
// and kept it while its root moved east: the "drift" (strafing) of the report, 60 degrees off its motion. With the legs
// the unit stays walking, its yaw on leg 2's tangent: east, then south-east, the end facing only at the arrival.
struct LegsFacingRun
{
	std::vector<double> east, southEast;   // the drawn yaw (degrees) on leg 2's east and south-east positions
	double afterArrival1 = 0;              // the drawn yaw two frames after leg 1's arrival (the gap)
	double atEnd = 0;                      // after leg 2's arrival
	size_t walkingInLeg2 = 0;              // leg 2's frames with WalkFacings walking
	int64_t noWalk = -1;
};
// legs false: 0.1b7's rules (5225's legs and 5237's stops off). stand: leg 1's root stands 14 EXE frames before its
// arrival record, as stock's does (23.5), so main's stop (5237) gives the arrive there with the walk's facing and leg 2's
// first step gives the move again
bool LegsFacing(bool legs, bool stand, LegsFacingRun& out)
{
	AfterWalkRig r{true, true};
	if(!legs)
	{
		r.core.setWalkLegs(false);
		r.core.setWalkStops(false);
	}
	r.af.setMoveWaitsFirstPos(true);
	WalkFacings wf;
	auto drawn = [&]() -> double {
		auto it = wf.turnYaws().find(kTurnKey);
		int fc = -1;
		if(it != wf.turnYaws().end())
			return TurnDeg(it->second);
		return wf.target(kTurnKey, fc) ? TurnDeg(cu::facingYaw(fc)) : 999.0;
	};
	auto step = [&](const SrvFeed::Batch* b) -> double {
		r.step(b);
		wf.follow(r.f);
		wf.track([&](int64_t key, float& x, float& y) -> bool {
			float z = 0;
			return r.core.rootOf((int32_t)(key >> 32), (int32_t)(uint32_t)key, x, y, z);
		});
		wf.advance(r.f.dt, nullptr);
		return drawn();
	};
	wf.follow(r.f);   // the rig's create (facing 4)
	wf.advance(0, nullptr);
	// leg 1: plot 23 -> 25, east (the record's facing 1)
	r.port.units[0] = Rec(0, 1001, 7, 25, 1, cu::kFlagVisible, 0, 100, 3);
	SrvFeed::Batch m1 = MoveBatch(2, 0, 1001, 25);
	step(&m1);
	SrvFeed::Batch p1 = BatchOf({Mark(3, 1, 1), Pos(4, 0, 1001, 150, 140, 2)});
	step(&p1);
	// the second order: the DLL's unit is on 27 already, its record's facing the walk's END facing (south-east)
	r.port.units[0] = Rec(0, 1001, 7, 27, 2, cu::kFlagVisible, 0, 100, 5);
	SrvFeed::Batch m2 = MoveBatch(5, 0, 1001, 27);
	step(&m2);
	// leg 1 walks on east, 10 world units a frame: long enough for the turn from the created facing (west, 180 degrees,
	// 6 frames at the default rate) to end on leg 1's heading
	uint32_t seq = 6;
	int exeFrame = 2;
	float x = 150, y = 140;
	for(int k = 0; k < 9; ++k)
	{
		x += 10;
		SrvFeed::Batch p = BatchOf({Mark(seq, exeFrame++, 1), Pos(seq + 1, 0, 1001, x, y, 2)});
		seq += 2;
		step(&p);
	}
	x += 10;
	if(stand)
	{
		for(int k = 0; k < 15; ++k)   // the last step, then 14 standing frames
		{
			SrvFeed::Batch p = BatchOf({Mark(seq, exeFrame++, 1), Pos(seq + 1, 0, 1001, x, y, 2)});
			seq += 2;
			step(&p);
		}
	}
	SrvFeed::Batch a1 = BatchOf({Mark(seq, exeFrame++, 2), Pos(seq + 1, 0, 1001, x, y, 2, true), Pos(seq + 2, 0, 1001, x, y, 2)});
	seq += 3;
	step(&a1);
	step(nullptr);   // the gap before leg 2's first moving position (23.5: 2 EXE frames)
	out.afterArrival1 = step(nullptr);
	// leg 2: one plot east, then one south-east (60 degrees right), 10 world units a frame
	const float c60 = 0.5f * 10, s60 = 0.8660254f * 10;
	for(int k = 0; k < 8; ++k)
	{
		if(k < 4)
			x += 10;
		else
		{
			x += c60;
			y -= s60;
		}
		SrvFeed::Batch p = BatchOf({Mark(seq, exeFrame++, 1), Pos(seq + 1, 0, 1001, x, y, 2)});
		seq += 2;
		const double yaw = step(&p);
		(k < 4 ? out.east : out.southEast).push_back(yaw);
		out.walkingInLeg2 += wf.walking();
	}
	SrvFeed::Batch a2 = BatchOf({Mark(seq, exeFrame, 1), Pos(seq + 1, 0, 1001, x, y, 2, true)});
	step(&a2);
	out.atEnd = step(nullptr);
	out.noWalk = (int64_t)r.core.posCounters().noWalk;
	return true;
}

// (7) the yaw through leg 2: on its tangent with the legs; on the end facing, 60 degrees off the motion, on 0.1b7's rule
bool CaseLegsFacing()
{
	const double east = 90.0, southEast = 30.0;   // the placement's yaws (heading + 90): facingYaw(1), facingYaw(2)
	for(bool stand : {false, true})
	{
		LegsFacingRun on, off;
		if(!LegsFacing(true, stand, on) || !LegsFacing(false, stand, off))
			return false;
		g_fail.clear();
		auto yaws = [](const LegsFacingRun& r) {
			std::string s = "gap " + std::to_string((int)r.afterArrival1) + " east";
			for(double y : r.east)
				s += " " + std::to_string((int)y);
			s += " south-east";
			for(double y : r.southEast)
				s += " " + std::to_string((int)y);
			return s + " end " + std::to_string((int)r.atEnd) + " walking " + std::to_string(r.walkingInLeg2) + " noWalk " +
			       std::to_string(r.noWalk);
		};
		printf("    legs_facing%s on:  %s\n    legs_facing%s off: %s\n", stand ? " (stand)" : "", yaws(on).c_str(),
		       stand ? " (stand)" : "", yaws(off).c_str());
		// with the legs (main): walking through leg 2, east on the east plot, south-east after the bend (the bend's first
		// frame within the TurnFacingRate step), the end facing at the arrival. With the stand (5237) leg 2's first step
		// gives the move again, so that frame may still draw the stood unit
		EXPECT(on.walkingInLeg2 >= (stand ? 7u : 8u) && on.noWalk == 0);
		EXPECT(DegDiff(on.afterArrival1, east) < 0.5);   // leg 1's heading kept in the gap, not the end facing
		for(double y : on.east)
			EXPECT(DegDiff(y, east) < 0.5);
		EXPECT(on.southEast.size() == 4 && DegDiff(on.southEast[0], southEast) < 60.0 && DegDiff(on.southEast[0], east) > 0.5);
		for(size_t i = 1; i < on.southEast.size(); ++i)
			EXPECT(DegDiff(on.southEast[i], southEast) < 0.5);
		EXPECT(DegDiff(on.atEnd, southEast) < 0.5);
		// 0.1b7's rule: the arrive at leg 1's end turned the standing unit to the END facing; leg 2's east plot is walked
		// 60 degrees sideways (the drift), no position of leg 2 inside a walk
		if(off.walkingInLeg2 != 0 || DegDiff(off.afterArrival1, southEast) > 0.5)
		{
			g_fail = "line " + std::to_string(__LINE__) + ": the off run (0.1b7's rule) did not end the walk at leg 1's arrival: walking frames " +
			         std::to_string(off.walkingInLeg2) + ", the yaw in the gap " + std::to_string(off.afterArrival1);
			return false;
		}
		for(double y : off.east)
			EXPECT(DegDiff(y, southEast) < 0.5 && DegDiff(y, east) > 59.5);
		EXPECT(off.noWalk >= 8);
	}
	return true;
}
