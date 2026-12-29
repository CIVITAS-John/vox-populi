// test_units_seam.cpp - ticket 5978 (epic 0042): a route S fight across the east-west seam of a wrapping map, through the
// functions the server's fight player calls (server/src/units/srv_fight_seam.h) and the fight's core. Hand-written for this
// repository. SPDX-License-Identifier: GPL-3.0-or-later. Built and run by run_units_seam_test.py; no install, no device.
//
// Synthetic data only: an invented formation, members and clip times, a flat height field, a Tiny map's 56 x 36 plots.
// Every fight three times, in both ways over the seam (the attacker east-most on column 55, or west-most on column 0):
//   near: the defender given beside the attacker, as if the map went on;
//   seam: the defender on its own plot at the other edge, the places brought together by SeamBringInput (a city: SeamBringFight): must equal near;
//   off : the same without that call: must show the fault of 18.138 (its name is the kind's: the red proof of each kind).
// 5971: two kinds in which a side re-lays itself first (reform: the attacker, stood: the defender), turned by two facings: its aim
// and its pairing must not see the seam, and the formation here, a lattice, is full of points equally far out.
// -DSEAM_TEST_NO_FIX leaves the call out of `seam` too: every "seam equals near" check must then fail.
// The server's own use of these functions (AnimRunner's positions, the placement of a unit's root and of its walk home) is
// test_scene_units' seam_* cases.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <limits>
#include <map>
#include <set>
#include <sstream>
#include <string>
#include <vector>

#include "c5r/unitanim/motion.h"
#include "c5r/units/placement.h"
#include "units/srv_fight_seam.h"

using namespace c5r;
using namespace c5r::unitanim;

