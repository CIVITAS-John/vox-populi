// srv_minimap.cpp - the server's minimap on the product path (epic 0377, ticket 5203). See srv_minimap.h; findings and
// commands: research/05-graphics-composition/minimap-server.md section 4. Written 2026-12-01 for this repository
// (GPL-3.0-or-later). Render thread only. Own code; the EXE's behaviour from the knowledge base's description (D83).
#include "srv_render_common.h"
#include "srv_minimap.h"
#include "srv_live_worker.h"   // ticket 5801
#include "srv_water_tap.h"
#include "srv_liveterrain.h"            // ticket 5946: the live terrain's journal (the load's table and seed)
#include "srv_liveterrain_features.h"   // ticket 5946: the natural wonders' Types
#include "feed/srv_feed.h"
#include "c5r/minimap/minimap.h"
#include "c5r/heightfield/heightfield.h"   // ticket 5922: the grid's margin columns (marginCols, marginLeft)
#include "c5r/ice/ice.h"
#include "c5r/heightfield/heightfield.h"
#include "c5r/liveterrain/coastlines.h"   // ticket 5946: coastEdgePoints
#include "c5r/gamefs/gamefiles.h"
#include "c5models/art.h"
#include <d3d11_1.h>
#include <dxgi1_2.h>
#include <math.h>
#include <stdlib.h>
#include <algorithm>
#include <map>
#include <mutex>

