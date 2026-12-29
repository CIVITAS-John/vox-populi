// test_scene_units_givenup.inc - ticket 5794 (route-s-outer-bound.md 12): a fight the shell let go ends here at once. Written
// 2026-12-18 for this repository (GPL-3.0-or-later). Included by test_scene_units.cpp after the fights' helpers; the givenup_*
// rows of kCases.
//
// The shell's side is the trigger section itself: GiveUp writes the ring as the proxy does (VPTrigGiveUp), the sink of the
// product reads it (SectionSink::takeGivenUp), the feed takes the ids (AnimFeed::giveUpFights). Against sources without the
// ring the same cases compile and the server never hears of it (the failing-first run).

struct GivenUpSection
{
	std::vector<uint64_t> buf;
	srveffects::SectionSink sink;
	GivenUpSection() : buf(VPTRIG_SECTION_BYTES / 8, 0)
	{
		sink.setRequireRouteS(true);
		sink.attach(buf.data());
	}
	// the shell lets fight id go; the server's next frame reads it
	void tell(AnimFeed& af, std::initializer_list<uint32_t> ids)
	{
#ifdef VPTRIG_GIVEN_UP_RING
		for(uint32_t id : ids)
			VPTrigGiveUp(buf.data(), sink.generation(), id);
		std::vector<uint32_t> got;
		sink.takeGivenUp(got);
		af.giveUpFights(got);
#else
		(void)af;
		(void)ids;
#endif
	}
};

const uint16_t kGivenUpAiTurn = (uint16_t)(kFightFlags & ~SrvFeed::kCombatActiveTurn);   // a barrier: later fights wait

// FightRig with five units: 1001, 1003, 1004 (player 0), 2001, 2002 (player 1), and the section.
struct GivenUpRig : FightRig
{
	GivenUpSection sec;
	void startFive(bool exe = false)
	{
		if(exe)
		{
			core.setPositionsExe(true);
			af.setFightAfterWalk(true);
			af.setMoveWaitsFirstPos(false);
		}
		af.keepFightEnds(true);
		port.units = {Rec(0, 1001, 7, 23, 2, cu::kFlagVisible, 0, 100, 1), Rec(0, 1003, 7, 30, 2, cu::kFlagVisible, 0, 100, 3),
		              Rec(0, 1004, 7, 32, 2, cu::kFlagVisible, 0, 100, 4), Rec(1, 2001, 7, 24, 5, cu::kFlagVisible, 0, 100, 2),
		              Rec(1, 2002, 7, 33, 5, cu::kFlagVisible, 0, 100, 5)};
		af.start();
		core.onBatch(BatchOf({Ev(1, SrvFeed::kUnitCreated, 0, 1001, 7, 0, 23), Ev(2, SrvFeed::kUnitCreated, 1, 2001, 7, 0, 24),
		                      Ev(3, SrvFeed::kUnitCreated, 0, 1003, 7, 0, 30), Ev(4, SrvFeed::kUnitCreated, 0, 1004, 7, 0, 32),
		                      Ev(5, SrvFeed::kUnitCreated, 1, 2002, 7, 0, 33)}),
		             t);
		frame();
	}
	// The table after L: 1001 has won with 20 damage and stands on 24, 2001 is gone.
	void tableAfterKill()
	{
		port.units = {Rec(0, 1001, 7, 24, 1, cu::kFlagVisible, 20, 100, 24), Rec(0, 1003, 7, 30, 2, cu::kFlagVisible, 0, 100, 3),
		              Rec(0, 1004, 7, 32, 2, cu::kFlagVisible, 0, 100, 4), Rec(1, 2002, 7, 33, 5, cu::kFlagVisible, 0, 100, 5)};
	}
	// L: 1001 kills 2001 (seq 20, event id 777), takes 20 damage and advances onto 24.
	static void addKill(SrvFeed::Batch& b, uint16_t flags)
	{
		AddCombat(b, 20, 0, 1001, 1, 2001, flags, 777, 20, 100);
		b.events.push_back(Ev(21, SrvFeed::kUnitSetDamage, 1, 2001, 100, 0));
		b.events.push_back(Ev(22, SrvFeed::kUnitDestroyed, 1, 2001));
		b.events.push_back(Ev(23, SrvFeed::kUnitSetDamage, 0, 1001, 20, 0));
		AddMove(b, 24, 0, 1001, {24});
	}
	// How many of the last close's lines begin with the given-up head of this id and hold text.
	int lines(uint32_t id, const std::string& text) const
	{
		const std::string head = "units: fight given up by the shell (5794): event " + std::to_string(id);
		int n = 0;
		for(const std::string& l : af.lastFightEndLines())
			n += l.compare(0, head.size(), head) == 0 && l.find(text) != std::string::npos ? 1 : 0;
		return n;
	}
	// The frames from now until 2001 is no more drawn (at most n; n + 1: it still is).
	int framesUntilDeadGone(int n)
	{
		for(int k = 1; k <= n; ++k)
		{
			frame();
			if(!listed(1, 2001))
				return k;
		}
		return n + 1;
	}
	bool winnerAsTheGameHasIt() const
	{
		const cu::UnitInput* a = listed(0, 1001);
		return a && a->plot_x == 4 && a->plot_y == 2 && a->damage == 20 && !af.hold().held(0, 1001);
	}
};

