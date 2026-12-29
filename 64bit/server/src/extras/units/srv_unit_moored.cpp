// srv_unit_moored.cpp - ShipsMoored (epic 0455, issue 4984). See srv_unit_moored.h.
// Written 2026-11-20 for this repository. SPDX-License-Identifier: GPL-3.0-or-later
#include "srv_unit_moored.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <iterator>
#include <map>

#include "c5r/heightfield/heightfield.h"
#include "c5r/units/placement.h"
#include "c5r/units/unit_scene.h"
#include "srv_unit_garrison.h"   // GarrisonInnerRadius: the hex's inner radius of a height field

namespace srvextras {

namespace cu = c5r::units;
using srvunits::UnitExtraUnit;
using srvunits::UnitExtrasFrame;
using srvunits::UnitOverride;

namespace {
const float kPi = 3.14159265358979323846f;
const float kDeg = 0.017453292519943295f;
}  // namespace

bool IsLiveShip(const SrvFeed::UnitRecord& r)
{
	return r.domain == kDomainSea && (r.flags & (cu::kFlagDead | cu::kFlagDelayedDeath)) == 0;
}

float MooredFacing(MooredLook look, float a)
{
	switch(look)
	{
	case MooredLook::AlongShore: return a + 0.5f * kPi;   // along the shore
	case MooredLook::OutToSea: return a;                  // the bow out along the side
	default: return a + kPi;                              // the bow back to the city (a, d)
	}
}

bool MooredLookOfValue(int value, MooredLook& look)
{
	switch(value)
	{
	case 1: look = MooredLook::BowToLand; return true;        // D381 (was look (d) by D250): bow to land, the art scale
	case 2: look = MooredLook::AlongShore; return true;       // D250: look (b)
	default: return false;
	}
}

const char* MooredLookName(MooredLook look)
{
	switch(look)
	{
	case MooredLook::BowToLand: return "look (a) BowToLand";
	case MooredLook::AlongShore: return "look (b) AlongShore";
	case MooredLook::OutToSea: return "look (c) OutToSea";
	case MooredLook::BowToLandSmall: return "look (d) BowToLandSmall";
	}
	return "look (?)";
}

float MooredGapShare(MooredLook look) { return look == MooredLook::AlongShore ? kMooredLengthGap : kMooredBeamGap; }

float MooredScale(MooredLook look) { return look == MooredLook::BowToLandSmall ? kMooredSmallScale : 1.0f; }

bool MooredFootOnWater(const c5r::heightfield::HeightGrid& g, float x, float y, float hullRad, float inner, float s)
{
	const float hx = std::cos(hullRad), hy = std::sin(hullRad);
	const float l = kMooredHalfLength * inner * s, b = kMooredHalfBeam * inner * s;
	const float pts[5][2] = {{0, 0}, {l * hx, l * hy}, {-l * hx, -l * hy}, {-b * hy, b * hx}, {b * hy, -b * hx}};
	for(const auto& p : pts)
		if(cu::heightAtWorld(g, x + p[0], y + p[1]) > g.waterZ)
			return false;
	return true;
}

bool MooredHullsClear(const MooredSlot& a, const MooredSlot& b, float inner)
{
	// separating axes: the hulls' own directions (yaw = facing + 90 degrees) and the normals to them
	const MooredSlot* s[2] = {&a, &b};
	const float need = kMooredHullGap * inner;
	for(int i = 0; i < 4; ++i)
	{
		const float ang = s[i / 2]->yaw + (i % 2 ? 0.5f * kPi : 0.0f);
		const float ax = std::cos(ang), ay = std::sin(ang);
		float reach = 0;
		for(const MooredSlot* q : s)
		{
			const float hx = std::sin(q->yaw), hy = -std::cos(q->yaw);   // the hull's direction
			reach += q->scale * inner *
			         (kMooredHalfLength * std::fabs(hx * ax + hy * ay) + kMooredHalfBeam * std::fabs(hx * ay - hy * ax));
		}
		if(std::fabs((b.x - a.x) * ax + (b.y - a.y) * ay) - reach >= need)
			return true;
	}
	return false;
}

namespace {

// Ticket 5565: is the tile centred at (x, y) water; and is a water tile a one-tile lake (six land neighbours)
bool TileIsWater(const c5r::heightfield::HeightGrid& g, float x, float y) { return cu::heightAtWorld(g, x, y) <= g.waterZ; }
bool LoneLake(const c5r::heightfield::HeightGrid& g, float x, float y, float inner)
{
	for(int k = 0; k < kMooredPlaces; ++k)
		if(TileIsWater(g, x + 2 * inner * std::cos(kMooredEdgeDeg[k] * kDeg), y + 2 * inner * std::sin(kMooredEdgeDeg[k] * kDeg)))
			return false;
	return true;
}

struct Place
{
	int index = 0;      // into kMooredSeamDeg or kMooredEdgeDeg
	int rank = -1;      // 0 water on both sides (look b: towards water), 1 water on one side, 2 only a one-tile lake; -1 none
	float into = 0;     // the side of the water tile across the seam (+1: 90 degrees left of its direction), 0: both or an edge
};

Place PlaceOf(const c5r::heightfield::HeightGrid& g, float cx, float cy, float inner, MooredLook look, int index)
{
	Place p;
	p.index = index;
	const bool edge = look == MooredLook::AlongShore;
	const float deg = edge ? kMooredEdgeDeg[index] : kMooredSeamDeg[index];
	bool water[2], lake = false;
	for(int i = 0; i < 2; ++i)
	{
		const float a = (deg + (edge ? 0.0f : i ? -30.0f : 30.0f)) * kDeg;
		const float x = cx + 2 * inner * std::cos(a), y = cy + 2 * inner * std::sin(a);
		water[i] = TileIsWater(g, x, y);
		lake = lake || (water[i] && LoneLake(g, x, y, inner));
	}
	if(!water[0] && !water[1])
		return p;
	p.rank = lake ? 2 : water[0] && water[1] ? 0 : 1;
	p.into = water[0] == water[1] ? 0.0f : water[0] ? 1.0f : -1.0f;
	return p;
}

bool ClearOf(const MooredSlot& s, const std::vector<MooredSlot>& others, float inner)
{
	for(const MooredSlot& o : others)
		if(o.side >= 0 && !MooredHullsClear(s, o, inner))
			return false;
	return true;
}

// The best spot of one place. cost: how far the hull lies from the line (looks a, c, d: the shift across the seam) or from
// the city (look b: the distance), which is what brings it nearer to the next tile's boat; the smallest is taken.
bool FitPlace(const c5r::heightfield::HeightGrid& g, float cx, float cy, float inner, MooredLook look, const Place& p,
              const std::vector<MooredSlot>& others, MooredSlot& out, int& cost)
{
	const bool edge = look == MooredLook::AlongShore;
	const float a = (edge ? kMooredEdgeDeg[p.index] : kMooredSeamDeg[p.index]) * kDeg;
	const bool south = !edge && p.index == 0;   // exactly (no cos(-90 deg) rounding in x)
	const float ux = south ? 0.0f : std::cos(a), uy = south ? -1.0f : std::sin(a);
	const float facing = MooredFacing(look, a), s = MooredScale(look);
	const int near10 = p.into != 0 ? 2 : 0, far10 = p.into != 0 ? 5 : 3;              // the shifts, tenths of inner
	const int nearest = 6, farthest = edge ? kMooredEdgeFar10 : kMooredSeamFar10;     // the distances, tenths of inner
	static_assert(kMooredShift10 == 3 && kMooredInsetNear10 == 2 && kMooredInsetFar10 == 5, "the header's shares");
	bool found = false;
	for(int d = nearest; d <= farthest; ++d)
		for(int i = near10; i <= far10; ++i)
			for(float side : {1.0f, -1.0f})
			{
				const int c = edge ? d * 10 + i : i * 100 + d;
				if((found && c >= cost) || (p.into != 0 && side != p.into) || (i == 0 && side < 0))
					continue;
				const float shift = side * 0.1f * (float)i;
				MooredSlot m;
				m.share = 0.1f * (float)d;
				m.x = cx + inner * (m.share * ux - shift * uy);
				m.y = cy + inner * (m.share * uy + shift * ux);
				m.yaw = facing + 0.5f * kPi;   // the seam's yaw for a unit facing the world angle `facing`
				m.scale = s;
				m.side = p.index;
				if(!MooredFootOnWater(g, m.x, m.y, facing, inner, s) || !ClearOf(m, others, inner))
					continue;
				out = m;
				cost = c;
				found = true;
			}
	return found;
}

}  // namespace

bool PlanMooredShip(const c5r::heightfield::HeightGrid& g, float cx, float cy, float inner, MooredLook look,
                    const std::vector<MooredSlot>& others, size_t own, MooredSlot& out)
{
	out = MooredSlot();
	if(!(inner > 0) || !std::isfinite(cx) || !std::isfinite(cy))
		return false;
	Place places[kMooredPlaces];
	for(int k = 0; k < kMooredPlaces; ++k)
	{
		places[k] = PlaceOf(g, cx, cy, inner, look, k);
		for(size_t i = 0; i < own && i < others.size(); ++i)
			if(others[i].side == k)
				places[k].rank = -1;   // taken
	}
	// the places with sea water: the smallest cost, first the seams between two water tiles, then the order of the list; a
	// one-tile lake only when there is no other
	for(bool lake : {false, true})
	{
		int best = 0;
		for(int rank = lake ? 2 : 0; rank <= (lake ? 2 : 1); ++rank)
			for(const Place& p : places)
			{
				MooredSlot s;
				int cost = 0;
				if(p.rank != rank || !FitPlace(g, cx, cy, inner, look, p, others, s, cost))
					continue;
				cost /= look == MooredLook::AlongShore ? 10 : 100;   // the shift (the distance) alone
				if(out.side >= 0 && cost >= best)
					continue;
				out = s;
				best = cost;
			}
		if(out.side >= 0)
			return true;
	}
	// the search: the water spot nearest to the city's centre, whatever tile it is on; first clear of every ship, else one
	// gap from the roots of this port's (the rule before ticket 5565: the hulls may touch, but the ship is seen)
	const float s = MooredScale(look), gap = MooredGapShare(look) * inner * s;
	const int steps = (int)std::floor((kMooredFarShare - kMooredNearShare) / kMooredStepShare + 0.5f);
	const int offsets = 2 * (int)(own + 1);
	auto apart = [&](const MooredSlot& c) {
		for(size_t i = 0; i < own && i < others.size(); ++i)
			if(others[i].side >= 0 && std::hypot(others[i].x - c.x, others[i].y - c.y) < 0.999f * gap)
				return false;
		return true;
	};
	float best = 0;
	for(int pass = 0; pass < 2 && out.side < 0; ++pass)
		for(int t = 0; t <= steps; ++t)
			for(int k = 0; k < kMooredSides; ++k)
				for(int m = 0; m <= offsets; ++m)
				{
					const float a = kMooredSideDeg[k] * kDeg;
					const float ux = k == 0 ? 0.0f : std::cos(a), uy = k == 0 ? -1.0f : std::sin(a);
					const float o = (float)((m + 1) / 2) * (m % 2 ? 1.0f : -1.0f) * gap;
					MooredSlot c;
					c.share = kMooredNearShare + (float)t * kMooredStepShare;
					const float away = std::hypot(c.share * inner, o);
					if(out.side >= 0 && away >= best - 1e-3f * inner)
						continue;
					c.x = cx + c.share * inner * ux - o * uy;
					c.y = cy + c.share * inner * uy + o * ux;
					const float facing = MooredFacing(look, a);
					c.yaw = facing + 0.5f * kPi;
					c.scale = s;
					c.side = kMooredPlaces + k;
					if(!MooredFootOnWater(g, c.x, c.y, facing, inner, s) || !(pass ? apart(c) : ClearOf(c, others, inner)))
						continue;
					out = c;
					best = away;
				}
	return out.side >= 0;
}

bool PlanMooredRow(const c5r::heightfield::HeightGrid& g, float cx, float cy, float inner, int n, MooredLook look,
                   std::vector<MooredSlot>& out)
{
	out.clear();
	int placed = 0;
	for(int j = 0; j < n; ++j)
	{
		MooredSlot s;
		placed += PlanMooredShip(g, cx, cy, inner, look, out, out.size(), s) ? 1 : 0;
		out.push_back(s);
	}
	std::vector<MooredSlot> row;
	if(placed < n && MooredRowSearch(g, cx, cy, inner, n, look, row) &&
	   std::count_if(row.begin(), row.end(), [](const MooredSlot& s) { return s.side >= 0; }) > placed)
	{
		out.swap(row);
		return true;
	}
	if(!placed)
		out.clear();
	return placed > 0;
}

bool MooredRowSearch(const c5r::heightfield::HeightGrid& g, float cx, float cy, float inner, int n, MooredLook look,
                     std::vector<MooredSlot>& out)
{
	out.clear();
	if(n <= 0 || !(inner > 0) || !std::isfinite(cx) || !std::isfinite(cy))
		return false;
	const float s = MooredScale(look);
	const float gap = MooredGapShare(look) * inner * s;
	const int steps = (int)std::floor((kMooredFarShare - kMooredNearShare) / kMooredStepShare + 0.5f);
	// the nearest distance first, then the sides in their order: the first fit is the nearest, the earlier side on a tie
	for(int t = 0; t <= steps; ++t)
	{
		const float share = kMooredNearShare + (float)t * kMooredStepShare;
		const float d = share * inner;
		for(int k = 0; k < kMooredSides; ++k)
		{
			const float a = kMooredSideDeg[k] * kDeg;
			// south exactly (no cos(-90 deg) rounding in x), as the garrison's edge looks
			const float ux = k == 0 ? 0.0f : std::cos(a), uy = k == 0 ? -1.0f : std::sin(a);
			const float tx = -uy, ty = ux;   // along the shore (the side's direction turned by +90 degrees)
			const float facing = MooredFacing(look, a);
			bool all = true;
			for(int j = 0; j < n && all; ++j)
			{
				const float o = ((float)j - 0.5f * (float)(n - 1)) * gap;
				all = MooredFootOnWater(g, cx + d * ux + o * tx, cy + d * uy + o * ty, facing, inner, s);
			}
			if(!all)
				continue;
			out.resize((size_t)n);
			for(int j = 0; j < n; ++j)
			{
				const float o = ((float)j - 0.5f * (float)(n - 1)) * gap;
				MooredSlot& m = out[(size_t)j];
				m.x = cx + d * ux + o * tx;
				m.y = cy + d * uy + o * ty;
				m.yaw = facing + 0.5f * kPi;   // the seam's yaw for a unit facing the world angle `facing`
				m.scale = s;
				m.side = kMooredPlaces + k;
				m.share = share;
			}
			return true;
		}
	}
	if(n == 1)
		return false;
	// no water side holds the whole row (a narrow bay, a big ship's look): each ship on its own, in key order, at the
	// nearest water spot along the shore (offsets 0, +gap, -gap, +2 gap, ...) at least one gap from every ship placed
	// before it; a ship with no such spot stays unplaced (side -1)
	out.assign((size_t)n, MooredSlot());
	bool any = false;
	for(int j = 0; j < n; ++j)
	{
		bool found = false;
		for(int t = 0; t <= steps && !found; ++t)
		{
			const float share = kMooredNearShare + (float)t * kMooredStepShare;
			const float d = share * inner;
			for(int k = 0; k < kMooredSides && !found; ++k)
			{
				const float a = kMooredSideDeg[k] * kDeg;
				const float ux = k == 0 ? 0.0f : std::cos(a), uy = k == 0 ? -1.0f : std::sin(a);
				const float tx = -uy, ty = ux;
				const float facing = MooredFacing(look, a);
				for(int m = 0; m <= 2 * n && !found; ++m)
				{
					const float o = (float)((m + 1) / 2) * (m % 2 ? 1.0f : -1.0f) * gap;
					const float x = cx + d * ux + o * tx, y = cy + d * uy + o * ty;
					bool clear = true;
					for(int q = 0; q < j && clear; ++q)
						if(out[(size_t)q].side >= 0)
							clear = std::hypot(out[(size_t)q].x - x, out[(size_t)q].y - y) >= 0.999f * gap;
					if(!clear || !MooredFootOnWater(g, x, y, facing, inner, s))
						continue;
					MooredSlot& sl = out[(size_t)j];
					sl.x = x;
					sl.y = y;
					sl.yaw = facing + 0.5f * kPi;
					sl.scale = s;
					sl.side = kMooredPlaces + k;
					sl.share = share;
					found = any = true;
				}
			}
		}
	}
	if(!any)
		out.clear();
	return any;
}

MooredChoice ChooseMoored(const UnitExtraUnit& u, bool port, bool walking, const MooredSlot* slot)
{
	MooredChoice c;
	if(!u.rec || !port || !IsLiveShip(*u.rec))
		return c;
	if(u.heldInFight)
	{
		c.kind = MooredChoice::Held;
		return c;
	}
	if(!slot)
	{
		// no water spot: left as stock has it (a hidden ship stays hidden: shown at the plot centre it would stand on land)
		c.kind = MooredChoice::NoWaterSide;
		return c;
	}
	c.show = u.hiding;
	if(walking)
	{
		c.kind = MooredChoice::Walking;
		return c;
	}
	c.kind = MooredChoice::Placed;
	c.root = true;
	c.slot = *slot;
	return c;
}

float MooredFadeWeight(float d, float inner)
{
	if(!std::isfinite(d) || !std::isfinite(inner) || !(inner > 0) || d < 0)
		return 0.0f;
	const float w = 1.0f - d / (kMooredFadeShare * inner);
	return w < kMooredFadeMin ? 0.0f : w >= 1 ? 1.0f : w;
}

namespace {

int64_t KeyOf(int32_t owner, int32_t id) { return ((int64_t)owner << 32) | (uint32_t)id; }

// Ticket 5247: where a ship was last moored (its port plot's centre and its slot), kept across frames for its walk out
struct Mooring
{
	int32_t px = -1, py = -1;
	float cx = 0, cy = 0;
	MooredSlot slot;
	uint64_t frame = 0;   // the frame (MooredCounts::frames) it was last used in; older than the frame before: dropped
};

// Ticket 5565: the place a ship was given in its port, kept from the frame its record enters the plot until it leaves
struct Berth
{
	float cx = 0, cy = 0;   // the port plot's centre
	MooredSlot slot;
	uint64_t frame = 0;     // the last planned frame it was used in; older than this one: dropped
};

// One live ship on a port plot this frame (the frame's plan, sorted by key as the scene's table is)
struct PortShip
{
	int64_t key = 0;
	int32_t plot = -1, px = -1, py = -1;
	float cx = 0, cy = 0;     // its plot's centre
	bool placed = false;      // it has a place on water
	MooredSlot slot;
};

class ShipsMoored : public UnitExtra
{
public:
	ShipsMoored(Vp64Opt::Id id, MooredLook look, bool fixedLook) : m_id(id), m_look(look), m_fixedLook(fixedLook) {}

