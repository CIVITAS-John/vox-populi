// test_scene_units_seam.inc - ticket 5978 (epic 0042): a fight across the east-west seam of a wrapping map, in the server's
// unit scene: AnimRunner's own start positions, the placement of a unit whose fight is in another copy of the map than its
// root, the walk home after the end. Written 2026-12-23 for this repository (GPL-3.0-or-later). Included by
// test_scene_units.cpp after test_scene_units_motion.inc (MotionRig); its cases are the seam_* rows of kCases.
//
// The control "near" is the same fight on a map of twice the columns that does not wrap, the two plots side by side in its
// middle; "seam" is the 10-column map that wraps, the plots at its two edges. The attacker stands at the same world x in both
// (westward the control's grid starts at x -640), the defender a whole period (640) apart, so every figure must be drawn at
// the same place FROM ITS UNIT'S OWN ROOT in every frame, from the fight's first to the last of the walk home.

enum class SeamKind { Foot, Kill, Riders, Ranged, City };
const char* SeamKindName(SeamKind k)
{
	static const char* const n[] = {"foot", "kill", "riders", "ranged", "city"};
	return n[(int)k];
}

struct SeamFig
{
	float dx, y, z, yaw;   // dx from the drawn root
	float x, rootX;
};
struct SeamRun
{
	bool ok = false;
	std::string why;
	std::vector<std::map<std::pair<int, int>, SeamFig>> rows;   // per frame: (unit, figure) -> its place
	int fightFrames = 0;
	float farFromRoot = 0;       // the farthest any figure was drawn from its unit's root
	unsigned long long across = 0, positioned = 0, noPositions = 0;
	float heightStep = 0;
};

// The height field: rows as Grid()'s, a wave of the period of the 10-column map in x (so both maps have the same ground).
c5r::heightfield::HeightGrid SeamGrid(uint32_t cols, bool wrapX)
{
	c5r::heightfield::HeightGrid g = Grid(cols);
	g.wrapX = wrapX;
	for(uint32_t y = 0; y < g.samplesY; ++y)
		for(uint32_t x = 0; x < g.samplesX; ++x)
			g.h[g.index(x, y)] = (uint16_t)std::lround(5100.0 + 3000.0 * std::sin(2.0 * 3.14159265358979 * (double)(x % 640) / 640.0));
	return g;
}