// Failing first. L waits in the clock behind another long fight of an AI turn (the outer bound's case); the shell lets it go:
// the dead unit is drawn no longer, from the next frame on, and the winner stands as the game has it. Before 5794 both stay
// as before L until the fight in front of it has ended and L was played.
bool CaseGivenUpQueued()
{
	GivenUpRig r;
	r.startFive();
	r.tableAfterKill();
	r.fp.length[10] = 400;
	r.fp.length[20] = 30;
	SrvFeed::Batch b = BatchOf({});
	AddCombat(b, 10, 0, 1003, 1, 2002, kGivenUpAiTurn, 700);
	GivenUpRig::addKill(b, kGivenUpAiTurn);
	r.core.onBatch(b, r.t);
	for(int k = 0; k < 5; ++k)
		r.frame();
	EXPECT(r.fp.started == std::vector<uint32_t>{10} && r.listed(1, 2001) && r.af.hold().held(0, 1001));
	r.sec.tell(r.af, {777});
	const int gone = r.framesUntilDeadGone(600);
	printf("givenup_queued: the dead unit drawn %d frame(s) after the message (kinds: %s)\n", gone - 1, Kinds(r.f).c_str());
	EXPECT(gone == 1);
	EXPECT(r.winnerAsTheGameHasIt());
#ifdef VPTRIG_GIVEN_UP_RING
	// the DLL's own ops took it away, in their order; the message itself only ended the fight
	EXPECT(Kinds(r.f) == "damage:2001,remove:2001,damage:1001,move:1001,arrive:1001");
	EXPECT(r.af.lastFightEnds().size() == 1 && r.af.lastFightEnds()[0].end.why == FightEnd::Gone &&
	       r.af.lastFightEnds()[0].end.owner == 777 && r.af.lastFightEnds()[0].released == 4);
	EXPECT(r.lines(777, "was queued") == 1 && r.af.counters().givenUpQueued == 1 && r.af.givenUpKept() == 0);
#endif
	EXPECT(r.af.fights()->playing() == 1 && r.af.fights()->queued() == 0);   // the fight in front plays on
	r.frame();
	EXPECT(Kinds(r.f).empty() && r.fp.started.size() == 1 && r.winnerAsTheGameHasIt());   // L is never played
	return true;
}