	const char* name() const override { return "ShipsMoored"; }
	Vp64Opt::Id id() const override { return m_id; }
	Vp64Opt::ExtraState state(const Vp64Opt::Options& o) const override { return Vp64Opt::Extra(o, m_id); }

	bool configure(const Vp64Opt::Options& o, std::string& why) override
	{
		// the row it is made with must be its own (a maker given another id is a programming error, said once)
		if(m_id >= Vp64Opt::kCount || strcmp(Vp64Opt::Definition(m_id).key, name()) != 0)
		{
			why = "its option row is not ShipsMoored";
			return false;
		}
		// D250: the value in force is the look (read once; the module calls configure only while the extra is on)
		const int v = Vp64Opt::Extra(o, m_id).value;
		if(!m_fixedLook && !MooredLookOfValue(v, m_look))
		{
			why = "ShipsMoored = " + std::to_string(v) + " names no look";
			return false;
		}
		m_berths.clear();   // the look may have changed (live options): every place is given anew
		m_note = std::string(MooredLookName(m_look)) +
		         (m_fixedLook ? " (fixed by the maker)" : " (ShipsMoored = " + std::to_string(v) + ")");
		return true;
	}

	bool takeNote(std::string& line) override
	{
		if(m_note.empty())
			return false;
		line.swap(m_note);
		m_note.clear();
		return true;
	}