// 1001 (owner 0) on column ca attacks the unit 2001 or the city of owner 1 on column cd, in one row.
SeamRun SeamFight(SeamKind k, uint32_t cols, bool wrapX, int ca, int cd, bool on, float ox = 0, int row = 2)
{
	SeamRun o;
	g_log.clear();
	MotionRig r;
	r.g = SeamGrid(cols, wrapX);
	r.g.ox = ox;
	r.rush = k == SeamKind::Riders;
	if(!r.open())
	{
		o.why = "open: " + r.why;
		return o;
	}
	r.runner.setFightAcrossSeam(on);
	const int pa = row * (int)cols + ca, pd = row * (int)cols + cd;
	const bool city = k == SeamKind::City, kill = k == SeamKind::Kill, east = cd == ca + 1 || cd < ca - 1;
	const int fa = east ? 1 : 4, fd = east ? 4 : 1;
	auto batch = [&](std::vector<SrvFeed::Event> ev) {
		SrvFeed::Batch b = BatchOf(std::move(ev));
		b.width = cols;
		return b;
	};
	r.port.units = {Rec(0, 1001, 7, pa, fa, cu::kFlagVisible, 0, 100, 1)};
	std::vector<SrvFeed::Event> made = {Ev(1, SrvFeed::kUnitCreated, 0, 1001, 7, 0, pa)};
	if(!city)
	{
		r.port.units.push_back(Rec(1, 2001, 7, pd, fd, cu::kFlagVisible, 0, 100, 2));
		made.push_back(Ev(2, SrvFeed::kUnitCreated, 1, 2001, 7, 0, pd));
	}
	r.core.onBatch(batch(made), r.t);
	auto frame = [&]() {
		if(!r.frame())
		{
			o.why = r.why;
			return false;
		}
		std::map<std::pair<int, int>, SeamFig> row;
		for(const cu::UnitPlan& u : r.plan.units)
			if(u.status.ok())
				for(const cu::FigurePlacement& p : u.placement.placed)
				{
					SeamFig f;
					f.x = p.x;
					f.rootX = u.placement.rootX;
					f.dx = p.x - u.placement.rootX;
					f.y = p.y;
					f.z = p.z;
					f.yaw = p.yaw;
					o.farFromRoot = (std::max)(o.farFromRoot, std::fabs(f.dx));
					row[std::make_pair((int)u.id, (int)p.figure)] = f;
				}
		o.rows.push_back(std::move(row));
		return true;
	};
	for(int i = 0; i < 3; ++i)
		if(!frame())
			return o;
	const int endA = kill ? 20 : 10, endD = kill ? 100 : 40;
	r.port.units = {Rec(0, 1001, 7, kill ? pd : pa, fa, cu::kFlagVisible, endA, 100, 9)};
	if(!city && !kill)
		r.port.units.push_back(Rec(1, 2001, 7, pd, fd, cu::kFlagVisible, endD, 100, 9));
	SrvFeed::Batch b = batch({});
	uint16_t flags = (uint16_t)((kFightFlags & ~SrvFeed::kCombatAttackerAdvances) | SrvFeed::kCombatDefenderRetaliates);
	if(kill)
		flags |= SrvFeed::kCombatAttackerAdvances;
	if(k == SeamKind::Ranged)
		flags = (uint16_t)((flags & ~SrvFeed::kCombatDefenderRetaliates) | SrvFeed::kCombatRanged);
	const int lossA = k == SeamKind::Ranged ? 0 : endA;
	AddCombat(b, 3, 0, 1001, 1, city ? -1 : 2001, flags, 4242, lossA, endD);
	SrvFeed::CombatRecord& c = b.combats.back();
	c.plot = pd;
	if(city)
	{
		c.kind = SrvFeed::kCityCombat;
		c.defenderCity = 5;
		b.events.back() = Ev(3, SrvFeed::kCityCombat, 1, 5, 0, 0, pd);
	}
	else
		b.events.push_back(Ev(4, SrvFeed::kUnitSetDamage, 1, 2001, endD, 0, pd));
	if(kill)
	{
		b.events.push_back(Ev(5, SrvFeed::kUnitDestroyedInCombat, 1, 2001));
		b.events.push_back(Ev(6, SrvFeed::kUnitDestroyed, 1, 2001));
	}
	if(lossA)
		b.events.push_back(Ev(7, SrvFeed::kUnitSetDamage, 0, 1001, lossA, 0, pa));
	else
		r.port.units[0].damage = 0;
	if(kill)
		AddMove(b, 8, 0, 1001, {pd});
	r.core.onBatch(b, r.t);
	// the fight (12 s at most), the walk home (10 s at most) and half a second more
	int quiet = 0;
	for(int i = 0; i < 30 * 26 && quiet < 15; ++i)
	{
		if(!frame())
			return o;
		double mt = 0;
		bool me = false;
		const bool named = r.af.hold().named(0, 1001);
		o.fightFrames += named ? 1 : 0;
		const bool busy = named || r.runner.motionOf(0, 1001, mt, me) || r.runner.motionOf(1, 2001, mt, me);
		quiet = o.fightFrames && !busy ? quiet + 1 : 0;
	}
	o.across = r.runner.fightsAcrossSeam();
	o.positioned = r.runner.motionCounters().positioned;
	o.noPositions = r.runner.motionCounters().noPositions;
	o.ok = o.fightFrames > 0 && quiet >= 15 && LogCount("issue 4724") == 0;
	if(!o.ok)
		o.why = "the fight or its walk home did not end, or a motion was refused";
	return o;
}

