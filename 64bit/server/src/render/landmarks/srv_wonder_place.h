// srv_wonder_place.h - [Extras] WonderPlacement (ticket 5512, fork #78): the server moves a wonder model that the EXE put
// on a corner over water to a land corner of the same class. Written 2026-12-12 for this repository (GPL-3.0-or-later);
// design and measurements: research/05-graphics-composition/wonder-placement.md (sections 1.3 and 3, and section 7 for
// this code).
//
// The stock rule (wonder-placement.md 1.3, measured from 3910's captures): the EXE puts a wonder of Buildings.DisplayPosition
// class 2 on a corner of the city tile (distance R = 64 / sqrt 3 from the city centre), class 4 on the corner two radii out
// (distance 2R, where two first-ring tiles and one second-ring tile meet), at one of six directions (90, 30, -30, -90, -150,
// 150 degrees), and never checks that the three tiles under that point are land. The model's world matrix (the tapped VS
// cb0 rows, row 3 the origin) is all that places it.
//
// What this module does (pure: no device, no DLL, no feed; the model layer calls it from accept(), on the tap's resolved
// scene, before anything else reads the rows):
//   - geometry: a plot's world centre, the corner points of the two classes, the three plots under a corner;
//   - Match: which city and which corner a tapped wonder origin is (the city list from the feed's kinds 4-6, ticket 5203);
//   - ChooseCorner: the stock corner when its three plots are land (no water, no mountain, no natural wonder, no city);
//     else, among the class's other five corners not taken by another wonder of that city and class, the best by (more of
//     its three plots owned by the city's owner, fewer forest or jungle plots, nearer the stock corner, lower index);
//     none: the stock corner;
//   - Placer: one decision per (city, class, stock corner) for the session (a load clears it), so a wonder never jumps
//     when a plot changes later; Place() rewrites a tapped matrix's origin by the corner's offset and its height by the
//     terrain's height difference between the two corners (the model's turn is kept as the EXE gave it).
// With no World handed over (the option off, rule E2) nothing here runs and the frame is the EXE's, byte for byte.
#pragma once
#include <stdint.h>
#include <stddef.h>
#include <cmath>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace srvwonders {