namespace {
int g_checks = 0, g_failed = 0;
void check(bool ok, const std::string& what)
{
	++g_checks;
	if(!ok)
	{
		++g_failed;
		printf("FAIL %s\n", what.c_str());
	}
}

const int kCols = 56, kRow = 10;
const char* kXml = "<?xml version=\"1.0\" encoding=\"utf-8\"?>\n<Formations>\n"
                   "  <Formation><Name>Line</Name><SpacingX>8</SpacingX><SpacingY>9</SpacingY><UnitRandomness>0</UnitRandomness>"
                   "<TotalWidth>4</TotalWidth><YOffsetCurved>0</YOffsetCurved><YOffsetInc>0</YOffsetInc></Formation>\n</Formations>\n";

heightfield::HeightGrid grid()
{
	heightfield::HeightGrid g;
	g.mapW = kCols;
	g.mapH = 40;
	g.samplesX = g.mapW * 64;
	g.samplesY = g.mapH * 64;
	g.ox = 1792.f;
	g.oy = 1108.48f;
	g.waterZ = 0;
	g.wrapX = true;
	const float m[16] = {64, 0, 0, 0, 32, 64, 0, 0, 0, 0, 1, 0, 32, 128, 0, 1};
	memcpy(g.hexToWorld, m, sizeof(m));
	g.h.assign((size_t)g.samplesX * g.samplesY, 1000);
	return g;
}

std::set<std::string> words(const char* s)
{
	std::set<std::string> w;
	std::istringstream in(s);
	std::string x;
	while(in >> x)
		w.insert(x);
	return w;
}

CombatUnitFigures unit(int32_t player, int32_t id, int n, bool rush, bool projectile)
{
	CombatMemberArt m;
	m.member = player ? "D" : "A";
	m.count = n;
	m.domain = "Land";
	m.rush = rush;
	m.victory = true;
	m.enable = words("Idle Attack RunCharge AttackCity Bombard Death BombardDefend Run Fortify CombatReady Walk AttackCharge ShortMove");
	CombatWeapon w;
	w.projectile = projectile;
	w.speed = projectile ? 2.f : 0.f;
	m.weapons.push_back(w);
	CombatUnitFigures u;
	u.player = player;
	u.id = id;
	u.members.push_back(m);
	for(int i = 0; i < n; ++i)
		u.standing.push_back((uint16_t)i);
	return u;
}

class Clips : public CombatClips
{
public:
	ActionTiming timing(int32_t, int32_t, const CombatMemberArt& m, int32_t code) override
	{
		static const std::map<int32_t, float> d = {{1100, 1.f}, {1140, 1.f}, {1160, 1.f}, {1180, 1.f}, {1200, 2.5f}, {1000, 1.f},
		                                           {1120, 1.f}, {1280, 1.f}, {1400, 1.f}, {1440, .5f}, {1450, 1.f}, {1600, 1.f},
		                                           {1800, 1.f}, {1500, 1.f}};
		ActionTiming a;
		auto it = d.find(code);
		if(it == d.end())
		{
			a.why = "not in the test";
			return a;
		}
		a.found = true;
		a.duration = it->second;
		if(code == 1100 || code == 1140 || code == 1160 || code == 1180)
		{
			a.hits.push_back(0.4889f);
			a.transfer = !m.weapons.empty() && m.weapons[0].projectile;
		}
		return a;
	}
};

struct Kind
{
	const char* name;
	int na, nd;
	bool rush, ranged, city;
	int fa, fd;
	int relay = 0;   // 5971: ReformBeforeCombat: 1 the attacker re-lays itself, 2 the defender; it stands two facings away
};
enum class Arm { Near, Seam, Off };
struct Out
{
	CombatResult r;
	CombatUnitFigures a, d;
	double firstHit = -1, longest = 0;
	bool ok = false;
};

Out fight(const Kind& k, bool east, Arm arm)
{
	static const heightfield::HeightGrid g = grid();
	Out o;
	units::FormationTable t;
	check(t.parse(kXml).ok(), "the formation table");
	const int ca = east ? kCols - 1 : 0, cd = east ? 0 : kCols - 1;
	o.a = unit(0, 1, k.na, k.rush, k.ranged);
	o.d = unit(63, 2, k.nd, false, false);
	if(k.relay)
		(k.relay == 1 ? o.a : o.d).members[0].motion.reform = k.relay;
	CombatInput in;
	in.seq = 9;
	in.kind = k.city ? kCombatKindCity : kCombatKindUnit;
	in.flags = kCombatVisualize | kCombatGameFlagsRead | (k.ranged ? kCombatRanged : kCombatDefenderRetaliates);
	in.attacker.owner = 0;
	in.attacker.unit = 1;
	in.attacker.final_damage = k.fa;
	in.defender.owner = 63;
	in.defender.final_damage = k.fd;
	if(k.city)
	{
		in.defender.city = 5;
		o.d = CombatUnitFigures();
	}
	else
		in.defender.unit = 2;
	units::PlacementInput pa, pd;
	pa.formation = pd.formation = "Line";
	pa.seed = pd.seed = 7;
	pa.zOffset.assign((size_t)k.na, 0.f);
	pd.zOffset.assign((size_t)k.nd, 0.f);
	pa.plotX = ca;
	pd.plotX = cd;
	pa.plotY = pd.plotY = kRow;
	pa.facing = ((east ? 1 : 4) + (k.relay == 1 ? 2 : 0)) % 6;
	pd.facing = ((east ? 4 : 1) + (k.relay == 2 ? 2 : 0)) % 6;
	float cx = 0, cy = 0;
	check(units::plotCentre(g, cd, kRow, cx, cy).ok(), "plotCentre");
	if(arm == Arm::Near)
		cx += (east ? 64.f : -64.f) * kCols;
	pd.hasRoot = true;
	pd.rootX = cx;
	pd.rootY = cy;
	check(combatPositions(t, g, pa, o.a).ok(), "the attacker's places");
	if(k.city)
	{
		o.d.has_centre = true;
		o.d.centre_x = cx;
		o.d.centre_y = cy;
	}
	else
	{
#ifndef SEAM_TEST_NO_FIX
		if(arm == Arm::Seam)
			check(srvunits::SeamBringInput(pd, g, o.a.centre_x) != 0, std::string(k.name) + ": the defender's root moves");
#endif
		check(combatPositions(t, g, pd, o.d).ok(), "the defender's places");
	}
	std::vector<CombatUnitFigures> none;
#ifndef SEAM_TEST_NO_FIX
	if(arm == Arm::Seam)
		check(srvunits::SeamBringFight(o.a, o.d, none, srvunits::SeamPeriod(g), g.wrapX) == (k.city ? 1 : 0), std::string(k.name) + ": only a city is left to move");
#endif
	Clips clips;
	CombatParams p;
	p.seed = 3;
	p.type2_phase2 = true;   // the server's default (5067)
	o.r = choreograph(in, o.a, o.d, clips, p);
	o.ok = o.r.status.ok();
	check(o.ok, std::string(k.name) + ": the core takes the fight: " + o.r.status.text);
	for(const FigureMove& m : o.r.moves)
		o.longest = (std::max)(o.longest, (double)std::hypot(m.x1 - m.x0, m.y1 - m.y0));
	if(!o.r.hits.empty())
		o.firstHit = o.r.hits[0].time;
	return o;
}

// The two fights are one: every hit, death and move at the same time and place.
bool same(const Out& a, const Out& b, std::string& why)
{
	char s[200];
	if(a.r.end != b.r.end || a.r.at_limit != b.r.at_limit || a.r.hits.size() != b.r.hits.size() || a.r.moves.size() != b.r.moves.size() ||
	   a.r.attacker.died != b.r.attacker.died || a.r.defender.died != b.r.defender.died)
	{
		snprintf(s, sizeof(s), "end %.2f / %.2f, hits %zu / %zu, moves %zu / %zu", a.r.end, b.r.end, a.r.hits.size(), b.r.hits.size(),
		         a.r.moves.size(), b.r.moves.size());
		why = s;
		return false;
	}
	for(size_t i = 0; i < a.r.hits.size(); ++i)
		if(a.r.hits[i].time != b.r.hits[i].time)
		{
			why = "a hit's time";
			return false;
		}
	for(size_t i = 0; i < a.r.moves.size(); ++i)
	{
		const FigureMove &m = a.r.moves[i], &n = b.r.moves[i];
		if(m.player != n.player || m.figure != n.figure || m.t0 != n.t0 || m.t1 != n.t1 || m.x0 != n.x0 || m.x1 != n.x1 || m.y0 != n.y0 ||
		   m.y1 != n.y1)
		{
			why = "a move";
			return false;
		}
	}
	return true;
}

bool sameBits(const std::vector<float>& a, const std::vector<float>& b)
{
	return a.size() == b.size() && (a.empty() || !memcmp(a.data(), b.data(), a.size() * sizeof(float)));
}

void testKinds()
{
	const Kind ks[] = {{"foot", 12, 12, false, false, false, 20, 35},  {"kill", 12, 12, false, false, false, 20, 100},
	                   {"riders", 5, 12, true, false, false, 20, 35},  {"ranged", 12, 12, false, true, false, 0, 35},
	                   {"city", 12, 0, false, false, true, 20, 35},    {"reform", 12, 12, false, false, false, 20, 35, 1},
	                   {"stood", 12, 12, false, false, false, 20, 35, 2}};
	for(const Kind& k : ks)
		for(int e = 0; e < 2; ++e)
		{
			const std::string n = std::string(k.name) + (e ? " eastward" : " westward");
			const Out a = fight(k, e != 0, Arm::Near), b = fight(k, e != 0, Arm::Seam), c = fight(k, e != 0, Arm::Off);
			std::string why;
			check(a.ok && !a.r.at_limit && !a.r.hits.empty(), n + ": the control near lands its hits and ends by itself");
			const bool eq = same(a, b, why);
			check(eq, n + ": seam equals near (" + why + ")");
			std::string off;
			if(k.relay)
			{
				int runs = 0;
				for(const FigureStep& s : a.r.steps)
					runs += s.state == FigState::Reform && s.player == (k.relay == 1 ? 0 : 63) ? 1 : 0;
				check(runs >= 10, n + ": the side runs to its re-laid slots (" + std::to_string(runs) + ")");
			}
			check(!same(a, c, off), n + ": without the fix the seam shows");
			if(!k.city && !k.ranged)
				check(c.r.at_limit && c.r.hits.empty() && c.longest > 3000, n + ": without the fix no hit, the limit, the long way round");
			printf("%-16s near: end %5.2f s, %2zu hits, first %5.2f s, longest move %6.1f | seam: %s | without the fix: end %5.2f s%s, %2zu hits, "
			       "first %5.2f s, longest move %6.1f\n",
			       n.c_str(), a.r.end, a.r.hits.size(), a.firstHit, a.longest, eq ? "the same" : "DIFFERS", c.r.end,
			       c.r.at_limit ? " (limit)" : "", c.r.hits.size(), c.firstHit, c.longest);
		}
}

void testFunctions()
{
	using srvunits::SeamShift;
	const float P = 3584.f, nan = std::numeric_limits<float>::quiet_NaN(), inf = std::numeric_limits<float>::infinity();
	check(srvunits::SeamPeriod(grid()) == P, "the period: 56 columns of 64");
	check(SeamShift(-1760, 1760, P, true) == P && SeamShift(1760, -1760, P, true) == -P, "both ways");
	check(SeamShift(-1760, 1760, 3583.f, true) == 3583.f, "the EXE's period (one less) as well");
	check(SeamShift(-1760, 1760, P, false) == 0, "no wrapX: a period above 0 moves nothing");
	check(SeamShift(-1760, 1760, 0, true) == 0 && SeamShift(-1760, 1760, -P, true) == 0 && SeamShift(-1760, 1760, nan, true) == 0 &&
	          SeamShift(-1760, 1760, inf, true) == 0,
	      "no usable period");
	check(SeamShift(nan, 0, P, true) == 0 && SeamShift(0, inf, P, true) == 0, "a place not finite");
	check(SeamShift(100, 164, P, true) == 0 && SeamShift(-800, 900, P, true) == 0, "less than half a map apart: nothing");
	check(SeamShift(-1760 - P, 1760, P, true) == 2 * P, "two periods");
	// a participant: its centre, figures and layout; nothing without a centre; bit for bit untouched where no shift is due
	CombatUnitFigures a, d;
	a.has_centre = d.has_centre = true;
	a.centre_x = 1760;
	d.centre_x = -1760;
	d.centre_y = 3;
	d.x = {-1761.5f, -1750.25f};
	d.y = {1, 2};
	d.layout_x = {-1761.5f, -1750.25f, -1740.125f};
	d.layout_y = {1, 2, 3};
	const CombatUnitFigures a0 = a, d0 = d;
	std::vector<CombatUnitFigures> others(3, d);
	others[1].centre_x = 1700;   // on the attacker's side already
	others[1].x = {1700.5f};
	others[2].has_centre = false;
	check(srvunits::SeamBringFight(a, d, others, P, false) == 0 && sameBits(d.x, d0.x) && sameBits(d.layout_x, d0.layout_x) &&
	          d.centre_x == d0.centre_x && sameBits(others[0].x, d0.x),
	      "a map that does not wrap, its period above 0: byte for byte untouched");
	check(srvunits::SeamBringFight(a, d, others, P, true) == 2, "the defender and one other move");
	check(d.centre_x == 1824 && d.centre_y == 3 && d.x[0] == -1761.5f + P && d.x[1] == -1750.25f + P && d.layout_x[2] == -1740.125f + P &&
	          sameBits(d.y, d0.y) && sameBits(d.layout_y, d0.layout_y),
	      "centre, figures and layout move together, y stays");
	check(others[0].centre_x == 1824 && others[1].centre_x == 1700 && others[1].x[0] == 1700.5f && sameBits(others[2].x, d0.x),
	      "the others each by their own centre");
	check(a.centre_x == a0.centre_x, "the attacker stays");
	// a placement input: by its root, by its plot when it has none, untouched on a map that does not wrap
	c5r::heightfield::HeightGrid g;
	g.mapW = 56;
	g.mapH = 36;
	g.samplesX = 56 * 64;
	g.samplesY = 36 * 64;
	g.ox = 1792;
	g.oy = 1000;
	const float m[16] = {64, 0, 0, 0, 32, 64, 0, 0, 0, 0, 1, 0, 32, 128, 0, 1};
	memcpy(g.hexToWorld, m, sizeof(m));
	g.h.assign((size_t)g.samplesX * g.samplesY, 1000);
	c5r::units::PlacementInput in;
	in.hasRoot = true;
	in.rootX = -1757.3f;
	in.rootY = 40;
	g.wrapX = false;
	check(srvunits::SeamBringInput(in, g, 1760) == 0 && in.rootX == -1757.3f, "an input on a map that does not wrap stays");
	g.wrapX = true;
	check(srvunits::SeamBringInput(in, g, 1760) == P && in.rootX == -1757.3f + P && in.rootY == 40, "an input moves by its root");
	in = c5r::units::PlacementInput();
	in.plotX = 0;
	in.plotY = 10;
	float px = 0, py = 0;
	check(c5r::units::plotCentre(g, 0, 10, px, py).ok() && srvunits::SeamBringInput(in, g, px + P - 64) == P && in.hasRoot && in.rootX == px + P && in.rootY == py,
	      "an input without a root moves by its plot's centre");
	check(srvunits::SeamBringInput(in, g, px + P - 64) == 0, "an input beside the attacker stays");
	d = d0;
	a.has_centre = false;
	others.clear();
	check(srvunits::SeamBringFight(a, d, others, P, true) == 0 && sameBits(d.x, d0.x), "an attacker without a centre: nothing moves");
}
}  // namespace

int main()
{
	testFunctions();
	testKinds();
	printf("test_units_seam: %d passed, %d failed\n", g_checks - g_failed, g_failed);
	return g_failed ? 1 : 0;
}