	MooredLook look() const { return m_look; }

	bool beginFrame(const UnitExtrasFrame& f, std::string& why) override
	{
		m_grid = f.grid;
		m_ships.clear();
		if(!f.units)
		{
			// E6: an input missing (the scene always passes its table; a scene without it is not the one this extra reads)
			m_grid = nullptr;
			why = "the scene gives no unit table";
			return false;
		}
		if(!m_grid)
			return true;   // no height field this frame: the scene draws no unit either; nothing to do
		m_c.frames++;
		// ticket 5247: a mooring not used in the frame before belongs to a ship gone from the table (or no longer drawn)
		for(auto it = m_moored.begin(); it != m_moored.end();)
			it = it->second.frame + 1 < m_c.frames ? m_moored.erase(it) : std::next(it);
		// E6: a field that gives no plot centres is an input missing: off for the session (the module's one line)
		if(!GarrisonInnerRadius(*m_grid, m_inner, why))
		{
			m_grid = nullptr;
			return false;
		}
		plan(*f.units, f.width, f.height);
		return true;
	}

	bool unit(const UnitExtraUnit& u, UnitOverride& io, std::string& why) override
	{
		(void)why;
		if(!m_grid || !u.rec || u.rec->domain != kDomainSea)
			return true;
		const int64_t key = KeyOf(u.rec->owner, u.rec->id);
		const PortShip* p = find(key);
		if(!p || p->plot != u.rec->plot)
		{
			// not a live ship on a port plot this frame; ticket 5247: one that was moored and is walking out
			leaving(u, key, io);
			return true;
		}
		m_c.ships++;
		const MooredChoice c = ChooseMoored(u, true, walking(u, *p), p->placed ? &p->slot : nullptr);
		switch(c.kind)
		{
		case MooredChoice::Held: m_c.held++; m_moored.erase(key); return true;
		case MooredChoice::Walking: m_c.walking++; break;
		case MooredChoice::NoWaterSide: m_c.noWaterSide++; m_moored.erase(key); break;
		case MooredChoice::Placed: m_c.placed++; break;
		default: return true;
		}
		if(c.show)
		{
			io.show = true;
			m_c.shown++;
		}
		if(c.root)
		{
			io.root = true;
			io.rootX = c.slot.x;
			io.rootY = c.slot.y;
			io.heading = true;
			io.yaw = c.slot.yaw;
			if(c.slot.scale != 1.0f)
				io.scale = c.slot.scale;
			Mooring& m = m_moored[key];
			m.px = p->px;
			m.py = p->py;
			m.cx = p->cx;
			m.cy = p->cy;
			m.slot = c.slot;
			m.frame = m_c.frames;
		}
		else if(c.kind == MooredChoice::Walking && p->placed)
		{
			// ticket 5247: walking in (or a walk that starts here): towards this port's slot, plus what is left of a walk out
			// of another port it was moored at
			float sx, sy;
			if(!sceneRootOf(u, sx, sy))
				return true;
			float ox = 0, oy = 0, ds = 0;
			addFade(sx, sy, p->cx, p->cy, p->slot, ox, oy, ds);
			auto it = m_moored.find(key);
			if(it != m_moored.end() && (it->second.px != p->px || it->second.py != p->py))
			{
				if(addFade(sx, sy, it->second.cx, it->second.cy, it->second.slot, ox, oy, ds) > 0)
					it->second.frame = m_c.frames;
				else
					m_moored.erase(it);
			}
			if(ox != 0 || oy != 0 || ds != 0)
				applyFade(sx, sy, ox, oy, ds, io);
		}
		return true;
	}