// ---- geometry (wonder-placement.md 1.3; the EXE's hex frame: plot pitch 64, row pitch 64 x 0.866) ----
const float kPlotPitch = 64.0f;
const float kRowScale = 0.866f;       // the terrain field's sy (c5r::heightfield::HeightGrid::sy)
const float kCornerR = 36.950417f;    // 64 / sqrt 3: a tile's corner radius
const int kCorners = 6;
// The geometry is inline: srv_render_scene.cpp uses it and is also built without this folder's .cpp files (the render host
// tests; srv_models_scene.h's FrameEye note).
// Corner k's direction in degrees (x east, y north): 90, 30, -30, -90, -150, 150 for k = 0..5.
inline float CornerAngleDeg(int k)
{
	static const float a[kCorners] = {90.0f, 30.0f, -30.0f, -90.0f, -150.0f, 150.0f};
	return k >= 0 && k < kCorners ? a[k] : 0.0f;
}
// The ring of a DisplayPosition class: 1 for class 2 (a corner of the city tile), 2 for class 4 (two radii out), 0 for
// every other class (never moved: class 1 is inside the city tile, 8 and 16 belong by the water, 64 has its own look).
inline int RingOfClass(int displayPosition) { return displayPosition == 2 ? 1 : displayPosition == 4 ? 2 : 0; }
// The world centre of the DLL's plot (x, y) on a w x h map (objects.py's plot_world; the same with or without the grid's
// margin columns and rows, research/05 wonder-placement.md 7.1).
inline void PlotCentre(int x, int y, uint32_t w, uint32_t h, float& wx, float& wy)
{
	wx = kPlotPitch * (float)x + 32.0f * (float)(y & 1) + 32.0f - 32.0f * (float)w;
	wy = kRowScale * (kPlotPitch * (float)y - 32.0f * (float)h);
}
// The world point of corner k of ring `ring` (1 or 2) around the plot (x, y); the plot's centre for any other ring or k.
inline void CornerPoint(int x, int y, int ring, int k, uint32_t w, uint32_t h, float& wx, float& wy)
{
	PlotCentre(x, y, w, h, wx, wy);
	if(k < 0 || k >= kCorners || ring < 1 || ring > 2)
		return;
	const float a = CornerAngleDeg(k) * 3.14159265358979f / 180.0f, d = kCornerR * (float)ring;
	wx += d * std::cos(a);
	wy += d * std::sin(a);
}
// The terrain's height at a world point: bilinear over a height field's samples (G = c5r::heightfield::HeightGrid or a
// test's stand-in with the same members), heights / 255 x sz as the bake reads them; x wraps when the field wraps. False
// outside a field that does not wrap, above or below it, or for a field whose sizes do not hold.
template <class G>
inline bool GridHeightAt(const G& g, float wx, float wy, float& z)
{
	if(!g.samplesX || !g.samplesY || g.h.size() != (size_t)g.samplesX * g.samplesY || !(g.sx > 0) || !(g.sy > 0))
		return false;
	const float fx = (wx + g.ox) / g.sx, fy = (wy + g.oy) / g.sy;
	if(!std::isfinite(fx) || !std::isfinite(fy) || std::fabs(fx) > 1e8f || std::fabs(fy) > 1e8f)
		return false;
	const float x0f = std::floor(fx), y0f = std::floor(fy);
	const float tx = fx - x0f, ty = fy - y0f;
	long long xs[2] = {(long long)x0f, (long long)x0f + 1}, ys[2] = {(long long)y0f, (long long)y0f + 1};
	const long long W = (long long)g.samplesX, H = (long long)g.samplesY;
	for(int i = 0; i < 2; ++i)
	{
		if(g.wrapX)
			xs[i] = ((xs[i] % W) + W) % W;
		else if(xs[i] < 0 || xs[i] >= W)
			return false;
		if(ys[i] < 0 || ys[i] >= H)
			return false;
	}
	const float h00 = (float)g.h[(size_t)ys[0] * (size_t)W + (size_t)xs[0]], h10 = (float)g.h[(size_t)ys[0] * (size_t)W + (size_t)xs[1]];
	const float h01 = (float)g.h[(size_t)ys[1] * (size_t)W + (size_t)xs[0]], h11 = (float)g.h[(size_t)ys[1] * (size_t)W + (size_t)xs[1]];
	const float v = (h00 * (1 - tx) + h10 * tx) * (1 - ty) + (h01 * (1 - tx) + h11 * tx) * ty;
	z = v / 255.0f * g.sz;
	return std::isfinite(z);
}
// The three plots that meet at corner k of ring `ring` around (x, y), as plot indices y * w + x, nearest first is not
// promised (ascending index). False when one of them lies off the map (x wraps when wrapX).
bool CornerPlots(int x, int y, int ring, int k, uint32_t w, uint32_t h, bool wrapX, int32_t out[3]);

// ---- the world the scene hands over (built on the render thread from the feed and the terrain field) ----
// One plot as the placer reads it: the feed's PlotRecord fields (srv_feed.h), copied.
struct Cell
{
	int8_t plotType = -1;    // 0 mountain, 1 hills, 2 land, 3 ocean (and lakes); -1 unknown
	int8_t feature = -1;     // FeatureTypes (Features.ID); -1 none
	int8_t owner = -1;       // PlayerTypes; -1 none
	uint8_t flags = 0;       // PlotRecord::flags (bit 3 natural wonder)
};
struct City
{
	int32_t x = 0, y = 0;    // the DLL's plot
	int32_t owner = -1;
	bool zOk = false;        // the heights below were read from the terrain field
	float z[2][kCorners] = {};   // the terrain's height at each corner point of ring 1 (index 0) and ring 2 (index 1)
};
struct World
{
	uint32_t loadSeq = 0;    // a new value: the placer forgets its decisions (a load)
	uint64_t generation = 0; // moves on with every World handed over
	uint32_t width = 0, height = 0;
	bool wrapX = false;
	std::vector<Cell> cells; // width x height, the DLL's plot index; empty: no plot table yet (nothing is decided)
	std::vector<City> cities;
	bool ready() const { return width && height && cells.size() == (size_t)width * height; }
};

