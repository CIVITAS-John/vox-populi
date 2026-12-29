// srv_wonder_ground.h - under [Extras] WonderPlacement, a moved wonder's painted ground goes with it (ticket 5885: design A of
// server/evidence/5878/DESIGN.md, the decals; the clearing is ticket 5887). Written 2026-12-21 for this repository
// (GPL-3.0-or-later); the design, the facts it rests on and what was measured: research/05-graphics-composition/
// wonder-placement.md 7.10.10 and 7.10.12.
//
// The facts [C, wonder-placement.md 7.10.10]: a wonder's .gr2 carries its painted ground as meshes of shader set
// LandmarkShader (Stonehenge: 'decal', BaseTextureMap Stonehenge_Decal_D.dds, and 'HB decal' for the half-built form). The EXE
// turns each into a TerrainDecalSystem record at the wonder's spot (priority 0, pass 0), and the server gets it through the
// decal tap (srv_decal_tap.h) into the set the residency bakes from. The model layer (5512) moves only the model rows, so
// the ground stays at the EXE's spot. This stage, run by Scene::composedDecals after the fields' priority cap and before the
// forest, moves those records with their wonder:
//   - a record of pass 0 whose albedo name (lower case, no folder, no extension) is one of the moved wonder's ground names
//     and whose rectangle reaches the wonder's stock origin (the origin within the rectangle's half diagonal plus
//     kGroundSlack of its centre, x by the map's period when it wraps) is the wonder's ground;
//   - its rectangle moves by the wonder's move in the decal frame (height-field samples: x by dx / sx, y by dy / sy);
//     vertices (normalised to the rectangle), priority, pass, names and list order stay; its content hash is mixed with the
//     move; its walk entry (the EXE's spatial index, c5r::decal::DecalWalk) goes to the cell of its moved point at rank 0, as
//     the forest's merge adds its decals; the tiles under it are marked in the area block;
//   - a moved rectangle that leaves the set's world rectangle (the map's seam) is left out of the set and counted.
// No move, or no record matched: the set it was given, the same pointer (the extra off is main's set, byte for byte).
//
// Header only: srv_render_scene.cpp uses it and is also built without this folder's .cpp files (the render host tests).
// The model layer's side (the snapshot, the names read from the .gr2 files) is in srv_model_layer_c5r.cpp and
// srv_wonder_ground.cpp.
#pragma once
#include "c5r/decal/decal.h"
#include "srv_wonder_place.h"
#include <stdint.h>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace c5m { struct FileInfo; }
namespace c5r { namespace gamefs { class GameFiles; } }