// Failing first. L plays on here when the shell lets it go: it ends at once, its figures go idle before the DLL's ops, and
// the AI turn's next fight starts in the same frame.
bool CaseGivenUpPlaying()
{
	GivenUpRig r;
	r.startFive();
	r.tableAfterKill();
	r.fp.length[20] = 400;
	SrvFeed::Batch b = BatchOf({});
	GivenUpRig::addKill(b, kGivenUpAiTurn);
	AddCombat(b, 30, 0, 1003, 1, 2002, kGivenUpAiTurn, 778);
	r.core.onBatch(b, r.t);
	for(int k = 0; k < 5; ++k)
		r.frame();
	EXPECT(r.fp.started == std::vector<uint32_t>{20} && r.listed(1, 2001));
	r.sec.tell(r.af, {777});
	const int gone = r.framesUntilDeadGone(600);
	printf("givenup_playing: the dead unit drawn %d frame(s) after the message (kinds: %s)\n", gone - 1, Kinds(r.f).c_str());
	EXPECT(gone == 1 && r.winnerAsTheGameHasIt());
	EXPECT(r.fp.started == (std::vector<uint32_t>{20, 30}));   // in the same frame
#ifdef VPTRIG_GIVEN_UP_RING
	EXPECT(Kinds(r.f) == "action:1001,action:2001,action:1003,damage:2001,remove:2001,damage:1001,move:1001,arrive:1001");
	EXPECT(r.f.events[0].action == ca::ActionKind::Idle && r.f.events[0].figures.all && r.f.events[1].action == ca::ActionKind::Idle);
	EXPECT(r.lines(777, "was playing") == 1 && r.af.counters().givenUpPlaying == 1 && r.fp.ended == std::vector<uint32_t>{20});
#endif
	return true;
}

// Failing first. L waits behind its attacker's open walk (5066 (a)), which does not end. A later fight of the same walker and
// a work order wait there too: they go on waiting, in their order; 2001's removal and the rest of L's ops do not.
bool CaseGivenUpBehindWalk()
{
	for(int more = 0; more < 2; ++more)
	{
		GivenUpRig r;
		r.startFive(true);
		r.core.onBatch(MoveBatch(10, 0, 1001, 23), r.t);   // the walk: its positions do not come, it stays open for a while
		r.frame();
		r.port.units = {Rec(0, 1001, 7, 23, 1, cu::kFlagVisible, 20, 100, 24), Rec(0, 1003, 7, 30, 2, cu::kFlagVisible, 0, 100, 3),
		                Rec(0, 1004, 7, 32, 2, cu::kFlagVisible, 0, 100, 4), Rec(1, 2002, 7, 33, 5, cu::kFlagVisible, 0, 100, 5)};
		SrvFeed::Batch b = BatchOf({Ev(19, SrvFeed::kUnitWork, 0, 1001, 0)});
		AddCombat(b, 20, 0, 1001, 1, 2001, kFightFlags, 777, 20, 100);
		b.events.push_back(Ev(21, SrvFeed::kUnitSetDamage, 1, 2001, 100, 0));
		b.events.push_back(Ev(22, SrvFeed::kUnitDestroyed, 1, 2001));
		b.events.push_back(Ev(23, SrvFeed::kUnitSetDamage, 0, 1001, 20, 0));
		if(more)
		{
			AddCombat(b, 24, 0, 1001, 1, 2002, kFightFlags, 778, 25, 40);
			b.events.push_back(Ev(25, SrvFeed::kUnitSetDamage, 1, 2002, 40, 0));
		}
		r.core.onBatch(b, r.t);
		r.frame();
		r.frame();
		EXPECT(r.af.fights()->queued() == 0 && r.af.fights()->playing() == 0 && r.listed(1, 2001) && Kinds(r.f).empty());
		r.sec.tell(r.af, {777});
		r.frame();
		printf("givenup_behind_walk (%d): kinds: %s; 2001 %s\n", more, Kinds(r.f).c_str(), r.listed(1, 2001) ? "drawn" : "gone");
		EXPECT(!r.listed(1, 2001));
		EXPECT(Kinds(r.f) == "damage:2001,remove:2001,damage:1001");   // no work event: it waits for the walk still
		const cu::UnitInput* a = r.listed(0, 1001);
		EXPECT(a && a->damage == 20);
		EXPECT(r.af.fights()->queued() == 0 && r.af.fights()->playing() == 0);   // neither L nor the second fight
#ifdef VPTRIG_GIVEN_UP_RING
		EXPECT(r.lines(777, "waited behind the walk of 0/1001") == 1 && r.af.counters().givenUpWalk == 1);
#endif
		// the walk ends by a place: the work comes, the second fight is added and plays; L never does
		std::string kinds;
		int works = 0;
		for(int k = 0; k < 10; ++k)
		{
			if(k == 0)
				r.core.onBatch(BatchOf({Ev(30, SrvFeed::kUnitTeleported, 0, 1001, 23)}), r.t);
			r.frame();
			kinds += (kinds.empty() || Kinds(r.f).empty() ? "" : ",") + Kinds(r.f);
			for(const ca::TimelineEvent& e : r.f.events)
				works += e.kind == ca::EventKind::Action && e.action == ca::ActionKind::Work && e.id == 1001 ? 1 : 0;
		}
		printf("givenup_behind_walk (%d): after the walk: %s\n", more, kinds.c_str());
		EXPECT(works == 1);
		EXPECT(r.fp.started == (more ? std::vector<uint32_t>{24} : std::vector<uint32_t>{}));
		EXPECT(!more || kinds.find("damage:2002") != std::string::npos);
	}
	return true;
}

