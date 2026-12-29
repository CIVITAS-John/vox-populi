// test_scene_units_fightend.inc - ticket 5117 (epic 0042): every fight's end line, a fight queued behind another on the
// same unit, and the controller's dead-entry repairs in the scene's log and units 1s line. Written 2026-12-05 for this
// repository (GPL-3.0-or-later). Included by test_scene_units.cpp after test_scene_units_fights.inc (its FightRig,
// FakeFightPlayer, AddCombat, kFightFlags, TestEnvCombat); its cases are the fightend_* rows of kCases.

// The first end line of the last close naming `needle`, or "".
std::string EndLineWith(const AnimFeed& af, const std::string& needle)
{
	for(const std::string& l : af.lastFightEndLines())
		if(l.find(needle) != std::string::npos)
			return l;
	return "";
}

// (1) Every fight's own end gives one plain line: a Natural end names the seq, the event id, the reason, the frames from
// its add to its end, the record's kind and both sides with their types (the attacker's from the table; the killed
// defender has no record left and no controller here); a refusal adds the player's text. Not limited like the AnimFailed
// note: 30 refused fights give 30 lines, every one.
bool CaseFightEndLines()
{
	{
		FightRig r;
		r.start();
		r.killAndAdvance(kFightFlags);
		std::string line;
		for(int k = 0; k < 4; ++k)   // 42 add, 43 start, 44, 45 end
		{
			r.frame();
			if(line.empty())
				line = EndLineWith(r.af, "units: fight end (5117): seq 4 ");
			EXPECT(r.af.lastFightEndLines().size() == (k == 3 ? 1u : 0u));
		}
		printf("fightend_lines: %s\n", line.c_str());
		EXPECT(line.find("units: fight end (5117): seq 4 event 777 Natural after ") == 0);
		EXPECT(line.find(" (frames 42-45): kind 25 melee; attacker 0/1001 UNIT_WARRIOR; defender 1/2001 (no record)") !=
		       std::string::npos);
		EXPECT(line.find("queued behind") == std::string::npos && line.find("refused") == std::string::npos);
		EXPECT(line.find("LOUD") == std::string::npos);
	}
	{
		FightRig r;   // a refusal: the line carries the player's text
		r.start();
		r.killAndAdvance(kFightFlags);
		r.fp.refuse.insert(4);
		r.frame();   // 42
		r.frame();   // 43: refused in its start frame
		const std::string line = EndLineWith(r.af, "seq 4 ");
		printf("fightend_lines: %s\n", line.c_str());
		EXPECT(line.find("units: fight end (5117): seq 4 event 777 Refused after 0.000 s (frames 42-43): kind 25 melee;") == 0);
		EXPECT(line.find("; refused: AirCombat: an air member (4777) [test]") != std::string::npos);
	}
	{
		FightRig r;   // 30 refusals one after another on one unit (an AI turn's barrier queue): 30 lines
		r.start();
		const uint16_t aiTurn = (uint16_t)(kFightFlags & ~SrvFeed::kCombatActiveTurn);
		SrvFeed::Batch b = BatchOf({});
		for(uint32_t i = 0; i < 30; ++i)
		{
			AddCombat(b, 10 + i, 0, 1001, 1, 2001, aiTurn, 900 + i);
			r.fp.refuse.insert(10 + i);
		}
		r.core.onBatch(b, r.t);
		size_t lines = 0, refused = 0, queued = 0;
		for(int k = 0; k < 40; ++k)
		{
			r.frame();
			for(const std::string& l : r.af.lastFightEndLines())
			{
				++lines;
				refused += l.find(" Refused after 0.000 s") != std::string::npos ? 1 : 0;
				queued += l.find(", queued behind a fight of its attacker and defender: kind 25 melee ai-turn;") != std::string::npos ? 1 : 0;
			}
		}
		printf("fightend_lines: 30 refusals: %zu lines, %zu Refused, %zu queued behind a fight of both units\n", lines, refused, queued);
		EXPECT(lines == 30 && refused == 30 && queued == 29);   // the first waited for nothing
		EXPECT(r.af.fights()->counters().refused == 30);
	}
	return true;
}

