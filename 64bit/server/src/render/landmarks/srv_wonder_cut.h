// srv_wonder_cut.h - under [Extras] WonderPlacement, a moved wonder's tree clearing goes with it (ticket 5887: design A of
// server/evidence/5878/DESIGN.md, the clearing; the painted ground is ticket 5885, srv_wonder_ground.h). Written 2026-12-21
// for this repository (GPL-3.0-or-later); the design, the facts it rests on and what was measured:
// research/05-graphics-composition/wonder-placement.md 7.10.10 and 7.10.13.
//
// The facts [C, wonder-placement.md 7.10.10; trees.md 2.3, 14; cities-and-landmarks.md 2.7]: a wonder's .gr2 carries its tree
// cut as a LandmarkShader_Stencil mesh (Stonehenge's 'TreeCut', 26 flat triangles). cvWonderVis stamps it into the EXE's plot
// mask grid at the wonder's spot; bits 0-2 of that grid hide a tree; the server's forest reads the grid through the cut tap
// (srv_cut_tap.h) with the server's own overlays: bitsAt = (exe & ~clear) | add. The model layer (5512) moves only the model,
// so the clearing stays at the EXE's spot and the moved wonder stands in forest. This module gives the overlay two masks:
//   - add: the cells of the stencil's triangles put through the moved rows, bit 0x02 (the EXE's footprint bit);
//   - clear: the cells of the triangles put through the stock rows, grown by one cell (our raster against the EXE's 0x6287A0
//     can differ by a cell at the edges), on plots without a route, an improvement or a city (ticket 4934's rule: those
//     plots carry stamps of their own in the same bit, which a clear would take away), bit 0x02 (taken out of the EXE's).
// The raster is ticket 4853's (c5r/farmfields/footprint.h): a cell of 2 x 2 samples is set when its low corner (2 col, 2 row)
// lies inside a triangle (even-odd; left and bottom edges in, right and top out), in the frame c5r::forest::cutCell maps a
// world point into: sample = (ox + x, (oy + y) x 1.1547344). x wraps by the map's period in cells on a wrapping map.
// No move with a stencil: no masks (null), the overlay's wonder sources stay null and the forest's lookups are main's.
//
// Header only: srv_render_scene.cpp uses it and is also built without this folder's .cpp files (the render host tests).
#pragma once
#include "c5r/forest/cut.h"
#include "srv_wonder_place.h"
#include <stdint.h>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <memory>
#include <set>
#include <vector>