namespace srvrender {

namespace mm = c5r::minimap;

bool MinimapIceTriangles(const c5r::ice::Mesh& m, std::vector<mm::Vec2>* out, std::string* why)
{
	out->clear();
	auto bad = [&](const char* w) {
		out->clear();
		if(why)
			*why = w;
		return false;
	};
	if(m.chunks.empty())
		return true;
	if(m.vb.size() % 8 || m.ib.size() % 2)
		return bad("the ice VB is not of 8-byte vertices or the IB not of 16-bit indices");
	const float x0 = m.fields.get(c5r::ice::field::kBox), y0 = m.fields.get(c5r::ice::field::kBox + 4);
	const float x1 = m.fields.get(c5r::ice::field::kBox + 8), y1 = m.fields.get(c5r::ice::field::kBox + 12);
	if(!(isfinite(x0) && isfinite(y0) && isfinite(x1) && isfinite(y1)) || x1 < x0 || y1 < y0)
		return bad("the ice mesh's box (Ice+0xFF1C) is not finite or not ordered");
	const size_t nv = m.vb.size() / 8, ni = m.ib.size() / 2;
	auto vtx = [&](size_t v) {
		int16_t sx, sy;
		memcpy(&sx, &m.vb[8 * v], 2);
		memcpy(&sy, &m.vb[8 * v + 2], 2);
		// R16G16_SNORM: -32768 and -32767 both give -1
		const float u = std::max(sx / 32767.0f, -1.0f), w = std::max(sy / 32767.0f, -1.0f);
		mm::Vec2 p;
		p.x = x0 + (u + 1.0f) * 0.5f * (x1 - x0);
		p.y = y0 + (w + 1.0f) * 0.5f * (y1 - y0);
		return p;
	};
	size_t total = 0;
	for(const c5r::ice::Chunk& c : m.chunks)
		total += 3ull * c.triangles;
	if(total > (3ull << 22))
		return bad("the ice mesh has more triangles than the minimap's file form takes");
	out->reserve(total);
	for(const c5r::ice::Chunk& c : m.chunks)
	{
		if((uint64_t)c.startIndex + 3ull * c.triangles > ni || c.baseVertex < 0)
			return bad("an ice chunk's index range or base vertex is outside the mesh");
		for(uint32_t k = 0; k < 3 * c.triangles; ++k)
		{
			uint16_t ix;
			memcpy(&ix, &m.ib[2 * ((size_t)c.startIndex + k)], 2);
			const size_t v = (size_t)ix + (size_t)c.baseVertex;
			if(v >= nv)
				return bad("an ice index is past the VB");
			out->push_back(vtx(v));
		}
	}
	return true;
}

bool MinimapRiverTriangles(const std::vector<WaterTapRecordCopy>& recs, std::vector<mm::Vec2>* out, std::string* why)
{
	out->clear();
	auto bad = [&](const char* w) {
		out->clear();
		if(why)
			*why = w;
		return false;
	};
	for(const WaterTapRecordCopy& d : recs)
	{
		if(d.rec.system != VPWSYS_RIVER || d.rec.role != VPWROLE_DRAW)
			continue;
		if(d.rec.topology != 4)   // D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST (water-system.md 9.2: the river draw)
			return bad("a river draw is not a triangle list");
		if(d.rec.vbRecord >= recs.size() || d.rec.ibRecord >= recs.size())
			return bad("a river draw names no VB or IB record");
		const WaterTapRecordCopy& vb = recs[d.rec.vbRecord];
		const WaterTapRecordCopy& ib = recs[d.rec.ibRecord];
		if(vb.rec.role != VPWROLE_VB || ib.rec.role != VPWROLE_IB || vb.rec.stride < 8)
			return bad("a river draw's buffers are not a VB of x, y floats and an IB");
		const uint32_t e = ib.rec.dxgiFormat == 42 ? 4u : (ib.rec.dxgiFormat == 57 ? 2u : 0u);   // R32_UINT, R16_UINT
		if(!e)
			return bad("a river IB is neither R32 nor R16");
		const size_t ni = ib.data.size() / e;
		if((uint64_t)d.rec.startIndex + d.rec.indexCount > ni || d.rec.indexCount % 3)
			return bad("a river draw's index range is outside its IB or not whole triangles");
		if(out->size() + d.rec.indexCount > (3ull << 22))
			return bad("the river mesh has more triangles than the minimap's file form takes");
		for(uint32_t k = 0; k < d.rec.indexCount; ++k)
		{
			uint32_t ix = 0;
			memcpy(&ix, &ib.data[(size_t)e * ((size_t)d.rec.startIndex + k)], e);
			const int64_t v = (int64_t)ix + d.rec.baseVertex;
			const uint64_t at = (uint64_t)d.rec.vbOffset + (uint64_t)v * vb.rec.stride;
			if(v < 0 || at + 8 > vb.data.size())
				return bad("a river index is past its VB");
			mm::Vec2 p;
			memcpy(&p.x, &vb.data[(size_t)at], 4);
			memcpy(&p.y, &vb.data[(size_t)at + 4], 4);
			if(!(isfinite(p.x) && isfinite(p.y)))
				return bad("a river vertex is not finite");
			out->push_back(p);
		}
	}
	return true;
}

bool MinimapShoreline(const liveterrain::Journal& j, std::vector<mm::ShoreEdge>* out, std::string* why)
{
	out->clear();
	auto bad = [&](const std::string& w) {
		out->clear();
		if(why)
			*why = w;
		return false;
	};
	if(!j.open)
		return bad("the live terrain has no producer in this load");
	if(!j.haveMapSeed || !j.mapSeed)
		return bad("no map seed");
	if(!j.W || !j.H || j.baseline.size() != (size_t)j.W * j.H)
		return bad("a plot table of " + std::to_string(j.baseline.size()) + " records for " + std::to_string(j.W) + "x" + std::to_string(j.H));
	c5r::liveterrain::MapFrame fr;
	c5r::Status st = c5r::liveterrain::MapFrame::fromConstantsBlock(j.constants.data(), j.constants.size(), fr);
	if(!st.ok())
		return bad("the grid constants: " + st.str());
	if((uint32_t)fr.plotsW != j.W || (uint32_t)fr.plotsH != j.H)
		return bad("the grid constants are of a " + std::to_string(fr.plotsW) + "x" + std::to_string(fr.plotsH) + " map, the table of " +
		           std::to_string(j.W) + "x" + std::to_string(j.H));
	std::vector<uint32_t> flags(j.baseline.size());
	for(size_t i = 0; i < flags.size(); ++i)
	{
		const SrvFeed::PlotRecord& r = j.baseline[i];
		c5r::heightfield::PlotInfo b;
		b.terrain = r.terrain;
		b.hills = r.plotType == 1;
		b.mountain = r.plotType == 0;
		b.feature = r.feature;
		b.naturalWonder = (r.flags & 0x8) != 0;   // the feed's natural-wonder bit (srv_liveterrain.cpp kFlagNaturalWonder)
		if(b.naturalWonder && r.feature >= 0)
			b.featureType = LiveTerrainFeatureType(r.feature);
		flags[i] = c5r::heightfield::patternCellFlags(b);
	}
	std::vector<c5r::liveterrain::CoastEdge> e;
	st = c5r::liveterrain::coastEdgePoints(fr, flags, j.mapSeed, e);
	if(!st.ok())
		return bad(st.str());
	const float sy = 0.8660254f;   // samples to world, as the plot centres (4.11)
	out->reserve(e.size());
	for(const c5r::liveterrain::CoastEdge& c : e)
	{
		mm::ShoreEdge s;
		s.plot = c.y * (int)j.W + c.x;
		s.d = c.d;
		for(int k = 0; k < 2; ++k)
		{
			s.p[k].x = c.p[k].x;
			s.p[k].y = c.p[k].y * sy;
		}
		out->push_back(s);
	}
	return true;
}

MinimapShore::MinimapShore() {}
MinimapShore::~MinimapShore() {}

namespace {
// The same land, coast and ocean plots: the coast lines are then the same for the same seed.
bool SameWater(const std::vector<SrvFeed::PlotRecord>& a, const std::vector<SrvFeed::PlotRecord>& b)
{
	if(a.size() != b.size())
		return false;
	auto cls = [](const SrvFeed::PlotRecord& r) { return r.terrain == 5 || r.terrain == 6 ? (int)r.terrain : 0; };
	for(size_t i = 0; i < a.size(); ++i)
		if(cls(a[i]) != cls(b[i]))
			return false;
	return true;
}
const double kShoreWaitMs = 10000.0;   // a load whose terrain gives nothing for this long gets its line
}

bool MinimapShore::step(const liveterrain::Journal* j, const std::vector<SrvFeed::PlotRecord>& plots, uint32_t W, uint32_t H,
                        double nowMs, std::string* line)
{
	line->clear();
	char b[400];
	if(j && j->loadSeq && j->loadSeq == m_seq && W == m_w && H == m_h)
		return false;   // the load in play: every tick but the first ones
	const char* wait = !j || !j->loadSeq ? "the live terrain has no load" : nullptr;
	if(!wait && j->open && (j->W != W || j->H != H))
		wait = "the live terrain's table is of another map";
	if(!wait && j->loadSeq == m_old && !(j->open && SameWater(j->baseline, plots)))
		wait = "the live terrain still has the load before";
	const bool had = !m_edges.empty();
	if(wait)
	{
		if(m_since < 0)
			m_since = nowMs;
		if(!m_noted && nowMs - m_since >= kShoreWaitMs)
		{
			m_noted = true;
			_snprintf_s(b, sizeof(b), _TRUNCATE, "minimap: no shoreline for the coast (%s): the hex edges' quarter points are drawn "
			            "(ticket 5946)", wait);
			*line = b;
		}
		m_edges.clear();   // of another map: never drawn on this one
		m_seq = 0;
		return had;
	}
	const int64_t q0 = Qpc();
	std::string why;
	const bool ok = MinimapShoreline(*j, &m_edges, &why);
	m_seq = j->loadSeq;
	m_old = 0;
	m_w = W;
	m_h = H;
	m_since = -1;
	if(ok)
		_snprintf_s(b, sizeof(b), _TRUNCATE, "minimap: load seq %u: the coast from the live terrain's shoreline: %zu edges, map seed "
		            "%u, %.1f ms (ticket 5946)", m_seq, m_edges.size(), j->mapSeed, QpcToMs(Qpc() - q0));
	else
		_snprintf_s(b, sizeof(b), _TRUNCATE, "minimap: load seq %u: no shoreline for the coast (%s): the hex edges' quarter points "
		            "are drawn (ticket 5946)", m_seq, why.c_str());
	if(ok || !m_noted)
		*line = b;
	m_noted = true;
	return had || !m_edges.empty();
}

bool MinimapShore::loadBegin()
{
	const bool had = !m_edges.empty();
	if(m_seq)
		m_old = m_seq;
	m_seq = 0;
	m_edges.clear();
	m_since = -1;
	m_noted = false;
	return had;
}

bool MinimapShore::off()
{
	const bool had = loadBegin();
	m_old = 0;   // switched on again: the journal is of the load in play
	std::vector<mm::ShoreEdge>().swap(m_edges);
	return had;
}

// Ticket 5207: the DLL's two minimap calls (srv_remote_objects.cpp, on the DLL's thread) to the pass's dot list (render
// thread). Ticket 5729: off, the newest unit selection and the pings that still blink are kept, so that a pass switched
// on in a running game shows the dots a pass that was on all the time shows.
namespace {
const double kPingMs = 5000.0;   // a ping's life (c5r::minimap::DotList::ping, the EXE's dot clock: minimap-server.md 2.5)

struct DotCall
{
	int kind, x, y, id;
	int64_t qpc;
};
std::mutex g_dotLock;
std::vector<DotCall> g_dotCalls;
volatile LONG g_dotsOn = 0;
uint64_t g_dotDropped = 0;
uint64_t g_dotOffCalls = 0;   // ticket 5729: calls that came while the pass was off (under g_dotLock; D255)

// Ticket 5729: a call that came while the pass is off replaces what it makes void: an older call of the same dot, and the
// pings that ended. The list then holds one unit selection and the pings of the last seconds.
void DotCallOff(std::vector<DotCall>& calls, const DotCall& c)
{
	size_t n = 0;
	for(const DotCall& o : calls)
		if(!(o.kind == c.kind && o.id == c.id) && !(o.kind == kMinimapDotPing && QpcToMs(c.qpc - o.qpc) >= kPingMs))
			calls[n++] = o;
	calls.resize(n);
	calls.push_back(c);
}
}

void MinimapDotCall(int kind, int x, int y, int id)
{
	const DotCall c = {kind, x, y, kind == kMinimapDotPing ? id : 0, Qpc()};
	std::lock_guard<std::mutex> l(g_dotLock);
	if(!g_dotsOn)
	{
		g_dotOffCalls++;
		DotCallOff(g_dotCalls, c);
		return;
	}
	if(g_dotCalls.size() >= 4096)
	{
		g_dotDropped++;   // nobody drains (the render thread stopped): keep the newest by dropping this one
		return;
	}
	g_dotCalls.push_back(c);
}

void MinimapFillPlots(const std::vector<SrvFeed::PlotRecord>& t, int w, int h, mm::Inputs* in, const MinimapFogOverride* over)
{
	// ticket 5472: an explored EXE-side whole-map override of this table's size (MinimapFogOverride)
	const uint8_t* ov = over && over->explored && over->plots && w > 0 && h > 0 && over->width == (uint32_t)w &&
	                            over->height == (uint32_t)h ? over->plots : nullptr;
	in->map.width = w;
	in->map.height = h;
	in->plots.assign((size_t)w * h, mm::Plot());
	const size_t n = std::min(in->plots.size(), t.size());
	for(size_t i = 0; i < n; ++i)
	{
		const SrvFeed::PlotRecord& r = t[i];
		mm::Plot& p = in->plots[i];
		p.terrainClass = r.terrain == 5 ? mm::kCoast : (r.terrain == 6 ? mm::kOcean : mm::kLand);
		p.flags = (uint8_t)((r.plotType == 0 ? mm::kMountain : 0) | (((r.fow & 1) || (ov && ov[i])) ? mm::kExplored : 0));
		p.owner = (p.terrainClass == mm::kLand && r.owner >= 0 && r.owner < mm::kMaxPlayers) ? r.owner : (int8_t)-1;
		p.riverEdges = (r.known & SrvFeed::kPlotKnownRiverEdges) ? (uint8_t)(r.riverEdges & 7) : 0;
	}
}

uint8_t MinimapColourByte(double value)
{
	const float f = (float)value;
	const int v = (int)(f * 255.0f);
	return (uint8_t)(v < 0 ? 0 : (v > 255 ? 255 : v));
}

void MinimapFillMap(const VPShellCamera* cam, int w, int h, mm::MapInfo* m)
{
	m->width = w;
	m->height = h;
	m->ox = m->oy = m->gridWorldW = m->gridWorldH = 0;
	// The grid record (camera-and-picking.md 5 [L], asset-pipeline.md 4.2 point 5 [C]): samples 64 W x 64 (H + 4) (two
	// margin rows north and south), scale sx 1.0 / sy 0.866, offsets ox = 64 W x sx / 2, oy = 64 (H + 4) x sy / 2, world
	// size +0xC0 / +0xC4 = X, Y x 0.866. A plot's world centre is (hex-to-world(q, r) x (sx, sy)) - (ox, oy) with the
	// hex-to-world translation (32.0007, 128.0033): y = 55.4256 r + 128.0033 x sy - oy, so c5r::minimap's plot-centre offset
	// (55.4256 r - oy') is oy' = oy - 128.0033 x sy = H x 27.71 (5203 passed the grid's oy itself: every plot 2 rows south of
	// the world, the camera frame 2 rows north of the land; minimap-server.md 4.11).
	// Ticket 5922: on a map that does not wrap the grid also has 2 margin columns left and right (heightfield.h marginCols,
	// marginLeft, as ticket 5850's modules): 64 (W + 4) samples a row, its ox 32 (W + 4) x sx. Stock's minimap takes the grid
	// record's world size as it is, margins included (4.11 [C, L]), so the world size stays the grid's. The hex-to-world x
	// translation is 128 there (127.9986 logged), not 32 + the margin's 128: a plot's centre is 64 q + 32 r + 128 - ox, and
	// c5r::minimap's plotCentre adds a 32 of its own, so the plot-centre offset is ox - (128 - 32) x sx = 32 W + 32. (Until
	// 2026-12-22 32 W was taken here: camera frame and rivers half a plot left of stock's.) A map that wraps: ox as it is.
	const uint32_t cols = (uint32_t)(w > 0 ? w : 0) + c5r::heightfield::marginCols(m->wrapX);
	const float tx0 = 64.0f * (float)c5r::heightfield::marginLeft(false);   // the x translation without wrap: 128
	if(cam && cam->gridValid == 1 && w > 0 && h > 0 && cam->sx > 0.5f && cam->sx < 2.0f && cam->sy > 0.5f && cam->sy < 1.0f &&
	   cam->samplesX == 64u * cols && cam->samplesY % 64u == 0 && cam->samplesY >= 64u * (uint32_t)h &&
	   isfinite(cam->ox) && isfinite(cam->oy))
	{
		const float marginRows = (float)(cam->samplesY / 64u - (uint32_t)h) * 0.5f;   // 2 on every map seen
		float ty = cam->h2w[13];                                                       // 128.0033 [L]
		if(!(isfinite(ty) && fabsf(ty - 64.0f * marginRows) < 1.0f))
			ty = 64.0f * marginRows;
		m->ox = cam->ox;
		if(!m->wrapX)
		{
			float tx = cam->h2w[12];                                                   // 127.9986 [L]
			if(!(isfinite(tx) && fabsf(tx - tx0) < 1.0f))
				tx = tx0;
			m->ox = cam->ox - (tx - 32.0f) * cam->sx;
		}
		m->oy = cam->oy - ty * cam->sy;
		m->gridWorldW = (float)cam->samplesX * cam->sx;
		m->gridWorldH = (float)cam->samplesY * cam->sy;
	}
	else if(!m->wrapX)
	{
		m->gridWorldW = 64.0f * (float)cols;   // setDefaults knows the margin rows only
		m->ox = 0.5f * m->gridWorldW - (tx0 - 32.0f);
	}
	m->setDefaults();
}

int MinimapDrawnWidth(int width, int height, int paddingX, const mm::MapInfo& m)
{
	const int byPad = width - 2 * paddingX;
	if(width < 1 || height < 1 || !(m.gridWorldW > 0) || !(m.gridWorldH > 0))
		return byPad;
	const float aspect = m.gridWorldW / m.gridWorldH;
	if(aspect >= (float)width / (float)height)
		return paddingX == 0 ? width : byPad;
	const int d = (int)((float)height * aspect);   // truncated (4.11: 314.79 -> 314 on 66 x 42 [L]; 299.17 -> 299 on 60 x 40)
	return (d > 0 && d <= width && (width - d) / 2 == paddingX) ? d : byPad;
}

namespace {

const int64_t kStatsEveryMs = 60000;

// A 4 x 4 affine inverse (row vectors, D3DX: the last column 0, 0, 0, 1): the rotation transposed, the translation turned.
void InvertAffine(const float m[16], float out[16])
{
	for(int r = 0; r < 3; ++r)
		for(int c = 0; c < 3; ++c)
			out[r * 4 + c] = m[c * 4 + r];
	for(int c = 0; c < 3; ++c)
		out[c * 4 + 3] = 0;
	for(int c = 0; c < 3; ++c)
		out[12 + c] = -(m[12] * out[0 * 4 + c] + m[13] * out[1 * 4 + c] + m[14] * out[2 * 4 + c]);
	out[15] = 1;
}

struct CityEntry
{
	int x, y, owner;
};

c5r::Status readTextures(const std::wstring& install, mm::Textures& out)
{
	c5r::gamefs::GameFiles fs;
	const c5r::Status st = fs.open(install);
	return st.ok() ? out.load(fs) : st;
}

// Ticket 5801: the same on the live worker, for a switch in the running game (no device object: the pass draws on the CPU)
struct TexturesJob : LiveWorker::Job
{
	std::wstring install;
	mm::Textures tex;
	c5r::Status st;
	double ms = 0;
	void run() override
	{
		const int64_t q0 = Qpc();
		if(LiveReadTestHook())
			LiveReadTestHook()("minimap");
		if(!cancelled())
			st = readTextures(install, tex);
		ms = QpcToMs(Qpc() - q0);
	}
};

}  // namespace

struct MinimapPass::Impl
{
	std::wstring install;
	// inputs kept from the drains
	std::vector<SrvFeed::PlotRecord> plots;
	uint32_t plotGen = 0, plotW = 0, plotH = 0;
	bool plotsDirty = true;
	SrvFeed::PlayerRecord players[mm::kMaxPlayers];
	bool havePlayer[mm::kMaxPlayers] = {};
	std::vector<CityEntry> cities;
	uint64_t cityEvents = 0, cityNoXY = 0;
	// ticket 5729: what feed() kept while the pass was off, and its time (D255)
	uint64_t offFeeds = 0, offCityEvents = 0, offPlayerRows = 0, offLogged = 0;
	int64_t offFeedQpc = 0, offLogQpc = 0;
	// ticket 5472: the fog scene's EXE-side whole-map override at the last tick (0 none, 1 taken, 2 unexplored: not taken,
	// 3 another table size: not taken) and the lines written at its changes (at most 40)
	int overLast = 0;
	uint64_t overNotes = 0;
	// colours from the database
	std::wstring dbPath;
	uint32_t dbGen = 0;
	bool dbTried = false;
	std::map<int, std::pair<std::string, std::string>> playerColours;   // PlayerColors ID -> (Primary, Secondary)
	std::map<std::string, float> colourR, colourG, colourB;
	// the pass
	bool texTried = false;
	bool texLive = false;                        // ticket 5801: the pass was switched on in the running game
	std::shared_ptr<TexturesJob> texJob;         // ... its textures are being read, or are read and not taken
	std::shared_ptr<LiveWorker> worker;
	uint64_t waitTextures = 0;
	bool failed = false;
	std::string failWhy;
	mm::Textures tex;
	mm::Minimap pass;
	bool passReady = false;
	mm::Inputs in;
	mm::Frame lastFrame;
	bool haveLastInputs = false;      // ticket 5207: `in` holds the inputs of the newest picture (encoded on request)
	// ticket 5207: the meshes (ice from the scene, the River mesh from the water tap) and the dot clock
	const void* iceSeen = nullptr;
	uint32_t iceGenSeen = 0;
	int64_t waterSeen = -1;
	std::vector<mm::Vec2> ice, river;
	bool riverMesh = false;
	uint64_t meshKey = 1;
	uint64_t iceTris = 0, riverTris = 0, meshFailures = 0;
	MinimapShore shore;                                    // ticket 5946
	const liveterrain::LiveTerrain* shoreFrom = nullptr;   // for the next tick only
	std::string shoreNote;                                 // the pass's last refusal, logged once
	mm::DotList dots;
	int64_t dotQpc = 0;
	uint64_t unitSelects = 0, pings = 0, dotsOffMap = 0;
	// the shared textures
	ID3D11Device* dev = nullptr;
	ID3D11Texture2D* slot[VPSHELL_MMLIVE_SLOTS] = {};
	IDXGIKeyedMutex* km[VPSHELL_MMLIVE_SLOTS] = {};
	HANDLE nt[VPSHELL_MMLIVE_SLOTS] = {};
	uint32_t texW = 0, texH = 0, epoch = 0;
	uint32_t newestSlot = 0;
	uint64_t picSeq = 0;              // the published picture's sequence (0 none)
	uint64_t drawnSeq = 0;            // the pass's sequence of the picture waiting to be published
	uint32_t drawnBoxGen = 0, drawnLoadGen = 0;
	uint32_t seqS = 0;
	uint64_t published = 0, skipped = 0;
	// waits by reason (counted per tick)
	uint64_t waitNoBroadcast = 0, waitNoBox = 0, waitNoPlots = 0, waitLoad = 0;
	uint32_t lastWaitLogged = 0;
	int64_t lastStatsQpc = 0;
	std::string lastStats;

