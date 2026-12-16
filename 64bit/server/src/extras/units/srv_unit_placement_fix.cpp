// srv_unit_placement_fix.cpp - FixUnitPlacement (epic 0455, issue 4982). See srv_unit_placement_fix.h.
// Written 2026-11-20 for this repository. SPDX-License-Identifier: GPL-3.0-or-later
#include "srv_unit_placement_fix.h"

#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <unordered_map>
#include <vector>

#include "c5r/heightfield/heightfield.h"
#include "../../render/srv_height_generation.h"   // ticket 5531 (relative: every builder of this file finds it)
#include "c5r/units/placement.h"
#include "c5r/units/unit_scene.h"

namespace srvextras {

namespace cu = c5r::units;
namespace hf = c5r::heightfield;
using srvunits::UnitExtraUnit;
using srvunits::UnitExtrasFrame;
using srvunits::UnitOverride;

float SurfaceAt(const hf::HeightGrid& g, float x, float y)
{
	const float fc = (x + g.ox) / g.sx, fr = (y + g.oy) / g.sy;
	if(!(std::fabs(fc) < 1e9f) || !(std::fabs(fr) < 1e9f))
		return 0.0f;
	const float c0f = std::floor(fc), r0f = std::floor(fr);
	const int c0 = (int)c0f, r0 = (int)r0f;
	const float tx = fc - c0f, ty = fr - r0f;
	const float h00 = hf::heightAtSample(g, c0, r0), h10 = hf::heightAtSample(g, c0 + 1, r0);
	const float h01 = hf::heightAtSample(g, c0, r0 + 1), h11 = hf::heightAtSample(g, c0 + 1, r0 + 1);
	return (h00 * (1 - tx) + h10 * tx) * (1 - ty) + (h01 * (1 - tx) + h11 * tx) * ty;
}

float MeanSlope(const hf::HeightGrid& g, float x, float y, float radius, float step, int* underWater)
{
	if(underWater)
		*underWater = 0;
	if(!(step > 0) || !(radius >= 0))
		return 0.0f;
	const int n = (int)std::floor(radius / step + 1e-4f);
	double sum = 0;
	int count = 0;
	for(int a = -n; a <= n; ++a)
		for(int b = -n; b <= n; ++b)
		{
			const float ox = a * step, oy = b * step;
			if(std::sqrt(ox * ox + oy * oy) > radius + 1e-4f)
				continue;
			const float px = x + ox, py = y + oy;
			const float gx = SurfaceAt(g, px + 0.5f, py) - SurfaceAt(g, px - 0.5f, py);
			const float gy = SurfaceAt(g, px, py + 0.5f) - SurfaceAt(g, px, py - 0.5f);
			sum += std::sqrt(gx * gx + gy * gy);
			++count;
			if(underWater && SurfaceAt(g, px, py) < g.waterZ)
				++*underWater;
		}
	return count ? (float)(sum / count) : 0.0f;
}

FlatGround FindFlatGround(const hf::HeightGrid& g, float cx, float cy)
{
	// The candidates and their cost points share one kFlatStep lattice around the centre: each point's slope and water
	// test once (a lattice of (2 (nc + np) + 1)^2 points instead of a MeanSlope per candidate); the same sums as MeanSlope.
	const int nc = (int)std::floor(kFlatSearch / kFlatStep + 1e-4f), np = (int)std::floor(kFlatRadius / kFlatStep + 1e-4f);
	const int half = nc + np, side = 2 * half + 1;
	std::vector<float> slope((size_t)side * side);
	std::vector<unsigned char> wet((size_t)side * side);
	for(int j = -half; j <= half; ++j)
		for(int i = -half; i <= half; ++i)
		{
			const float px = cx + i * kFlatStep, py = cy + j * kFlatStep;
			const float gx = SurfaceAt(g, px + 0.5f, py) - SurfaceAt(g, px - 0.5f, py);
			const float gy = SurfaceAt(g, px, py + 0.5f) - SurfaceAt(g, px, py - 0.5f);
			const size_t k = (size_t)(j + half) * side + (size_t)(i + half);
			slope[k] = std::sqrt(gx * gx + gy * gy);
			wet[k] = SurfaceAt(g, px, py) < g.waterZ;
		}
	auto cost = [&](int ix, int iy, int& water) {
		double sum = 0;
		int count = 0;
		water = 0;
		for(int a = -np; a <= np; ++a)
			for(int b = -np; b <= np; ++b)
			{
				const float ox = a * kFlatStep, oy = b * kFlatStep;
				if(std::sqrt(ox * ox + oy * oy) > kFlatRadius + 1e-4f)
					continue;
				const size_t k = (size_t)(iy + b + half) * side + (size_t)(ix + a + half);
				sum += slope[k];
				water += wet[k];
				++count;
			}
		return count ? (float)(sum / count) : 0.0f;
	};
	FlatGround f;
	int waterCentre = 0;
	f.slopeCentre = cost(0, 0, waterCentre);
	f.slopePick = f.slopeCentre;
	// the best candidate by the slope in hundredths, then by the distance from the centre (the scoring's order, 4982.4)
	long bestKey = std::lround(f.slopeCentre * 100.0f);
	float bestDist = 0, bestDx = 0, bestDy = 0, bestSlope = f.slopeCentre;
	for(int iy = -nc; iy <= nc; ++iy)
		for(int ix = -nc; ix <= nc; ++ix)
		{
			const float dx = ix * kFlatStep, dy = iy * kFlatStep, dist = std::sqrt(dx * dx + dy * dy);
			if(dist > kFlatSearch + 1e-4f || dist == 0)
				continue;
			int water = 0;
			const float s = cost(ix, iy, water);
			f.candidates++;
			if(water > waterCentre)
				continue;   // never onto more water than the centre stands by
			const long key = std::lround(s * 100.0f);
			if(key < bestKey || (key == bestKey && dist < bestDist))
			{
				bestKey = key;
				bestDist = dist;
				bestDx = dx;
				bestDy = dy;
				bestSlope = s;
			}
		}
	const float gain = f.slopeCentre - bestSlope;
	if(bestDist > 0 && gain >= kFlatMinGain && gain >= kFlatMinShare * f.slopeCentre)
	{
		f.move = true;
		f.dx = bestDx;
		f.dy = bestDy;
		f.slopePick = bestSlope;
	}
	return f;
}

PlacementChoice ChoosePlacement(const UnitExtraUnit& u, const UnitOverride& io, bool plotOk, bool walking)
{
	PlacementChoice c;
	if(!u.rec || u.rec->domain != kPlacementDomainLand)
		return c;
	if(u.rec->flags & cu::kFlagEmbarked)
		c.kind = PlacementChoice::Embarked;
	else if(u.rec->flags & (cu::kFlagDead | cu::kFlagDelayedDeath))
		c.kind = PlacementChoice::Dead;
	else if(!u.listed && !io.show)
		c.kind = PlacementChoice::NotDrawn;
	else if(u.heldInFight)
		c.kind = PlacementChoice::Held;
	else if(io.root)
		c.kind = PlacementChoice::Rooted;
	else if(!plotOk)
		c.kind = PlacementChoice::NoPlot;
	else if(walking)
		c.kind = PlacementChoice::Walking;
	else
		c.kind = PlacementChoice::Candidate;
	return c;
}

bool PlacementWalking(const UnitExtraUnit& u, int32_t recX, int32_t recY, bool centreOk, float cx, float cy, float inner)
{
	if(u.plotX != recX || u.plotY != recY)
		return true;   // drawn at the plot it left (a walk without a position yet)
	if(!u.hasRoot)
		return false;  // at the plot centre
	if(!centreOk || !(inner > 0))
		return true;
	const float dx = u.rootX - cx, dy = u.rootY - cy;
	return std::sqrt(dx * dx + dy * dy) > kPlacementWalkShare * inner;
}

float SettleShare(double nowMs, double restSinceMs)
{
	if(restSinceMs < 0)
		return 1.0f;
	const double t = (nowMs - restSinceMs) / kSettleMs;
	if(!(t > 0))
		return 0.0f;
	if(t >= 1)
		return 1.0f;
	return (float)(t * t * (3 - 2 * t));   // smoothstep: no jolt at either end
}

float FootRadiusFor(const FlatGround& fg)
{
	return (fg.move || fg.slopeCentre >= kFootRoughSlope) ? kFootRadius : 0.0f;
}

namespace {

bool InnerRadius(const hf::HeightGrid& g, float& inner, std::string& why)
{
	inner = 0;
	float x0 = 0, y0 = 0, x1 = 0, y1 = 0;
	const c5r::Status a = cu::plotCentre(g, 0, 0, x0, y0);
	if(!a.ok())
	{
		why = "the height field gives no plot centre: " + a.str();
		return false;
	}
	const c5r::Status b = cu::plotCentre(g, 1, 0, x1, y1);
	if(!b.ok())
	{
		why = "the height field gives no second plot centre: " + b.str();
		return false;
	}
	const float d = std::sqrt((x1 - x0) * (x1 - x0) + (y1 - y0) * (y1 - y0));
	if(!std::isfinite(d) || d <= 0)
	{
		why = "the height field's plot centres (0, 0) and (1, 0) coincide";
		return false;
	}
	inner = 0.5f * d;
	return true;
}

int64_t KeyOf(int32_t owner, int32_t id) { return ((int64_t)owner << 32) | (uint32_t)id; }

// A sparse checksum of the samples a plot's pick reads (every third sample of the square around its centre).
uint32_t GroundSignature(const hf::HeightGrid& g, float cx, float cy)
{
	const float reach = kFlatSearch + kFlatRadius + 1.0f;
	uint32_t h = 2166136261u;
	for(float y = cy - reach; y <= cy + reach; y += 3.0f)
		for(float x = cx - reach; x <= cx + reach; x += 3.0f)
		{
			const float fc = (x + g.ox) / g.sx, fr = (y + g.oy) / g.sy;
			const float v = hf::heightAtSample(g, (int)std::floor(fc), (int)std::floor(fr));
			uint32_t bits;
			memcpy(&bits, &v, sizeof(bits));
			h = (h ^ bits) * 16777619u;
		}
	return h;
}

// Ticket 5531: the extra's own clock on the timed frames (a lap adds the nanoseconds since its start to acc on scope exit)
typedef std::chrono::steady_clock LapClock;
struct Lap
{
	bool on;
	uint64_t& acc;
	LapClock::time_point t0;
	Lap(bool on_, uint64_t& acc_) : on(on_), acc(acc_)
	{
		if(on)
			t0 = LapClock::now();
	}
	~Lap()
	{
		if(on)
			acc += (uint64_t)std::chrono::duration_cast<std::chrono::nanoseconds>(LapClock::now() - t0).count();
	}
};

class FixUnitPlacement : public UnitExtra
{
public:
	explicit FixUnitPlacement(Vp64Opt::Id id) : m_id(id) {}