	MooredCounts m_c;

private:
	// The frame's ports: every live ship on a plot whose centre is land, sorted by key. Ticket 5565: a ship keeps the place it
	// was given while its record stays on the plot and the place is on water; then the ships without one get theirs in key
	// order, clear of every ship near by (a port next door included)
	void plan(const std::vector<SrvFeed::UnitRecord>& units, uint32_t w, uint32_t h)
	{
		if(!w || !h)
			return;
		for(const SrvFeed::UnitRecord& r : units)
		{
			if(!IsLiveShip(r) || r.plot < 0 || (uint32_t)r.plot >= w * h)
				continue;
			PortShip s;
			s.key = KeyOf(r.owner, r.id);
			s.plot = r.plot;
			s.px = r.plot % (int32_t)w;
			s.py = r.plot / (int32_t)w;
			if(!cu::plotCentre(*m_grid, s.px, s.py, s.cx, s.cy).ok())
				continue;
			if(!(cu::heightAtWorld(*m_grid, s.cx, s.cy) > m_grid->waterZ))
				continue;   // a ship at sea (its plot's centre is water): not a port
			m_ships.push_back(s);
		}
		if(m_ships.empty())
		{
			m_berths.clear();
			return;
		}
		// the scene's table is sorted by (owner, id); keep the plan sorted by key for the lookup in unit()
		std::sort(m_ships.begin(), m_ships.end(), [](const PortShip& a, const PortShip& b) { return a.key < b.key; });
		m_order.resize(m_ships.size());
		for(size_t i = 0; i < m_order.size(); ++i)
			m_order[i] = i;
		std::stable_sort(m_order.begin(), m_order.end(),
		                 [this](size_t a, size_t b) { return m_ships[a].plot < m_ships[b].plot; });
		for(PortShip& s : m_ships)
		{
			auto it = m_berths.find(s.key);
			if(it == m_berths.end() || it->second.cx != s.cx || it->second.cy != s.cy ||
			   !MooredFootOnWater(*m_grid, it->second.slot.x, it->second.slot.y, it->second.slot.yaw - 0.5f * kPi, m_inner,
			                      it->second.slot.scale))
				continue;
			s.placed = true;
			s.slot = it->second.slot;
			it->second.frame = m_c.frames;
		}
		for(size_t i = 0; i < m_order.size();)
		{
			size_t j = i;
			while(j < m_order.size() && m_ships[m_order[j]].plot == m_ships[m_order[i]].plot)
				++j;
			m_c.ports++;
			if(j - i > 1)
				m_c.rows++;
			planPort(i, j);
			i = j;
		}
		for(auto it = m_berths.begin(); it != m_berths.end();)
			it = it->second.frame != m_c.frames ? m_berths.erase(it) : std::next(it);
	}