// (1) and (2)'s shape with the test double: a blitz (CaseFightTwoOnOneUnit): B waits for A, starts the frame after A's end
// and its line says it was queued behind a fight of its attacker; a Reset (a load) gives a line too.
bool CaseFightEndQueued()
{
	FightRig r;
	r.start();
	r.port.units = {Rec(0, 1001, 7, 23, 2, cu::kFlagVisible, 15, 100, 8), Rec(0, 1003, 7, 30, 2, cu::kFlagVisible, 30, 100, 7),
	                Rec(1, 2001, 7, 24, 5, cu::kFlagVisible, 40, 100, 5)};
	SrvFeed::Batch b = BatchOf({});
	AddCombat(b, 4, 0, 1001, 1, 2001, kFightFlags, 50, 10, 40);
	AddCombat(b, 6, 0, 1001, 0, 1003, kFightFlags, 51, 15, 30);
	r.core.onBatch(b, r.t);
	r.fp.length[4] = 1;
	r.fp.length[6] = 1;
	std::string a, bl;
	for(int k = 0; k < 5; ++k)   // 42 add, 43 A starts, 44 A ends, 45 B starts, 46 B ends
	{
		r.frame();
		if(a.empty())
			a = EndLineWith(r.af, "seq 4 ");
		if(bl.empty())
			bl = EndLineWith(r.af, "seq 6 ");
	}
	printf("fightend_queued: %s\nfightend_queued: %s\n", a.c_str(), bl.c_str());
	EXPECT(a.find("seq 4 event 50 Natural") != std::string::npos && a.find("(frames 42-44): kind 25 melee; attacker 0/1001 UNIT_WARRIOR; "
	                                                                       "defender 1/2001 UNIT_WARRIOR") != std::string::npos);
	EXPECT(bl.find("seq 6 event 51 Natural") != std::string::npos &&
	       bl.find("(frames 42-46), queued behind a fight of its attacker: kind 25 melee; attacker 0/1001 UNIT_WARRIOR; defender "
	               "0/1003 UNIT_WARRIOR") != std::string::npos);
	EXPECT(r.fp.started.size() == 2 && r.fp.started[1] == 6);
	// a load during a fight: its Reset end has its line
	AddCombat(b = BatchOf({}), 8, 0, 1001, 1, 2001, kFightFlags, 52);
	r.core.onBatch(b, r.t);
	r.frame();   // 47 added
	r.port.units.clear();
	r.core.onBatch(BatchOf({Ev(9, SrvFeed::kLoadBegin, 1, 0)}), r.t);
	r.frame();   // 48: the fight starts and the load ends it
	const std::string reset = EndLineWith(r.af, "seq 8 ");
	printf("fightend_queued: %s\n", reset.c_str());
	EXPECT(reset.find("seq 8 event 52 Reset after 0.000 s (frames 47-48)") != std::string::npos);
	return true;
}

// The host's frames on the install (as fight_controller): t, the camera, the draw.
struct FightEndScene
{
	Host h;
	Target t;
	c5r::heightfield::HeightGrid g;
	UnitsCamera cam;
	explicit FightEndScene(EnvOpener env, const UnitsOptions& o = UnitsOptions()) : h(std::move(env), o), g(Grid())
	{
		h.port.players = {Player(0, 3, 5, 0), Player(1, 3, 5, 0)};
		h.u->poll();
		h.probe->waitPrecheck();
		float cx = 0, cy = 0;
		cu::plotCentre(g, 2, 2, cx, cy);
		cam = LookAt(cx, cy);
	}
	void draw()
	{
		t.clear();
		h.u->drawScene(g_ctx, t.rtv, t.dsv, t.w, t.h, cam, &g);
		h.t += 1000.0 / 30.0;
		cam.frameId++;
	}
	std::string logLine(const std::string& needle) const
	{
		for(const std::string& l : g_log)
			if(l.find(needle) != std::string::npos)
				return l;
		return "";
	}
};

