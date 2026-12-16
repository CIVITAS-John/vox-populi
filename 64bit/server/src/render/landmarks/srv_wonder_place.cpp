// srv_wonder_place.cpp - [Extras] WonderPlacement (ticket 5512). See srv_wonder_place.h. Written 2026-12-12 for this
// repository (GPL-3.0-or-later); research/05-graphics-composition/wonder-placement.md section 7.
#include "srv_wonder_place.h"

#include <cmath>

namespace srvwonders {

namespace {
// The row of the plot whose centre's world y is nearest wy (any integer, may be off the map).
int RowNear(float wy, uint32_t h) { return (int)std::floor((wy / kRowScale + 32.0f * (float)h) / kPlotPitch + 0.5f); }
// The column in row y whose centre's world x is nearest wx (any integer, may be off the map).
int ColNear(float wx, int y, uint32_t w)
{
	return (int)std::floor((wx - 32.0f - 32.0f * (float)(y & 1) + 32.0f * (float)w) / kPlotPitch + 0.5f);
}
// x into 0..w-1 when the map wraps; false when it lies off a map that does not wrap.
bool WrapCol(int& x, uint32_t w, bool wrapX)
{
	if(x >= 0 && (uint32_t)x < w)
		return true;
	if(!wrapX || !w)
		return false;
	const int n = (int)w;
	x = ((x % n) + n) % n;
	return true;
}
bool IsCityPlot(const World& w, int32_t plot)
{
	for(const City& c : w.cities)
		if(c.y * (int32_t)w.width + c.x == plot)
			return true;
	return false;
}
}  // namespace

bool CornerPlots(int x, int y, int ring, int k, uint32_t w, uint32_t h, bool wrapX, int32_t out[3])
{
	out[0] = out[1] = out[2] = -1;
	if(ring < 1 || ring > 2 || k < 0 || k >= kCorners || !w || !h)
		return false;
	float vx, vy;
	CornerPoint(x, y, ring, k, w, h, vx, vy);
	// the three plot centres at R from the corner point (the next ones lie at 2R): searched unwrapped, then wrapped
	int found = 0;
	int gx[3] = {0, 0, 0}, gy[3] = {0, 0, 0};
	const int r0 = RowNear(vy, h);
	for(int yy = r0 - 2; yy <= r0 + 2; ++yy)
	{
		const int c0 = ColNear(vx, yy, w);
		for(int xx = c0 - 2; xx <= c0 + 2; ++xx)
		{
			float px, py;
			PlotCentre(xx, yy, w, h, px, py);
			const float d = std::hypot(px - vx, py - vy);
			if(d > kCornerR * 1.25f)
				continue;
			if(found == 3)
				return false;   // never: a corner has three tiles
			gx[found] = xx;
			gy[found] = yy;
			++found;
		}
	}
	if(found != 3)
		return false;
	for(int i = 0; i < 3; ++i)
	{
		if(gy[i] < 0 || (uint32_t)gy[i] >= h || !WrapCol(gx[i], w, wrapX))
			return false;
		out[i] = gy[i] * (int32_t)w + gx[i];
	}
	// ascending
	for(int i = 0; i < 2; ++i)
		for(int j = i + 1; j < 3; ++j)
			if(out[j] < out[i])
			{
				const int32_t t = out[i];
				out[i] = out[j];
				out[j] = t;
			}
	return true;
}

MatchResult Match(const World& w, int ring, float ox, float oy)
{
	MatchResult m;
	if(ring < 1 || ring > 2 || !w.width || !w.height)
		return m;
	const float period = kPlotPitch * (float)w.width;
	int bestCity = -1, bestCorner = -1;
	float bestD = 1e30f;
	for(size_t i = 0; i < w.cities.size(); ++i)
	{
		const City& c = w.cities[i];
		bool hit = false;
		for(int k = 0; k < kCorners; ++k)
		{
			float px, py;
			CornerPoint(c.x, c.y, ring, k, w.width, w.height, px, py);
			float dx = ox - px;
			if(w.wrapX)
				dx -= period * std::floor(dx / period + 0.5f);
			const float d = std::hypot(dx, oy - py);
			if(d <= kMatchTol)
			{
				hit = true;
				if(d < bestD)
				{
					bestD = d;
					bestCity = (int)i;
					bestCorner = k;
				}
			}
		}
		if(hit)
			m.candidates++;
	}
	if(m.candidates == 1)
	{
		m.city = bestCity;
		m.corner = bestCorner;
	}
	return m;
}

const char* WhyName(int why)
{
	switch(why)
	{
	case kWhyStockOnLand: return "kept (the stock corner is on land)";
	case kWhyMoved: return "moved";
	case kWhyNoLandCorner: return "kept (no free land corner of its class)";
	default: return "?";
	}
}

bool CellFit(const World& w, int32_t plot)
{
	if(!w.ready() || plot < 0 || (size_t)plot >= w.cells.size())
		return false;
	const Cell& c = w.cells[(size_t)plot];
	if(c.plotType != 1 && c.plotType != 2)
		return false;   // water (3), mountain (0), unknown
	if(c.flags & 8)
		return false;   // a natural wonder
	return !IsCityPlot(w, plot);
}

int ChooseCorner(const World& w, int ci, int ring, int stock, const std::set<int>& taken, const std::set<int>& wooded, int* why)
{
	if(why)
		*why = kWhyNoLandCorner;
	if(ci < 0 || (size_t)ci >= w.cities.size() || !w.ready() || stock < 0 || stock >= kCorners)
		return stock;
	const City& c = w.cities[(size_t)ci];
	const int32_t own = c.y * (int32_t)w.width + c.x;
	struct Score
	{
		bool fit = false;
		int owned = 0, woods = 0;
	} s[kCorners];
	for(int k = 0; k < kCorners; ++k)
	{
		int32_t p[3];
		if(!CornerPlots(c.x, c.y, ring, k, w.width, w.height, w.wrapX, p))
			continue;
		bool fit = true;
		for(int i = 0; i < 3 && fit; ++i)
		{
			if(p[i] == own)
				continue;   // ring 1: the city's own plot is under every corner (always land)
			fit = CellFit(w, p[i]);
		}
		if(!fit)
			continue;
		s[k].fit = true;
		for(int i = 0; i < 3; ++i)
		{
			const Cell& cell = w.cells[(size_t)p[i]];
			if(c.owner >= 0 && cell.owner == c.owner)
				s[k].owned++;
			if(cell.feature >= 0 && wooded.count(cell.feature))
				s[k].woods++;
		}
	}
	if(s[stock].fit)
	{
		if(why)
			*why = kWhyStockOnLand;
		return stock;
	}
	int best = -1, bestDist = 0;
	for(int k = 0; k < kCorners; ++k)
	{
		if(k == stock || !s[k].fit || taken.count(k))
			continue;
		const int d0 = k > stock ? k - stock : stock - k;
		const int dist = d0 < kCorners - d0 ? d0 : kCorners - d0;
		bool better = best < 0;
		if(!better)
		{
			const Score& a = s[k];
			const Score& b = s[best];
			if(a.owned != b.owned)
				better = a.owned > b.owned;
			else if(a.woods != b.woods)
				better = a.woods < b.woods;
			else
				better = dist < bestDist;   // equal distance: the lower index (k ascends), which stays
		}
		if(better)
		{
			best = k;
			bestDist = dist;
		}
	}
	if(best < 0)
		return stock;
	if(why)
		*why = kWhyMoved;
	return best;
}

void Placer::checkLoad()
{
	if(!m_w)
		return;
	if(!m_haveLoad || m_w->loadSeq != m_loadSeq)
	{
		m_haveLoad = true;
		m_loadSeq = m_w->loadSeq;
		m_dec.clear();
		m_seenStock.clear();
	}
}

void Placer::setWorld(const World* w)
{
	m_w = w;
	checkLoad();
}

void Placer::resetSession()
{
	m_dec.clear();
	m_seenStock.clear();
	m_haveLoad = false;
}

bool Placer::locate(int displayPosition, const float rows[16], Key& k, int& city, int& ring)
{
	ring = RingOfClass(displayPosition);
	city = -1;
	if(!ring || !m_w || !m_w->ready())
		return false;
	if(!std::isfinite(rows[12]) || !std::isfinite(rows[13]) || !std::isfinite(rows[14]))
		return false;
	const MatchResult m = Match(*m_w, ring, rows[12], rows[13]);
	if(m.city < 0)
		return false;
	city = m.city;
	const City& c = m_w->cities[(size_t)m.city];
	k.x = c.x;
	k.y = c.y;
	k.ring = ring;
	k.stock = m.corner;
	return true;
}

void Placer::note(int displayPosition, const float rows[16])
{
	checkLoad();
	Key k;
	int city = -1, ring = 0;
	if(locate(displayPosition, rows, k, city, ring))
		m_seenStock.insert(k);
}

PlaceResult Placer::place(int displayPosition, float rows[16])
{
	PlaceResult r;
	r.ring = RingOfClass(displayPosition);
	if(!r.ring)
		return r;   // a class that never moves: not counted
	m_c.seen++;
	if(!m_w || !m_w->ready())
	{
		m_c.notReady++;
		return r;
	}
	checkLoad();
	Key key;
	int city = -1, ring = 0;
	if(!locate(displayPosition, rows, key, city, ring))
	{
		const MatchResult m = Match(*m_w, r.ring, rows[12], rows[13]);
		if(m.candidates > 1)
			m_c.ambiguous++;
		else
			m_c.noCity++;
		return r;
	}
	r.city = city;
	r.stock = key.stock;
	auto it = m_dec.find(key);
	if(it == m_dec.end())
	{
		m_seenStock.insert(key);
		std::set<int> taken;
		for(const auto& d : m_dec)
			if(d.first.x == key.x && d.first.y == key.y && d.first.ring == key.ring)
				taken.insert(d.second.corner);
		// the corners where the EXE keeps another wonder of this city and ring (its stock corner on land)
		const City& c = m_w->cities[(size_t)city];
		const int32_t own = c.y * (int32_t)m_w->width + c.x;
		for(const Key& s : m_seenStock)
		{
			if(s.x != key.x || s.y != key.y || s.ring != key.ring || s.stock == key.stock || m_dec.count(s))
				continue;
			int32_t p[3];
			if(!CornerPlots(s.x, s.y, s.ring, s.stock, m_w->width, m_w->height, m_w->wrapX, p))
				continue;
			bool fit = true;
			for(int i = 0; i < 3 && fit; ++i)
				fit = p[i] == own || CellFit(*m_w, p[i]);
			if(fit)
				taken.insert(s.stock);
		}
		Decision d;
		d.corner = ChooseCorner(*m_w, city, ring, key.stock, taken, m_wooded, &d.why);
		it = m_dec.insert(std::make_pair(key, d)).first;
		m_c.decisions++;
		r.decidedNow = true;
	}
	r.why = it->second.why;
	r.corner = it->second.corner;
	if(r.corner == key.stock)
	{
		if(r.why == kWhyNoLandCorner)
			m_c.keptNoLand++;
		else
			m_c.keptLand++;
		return r;
	}
	const City& c = m_w->cities[(size_t)city];
	float sx, sy, nx, ny;
	CornerPoint(c.x, c.y, ring, key.stock, m_w->width, m_w->height, sx, sy);
	CornerPoint(c.x, c.y, ring, r.corner, m_w->width, m_w->height, nx, ny);
	r.dx = nx - sx;
	r.dy = ny - sy;
	r.dz = c.zOk ? c.z[ring - 1][r.corner] - c.z[ring - 1][key.stock] : 0.0f;
	if(!std::isfinite(r.dz))
		r.dz = 0.0f;
	rows[12] += r.dx;
	rows[13] += r.dy;
	rows[14] += r.dz;
	r.moved = true;
	m_c.moved++;
	const float shift = std::hypot(r.dx, r.dy);
	if(shift > m_c.maxShift)
		m_c.maxShift = shift;
	return r;
}

}  // namespace srvwonders
