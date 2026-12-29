// test_scene_units_seamdump.inc - ticket 6050 (epic 0042): the TEST ONLY unit dump (render_test_units_dump) of a fight
// across the east-west seam with the camera in the defender's copy of the map must hold the attacker's line in every frame
// of the fight (6044's S6044d: the seam attacker had none). Written 2026-12-23 for this repository (GPL-3.0-or-later).
// Included by test_scene_units.cpp after test_scene_units_seam.inc; its case is the row seam_dump of kCases.
//
// The 10 x 8 grid of Grid() wrapping (period 640): the attacker (0, 1001) on column 9, the defender (1, 2001) on column 0 of
// row 2, neighbours over the seam; the camera looks at the defender's plot, so the attacker is in view only in the wrap copy
// -1 (x - 640, beside the defender), never in copy 0 (576 units east, out of view). Main's dump wrote copy 0's list alone.

bool CaseSeamDump()
{
	char tmp[MAX_PATH];
	GetTempPathA(MAX_PATH, tmp);
	const std::string dir = std::string(tmp) + "c5_6050_dump_" + std::to_string(GetCurrentProcessId());
	CreateDirectoryA(dir.c_str(), nullptr);
	auto clean = [&]() {
		WIN32_FIND_DATAA fd;
		HANDLE fh = FindFirstFileA((dir + "\\frame_*.c5units").c_str(), &fd);
		if(fh != INVALID_HANDLE_VALUE)
		{
			do
				DeleteFileA((dir + "\\" + fd.cFileName).c_str());
			while(FindNextFileA(fh, &fd));
			FindClose(fh);
		}
	};
	clean();
	UnitsOptions o;
	o.dumpDir = c5r::gamefs::fromUtf8(dir);
	o.dumpMax = 100000;
	Host h(TestEnvCombat(), o);
	h.port.players = {Player(0, 3, 5, 0), Player(1, 3, 5, 0)};
	h.u->poll();
	h.probe->waitPrecheck();
	EXPECT(h.probe->precheckPassed());
	const int pa = 2 * 10 + 9, pd = 2 * 10 + 0;
	h.port.units = {Rec(0, 1001, 7, pa, 1, cu::kFlagVisible, 0, 100, 1), Rec(1, 2001, 7, pd, 4, cu::kFlagVisible, 0, 100, 2)};
	h.u->feed(BatchOf({Ev(1, SrvFeed::kUnitCreated, 0, 1001, 7, 0, pa), Ev(2, SrvFeed::kUnitCreated, 1, 2001, 7, 0, pd)}));
	h.u->setDevice(g_dev);
	Target t;
	c5r::heightfield::HeightGrid g = Grid();
	g.wrapX = true;
	float cx = 0, cy = 0;
	EXPECT(cu::plotCentre(g, 0, 2, cx, cy).ok());
	UnitsCamera cam = LookAt(cx, cy);
	cam.wrapPeriod = 640;
	auto draw = [&]() {
		t.clear();
		h.u->drawScene(g_ctx, t.rtv, t.dsv, t.w, t.h, cam, &g);
		h.t += 1000.0 / 30.0;
		cam.frameId++;
	};
	auto in = [&](int c, int id) {
		for(const cu::UnitInput& u : h.probe->lastBuilt().copies[c].units)
			if(u.id == id)
				return true;
		return false;
	};
	for(int k = 0; k < 3; ++k)
		draw();
	// the set-up: the defender in copy 0 (copies[1]), the attacker only in the wrap copy -1 (copies[0])
	EXPECT(in(1, 2001) && !in(1, 1001) && in(0, 1001) && !in(0, 2001) && !in(2, 1001));
	// 1001 attacks 2001 eastward over the seam (fight_controller's fight): 2001 takes 40 damage, 1001 10; no kill, no advance
	h.port.units = {Rec(0, 1001, 7, pa, 1, cu::kFlagVisible, 10, 100, 5), Rec(1, 2001, 7, pd, 4, cu::kFlagVisible, 40, 100, 4)};
	SrvFeed::Batch b = BatchOf({});
	AddCombat(b, 3, 0, 1001, 1, 2001,
	          (uint16_t)((kFightFlags & ~SrvFeed::kCombatAttackerAdvances) | SrvFeed::kCombatDefenderRetaliates), 4242, 10, 40);
	b.combats.back().plot = pd;
	b.events.push_back(Ev(4, SrvFeed::kUnitSetDamage, 1, 2001, 40, 0, pd));
	b.events.push_back(Ev(5, SrvFeed::kUnitSetDamage, 0, 1001, 10, 0, pa));
	h.u->feed(b);
	std::set<int64_t> heldIds;
	int heldFrames = 0, acrossOnly = 0;
	bool ended = false;
	for(int frames = 0; frames < 30 * 14 && !ended; ++frames)
	{
		const int64_t id = cam.frameId;
		draw();
		const bool held = h.probe->core().heldInFight(0, 1001) && h.probe->core().heldInFight(1, 2001);
		if(held)
		{
			heldFrames++;
			heldIds.insert(id);
			acrossOnly += in(0, 1001) && !in(1, 1001) ? 1 : 0;
		}
		else if(heldFrames)
			ended = true;
	}
	EXPECT(h.probe->waitTestFiles());
	// every dump written while the fight held both units: both units' lines, the attacker's figures among them
	int files = 0, withA = 0, withD = 0, aFigures = 0;
	std::set<std::string> aClips;
	WIN32_FIND_DATAA fd;
	HANDLE fh = FindFirstFileA((dir + "\\frame_*.c5units").c_str(), &fd);
	if(fh != INVALID_HANDLE_VALUE)
	{
		do
		{
			const int64_t fid = _strtoi64(fd.cFileName + 6, nullptr, 10);
			if(!heldIds.count(fid))
				continue;
			cu::UnitScene s;
			if(!cu::readSceneFile(c5r::gamefs::fromUtf8(dir + "\\" + fd.cFileName), s).ok())
				continue;
			files++;
			bool a = false, d = false;
			for(const cu::UnitInput& u : s.units)
			{
				if(u.player == 0 && u.id == 1001)
				{
					a = true;
					aFigures += u.figures.empty() ? 0 : 1;
					for(const cu::FigureInput& f : u.figures)
						aClips.insert(f.clip);
				}
				d = d || (u.player == 1 && u.id == 2001);
			}
			withA += a ? 1 : 0;
			withD += d ? 1 : 0;
		} while(FindNextFileA(fh, &fd));
		FindClose(fh);
	}
	bool attackClip = false;
	std::string clips;
	for(const std::string& c : aClips)
	{
		std::string l = c;
		for(char& ch : l)
			ch = (char)tolower((unsigned char)ch);
		attackClip = attackClip || l.find("attack") != std::string::npos;
		clips += (clips.empty() ? "" : " ") + c;
	}
	printf("seam_dump: held %d frames (%.2f s), ended %d, the attacker only in the wrap copy -1 in %d; dumps in the fight %d: "
	       "with the attacker %d (with figures %d), with the defender %d; the attacker's clips: %s\n",
	       heldFrames, heldFrames / 30.0, ended ? 1 : 0, acrossOnly, files, withA, aFigures, withD, clips.empty() ? "none" : clips.c_str());
	clean();
	RemoveDirectoryA(dir.c_str());
	EXPECT(ended && heldFrames > 30 && heldFrames < 12 * 30);   // the fight ran over the seam (5978), not to its limit
	EXPECT(acrossOnly == heldFrames);                           // why: the attacker is drawn in the wrap copy -1 alone
	EXPECT(files > 10 && withD == files);
	EXPECT(withA == files);                                     // 6050: the attacker's line in every dump of its fight
	// ... with figure lines and an attack clip among them. Not in every file (amended after the first green run, 2026-12-23,
	// render/evidence/0042/6050/rule.txt): the dump writes a figure line only for a single-node program (fillFigures), and
	// in 4 of 130 frames all the attacker's figures were blending
	EXPECT(aFigures > 0 && attackClip);
	return true;
}