// Every figure in every frame at the same place from its unit's own root. `tol` in units; the ground is read at the root's
// own copy, a figure west of the map's edge one sample off (heightAtWorld cuts towards zero), so z has a sample's step.
bool SeamSame(const SeamRun& a, const SeamRun& b, std::string& why)
{
	char s[256];
	if(a.fightFrames != b.fightFrames || a.rows.size() != b.rows.size())
	{
		snprintf(s, sizeof(s), "fight %d / %d frames, all %zu / %zu", a.fightFrames, b.fightFrames, a.rows.size(), b.rows.size());
		why = s;
		return false;
	}
	for(size_t i = 0; i < a.rows.size(); ++i)
	{
		if(a.rows[i].size() != b.rows[i].size())
		{
			why = "frame " + std::to_string(i) + ": another number of figures";
			return false;
		}
		for(const auto& kv : a.rows[i])
		{
			auto it = b.rows[i].find(kv.first);
			if(it == b.rows[i].end())
			{
				why = "frame " + std::to_string(i) + ": a figure is missing";
				return false;
			}
			const SeamFig &f = kv.second, &g = it->second;
			const double turn = std::fabs(std::remainder((double)f.yaw - g.yaw, 2.0 * 3.14159265358979));
			if(!(std::fabs(f.dx - g.dx) <= 0.01f && std::fabs(f.y - g.y) <= 0.01f && std::fabs(f.z - g.z) <= 0.05f && turn <= 0.01))
			{
				snprintf(s, sizeof(s), "frame %zu, unit %d figure %d: from its root %.3f, y %.3f, z %.3f, yaw %.3f against %.3f, %.3f, %.3f, %.3f", i,
				         kv.first.first, kv.first.second, f.dx, f.y, f.z, f.yaw, g.dx, g.y, g.z, g.yaw);
				why = s;
				return false;
			}
		}
	}
	return true;
}

// Bit for bit the same picture: every place, root and heading.
bool SeamBits(const SeamRun& a, const SeamRun& b)
{
	if(a.fightFrames != b.fightFrames || a.rows.size() != b.rows.size())
		return false;
	for(size_t i = 0; i < a.rows.size(); ++i)
	{
		if(a.rows[i].size() != b.rows[i].size())
			return false;
		for(auto p = a.rows[i].begin(), q = b.rows[i].begin(); p != a.rows[i].end(); ++p, ++q)
			if(p->first != q->first || memcmp(&p->second, &q->second, sizeof(SeamFig)))
				return false;
	}
	return true;
}

bool SeamCase(SeamKind k)
{
	bool all = true;
	for(int e = 1; e >= 0; --e)
	{
		const char* way = e ? "eastward" : "westward";
		const SeamRun side = e ? SeamFight(k, 20, false, 9, 10, true) : SeamFight(k, 20, false, 10, 9, true, 640);
		const SeamRun seam = e ? SeamFight(k, 10, true, 9, 0, true) : SeamFight(k, 10, true, 0, 9, true);
		const SeamRun off = e ? SeamFight(k, 10, true, 9, 0, false) : SeamFight(k, 10, true, 0, 9, false);
		std::string why, whyOff;
		const bool eq = SeamSame(side, seam, why), offEq = SeamSame(side, off, whyOff);
		printf("seam_%s %s: near fight %d frames, farthest from a root %.1f | seam %d, %.1f, across %llu: %s%s | off %d, %.1f: %s\n", SeamKindName(k),
		       way, side.fightFrames, side.farFromRoot, seam.fightFrames, seam.farFromRoot, seam.across, eq ? "the same" : "DIFFERS: ", why.c_str(),
		       off.fightFrames, off.farFromRoot, whyOff.empty() ? "the same" : whyOff.c_str());
		if(!side.ok || !seam.ok)
			printf("seam_%s %s: near: %s; seam: %s\n", SeamKindName(k), way, side.why.c_str(), seam.why.c_str());
		all = all && side.ok && seam.ok && eq;                         // the fix
		all = all && side.positioned == 1 && seam.positioned == 1;    // both had start positions
		all = all && side.across == 0 && seam.across == 1 && off.across == 0;
		all = all && side.farFromRoot < 200 && seam.farFromRoot < 200;
		all = all && !offEq;                                          // the fault is there to be mended
	}
	EXPECT(all);
	return true;
}
bool CaseSeamFoot() { return SeamCase(SeamKind::Foot); }
bool CaseSeamKill() { return SeamCase(SeamKind::Kill); }
bool CaseSeamRiders() { return SeamCase(SeamKind::Riders); }
bool CaseSeamRanged() { return SeamCase(SeamKind::Ranged); }
bool CaseSeamCity() { return SeamCase(SeamKind::City); }