// (2) A fight queued behind one that ends a frame earlier on the same unit, on the controller and the 4775 core (the
// product's player, ControllerFightPlayer): an AI turn's two attacks of 1001 on 2001 (the barrier queue of the 4780 soak,
// where 109 of the 112 refusals were such a fight). B waits for A, starts in the frame after A's end and plays to its own
// end: no refusal, no AnimFailed, both end lines Natural, B's naming the queue. So the queue itself refuses nothing on main
// [C]; the soak's refusals came from the unit's state in the controller (failed: 5101's hint 7, the only failure the
// soak's controller logged; or not held), which the end line now names (research unit-combat-server.md 18.98).
bool CaseFightEndQueuedController()
{
	FightEndScene s(TestEnvCombat());
	EXPECT(s.h.probe->precheckPassed());
	s.h.port.units = {Rec(0, 1001, 7, 22, 1, cu::kFlagVisible, 0, 100, 1), Rec(1, 2001, 7, 23, 4, cu::kFlagVisible, 0, 100, 2)};
	s.h.u->feed(BatchOf({Ev(1, SrvFeed::kUnitCreated, 0, 1001, 7, 0, 22), Ev(2, SrvFeed::kUnitCreated, 1, 2001, 7, 0, 23)}));
	s.h.u->setDevice(g_dev);
	for(int k = 0; k < 3; ++k)
		s.draw();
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
	int frames = 0;
	for(; frames < 30 * 30 && (s.logLine("fight end (5117): seq 6 ").empty()); ++frames)
		s.draw();
	const std::string a = s.logLine("fight end (5117): seq 3 ");
	const std::string bl = s.logLine("fight end (5117): seq 6 ");
	printf("fightend_queued_controller: %d frames\n  %s\n  %s\n", frames, a.c_str(), bl.c_str());
	for(const std::string& l : g_log)
		if(l.find("LOUD") != std::string::npos)
			printf("fightend_queued_controller: log: %s\n", l.c_str());
	EXPECT(a.find("seq 3 event 4301 Natural") != std::string::npos);
	EXPECT(a.find("kind 25 melee ai-turn; attacker 0/1001 UNIT_WARRIOR; defender 1/2001 UNIT_WARRIOR") != std::string::npos);
	EXPECT(bl.find("seq 6 event 4302 Natural") != std::string::npos);
	EXPECT(bl.find(", queued behind a fight of its attacker and defender: kind 25 melee ai-turn; attacker 0/1001 UNIT_WARRIOR; "
	               "defender 1/2001 UNIT_WARRIOR") != std::string::npos);
	EXPECT(a.find("controller") == std::string::npos && bl.find("controller") == std::string::npos);   // both held and well
	EXPECT(LogCount("refused by the choreography") == 0 && s.h.probe->core().counters().byStatus[(int)Status::kAnimFailed] == 0);
	return true;
}