// The ids' rules: before the fight's record, before its late result, after its end, twice, unknown, across a load, more than
// are kept; nothing but the one fight changes.
bool CaseGivenUpIds()
{
#ifndef VPTRIG_GIVEN_UP_RING
	EXPECT(!"no given-up ring in these sources");
#else
	{
		GivenUpRig r;   // before the record: the fight is dropped in the frame after it was added, never played
		r.startFive();
		r.tableAfterKill();
		r.sec.tell(r.af, {777});
		r.frame();
		EXPECT(r.lines(777, "no fight here has it") == 1 && r.af.givenUpKept() == 1 && Kinds(r.f).empty());
		r.sec.tell(r.af, {777});   // twice: kept once, said once
		r.frame();
		EXPECT(r.af.lastFightEndLines().empty() && r.af.givenUpKept() == 1 && r.af.counters().givenUp == 1);
		SrvFeed::Batch b = BatchOf({});
		GivenUpRig::addKill(b, kFightFlags);
		r.core.onBatch(b, r.t);
		r.frame();
		r.frame();
		EXPECT(!r.listed(1, 2001) && r.winnerAsTheGameHasIt() && r.fp.started.empty() && r.af.givenUpKept() == 0);
		// after its end: nothing changes, and the next fight of the same unit is played
		r.sec.tell(r.af, {777});
		SrvFeed::Batch n = BatchOf({});
		AddCombat(n, 40, 0, 1001, 1, 2002, kFightFlags, 790);
		r.core.onBatch(n, r.t);
		for(int k = 0; k < 5; ++k)
			r.frame();
		EXPECT(r.fp.started == std::vector<uint32_t>{40} && r.af.fightEnds().back().end.why == FightEnd::Natural &&
		       r.af.fightEnds().back().end.owner == 790);
	}
	{
		GivenUpRig r;   // before the late result: in the clock without an id, the id comes, then it is dropped
		r.startFive();
		r.tableAfterKill();
		r.fp.length[20] = 400;
		SrvFeed::Batch b = BatchOf({});
		GivenUpRig::addKill(b, (uint16_t)(kFightFlags & ~SrvFeed::kCombatReturnedKnown));
		b.combats[0].returned = 0;
		r.core.onBatch(b, r.t);
		r.frame();
		r.frame();
		r.sec.tell(r.af, {777});
		r.frame();
		EXPECT(r.listed(1, 2001) && r.af.fights()->playing() == 1);
		SrvFeed::Batch late = BatchOf({});
		late.lateResults.push_back(SrvFeed::LateCombatResult{20, 777});
		r.core.onBatch(late, r.t);
		r.frame();
		EXPECT(!r.listed(1, 2001) && r.winnerAsTheGameHasIt() && r.af.counters().givenUpPlaying == 1);
	}
	{
		GivenUpRig r;   // a load forgets a kept id; more than kGivenUpKept: the oldest is forgotten, each with a line
		r.startFive();
		r.tableAfterKill();
		r.sec.tell(r.af, {777});
		r.frame();
		for(uint32_t id : {801u, 802u, 803u, 804u, 805u, 806u, 807u})
			r.sec.tell(r.af, {id});
		r.frame();
		EXPECT(r.af.givenUpKept() == 8 && r.af.counters().givenUpDropped == 0);
		r.sec.tell(r.af, {808});
		r.frame();
		EXPECT(r.af.givenUpKept() == 8 && r.af.counters().givenUpDropped == 1 && r.lines(777, "forgotten") == 1);
		SrvFeed::Batch b = BatchOf({});
		GivenUpRig::addKill(b, kFightFlags);   // the forgotten one plays to its end
		r.core.onBatch(b, r.t);
		for(int k = 0; k < 5; ++k)
			r.frame();
		EXPECT(r.fp.started == std::vector<uint32_t>{20} && r.af.fightEnds().back().end.why == FightEnd::Natural);
		r.core.onBatch(BatchOf({Ev(50, SrvFeed::kLoadBegin, 1, 0)}), r.t);
		r.frame();
		EXPECT(r.af.givenUpKept() == 0 && r.af.counters().givenUpDropped == 9 && r.lines(808, "forgotten at the load") == 1);
	}
	{
		GivenUpRig r;   // nonsense in the ring changes nothing: id 0, a foreign generation, a huge count
		r.startFive();
		r.tableAfterKill();
		r.fp.length[20] = 400;
		SrvFeed::Batch b = BatchOf({});
		GivenUpRig::addKill(b, kFightFlags);
		r.core.onBatch(b, r.t);
		for(int k = 0; k < 3; ++k)
			r.frame();
		VPTrigReader* rd = VPTRIG_READER(r.sec.buf.data());
		VPTrigGiveUp(r.sec.buf.data(), r.sec.sink.generation() + 1, 777);
		VPTrigStore64(&rd->givenUp[1], (int64_t)((uint64_t)r.sec.sink.generation() << 32));
		rd->givenUpCount = 0xfffffff0u;
		r.sec.tell(r.af, {});
		r.frame();
		EXPECT(r.af.counters().givenUp == 0 && r.af.fights()->playing() == 1 && r.listed(1, 2001) && Kinds(r.f).empty());
		r.af.giveUpFights({0u});
		r.frame();
		EXPECT(r.af.givenUpKept() == 0 && r.af.fights()->playing() == 1);
	}
#endif
	return true;
}