// How many of the defender's standing places before the fight, taken over the seam, differ in the last digit from the control's,
// and in how many figures the walk home ends in another frame (the last frame in which the heading or the place changes by
// more than 0.001: when the motion ends, a place computed in the own copy again follows, a last digit off).
int SeamShow(const char* name, const SeamRun& a, const SeamRun& b, float d)
{
	int digits = 0, figures = 0, late = 0;
	auto last = [](const SeamRun& r, std::pair<int, int> key) {
		int n = 0;
		for(size_t i = 1; i < r.rows.size(); ++i)
		{
			auto p = r.rows[i - 1].find(key), q = r.rows[i].find(key);
			if(p != r.rows[i - 1].end() && q != r.rows[i].end() && 
			   (std::fabs(p->second.dx - q->second.dx) > 0.001f || std::fabs(p->second.y - q->second.y) > 0.001f || std::fabs(p->second.yaw - q->second.yaw) > 0.001f))
				n = (int)i;
		}
		return n;
	};
	if(a.rows.size() < 3 || b.rows.size() < 3)
		return 0;
	for(const auto& kv : a.rows[2])
	{
		auto it = b.rows[2].find(kv.first);
		if(it == b.rows[2].end())
			continue;
		if(kv.first.first == 2001)
		{
			figures++;
			const float there = it->second.x + d;
			if(there != kv.second.x)
			{
				if(!digits)
					printf("  %s: figure %d stands at %.9g in its own copy, + %.0f = %.9g; its slot beside the attacker is %.9g\n", name, kv.first.second,
					       it->second.x, d, there, kv.second.x);
				digits++;
			}
		}
		const int la = last(a, kv.first), lb = last(b, kv.first);
		if(la != lb)
		{
			printf("  %s: unit %d figure %d is home in frame %d, over the seam in frame %d\n", name, kv.first.first, kv.first.second, la, lb);
			late++;
		}
	}
	printf("  %s: %d of the defender's %d places differ in the last digit when moved afterwards, %d figures come home in another frame\n", name, digits, figures, late);
	return digits;
}

// The two kinds whose defender walks home, at another place of the map: other rows, other world coordinates (so other
// roundings), both ways over the seam. The roundings only matter where the two copies lie at different distances from
// x = 0 (the floats are coarser farther out; on a centred map such as a Tiny's they are alike): `rounds` 1 = eastward, 0 = westward must show such places, -1 = neither asked.
bool SeamPlace(float ox, int row, int rounds)
{
	bool all = true;
	for(SeamKind k : {SeamKind::Foot, SeamKind::Ranged})
		for(int e = 1; e >= 0; --e)
		{
			const SeamRun side = e ? SeamFight(k, 20, false, 9, 10, true, ox, row) : SeamFight(k, 20, false, 10, 9, true, ox + 640, row);
			const SeamRun seam = e ? SeamFight(k, 10, true, 9, 0, true, ox, row) : SeamFight(k, 10, true, 0, 9, true, ox, row);
			std::string why;
			const bool eq = side.ok && seam.ok && seam.across == 1 && SeamSame(side, seam, why);
			char name[96];
			snprintf(name, sizeof(name), "%s %s, row %d, x from %.2f", SeamKindName(k), e ? "eastward" : "westward", row, -ox);
			printf("seam_place %s: %s%s\n", name, eq ? "the same" : "DIFFERS: ", why.c_str());
			const int digits = SeamShow(name, side, seam, e ? 640.0f : -640.0f);
			all = all && (e != rounds || digits > 0);
			all = all && eq;
		}
	EXPECT(all);
	return true;
}
bool CaseSeamPlace0() { return SeamPlace(0, 2, 0); }         // the place of the cases above
bool CaseSeamPlace1() { return SeamPlace(1792.0f, 3, -1); }   // a Tiny map's own origin
bool CaseSeamPlace2() { return SeamPlace(633.3f, 5, 1); }     // eastward the coarse side
bool CaseSeamPlace3() { return SeamPlace(25.7f, 1, 0); }