	// The ships m_order[i..j) of one port plot: a place for each that has none
	void planPort(size_t i, size_t j)
	{
		size_t have = 0;
		for(size_t k = i; k < j; ++k)
			have += m_ships[m_order[k]].placed ? 1 : 0;
		if(have == j - i)
			return;
		const PortShip& port = m_ships[m_order[i]];
		m_near.clear();
		for(size_t k = i; k < j; ++k)
			if(m_ships[m_order[k]].placed)
				m_near.push_back(m_ships[m_order[k]].slot);
		size_t own = m_near.size();
		for(const PortShip& s : m_ships)   // the ships of the ports next door: two hulls out of reach are farther apart
			if(s.placed && s.plot != port.plot && std::hypot(s.cx - port.cx, s.cy - port.cy) < 6 * m_inner)
				m_near.push_back(s.slot);
		for(size_t k = i; k < j; ++k)
		{
			PortShip& s = m_ships[m_order[k]];
			MooredSlot slot;
			if(s.placed || !PlanMooredShip(*m_grid, s.cx, s.cy, m_inner, m_look, m_near, own, slot))
				continue;
			give(s, slot);
			m_near.insert(m_near.begin() + (std::ptrdiff_t)own, slot);
			own++;
		}
		// a ship is left over: the rule before ticket 5565 for the whole port, if it holds more ships (then all may move)
		if(own < j - i && MooredRowSearch(*m_grid, port.cx, port.cy, m_inner, (int)(j - i), m_look, m_row) &&
		   (size_t)std::count_if(m_row.begin(), m_row.end(), [](const MooredSlot& s) { return s.side >= 0; }) > own)
			for(size_t k = i; k < j; ++k)
			{
				PortShip& s = m_ships[m_order[k]];
				s.placed = false;
				if(m_row[k - i].side >= 0)
					give(s, m_row[k - i]);
				else
					m_berths.erase(s.key);
			}
	}