	void closeSlots()
	{
		for(uint32_t i = 0; i < VPSHELL_MMLIVE_SLOTS; ++i)
		{
			SafeRelease(km[i]);
			SafeRelease(slot[i]);
			if(nt[i])
				CloseHandle(nt[i]);
			nt[i] = nullptr;
		}
		texW = texH = 0;
		dev = nullptr;
	}

	void fail(const char* why)
	{
		if(!failed)
			RNote("LOUD: minimap: %s; the server's minimap is OFF for this run (the EXE draws its own; ticket 5203)", why);
		failed = true;
		failWhy = why;
	}

	bool loadColours()
	{
		std::wstring p;
		uint32_t g = 0;
		if(!SrvFeed::GetUnitDatabase(p, g))
			return false;
		if(dbTried && g == dbGen)
			return !playerColours.empty();
		dbTried = true;
		dbGen = g;
		dbPath = p;
		playerColours.clear();
		colourR.clear();
		colourG.clear();
		colourB.clear();
		c5m::SqliteTables db;
		c5m::Error e;
		if(!c5m::SqliteTables::available() || !db.open(c5r::gamefs::toUtf8(p), &e))
		{
			RNote("LOUD: minimap: the game database copy could not be opened (%s): no player colours", e.what.c_str());
			return false;
		}
		std::vector<c5m::DbRow> rows;
		if(!db.rows("PlayerColors", {"ID", "PrimaryColor", "SecondaryColor"}, rows, &e))
		{
			RNote("LOUD: minimap: PlayerColors not read (%s): no player colours", e.what.c_str());
			return false;
		}
		for(const c5m::DbRow& r : rows)
			if(r.size() == 3 && !r[0].null)
				playerColours[atoi(r[0].text.c_str())] = std::make_pair(r[1].text, r[2].text);
		rows.clear();
		if(!db.rows("Colors", {"Type", "Red", "Green", "Blue"}, rows, &e))
		{
			RNote("LOUD: minimap: Colors not read (%s): no player colours", e.what.c_str());
			playerColours.clear();
			return false;
		}
		for(const c5m::DbRow& r : rows)
			if(r.size() == 4)
			{
				colourR[r[0].text] = (float)atof(r[1].text.c_str());
				colourG[r[0].text] = (float)atof(r[2].text.c_str());
				colourB[r[0].text] = (float)atof(r[3].text.c_str());
			}
		RNote("minimap: player colours from the database copy (generation %u): %zu PlayerColors rows, %zu Colors rows", g,
		      playerColours.size(), colourR.size());
		return true;
	}