// The shell of the host case: it opens <base>.Trig, which the server's stream has made, and answers as route S does.
struct GivenUpShell
{
	HANDLE map = nullptr;
	void* p = nullptr;
	bool open(const std::wstring& base)
	{
		map = OpenFileMappingW(FILE_MAP_READ | FILE_MAP_WRITE, FALSE, (base + VPTRIG_SECTION_SUFFIX).c_str());
		p = map ? MapViewOfFile(map, FILE_MAP_READ | FILE_MAP_WRITE, 0, 0, VPTRIG_SECTION_BYTES) : nullptr;
		if(p)
			VPTrigPublishRouteS(p, VPTRIG_SERVER(p)->generation, VPTRIG_ROUTES_ARMED, 0x707u, 0);
		return p != nullptr;
	}
	void letGo(uint32_t id)
	{
#ifdef VPTRIG_GIVEN_UP_RING
		VPTrigGiveUp(p, VPTRIG_SERVER(p)->generation, id);
#else
		(void)id;
#endif
	}
	~GivenUpShell()
	{
		if(p)
			UnmapViewOfFile(p);
		if(map)
			CloseHandle(map);
	}
};

// The combat tables with the columns and the one 3D script row the trigger stream opens with (a test copy has no sound scripts).
EnvOpener GivenUpEnv()
{
	const EnvOpener base = TestEnvCombat(false, false, true);
	return [base](const std::wstring& path, Env& out, std::string& why) {
		if(!base(path, out, why))
			return false;
		c5m::TsvTables* db = dynamic_cast<c5m::TsvTables*>(out.db.get());
		c5m::Error e;
		return db && db->add("Audio_3DSounds", Tsv({{"ScriptID", "Looping"}, {"AS3D_TEST_5794", "0"}}), &e);
	};
}