	void give(PortShip& s, const MooredSlot& slot)
	{
		s.placed = true;
		s.slot = slot;
		Berth& b = m_berths[s.key];
		b.cx = s.cx;
		b.cy = s.cy;
		b.slot = slot;
		b.frame = m_c.frames;
		m_c.planned++;
	}

	// Ticket 5247: where the scene draws the unit this frame: its root, else its scene plot's centre
	bool sceneRootOf(const UnitExtraUnit& u, float& x, float& y) const
	{
		if(u.hasRoot)
		{
			x = u.rootX;
			y = u.rootY;
			return std::isfinite(x) && std::isfinite(y);
		}
		return u.plotX >= 0 && u.plotY >= 0 && cu::plotCentre(*m_grid, u.plotX, u.plotY, x, y).ok();
	}

	// Adds w x (the slot - the port's centre) to (ox, oy) and w x (the slot's scale - 1) to ds for a scene root at (sx, sy);
	// returns w
	float addFade(float sx, float sy, float cx, float cy, const MooredSlot& s, float& ox, float& oy, float& ds) const
	{
		const float w = MooredFadeWeight(std::hypot(sx - cx, sy - cy), m_inner);
		if(w > 0)
		{
			ox += w * (s.x - cx);
			oy += w * (s.y - cy);
			ds += w * (s.scale - 1.0f);
		}
		return w;
	}