	void colourOf(const std::string& type, uint8_t out[4])
	{
		auto r = colourR.find(type);
		if(r == colourR.end())
		{
			out[0] = out[1] = out[2] = 0;
			out[3] = 255;
			return;
		}
		out[0] = MinimapColourByte(r->second);
		out[1] = MinimapColourByte(colourG[type]);
		out[2] = MinimapColourByte(colourB[type]);
		out[3] = 255;
	}

	void fillColours()
	{
		for(int p = 0; p < mm::kMaxPlayers; ++p)
		{
			in.colours[p] = mm::PlayerColours();
			if(!havePlayer[p])
				continue;
			auto it = playerColours.find(players[p].colour);
			if(it == playerColours.end())
				continue;
			uint8_t prim[4], sec[4];
			colourOf(it->second.first, prim);
			colourOf(it->second.second, sec);
			const bool minor = (players[p].flags & 1) != 0;
			memcpy(in.colours[p].a, minor ? sec : prim, 4);
			memcpy(in.colours[p].b, minor ? prim : sec, 4);
		}
	}

	bool makeSlots(ID3D11Device* d, uint32_t w, uint32_t h)
	{
		closeSlots();
		epoch++;
		const uint32_t pid = GetCurrentProcessId();
		for(uint32_t i = 0; i < VPSHELL_MMLIVE_SLOTS; ++i)
		{
			D3D11_TEXTURE2D_DESC td = {};
			td.Width = w;
			td.Height = h;
			td.MipLevels = 1;
			td.ArraySize = 1;
			td.Format = DXGI_FORMAT_R8G8B8A8_TYPELESS;
			td.SampleDesc.Count = 1;
			td.Usage = D3D11_USAGE_DEFAULT;
			td.BindFlags = D3D11_BIND_SHADER_RESOURCE;
			td.MiscFlags = D3D11_RESOURCE_MISC_SHARED_KEYEDMUTEX | D3D11_RESOURCE_MISC_SHARED_NTHANDLE;
			HRESULT hr = d->CreateTexture2D(&td, nullptr, &slot[i]);
			wchar_t name[96];
			_snwprintf_s(name, 96, _TRUNCATE, VPSHELL_MMLIVE_TEXTURE_FMT, pid, epoch, i);
			IDXGIResource1* r = nullptr;
			if(SUCCEEDED(hr))
				hr = slot[i]->QueryInterface(__uuidof(IDXGIResource1), (void**)&r);
			if(SUCCEEDED(hr))
				hr = r->CreateSharedHandle(nullptr, DXGI_SHARED_RESOURCE_READ | DXGI_SHARED_RESOURCE_WRITE, name, &nt[i]);
			SafeRelease(r);
			if(SUCCEEDED(hr))
				hr = slot[i]->QueryInterface(__uuidof(IDXGIKeyedMutex), (void**)&km[i]);
			if(FAILED(hr))
			{
				char why[300];
				_snprintf_s(why, sizeof(why), _TRUNCATE, "the shared texture %ls (%u x %u) could not be made (0x%08lX)", name, w, h,
				            (unsigned long)hr);
				closeSlots();
				fail(why);
				return false;
			}
		}
		dev = d;
		texW = w;
		texH = h;
		newestSlot = 0;
		picSeq = 0;
		RNote("minimap: two shared textures %u x %u R8G8B8A8_TYPELESS made (epoch %u, keyed mutex, NT handles)", w, h, epoch);
		return true;
	}