namespace srvwonders {

const uint32_t kWonderGroundGenBase = 0xC0000000u;   // the residency changes of this stage (below the roads' 0xD0000000)
const float kGroundSlack = 8.0f;                     // samples beyond a rectangle's half diagonal that still count as reaching

// The name key: lower case, the part after the last '/' or '\', without its extension ("Stonehenge_Decal_D.dds" and
// "art/stonehenge_decal_d" -> "stonehenge_decal_d").
inline std::string GroundNameKey(const std::string& s)
{
	size_t b = s.find_last_of("/\\");
	b = b == std::string::npos ? 0 : b + 1;
	std::string r = s.substr(b);
	const size_t dot = r.find_last_of('.');
	if(dot != std::string::npos && dot > 0)
		r.resize(dot);
	for(char& c : r)
		if(c >= 'A' && c <= 'Z')
			c = (char)(c - 'A' + 'a');
	return r;
}

// ---- the names (srv_wonder_ground.cpp: built only with this folder's .cpp files, i.e. with the model layer) ----
// Names many models share (CityBase_*, Generic_*, blank_*, FX_Blk_*, Tree_Shadow*): never taken as a wonder's own ground.
bool GroundNameShared(const std::string& key);
// The GroundNameKey of every BaseTextureMap of the file's LandmarkShader materials (not LandmarkShader_Stencil, the tree
// cut), each once, in mesh order, the shared ones left out.
void GroundNamesOf(const c5m::FileInfo& fi, std::vector<std::string>& out);
// Ticket 5887: the triangles of the file's LandmarkShader_Stencil groups (the tree cut) in the frame the tapped rows take
// (the model library's: the file's basis at the art define's scale, as c5r/landmarks layout.cpp's repack of a landmark),
// x y z, nine floats per triangle. Empty: none, or the basis or an index does not hold (*why says which).
void StencilTrianglesOf(const c5m::FileInfo& fi, float scale, std::vector<float>& out, std::string* why = nullptr);
struct GroundReadReport
{
	uint32_t read = 0, unreadable = 0, withGround = 0, names = 0;
	uint32_t withStencil = 0, stencilTriangles = 0;   // ticket 5887
	double ms = 0;
	std::string firstProblem;
};
// Reads each named .gr2 (lower-case base names; "" skipped) through `files`, with the install's string databases, and gives
// out[i] = GroundNamesOf(file i). A file that is missing or does not parse gets no names (counted, the first one named).
// Ticket 5887: with `scales` (one per name) and `stencils`, also stencils[i] = StencilTrianglesOf(file i, scales[i]).
// Errors: the string databases do not load [BadLayout].
c5r::Status ReadWonderGroundNames(const c5r::gamefs::GameFiles& files, const std::vector<std::string>& gr2,
                                  std::vector<std::vector<std::string>>& out, GroundReadReport* rep,
                                  const std::vector<float>* scales = nullptr, std::vector<std::vector<float>>* stencils = nullptr);

// One move in the decal frame (the scene makes it from a WonderMove and the height field).
struct GroundMove
{
	std::vector<std::string> names;   // GroundNameKey form
	float stock[2] = {0, 0};          // the stock origin in samples
	float delta[2] = {0, 0};          // the move in samples
	uint32_t file = 0;                // the log only
};

// One record the stage moved (or left out): its rectangle before and after (after = before when left out). The scene raises
// the tiles of both when the list changes.
struct MovedGround
{
	c5r::decal::DecalRect from, to;
	bool left = false;                // the moved rectangle left the world: the record is not in the set
	bool operator==(const MovedGround& o) const
	{
		return left == o.left && std::memcmp(from.v, o.from.v, sizeof(from.v)) == 0 && std::memcmp(to.v, o.to.v, sizeof(to.v)) == 0;
	}
};

struct GroundStats
{
	uint32_t moved = 0;               // records moved
	uint32_t left = 0;                // records left out (the seam)
	uint32_t moves = 0;               // moves given
	uint32_t movesMatched = 0;        // moves with at least one record
};

namespace detail {
inline uint32_t GroundAxisCell(float p, float origin, float inverse, uint32_t n)
{
	const float t = (p - origin) * inverse;
	if(!(t > 0.0f))   // also a NaN
		return 0;
	const double c = std::floor((double)t);   // the forest's truncation (t > 0 here)
	if(c >= (double)n)
		return n - 1;
	return (uint32_t)c;
}
inline uint64_t GroundMix(uint64_t h, const void* p, size_t n)
{
	const uint8_t* b = (const uint8_t*)p;
	for(size_t i = 0; i < n; ++i)
	{
		h ^= b[i];
		h *= 0x100000001b3ull;
	}
	return h;
}
inline bool GroundTileSpan(float lo, float hi, uint32_t n, uint32_t& a, uint32_t& b)
{
	if(!(lo <= hi) || n == 0)
		return false;
	const double fa = std::floor((double)lo / c5r::decal::kTileSamples), fb = std::floor((double)hi / c5r::decal::kTileSamples);
	if(fb < 0 || fa >= (double)n)
		return false;
	a = fa < 0 ? 0u : (uint32_t)fa;
	b = fb >= (double)n ? n - 1 : (uint32_t)fb;
	return true;
}
}  // namespace detail

// The stage itself (pure). period = the map's wrap period in samples (0: the map does not wrap). Null: null.
inline std::shared_ptr<const c5r::decal::DecalSet> MoveWonderGrounds(const std::shared_ptr<const c5r::decal::DecalSet>& set,
                                                                    const std::vector<GroundMove>& moves, float period,
                                                                    GroundStats* stats = nullptr,
                                                                    std::vector<MovedGround>* moved = nullptr)
{
	using namespace c5r::decal;
	GroundStats st;
	st.moves = (uint32_t)moves.size();
	if(moved)
		moved->clear();
	if(stats)
		*stats = st;
	if(!set || moves.empty())
		return set;
	const DecalSet& in = *set;
	// the set's names -> the moves that own them
	std::map<std::string, std::vector<uint32_t>> byKey;
	for(uint32_t m = 0; m < moves.size(); ++m)
		for(const std::string& n : moves[m].names)
			byKey[n].push_back(m);
	std::vector<const std::vector<uint32_t>*> texMoves(in.textures.size(), nullptr);
	bool anyName = false;
	for(size_t t = 0; t < in.textures.size(); ++t)
	{
		auto it = byKey.find(GroundNameKey(in.textures[t]));
		if(it != byKey.end())
		{
			texMoves[t] = &it->second;
			anyName = true;
		}
	}
	if(!anyName)
		return set;
	// the records to move: (decal index, move index)
	std::vector<int32_t> moveOf(in.decals.size(), -1);
	std::vector<uint8_t> matched(moves.size(), 0);
	bool any = false;
	for(size_t k = 0; k < in.decals.size(); ++k)
	{
		const Decal& d = in.decals[k];
		if(d.pass != 0 || d.texture[0] >= texMoves.size() || !texMoves[d.texture[0]])
			continue;
		const float cx = 0.5f * (d.rect[0] + d.rect[2]), cy = 0.5f * (d.rect[1] + d.rect[3]);
		const float hw = 0.5f * (d.rect[2] - d.rect[0]), hh = 0.5f * (d.rect[3] - d.rect[1]);
		if(!std::isfinite(cx) || !std::isfinite(cy) || !(hw >= 0) || !(hh >= 0))
			continue;
		const float reach = std::sqrt(hw * hw + hh * hh) + kGroundSlack;
		float best = 0;
		int32_t bestM = -1;
		for(uint32_t m : *texMoves[d.texture[0]])
		{
			float dx = cx - moves[m].stock[0];
			const float dy = cy - moves[m].stock[1];
			if(period > 0)
				dx -= period * std::floor(dx / period + 0.5f);
			const float dist = std::sqrt(dx * dx + dy * dy);
			if(dist <= reach && (bestM < 0 || dist < best))
			{
				best = dist;
				bestM = (int32_t)m;
			}
		}
		if(bestM >= 0)
		{
			moveOf[k] = bestM;
			matched[(size_t)bestM] = 1;
			any = true;
		}
	}
	for(uint8_t b : matched)
		st.movesMatched += b;
	if(!any)
	{
		if(stats)
			*stats = st;
		return set;
	}
	std::shared_ptr<DecalSet> out = std::make_shared<DecalSet>();
	out->generation = in.generation;
	out->loadSeq = in.loadSeq;
	std::memcpy(out->worldRect, in.worldRect, sizeof(out->worldRect));
	out->textures = in.textures;
	out->vertices = in.vertices;
	out->areaTilesX = in.areaTilesX;
	out->areaTilesY = in.areaTilesY;
	out->areaChanged = in.areaChanged;
	const bool walk = hasWalk(in);
	const bool area = in.areaTilesX && in.areaTilesY && in.areaChanged.size() == (size_t)in.areaTilesX * in.areaTilesY;
	const float* w = in.worldRect;
	// per kept record: its new index; the walk's cell, a sort key within the cell (moved first, then the old rank) and point
	struct WalkEntry
	{
		uint32_t index, cell;
		uint64_t key;
		float px, py;
	};
	std::vector<WalkEntry> we;
	out->decals.reserve(in.decals.size());
	uint32_t movedSeq = 0;
	for(size_t k = 0; k < in.decals.size(); ++k)
	{
		Decal d = in.decals[k];
		uint32_t cell = walk ? in.walk.cell[k] : 0;
		uint64_t key = walk ? (1ull << 40) + in.walk.rank[k] : 0;
		float px = walk ? in.walk.point[2 * k] : 0.0f, py = walk ? in.walk.point[2 * k + 1] : 0.0f;
		if(moveOf[k] >= 0)
		{
			const GroundMove& mv = moves[(size_t)moveOf[k]];
			MovedGround mg;
			std::memcpy(mg.from.v, d.rect, sizeof(mg.from.v));
			const float r[4] = {d.rect[0] + mv.delta[0], d.rect[1] + mv.delta[1], d.rect[2] + mv.delta[0], d.rect[3] + mv.delta[1]};
			if(!std::isfinite(r[0]) || !std::isfinite(r[1]) || !std::isfinite(r[2]) || !std::isfinite(r[3]) || r[0] < w[0] ||
			   r[1] < w[1] || r[2] > w[2] || r[3] > w[3])
			{
				mg.to = mg.from;
				mg.left = true;
				st.left++;
				if(moved)
					moved->push_back(mg);
				continue;   // left out of the set
			}
			std::memcpy(d.rect, r, sizeof(d.rect));
			std::memcpy(mg.to.v, r, sizeof(mg.to.v));
			d.hash = detail::GroundMix(d.hash ^ 0x5885ull, mv.delta, sizeof(mv.delta));
			st.moved++;
			if(moved)
				moved->push_back(mg);
			if(walk)
			{
				px += mv.delta[0];
				py += mv.delta[1];
				if(cell != kWalkLarge)
				{   // AddDecal's rule (the forest's merge): the cell of the point, the newest first
					const uint32_t cx = detail::GroundAxisCell(px, in.walk.origin[0], in.walk.inverse[0], in.walk.cols);
					const uint32_t cy = detail::GroundAxisCell(py, in.walk.origin[1], in.walk.inverse[1], in.walk.rows);
					cell = cy * in.walk.cols + cx;
					key = movedSeq++;   // moved records first in their cell, in index order
				}
			}
			if(area)
			{
				uint32_t x0, x1, y0, y1;
				if(detail::GroundTileSpan(r[0], r[2], out->areaTilesX, x0, x1) && detail::GroundTileSpan(r[1], r[3], out->areaTilesY, y0, y1))
					for(uint32_t y = y0; y <= y1; ++y)
						for(uint32_t x = x0; x <= x1; ++x)
							out->areaChanged[(size_t)y * out->areaTilesX + x] = 1;
			}
		}
		if(walk)
			we.push_back(WalkEntry{(uint32_t)out->decals.size(), cell, key, px, py});
		out->decals.push_back(d);
	}
	if(walk)
	{
		out->walk.origin[0] = in.walk.origin[0];
		out->walk.origin[1] = in.walk.origin[1];
		out->walk.inverse[0] = in.walk.inverse[0];
		out->walk.inverse[1] = in.walk.inverse[1];
		out->walk.cols = in.walk.cols;
		out->walk.rows = in.walk.rows;
		const size_t n = out->decals.size();
		out->walk.cell.assign(n, 0);
		out->walk.rank.assign(n, 0);
		out->walk.point.assign(2 * n, 0.0f);
		// ranks again from 0 in each cell (and in the large list): by key, then the old index (keys are unique within a cell
		// already: a moved record's sequence, or an old rank)
		std::vector<uint32_t> order(we.size());
		for(uint32_t i = 0; i < order.size(); ++i)
			order[i] = i;
		std::sort(order.begin(), order.end(), [&](uint32_t a, uint32_t b) {
			if(we[a].cell != we[b].cell)
				return we[a].cell < we[b].cell;
			if(we[a].key != we[b].key)
				return we[a].key < we[b].key;
			return we[a].index < we[b].index;
		});
		uint32_t prevCell = 0, rank = 0;
		bool first = true;
		for(uint32_t i : order)
		{
			const WalkEntry& e = we[i];
			if(first || e.cell != prevCell)
				rank = 0;
			first = false;
			prevCell = e.cell;
			out->walk.cell[e.index] = e.cell;
			out->walk.rank[e.index] = rank++;
			out->walk.point[2 * (size_t)e.index] = e.px;
			out->walk.point[2 * (size_t)e.index + 1] = e.py;
		}
	}
	buildIndex(*out);
	if(walk && !hasWalk(*out))
	{   // cannot happen with a consistent input walk (buildIndex dropped it): the set as it came, nothing moved
		st.moved = 0;
		st.left = 0;
		if(moved)
			moved->clear();
		if(stats)
			*stats = st;
		return set;
	}
	if(stats)
		*stats = st;
	return out;
}

// MoveWonderGrounds with a one-entry cache (as srv_farmfields.h FieldPriorityCap): the same input set and the same moves give
// the same output object, so the forest's compose after it and the residency see one set per tap set. lastMoved() is the
// list of the last apply()'s output (the scene raises the tiles of its changes). Without moves: the input as is.
class WonderGroundStage
{
public:
	void setMoves(const std::vector<GroundMove>& moves, float period)
	{
		m_moves = moves;
		m_period = period;
		m_in.reset();
		m_out.reset();
	}
	bool active() const { return !m_moves.empty(); }
	const std::vector<GroundMove>& moves() const { return m_moves; }
	std::shared_ptr<const c5r::decal::DecalSet> apply(const std::shared_ptr<const c5r::decal::DecalSet>& set)
	{
		if(m_moves.empty() || !set)
		{
			m_lastMoved.clear();
			return set;
		}
		if(set == m_in && m_out)
		{
			m_lastMoved = m_cacheMoved;
			return m_out;
		}
		GroundStats st;
		std::shared_ptr<const c5r::decal::DecalSet> out = MoveWonderGrounds(set, m_moves, m_period, &st, &m_cacheMoved);
		m_in = set;
		m_out = out;
		m_last = st;
		m_sets++;
		m_movedTotal += st.moved;
		m_leftTotal += st.left;
		m_lastMoved = m_cacheMoved;
		return out;
	}
	const std::vector<MovedGround>& lastMoved() const { return m_lastMoved; }
	const GroundStats& last() const { return m_last; }
	int64_t sets() const { return m_sets; }
	uint64_t movedTotal() const { return m_movedTotal; }
	uint64_t leftTotal() const { return m_leftTotal; }

private:
	std::vector<GroundMove> m_moves;
	float m_period = 0;
	std::shared_ptr<const c5r::decal::DecalSet> m_in, m_out;
	std::vector<MovedGround> m_cacheMoved, m_lastMoved;
	GroundStats m_last;
	int64_t m_sets = 0;
	uint64_t m_movedTotal = 0, m_leftTotal = 0;
};

// The decal frame's moves for a snapshot: world -> samples by the height field's x = c sx - ox, y = r sy - oy. A wrap copy's
// stock x is brought into the map (period = periodSamples). Moves without a ground name are skipped.
template <class G>
inline std::vector<GroundMove> GroundMovesFor(const WonderMoves& wm, const G& grid, float periodSamples)
{
	std::vector<GroundMove> out;
	if(!(grid.sx > 0) || !(grid.sy > 0))
		return out;
	for(const WonderMove& m : wm.moves)
	{
		if(m.ground.empty())
			continue;
		GroundMove g;
		g.names = m.ground;
		g.file = m.file;
		g.stock[0] = (m.stock[0] + grid.ox) / grid.sx;
		g.stock[1] = (m.stock[1] + grid.oy) / grid.sy;
		if(periodSamples > 0)
			g.stock[0] -= periodSamples * std::floor(g.stock[0] / periodSamples);
		g.delta[0] = (m.moved[0] - m.stock[0]) / grid.sx;
		g.delta[1] = (m.moved[1] - m.stock[1]) / grid.sy;
		if(std::isfinite(g.stock[0]) && std::isfinite(g.stock[1]) && std::isfinite(g.delta[0]) && std::isfinite(g.delta[1]))
			out.push_back(g);
	}
	return out;
}

}  // namespace srvwonders