	void applyFade(float sx, float sy, float ox, float oy, float ds, UnitOverride& io)
	{
		io.root = true;
		io.rootX = sx + ox;
		io.rootY = sy + oy;
		const float s = 1.0f + ds;
		if(s != 1.0f && s > 0)
			io.scale = s;
		m_c.faded++;
	}

	// Ticket 5247: a ship that was moored and whose record has left its port (the DLL moves the record to the next plot when
	// the walk starts): drawn from its slot towards the scene's walk while its scene root is within kMooredFadeShare inner
	// radii of the port's centre; the mooring dropped after that, on a fight hold, or once it is no live ship
	void leaving(const UnitExtraUnit& u, int64_t key, UnitOverride& io)
	{
		auto it = m_moored.find(key);
		if(it == m_moored.end())
			return;
		float sx, sy;
		if(!IsLiveShip(*u.rec) || u.heldInFight || !sceneRootOf(u, sx, sy))
		{
			m_moored.erase(it);
			return;
		}
		const Mooring& m = it->second;
		float ox = 0, oy = 0, ds = 0;
		if(!(addFade(sx, sy, m.cx, m.cy, m.slot, ox, oy, ds) > 0))
		{
			m_moored.erase(it);
			return;
		}
		it->second.frame = m_c.frames;
		if(u.hiding)
		{
			io.show = true;   // shown while moored: it stays shown on its way out (the seam's refusals still apply)
			m_c.shown++;
		}
		applyFade(sx, sy, ox, oy, ds, io);
		// waiting at its port for the walk's first position (the scene holds it at the plot it left): the moored heading
		if(!u.hasRoot && u.plotX == m.px && u.plotY == m.py)
		{
			io.heading = true;
			io.yaw = m.slot.yaw;
		}
		m_c.left++;
	}