namespace srvwonders {

const uint8_t kWonderCutBit = 0x02;     // the EXE's object-footprint bit (cities-and-landmarks.md 2.7)
const int32_t kWonderCutMaxSpan = 4096; // cells on an axis one triangle may cover (a larger one is refused, counted)

// The frame of the cut grid: the height field's ox, oy (HeightGrid::ox / oy) and, on a wrapping map, the period in cells
// (samplesX / 2); 0 when the map does not wrap.
struct CutFrame
{
	float ox = 0, oy = 0;
	uint32_t periodCells = 0;
};

namespace detail {
inline uint64_t CutKey(int32_t col, int32_t row) { return ((uint64_t)(uint32_t)row << 32) | (uint64_t)(uint32_t)col; }
inline int32_t CutKeyCol(uint64_t k) { return (int32_t)(uint32_t)(k & 0xFFFFFFFFull); }
inline int32_t CutKeyRow(uint64_t k) { return (int32_t)(uint32_t)(k >> 32); }
inline int64_t CutWrap(int64_t col, uint32_t period)
{
	if(!period)
		return col;
	int64_t m = col % (int64_t)period;
	if(m < 0)
		m += period;
	return m;
}
// footprint.cpp's even-odd test of (px, py) against the polygon xy of n corners (here n = 3)
inline bool CutInside(const double* xy, int n, double px, double py)
{
	bool in = false;
	for(int i = 0, j = n - 1; i < n; j = i++)
	{
		const double xi = xy[2 * i], yi = xy[2 * i + 1], xj = xy[2 * j], yj = xy[2 * j + 1];
		if((yi > py) != (yj > py))
		{
			const double x = xj + (py - yj) * (xi - xj) / (yi - yj);
			if(px < x)
				in = !in;
		}
	}
	return in;
}
inline void CutMix(uint64_t& h, uint64_t v)
{
	for(int b = 0; b < 8; ++b)
	{
		h ^= (v >> (8 * b)) & 0xFF;
		h *= 1099511628211ull;
	}
}
}  // namespace detail

// The cells of world triangles (x, y; six floats each) by the rule above, appended to `out` as keys (row << 32 | col; col
// wrapped by the period; unsorted, repeats possible). A cell with a negative row, or a negative col on a map that does not
// wrap, is dropped (the EXE's grid reads 0 there). Returns the triangles refused (a corner not finite, or a span over
// kWonderCutMaxSpan cells).
inline uint32_t RasterCut(const std::vector<float>& tri, const CutFrame& f, std::vector<uint64_t>& out)
{
	uint32_t bad = 0;
	for(size_t t = 0; t + 6 <= tri.size(); t += 6)
	{
		double s[6];
		bool fin = true;
		for(int k = 0; k < 3; ++k)
		{
			s[2 * k] = (double)(f.ox + tri[t + 2 * k]);
			s[2 * k + 1] = (double)((f.oy + tri[t + 2 * k + 1]) * c5r::forest::kCutRowScale);
			fin = fin && std::isfinite(s[2 * k]) && std::isfinite(s[2 * k + 1]);
		}
		if(!fin)
		{
			bad++;
			continue;
		}
		const double x0 = (std::min)((std::min)(s[0], s[2]), s[4]), x1 = (std::max)((std::max)(s[0], s[2]), s[4]);
		const double y0 = (std::min)((std::min)(s[1], s[3]), s[5]), y1 = (std::max)((std::max)(s[1], s[3]), s[5]);
		const double c0 = std::floor(x0 / 2.0), c1 = std::ceil(x1 / 2.0), r0 = std::floor(y0 / 2.0), r1 = std::ceil(y1 / 2.0);
		if(c1 - c0 > kWonderCutMaxSpan || r1 - r0 > kWonderCutMaxSpan || std::fabs(c0) > 1e7 || std::fabs(r0) > 1e7)
		{
			bad++;
			continue;
		}
		for(int64_t r = (int64_t)r0; r <= (int64_t)r1; ++r)
		{
			if(r < 0)
				continue;
			for(int64_t c = (int64_t)c0; c <= (int64_t)c1; ++c)
			{
				if(!detail::CutInside(s, 3, 2.0 * (double)c, 2.0 * (double)r))
					continue;
				const int64_t col = detail::CutWrap(c, f.periodCells);
				if(col < 0)
					continue;
				out.push_back(detail::CutKey((int32_t)col, (int32_t)r));
			}
		}
	}
	return bad;
}

// A set of cells as a cut source: `bits` where a world point's cell (c5r::forest::cutCell; col wrapped by the period) is in
// the set, else 0.
class CellMask : public c5r::forest::CutSource
{
public:
	// keys: any order, repeats allowed (sorted and made unique here)
	CellMask(std::vector<uint64_t> keys, const CutFrame& f, uint8_t bits, uint64_t generation)
	    : m_keys(std::move(keys)), m_f(f), m_bits(bits), m_gen(generation)
	{
		std::sort(m_keys.begin(), m_keys.end());
		m_keys.erase(std::unique(m_keys.begin(), m_keys.end()), m_keys.end());
		for(uint64_t k : m_keys)
		{
			const int32_t c = detail::CutKeyCol(k), r = detail::CutKeyRow(k);
			m_c0 = (std::min)(m_c0, c);
			m_c1 = (std::max)(m_c1, c);
			m_r0 = (std::min)(m_r0, r);
			m_r1 = (std::max)(m_r1, r);
		}
	}
	bool has(int32_t col, int32_t row) const
	{
		if(row < 0)
			return false;
		const int64_t c = detail::CutWrap(col, m_f.periodCells);
		if(c < 0 || c < m_c0 || c > m_c1 || row < m_r0 || row > m_r1)
			return false;
		return std::binary_search(m_keys.begin(), m_keys.end(), detail::CutKey((int32_t)c, row));
	}
	uint8_t bitsAt(float worldX, float worldY) const override
	{
		if(m_keys.empty())
			return 0;
		const c5r::forest::CutCell c = c5r::forest::cutCell(worldX, worldY, m_f.ox, m_f.oy);
		return has(c.col, c.row) ? m_bits : 0;
	}
	uint64_t generation() const override { return m_gen; }
	size_t size() const { return m_keys.size(); }
	const std::vector<uint64_t>& keys() const { return m_keys; }

private:
	std::vector<uint64_t> m_keys;
	CutFrame m_f;
	uint8_t m_bits = 0;
	uint64_t m_gen = 0;
	int32_t m_c0 = 0x7FFFFFFF, m_c1 = -1, m_r0 = 0x7FFFFFFF, m_r1 = -1;
};

struct WonderCutStats
{
	uint32_t moves = 0;         // moves given
	uint32_t withCut = 0;       // moves with a stencil (both lists)
	uint64_t stockCells = 0;    // cells of the stock footprints (their union, before the growth)
	uint64_t clearCells = 0;    // cells to clear (grown, bare plots)
	uint64_t keptCells = 0;     // grown cells left to the EXE: a route, an improvement or a city on the plot, or off the map
	uint64_t addCells = 0;      // cells of the moved footprints
	uint32_t badTriangles = 0;  // refused by RasterCut
	bool noWorld = false;       // the plot table was not ready: nothing cleared (the stock spot keeps its clearing)
};

// The two masks of a snapshot. add / clear null when empty; hash 0 when both are (two builds with one hash cut the same
// trees: the scene hands the overlay a new pair only when it moved).
struct WonderCut
{
	std::shared_ptr<const CellMask> add, clear;
	std::vector<uint64_t> stockCells;   // the stock footprints' cells, sorted, unique (the log's census of the EXE's bits)
	uint64_t hash = 0;
	WonderCutStats st;
};

// The plot rule: a cell's sample point (2 col, 2 row) in the world frame, the plot holding it; bare = on the map, no route,
// no improvement, not a city's plot.
inline bool CutCellBare(const World& w, const std::set<int32_t>& cityPlots, const CutFrame& f, int32_t col, int32_t row)
{
	if(!w.ready())
		return false;
	const float wx = 2.0f * (float)col - f.ox, wy = 2.0f * (float)row / c5r::forest::kCutRowScale - f.oy;
	const int32_t p = PlotAtWorld(wx, wy, w.width, w.height, w.wrapX);
	if(p < 0 || (size_t)p >= w.cells.size())
		return false;
	const Cell& c = w.cells[(size_t)p];
	return c.route < 0 && c.improvement < 0 && !cityPlots.count(p);
}

inline WonderCut BuildWonderCut(const WonderMoves& wm, const World& w, const CutFrame& f, uint64_t generation)
{
	WonderCut out;
	out.st.moves = (uint32_t)wm.moves.size();
	std::vector<uint64_t> stock, add;
	for(const WonderMove& m : wm.moves)
	{
		if(m.cutStock.empty() || m.cutMoved.empty())
			continue;
		out.st.withCut++;
		out.st.badTriangles += RasterCut(m.cutStock, f, stock);
		out.st.badTriangles += RasterCut(m.cutMoved, f, add);
	}
	std::sort(stock.begin(), stock.end());
	stock.erase(std::unique(stock.begin(), stock.end()), stock.end());
	out.st.stockCells = stock.size();
	std::vector<uint64_t> clear;
	if(!stock.empty())
	{
		if(!w.ready())
			out.st.noWorld = true;
		else
		{
			std::vector<uint64_t> grown;
			grown.reserve(stock.size() * 3);
			for(uint64_t k : stock)
			{
				const int32_t c = detail::CutKeyCol(k), r = detail::CutKeyRow(k);
				for(int dr = -1; dr <= 1; ++dr)
					for(int dc = -1; dc <= 1; ++dc)
					{
						const int64_t rr = (int64_t)r + dr, cc = detail::CutWrap((int64_t)c + dc, f.periodCells);
						if(rr < 0 || cc < 0)
							continue;
						grown.push_back(detail::CutKey((int32_t)cc, (int32_t)rr));
					}
			}
			std::sort(grown.begin(), grown.end());
			grown.erase(std::unique(grown.begin(), grown.end()), grown.end());
			std::set<int32_t> cityPlots;
			for(const City& c : w.cities)
				if(c.x >= 0 && c.y >= 0 && (uint32_t)c.x < w.width && (uint32_t)c.y < w.height)
					cityPlots.insert(c.y * (int32_t)w.width + c.x);
			for(uint64_t k : grown)
			{
				if(CutCellBare(w, cityPlots, f, detail::CutKeyCol(k), detail::CutKeyRow(k)))
					clear.push_back(k);
				else
					out.st.keptCells++;
			}
		}
	}
	out.stockCells = stock;
	if(!add.empty())
		out.add = std::make_shared<CellMask>(std::move(add), f, kWonderCutBit, generation);
	if(!clear.empty())
		out.clear = std::make_shared<CellMask>(std::move(clear), f, kWonderCutBit, generation);
	out.st.addCells = out.add ? out.add->size() : 0;
	out.st.clearCells = out.clear ? out.clear->size() : 0;
	if(out.add || out.clear)
	{
		uint64_t h = 1469598103934665603ull;
		detail::CutMix(h, f.periodCells);
		uint32_t fb[2];
		static_assert(sizeof(fb) == 2 * sizeof(float), "float size");
		std::memcpy(fb, &f.ox, 4);
		std::memcpy(fb + 1, &f.oy, 4);
		detail::CutMix(h, ((uint64_t)fb[0] << 32) | fb[1]);
		detail::CutMix(h, out.add ? out.add->size() : 0);
		if(out.add)
			for(uint64_t k : out.add->keys())
				detail::CutMix(h, k);
		detail::CutMix(h, out.clear ? out.clear->size() : 0);
		if(out.clear)
			for(uint64_t k : out.clear->keys())
				detail::CutMix(h, k);
		out.hash = h ? h : 1;
	}
	return out;
}

// The stencil's triangles (model frame, x y z, nine floats each) put through a tapped instance's rows (row-major, row
// vectors: world = x row0 + y row1 + z row2 + row3, as srv_wonder_shadow.cpp), world x, y kept (six floats each).
inline void StencilToWorld(const std::vector<float>& model, const float rows[16], std::vector<float>& out)
{
	out.clear();
	out.reserve(model.size() / 9 * 6);
	for(size_t t = 0; t + 9 <= model.size(); t += 9)
		for(int k = 0; k < 3; ++k)
		{
			const float x = model[t + 3 * k], y = model[t + 3 * k + 1], z = model[t + 3 * k + 2];
			out.push_back(x * rows[0] + y * rows[4] + z * rows[8] + rows[12]);
			out.push_back(x * rows[1] + y * rows[5] + z * rows[9] + rows[13]);
		}
}

}  // namespace srvwonders