// On the install, the product's path from the section to the picture (UnitsHost, TriggerStream, the 4775 core on the
// controller): both fighters live. The fight is given up in its middle; both units are drawn on, each with its figures, with
// the DLL's damage and their flags, at their own plots, and nothing of the fight is left in them.
bool CaseGivenUpController()
{
	UnitsOptions uo;
	uo.triggerSection = L"Local\\VpTest5794-" + std::to_wstring(GetCurrentProcessId());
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
	EXPECT(LogCount("TAKEN, the shell answered ARMED") == 1);
	auto unit = [&](int id) -> const cu::UnitInput* {
		for(const cu::UnitInput& u : s.h.probe->lastBuilt().copies[1].units)
			if(u.id == id)
				return &u;
		return nullptr;
	};
	const cu::UnitInput* a = unit(1001);
	const cu::UnitInput* d = unit(2001);
	EXPECT(a && d && !a->figures.empty() && !d->figures.empty());
	const std::string idleA = LowerClips(*a), idleD = LowerClips(*d);
	const uint8_t flagsA = a->flags, flagsD = d->flags;
	s.h.port.units = {Rec(0, 1001, 7, 22, 1, cu::kFlagVisible, 10, 100, 5), Rec(1, 2001, 7, 23, 4, cu::kFlagVisible, 40, 100, 4)};
	SrvFeed::Batch b = BatchOf({});
	AddCombat(b, 3, 0, 1001, 1, 2001,
	          (uint16_t)((kFightFlags & ~SrvFeed::kCombatAttackerAdvances) | SrvFeed::kCombatDefenderRetaliates), 4242, 10, 40);
	b.events.push_back(Ev(4, SrvFeed::kUnitSetDamage, 1, 2001, 40, 0));
	b.events.push_back(Ev(5, SrvFeed::kUnitSetDamage, 0, 1001, 10, 0));
	s.h.u->feed(b);
	for(int k = 0; k < 35; ++k)   // about 1.1 s into the fight
		s.draw();
	a = unit(1001);
	d = unit(2001);
	EXPECT(a && d && s.h.probe->core().heldInFight(0, 1001) && a->damage == 0 && d->damage == 0);
	const std::string midA = LowerClips(*a);
	EXPECT(midA != idleA);
	shell.letGo(4242);
	s.draw();
	a = unit(1001);
	d = unit(2001);
	EXPECT(a && d && !s.h.probe->core().heldInFight(0, 1001) && !s.h.probe->core().heldInFight(1, 2001));
	EXPECT(a->damage == 10 && d->damage == 40 && a->plot_x == 2 && d->plot_x == 3 && a->flags == flagsA && d->flags == flagsD);
	for(int k = 0; k < 90; ++k)
		s.draw();
	a = unit(1001);
	d = unit(2001);
	EXPECT(a && d && !a->figures.empty() && !d->figures.empty());
	const std::string endA = LowerClips(*a), endD = LowerClips(*d);
	printf("givenup_controller: attacker before '%s' in the fight '%s' 3 s after '%s'\n", idleA.c_str(), midA.c_str(), endA.c_str());
	printf("givenup_controller: defender before '%s' 3 s after '%s', figures %zu and %zu\n", idleD.c_str(), endD.c_str(),
	       a->figures.size(), d->figures.size());
	EXPECT(endA.find("attack") == std::string::npos && endA.find("combat") == std::string::npos && endA.find("run") == std::string::npos);
	EXPECT(endD.find("attack") == std::string::npos && endD.find("combat") == std::string::npos && endD.find("run") == std::string::npos);
	EXPECT(LogCount("fight given up by the shell (5794): event 4242") == 1 &&
	       s.h.probe->core().counters().byStatus[(int)Status::kAnimFailed] == 0);
	return true;
}