	const PortShip* find(int64_t key) const
	{
		auto it = std::lower_bound(m_ships.begin(), m_ships.end(), key,
		                           [](const PortShip& s, int64_t k) { return s.key < k; });
		return it != m_ships.end() && it->key == key ? &*it : nullptr;
	}

	// lead-0042 #7810: the scene draws it at the plot it left (a walk without a position yet), or its scene root is off
	// its plot centre
	bool walking(const UnitExtraUnit& u, const PortShip& p) const
	{
		if(u.plotX != p.px || u.plotY != p.py)
			return true;
		if(!u.hasRoot)
			return false;
		const float dx = u.rootX - p.cx, dy = u.rootY - p.cy;
		return std::sqrt(dx * dx + dy * dy) > kMooredWalkShare * m_inner;
	}

	Vp64Opt::Id m_id;
	MooredLook m_look;
	bool m_fixedLook;                 // true: the maker's look, whatever the value (tests, the scratch switch)
	std::string m_note;               // the look line, logged once after the first frame (takeNote)
	const c5r::heightfield::HeightGrid* m_grid = nullptr;
	float m_inner = 0;                // the hex's inner radius of this frame's field
	std::vector<PortShip> m_ships;    // this frame's port ships (capacity kept across frames)
	std::vector<size_t> m_order;      // m_ships by plot, then key
	std::vector<MooredSlot> m_row;    // one port's row (MooredRowSearch)
	std::vector<MooredSlot> m_near;   // the ships a new one keeps clear of: its port's, then the ports' next door
	std::map<int64_t, Berth> m_berths;     // ticket 5565: each port ship's place, by key
	std::map<int64_t, Mooring> m_moored;   // ticket 5247: each ship's last mooring, by key (for its walk out)
};

}  // namespace

std::unique_ptr<UnitExtra> MakeShipsMoored(Vp64Opt::Id id)
{
	return std::unique_ptr<UnitExtra>(new ShipsMoored(id, MooredLook::BowToLand, false));   // the look: configure's
}

std::unique_ptr<UnitExtra> MakeShipsMoored(Vp64Opt::Id id, MooredLook look)
{
	return std::unique_ptr<UnitExtra>(new ShipsMoored(id, look, true));
}

bool MooredLookOf(const UnitExtra& x, MooredLook& out)
{
	const ShipsMoored* p = dynamic_cast<const ShipsMoored*>(&x);
	if(!p)
		return false;
	out = p->look();
	return true;
}

bool MooredCountsOf(const UnitExtra& x, MooredCounts& out)
{
	const ShipsMoored* p = dynamic_cast<const ShipsMoored*>(&x);
	if(!p)
		return false;
	out = p->m_c;
	return true;
}

}  // namespace srvextras