	const char* name() const override { return "FixUnitPlacement"; }
	Vp64Opt::Id id() const override { return m_id; }
	Vp64Opt::ExtraState state(const Vp64Opt::Options& o) const override { return Vp64Opt::Extra(o, m_id); }

	bool configure(const Vp64Opt::Options& o, std::string& why) override
	{
		(void)o;
		if(m_id >= Vp64Opt::kCount || strcmp(Vp64Opt::Definition(m_id).key, name()) != 0)
		{
			why = "its option row is not FixUnitPlacement";
			return false;
		}
		return true;
	}

	bool beginFrame(const UnitExtrasFrame& f, std::string& why) override
	{
		m_settling = false;
		m_grid = nullptr;
		if(!f.units)
		{
			why = "the scene gives no unit table";   // E6
			return false;
		}
		if(!f.grid)
			return true;   // no height field this frame: the scene draws no unit either
		const uint16_t* buf = f.grid->h.empty() ? nullptr : f.grid->h.data();
		if(f.grid != m_lastGrid || f.grid->samplesX != m_lastSamplesX || f.grid->samplesY != m_lastSamplesY || buf != m_lastBuf ||
		   f.width != m_width || f.height != m_height)
		{
			// another field (another object, size or sample buffer: a load moves a new field in) or another plot grid:
			// every centre and every pick again (ticket 5531: the buffer and the plot grid added to 4982's object and size)
			m_lastGrid = f.grid;
			m_lastSamplesX = f.grid->samplesX;
			m_lastSamplesY = f.grid->samplesY;
			m_lastBuf = buf;
			m_width = f.width;
			m_height = f.height;
			m_geoGen++;
			m_hGen++;
			m_plots.assign((size_t)m_width * m_height, PlotPick());
			m_cachedPlots = 0;
			m_lastWrites = srvrender::HeightWriteGeneration();
			if(!InnerRadius(*f.grid, m_inner, why))
			{
				m_lastGrid = nullptr;
				return false;   // E6: a field that gives no plot centres
			}
		}
		else
		{
			// ticket 5531: the server wrote heights in place (liveterrain::ApplyWindow): each plot's pick is checked against
			// its ground signature once, at its next use (between writes the heights cannot change, so this is 4982's
			// per-frame check without the frames in which nothing was written)
			const uint64_t writes = srvrender::HeightWriteGeneration();
			if(writes != m_lastWrites)
			{
				m_lastWrites = writes;
				m_hGen++;
			}
		}
		m_grid = f.grid;
		m_now = f.tMs;
		m_frame++;
		m_c.frames++;
		m_timed = m_frame % kPlacementTimedEvery == 0;   // ticket 5531
		if(m_timed)
			m_c.timedFrames++;
		if(m_frame % kSweepEvery == 0)
		{
			// ticket 5531: the rest state of units not offered in the last frame is dropped here only to bound the table;
			// unit() already treats such an entry as never seen (4982's rule: a unit not offered for a frame is forgotten)
			Lap lap(m_timed, m_c.nsBegin);
			for(auto it = m_units.begin(); it != m_units.end();)
			{
				if(it->second.seen + 1 < m_frame)
					it = m_units.erase(it);
				else
					++it;
			}
		}
		m_c.cachedPlots = m_cachedPlots;
		noteSecond();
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

	bool unit(const UnitExtraUnit& u, UnitOverride& io, std::string& why) override
	{
		(void)why;
		Lap lap(m_timed && m_grid, m_c.nsUnit);   // ticket 5531
		if(!m_grid || !u.rec || u.rec->domain != kPlacementDomainLand)
			return true;
		m_c.land++;
		const SrvFeed::UnitRecord& r = *u.rec;
		const bool plotOk = m_width && m_height && r.plot >= 0 && (uint32_t)r.plot < m_width * m_height;
		const int32_t rx = plotOk ? r.plot % (int32_t)m_width : -1, ry = plotOk ? r.plot / (int32_t)m_width : -1;
		// ticket 5531: the unit's entry holds its rest state and its cache (plot centre, pick); one hash lookup a unit-frame
		UnitState& st = m_units[KeyOf(r.owner, r.id)];
		if(st.seen != 0 && st.seen + 1 < m_frame)
		{
			const UnitCache keep = st.cache;   // not offered last frame: forgotten (4982), its cache stays (keyed by its inputs)
			st = UnitState();
			st.cache = keep;
		}
		UnitCache& k = st.cache;
		float cx = 0, cy = 0;
		bool centreOk = false, walking = false;
		if(plotOk)
		{
			if(k.plot != r.plot || k.geoGen != m_geoGen)
			{
				k.plot = r.plot;
				k.geoGen = m_geoGen;
				k.hGen = 0;   // the pick follows the plot
				k.centreOk = cu::plotCentre(*m_grid, rx, ry, k.cx, k.cy).ok();
				m_c.centres++;
			}
			centreOk = k.centreOk;
			cx = k.cx;
			cy = k.cy;
			walking = PlacementWalking(u, rx, ry, centreOk, cx, cy, m_inner);
		}
		const PlacementChoice c = ChoosePlacement(u, io, plotOk && centreOk, walking);
		const bool firstSeen = st.seen == 0;
		st.seen = m_frame;
		const bool atRest = c.kind == PlacementChoice::Candidate;
		if(atRest && !st.atRest)
			st.restSince = firstSeen ? -1.0 : m_now;   // arrived now (eases in) or at rest when first seen (at once)
		st.atRest = atRest;
		switch(c.kind)
		{
		case PlacementChoice::Embarked: m_c.embarked++; return true;
		case PlacementChoice::Dead: m_c.dead++; return true;
		case PlacementChoice::NotDrawn: m_c.notDrawn++; return true;
		case PlacementChoice::Held: m_c.held++; return true;
		case PlacementChoice::Rooted: m_c.rooted++; return true;
		case PlacementChoice::NoPlot: m_c.noPlot++; return true;
		case PlacementChoice::Walking: m_c.walking++; return true;
		case PlacementChoice::Candidate: break;
		default: return true;
		}
		if(k.hGen != m_hGen)
		{
			k.fg = pick(r.plot, cx, cy);   // ticket 5531: the unit's own copy, taken again on a change of plot or ground
			k.hGen = m_hGen;
		}
		else
			m_c.unitHits++;
		const FlatGround& fg = k.fg;
		const float foot = FootRadiusFor(fg);
		if(!fg.move && foot <= 0)
		{
			m_c.flat++;
			return true;
		}
		const float share = SettleShare(m_now, st.restSince);
		if(share < 1.0f)
		{
			m_settling = true;
			m_c.settling++;
		}
		if(foot > 0)
		{
			io.footRadius = foot * share;   // part B (placement.cpp footBase) grows in with the move
			m_c.feet++;
		}
		if(!fg.move)
		{
			m_c.flat++;
			return true;
		}
		const float bx = u.hasRoot ? u.rootX : cx, by = u.hasRoot ? u.rootY : cy;
		io.root = true;
		io.rootX = bx + fg.dx * share;
		io.rootY = by + fg.dy * share;
		m_c.moved++;
		return true;
	}

	bool animating() const override { return m_settling; }

	PlacementCounts m_c;

private:
	struct PlotPick
	{
		bool have = false;        // picked once on this field
		uint32_t sig = 0;         // the ground signature the pick was made or last confirmed on
		uint64_t hGen = 0;        // ticket 5531: the height generation it was made or last confirmed on
		FlatGround fg;
	};
	// Ticket 5531: one unit's cache: its plot centre (for its plot on this field's geometry) and its pick (for that plot on
	// this height generation). The answer depends on nothing else: FindFlatGround reads the heights around the centre,
	// FootRadiusFor reads the pick (the unit's art and formation are not inputs; 0042's placement places the figures).
	struct UnitCache
	{
		int32_t plot = -1;
		uint64_t geoGen = 0, hGen = 0;   // 0: never (the generations start at 1)
		bool centreOk = false;
		float cx = 0, cy = 0;
		FlatGround fg;
	};
	struct UnitState
	{
		uint64_t seen = 0;        // the extra's frame count when last offered (0: never)
		bool atRest = false;
		double restSince = -1;    // the frame clock when rest began; -1: at rest when first seen
		UnitCache cache;          // ticket 5531
	};
	static const uint64_t kSweepEvery = 64;   // ticket 5531: frames between two sweeps of the rest table (memory only)

	// The pick for a plot on the current height generation: per plot, made once on a field and confirmed by its ground
	// signature once after each in-place write (4982's cache; ticket 5531: no signature in a frame without a write)
	const FlatGround& pick(int32_t plot, float cx, float cy)
	{
		PlotPick& p = m_plots[(size_t)plot];   // plot < width * height: checked by unit()
		if(p.have && p.hGen == m_hGen)
			return p.fg;   // made or confirmed on these heights (another unit of the plot, or a unit that changed plot)
		uint32_t sig;
		{
			Lap lap(m_timed, m_c.nsSig);   // ticket 5531
			sig = GroundSignature(*m_grid, cx, cy);
			m_c.sigs++;
		}
		if(p.have && p.sig == sig)
		{
			p.hGen = m_hGen;
			return p.fg;
		}
		if(!p.have)
			m_cachedPlots++;
		p.have = true;
		p.sig = sig;
		p.hGen = m_hGen;
		{
			Lap lap(m_timed, m_c.nsPick);   // ticket 5531
			p.fg = FindFlatGround(*m_grid, cx, cy);
		}
		m_c.picks++;
		m_c.cachedPlots = m_cachedPlots;
		return p.fg;
	}

	// Ticket 5531: one `place 1s:` note a second of frame clock, the counts as deltas over that second and the timed frames'
	// mean microseconds (a clock that goes back starts the second again)
	void noteSecond()
	{
		if(!m_noteSet || m_now < m_noteMs)
		{
			m_noteSet = true;
			m_noteMs = m_now;
			m_noteBase = m_c;
			return;
		}
		if(m_now - m_noteMs < 1000.0)
			return;
		const PlacementCounts& a = m_noteBase;
		const PlacementCounts& b = m_c;
		const uint64_t tf = b.timedFrames - a.timedFrames;
		const double per = tf ? 1.0 / (1000.0 * (double)tf) : 0.0;   // ns summed -> us per timed frame
		char line[400];
		snprintf(line, sizeof(line),
		         "place 1s: frames=%llu walked=%llu cand=%llu moved=%llu feet=%llu sigs=%llu picks=%llu centres=%llu unit_hits=%llu "
		         "plots=%zu units=%zu timed=%llu us_begin=%.1f us_unit=%.1f us_sig=%.1f us_pick=%.1f",
		         (unsigned long long)(b.frames - a.frames), (unsigned long long)(b.land - a.land),
		         (unsigned long long)((b.moved + b.flat) - (a.moved + a.flat)), (unsigned long long)(b.moved - a.moved),
		         (unsigned long long)(b.feet - a.feet), (unsigned long long)(b.sigs - a.sigs), (unsigned long long)(b.picks - a.picks),
		         (unsigned long long)(b.centres - a.centres), (unsigned long long)(b.unitHits - a.unitHits), m_cachedPlots,
		         m_units.size(), (unsigned long long)tf, (double)(b.nsBegin - a.nsBegin) * per,
		         (double)(b.nsUnit - a.nsUnit) * per, (double)(b.nsSig - a.nsSig) * per, (double)(b.nsPick - a.nsPick) * per);
		m_note = line;
		m_noteMs = m_now;
		m_noteBase = m_c;
	}

	Vp64Opt::Id m_id;
	const hf::HeightGrid* m_grid = nullptr;
	const hf::HeightGrid* m_lastGrid = nullptr;
	uint32_t m_lastSamplesX = 0, m_lastSamplesY = 0;
	uint32_t m_width = 0, m_height = 0;
	float m_inner = 0;
	double m_now = 0;
	uint64_t m_frame = 0;
	bool m_settling = false;
	bool m_timed = false;            // ticket 5531: this frame runs the extra's clock
	bool m_noteSet = false;          // ticket 5531: the `place 1s:` note's second
	double m_noteMs = 0;
	PlacementCounts m_noteBase;
	std::string m_note;
	const uint16_t* m_lastBuf = nullptr;   // ticket 5531: the field's sample buffer (a load moves a new one in)
	uint64_t m_geoGen = 0;                 // ticket 5531: bumped on another field or plot grid (centres and picks again)
	uint64_t m_hGen = 0;                   // ticket 5531: bumped with m_geoGen and on an in-place height write
	uint64_t m_lastWrites = 0;             // ticket 5531: srvrender::HeightWriteGeneration() as last seen
	size_t m_cachedPlots = 0;
	std::vector<PlotPick> m_plots;                    // ticket 5531: by plot index (was a map)
	std::unordered_map<int64_t, UnitState> m_units;   // ticket 5531: by unit key (was a map swept every frame)
};

}  // namespace

std::unique_ptr<UnitExtra> MakeFixUnitPlacement(Vp64Opt::Id id)
{
	return std::unique_ptr<UnitExtra>(new FixUnitPlacement(id));
}

bool PlacementCountsOf(const UnitExtra& x, PlacementCounts& out)
{
	const FixUnitPlacement* p = dynamic_cast<const FixUnitPlacement*>(&x);
	if(!p)
		return false;
	out = p->m_c;
	return true;
}

}  // namespace srvextras