// The same two fights with B's attacker gone from the controller before B starts (its table record and its create are
// dropped: the controller's "not held" refusal, one of the two refusals ControllerFightPlayer::start knows besides the
// core's): B ends Refused in its first frame, the frame after A's end, and its end line names the cause and the controller's
// hold (the soak's shape, offline). The refusal is counted once in the LOUD note too.
bool CaseFightEndQueuedNotHeld()
{
	FightEndScene s(TestEnvCombat());
	EXPECT(s.h.probe->precheckPassed());
	s.h.port.units = {Rec(0, 1001, 7, 22, 1, cu::kFlagVisible, 0, 100, 1), Rec(1, 2001, 7, 23, 4, cu::kFlagVisible, 0, 100, 2),
	                  Rec(0, 1002, 7, 21, 1, cu::kFlagVisible, 0, 100, 3)};
	s.h.u->feed(BatchOf({Ev(1, SrvFeed::kUnitCreated, 0, 1001, 7, 0, 22), Ev(2, SrvFeed::kUnitCreated, 1, 2001, 7, 0, 23),
	                     Ev(3, SrvFeed::kUnitCreated, 0, 1002, 7, 0, 21)}));
	s.h.u->setDevice(g_dev);
	for(int k = 0; k < 3; ++k)
		s.draw();
	const uint16_t aiTurn = (uint16_t)((kFightFlags & ~(SrvFeed::kCombatAttackerAdvances | SrvFeed::kCombatActiveTurn)) |
	                                   SrvFeed::kCombatDefenderRetaliates);
	// A: 1001 on 2001; B: 1002 on 2001, queued behind A by the defender; 1002 is removed (kind 14) in the same drain
	// before B, which the hold does not keep for B (it is not named until B is added): the controller drops it
	s.h.port.units = {Rec(0, 1001, 7, 22, 1, cu::kFlagVisible, 10, 100, 9), Rec(1, 2001, 7, 23, 4, cu::kFlagVisible, 70, 100, 8)};
	SrvFeed::Batch b = BatchOf({});
	AddCombat(b, 4, 0, 1001, 1, 2001, aiTurn, 4401, 10, 40);
	b.events.push_back(Ev(5, SrvFeed::kUnitSetDamage, 1, 2001, 40, 0));
	b.events.push_back(Ev(6, SrvFeed::kUnitDestroyed, 0, 1002));
	AddCombat(b, 7, 0, 1002, 1, 2001, aiTurn, 4402, 0, 70);
	b.events.push_back(Ev(8, SrvFeed::kUnitSetDamage, 1, 2001, 70, 0));
	s.h.u->feed(b);
	int frames = 0;
	for(; frames < 30 * 20 && (s.logLine("fight end (5117): seq 7 ").empty()); ++frames)
		s.draw();
	const std::string a = s.logLine("fight end (5117): seq 4 ");
	const std::string bl = s.logLine("fight end (5117): seq 7 ");
	printf("fightend_queued_not_held: %d frames\n  %s\n  %s\n", frames, a.c_str(), bl.c_str());
	EXPECT(a.find("seq 4 event 4401 Natural") != std::string::npos);
	EXPECT(bl.find("seq 7 event 4402 Refused after 0.000 s") != std::string::npos);
	EXPECT(bl.find(", queued behind a fight of its defender: kind 25 melee ai-turn; attacker 0/1002 ") != std::string::npos);
	EXPECT(bl.find("(not held by the controller); defender 1/2001 UNIT_WARRIOR; refused: the attacker (0, 1002): BadEvent: "
	               "combat: unit 0/1002 is not held") != std::string::npos);
	// the end lines of the two fights come one frame apart (A's end frame, then B's start frame)
	long long aEnd = -1, bEnd = -1;
	const size_t ap = a.find("(frames "), bp = bl.find("(frames ");
	if(ap != std::string::npos && bp != std::string::npos)
	{
		aEnd = atoll(a.c_str() + a.find('-', ap) + 1);
		bEnd = atoll(bl.c_str() + bl.find('-', bp) + 1);
	}
	printf("fightend_queued_not_held: A ends at frame %lld, B at %lld\n", aEnd, bEnd);
	EXPECT(aEnd > 0 && bEnd == aEnd + 1);
	EXPECT(LogCount("refused by the choreography: the attacker (0, 1002): BadEvent: combat: unit 0/1002 is not held") == 1);
	return true;
}

// The state ids of the living figures of (player, id) the controller drew in its last apply.
std::vector<int32_t> FigureStates(const UnitsHostProbe& probe, int32_t player, int32_t id)
{
	std::vector<int32_t> out;
	const AnimRunner* r = probe.animRunner();
	if(r)
		for(const ca::FigureProgram& p : r->controller().programs())
			if(p.player == player && p.id == id)
				out.push_back(p.state);
	return out;
}

