// srv_extra_roads.cpp - FixRoadLayout's producer (ticket 4934). See srv_extra_roads.h.
// SPDX-License-Identifier: GPL-3.0-or-later
#include "srv_extra_roads.h"
#include "c5r/heightfield/heightfield.h"   // ticket 5850: the field's margin columns (marginLeft)
#include <algorithm>
#include <atomic>
#include <chrono>
#include <climits>
#include <cmath>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <iterator>
#include <set>
#include <sstream>

namespace srvextras {

namespace {

double NowMs()
{
	using namespace std::chrono;
	return duration<double, std::milli>(steady_clock::now().time_since_epoch()).count();
}

// half floats of the decal vertices (IEEE 754 binary16)
float HalfToFloat(uint16_t h)
{
	const uint32_t s = (uint32_t)(h & 0x8000) << 16, e = (h >> 10) & 0x1F, m = h & 0x3FF;
	uint32_t f;
	if(e == 0)
	{
		if(m == 0)
			f = s;
		else
		{   // subnormal
			float v = (float)m / 1024.0f / 16384.0f;
			return s ? -v : v;
		}
	}
	else if(e == 31)
		f = s | 0x7F800000u | (m << 13);
	else
		f = s | ((e + 112) << 23) | (m << 13);
	float out;
	memcpy(&out, &f, sizeof out);
	return out;
}

struct P2
{
	float x, y;
};

float SegDist2(P2 p, P2 a, P2 b)
{
	const float abx = b.x - a.x, aby = b.y - a.y, l2 = abx * abx + aby * aby;
	float t = l2 > 0 ? ((p.x - a.x) * abx + (p.y - a.y) * aby) / l2 : 0.0f;
	t = (std::max)(0.0f, (std::min)(1.0f, t));
	const float dx = p.x - (a.x + abx * t), dy = p.y - (a.y + aby * t);
	return dx * dx + dy * dy;
}

bool InTri(P2 p, P2 a, P2 b, P2 c)
{
	const float d1 = (p.x - b.x) * (a.y - b.y) - (a.x - b.x) * (p.y - b.y);
	const float d2 = (p.x - c.x) * (b.y - c.y) - (b.x - c.x) * (p.y - c.y);
	const float d3 = (p.x - a.x) * (c.y - a.y) - (c.x - a.x) * (p.y - a.y);
	const bool neg = d1 < 0 || d2 < 0 || d3 < 0, pos = d1 > 0 || d2 > 0 || d3 > 0;
	return !(neg && pos);
}

}  // namespace

// Ticket 5192 (fork #44; research/05 extras.md X3.21): the improvement types drawn as a fort or a citadel, by art define
// (ICvImprovementInfo1::GetArtDefineTag is the interface's only pure getter of an improvement's name, D30; the pattern of
// server/src/render/srv_farm_ids.h). Written by the feed's DLL side at every snapshot (::SrvRoadHubImprovementTagSeen,
// before SrvFeed::EndSnapshot, so the first table the producer reads after a load has them), read by RoadMapFromTable on
// the render thread. Ids are only added (several types with one art define all count); a server serves one game database
// [I: a mod set change restarts the EXE and with it the server].
const char* const kFortArtTag = "ART_DEF_IMPROVEMENT_FORT";
const char* const kCitadelArtTag = "ART_DEF_IMPROVEMENT_CITADEL";
static std::mutex g_hubMx;
static std::vector<uint8_t> g_hubIds;   // index: ImprovementTypes; 1: drawn as a fort or a citadel
const int kMaxHubImprovementId = 4096;  // a bound on the table, far above any database (VP 5.5: under 200 improvements)

roadsx::LayoutOptions ProductRoadStyle()
{
	roadsx::LayoutOptions o;
	o.style = roadsx::Style::Line;   // round 2, variant (e) (D212): candidates.py "line_wide_merge"
	o.filletRadius = 22.0f;
	o.mergeLength = 22.0f;
	return o;   // every other parameter at the generator's default (leafCurve 14, subStep 2.5, stubLength 16, priority 0.7)
}

void ConnectionLookOf(int value, float& width, bool& lanes, float& laneHalf, float& laneCentre)
{
	// the owner's three widths beside stock's, and two lanes at 1x, 1.5x and 1.75x (ticket 0807, MC #19459); ticket 5853
	// (fork #119): 7, two lanes each as wide as 5's (half width 0.6 x the band's) with 4's gap (0.4 x the band's half
	// width): outer edges at 1.4x, each lane's half width 3/7 and its centre 4/7 of that
	static const float kWidth[8] = {1.0f, 1.25f, 1.5f, 1.75f, 1.0f, 1.5f, 1.75f, 1.4f};
	const int v = (std::min)(7, (std::max)(0, value));
	width = kWidth[v];
	lanes = v >= 4;
	laneHalf = v == 7 ? 3.0f / 7.0f : roadsx::kLaneHalf;
	laneCentre = v == 7 ? 4.0f / 7.0f : roadsx::kLaneCentre;
}

void ConnectionLookOf(int value, float& width, bool& lanes)
{
	float laneHalf, laneCentre;
	ConnectionLookOf(value, width, lanes, laneHalf, laneCentre);
}

roadsx::LayoutOptions RoadStyleFor(const RoadLayoutChoice& c)
{
	roadsx::LayoutOptions o = ProductRoadStyle();
	// ticket 0807: the city connections' look, under either layout (5853: with the lanes' shape)
	ConnectionLookOf(c.roadConn, o.connectionWidth[0], o.connectionLanes[0], o.connectionLaneHalf[0], o.connectionLaneCentre[0]);
	ConnectionLookOf(c.railConn, o.connectionWidth[1], o.connectionLanes[1], o.connectionLaneHalf[1], o.connectionLaneCentre[1]);
	if(c.layout != 2)
		return o;   // layout 1 (and anything else: the tidy layout)
	o.connect = roadsx::Connect::All;   // part 1 (c7c6738a1): every pair of neighbouring route plots joined
	const int j = (std::min)(3, (std::max)(0, c.junction));
	o.junction = j == 1 ? roadsx::Junction::Cross : j == 2 ? roadsx::Junction::Ring : j == 3 ? roadsx::Junction::Rosette
	                                                                                    : roadsx::Junction::Through;
	o.lineJitter = (float)(std::min)(7, (std::max)(0, c.jitter));   // part 1b (f2c903ddb): at most 7 (roads.md 4f)
	return o;
}

std::string RoadLayoutChoiceText(const RoadLayoutChoice& c)
{
	std::string s;
	const roadsx::LayoutOptions o = RoadStyleFor(c);
	if(c.layout != 2)
		s = "layout 1 (tidy, variant (e))";
	else
	{
		char b[128];
		_snprintf_s(b, sizeof(b), _TRUNCATE, "layout 2 (all connections), junction %s, jitter %d", roadsx::junctionName(o.junction),
		            (int)o.lineJitter);
		s = b;
	}
	if(c.roadConn || c.railConn)
	{   // ticket 0807: only when a connection look is chosen (the line stays as it was otherwise)
		char b[160];
		_snprintf_s(b, sizeof(b), _TRUNCATE, "; city connections: roads %.2fx%s, railroads %.2fx%s", o.connectionWidth[0],
		            o.connectionLanes[0] ? " two lanes" : "", o.connectionWidth[1], o.connectionLanes[1] ? " two lanes" : "");
		s += b;
	}
	if(!c.pillageAtOnce)   // ticket 0892: only when off (the line stays as it was at the default)
		s += "; pillaged routes as stock (FixPillageAtOnce 0: the look of the load)";
	if(c.clearance)   // ticket 4936: only when on
		s += "; RoadClearance 1 (pass points kept off the improvement and resource models the model tap shows)";
	return s;
}

bool RoadMapFromTable(const std::vector<SrvFeed::PlotRecord>& rec, uint32_t width, uint32_t height, bool wrapX,
                      roadsx::MapIn& out)
{
	out = roadsx::MapIn();
	if(!width || !height || width > roadsx::kMaxPlotsPerAxis || height > roadsx::kMaxPlotsPerAxis ||
	   rec.size() != (size_t)width * height)
		return false;
	bool anyFow = false;
	for(const SrvFeed::PlotRecord& r : rec)
		anyFow = anyFow || (r.fow & 1);
	std::vector<uint8_t> hubIds;   // ticket 5192: the fort and citadel types published so far
	{
		std::lock_guard<std::mutex> lk(g_hubMx);
		hubIds = g_hubIds;
	}
	out.width = width;
	out.height = height;
	out.wrapX = wrapX;   // marginLeft: 0 here; the producer sets the field's (ticket 5850, FieldMarginLeft)
	out.plots.resize(rec.size());
	for(size_t i = 0; i < rec.size(); ++i)
	{
		const SrvFeed::PlotRecord& r = rec[i];
		if(anyFow && !(r.fow & 1))
			continue;   // not revealed to the active team: the EXE lays no route there either
		roadsx::Band band = roadsx::bandFromFeed(r.route, r.routeState, r.flags);
		// ticket 5146 ([Extras] RoadConnectionAnyOwner; extras.md X3.16): a plain road / railroad the feed marked as on
		// some player's connection (flags bit 5, set only while the extra is in effect) takes the connection band, as a
		// plot of route state 6 / 7 does; a pillaged one keeps its pillaged band
		if(r.flags & SrvFeed::kPlotFlagConnectionAnyOwner)
			band = band == roadsx::kBandRoad ? roadsx::kBandRoadTrade : band == roadsx::kBandRail ? roadsx::kBandRailTrade : band;
		out.plots[i].band = (uint8_t)band;
		out.plots[i].city = (r.flags & 16) ? roadsx::kHubCity : roadsx::kHubNone;
		// ticket 5192 (fork #44): a fort or citadel on a route plot is a hub as a city is (its neighbours' roads join it),
		// but no connection end, no cityStop. Only on a route plot: the route comes only from GameplayPlotStateChange, and
		// the same event gives the improvement (srv_feed.h), so it is the improvement the active team has revealed there,
		// pillaged or not. A fort without its own road is not joined: the game has no route on it to draw.
		if(band != roadsx::kBandNone && !out.plots[i].city && r.improvement >= 0 && (size_t)r.improvement < hubIds.size() &&
		   hubIds[(size_t)r.improvement])
			out.plots[i].city = roadsx::kHubFort;
	}
	// ticket 5241 (fork #57): the river crossings, so no road is drawn through a river bed (LayoutOptions::riverGap). The
	// feed's own edges of each plot (riverEdges, only where it read them: known bit 2; a record without them, as in a scene
	// bundle recorded before ticket 0631, gives none and the layout stays as before): bit 0 W of river = the east edge
	// (direction 0), bit 1 NW of river = the south-east edge (5), bit 2 NE of river = the south-west edge (4); each set on
	// both plots of the edge. Ticket 5763 (fork #103): on every route plot of the edge, also where the plot across has no
	// route (until then only between two route plots, so the road of a connection that goes on by river was never led on to
	// the river, riverDeadEnd). The crossings (riverCuts) read drawn edges only, both plots a route: unchanged.
	for(uint32_t y = 0; y < height; ++y)
		for(uint32_t x = 0; x < width; ++x)
		{
			const size_t i = (size_t)y * width + x;
			const SrvFeed::PlotRecord& r = rec[i];
			if(!(r.known & SrvFeed::kPlotKnownRiverEdges) || !(r.riverEdges & 7u))
				continue;
			static const int kDirOfBit[3] = {0, 5, 4};
			for(int b = 0; b < 3; ++b)
			{
				int nx, ny;
				const int d = kDirOfBit[b];
				if(!(r.riverEdges & (1u << b)) || !roadsx::neighbour(out, (int)x, (int)y, d, nx, ny))
					continue;
				roadsx::PlotIn& q = out.plots[(size_t)ny * width + nx];
				if(out.plots[i].band != roadsx::kBandNone)
					out.plots[i].river = (uint8_t)(out.plots[i].river | (1u << d));
				if(q.band != roadsx::kBandNone)
					q.river = (uint8_t)(q.river | (1u << ((d + 3) % 6)));
			}
		}
	MarkLakeShores(rec, out);
	return true;
}

// Ticket 5851 (fork #103; research/05 extras.md X3.27): the DLL's river network takes every lake in as a node
// (CvMap::CalculateRivers / CreateRiverFrom: all six sides of a lake plot, and the shore side of each land plot next to it,
// get one river id, shared with every river that runs into the lake), so its connection search steps from a route plot on
// a lake's shore to another route plot on that network two or more plots away (CvAStar.cpp
// AddCityConnectionRiverConnections). The feed has no lake bit, so the lakes are found here as the DLL finds them: a body of
// water plots (plot type 3, ocean, joined over hex edges: CvMap::calculateLandmasses' PT_LANDMASS_CONNECTION) of fewer than
// MIN_WATER_SIZE_FOR_OCEAN plots (CvLandmass::isLake; 10 in the game's GlobalDefines.xml, a row Vox Populi 5.5.1 leaves
// alone). Fog is not read: the bodies are the map's, as the DLL's are. Each route plot gets bit d where its neighbour in
// direction d is such a lake. A plot whose type the feed has not read counts as land.
void MarkLakeShores(const std::vector<SrvFeed::PlotRecord>& rec, roadsx::MapIn& out)
{
	const size_t n = out.plots.size();
	if(rec.size() != n || !n)
		return;
	bool anyRoute = false;
	for(const roadsx::PlotIn& p : out.plots)
		anyRoute = anyRoute || p.band != roadsx::kBandNone;
	if(!anyRoute)
		return;
	const int kPlotOcean = 3;   // PlotTypes PLOT_OCEAN (lakes are water plots of that type)
	std::vector<int32_t> body(n, -1);   // per water plot: its body's id (its first plot); -1 land
	std::vector<uint8_t> lake(n, 0);
	std::vector<uint32_t> stack, members;
	for(size_t s = 0; s < n; ++s)
	{
		if(rec[s].plotType != kPlotOcean || body[s] >= 0)
			continue;
		members.clear();
		stack.assign(1, (uint32_t)s);
		body[s] = (int32_t)s;
		while(!stack.empty())
		{
			const uint32_t i = stack.back();
			stack.pop_back();
			members.push_back(i);
			for(int d = 0; d < roadsx::kDirs; ++d)
			{
				int nx, ny;
				if(!roadsx::neighbour(out, (int)(i % out.width), (int)(i / out.width), d, nx, ny))
					continue;
				const size_t j = (size_t)ny * out.width + nx;
				if(rec[j].plotType == kPlotOcean && body[j] < 0)
				{
					body[j] = (int32_t)s;
					stack.push_back((uint32_t)j);
				}
			}
		}
		if(members.size() < (size_t)kMinWaterSizeForOcean)
			for(uint32_t i : members)
				lake[i] = 1;
	}
	for(size_t i = 0; i < n; ++i)
	{
		roadsx::PlotIn& p = out.plots[i];
		if(p.band == roadsx::kBandNone)
			continue;
		for(int d = 0; d < roadsx::kDirs; ++d)
		{
			int nx, ny;
			if(roadsx::neighbour(out, (int)(i % out.width), (int)(i / out.width), d, nx, ny) &&
			   lake[(size_t)ny * out.width + nx])
				p.lake = (uint8_t)(p.lake | (1u << d));
		}
	}
}

std::string RoadSpanText(const roadsx::MapIn& m)
{
	std::string s;
	size_t n = 0;
	for(const roadsx::PlotIn& p : m.plots)
		n += (p.band != roadsx::kBandNone || p.city) ? 1 : 0;
	char head[96];
	_snprintf_s(head, sizeof(head), _TRUNCATE, "%s%u %u %d %zu", kRoadStateForm, m.width, m.height, m.wrapX ? 1 : 0, n);
	s = head;
	for(size_t i = 0; i < m.plots.size(); ++i)
	{
		const roadsx::PlotIn& p = m.plots[i];
		if(p.band == roadsx::kBandNone && !p.city)
			continue;
		char b[64];
		if(p.lake)   // ticket 5851: the lake shores as a fifth field, only where there are any (the river field may be 0)
			_snprintf_s(b, sizeof(b), _TRUNCATE, " %zu:%u:%u:%u:%u", i, (unsigned)p.band, (unsigned)p.city, (unsigned)p.river,
			            (unsigned)p.lake);
		else if(p.river)   // ticket 5241: the river edges as a fourth field, only where there are any (older texts unchanged)
			_snprintf_s(b, sizeof(b), _TRUNCATE, " %zu:%u:%u:%u", i, (unsigned)p.band, (unsigned)p.city, (unsigned)p.river);
		else
			_snprintf_s(b, sizeof(b), _TRUNCATE, " %zu:%u:%u", i, (unsigned)p.band, (unsigned)p.city);
		s += b;
	}
	return s;
}

bool ParseRoadSpanText(const std::string& text, roadsx::MapIn& out, std::string& why)
{
	out = roadsx::MapIn();
	if(text.compare(0, strlen(kRoadStateForm), kRoadStateForm) != 0)
		return why = std::string("not of the form \"") + kRoadStateForm + "...\"", false;
	std::istringstream in(text.substr(strlen(kRoadStateForm)));
	long long w = -1, h = -1, wrap = -1, n = -1;
	if(!(in >> w >> h >> wrap >> n) || w < 1 || h < 1 || w > roadsx::kMaxPlotsPerAxis || h > roadsx::kMaxPlotsPerAxis ||
	   (wrap != 0 && wrap != 1) || n < 0 || n > w * h)
		return why = "the header (W H WRAP N) is missing or out of range", false;
	roadsx::MapIn m;
	m.width = (uint32_t)w;
	m.height = (uint32_t)h;
	m.wrapX = wrap == 1;
	m.plots.resize((size_t)(w * h));
	long long last = -1;
	for(long long k = 0; k < n; ++k)
	{
		std::string tok;
		if(!(in >> tok))
			return why = "fewer plots than N", false;
		long long i = -1;
		unsigned band = 99, city = 99, river = 0, lake = 0;
		char c1 = 0, c2 = 0, c3 = 0, c4 = 0, extra = 0;
		// ticket 5241: i:band:city or i:band:city:river (the river edges, 1 .. 63; texts before it have three fields);
		// ticket 5851: i:band:city:river:lake (the lake shores, 1 .. 63; the river field 0 .. 63 then)
		const int got = sscanf_s(tok.c_str(), "%lld%c%u%c%u%c%u%c%u%c", &i, &c1, 1, &band, &c2, 1, &city, &c3, 1, &river, &c4, 1,
		                         &lake, &extra, 1);
		if(!((got == 5 && c1 == ':' && c2 == ':') || (got == 7 && c1 == ':' && c2 == ':' && c3 == ':') ||
		     (got == 9 && c1 == ':' && c2 == ':' && c3 == ':' && c4 == ':')))
			return why = "a plot entry is not i:band:city[:river[:lake]]: '" + tok + "'", false;
		if(i <= last || i >= w * h)
			return why = "a plot index is outside the map or out of order: '" + tok + "'", false;
		if(band >= roadsx::kBandCount || city > roadsx::kHubFort)   // ticket 5192: 2 a fort or citadel (bundles before it: 0 / 1)
			return why = "a band or city mark is out of range: '" + tok + "'", false;
		if((got == 7 && (river == 0 || river > 63)) || (got == 9 && river > 63))
			return why = "a river mark is out of range: '" + tok + "'", false;
		if(got == 9 && (lake == 0 || lake > 63))
			return why = "a lake mark is out of range: '" + tok + "'", false;
		last = i;
		m.plots[(size_t)i].band = (uint8_t)band;
		m.plots[(size_t)i].city = (uint8_t)city;
		m.plots[(size_t)i].river = (uint8_t)river;
		m.plots[(size_t)i].lake = (uint8_t)lake;
	}
	std::string rest;
	if(in >> rest)
		return why = "more plots than N", false;
	out = std::move(m);
	return true;
}

uint32_t FieldMarginLeft(const float worldRect[4], bool haveWorld, bool wrapX, uint32_t mapW)
{
	if(!haveWorld || wrapX || !mapW || !worldRect || !(worldRect[2] >= 0.0f))
		return 0;
	const double cols = ((double)worldRect[2] + 1.0) / 64.0;
	const double want = (double)mapW + c5r::heightfield::marginCols(false);
	return std::fabs(cols - want) < 0.01 ? c5r::heightfield::marginLeft(false) : 0u;
}

int32_t PlotAtSample(float sx, float sy, uint32_t mapW, uint32_t mapH, uint32_t marginLeft)
{
	sx -= 64.0f * (float)marginLeft;   // ticket 5850: into the frame of plot column 0 (the centres of roadsx::plotCentre(x, y))
	const int y0 = (int)std::floor((sy - 128.0f) / 64.0f + 0.5f);
	int32_t best = -1;
	float bd = 1e30f;
	for(int y = y0 - 1; y <= y0 + 1; ++y)
	{
		if(y < 0 || (uint32_t)y >= mapH)
			continue;
		const int x = (int)std::floor((sx - 32.0f - 32.0f * (float)(y & 1)) / 64.0f + 0.5f);
		for(int xx = x - 1; xx <= x + 1; ++xx)
		{
			if(xx < 0 || (uint32_t)xx >= mapW)
				continue;
			float cx, cy;
			roadsx::plotCentre(xx, y, cx, cy);
			const float dx = sx - cx, dy = (sy - cy) * roadsx::kIsoY;
			const float d = dx * dx + dy * dy;
			if(d < bd)
			{
				bd = d;
				best = (int32_t)((uint32_t)y * mapW + (uint32_t)xx);
			}
		}
	}
	return best;
}

c5r::Status StockRouteClear::build(const c5r::decal::DecalSet& tap, const std::vector<SrvFeed::PlotRecord>& plots, uint32_t mapW,
                                   uint32_t mapH, float band, uint32_t marginLeft)
{
	m_w = m_h = m_wpr = 0;
	m_bits.clear();
	cellsCleared = cellsKept = 0;
	routeCurves = plotsCleared = plotsKept = 0;
	const float* wr = tap.worldRect;
	if(!(std::isfinite(wr[2]) && std::isfinite(wr[3])) || wr[2] < 0 || wr[3] < 0)
		return c5r::Status::fail(c5r::Err::BadLayout, "StockRouteClear: the tap's world rectangle is not finite");
	if(!(band >= 0 && band <= 16))
		return c5r::Status::fail(c5r::Err::BadLayout, "StockRouteClear: band outside 0 .. 16");
	if(!mapW || !mapH || plots.size() != (size_t)mapW * mapH)
		return c5r::Status::fail(c5r::Err::BadLayout, "StockRouteClear: no plot table of the map's size");
	const uint32_t w = ((uint32_t)wr[2] >> 1) + 1, h = ((uint32_t)wr[3] >> 1) + 1;
	if(w > 16384 || h > 16384)
		return c5r::Status::fail(c5r::Err::BadLayout, "StockRouteClear: more than 16384 cells on an axis");
	const uint32_t wpr = (w + 63) / 64;
	std::vector<uint64_t> bits((size_t)wpr * h, 0), kept((size_t)wpr * h, 0);
	std::set<int32_t> pc, pk;
	const float iy = roadsx::kIsoY;
	for(const c5r::decal::Decal& d : tap.decals)
	{
		if(!roadsx::isTapRouteCurve(tap, d))
			continue;
		if((uint64_t)d.firstVertex + d.vertexCount > tap.vertices.size() || d.vertexCount % 3)
			return c5r::Status::fail(c5r::Err::BadLayout, "StockRouteClear: a route curve's vertex run is outside the set");
		routeCurves++;
		const float rw = d.rect[2] - d.rect[0], rh = d.rect[3] - d.rect[1];
		for(uint32_t t = 0; t < d.vertexCount; t += 3)
		{
			P2 v[3];
			for(int k = 0; k < 3; ++k)
			{
				const c5r::decal::DecalVertex& dv = tap.vertices[d.firstVertex + t + k];
				v[k].x = d.rect[0] + HalfToFloat(dv.px) * rw;
				v[k].y = (d.rect[1] + HalfToFloat(dv.py) * rh) * iy;   // iso
			}
			const float x0 = (std::min)((std::min)(v[0].x, v[1].x), v[2].x) - band;
			const float x1 = (std::max)((std::max)(v[0].x, v[1].x), v[2].x) + band;
			const float y0 = ((std::min)((std::min)(v[0].y, v[1].y), v[2].y) - band) / iy;
			const float y1 = ((std::max)((std::max)(v[0].y, v[1].y), v[2].y) + band) / iy;
			if(!(std::isfinite(x0) && std::isfinite(x1) && std::isfinite(y0) && std::isfinite(y1)))
				continue;
			const int32_t c0 = (std::max)(0, (int32_t)std::floor(x0 / 2)), c1 = (std::min)((int32_t)w - 1, (int32_t)std::ceil(x1 / 2));
			const int32_t r0 = (std::max)(0, (int32_t)std::floor(y0 / 2)), r1 = (std::min)((int32_t)h - 1, (int32_t)std::ceil(y1 / 2));
			const float b2 = band * band;
			for(int32_t row = r0; row <= r1; ++row)
				for(int32_t col = c0; col <= c1; ++col)
				{
					const P2 p{2.0f * col, 2.0f * row * iy};
					if(!(InTri(p, v[0], v[1], v[2]) || SegDist2(p, v[0], v[1]) <= b2 || SegDist2(p, v[1], v[2]) <= b2 ||
					     SegDist2(p, v[2], v[0]) <= b2))
						continue;
					const size_t wi = (size_t)row * wpr + ((uint32_t)col >> 6);
					const uint64_t bit = uint64_t(1) << (col & 63);
					if((bits[wi] | kept[wi]) & bit)
						continue;
					const int32_t pi = PlotAtSample(2.0f * col, 2.0f * row, mapW, mapH, marginLeft);
					const bool bare = pi >= 0 && plots[(size_t)pi].improvement < 0 && !(plots[(size_t)pi].flags & 16);
					if(bare)
					{
						bits[wi] |= bit;
						cellsCleared++;
						pc.insert(pi);
					}
					else
					{
						kept[wi] |= bit;
						cellsKept++;
						if(pi >= 0)
							pk.insert(pi);
					}
				}
		}
	}
	m_w = w;
	m_h = h;
	m_wpr = wpr;
	m_bits.swap(bits);
	plotsCleared = (uint32_t)pc.size();
	plotsKept = (uint32_t)pk.size();
	return c5r::Status::Ok();
}

bool StockRouteClear::cell(int32_t col, int32_t row) const
{
	if(col < 0 || row < 0 || (uint32_t)col >= m_w || (uint32_t)row >= m_h)
		return false;
	return (m_bits[(size_t)row * m_wpr + ((uint32_t)col >> 6)] >> (col & 63)) & 1;
}

uint8_t StockRouteClear::bitsAt(float worldX, float worldY) const
{
	const c5r::forest::CutCell c = c5r::forest::cutCell(worldX, worldY, m_ox, m_oy);
	return cell(c.col, c.row) ? roadsx::kRoadFootprintBit : 0;
}

// ---- the producer ----

// Ticket 5173: set when the first producer is made (the scene makes one only under RoadLayout 1 or 2) and never cleared:
// from then on the feed's plot reads mark city plots (flags bit 4) for the hub rule (::SrvRoadCityMarks below).
static std::atomic<bool> g_cityMarks(false);

// ticket 4940: the layout chosen by the configuration's parser (RoadLayoutChoiceSlot, srv_extras.h), read once
RoadLayoutProducer::RoadLayoutProducer()
    : m_choice(RoadLayoutChoiceSlot()), m_style(RoadStyleFor(RoadLayoutChoiceSlot())), m_decals(std::make_shared<const roadsx::RoadDecals>())
{
	g_cityMarks.store(true);   // ticket 5173
	if(m_choice.clearance)
	{   // ticket 4936: the model layer posts the footprints from now on (a new epoch: nothing of an earlier producer)
		ArmClearance(true);
		m_fpArmed = true;
		m_fpTaps0 = ClearanceTaps();
		m_style.clearanceMemo = std::make_shared<roadsx::ClearanceMemo>();   // the worker's alone (its productions)
	}
}

BridgePlaceResult RoadBridgePlacer::place(const float rowsIn[16], const uint8_t* vb, size_t bytes, uint32_t stride) const
{
	BridgePlaceResult r;
	if(!rowsIn)
		return r;
	memcpy(r.rows, rowsIn, sizeof(r.rows));
	roadsx::BridgeFit fit;
	if(!roadsx::fitBridgeMesh(vb, bytes, stride, fit).ok())
	{
		r.fitFailed = true;
		return r;
	}
	const roadsx::BridgePlacement p = roadsx::placeBridge(m_in, m_net, m_style, rowsIn, fit, m_ox, m_oy);
	r.move = p.action == roadsx::BridgeAction::Move ? BridgeMove::Move
	                                                : (p.action == roadsx::BridgeAction::Drop ? BridgeMove::Drop : BridgeMove::Keep);
	r.byEnds = p.byEnds;
	r.edgeKey = p.edgeKey;
	r.edgeDist = p.edgeDist;
	r.shift = p.shift;
	r.turnDeg = p.turnDeg;
	memcpy(r.rows, p.rows, sizeof(r.rows));
	return r;
}

RoadLayoutProducer::~RoadLayoutProducer()
{
	withdrawBridges();
	if(m_fpArmed)
		ArmClearance(false);   // ticket 4936: the layer stops posting
	{
		std::lock_guard<std::mutex> lk(m_mx);
		m_stop = true;
	}
	m_cv.notify_all();
	if(m_worker.joinable())
		m_worker.join();
}

void RoadLayoutProducer::say(const char* fmt, ...) const
{
	if(!m_log)
		return;
	char buf[1024];
	va_list ap;
	va_start(ap, fmt);
	_vsnprintf_s(buf, sizeof(buf), _TRUNCATE, fmt, ap);
	va_end(ap);
	m_log(m_logCtx, buf);
}

void RoadLayoutProducer::setWorld(const float worldRect[4], uint32_t loadSeq, bool wrapX, float cutOx, float cutOy)
{
	if(!worldRect)
		return;
	const bool newLoad = !m_haveWorld || loadSeq != m_loadSeq;
	m_ox = cutOx;
	m_oy = cutOy;
	if(newLoad)
	{
		loads++;
		m_loadSeq = loadSeq;
		m_decals = std::make_shared<const roadsx::RoadDecals>();
		m_haveDecals = false;
		m_decalsVersion++;
		m_pending = false;
		m_firstSwitch = false;
		m_pendingRects.clear();
		m_madePillaged.clear();   // ticket 0892: a load makes every route afresh, with the state it has then
		m_lastTap.reset();
		m_cacheTap.reset();
		m_cacheOut.reset();
		m_reqTap.reset();   // ticket 4934 W1: a compose of the last load still on the worker is dropped as stale (loadSeq)
		endHold();   // a hold of the last load ends (composeReady is true until this load's first production)
		if(m_footprint || m_clear)
		{
			m_footprint.reset();
			m_clear.reset();
			m_cutVersion++;
		}
		m_clearTap = nullptr;
		m_clearTapGen = 0xFFFFFFFFu;
		withdrawBridges();   // ticket 0808: the EXE's bridges as tapped until this load's first production
		if(m_fpArmed)
		{   // ticket 4936: a load's footprints start afresh: a new epoch (the layer posts every model again), the table in force
			// and the waiting job dropped (a job or result of the last load still on the worker is stale by its loadSeq)
			ArmClearance(true);
			m_style.clearance.reset();
			m_style.clearanceMemo = std::make_shared<roadsx::ClearanceMemo>();   // a job of the last load keeps its own
			m_fpRouteHash = 0;
			m_fpDrops.clear();
			m_fpFeed.clear();
			std::lock_guard<std::mutex> lk(m_mx);
			m_fpJob.reset();
		}
	}
	else if(m_bridges && (m_bridges->ox() != cutOx || m_bridges->oy() != cutOy))
	{
		const std::shared_ptr<const RoadBridgePlacer> b = m_bridges;
		publishBridges(b->input(), b->network());   // the same production in the field's new frame
	}
	memcpy(m_worldRect, worldRect, sizeof(m_worldRect));
	m_wrap = wrapX;   // a restored input keeps its recorded wrap (m_in is not read from a table then)
	m_haveWorld = true;
	m_dirty = true;
	if(m_frozen)   // ticket 5850: a restored input on this field (its table is the recorded one)
		m_in.marginLeft = FieldMarginLeft(m_worldRect, true, m_in.wrapX, m_in.width);
	if(newLoad)
	{
		say("roadlayout: field of load %u (%.0f x %.0f samples, wrap %d)%s; %s", loadSeq, worldRect[2] + 1.0f, worldRect[3] + 1.0f,
		    wrapX ? 1 : 0, m_frozen ? ": the restored input" : "", RoadLayoutChoiceText(m_choice).c_str());   // 4940: the layout
		readTable("a new load");
		if(m_in.marginLeft)
			say("roadlayout: load %u: the map does not wrap: its plots lie %u columns into the field (ticket 5850)", loadSeq,
			    m_in.marginLeft);
	}
}

bool RoadLayoutProducer::readTable(const char* why)
{
	if(m_frozen || !m_table)
		return false;
	rereads++;
	m_table(m_rec, m_tableGen, m_w, m_h);
	m_haveTable = m_w && m_h && m_rec.size() == (size_t)m_w * m_h;
	roadsx::MapIn now;
	const bool mapOk = m_haveTable && RoadMapFromTable(m_rec, m_w, m_h, m_wrap, now);
	if(mapOk)
		now.marginLeft = FieldMarginLeft(m_worldRect, m_haveWorld, m_wrap, m_w);   // ticket 5850
	if(!mapOk)
	{
		if(!m_rec.empty())
		{
			tableErrors++;
			if(loudDue(tableErrors))
				say("LOUD: roadlayout: the plot table holds %zu records for %ux%u (%s; %lld so far): the roads in force are kept",
				    m_rec.size(), m_w, m_h, why, (long long)tableErrors);
		}
		m_haveTable = false;
		return false;
	}
	if(m_fpArmed)
	{   // ticket 4936: a plot whose improvement or resource changed (built, removed, pillaged, repaired) drops its footprints;
		// the models standing there now are posted again by the layer only if new, so they come back from the next frames
		std::vector<uint64_t> feed(m_rec.size());
		for(size_t i = 0; i < m_rec.size(); ++i)
		{
			const SrvFeed::PlotRecord& p = m_rec[i];
			feed[i] = (uint64_t)(uint16_t)p.improvement | ((uint64_t)(uint16_t)p.resource << 16) | ((uint64_t)(p.flags & 2u) << 31) |
			          ((uint64_t)(uint8_t)p.improvementState << 40);
		}
		if(m_fpFeed.size() == feed.size())
			for(size_t i = 0; i < feed.size(); ++i)
				if(feed[i] != m_fpFeed[i])
					m_fpDrops.push_back((uint32_t)i);
		m_fpFeed.swap(feed);
	}
	latchPillage(now);
	bool same = now.width == m_in.width && now.height == m_in.height && now.wrapX == m_in.wrapX && now.marginLeft == m_in.marginLeft &&
	            now.plots.size() == m_in.plots.size();
	for(size_t i = 0; same && i < now.plots.size(); ++i)
		same = now.plots[i].band == m_in.plots[i].band && now.plots[i].city == m_in.plots[i].city &&
		       now.plots[i].river == m_in.plots[i].river;   // ticket 5241: river edges read after the first table
	for(size_t i = 0; same && i < now.plots.size(); ++i)
		same = now.plots[i].lake == m_in.plots[i].lake;   // ticket 5851: a lake's shore changes with a new route plot on it
	if(same)
		return false;
	uint32_t n = 0, forts = 0, riverSides = 0;
	for(const roadsx::PlotIn& p : now.plots)
	{
		n += p.band != roadsx::kBandNone ? 1 : 0;
		forts += p.city == roadsx::kHubFort ? 1 : 0;
		for(int d = 0; d < 6; ++d)
			riverSides += (p.river >> d) & 1u;
	}
	m_in.width = now.width;
	m_in.height = now.height;
	m_in.wrapX = now.wrapX;
	m_in.marginLeft = now.marginLeft;   // ticket 5850
	m_in.plots.swap(now.plots);
	m_dirty = true;
	char hubs[192] = "";   // ticket 5192: only when there is one (the line as before otherwise)
	if(forts)
		_snprintf_s(hubs, sizeof(hubs), _TRUNCATE, "; %u forts and citadels on roads as hubs (ticket 5192)", forts);
	if(riverSides)   // ticket 5241: only when there is one. Ticket 5763: the marked sides, an edge with a route on both sides two
	{
		char rv[80];
		_snprintf_s(rv, sizeof(rv), _TRUNCATE, "; %u river sides of route plots (tickets 5241, 5763)", riverSides);
		strncat_s(hubs, sizeof(hubs), rv, _TRUNCATE);
	}
	if(pillageHeld)
		say("roadlayout: plot table read (%s): %ux%u generation %u, %u route plots (changed); %u held at the load's pillaged "
		    "state (FixPillageAtOnce 0)%s", why, m_w, m_h, m_tableGen, n, pillageHeld, hubs);
	else
		say("roadlayout: plot table read (%s): %ux%u generation %u, %u route plots (changed)%s", why, m_w, m_h, m_tableGen, n, hubs);
	return true;
}

void RoadLayoutProducer::latchPillage(roadsx::MapIn& now)
{
	// Ticket 0892 (D328): FixPillageAtOnce 0 is stock's rule, as the farm fields' (0891): each route plot keeps the pillaged
	// state the first table read of this load that held its route saw; a pillage in play keeps the intact band, a repair the
	// pillaged one, until the next load. 1 (the default): the bands as read. A plot that loses its route is made afresh when
	// it gets one again.
	pillageHeld = 0;
	if(m_choice.pillageAtOnce)
	{
		m_madePillaged.clear();
		return;
	}
	if(m_madePillaged.size() != now.plots.size())
		m_madePillaged.assign(now.plots.size(), (int8_t)-1);
	for(size_t i = 0; i < now.plots.size(); ++i)
	{
		const roadsx::Band b = (roadsx::Band)now.plots[i].band;
		if(b == roadsx::kBandNone)
		{
			m_madePillaged[i] = -1;
			continue;
		}
		const bool pillagedNow = roadsx::isPillaged(b);
		if(m_madePillaged[i] < 0)
			m_madePillaged[i] = pillagedNow ? 1 : 0;
		const bool made = m_madePillaged[i] == 1;
		if(made != pillagedNow)
		{
			now.plots[i].band = (uint8_t)(made ? roadsx::pillagedBand(b) : roadsx::intactBand(b));
			pillageHeld++;
		}
	}
}

bool RoadLayoutProducer::onBatch(const SrvFeed::Batch& b)
{
	bool reread = !m_haveTable ? b.width && b.height : b.snapshotGen != m_tableGen;
	const char* why = "a new snapshot";
	for(const SrvFeed::Event& e : b.events)
	{
		if(e.kind == SrvFeed::kSnapshot)
			reread = true;
		else if(e.kind == SrvFeed::kOverflow)
		{
			overflows++;
			reread = true;
			why = "an overflow";
		}
	}
	if(b.dropped > m_lastDropped)
	{
		if(!reread)
			overflows++;
		reread = true;
		why = "dropped events";
	}
	m_lastDropped = b.dropped;
	if(!m_haveWorld)
		return false;   // the first field's setWorld reads the table
	if(reread)
		return readTable(why);
	if(!b.changedPlots.empty() && m_haveTable)
	{   // a patch: the whole table again (a route's pieces depend on its neighbours; the bands are compared)
		plotChanges++;
		return readTable("changed plots");
	}
	return false;
}

void RoadLayoutProducer::Produce(const Job& j, Result& r)
{
	const double t0 = NowMs();
	r.st = roadsx::produce(j.in, j.style, r.net, r.decals);
	r.ms = NowMs() - t0;
	r.in = j.in;
	r.loadSeq = j.loadSeq;
	if(!r.st.ok())
		return;
	const double t1 = NowMs();
	std::shared_ptr<roadsx::RoadFootprint> fp(new roadsx::RoadFootprint());
	fp->setFrame(j.ox, j.oy);
	r.footprintSt = fp->build(j.in, r.decals, j.worldRect, j.margin, &j.style);   // 0807: the connections' drawn width
	r.footprintMs = NowMs() - t1;
	if(r.footprintSt.ok())
		r.footprint = std::move(fp);
}

void RoadLayoutProducer::loadRubbleFrom(RoadsFileFn read)
{
	if(!read)
		return;
	m_rubblePending = true;   // productions wait for it (refresh)
	if(!m_opt.threaded)
	{
		std::unique_ptr<RubbleResult> r(new RubbleResult());
		ReadRubble(read, *r);
		takeRubble(std::move(r));
		return;
	}
	startWorker();
	std::lock_guard<std::mutex> lk(m_mx);
	m_rubbleRead = read;
	m_cv.notify_all();
}

void RoadLayoutProducer::ReadRubble(const RoadsFileFn& read, RubbleResult& r)
{
	const double t0 = NowMs();
	std::vector<uint8_t> bytes;
	std::string why;
	if(!read(roadsx::kRouteTextures[0], bytes, r.origin, why))
		r.st = c5r::Status::fail(c5r::Err::NotFound, std::string(roadsx::kRouteTextures[0]) + " not read: " + why);
	else
	{
		r.bytes = bytes.size();
		std::shared_ptr<roadsx::RubbleSilhouettes> s(new roadsx::RubbleSilhouettes());
		r.st = roadsx::rubbleSilhouettesFromDds(bytes.data(), bytes.size(), *s);
		if(r.st.ok())
			r.sil = std::move(s);
	}
	r.ms = NowMs() - t0;
}

void RoadLayoutProducer::takeRubble(std::unique_ptr<RubbleResult> r)
{
	if(!r)
		return;
	m_rubblePending = false;
	rubbleLoads++;
	lastRubbleMs = r->ms;
	if(!r->sil)
	{
		rubbleErrors++;
		say("LOUD: roadlayout: no rubble silhouettes (%s, %.1f ms): pillaged routes' rubble stamps drawn with the keep-outs alone "
		    "(a faint patch of the route height texture may show around them)",
		    r->st.str().c_str(), r->ms);
		return;
	}
	const roadsx::RubbleSilhouettes& s = *r->sil;
	say("roadlayout: rubble silhouettes from %s (%zu bytes, %ux%u %s, %.1f ms): road %ux%u cells (%zu + %zu lines), railroad "
	    "%ux%u (%zu + %zu)",
	    r->origin.c_str(), r->bytes, s.width, s.height, s.format.c_str(), r->ms, s.band[0].cols, s.band[0].rows,
	    s.band[0].uLines.size(), s.band[0].vLines.size(), s.band[1].cols, s.band[1].rows, s.band[1].uLines.size(),
	    s.band[1].vLines.size());
	m_style.rubble = r->sil;
	m_dirty = true;   // a production in force was made without them
}

// ---- ticket 4936: RoadClearance's footprints ----

bool RoadLayoutProducer::FootprintOfPost(const ClearancePost& p, uint32_t w, uint32_t h, bool wrap, float ox, float oy, uint32_t& plot,
                                         float anchor[2], std::vector<float>& hull, uint32_t marginLeft)
{
	hull.clear();
	if(!p.pts || !w || !h)
		return false;
	const ClearancePoints& pts = *p.pts;
	const size_t nv = pts.xyz.size() / 3;
	const bool skinned = !pts.bone.empty();
	if(!nv || pts.xyz.size() % 3 || (skinned ? (pts.bone.size() != nv || p.rows.size() != 384) : p.rows.size() != 16))
		return false;
	const float* r = p.rows.data();
	for(float v : p.rows)
		if(!std::isfinite(v))
			return false;
	// the anchor: a rigid instance's origin (row 3), a skinned one's first bone's translation
	float ax = skinned ? r[3] : r[12], ay = skinned ? r[7] : r[13];
	std::vector<float> xy;
	xy.reserve(nv * 2);
	for(size_t i = 0; i < nv; ++i)
	{
		const float vx = pts.xyz[3 * i], vy = pts.xyz[3 * i + 1], vz = pts.xyz[3 * i + 2];
		float x, y;
		if(skinned)
		{
			const float* b = r + 12 * (pts.bone[i] & 31);
			x = b[0] * vx + b[1] * vy + b[2] * vz + b[3];
			y = b[4] * vx + b[5] * vy + b[6] * vz + b[7];
		}
		else
		{
			x = vx * r[0] + vy * r[4] + vz * r[8] + r[12];
			y = vx * r[1] + vy * r[5] + vz * r[9] + r[13];
		}
		if(!std::isfinite(x) || !std::isfinite(y))
			return false;
		xy.push_back(x + ox);
		xy.push_back(y + oy);
	}
	ax += ox;
	ay += oy;
	// a wrapped map: the anchor into the map's x range, the hull with it
	float shift = 0.0f;
	if(wrap)
	{
		const float period = 64.0f * (float)w;
		float wx = std::fmod(ax, period);
		if(wx < 0)
			wx += period;
		shift = wx - ax;
	}
	// ticket 5850: a map that does not wrap has the field's 2 margin columns west of plot column 0
	const int32_t pl = PlotAtSample(ax + shift, ay / roadsx::kIsoY, w, h, marginLeft);
	if(pl < 0)
		return false;
	if(shift != 0.0f)
		for(size_t i = 0; i < xy.size(); i += 2)
			xy[i] += shift;
	plot = (uint32_t)pl;
	anchor[0] = ax + shift;
	anchor[1] = ay;
	roadsx::convexHull(xy.data(), xy.size() / 2, hull);
	return hull.size() >= 6;
}

void RoadLayoutProducer::runFootprints(FootprintJob& j, FootprintResult& r)
{
	const double t0 = NowMs();
	r.loadSeq = j.loadSeq;
	r.posts = j.posts.size();
	FootprintStore& s = m_fpStore;
	if(s.loadSeq != j.loadSeq || s.w != j.w || s.h != j.h)
	{   // a new load (or map): nothing of the last one
		s.hulls.clear();
		s.loadSeq = j.loadSeq;
		s.w = j.w;
		s.h = j.h;
	}
	std::sort(j.drops.begin(), j.drops.end());
	j.drops.erase(std::unique(j.drops.begin(), j.drops.end()), j.drops.end());
	for(uint32_t d : j.drops)
	{
		const FootprintKey lo = {d, 0, 0, INT32_MIN, INT32_MIN, 0};
		auto it = s.hulls.lower_bound(lo);
		bool any = false;
		while(it != s.hulls.end() && it->first.plot == d)
		{
			it = s.hulls.erase(it);
			any = true;
		}
		if(any)
			r.dropped++;
	}
	std::vector<float> hull, joined;
	for(const ClearancePost& p : j.posts)
	{
		uint32_t plot = 0;
		float anchor[2];
		if(!FootprintOfPost(p, j.w, j.h, j.wrap, j.ox, j.oy, plot, anchor, hull, j.marginLeft))
		{
			r.bad++;
			continue;
		}
		const bool skinned = !p.pts->bone.empty();
		FootprintKey k;
		k.plot = plot;
		k.file = p.file;
		k.part = p.part;
		// a rigid model by its anchor (a quarter iso sample); a skinned one (an animal that moves) once per plot and part: the
		// hull of every pose seen
		k.ax = skinned ? 0 : (int32_t)std::lround(anchor[0] * 4.0f);
		k.ay = skinned ? 0 : (int32_t)std::lround(anchor[1] * 4.0f);
		k.kind = p.kind == kClearCity ? (uint8_t)roadsx::kHullCity : (uint8_t)roadsx::kHullModel;
		auto it = s.hulls.find(k);
		if(it != s.hulls.end())
		{
			if(!skinned || it->second.poses >= kSkinnedPoses)
				continue;   // the same model again, or an animal whose footprint is made (its first poses)
			joined = it->second.pts;
			joined.insert(joined.end(), hull.begin(), hull.end());
			roadsx::convexHull(joined.data(), joined.size() / 2, it->second.pts);
			it->second.poses++;
			continue;
		}
		if(s.hulls.size() >= roadsx::kMaxClearanceHulls)
		{
			r.overflow++;
			continue;
		}
		FootprintStore::Hull fh;
		fh.pts = hull;
		s.hulls.emplace(k, fh);
	}
	std::vector<roadsx::FootprintIn> in;
	in.reserve(s.hulls.size());
	for(const auto& kv : s.hulls)
	{
		roadsx::FootprintIn f;
		f.plot = kv.first.plot;
		f.points = kv.second.pts;
		f.kind = kv.first.kind;
		in.push_back(std::move(f));
	}
	r.kept = (uint32_t)s.hulls.size();
	std::shared_ptr<roadsx::Clearance> t = std::make_shared<roadsx::Clearance>();
	r.st = roadsx::buildClearance(j.w, j.h, in, *t);
	if(r.st.ok())
		r.table = std::move(t);
	r.ms = NowMs() - t0;
}

uint64_t RoadLayoutProducer::clearRouteHash() const
{
	// the footprints the rule reads: those on route plots and on plots beside one (roads::Clearance; hullsNear reads the
	// neighbours' too)
	const std::shared_ptr<const roadsx::Clearance>& t = m_style.clearance;
	uint64_t h = 1469598103934665603ull;
	if(!t || t->width != m_in.width || t->height != m_in.height || m_in.plots.empty())
		return 0;
	auto add = [&h](const void* p, size_t n) {
		const uint8_t* b = (const uint8_t*)p;
		for(size_t i = 0; i < n; ++i)
		{
			h ^= b[i];
			h *= 1099511628211ull;
		}
	};
	for(size_t k = 0; k < t->plots.size(); ++k)
	{
		const uint32_t i = t->plots[k];
		const int x = (int)(i % m_in.width), y = (int)(i / m_in.width);
		bool route = m_in.plots[i].band != roadsx::kBandNone;
		for(int d = 0; d < roadsx::kDirs && !route; ++d)
		{
			int nx, ny;
			if(roadsx::neighbour(m_in, x, y, d, nx, ny) && m_in.plots[(size_t)ny * m_in.width + nx].band != roadsx::kBandNone)
				route = true;
		}
		if(!route)
			continue;
		add(&i, sizeof(i));
		if(t->hullKind.size() == t->hulls() && t->firstHull[k + 1] > t->firstHull[k])
			add(&t->hullKind[t->firstHull[k]], t->firstHull[k + 1] - t->firstHull[k]);
		const uint32_t p0 = t->hullStart[t->firstHull[k]], p1 = t->hullStart[t->firstHull[k + 1]];
		if(p1 > p0)
			add(&t->points[2 * (size_t)p0], (size_t)(p1 - p0) * 2 * sizeof(float));
	}
	return h;
}

void RoadLayoutProducer::queueFootprints()
{
	if(!m_fpArmed || !m_haveWorld || m_in.plots.empty())
		return;   // until the map is known the posts wait in the slot (bounded; the layer posts a refused one again)
	std::vector<ClearancePost> posts;
	uint64_t taps = 0;
	TakeClearance(posts, taps);
	clearTaps = taps >= m_fpTaps0 ? taps - m_fpTaps0 : 0;   // this producer's (the slot counts for the program)
	if(!m_fpDrops.empty())
		ArmClearance(true);   // a new epoch: the layer posts what stands there now again (the store keeps the rest once each)
	if(posts.empty() && m_fpDrops.empty())
		return;
	clearPosts += (int64_t)posts.size();
	clearDropPlots += (int64_t)m_fpDrops.size();
	std::unique_ptr<FootprintJob> j(new FootprintJob());
	j->posts = std::move(posts);
	j->drops.swap(m_fpDrops);
	j->loadSeq = m_loadSeq;
	j->w = m_in.width;
	j->h = m_in.height;
	j->wrap = m_in.wrapX;
	j->marginLeft = m_in.marginLeft;   // ticket 5850
	j->ox = m_ox;
	j->oy = m_oy;
	if(!m_opt.threaded)
	{
		std::unique_ptr<FootprintResult> r(new FootprintResult());
		runFootprints(*j, *r);
		takeFootprints(std::move(r));
		return;
	}
	startWorker();
	std::lock_guard<std::mutex> lk(m_mx);
	if(m_fpJob && m_fpJob->loadSeq == j->loadSeq)
	{   // appended, never replaced: a waiting job's posts and drops stay
		m_fpJob->posts.insert(m_fpJob->posts.end(), std::make_move_iterator(j->posts.begin()), std::make_move_iterator(j->posts.end()));
		m_fpJob->drops.insert(m_fpJob->drops.end(), j->drops.begin(), j->drops.end());
		m_fpJob->ox = j->ox;
		m_fpJob->oy = j->oy;
	}
	else
		m_fpJob = std::move(j);
	m_cv.notify_all();
}

void RoadLayoutProducer::takeFootprints(std::unique_ptr<FootprintResult> r)
{
	if(!r)
		return;
	if(r->loadSeq != m_loadSeq)
	{
		staleResults++;
		return;
	}
	clearJobs++;
	lastClearJobMs = r->ms;
	clearBadPosts += r->bad;
	clearOverflow += r->overflow;
	if(!r->st.ok() || !r->table)
	{
		footprintErrors++;
		if(loudDue(footprintErrors))
			say("LOUD: roadlayout: the model footprints were not kept (%s); the clearance table in force stays (%lld so far)",
			    r->st.str().c_str(), (long long)footprintErrors);
		return;
	}
	m_style.clearance = r->table;
	const uint64_t h = clearRouteHash();
	if(h != m_fpRouteHash)
	{   // the footprints on or beside route plots changed: the roads are laid out again (the production path, X3.9a)
		m_fpRouteHash = h;
		m_dirty = true;
		clearRelays++;
		const double now = NowMs();
		if(now - m_fpLineMs >= kClearLineMs)
		{   // one line at most every 10 s (the first at once); the re-lays between are counted in it
			say("roadlayout: clearance: %u model footprints on %zu plots (from %zu posts, %u not placed, %u past the bound, %u plots "
			    "dropped), %.2f ms on the %s; the roads are laid out again (%lld re-lays since the last line)",
			    r->kept, r->table->plots.size(), r->posts, r->bad, r->overflow, r->dropped, r->ms, m_opt.threaded ? "worker" : "render thread",
			    (long long)m_fpLinesHeld + 1);
			m_fpLineMs = now;
			m_fpLinesHeld = 0;
		}
		else
			m_fpLinesHeld++;
	}
}

bool RoadLayoutProducer::refresh()
{
	m_refreshes++;   // ticket 4934 W1: one a loop iteration (the hold's poll count)
	bool changed = takeResult();
	if(m_opt.threaded && takeCompose())
		changed = true;   // ticket 4934 W1: the composed set of the pair in force arrived: the scene hands it to the residency
	{   // a clear mask finished on the worker
		std::unique_ptr<ClearResult> cr;
		{
			std::lock_guard<std::mutex> lk(m_mx);
			cr = std::move(m_clearResult);
		}
		takeClear(std::move(cr));
	}
	if(m_rubblePending)
	{   // ticket 0979: the albedo's silhouettes read on the worker
		std::unique_ptr<RubbleResult> rr;
		{
			std::lock_guard<std::mutex> lk(m_mx);
			rr = std::move(m_rubbleResult);
		}
		takeRubble(std::move(rr));
	}
	if(m_haveWorld && !m_haveTable && !m_frozen && m_table)
		readTable("the table was not there yet");   // until the first table arrives (the player's: after the fog's first read)
	if(m_fpArmed)
	{   // ticket 4936: the footprints made on the worker (the table in force; a change on route plots asks for a production),
		// then the model layer's new posts (and the feed's drops) to the worker
		std::unique_ptr<FootprintResult> fr;
		{
			std::lock_guard<std::mutex> lk(m_mx);
			fr = std::move(m_fpResult);
		}
		takeFootprints(std::move(fr));
		queueFootprints();
	}
	if(m_fpArmed && !m_fpNoTapSaid && m_haveDecals && clearTaps == 0)
	{   // ticket 4936: one line, once: without the model tap's frames the rule has nothing to keep the roads off
		const double now = NowMs();
		if(m_fpNoTapFrom < 0)
			m_fpNoTapFrom = now;
		if(now - m_fpNoTapFrom >= clearNoTapMs)
		{
			m_fpNoTapSaid = true;
			say("roadlayout: RoadClearance 1: no model tap frame %.0f s after the roads (the model tap runs only with ServerLandmarks "
			    "= 1): the roads keep clear of no model until one comes",
			    (now - m_fpNoTapFrom) / 1000.0);
		}
	}
	if(m_rubblePending)
		return changed;   // ticket 0979: no production before the silhouettes are in (one file read, on the worker)
	if(!m_dirty || !m_haveWorld || m_in.plots.empty())
		return changed;
	m_dirty = false;
	std::unique_ptr<Job> job(new Job());
	job->in = m_in;
	job->style = m_style;
	job->loadSeq = m_loadSeq;
	memcpy(job->worldRect, m_worldRect, sizeof(job->worldRect));
	job->ox = m_ox;
	job->oy = m_oy;
	job->margin = m_opt.footprintMargin;
	if(m_opt.threaded)
	{
		startWorker();
		std::lock_guard<std::mutex> lk(m_mx);
		m_job = std::move(job);   // a newer input replaces a queued one
		m_cv.notify_all();
		return changed;
	}
	std::unique_ptr<Result> r(new Result());
	Produce(*job, *r);
	{
		std::lock_guard<std::mutex> lk(m_mx);
		m_result = std::move(r);
	}
	return takeResult() || changed;
}

void RoadLayoutProducer::startWorker()
{
	if(m_running)
		return;
	m_running = true;
	m_worker = std::thread([this]() { workerLoop(); });
}

void RoadLayoutProducer::workerLoop()
{
	for(;;)
	{
		std::unique_ptr<Job> job;
		std::unique_ptr<ClearJob> cj;
		std::unique_ptr<ComposeJob> kj;
		std::unique_ptr<FootprintJob> fj;
		std::vector<std::shared_ptr<const c5r::decal::DecalSet>> retire;
		RoadsFileFn rubble;
		{
			std::unique_lock<std::mutex> lk(m_mx);
			m_cv.wait(lk, [this]() { return m_stop || m_job || m_clearJob || m_rubbleRead || m_composeJob || !m_retire.empty() || m_fpJob; });
			if(m_stop)
				return;
			rubble = std::move(m_rubbleRead);   // ticket 0979: first (productions wait for it)
			m_rubbleRead = nullptr;
			// ticket 4934 W1: the compose next: the scene holds the tap's and the roads' changes until it is in (12-24 ms on
			// the huge save), while a production (20-50 ms) or a clear mask (85-240 ms) holds nothing; then the sets a
			// taken compose replaced are let go (here, not on the render thread)
			if(!rubble)
				kj = std::move(m_composeJob);
			if(!rubble && !kj)
				retire.swap(m_retire);
			// ticket 4936: the footprints before a production (a production then takes the newest table)
			if(!rubble && !kj && retire.empty())
				fj = std::move(m_fpJob);
			if(!rubble && !kj && retire.empty() && !fj)
				job = std::move(m_job);
			if(!rubble && !kj && retire.empty() && !fj && !job)
				cj = std::move(m_clearJob);
			m_working = true;
		}
		if(fj)
		{
			std::unique_ptr<FootprintResult> fr(new FootprintResult());
			runFootprints(*fj, *fr);   // m_fpStore: the worker's alone
			fj.reset();
			{
				std::lock_guard<std::mutex> lk(m_mx);
				if(m_fpResult)
					staleResults++;   // a result not taken yet: the newer table holds everything it held
				m_fpResult = std::move(fr);
				m_working = false;
			}
			m_cv.notify_all();
			continue;
		}
		if(!retire.empty())
		{
			retire.clear();   // the last owner frees them here
			{
				std::lock_guard<std::mutex> lk(m_mx);
				m_working = false;
			}
			m_cv.notify_all();
			continue;
		}
		if(kj)
		{
			std::unique_ptr<ComposeResult> kr(new ComposeResult());
			Compose(*kj, *kr);
			kj.reset();   // the job's references go here, on the worker (W1: the old tap set's last owner may be this job)
			{
				std::lock_guard<std::mutex> lk(m_mx);
				if(m_composeResult)
					staleResults++;
				m_composeResult = std::move(kr);
				m_working = false;
			}
			m_cv.notify_all();
			continue;
		}
		if(rubble)
		{
			std::unique_ptr<RubbleResult> rr(new RubbleResult());
			ReadRubble(rubble, *rr);
			{
				std::lock_guard<std::mutex> lk(m_mx);
				m_rubbleResult = std::move(rr);
				m_working = false;
			}
			m_cv.notify_all();
			continue;
		}
		if(cj)
		{   // the EXE's route cells to clear (a tap set's), then the next job
			std::unique_ptr<ClearResult> cr(new ClearResult());
			BuildClear(*cj, *cr);
			{
				std::lock_guard<std::mutex> lk(m_mx);
				if(m_clearResult)
					staleResults++;
				m_clearResult = std::move(cr);
				m_working = false;
			}
			m_cv.notify_all();
			continue;
		}
		std::unique_ptr<Result> r(new Result());
		Produce(*job, *r);
		{
			std::lock_guard<std::mutex> lk(m_mx);
			if(m_result)
				staleResults++;
			m_result = std::move(r);
			m_working = false;
		}
		m_cv.notify_all();
	}
}

bool RoadLayoutProducer::takeResult()
{
	std::unique_ptr<Result> r;
	{
		std::lock_guard<std::mutex> lk(m_mx);
		r = std::move(m_result);
	}
	if(!r)
		return false;
	if(r->loadSeq != m_loadSeq)
	{
		staleResults++;
		return false;
	}
	lastProduceMs = r->ms;
	if(!r->st.ok())
	{
		productionErrors++;
		const std::string e = r->st.str();
		if(loudDue(productionErrors) || e != m_lastErr)
			say("LOUD: roadlayout: the roads were not laid out (%s); the %zu road decals in force are kept (%lld so far)", e.c_str(),
			    m_decals->decals.size(), (long long)productionErrors);
		m_lastErr = e;
		return false;
	}
	roadsx::RoadChange ch;
	const c5r::Status cs = roadsx::roadChange(*m_decals, r->decals, ch);
	if(!cs.ok())
	{
		productionErrors++;
		say("LOUD: roadlayout: the change of a production was not computed (%s); every road decal's tile is re-baked", cs.str().c_str());
		for(const c5r::decal::Decal& d : m_decals->decals)
		{
			c5r::decal::DecalRect rr;
			memcpy(rr.v, d.rect, sizeof(rr.v));
			ch.rects.push_back(rr);
		}
		for(const c5r::decal::Decal& d : r->decals.decals)
		{
			c5r::decal::DecalRect rr;
			memcpy(rr.v, d.rect, sizeof(rr.v));
			ch.rects.push_back(rr);
		}
	}
	const bool first = !m_haveDecals;
	const bool changed = first || !ch.rects.empty();
	lastRoutePlots = r->net.routePlots;
	lastRejected = r->net.rejected;
	if(m_fpArmed)
	{   // ticket 4936: what the rule did in this production (a line when it changed)
		const roadsx::ClearanceStats& cst = r->decals.clearance;
		lastClearance = cst;
		if(cst.plots != m_fpLastLogged[0] || cst.hit != m_fpLastLogged[1] || cst.moved != m_fpLastLogged[2] || cst.unresolved != m_fpLastLogged[3])
		{
			m_fpLastLogged[0] = cst.plots;
			m_fpLastLogged[1] = cst.hit;
			m_fpLastLogged[2] = cst.moved;
			m_fpLastLogged[3] = cst.unresolved;
			say("roadlayout: clearance: %u route plots with model footprints, %u crossed by the strips as laid, %u pass points moved "
			    "(at most %.1f iso samples, %u tried, %u from the memo), %u still within reach (the nearest kept), %u city plots left alone",
			    cst.plots, cst.hit, cst.moved, cst.maxShift, cst.candidates, cst.memoHits, cst.unresolved, cst.skippedCity);
		}
	}
	// the footprint for the trees, replaced only when its cells changed
	lastFootprintMs = r->footprintMs;
	if(!r->footprint)
	{
		footprintErrors++;
		if(loudDue(footprintErrors))
			say("LOUD: roadlayout: the roads' cut footprint was not built (%s); the one in force is kept (%lld so far)",
			    r->footprintSt.str().c_str(), (long long)footprintErrors);
	}
	else if(!m_footprint || m_footprint->hash() != r->footprint->hash())
	{
		r->footprint->setGeneration(++m_cutVersion);
		footprints++;
		say("roadlayout: footprint %llu: %llu cells of 2 x 2 samples under the roads (%u x %u cells, %.2f ms)", (unsigned long long)m_cutVersion,
		    (unsigned long long)r->footprint->cellsSet(), r->footprint->width(), r->footprint->height(), r->footprintMs);
		m_footprint = std::move(r->footprint);
	}
	if(changed || !m_bridges)
		publishBridges(r->in, r->net);   // ticket 0808: the EXE's bridges onto this production's river crossings
	if(!changed)
		return false;
	m_decals = std::make_shared<const roadsx::RoadDecals>(std::move(r->decals));   // moved, not copied (W1)
	m_haveDecals = true;
	m_decalsVersion++;
	productions++;
	// the change: every decal that differs; the load's first production also replaces the tap's route curves the residency
	// baked until now (takeDecalChanges adds their rectangles from the newest tap set)
	m_pendingRects.insert(m_pendingRects.end(), ch.rects.begin(), ch.rects.end());
	m_pending = true;
	if(first)
		m_firstSwitch = true;
	say("roadlayout: %u route plots -> %zu decals (%zu vertices), %u edges left out by the ring rule, %zu decals changed on %zu plots, "
	    "%.2f ms on the %s",
	    r->net.routePlots, m_decals->decals.size(), m_decals->vertices.size(), r->net.rejected, ch.rects.size(), ch.plots.size(), r->ms,
	    m_opt.threaded ? "worker" : "render thread");
	return true;
}

void RoadLayoutProducer::BuildClear(const ClearJob& j, ClearResult& r)
{
	const double t0 = NowMs();
	r.mask.reset(new StockRouteClear());
	r.mask->setFrame(j.ox, j.oy);
	r.st = r.mask->build(*j.tap, j.plots, j.w, j.h, j.band, j.marginLeft);
	r.ms = NowMs() - t0;
	r.tapGen = j.tap->generation;
	r.loadSeq = j.loadSeq;
}

void RoadLayoutProducer::takeClear(std::unique_ptr<ClearResult> r)
{
	if(!r)
		return;
	if(r->loadSeq != m_loadSeq)
	{
		staleResults++;
		return;
	}
	lastClearMs = r->ms;
	if(!r->st.ok())
	{
		clearErrors++;
		if(loudDue(clearErrors))
			say("LOUD: roadlayout: the EXE's route cells were not marked (%s); the clear mask in force is kept (%lld so far)",
			    r->st.str().c_str(), (long long)clearErrors);
		return;
	}
	const StockRouteClear& c = *r->mask;
	r->mask->setGeneration(++m_cutVersion);
	clearBuilds++;
	say("roadlayout: tap set generation %u: the EXE's route cells to clear: %llu cells on %u plots from %u route curves; %llu cells "
	    "on %u plots kept (an improvement or a city), %.2f ms on the %s",
	    r->tapGen, (unsigned long long)c.cellsCleared, c.plotsCleared, c.routeCurves, (unsigned long long)c.cellsKept, c.plotsKept, r->ms,
	    m_opt.threaded ? "worker" : "render thread");
	m_clear = std::move(r->mask);
}

void RoadLayoutProducer::publishBridges(const roadsx::MapIn& m, const roadsx::Network& n)
{
	m_bridges = std::make_shared<const RoadBridgePlacer>(m, n, m_style, m_ox, m_oy, (uint64_t)(++bridgePlacers));
	SetBridgePlacer(m_bridges);
	say("roadlayout: bridges: placer %lld in force (the EXE's road and rail bridges onto this layout's river crossings; %u route "
	    "plots, frame %.1f %.1f)",
	    (long long)bridgePlacers, n.routePlots, m_ox, m_oy);
}

void RoadLayoutProducer::withdrawBridges()
{
	if(!m_bridges)
		return;
	if(GetBridgePlacer() == m_bridges)
		SetBridgePlacer(nullptr);
	m_bridges.reset();
}

bool RoadLayoutProducer::busy() const
{
	std::lock_guard<std::mutex> lk(m_mx);
	return m_job != nullptr || m_result != nullptr || m_clearJob != nullptr || m_clearResult != nullptr || m_working ||
	       m_rubbleRead != nullptr || m_rubbleResult != nullptr || m_composeJob != nullptr || m_composeResult != nullptr ||
	       !m_retire.empty() || m_fpJob != nullptr || m_fpResult != nullptr;
}

bool RoadLayoutProducer::settle(double ms)
{
	const double t0 = NowMs();
	refresh();   // an input not yet handed to the worker goes now
	for(int round = 0; round < 4; ++round)
	{   // ticket 0979: a second round when the first one only brought the rubble silhouettes (the production follows them);
		// ticket 4936: another when a footprint result asked for a production
		for(;;)
		{
			{
				std::unique_lock<std::mutex> lk(m_mx);
				if(!m_job && !m_clearJob && !m_rubbleRead && !m_composeJob && !m_working && !m_fpJob)
					break;
				m_cv.wait_for(lk, std::chrono::milliseconds(20));
			}
			if(NowMs() - t0 > ms)
				return false;
		}
		const bool held = m_rubblePending;
		refresh();
		bool more;
		{
			std::lock_guard<std::mutex> lk(m_mx);
			more = m_job || m_fpJob || m_fpResult || m_result;
		}
		if(!held && !more)
			break;
	}
	return true;
}

std::shared_ptr<const c5r::decal::DecalSet> RoadLayoutProducer::composeDecals(const std::shared_ptr<const c5r::decal::DecalSet>& tap)
{
	composes++;
	if(!tap)
		return tap;
	m_lastTap = tap;
	if(!m_haveDecals)
	{   // no production in force yet (the first one of a load runs on the worker): the tap's set as it is, stock's roads
		// and stock's cut lanes, rather than a moment without roads
		composesBeforeFirst++;
		return tap;
	}
	requestClear(tap);
	if(cacheFor(tap))
	{
		composeCached++;
		return m_cacheOut;
	}
	if(!m_opt.threaded)
		return composeHere(tap, "", false);   // the player and the tests: on this thread, as before 4934 W1
	// ticket 4934 W1 (extras.md X3.9a): queued on the worker; until it is in, the newest finished set (the scene holds the
	// changes meanwhile: composeReady), or the tap's set as it is when this load has none yet (as before the first production)
	requestCompose(tap);
	return m_cacheOut ? m_cacheOut : tap;
}

bool RoadLayoutProducer::cacheFor(const std::shared_ptr<const c5r::decal::DecalSet>& tap) const
{
	return m_cacheTap == tap && m_cacheVersion == m_decalsVersion && m_cacheOut;
}

void RoadLayoutProducer::requestCompose(const std::shared_ptr<const c5r::decal::DecalSet>& tap)
{
	if(m_reqTap == tap && m_reqVersion == m_decalsVersion && m_reqLoad == m_loadSeq)
		return;   // queued or running already
	std::unique_ptr<ComposeJob> j(new ComposeJob());
	j->tap = tap;
	j->roads = m_decals;
	j->version = m_decalsVersion;
	j->loadSeq = m_loadSeq;
	j->removeTapRoutes = m_opt.removeTapRoutes;
	m_reqTap = tap;
	m_reqVersion = m_decalsVersion;
	m_reqLoad = m_loadSeq;
	composeJobs++;
	startWorker();
	std::lock_guard<std::mutex> lk(m_mx);
	if(m_composeJob)
		composeStale++;   // a queued pair never started: replaced by the newer one
	m_composeJob = std::move(j);
	m_cv.notify_all();
}

void RoadLayoutProducer::Compose(const ComposeJob& j, ComposeResult& r)
{
	const double t0 = NowMs();
	std::shared_ptr<c5r::decal::DecalSet> out(new c5r::decal::DecalSet());
	r.st = roadsx::composeRoadSet(*j.tap, j.removeTapRoutes, *j.roads, *out, &r.cs);
	r.ms = NowMs() - t0;
	r.tap = j.tap;
	r.version = j.version;
	r.loadSeq = j.loadSeq;
	if(r.st.ok())
		r.out = std::move(out);
}

bool RoadLayoutProducer::takeCompose()
{
	std::unique_ptr<ComposeResult> r;
	{
		std::lock_guard<std::mutex> lk(m_mx);
		r = std::move(m_composeResult);
	}
	if(!r)
		return false;
	if(r->tap == m_reqTap && r->version == m_reqVersion && r->loadSeq == m_reqLoad)
		m_reqTap.reset();   // nothing outstanding: the next composeReady / composeDecals of another pair queues again
	if(r->loadSeq != m_loadSeq || r->version != m_decalsVersion || r->tap != m_lastTap || !m_haveDecals || cacheFor(r->tap))
	{   // another tap set, road version or load asked for since it was queued (or the hold's fallback composed it here)
		composeStale++;
		staleResults++;
		return false;
	}
	composeTaken++;
	lastComposeMs = r->ms;
	const bool held = endHold();
	char hold[96] = "";
	if(held)
		_snprintf_s(hold, sizeof(hold), _TRUNCATE, "; the changes held %lld polls, %.1f ms", (long long)lastHoldPolls, lastHoldMs);
	{   // the replaced cache goes to the worker to be let go (W1: freeing a huge composed set costs about 1 ms)
		std::lock_guard<std::mutex> lk(m_mx);
		if(m_cacheOut)
			m_retire.push_back(std::move(m_cacheOut));
		if(m_cacheTap)
			m_retire.push_back(std::move(m_cacheTap));
		m_cv.notify_all();
	}
	m_cacheTap = r->tap;
	m_cacheVersion = r->version;
	if(!r->st.ok())
	{   // as on the render thread: the tap's set as it is (cached for this pair: the same inputs fail the same way)
		composeErrors++;
		const std::string e = r->st.str();
		if(loudDue(composeErrors) || e != m_lastErr)
			say("LOUD: roadlayout: the road decals were not joined to the tap's set (generation %u, on the worker%s): %s; the tap's set "
			    "as it is (%lld so far)",
			    r->tap->generation, hold, e.c_str(), (long long)composeErrors);
		m_lastErr = e;
		m_cacheOut = r->tap;
		return true;
	}
	say("roadlayout: tap set generation %u: %u decals, %u route curves dropped, %u road decals added (%u vertices), %.2f ms on the "
	    "worker%s",
	    r->tap->generation, r->cs.tapDecals, r->cs.tapRemoved, r->cs.roadDecals, r->cs.roadVertices, r->ms, hold);
	m_cacheOut = r->out;
	return true;
}

bool RoadLayoutProducer::endHold()
{
	if(m_holdFrom < 0)
		return false;
	lastHoldPolls = m_refreshes - m_holdRefresh0;
	lastHoldMs = NowMs() - m_holdFrom;
	holdPollsMax = (std::max)(holdPollsMax, lastHoldPolls);
	holdPollsSum += lastHoldPolls;
	holdMsMax = (std::max)(holdMsMax, lastHoldMs);
	m_holdFrom = -1;
	return true;
}

bool RoadLayoutProducer::composeReady(const std::shared_ptr<const c5r::decal::DecalSet>& tap)
{
	if(!m_opt.threaded || !tap || !m_haveDecals)
		return true;   // composeDecals gives this tap's set at once (on this thread, or the tap's set before the first production)
	m_lastTap = tap;
	requestClear(tap);
	if(cacheFor(tap))
	{
		endHold();
		return true;
	}
	requestCompose(tap);
	const double now = NowMs();
	if(m_holdFrom < 0)
	{
		m_holdFrom = now;
		m_holdRefresh0 = m_refreshes;
		composeHolds++;
	}
	if(now - m_holdFrom < m_opt.composeHoldMs)
		return false;
	// the bound (lead-0454, 2026-12-01): never hold the scene's changes on a stalled or busy worker
	composeFallbacks++;
	const double heldMs = now - m_holdFrom;
	const int64_t polls = m_refreshes - m_holdRefresh0;
	endHold();
	say("LOUD: roadlayout: the compose of tap set generation %u (roads version %llu) was not back from the worker after %.0f ms (%lld "
	    "polls, bound %.0f ms): composed on the render thread instead, the held changes go on (%lld so far)",
	    tap->generation, (unsigned long long)m_decalsVersion, heldMs, (long long)polls, m_opt.composeHoldMs, (long long)composeFallbacks);
	composeHere(tap, " on the render thread after a hold", true);
	return true;
}

std::shared_ptr<const c5r::decal::DecalSet> RoadLayoutProducer::composeHere(const std::shared_ptr<const c5r::decal::DecalSet>& tap,
                                                                          const char* where, bool cacheFailure)
{
	const double t0 = NowMs();
	std::shared_ptr<c5r::decal::DecalSet> out(new c5r::decal::DecalSet());
	roadsx::ComposeStats cs;
	const c5r::Status st = roadsx::composeRoadSet(*tap, m_opt.removeTapRoutes, *m_decals, *out, &cs);
	lastComposeMs = NowMs() - t0;
	if(!st.ok())
	{
		composeErrors++;
		const std::string e = st.str();
		if(loudDue(composeErrors) || e != m_lastErr)
			say("LOUD: roadlayout: the road decals were not joined to the tap's set (generation %u%s): %s; the tap's set as it is (%lld so far)",
			    tap->generation, where, e.c_str(), (long long)composeErrors);
		m_lastErr = e;
		if(cacheFailure)
		{   // threaded (the hold's fallback): this pair is answered, not composed again at every poll
			m_cacheTap = tap;
			m_cacheVersion = m_decalsVersion;
			m_cacheOut = tap;
		}
		return tap;
	}
	say("roadlayout: tap set generation %u: %u decals, %u route curves dropped, %u road decals added (%u vertices), %.2f ms%s",
	    tap->generation, cs.tapDecals, cs.tapRemoved, cs.roadDecals, cs.roadVertices, lastComposeMs, where);
	m_cacheTap = tap;
	m_cacheVersion = m_decalsVersion;
	m_cacheOut = out;
	return out;
}

void RoadLayoutProducer::requestClear(const std::shared_ptr<const c5r::decal::DecalSet>& tap)
{
	// the EXE's route cells to clear in the trees' cut (MC #7664), once per tap set and load
	if((tap.get() != m_clearTap || tap->generation != m_clearTapGen || m_clearLoad != m_loadSeq) && m_haveTable)
	{   // built on the worker (about 140 ms on the huge save: never on the render thread when threaded)
		std::unique_ptr<ClearJob> j(new ClearJob());
		j->tap = tap;
		j->plots = m_rec;
		j->w = m_w;
		j->h = m_h;
		j->band = m_opt.stockBand;
		j->ox = m_ox;
		j->oy = m_oy;
		j->marginLeft = FieldMarginLeft(m_worldRect, m_haveWorld, m_wrap, m_w);   // ticket 5850
		j->loadSeq = m_loadSeq;
		m_clearTap = tap.get();
		m_clearTapGen = tap->generation;
		m_clearLoad = m_loadSeq;
		if(m_opt.threaded)
		{
			startWorker();
			std::lock_guard<std::mutex> lk(m_mx);
			m_clearJob = std::move(j);   // a newer tap set replaces a queued one
			m_cv.notify_all();
		}
		else
		{
			std::unique_ptr<ClearResult> r(new ClearResult());
			BuildClear(*j, *r);
			takeClear(std::move(r));
		}
	}
}

bool RoadLayoutProducer::takeDecalChanges(std::vector<RoadsChange>& out)
{
	if(!m_pending)
		return false;
	RoadsChange c;
	c.generation = kRoadDecalGenBase + (++m_gen);
	c.previousGeneration = c.generation - 1;
	memcpy(c.worldRect, m_worldRect, sizeof(c.worldRect));
	c.rects.swap(m_pendingRects);
	if(m_firstSwitch && m_lastTap)
	{   // the tap's route curves leave the set with the first production: their tiles are baked again too
		for(const c5r::decal::Decal& d : m_lastTap->decals)
			if(roadsx::isTapRouteCurve(*m_lastTap, d))
			{
				c5r::decal::DecalRect rr;
				memcpy(rr.v, d.rect, sizeof(rr.v));
				c.rects.push_back(rr);
			}
	}
	m_firstSwitch = false;
	// the area tiles our decals reach (composeRoadSet marks them): every tile of a changed rectangle
	std::set<std::pair<int, int>> tiles;
	for(const c5r::decal::DecalRect& r : c.rects)
	{
		const int x0 = (int)std::floor(r.v[0] / 64.0f), x1 = (int)std::floor(r.v[2] / 64.0f);
		const int y0 = (int)std::floor(r.v[1] / 64.0f), y1 = (int)std::floor(r.v[3] / 64.0f);
		for(int y = (std::max)(0, y0); y <= y1; ++y)
			for(int x = (std::max)(0, x0); x <= x1; ++x)
				tiles.insert(std::make_pair(x, y));
	}
	for(const auto& t : tiles)
	{
		c5r::decal::TileOrigin o;
		o.x = t.first;
		o.y = t.second;
		c.areaTiles.push_back(o);
	}
	m_pending = false;
	out.push_back(std::move(c));
	decalChangesMade++;
	return true;
}

bool RoadLayoutProducer::spanState(std::string& text, std::string& why) const
{
	text.clear();
	if(!m_haveDecals)
		return why = "no road layout in force at the span's first frame (no plot table or no production yet)", false;
	text = RoadSpanText(m_in);
	return true;
}

bool RoadLayoutProducer::restoreSpanInput(const std::string& text, std::string& why)
{
	roadsx::MapIn in;
	if(!ParseRoadSpanText(text, in, why))
		return false;
	m_in = std::move(in);
	m_in.marginLeft = FieldMarginLeft(m_worldRect, m_haveWorld, m_in.wrapX, m_in.width);   // ticket 5850
	m_frozen = true;
	m_haveTable = false;
	m_dirty = true;
	uint32_t n = 0;
	for(const roadsx::PlotIn& p : m_in.plots)
		n += p.band != roadsx::kBandNone ? 1 : 0;
	say("roadlayout: the recorded input restored: %ux%u, %u route plots", m_in.width, m_in.height, n);
	return true;
}

void RoadLayoutProducer::totalsLine(char* out, size_t n) const
{
	if(!out || !n)
		return;
	_snprintf_s(out, n, _TRUNCATE,
	            "roadlayout totals: route_plots=%u decals=%zu loads=%lld rereads=%lld changes=%lld overflows=%lld productions=%lld "
	            "prod_err=%lld composes=%lld cached=%lld compose_err=%lld decal_changes=%lld table_err=%lld footprints=%lld "
	            "footprint_err=%lld footprint_cells=%llu clear_builds=%lld clear_err=%lld cells_cleared=%llu cells_kept=%llu "
	            "last_produce_ms=%.2f last_compose_ms=%.2f bridge_placers=%lld rubble_silhouettes=%d rubble_reads=%lld rubble_err=%lld "
	            "compose_jobs=%lld compose_taken=%lld compose_stale=%lld compose_fallbacks=%lld holds=%lld hold_polls_max=%lld "
	            "hold_polls_sum=%lld hold_ms_max=%.1f",
	            lastRoutePlots, m_decals->decals.size(), (long long)loads, (long long)rereads, (long long)plotChanges, (long long)overflows,
	            (long long)productions, (long long)productionErrors, (long long)composes, (long long)composeCached, (long long)composeErrors,
	            (long long)decalChangesMade, (long long)tableErrors, (long long)footprints, (long long)footprintErrors,
	            (unsigned long long)(m_footprint ? m_footprint->cellsSet() : 0), (long long)clearBuilds, (long long)clearErrors,
	            (unsigned long long)(m_clear ? m_clear->cellsCleared : 0), (unsigned long long)(m_clear ? m_clear->cellsKept : 0),
	            lastProduceMs, lastComposeMs, (long long)bridgePlacers, m_style.rubble ? 1 : 0, (long long)rubbleLoads,
	            (long long)rubbleErrors, (long long)composeJobs, (long long)composeTaken, (long long)composeStale, (long long)composeFallbacks,
	            (long long)composeHolds, (long long)holdPollsMax, (long long)holdPollsSum, holdMsMax);
	if(m_fpArmed)
	{   // ticket 4936: only with RoadClearance (the line stays as it was otherwise)
		const size_t used = strlen(out);
		const std::shared_ptr<const roadsx::Clearance>& t = m_style.clearance;
		_snprintf_s(out + used, n - used, _TRUNCATE,
		            " clear_taps=%llu clear_posts=%lld clear_jobs=%lld clear_relays=%lld clear_footprints=%zu clear_plots=%zu clear_bad=%lld clear_overflow=%lld "
		            "clear_drop_plots=%lld clear_job_ms=%.2f clear_route_plots=%u clear_hit=%u clear_moved=%u clear_unresolved=%u "
		            "clear_max_shift=%.1f clear_memo_hits=%u clear_candidates=%u",
		            (unsigned long long)clearTaps, (long long)clearPosts, (long long)clearJobs, (long long)clearRelays,
		            t ? t->hulls() : (size_t)0,
		            t ? t->plots.size() : (size_t)0, (long long)clearBadPosts, (long long)clearOverflow, (long long)clearDropPlots,
		            lastClearJobMs, lastClearance.plots, lastClearance.hit, lastClearance.moved, lastClearance.unresolved,
		            lastClearance.maxShift, lastClearance.memoHits, lastClearance.candidates);
	}
}

}  // namespace srvextras