// Where nothing may change: a map that does not wrap (its period is above 0 all the same), its plots side by side and its two
// far edges; and a wrapping map's fight away from the seam. On and off bit for bit the same.
bool CaseSeamElsewhere()
{
	struct Where
	{
		const char* name;
		bool wrapX;
		int ca, cd;
	};
	const Where ws[] = {{"no wrap, side by side", false, 4, 5}, {"no wrap, the two edges", false, 9, 0}, {"wrap, away from the seam", true, 4, 5},
	                    {"wrap, away from the seam, westward", true, 5, 4}};
	bool all = true;
	for(const Where& w : ws)
		for(int k = 0; k < 5; ++k)
		{
			const SeamRun on = SeamFight((SeamKind)k, 10, w.wrapX, w.ca, w.cd, true), off = SeamFight((SeamKind)k, 10, w.wrapX, w.ca, w.cd, false);
			const bool same = SeamBits(on, off) && !on.rows.empty();
			if(!same || on.across || !on.fightFrames)
			{
				all = false;
				printf("seam_elsewhere: %s, %s: on and off %s, across %llu, fight %d frames; %s\n", w.name, SeamKindName((SeamKind)k),
				       same ? "the same" : "DIFFER", on.across, on.fightFrames, on.why.c_str());
			}
		}
	EXPECT(all);
	return true;
}

// Every fight above as one line with a digest of its picture (every place, root and heading of every frame): the same lines
// of a build of another commit are compared with these by render/evidence/0042/5978/digest5978.py (off = main byte for byte).
bool CaseSeamDigest()
{
	struct Where
	{
		const char* name;
		uint32_t cols;
		bool wrapX;
		int ca, cd;
		float ox;
	};
	const Where ws[] = {{"near-east", 20, false, 9, 10, 0},  {"near-west", 20, false, 10, 9, 640}, {"seam-east", 10, true, 9, 0, 0},
	                    {"seam-west", 10, true, 0, 9, 0},    {"nowrap-beside", 10, false, 4, 5, 0}, {"nowrap-edges", 10, false, 9, 0, 0},
	                    {"wrap-away-east", 10, true, 4, 5, 0}, {"wrap-away-west", 10, true, 5, 4, 0}};
	bool all = true;
	for(const Where& w : ws)
		for(int k = 0; k < 5; ++k)
			for(int on = 1; on >= 0; --on)
			{
				const SeamRun r = SeamFight((SeamKind)k, w.cols, w.wrapX, w.ca, w.cd, on != 0, w.ox);
				uint64_t h = 1469598103934665603ull;   // FNV-1a
				auto add = [&](const void* p, size_t n) {
					for(size_t i = 0; i < n; ++i)
						h = (h ^ ((const unsigned char*)p)[i]) * 1099511628211ull;
				};
				size_t figures = 0;
				for(const auto& row : r.rows)
					for(const auto& kv : row)
					{
						add(&kv.first, sizeof(kv.first));
						add(&kv.second, sizeof(kv.second));
						figures++;
					}
				printf("DIGEST %s %s %s frames %zu fight %d figures %zu %016llx\n", w.name, SeamKindName((SeamKind)k), on ? "on" : "off", r.rows.size(),
				       r.fightFrames, figures, (unsigned long long)h);
				all = all && figures > 0;
			}
	EXPECT(all);
	return true;
}