	void publishServer(VPShellHeader* hdr, uint32_t state)
	{
		VPShellMinimapLive* L = VPSHELL_MMLIVE(hdr);
		seqS = L->seqS;   // the block may have been written by an earlier server of this section: go on from its seq
		if(!(seqS & 1))
			seqS++;
		else
			seqS += 2;
		InterlockedExchange((volatile LONG*)&L->seqS, (LONG)seqS);
		MemoryBarrier();
		L->serverPid = GetCurrentProcessId();
		L->state = state;
		L->epoch = epoch;
		L->width = texW;
		L->height = texH;
		L->dxgiFormat = DXGI_FORMAT_R8G8B8A8_TYPELESS;
		L->newestSlot = newestSlot;
		L->picSeq = picSeq;
		L->picBoxGen = drawnBoxGen;
		L->picLoadGen = drawnLoadGen;
		L->pictures = published;
		L->skipped = skipped;
		MemoryBarrier();
		InterlockedExchange((volatile LONG*)&L->seqS, (LONG)(seqS + 1));
		seqS++;
	}

	// The drawn picture into the slot that is not the newest; true when published.
	bool writeSlot(ID3D11DeviceContext* ctx, VPShellHeader* hdr)
	{
		const uint32_t s = picSeq == 0 ? 0 : (newestSlot ^ 1u);
		HRESULT hr = km[s]->AcquireSync(0, 0);
		if(hr != S_OK)
			hr = km[s]->AcquireSync(1, 0);
		if(hr != S_OK)
		{
			skipped++;   // the compositor holds it for its copy: the next tick
			return false;
		}
		ctx->UpdateSubresource(slot[s], 0, nullptr, pass.rgba().data(), (UINT)pass.width() * 4, 0);
		km[s]->ReleaseSync(1);
		ctx->Flush();
		newestSlot = s;
		picSeq = drawnSeq;
		published++;
		publishServer(hdr, VPMMS_PUBLISHING);
		return true;
	}
};

MinimapPass::MinimapPass() : m(new Impl()) {}

MinimapPass::~MinimapPass()
{
	if(m)
		m->closeSlots();
}

void MinimapPass::configure(bool on, const std::wstring& install)
{
	m_on = on;
	m->install = install;
	InterlockedExchange(&g_dotsOn, on ? 1 : 0);   // ticket 5207; ticket 5729: off, only the newest calls are kept
	if(on)
		RNote("minimap: render_minimap=1: the server draws the minimap (ticket 5203; the install %ls)", install.c_str());
}

void MinimapPass::setLive(bool on, const std::wstring& install, VPShellHeader* hdr, std::shared_ptr<LiveWorker> worker)
{
	if(on == m_on)
		return;
	Impl& s = *m;
	s.texLive = true;
	s.worker = std::move(worker);
	if(on)
	{
		// as a start: a failure of an earlier pass is tried again, and the first picture is a whole one
		s.failed = false;
		s.failWhy.clear();
		s.texTried = s.passReady;   // the textures stay loaded over an off time
		s.plotsDirty = true;
		s.drawnSeq = 0;
		s.haveLastInputs = false;
		s.lastWaitLogged = 0;
		if(s.passReady)
			s.pass.invalidate();
		configure(true, install);
		uint64_t dotCalls = 0;
		{
			std::lock_guard<std::mutex> l(g_dotLock);
			dotCalls = g_dotOffCalls;
		}
		RNote("minimap: switched on in the running game: %zu cities known; kept up to date while off: %llu city events, %llu "
		      "player rows and %llu dot calls, %.2f ms in all", s.cities.size(), (unsigned long long)s.offCityEvents,
		      (unsigned long long)s.offPlayerRows, (unsigned long long)dotCalls, QpcToMs(s.offFeedQpc));
		return;
	}
	configure(false, install);
	s.closeSlots();
	s.shoreFrom = nullptr;   // ticket 5946
	if(s.shore.off())
		s.meshKey++;
	std::vector<mm::ShoreEdge>().swap(s.in.shoreline);
	s.picSeq = 0;      // no picture: the proxy's route and the compositor take the server's part as not there
	if(hdr)
		s.publishServer(hdr, VPMMS_WAITING);
	RNote("minimap: switched off in the running game: the game draws its own minimap; %llu pictures were published",
	      (unsigned long long)s.published);
}

void MinimapPass::feed(const SrvFeed::Batch& b, bool live)
{
	// Ticket 5729: the cities, the players and the plots' state are kept up to date with the pass off too, so that it can be
	// switched on in a running game (the events come once). Counted and timed while off (D255).
	const int64_t q0 = m_on ? 0 : Qpc();
	feedState(b, live);
	if(!m_on)
	{
		m->offFeedQpc += Qpc() - q0;
		m->offFeeds++;
		const int64_t now = Qpc();
		if(m->offPlayerRows + m->offCityEvents != m->offLogged && (!m->offLogQpc || QpcToMs(now - m->offLogQpc) >= (double)kStatsEveryMs))
		{
			m->offLogQpc = now;
			m->offLogged = m->offPlayerRows + m->offCityEvents;
			RLog("minimap: off: the cities and players kept up to date: %llu drains, %llu city events, %llu player rows, %.2f ms in "
			     "all", (unsigned long long)m->offFeeds, (unsigned long long)m->offCityEvents,
			     (unsigned long long)m->offPlayerRows, QpcToMs(m->offFeedQpc));
		}
	}
}

void MinimapPass::feedState(const SrvFeed::Batch& b, bool live)
{
	if(live && (b.snapshotGen != m->plotGen || !b.changedPlots.empty()))
		m->plotsDirty = true;
	for(const SrvFeed::PlayerRecord& p : b.players)
		if(p.player >= 0 && p.player < mm::kMaxPlayers)
		{
			m->players[p.player] = p;
			m->havePlayer[p.player] = true;
			if(!m_on)
				m->offPlayerRows++;
		}
	for(const SrvFeed::Event& e : b.events)
	{
		if(e.kind == SrvFeed::kLoadBegin)
		{
			m->cities.clear();
			if(m_on && m->shore.loadBegin())   // ticket 5946: the coast is the new load's
				m->meshKey++;
			m->dots = mm::DotList();   // ticket 5207: a new load starts with no dot (the EXE's block is new)
			{
				std::lock_guard<std::mutex> l(g_dotLock);   // calls queued before this drain are of the old game [I: a
				g_dotCalls.clear();                          // call of the new load's set-up before it would be lost too]
			}
			continue;
		}
		if(e.kind != SrvFeed::kCityCreated && e.kind != SrvFeed::kCityCaptured && e.kind != SrvFeed::kCityDestroyed)
			continue;
		m->cityEvents++;
		if(!m_on)
			m->offCityEvents++;
		int x = 0, y = 0;
		if(!SrvFeed::UnpackCityXY(e.a[3], x, y))
		{
			m->cityNoXY++;
			continue;
		}
		size_t at = m->cities.size();
		for(size_t i = 0; i < m->cities.size(); ++i)
			if(m->cities[i].x == x && m->cities[i].y == y)
			{
				at = i;
				break;
			}
		if(e.kind == SrvFeed::kCityDestroyed)
		{
			if(at < m->cities.size())
			{
				m->cities[at] = m->cities.back();   // the EXE's list: the last entry moved into the gap (2.5)
				m->cities.pop_back();
			}
			continue;
		}
		// created: a[1] the owner; captured: a[0] the new owner
		const int owner = e.kind == SrvFeed::kCityCaptured ? e.a[0] : e.a[1];
		if(at < m->cities.size())
			m->cities[at].owner = owner;
		else
			m->cities.push_back(CityEntry{x, y, owner});
	}
}

void MinimapPass::meshes(const std::shared_ptr<const c5r::ice::Mesh>& ice, uint32_t iceGen,
                         const std::vector<WaterTapRecordCopy>* water, int64_t waterAccepted)
{
	if(!m_on)
		return;
	Impl& s = *m;
	if(ice.get() != s.iceSeen || iceGen != s.iceGenSeen)
	{
		s.iceSeen = ice.get();
		s.iceGenSeen = iceGen;
		std::string why;
		if(!ice)
			s.ice.clear();
		else if(!MinimapIceTriangles(*ice, &s.ice, &why))
		{
			s.meshFailures++;
			RNote("LOUD: minimap: the ice tap's mesh (generation %u) is not drawn on the minimap: %s", iceGen, why.c_str());
		}
		s.iceTris = s.ice.size() / 3;
		s.meshKey++;
		RNote("minimap: the polar ice: %llu triangles (ice generation %u)", (unsigned long long)s.iceTris, iceGen);
	}
	const int64_t w = water && waterAccepted > 0 ? waterAccepted : -1;   // no image accepted yet: no tap
	if(w != s.waterSeen)
	{
		s.waterSeen = w;
		std::string why;
		s.riverMesh = false;
		s.river.clear();
		if(w > 0)
		{
			if(MinimapRiverTriangles(*water, &s.river, &why))
				s.riverMesh = true;
			else
			{
				s.meshFailures++;
				RNote("LOUD: minimap: the water tap's River mesh is not drawn on the minimap (the stand-in quads instead): %s",
				      why.c_str());
			}
		}
		s.riverTris = s.river.size() / 3;
		s.meshKey++;
		RNote("minimap: the River mesh: %s, %llu triangles (water tap copies %lld)", s.riverMesh ? "the tap's" : "none (stand-in)",
		      (unsigned long long)s.riverTris, (long long)waterAccepted);
	}
}

void MinimapPass::shoreline(const liveterrain::LiveTerrain* lt)
{
	if(m_on)
		m->shoreFrom = lt;
}

bool MinimapPass::shorelinePending() const
{
	return m->shoreFrom != nullptr;
}

void MinimapPass::releaseDevice()
{
	if(m->slot[0])
		RNote("minimap: the device is released: the shared textures dropped (new ones with the next device)");
	m->closeSlots();
}

void MinimapPass::tick(ID3D11Device* dev, ID3D11DeviceContext* ctx, VPShellHeader* hdr, const MinimapFogOverride* fog)
{
	if(!m_on || !hdr || !dev || !ctx)
		return;
	Impl& s = *m;
	VPShellMinimapLive* L = VPSHELL_MMLIVE(hdr);
	InterlockedExchange64(&L->heartbeatQpc, Qpc());
	if(s.failed)
	{
		if(L->state != VPMMS_FAILED || L->serverPid != GetCurrentProcessId())
			s.publishServer(hdr, VPMMS_FAILED);
		return;
	}
	// what waits (counted; the compositor sees WAITING and the proxy keeps the EXE's own minimap)
	auto wait = [&](uint64_t& counter, uint32_t code) {
		counter++;
		if(s.lastWaitLogged != code)
		{
			static const char* const kWhy[] = {"", "no broadcast of the EXE's minimap texture yet", "no explored box from the proxy yet",
			                                  "no plot table yet", "the box, the broadcast and the plots are of different loads",
			                                  "the seven Minimap textures are read on the live worker"};   // ticket 5801
			RLog("minimap: waiting: %s", code < 6 ? kWhy[code] : "?");
			s.lastWaitLogged = code;
		}
		if(s.slot[0] && L->state != VPMMS_PUBLISHING)
			s.publishServer(hdr, VPMMS_PUBLISHING);
		else if(!s.slot[0] && L->state != VPMMS_WAITING)
			s.publishServer(hdr, VPMMS_WAITING);
	};
	if(!s.texTried)
	{
		c5r::Status st;
		if(s.texLive && s.worker)   // ticket 5801 (live-options.md 6.16): switched on in the running game: no frame waits for the files
		{
			if(!s.texJob)
			{
				s.texJob = std::make_shared<TexturesJob>();
				s.texJob->install = s.install;
				s.worker->post(this, s.texJob);
			}
			if(!s.texJob->done())
				return wait(s.waitTextures, 5);
			const std::shared_ptr<TexturesJob> j = std::move(s.texJob);
			s.texJob.reset();
			st = j->threw().empty() ? j->st : c5r::Status::fail(c5r::Err::Io, j->threw());
			s.tex = std::move(j->tex);
			RNote("minimap: the Minimap textures were read on the live worker in %.0f ms (ticket 5801)", j->ms);
		}
		else
			st = readTextures(s.install, s.tex);
		s.texTried = true;
		if(st.ok())
			st = s.pass.init(s.tex);
		if(!st.ok())
		{
			s.fail(("the Minimap textures could not be loaded from the install: " + st.str()).c_str());
			return;
		}
		s.passReady = true;
		RNote("minimap: the seven Minimap textures loaded from the install");
	}
	VPShellMinimap b;
	if(!SnapBlock(VPSHELL_MINIMAP(hdr), b) || b.version != VPSHELL_MINIMAP_VERSION || b.width == 0 || b.height == 0 ||
	   b.width > 4096 || b.height > 4096)
		return wait(s.waitNoBroadcast, 1);
	VPShellMinimapLive pl;
	if(!SnapBlock(L, pl) || pl.version != VPSHELL_MMLIVE_VERSION || pl.boxState != VPMMBOX_OK)
		return wait(s.waitNoBox, 2);
	if(s.plotsDirty)
	{
		uint32_t g = 0, w = 0, h = 0;
		SrvFeed::CopyPlots(s.plots, g, w, h);
		s.plotGen = g;
		s.plotW = w;
		s.plotH = h;
		s.plotsDirty = false;
	}
	if(s.plots.empty() || !s.plotW || !s.plotH)
		return wait(s.waitNoPlots, 3);
	if(pl.loadGen != b.loadGen || pl.mapW != s.plotW || pl.mapH != s.plotH)
		return wait(s.waitLoad, 4);
	s.lastWaitLogged = 0;
	// the inputs
	mm::Inputs& in = s.in;
	in.panel.width = (int)b.width;
	in.panel.height = (int)b.height;
	in.panel.paddingX = b.paddingX < 0 ? 0 : b.paddingX;
	in.panel.drawnWidth = (int)b.width - 2 * in.panel.paddingX;
	// ticket 5472: the EXE-side whole-map override (InGame Editor+'s Glance at map) is drawn as the EXE's minimap draws it
	{
		const int over = !fog || !fog->plots ? 0 : (!fog->explored ? 2 : (fog->width != s.plotW || fog->height != s.plotH ? 3 : 1));
		if(over != s.overLast)
		{
			if(s.overNotes < 40)
			{
				s.overNotes++;
				static const char* const kOver[] = {"none: the DLL's fog only",
				                                    "taken: the plots that hold it are drawn explored, as the EXE's minimap does",
				                                    "unexplored: not taken (the EXE's minimap ignores it)",
				                                    "of another table size: not taken"};
				RNote("minimap: the fog's EXE-side whole-map override (ticket 5472): %s (fog table %ux%u, plots %ux%u)", kOver[over],
				      fog ? fog->width : 0, fog ? fog->height : 0, s.plotW, s.plotH);
			}
			s.overLast = over;
		}
	}
	MinimapFillPlots(s.plots, (int)s.plotW, (int)s.plotH, &in, fog);
	in.map.wrapX = pl.wrap != 0;
	VPShellCamera cam;
	const bool haveCam = SnapCamera(hdr, cam);
	// the grid's plot-centre offsets and world size from the camera block's grid constants (4.11; 4.2 before it took the
	// grid's oy itself, 2 rows off)
	// (a torn camera read keeps the last values of this map: no full redraw from a default that differs in the last digit)
	// (ticket 5922: the width MinimapFillMap gives this map, margin columns included when it does not wrap)
	if(haveCam || in.map.gridWorldW != 64.0f * (float)(s.plotW + c5r::heightfield::marginCols(in.map.wrapX)))
		MinimapFillMap(haveCam ? &cam : nullptr, (int)s.plotW, (int)s.plotH, &in.map);
	in.panel.drawnWidth = MinimapDrawnWidth(in.panel.width, in.panel.height, in.panel.paddingX, in.map);
	in.box.lowCol = pl.lowCol;
	in.box.lowRow = pl.lowRow;
	in.box.highCol = pl.highCol;
	in.box.highRow = pl.highRow;
	if(s.loadColours() || !s.playerColours.empty())
		s.fillColours();
	in.cities.clear();
	for(const CityEntry& c : s.cities)
		if(c.x >= 0 && c.y >= 0 && (uint32_t)c.x < s.plotW && (uint32_t)c.y < s.plotH && c.owner >= 0 && c.owner < mm::kMaxPlayers)
			in.cities.push_back(mm::City{c.y * (int)s.plotW + c.x, c.owner});
	// ticket 5207: the DLL's dot calls since the last tick, then the dot clock (2.5) by the time since the last tick
	{
		std::vector<DotCall> calls;
		{
			std::lock_guard<std::mutex> l(g_dotLock);
			calls.swap(g_dotCalls);
		}
		for(const DotCall& c : calls)
		{
			if(c.kind == kMinimapDotPing && QpcToMs(Qpc() - c.qpc) >= kPingMs)
				continue;   // ticket 5729: it ended before this tick (it came while the pass was off)
			if(c.x < 0 || c.y < 0 || (uint32_t)c.x >= s.plotW || (uint32_t)c.y >= s.plotH)
			{
				s.dotsOffMap++;
				continue;
			}
			const int plot = c.y * (int)s.plotW + c.x;
			if(c.kind == kMinimapDotUnitSelect)
			{
				s.dots.selectUnit(plot);
				s.unitSelects++;
			}
			else
			{
				s.dots.ping(c.id, plot);
				s.pings++;
			}
		}
		const int64_t now = Qpc();
		if(s.dotQpc)
			s.dots.advance((float)(QpcToMs(now - s.dotQpc) / 1000.0));
		s.dotQpc = now;
		s.dots.fill(in.dots);
	}
	// ticket 5946: the coast's points, once per load from the live terrain's journal
	{
		std::string line;
		if(s.shore.step(s.shoreFrom ? &s.shoreFrom->journal() : nullptr, s.plots, s.plotW, s.plotH, QpcToMs(Qpc()), &line))
			s.meshKey++;
		s.shoreFrom = nullptr;
		if(!line.empty())
			RNote("%s", line.c_str());
	}
	// ticket 5207: the meshes (meshes(); moved only when their generation moved, so update() compares the key)
	if(in.meshKey != s.meshKey)
	{
		in.iceTriangles = s.ice;
		in.riverMesh = s.riverMesh;
		in.riverTriangles = s.river;
		in.shoreline = s.shore.edges();
		in.meshKey = s.meshKey;
	}
	if(haveCam && cam.status == VPCAM_OK && cam.numViews >= 1 && cam.numViews <= (uint32_t)mm::kMaxViews)
	{
		mm::Frame f;
		f.views = 0;
		for(uint32_t v = 0; v < cam.numViews; ++v)
		{
			float inv[16];
			InvertAffine(cam.view[v], inv);
			if(mm::groundCorners(inv, cam.proj[0], cam.proj[5], kMinimapWaterZ, f.corners[f.views]))
				f.views++;
		}
		if(f.views)
			s.lastFrame = f;
	}
	in.frame = s.lastFrame;   // the strategic view or a torn read: the last frame stays, as the EXE's does
	bool changed = false;
	c5r::Status st = s.pass.update(in, &changed);
	if(!st.ok())
	{
		static int s_bad = 0;
		if(++s_bad <= 5)
			RNote("LOUD: minimap: the inputs were refused (%s): no new picture", st.str().c_str());
		return;
	}
	if(s.pass.shoreNote() != s.shoreNote)   // ticket 5946: a list the pass refused (not expected: made from a checked table)
	{
		s.shoreNote = s.pass.shoreNote();
		if(!s.shoreNote.empty())
			RNote("minimap: the shoreline is not drawn (%s): the hex edges' quarter points are (ticket 5946)", s.shoreNote.c_str());
	}
	if(changed)
	{
		s.drawnSeq = s.pass.sequence();
		s.drawnBoxGen = pl.boxGen;
		s.drawnLoadGen = b.loadGen;
		s.haveLastInputs = true;   // ticket 5207: encoded only when the recorder asks (the ice made it 10 MB per picture)
	}
	// the shared textures at the panel's size on this device
	if(!s.slot[0] || s.dev != dev || s.texW != (uint32_t)s.pass.width() || s.texH != (uint32_t)s.pass.height())
	{
		if(!s.makeSlots(dev, (uint32_t)s.pass.width(), (uint32_t)s.pass.height()))
			return;
		s.publishServer(hdr, VPMMS_PUBLISHING);
	}
	if(s.drawnSeq != s.picSeq && s.drawnSeq != 0)
	{
		if(s.writeSlot(ctx, hdr))
			m_published = s.published;
	}
	const int64_t now = Qpc();
	if(!s.lastStatsQpc || QpcToMs(now - s.lastStatsQpc) >= (double)kStatsEveryMs)
	{
		s.lastStatsQpc = now;
		const std::string line = statsLine();
		if(line != s.lastStats)
		{
			RNote("%s", line.c_str());
			s.lastStats = line;
		}
	}
}

std::string MinimapPass::statsLine() const
{
	const Impl& s = *m;
	char b[800];
	_snprintf_s(b, sizeof(b), _TRUNCATE,
	            "%s; published %llu, skipped %llu (slot held), waits: broadcast %llu, box %llu, plots %llu, load %llu; cities %zu "
	            "(events %llu, without x,y %llu); ice %llu triangles, rivers %s %llu triangles, mesh failures %llu; dots %zu "
	            "(unit selects %llu, pings %llu, off the map %llu); epoch %u; state %s",
	            s.passReady ? s.pass.statsLine().c_str() : "minimap: no pass", (unsigned long long)s.published,
	            (unsigned long long)s.skipped, (unsigned long long)s.waitNoBroadcast, (unsigned long long)s.waitNoBox,
	            (unsigned long long)s.waitNoPlots, (unsigned long long)s.waitLoad, s.cities.size(),
	            (unsigned long long)s.cityEvents, (unsigned long long)s.cityNoXY, (unsigned long long)s.iceTris,
	            s.riverMesh ? "(the tap's)" : "(stand-in)", (unsigned long long)s.riverTris, (unsigned long long)s.meshFailures,
	            s.dots.size(), (unsigned long long)s.unitSelects, (unsigned long long)s.pings, (unsigned long long)s.dotsOffMap,
	            s.epoch,
	            s.failed ? "FAILED" : (s.slot[0] ? "publishing" : "waiting"));
	return b;
}

bool MinimapPass::lastInputs(std::vector<uint8_t>* c5mm) const
{
	if(!m->haveLastInputs)
		return false;
	// the inputs of the newest picture: `in` keeps them until a tick changes them, and a tick that changes them draws
	// a newer picture (a refused input changes no picture but stays in `in` [I: the recorder then writes those])
	*c5mm = mm::encodeInputs(m->in);
	return true;
}

}  // namespace srvrender