// Ticket 5173 (fork #44; research/05 extras.md X3.19): whether the feed's plot reads mark city plots (PlotRecord flags bit
// 4, server/src/remote/srv_remote_feed.cpp declares and calls it on the DLL's thread): true once the server's road layout
// is in effect (a RoadLayoutProducer was made: RoadLayout 1 or 2). With RoadLayout 0 no producer is made, the feed asks
// the DLL nothing new and every record is as before. The scene makes the producer when it starts, before a game is loaded
// [I: the order of the render host's start and the load's snapshot, checked live by the feed's snapshot line]; one made
// later marks the cities from the next read of each plot on (the turn change's full refresh at the latest).
bool SrvRoadCityMarks();
bool SrvRoadCityMarks()
{
	return srvextras::g_cityMarks.load(std::memory_order_relaxed);
}

// Ticket 5192 (fork #44; extras.md X3.21): an improvement type's art define, as the feed's snapshot loop reads it for the
// farm (srv_remote_feed.cpp declares and calls it on the DLL's thread; no DLL call of its own): ART_DEF_IMPROVEMENT_FORT and
// ART_DEF_IMPROVEMENT_CITADEL make the type a hub for RoadMapFromTable. Always taken (a string compare per type and
// snapshot); only the road layout's producer (RoadLayout 1 or 2) reads it.
void SrvRoadHubImprovementTagSeen(int improvementId, const char* artDefineTag);
void SrvRoadHubImprovementTagSeen(int improvementId, const char* artDefineTag)
{
	if(improvementId < 0 || improvementId >= srvextras::kMaxHubImprovementId || !artDefineTag ||
	   (strcmp(artDefineTag, srvextras::kFortArtTag) != 0 && strcmp(artDefineTag, srvextras::kCitadelArtTag) != 0))
		return;
	std::lock_guard<std::mutex> lk(srvextras::g_hubMx);
	if(srvextras::g_hubIds.size() <= (size_t)improvementId)
		srvextras::g_hubIds.resize((size_t)improvementId + 1, 0);
	srvextras::g_hubIds[(size_t)improvementId] = 1;
}

// Ticket 5192: back to no fort or citadel type known (the tests).
void SrvRoadHubIdsReset();
void SrvRoadHubIdsReset()
{
	std::lock_guard<std::mutex> lk(srvextras::g_hubMx);
	srvextras::g_hubIds.clear();
}