// ---- matching a tapped origin to a city and corner ----
const float kMatchTol = 3.0f;   // world units between the tapped origin and a corner point (measured spread 0.3, 1.3)
struct MatchResult
{
	int city = -1;           // index into World::cities; -1 none
	int corner = -1;         // 0..5
	int candidates = 0;      // cities with a corner of this ring within kMatchTol (more than 1: ambiguous, not moved)
};
// The city and corner whose ring-`ring` corner point lies within kMatchTol of (ox, oy); x by the map's period when it wraps.
MatchResult Match(const World& w, int ring, float ox, float oy);

// ---- the rule ----
enum Why : int
{
	kWhyStockOnLand = 0,     // the stock corner's three plots are land: kept (stock wherever stock is already on land)
	kWhyMoved = 1,           // moved to another corner of the class
	kWhyNoLandCorner = 2,    // no corner of the class is land (or every land corner is taken): kept
};
const char* WhyName(int why);
// Whether a plot can carry a wonder's corner: on the map, land (not water, not a mountain), no natural wonder, no city.
bool CellFit(const World& w, int32_t plot);
// The decision for the wonder of city `ci` of ring `ring` that the EXE put on corner `stock`. taken: corners of this city
// and ring that another wonder holds (its stock corner, kept, or a corner the placer gave it). wooded: Features.ID values
// of forest and jungle (a preference only). Returns the corner (stock when kept) and *why.
int ChooseCorner(const World& w, int ci, int ring, int stock, const std::set<int>& taken, const std::set<int>& wooded, int* why);

// ---- the placer (the model layer's per-session memory) ----
struct PlaceCounters
{
	uint64_t seen = 0, moved = 0, keptLand = 0, keptNoLand = 0, noCity = 0, ambiguous = 0, notReady = 0;
	uint64_t decisions = 0;  // (city, ring, stock corner) decisions made this session
	float maxShift = 0;
};
struct PlaceResult
{
	bool moved = false;
	bool decidedNow = false; // this call made the decision (the layer logs it once)
	int why = -1;            // Why, -1 when no decision (no city, ambiguous, not ready)
	int city = -1, ring = 0, stock = -1, corner = -1;
	float dx = 0, dy = 0, dz = 0;
};
class Placer
{
public:
	// The world in force; a new loadSeq clears every decision.
	void setWorld(const World* w);
	void setWooded(const std::set<int>& ids) { m_wooded = ids; }
	// Before place() for a frame's wonders: every tapped wonder's stock corner (so that a corner another wonder of the city
	// holds in the EXE's picture is never given to a moved one, whatever order the frame lists them in).
	void note(int displayPosition, const float rows[16]);
	// One tapped instance of a wonder of DisplayPosition class `displayPosition`: rows = its four rows (row-major, row 3 the
	// origin), rewritten in place when the wonder moves. Without a ready world, or for a class that never moves, the rows
	// stay as they are.
	PlaceResult place(int displayPosition, float rows[16]);
	const PlaceCounters& counters() const { return m_c; }
	void resetSession();
private:
	struct Key
	{
		int32_t x, y, ring, stock;
		bool operator<(const Key& o) const
		{
			return x != o.x ? x < o.x : y != o.y ? y < o.y : ring != o.ring ? ring < o.ring : stock < o.stock;
		}
	};
	struct Decision
	{
		int corner = -1, why = -1;
	};
	const World* m_w = nullptr;
	uint32_t m_loadSeq = 0;
	bool m_haveLoad = false;
	std::map<Key, Decision> m_dec;
	std::set<Key> m_seenStock;   // stock corners noted this session (their stock fit or not is decided at use)
	std::set<int> m_wooded;
	bool locate(int displayPosition, const float rows[16], Key& k, int& city, int& ring);
	void checkLoad();
	PlaceCounters m_c;
};

}  // namespace srvwonders