// (4), 5102's S5102-B: the controller's dead-entry repair through the scene. The warriors' machine (1_omni_state_01, the
// Machine Gun's of 5102) on the install: 2001 fortifies (22), 1001 attacks it without a retaliation, so 2001's figures
// bombard-defend from their fortify (22 -> 15 writes path 3 = 5) and go back to idle with path 3 still 5. When its
// figure 1 is in its fidget (3), 1001 attacks again and 2001 retaliates: the choreography asks that figure combat ready
// (1600), which takes it 3 -> 8 with P3 = 5, the dead entry 5102 repairs (its other figures run to meet the attackers).
// The scene says the controller's line once (takeDeadEntryLines, beside takeCityLines) and the units 1s line ends its
// units part with anim_dead_entry=N (the controller's count since it opened); both are read here. Deterministic: the
// scene seed and the frames are fixed (figure 1's fidget comes at wait frame 3235, about 48 s of the case's run).
bool CaseFightEndDeadEntry()
{
	FightEndScene s(TestEnvCombat());
	EXPECT(s.h.probe->precheckPassed());
	s.h.port.units = {Rec(0, 1001, 7, 22, 1, cu::kFlagVisible, 0, 100, 1), Rec(1, 2001, 7, 23, 4, cu::kFlagVisible, 0, 100, 2)};
	s.h.u->feed(BatchOf({Ev(1, SrvFeed::kUnitCreated, 0, 1001, 7, 0, 22), Ev(2, SrvFeed::kUnitCreated, 1, 2001, 7, 0, 23)}));
	s.h.u->setDevice(g_dev);
	for(int k = 0; k < 3; ++k)
		s.draw();
	char line[2048];
	s.h.u->secondLine(line, sizeof(line));
	EXPECT(strstr(line, " anim_dead_entry=0") != nullptr);
	s.h.port.units[1].seq = 3;
	s.h.u->feed(BatchOf({Ev(3, SrvFeed::kUnitFortify, 1, 2001, 1)}));
	for(int k = 0; k < 30; ++k)
		s.draw();
	// A: 1001 on the fortified 2001, no retaliation, 2001 takes 20 (no attacker death planned)
	s.h.port.units = {Rec(0, 1001, 7, 22, 1, cu::kFlagVisible, 0, 100, 1), Rec(1, 2001, 7, 23, 4, cu::kFlagVisible, 20, 100, 5)};
	SrvFeed::Batch b = BatchOf({});
	AddCombat(b, 4, 0, 1001, 1, 2001, (uint16_t)(kFightFlags & ~SrvFeed::kCombatAttackerAdvances), 4501, 0, 20);
	b.events.push_back(Ev(5, SrvFeed::kUnitSetDamage, 1, 2001, 20, 0));
	s.h.u->feed(b);
	int frames = 0;
	bool fortified = false, defended = false;   // figure 1 in its fortify loop (22), then in bombard defend (15)
	for(; frames < 30 * 20 && s.logLine("fight end (5117): seq 4 ").empty(); ++frames)
	{
		s.draw();
		const std::vector<int32_t> st = FigureStates(*s.h.probe, 1, 2001);
		fortified = fortified || (st.size() > 1 && st[1] == 22);
		defended = defended || (fortified && st.size() > 1 && st[1] == 15);
	}
	printf("fightend_dead_entry: A: %s\nfightend_dead_entry: figure 1 fortified %d, then bombard defend %d\n",
	       s.logLine("fight end (5117): seq 4 ").c_str(), fortified ? 1 : 0, defended ? 1 : 0);
	EXPECT(!s.logLine("fight end (5117): seq 4 event 4501 Natural").empty());
	EXPECT(fortified && defended);
	// wait for 2001's figure 1 in its fidget (state 3), at most 10 minutes of frames: B's choreography asks combat ready of
	// that figure (the others of its side run to meet the attackers: 3 -> 4, no dead entry)
	// 5596 (CombatParams::striker_own_target, W357c 2026-12-15): the struck figure takes the death, so A's two deaths
	// are figures it struck and the list of 2001's figures after A is another one. Which entry B asks combat ready, and
	// which runs to meet the attackers (3 -> 4), comes from the choreography; with the fixed seed: entry 7 (in its fidget
	// at wait frame 617; asked 1600 in B), not entry 8 (the first in its fidget, 475; it runs in B) nor 1 and 2 (never
	// struck in A: their fortify loop, 22, never fidgets). Main's entry 1 (fidget at 3235) before 5596.
	const size_t kFig = 7;
	int waited = 0;
	bool fidget = false;
	for(; waited < 30 * 600 && !fidget; ++waited)
	{
		s.draw();
		const std::vector<int32_t> st = FigureStates(*s.h.probe, 1, 2001);
		fidget = st.size() > kFig && st[kFig] == 3;
	}
	printf("fightend_dead_entry: 2001's figure %zu in its fidget after %d frames: %d\n", kFig, waited, fidget ? 1 : 0);
	EXPECT(fidget);
	// B: 1001 attacks 2001 again, which retaliates and kills most of 1001's figures (90 damage) and loses none (20 stays):
	// its figures are asked combat ready (1600) for their counter strikes, the one in its fidget among them
	s.h.port.units = {Rec(0, 1001, 7, 22, 1, cu::kFlagVisible, 90, 100, 7), Rec(1, 2001, 7, 23, 4, cu::kFlagVisible, 20, 100, 5)};
	b = BatchOf({});
	AddCombat(b, 6, 0, 1001, 1, 2001,
	          (uint16_t)((kFightFlags & ~SrvFeed::kCombatAttackerAdvances) | SrvFeed::kCombatDefenderRetaliates), 4502, 90, 20);
	b.events.push_back(Ev(7, SrvFeed::kUnitSetDamage, 0, 1001, 90, 0));
	s.h.u->feed(b);
	bool entered8 = false;   // that figure in ENTER_COMBAT_READY (8) during B
	for(frames = 0; frames < 30 * 20 && s.logLine("fight end (5117): seq 6 ").empty(); ++frames)
	{
		s.draw();
		const std::vector<int32_t> st = FigureStates(*s.h.probe, 1, 2001);
		entered8 = entered8 || (st.size() > kFig && st[kFig] == 8);
	}
	EXPECT(entered8);
	const size_t repairs = s.h.probe->animRunner() ? s.h.probe->animRunner()->deadEntryRepairs() : 0;
	const std::string rl = s.logLine("units: dead-entry repair (5102): ");
	s.h.u->secondLine(line, sizeof(line));
	const char* de = strstr(line, " anim_dead_entry=");
	printf("fightend_dead_entry: B: %s\nfightend_dead_entry: %zu repairs; %s\nfightend_dead_entry: units 1s: %.40s\n",
	       s.logLine("fight end (5117): seq 6 ").c_str(), repairs, rl.c_str(), de ? de : "(no anim_dead_entry field)");
	EXPECT(repairs >= 1);
	EXPECT(rl.find("1_omni_state_01.fsmxml state 8 (ENTER_COMBAT_READY) entered from state 3 with P3 = ") != std::string::npos);
	EXPECT(rl.find("(unit 1/2001 UNIT_WARRIOR;") != std::string::npos);
	EXPECT(rl.find("entered from state 3 with P3 = 5: no exit of it can hold; P3 := 0") != std::string::npos);   // 22 -> 15
	EXPECT(LogCount("units: dead-entry repair (5102): ") >= 1 && LogCount("units: dead-entry repair (5102): ") <= repairs);
	EXPECT(LogCount("LOUD: units: dead-entry") == 0);   // a plain line
	EXPECT(de && (size_t)atoll(de + 17) == repairs);
	EXPECT(!s.logLine("fight end (5117): seq 6 event 4502 Natural").empty());
	return true;
}
