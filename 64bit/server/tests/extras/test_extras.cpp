// test_extras.cpp - unit tests of the extras module and its first extra, VisibleAreaOutline (ticket 4938, epic 0454).
// SPDX-License-Identifier: GPL-3.0-or-later
// Built and run by run_extras_test.py (clang-cl x64 /W4 /WX; and once under MSVC /fsanitize=address). The GPU parts use
// a WARP device (no adapter needed, no window). Every check has a negative counterpart (COMMON 9).
#include <d3d11.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <algorithm>
#include <string>
#include <vector>
#include "extras/srv_extra_roads.h"   // ticket 4940: RoadStyleFor, the producer's layout choice
#include "extras/srv_extra_visible_outline.h"
#include "extras/srv_extras.h"
#include "feed/srv_feed.h"
#include "vp64_options.h"

#pragma comment(lib, "d3d11.lib")

using namespace srvextras;
using c5r::fow::PlotState;
using c5r::heightfield::HeightGrid;

static int g_pass = 0, g_fail = 0;
#define CHECK(x) Check((x), #x, __LINE__)
static void Check(bool ok, const char* what, int line)
{
	if(ok)
		g_pass++;
	else
	{
		g_fail++;
		printf("FAIL line %d: %s\n", line, what);
	}
}

// ---- the registry: srv_render_scene.cpp holds it in server.exe; this program links no scene, so it holds its own ----
static SceneExtrasFactory g_factory = nullptr;
static int g_registrations = 0;
namespace srvextras {
void RegisterSceneExtrasFactory(SceneExtrasFactory f)
{
	g_factory = f;
	g_registrations++;
}
std::unique_ptr<SceneExtras> MakeSceneExtras() { return g_factory ? g_factory() : std::unique_ptr<SceneExtras>(); }
// ticket 4934: the road producer's registry, the same way (its tests: server/tests/render/test_roads_producer.cpp)
static SceneRoadsFactory g_roadsFactory = nullptr;
void RegisterSceneRoadsFactory(SceneRoadsFactory f) { g_roadsFactory = f; }
std::unique_ptr<SceneRoads> MakeSceneRoads() { return g_roadsFactory ? g_roadsFactory() : std::unique_ptr<SceneRoads>(); }
}  // namespace srvextras

// ---- helpers ----
struct Log
{
	std::vector<std::string> lines;
	static void Fn(void* c, const char* l) { static_cast<Log*>(c)->lines.push_back(l); }
	bool has(const char* s) const
	{
		for(const std::string& l : lines)
			if(l.find(s) != std::string::npos)
				return true;
		return false;
	}
	size_t count(const char* s) const
	{
		size_t n = 0;
		for(const std::string& l : lines)
			if(l.find(s) != std::string::npos)
				n++;
		return n;
	}
};

// A w x h map's grid with the textbook placement (c5r::fow::nominalPlacement's values: M_h2w rows (64, 0), (32, 64), 0,
// (32, 128); sx 1, sy 0.866; ox 32 w, oy 32 (h + 4) 0.866), every height `height`. Ticket 5850: a map that does not wrap
// has 2 margin columns each side as well (fog-of-war.md 15.2): its grid is w + 4 wide and M_h2w moves the map 128 east.
static HeightGrid Grid(uint32_t w, uint32_t h, bool wrap, uint16_t height = 255)
{
	HeightGrid g;
	g.mapW = w + c5r::heightfield::marginCols(wrap);
	g.mapH = h + 4;
	g.samplesX = g.mapW * 64;
	g.samplesY = g.mapH * 64;
	g.wrapX = wrap;
	g.sx = 1.0f;
	g.sy = 0.866f;
	g.sz = 0.2f;
	g.ox = 32.0f * (float)g.mapW;
	g.oy = 32.0f * (float)(h + 4) * 0.866f;
	memset(g.hexToWorld, 0, sizeof(g.hexToWorld));
	g.hexToWorld[0] = 64;
	g.hexToWorld[4] = 32;
	g.hexToWorld[5] = 64;
	g.hexToWorld[10] = 1;
	g.hexToWorld[12] = 32.0f + 64.0f * (float)c5r::heightfield::marginLeft(wrap);
	g.hexToWorld[13] = 128;
	g.hexToWorld[15] = 1;
	g.h.assign((size_t)g.samplesX * g.samplesY, height);
	return g;
}

static void PlotCentre(const HeightGrid& g, int x, int y, float out[2])
{
	const float hx = (float)(x - (y >> 1)), hy = (float)y;
	out[0] = (hx * g.hexToWorld[0] + hy * g.hexToWorld[4] + g.hexToWorld[12]) * g.sx - g.ox;
	out[1] = (hx * g.hexToWorld[1] + hy * g.hexToWorld[5] + g.hexToWorld[13]) * g.sy - g.oy;
}

static std::vector<PlotState> States(uint32_t w, uint32_t h, PlotState s)
{
	return std::vector<PlotState>((size_t)w * h, s);
}

// The edge's centre line: the middle of the two sides of every vertex pair (vertex 0/1, 4/3 of each segment's six)
static void CentreLine(const std::vector<OutlineVertex>& v, std::vector<float>& pts)
{
	pts.clear();
	for(size_t i = 0; i + 5 < v.size(); i += 6)
	{
		pts.push_back((v[i].x + v[i + 1].x) * 0.5f);
		pts.push_back((v[i].y + v[i + 1].y) * 0.5f);
		pts.push_back((v[i + 2].x + v[i + 4].x) * 0.5f);
		pts.push_back((v[i + 2].y + v[i + 4].y) * 0.5f);
	}
}

// ---- BuildOutline ----
static void TestBuild()
{
	OutlineParams p;
	OutlineStats st;
	std::vector<OutlineVertex> v;
	// one visible plot in the middle of a 6 x 4 map, every other plot seen: its six edges
	{
		const HeightGrid g = Grid(6, 4, false, 100);
		std::vector<PlotState> s = States(6, 4, PlotState::Seen);
		s[2 * 6 + 3] = PlotState::Visible;
		CHECK(BuildOutline(g, s.data(), 6, 4, p, v, &st).ok());
		CHECK(st.visible == 1 && st.edges == 6 && st.borderSkips == 0);
		CHECK(v.size() == (size_t)6 * p.segments * 6);
		// the centre line lies on the hexagon's boundary: between the apothem (32) and the corner radius (64 / sqrt 3)
		float c[2];
		PlotCentre(g, 3, 2, c);
		std::vector<float> pts;
		CentreLine(v, pts);
		float dmin = 1e9f, dmax = 0;
		for(size_t i = 0; i + 1 < pts.size(); i += 2)
		{
			const float d = sqrtf((pts[i] - c[0]) * (pts[i] - c[0]) + (pts[i + 1] - c[1]) * (pts[i + 1] - c[1]));
			dmin = d < dmin ? d : dmin;
			dmax = d > dmax ? d : dmax;
		}
		CHECK(dmin > 31.5f && dmax < 37.2f);
		if(!(dmin > 31.5f && dmax < 37.2f))
			printf("  centre line distances %.3f .. %.3f\n", dmin, dmax);
		// the ribbon's width: the two sides of a vertex pair are 2 halfWidth apart
		const float wx = v[1].x - v[0].x, wy = v[1].y - v[0].y;
		CHECK(fabsf(sqrtf(wx * wx + wy * wy) - 2 * p.halfWidth) < 1e-3f);
		CHECK(v[0].side == -1.0f && v[1].side == 1.0f);
		// the heights: the ground (100 / 255 x sz) plus the lift, at every vertex
		const float z = 100.0f / 255.0f * g.sz + p.lift;
		bool zok = true;
		for(const OutlineVertex& o : v)
			zok = zok && fabsf(o.z - z) < 1e-4f;
		CHECK(zok);
		// negative: the same plot with a bigger halfWidth gives a wider ribbon (the check above sees the parameter)
		OutlineParams wide = p;
		wide.halfWidth = 3.0f;
		std::vector<OutlineVertex> v2;
		CHECK(BuildOutline(g, s.data(), 6, 4, wide, v2, nullptr).ok());
		const float w2x = v2[1].x - v2[0].x, w2y = v2[1].y - v2[0].y;
		CHECK(fabsf(sqrtf(w2x * w2x + w2y * w2y) - 6.0f) < 1e-3f);
	}
	// two neighbouring visible plots: 10 edges (the shared one is not drawn)
	{
		const HeightGrid g = Grid(6, 4, false);
		std::vector<PlotState> s = States(6, 4, PlotState::Seen);
		s[1 * 6 + 2] = s[1 * 6 + 3] = PlotState::Visible;
		CHECK(BuildOutline(g, s.data(), 6, 4, p, v, &st).ok() && st.visible == 2 && st.edges == 10);
	}
	// a ring of six visible plots around a seen one (a hole): every ring plot has the hole, two ring neighbours and three
	// outer neighbours: 4 edges each, 24 in all
	{
		const HeightGrid g = Grid(8, 6, false);
		std::vector<PlotState> s = States(8, 6, PlotState::Seen);
		const int q0 = 4 - (3 >> 1), r0 = 3;   // the hole at (4, 3)
		for(int k = 0; k < 6; ++k)
		{
			const int q = q0 + kAxialDirs[k][0], r = r0 + kAxialDirs[k][1];
			s[(size_t)r * 8 + (q + (r >> 1))] = PlotState::Visible;
		}
		CHECK(BuildOutline(g, s.data(), 8, 6, p, v, &st).ok() && st.visible == 6 && st.edges == 24);
		if(st.edges != 24)
			printf("  ring: %u visible, %u edges\n", st.visible, st.edges);
	}
	// negatives: no visible plot; every plot visible; a seen plot beside an unexplored one: no edge
	{
		const HeightGrid g = Grid(6, 4, false);
		std::vector<PlotState> s = States(6, 4, PlotState::Seen);
		CHECK(BuildOutline(g, s.data(), 6, 4, p, v, &st).ok() && st.edges == 0 && v.empty());
		s = States(6, 4, PlotState::Visible);
		CHECK(BuildOutline(g, s.data(), 6, 4, p, v, &st).ok() && st.visible == 24 && st.edges == 0 && v.empty() &&
		      st.borderSkips > 0);
		s = States(6, 4, PlotState::Unexplored);
		s[5] = PlotState::Seen;
		CHECK(BuildOutline(g, s.data(), 6, 4, p, v, &st).ok() && st.edges == 0 && v.empty());
		// a visible plot amid unexplored ones: no edge (the line runs only toward revealed plots out of sight; an
		// unexplored plot lies under the fog's clouds); one seen neighbour among them: that one edge
		s = States(6, 4, PlotState::Unexplored);
		s[2 * 6 + 3] = PlotState::Visible;
		CHECK(BuildOutline(g, s.data(), 6, 4, p, v, &st).ok() && st.visible == 1 && st.edges == 0 && v.empty());
		s[2 * 6 + 4] = PlotState::Seen;
		CHECK(BuildOutline(g, s.data(), 6, 4, p, v, &st).ok() && st.edges == 1 && v.size() == (size_t)p.segments * 6);
	}
	// the map's west edge: no edge where there is no neighbour (a map that does not wrap); six where it wraps, and the
	// ribbon stays at the plot's own place (no jump across the map)
	{
		const HeightGrid g = Grid(6, 4, false);
		std::vector<PlotState> s = States(6, 4, PlotState::Seen);
		s[2 * 6 + 0] = PlotState::Visible;   // (0, 2): an even row, so its west, north-west and south-west neighbours are off
		CHECK(BuildOutline(g, s.data(), 6, 4, p, v, &st).ok() && st.edges == 3 && st.borderSkips == 3);
		const HeightGrid gw = Grid(6, 4, true);
		CHECK(BuildOutline(gw, s.data(), 6, 4, p, v, &st).ok() && st.edges == 6 && st.borderSkips == 0);
		float c[2];
		PlotCentre(gw, 0, 2, c);
		bool closeBy = true;
		for(const OutlineVertex& o : v)
			closeBy = closeBy && fabsf(o.x - c[0]) < 40.0f && fabsf(o.y - c[1]) < 40.0f;
		CHECK(closeBy);
		CHECK(OutlineWrapWidth(gw) == (float)(gw.samplesX - 1) * gw.sx && OutlineWrapWidth(g) == 0.0f);
		// wrapping: the west neighbour is the last column; when it is visible, that edge is not drawn
		s[2 * 6 + 5] = PlotState::Visible;
		CHECK(BuildOutline(gw, s.data(), 6, 4, p, v, &st).ok() && st.edges == 10);
	}
	// the top and bottom rows: no neighbour above row 0 or below the last row, wrapping or not
	{
		const HeightGrid gw = Grid(6, 4, true);
		std::vector<PlotState> s = States(6, 4, PlotState::Seen);
		s[0 * 6 + 3] = PlotState::Visible;
		CHECK(BuildOutline(gw, s.data(), 6, 4, p, v, &st).ok() && st.edges == 4 && st.borderSkips == 2);
	}
	// heights follow the ground: a grid with a raised column of samples under part of the plot
	{
		HeightGrid g = Grid(6, 4, false, 0);
		for(uint32_t y = 0; y < g.samplesY; ++y)
			for(uint32_t x = 0; x < 328; ++x)   // the plot (3, 2) reaches x 320 (its west corners, 2 margin columns in): 328 covers them
				g.h[g.index(x, y)] = 1000;
		std::vector<PlotState> s = States(6, 4, PlotState::Seen);
		s[2 * 6 + 3] = PlotState::Visible;
		CHECK(BuildOutline(g, s.data(), 6, 4, p, v, &st).ok());
		bool low = false, high = false;
		for(const OutlineVertex& o : v)
		{
			low = low || fabsf(o.z - p.lift) < 1e-4f;
			high = high || fabsf(o.z - (1000.0f / 255.0f * g.sz + p.lift)) < 1e-3f;
		}
		CHECK(low && high);
	}
	// refusals: nothing built, BadLayout
	{
		const HeightGrid g = Grid(6, 4, false);
		std::vector<PlotState> s = States(6, 4, PlotState::Visible);
		s[0] = PlotState::Seen;
		v.assign(3, OutlineVertex());
		c5r::Status r = BuildOutline(g, nullptr, 6, 4, p, v, &st);
		CHECK(!r.ok() && r.code == c5r::Err::BadLayout && v.empty());
		r = BuildOutline(g, s.data(), 0, 4, p, v, &st);
		CHECK(!r.ok() && r.code == c5r::Err::BadLayout);
		r = BuildOutline(g, s.data(), 6, 5, p, v, &st);   // the table one row taller than the grid's
		CHECK(!r.ok() && r.str().find("6x5") != std::string::npos);
		// ticket 5850: a grid as wide as the table on a map that does not wrap (the EXE's is 4 columns wider) is refused,
		// and so is the wider grid when the map wraps
		HeightGrid narrow = Grid(6, 4, true);
		narrow.wrapX = false;
		r = BuildOutline(narrow, s.data(), 6, 4, p, v, &st);
		CHECK(!r.ok() && r.str().find("expected 10x8") != std::string::npos && v.empty());
		HeightGrid wide = g;
		wide.wrapX = true;
		CHECK(!BuildOutline(wide, s.data(), 6, 4, p, v, &st).ok());
		HeightGrid bad = g;
		bad.hexToWorld[0] = NAN;
		r = BuildOutline(bad, s.data(), 6, 4, p, v, &st);
		CHECK(!r.ok() && r.str().find("not finite") != std::string::npos);
		bad = g;
		bad.h.resize(10);
		CHECK(!BuildOutline(bad, s.data(), 6, 4, p, v, &st).ok());
		bad = g;
		bad.hexToWorld[0] = 0;
		bad.hexToWorld[4] = 0;
		bad.hexToWorld[1] = 0;
		bad.hexToWorld[5] = 0;
		r = BuildOutline(bad, s.data(), 6, 4, p, v, &st);
		CHECK(!r.ok() && r.str().find("zero length") != std::string::npos && v.empty());
		const float widths[] = {0.0f, -1.0f, 17.0f, NAN};
		for(float wv : widths)
		{
			OutlineParams q = p;
			q.halfWidth = wv;
			CHECK(!BuildOutline(g, s.data(), 6, 4, q, v, &st).ok());
		}
		const int segs[] = {0, 17, -1};
		for(int sv : segs)
		{
			OutlineParams q = p;
			q.segments = sv;
			CHECK(!BuildOutline(g, s.data(), 6, 4, q, v, &st).ok());
		}
		OutlineParams q = p;
		q.lift = NAN;
		CHECK(!BuildOutline(g, s.data(), 6, 4, q, v, &st).ok());
		// the controls: the limits themselves are taken
		q = p;
		q.segments = 16;
		q.halfWidth = 16.0f;
		CHECK(BuildOutline(g, s.data(), 6, 4, q, v, &st).ok());
		q.segments = 1;
		CHECK(BuildOutline(g, s.data(), 6, 4, q, v, &st).ok());
	}
}

// ---- the GPU pass and the extra, on WARP ----
struct Target
{
	ID3D11Device* dev = nullptr;
	ID3D11DeviceContext* ctx = nullptr;
	ID3D11Texture2D* colour = nullptr;
	ID3D11RenderTargetView* rtv = nullptr;
	ID3D11Texture2D* depth = nullptr;
	ID3D11DepthStencilView* dsv = nullptr;
	ID3D11Texture2D* staging = nullptr;
	uint32_t w = 256, h = 256;
	bool make()
	{
		D3D_FEATURE_LEVEL fl = D3D_FEATURE_LEVEL_11_0;
		if(FAILED(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0, &fl, 1, D3D11_SDK_VERSION, &dev, nullptr, &ctx)))
			return false;
		D3D11_TEXTURE2D_DESC d = {};
		d.Width = w;
		d.Height = h;
		d.MipLevels = 1;
		d.ArraySize = 1;
		d.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
		d.SampleDesc.Count = 1;
		d.BindFlags = D3D11_BIND_RENDER_TARGET;
		if(FAILED(dev->CreateTexture2D(&d, nullptr, &colour)) || FAILED(dev->CreateRenderTargetView(colour, nullptr, &rtv)))
			return false;
		d.BindFlags = 0;
		d.Usage = D3D11_USAGE_STAGING;
		d.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
		if(FAILED(dev->CreateTexture2D(&d, nullptr, &staging)))
			return false;
		D3D11_TEXTURE2D_DESC z = {};
		z.Width = w;
		z.Height = h;
		z.MipLevels = 1;
		z.ArraySize = 1;
		z.Format = DXGI_FORMAT_D24_UNORM_S8_UINT;
		z.SampleDesc.Count = 1;
		z.BindFlags = D3D11_BIND_DEPTH_STENCIL;
		return SUCCEEDED(dev->CreateTexture2D(&z, nullptr, &depth)) && SUCCEEDED(dev->CreateDepthStencilView(depth, nullptr, &dsv));
	}
	void clear(float depthValue)
	{
		const float c[4] = {0.0f, 0.0f, 0.0f, 1.0f};
		ctx->ClearRenderTargetView(rtv, c);
		ctx->ClearDepthStencilView(dsv, D3D11_CLEAR_DEPTH | D3D11_CLEAR_STENCIL, depthValue, 0);
	}
	// pixels that are not the clear colour; alphaOk: every pixel's alpha is still 255
	uint32_t lit(bool* alphaOk)
	{
		ctx->CopyResource(staging, colour);
		D3D11_MAPPED_SUBRESOURCE m = {};
		uint32_t n = 0;
		bool aok = true;
		if(SUCCEEDED(ctx->Map(staging, 0, D3D11_MAP_READ, 0, &m)))
		{
			for(uint32_t y = 0; y < h; ++y)
			{
				const uint8_t* row = (const uint8_t*)m.pData + (size_t)y * m.RowPitch;
				for(uint32_t x = 0; x < w; ++x)
				{
					if(row[x * 4 + 0] || row[x * 4 + 1] || row[x * 4 + 2])
						n++;
					if(row[x * 4 + 3] != 255)
						aok = false;
				}
			}
			ctx->Unmap(staging, 0);
		}
		if(alphaOk)
			*alphaOk = aok;
		return n;
	}
	~Target()
	{
		if(dsv) dsv->Release();
		if(depth) depth->Release();
		if(staging) staging->Release();
		if(rtv) rtv->Release();
		if(colour) colour->Release();
		if(ctx) ctx->Release();
		if(dev) dev->Release();
	}
};

// A top-down orthographic camera over the world box of g (row vectors; depth 0.5 for every z)
static void Ortho(const HeightGrid& g, float vp[16])
{
	float a[2], b[2];
	PlotCentre(g, 0, 0, a);
	PlotCentre(g, (int)(g.mapW - c5r::heightfield::marginCols(g.wrapX)) - 1, (int)g.mapH - 5, b);   // the map's last plot
	const float x0 = a[0] - 64, x1 = b[0] + 64, y0 = a[1] - 64, y1 = b[1] + 64;
	memset(vp, 0, 16 * sizeof(float));
	vp[0] = 2.0f / (x1 - x0);
	vp[5] = 2.0f / (y1 - y0);
	vp[10] = 0.0f;
	vp[12] = -(x1 + x0) / (x1 - x0);
	vp[13] = -(y1 + y0) / (y1 - y0);
	vp[14] = 0.5f;
	vp[15] = 1.0f;
}

static void TestOutlineGpu()
{
	Target t;
	if(!t.make())
	{
		printf("FAIL: no WARP device\n");
		g_fail++;
		return;
	}
	const HeightGrid g = Grid(6, 4, false);
	std::vector<PlotState> s = States(6, 4, PlotState::Seen);
	s[2 * 6 + 3] = PlotState::Visible;
	OutlineFrame f;
	f.grid = &g;
	f.states = s.data();
	f.w = 6;
	f.h = 4;
	f.fogGeneration = 1;
	f.rtv = t.rtv;
	f.dsv = t.dsv;
	f.width = t.w;
	f.height = t.h;
	Ortho(g, f.viewProj);

	// off: nothing at all (no line, no draw, no frame counted)
	{
		Log log;
		VisibleOutline o(&Log::Fn, &log);
		o.configure(false, nullptr, true);
		CHECK(!o.on() && o.initDevice(t.dev).ok());
		t.clear(1.0f);
		o.frame(t.ctx, f);
		CHECK(t.lit(nullptr) == 0 && o.frames == 0 && log.lines.empty());
	}
	// the fog not drawn by this server: off for the session, one line
	{
		Log log;
		VisibleOutline o(&Log::Fn, &log);
		o.configure(true, nullptr, false);
		CHECK(!o.on() && o.failed() && log.count("off for this session") == 1 && log.has("render_fow=0"));
		t.clear(1.0f);
		o.initDevice(t.dev);
		o.frame(t.ctx, f);
		CHECK(t.lit(nullptr) == 0 && o.drawn == 0);
	}
	// on: drawn; the destination's alpha kept; nothing drawn where the depth is nearer (depth cleared to 0)
	Log log;
	VisibleOutline o(&Log::Fn, &log);
	o.configure(true, nullptr, true);
	CHECK(o.on() && log.has("in effect"));
	CHECK(o.initDevice(t.dev).ok());
	t.clear(1.0f);
	o.frame(t.ctx, f);
	bool alphaOk = false;
	const uint32_t litOn = t.lit(&alphaOk);
	CHECK(o.drawn == 1 && o.rebuilds == 1 && o.lastEdges == 6 && litOn > 50 && alphaOk);
	if(!(litOn > 50))
		printf("  lit pixels %u\n", litOn);
	t.clear(0.0f);
	o.frame(t.ctx, f);
	CHECK(t.lit(nullptr) == 0 && o.drawn == 2 && o.rebuilds == 1);   // same generation: no rebuild
	// every plot visible: no edge, nothing drawn (a new generation: rebuilt)
	std::vector<PlotState> all = States(6, 4, PlotState::Visible);
	OutlineFrame fa = f;
	fa.states = all.data();
	fa.fogGeneration = 2;
	t.clear(1.0f);
	o.frame(t.ctx, fa);
	CHECK(t.lit(nullptr) == 0 && o.rebuilds == 2 && o.lastEdges == 0);
	// E6: the fog lost in the middle of a session: nothing drawn, one line; back: one line, drawn again
	OutlineFrame fl = f;
	fl.states = nullptr;
	fl.fogGeneration = 3;
	const size_t before = log.lines.size();
	t.clear(1.0f);
	o.frame(t.ctx, fl);
	o.frame(t.ctx, fl);
	CHECK(t.lit(nullptr) == 0 && log.lines.size() == before + 1 && log.has("not drawn: the fog of war is not running") &&
	      o.waits[VisibleOutline::kWaitFog] == 2);
	OutlineFrame fg = f;
	fg.grid = nullptr;
	o.frame(t.ctx, fg);
	CHECK(log.has("not drawn: the height field is not there yet") && o.waits[VisibleOutline::kWaitGrid] == 1);
	OutlineFrame ft = f;
	ft.h = 3;
	o.frame(t.ctx, ft);
	CHECK(log.has("does not fit the height field") && o.waits[VisibleOutline::kWaitTable] == 1);
	t.clear(1.0f);
	o.frame(t.ctx, f);
	CHECK(log.has("drawn again") && t.lit(nullptr) == litOn && !o.failed());
	// E6: a draw that fails (no target): off for the session with one line; later frames draw nothing
	OutlineFrame fx = f;
	fx.rtv = nullptr;
	o.frame(t.ctx, fx);
	CHECK(o.failed() && !o.on() && o.drawErrors == 1 && log.count("off for this session") == 1);
	t.clear(1.0f);
	const int64_t drawnBefore = o.drawn;
	o.frame(t.ctx, f);
	CHECK(t.lit(nullptr) == 0 && o.drawn == drawnBefore);
	char line[512];
	o.totalsLine(line, sizeof(line));
	CHECK(strstr(line, "off (failed)") != nullptr && strstr(line, "errors build 0 draw 1") != nullptr);
	// a wrapping map: the pass draws three copies (one world width either side) and the frame still shows the line
	{
		Log l2;
		VisibleOutline w(&Log::Fn, &l2);
		w.configure(true, nullptr, true);
		w.initDevice(t.dev);
		const HeightGrid gw = Grid(6, 4, true);
		OutlineFrame fw = f;
		fw.grid = &gw;
		t.clear(1.0f);
		w.frame(t.ctx, fw);
		CHECK(w.drawn == 1 && t.lit(nullptr) > 50);
		w.releaseDevice();
		w.frame(t.ctx, fw);   // no device: nothing, no failure
		CHECK(w.drawn == 1 && !w.failed());
		CHECK(w.initDevice(t.dev).ok());
		w.frame(t.ctx, fw);
		CHECK(w.drawn == 2);
	}
	// the renderer refuses a matrix that is not finite, and a draw before init
	{
		OutlineRenderer r;
		const float rgba[4] = {1, 1, 1, 1};
		CHECK(!r.draw(t.ctx, t.rtv, t.dsv, t.w, t.h, f.viewProj, 0, rgba).ok());
		CHECK(r.init(t.dev).ok());
		std::vector<OutlineVertex> v;
		CHECK(BuildOutline(g, s.data(), 6, 4, OutlineParams(), v, nullptr).ok() && r.upload(t.ctx, v).ok());
		float bad[16];
		memcpy(bad, f.viewProj, sizeof(bad));
		bad[3] = INFINITY;
		CHECK(!r.draw(t.ctx, t.rtv, t.dsv, t.w, t.h, bad, 0, rgba).ok());
		CHECK(r.draw(t.ctx, t.rtv, t.dsv, t.w, t.h, f.viewProj, 0, rgba).ok());
		CHECK(!r.draw(t.ctx, t.rtv, t.dsv, 0, t.h, f.viewProj, 0, rgba).ok());
		// the context's state is put back: the render target bound before the draw is bound after it
		ID3D11RenderTargetView* none = nullptr;
		t.ctx->OMSetRenderTargets(1, &none, nullptr);
		CHECK(r.draw(t.ctx, t.rtv, t.dsv, t.w, t.h, f.viewProj, 0, rgba).ok());
		ID3D11RenderTargetView* after = nullptr;
		t.ctx->OMGetRenderTargets(1, &after, nullptr);
		CHECK(after == nullptr);
		if(after)
			after->Release();
	}
}

// ---- the module: the effective state from the options, the registry ----
static unsigned P(const char* text, Vp64Opt::Options& o) { return Vp64Opt::Parse(text, strlen(text), o, nullptr, nullptr); }

static void TestModule()
{
	CHECK(g_registrations == 1 && g_factory != nullptr);   // srv_extras.cpp's registrar ran at start-up
	std::unique_ptr<SceneExtras> m = MakeSceneExtras();
	CHECK(m != nullptr);
	Log log;
	m->setLog(&Log::Fn, &log);
	struct Case
	{
		const char* text;
		bool fog;
		bool on;
	};
	const Case cases[] = {
		{"", true, false},                                                              // every default: off
		{"[Extras]\nVisibleAreaOutline = 1\n", true, false},                            // the category switch at 0
		{"[Extras]\nEnableVisualAdditions = 1\n", true, false},                         // its own flag at 0
		{"[Extras]\nEnableVisualAdditions = 1\nVisibleAreaOutline = 1\n", true, true},  // both on
		{"[Extras]\nEnableVisualAdditions = 1\nVisibleAreaOutline = 1\n", false, false},   // the fog off: off (E6)
		// E5: alone and with every other extra and switch on
		{"[Extras]\nEnableBugfixes = 0\nEnableVisualAdditions = 1\nVisibleAreaOutline = 1\n", true, true},
		{"[Extras]\nEnableBugfixes = 1\nEnableVisualAdditions = 1\nVisibleAreaOutline = 1\n", true, true},
	};
	for(size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); ++i)
	{
		Vp64Opt::Options o;
		P(cases[i].text, o);
		m->configure(o, cases[i].fog);
		const bool ok = m->anyOn() == cases[i].on;
		if(!ok)
			printf("  module case %u: anyOn %d\n", (unsigned)i, (int)m->anyOn());
		CHECK(ok);
	}
	// a batch is taken whatever it holds; a frame with every input missing draws nothing and does not fail
	SrvFeed::Batch b;
	SrvFeed::Event e = {};
	e.kind = SrvFeed::kFowChanged;
	b.events.push_back(e);
	m->onBatch(b);
	Target t;
	CHECK(t.make());
	CHECK(m->initDevice(t.dev).ok());
	ExtrasFrame f;
	f.rtv = t.rtv;
	f.width = t.w;
	f.height = t.h;
	t.clear(1.0f);
	m->draw(t.ctx, f);
	CHECK(m->anyOn() && t.lit(nullptr) == 0 && log.has("not drawn: the fog of war is not running"));
	// the frame passed through: grid and states given, the line drawn
	const HeightGrid g = Grid(6, 4, false);
	std::vector<PlotState> s = States(6, 4, PlotState::Seen);
	s[2 * 6 + 3] = PlotState::Visible;
	f.dsv = t.dsv;
	f.grid = &g;
	f.fowStates = s.data();
	f.fowW = 6;
	f.fowH = 4;
	f.fowGeneration = 5;
	Ortho(g, f.viewProj);
	t.clear(1.0f);
	m->draw(t.ctx, f);
	CHECK(t.lit(nullptr) > 50);
	char line[512];
	m->totalsLine(line, sizeof(line));
	CHECK(strstr(line, "extras: VisibleAreaOutline: on;") != nullptr && strstr(line, "drawn 1") != nullptr);
	// off again: draw does nothing
	Vp64Opt::Options off;
	m->configure(off, true);
	t.clear(1.0f);
	m->draw(t.ctx, f);
	CHECK(!m->anyOn() && t.lit(nullptr) == 0);
	m->releaseDevice();
}

// ---- ticket 4940: the road layout choice (RoadLayoutChoiceSlot, RoadStyleFor) and the producer that reads it ----
static SrvFeed::PlotRecord RoadPlot(bool road)
{
	SrvFeed::PlotRecord r;
	memset(&r, 0, sizeof(r));
	r.route = road ? 0 : -1;
	r.routeState = road ? 0 : -1;
	r.improvement = -1;
	r.resource = -1;
	r.feature = -1;
	r.owner = -1;
	r.improvementState = -1;
	r.fow = 3;
	return r;
}

// One production of a producer made with `c` in the slot, on a W x H map where every plot has a road (the dense case):
// the decals and the edges the ring rule left out. The slot is put back as it was.
static bool ProduceDense(const RoadLayoutChoice& c, size_t& decals, uint32_t& rejected, std::string& said)
{
	// static: MSVC cl (the --asan build) rejects naming a non-static local in a lambda without capturing it (C3493),
	// even a constant the standard lets it use uncaptured; clang-cl (the plain build) accepts both (ticket 0726)
	static const uint32_t W = 8, H = 8;
	const RoadLayoutChoice keep = RoadLayoutChoiceSlot();
	RoadLayoutChoiceSlot() = c;
	RoadLayoutProducer p;
	RoadLayoutChoiceSlot() = keep;
	Log log;
	p.setLog(&Log::Fn, &log);
	SceneRoadsOptions o;
	o.threaded = false;
	p.setOptions(o);
	std::vector<SrvFeed::PlotRecord> rec(W * H, RoadPlot(true));
	p.setTable([rec](std::vector<SrvFeed::PlotRecord>& out, uint32_t& g, uint32_t& w, uint32_t& h) {
		out = rec;
		g = 1;
		w = W;
		h = H;
	});
	const float world[4] = {0.0f, 0.0f, 64.0f * W + 64.0f, 64.0f * H + 256.0f};
	p.setWorld(world, 1, false, 0.0f, 0.0f);
	if(!p.settle(10000) || !p.haveDecals())
		return false;
	decals = p.decals().decals.size();
	rejected = p.lastRejected;
	said.clear();
	for(const std::string& l : log.lines)
		if(l.find("roadlayout: field of load") != std::string::npos)
			said = l;
	return true;
}

static void TestRoadLayoutChoice()
{
	namespace rx = c5r::extras::roads;
	// the slot's default: the tidy layout (what ticket 4934's producer always laid out)
	const RoadLayoutChoice def;
	CHECK(def.layout == 1 && def.junction == 0 && def.jitter == 0);
	// the style of each choice
	const rx::LayoutOptions tidy = RoadStyleFor(def), prod = ProductRoadStyle();
	CHECK(tidy.style == prod.style && tidy.connect == rx::Connect::Tidy && tidy.junction == rx::Junction::Through &&
	      tidy.lineJitter == 0.0f && tidy.filletRadius == 22.0f && tidy.mergeLength == 22.0f);
	RoadLayoutChoice c;
	c.layout = 1;
	c.junction = 2;
	c.jitter = 5;   // layout 1 does not use the shape
	const rx::LayoutOptions t2 = RoadStyleFor(c);
	CHECK(t2.connect == rx::Connect::Tidy && t2.junction == rx::Junction::Through && t2.lineJitter == 0.0f);
	const rx::Junction want[4] = {rx::Junction::Through, rx::Junction::Cross, rx::Junction::Ring, rx::Junction::Rosette};
	for(int j = 0; j <= 3; ++j)
		for(int t = 0; t <= 7; ++t)
		{
			c.layout = 2;
			c.junction = j;
			c.jitter = t;
			const rx::LayoutOptions a = RoadStyleFor(c);
			CHECK(a.connect == rx::Connect::All && a.junction == want[j] && a.lineJitter == (float)t && a.style == prod.style &&
			      a.filletRadius == 22.0f && a.mergeLength == 22.0f);
		}
	// clamped (the parsers refuse these first)
	c.junction = 9;
	c.jitter = 99;
	CHECK(RoadStyleFor(c).junction == rx::Junction::Rosette && RoadStyleFor(c).lineJitter == 7.0f);
	c.junction = -1;
	c.jitter = -1;
	CHECK(RoadStyleFor(c).junction == rx::Junction::Through && RoadStyleFor(c).lineJitter == 0.0f);
	// the ranges, with the first bad value named
	std::string why;
	RoadLayoutChoice v;
	CHECK(ValidRoadLayoutChoice(v, why));
	v.layout = 2;
	v.junction = 3;
	v.jitter = 7;
	CHECK(ValidRoadLayoutChoice(v, why));
	const struct
	{
		int layout, junction, jitter;
		const char* why;
	} bad[] = {{0, 0, 0, "layout 0 is not 1 or 2"}, {3, 0, 0, "layout 3"}, {2, 4, 0, "junction 4 is not 0..3"},
	           {2, -1, 0, "junction -1"}, {2, 0, 8, "jitter 8 is not 0..7"}, {2, 0, -1, "jitter -1"}};
	for(const auto& b : bad)
	{
		RoadLayoutChoice x;
		x.layout = b.layout;
		x.junction = b.junction;
		x.jitter = b.jitter;
		why.clear();
		const bool ok = !ValidRoadLayoutChoice(x, why) && why.find(b.why) != std::string::npos;
		if(!ok)
			printf("  ValidRoadLayoutChoice %d %d %d: %s\n", b.layout, b.junction, b.jitter, why.c_str());
		CHECK(ok);
	}
	// the start line's text
	CHECK(RoadLayoutChoiceText(def) == "layout 1 (tidy, variant (e))");
	c.layout = 2;
	c.junction = 1;
	c.jitter = 3;
	CHECK(RoadLayoutChoiceText(c) == "layout 2 (all connections), junction cross, jitter 3");
	// the producer reads the slot once, when it is made: a later change of the slot changes no producer that exists
	{
		const RoadLayoutChoice keep = RoadLayoutChoiceSlot();
		RoadLayoutChoiceSlot() = c;
		RoadLayoutProducer p;
		RoadLayoutChoiceSlot() = def;
		CHECK(p.choice().layout == 2 && p.choice().junction == 1 && p.choice().jitter == 3 &&
		      p.style().connect == rx::Connect::All && p.style().junction == rx::Junction::Cross && p.style().lineJitter == 3.0f);
		RoadLayoutProducer q;
		CHECK(q.choice().layout == 1 && q.style().connect == rx::Connect::Tidy);
		RoadLayoutChoiceSlot() = keep;
	}
	// a production of each on the dense map: all connections leaves no edge out and draws more decals than the tidy layout,
	// and the producer names its layout in the load's line; the same choice twice gives the same decals (deterministic)
	{
		size_t d1 = 0, d2 = 0, d2b = 0;
		uint32_t r1 = 0, r2 = 0, r2b = 0;
		std::string s1, s2, s2b;
		CHECK(ProduceDense(def, d1, r1, s1));
		CHECK(ProduceDense(c, d2, r2, s2));
		CHECK(ProduceDense(c, d2b, r2b, s2b));
		const bool ok = r1 > 0 && r2 == 0 && d2 > d1 && d2b == d2 && r2b == 0 &&
		                s1.find("layout 1 (tidy, variant (e))") != std::string::npos &&
		                s2.find("layout 2 (all connections), junction cross, jitter 3") != std::string::npos;
		if(!ok)
			printf("  dense: tidy %zu decals %u left out (%s); all %zu decals %u left out (%s); again %zu\n", d1, r1, s1.c_str(), d2,
			       r2, s2.c_str(), d2b);
		CHECK(ok);
	}
	// ticket 0807: the city connections' look, under either layout; the default is 1x and one strip (the output as before)
	{
		CHECK(def.roadConn == 0 && def.railConn == 0);
		CHECK(tidy.connectionWidth[0] == 1.0f && tidy.connectionWidth[1] == 1.0f && !tidy.connectionLanes[0] &&
		      !tidy.connectionLanes[1]);
		// ticket 5853 (fork #119): 7, two lanes as wide as 5's with 4's gap; 0..6 keep 0807's lanes (kLaneHalf, kLaneCentre)
		const float wantC[8] = {1.0f, 1.25f, 1.5f, 1.75f, 1.0f, 1.5f, 1.75f, 1.4f};
		for(int layout = 1; layout <= 2; ++layout)
			for(int vc = 0; vc <= 7; ++vc)
			{
				RoadLayoutChoice x;
				x.layout = layout;
				x.roadConn = vc;
				x.railConn = 7 - vc;   // the two kinds separate
				std::string whyc;
				CHECK(ValidRoadLayoutChoice(x, whyc));
				const rx::LayoutOptions a = RoadStyleFor(x);
				float w = 0, lh = 0, lc = 0;
				bool l = false;
				ConnectionLookOf(vc, w, l);
				CHECK(a.connectionWidth[0] == wantC[vc] && a.connectionWidth[1] == wantC[7 - vc] && a.connectionLanes[0] == (vc >= 4) &&
				      a.connectionLanes[1] == (7 - vc >= 4) && w == wantC[vc] && l == (vc >= 4));
				ConnectionLookOf(vc, w, l, lh, lc);
				CHECK(w == wantC[vc] && l == (vc >= 4) && a.connectionLaneHalf[0] == lh && a.connectionLaneCentre[0] == lc);
				if(vc < 7)
					CHECK(lh == rx::kLaneHalf && lc == rx::kLaneCentre);
				else
				{   // each lane 0.6 x the band's half width (5's: 1.5 x 0.4), the gap's half 0.2 x it (4's: 1 x (0.6 - 0.4))
					CHECK(std::fabs(w * lh - 0.6f) < 1e-5f && std::fabs(w * (lc - lh) - 0.2f) < 1e-5f && std::fabs(lh + lc - 1.0f) < 1e-5f);
				}
				const int vr = 7 - vc;
				CHECK(a.connectionLaneHalf[1] == (vr == 7 ? 3.0f / 7.0f : rx::kLaneHalf) &&
				      a.connectionLaneCentre[1] == (vr == 7 ? 4.0f / 7.0f : rx::kLaneCentre));
			}
		{   // clamped (the parsers refuse these first)
			float w = 0;
			bool l = true;
			ConnectionLookOf(-1, w, l);
			CHECK(w == 1.0f && !l);
			ConnectionLookOf(9, w, l);
			CHECK(w == 1.4f && l);   // 7 since ticket 5853
		}
		const struct
		{
			int road, rail;
			const char* why;
		} badc[] = {{8, 0, "road connection look 8 is not 0..7"}, {-1, 0, "road connection look -1"},
		            {0, 8, "railroad connection look 8 is not 0..7"}, {0, -1, "railroad connection look -1"}};
		for(const auto& b : badc)
		{
			RoadLayoutChoice x;
			x.roadConn = b.road;
			x.railConn = b.rail;
			std::string whyc;
			const bool ok = !ValidRoadLayoutChoice(x, whyc) && whyc.find(b.why) != std::string::npos;
			if(!ok)
				printf("  ValidRoadLayoutChoice connection %d %d: %s\n", b.road, b.rail, whyc.c_str());
			CHECK(ok);
		}
		RoadLayoutChoice x;
		x.roadConn = 2;
		x.railConn = 4;
		CHECK(RoadLayoutChoiceText(x) == "layout 1 (tidy, variant (e)); city connections: roads 1.50x, railroads 1.00x two lanes");
		// a production with the look: the same network and decal count as the plain one (a width changes no piece), and the
		// load's line names the look
		size_t dd = 0;
		uint32_t rr = 0;
		std::string ss;
		CHECK(ProduceDense(x, dd, rr, ss));
		size_t d1 = 0;
		uint32_t r1 = 0;
		std::string s1;
		CHECK(ProduceDense(def, d1, r1, s1));
		const bool ok = dd == d1 && rr == r1 && ss.find("city connections: roads 1.50x") != std::string::npos;
		if(!ok)
			printf("  dense with the connection look: %zu decals (%zu plain), %u left out (%u), %s\n", dd, d1, rr, r1, ss.c_str());
		CHECK(ok);
	}
}

// ---- ticket 5146: [Extras] RoadConnectionAnyOwner (research/05 extras.md X3.16) ----
// The owner's case (Carthage - Hippo Regius, 0.1b6) in unowned_bands.py's shape (server/evidence/5082): a connection whose
// plots inside the owner's borders have route state 6 / 7 and whose plots on land nobody owns, or another player owns,
// have the plain state 0 / 1, because the DLL asks the plot's owner only. The feed marks those plots with flags bit 5
// while the extra is in effect (srv_remote_feed.cpp); the producer then draws them in the connection band. Off: no bit,
// the bands of today.
namespace
{
const uint32_t kAW = 12, kAH = 10;
struct AnyOwnerPlot
{
	int x, y, owner, route, state;   // route: 0 road, 1 railroad; state: the DLL's eRoadTypes
	bool onConnection;               // a plain plot on some player's connection (the feed's bit when the extra is on)
};
// row 4: player 0's road connection, its middle three plots nobody's, then one plot of player 1 (another
// civilization) on it; row 6: player 2's railroad connection across one unowned plot; row 8: a plain road on nobody's
// land on no connection, and a pillaged plot (state 2) the feed never marks (the producer must not change it either)
const AnyOwnerPlot kAnyOwnerPlots[] = {
	{2, 4, 0, 0, 6, false}, {3, 4, -1, 0, 0, true}, {4, 4, -1, 0, 0, true}, {5, 4, -1, 0, 0, true}, {6, 4, 0, 0, 6, false},
	{7, 4, 1, 0, 0, true},  {8, 4, 0, 0, 6, false},
	{2, 6, 2, 1, 7, false}, {3, 6, -1, 1, 1, true}, {4, 6, 2, 1, 7, false},
	{2, 8, -1, 0, 0, false}, {3, 8, -1, 0, 0, false}, {5, 8, -1, 0, 2, false},
};
// mode 0: the extra off (no bit); 1: on (the bit on the plain plots of a connection); 2: the reference, those plots with
// the DLL's connection state itself (6 road, 7 railroad), what the base game's owner-blind rule would have handed the EXE
std::vector<SrvFeed::PlotRecord> AnyOwnerTable(int mode)
{
	std::vector<SrvFeed::PlotRecord> t(kAW * kAH);
	for(SrvFeed::PlotRecord& r : t)
	{
		memset(&r, 0, sizeof(r));
		r.terrain = r.feature = r.route = r.owner = -1;
		r.resource = r.improvement = -1;
		r.improvementState = r.routeState = -1;
		r.fow = 3;
	}
	for(const AnyOwnerPlot& p : kAnyOwnerPlots)
	{
		SrvFeed::PlotRecord& r = t[(size_t)(p.y * (int)kAW + p.x)];
		r.route = (int8_t)p.route;
		r.owner = (int8_t)p.owner;
		r.routeState = (int8_t)p.state;
		r.flags = (uint8_t)(p.state == 2 || p.state == 3 ? 4 : 0);
		if(p.onConnection && mode == 1)
			r.flags = (uint8_t)(r.flags | SrvFeed::kPlotFlagConnectionAnyOwner);
		if(p.onConnection && mode == 2)
			r.routeState = (int8_t)(p.route == 0 ? 6 : 7);
	}
	// the robustness case: a bit on a pillaged plot (the feed sets it only on states 0 / 1) keeps the pillaged band
	if(mode == 1)
		t[8 * kAW + 5].flags = (uint8_t)(t[8 * kAW + 5].flags | SrvFeed::kPlotFlagConnectionAnyOwner);
	return t;
}
bool SameRoadDecals(const roadsx::RoadDecals& a, const roadsx::RoadDecals& b)
{
	if(a.decals.size() != b.decals.size() || a.vertices.size() != b.vertices.size() || a.owner != b.owner ||
	   a.textures != b.textures)
		return false;
	if(!a.vertices.empty() && memcmp(a.vertices.data(), b.vertices.data(), a.vertices.size() * sizeof(a.vertices[0])) != 0)
		return false;
	for(size_t i = 0; i < a.decals.size(); ++i)
	{
		const c5r::decal::Decal &p = a.decals[i], &q = b.decals[i];
		if(memcmp(p.rect, q.rect, sizeof(p.rect)) != 0 || p.priority != q.priority || p.pass != q.pass ||
		   memcmp(p.texture, q.texture, sizeof(p.texture)) != 0 || p.firstVertex != q.firstVertex ||
		   p.vertexCount != q.vertexCount || p.listOrder != q.listOrder || p.hash != q.hash)
			return false;
	}
	return true;
}
}  // namespace

static void TestConnectionAnyOwner()
{
	namespace rx = c5r::extras::roads;
	CHECK(SrvFeed::kPlotFlagConnectionAnyOwner == 32);   // flags bit 5: bits 0-4 are taken (srv_feed.h)
	rx::MapIn off, on, ref;
	CHECK(RoadMapFromTable(AnyOwnerTable(0), kAW, kAH, false, off));
	CHECK(RoadMapFromTable(AnyOwnerTable(1), kAW, kAH, false, on));
	CHECK(RoadMapFromTable(AnyOwnerTable(2), kAW, kAH, false, ref));
	// unowned_bands.py's table: (owner, state) -> the band each plot gets, off and on
	int offPlain = 0, onConn = 0, unchanged = 0, wrong = 0;
	for(const AnyOwnerPlot& p : kAnyOwnerPlots)
	{
		const size_t i = (size_t)(p.y * (int)kAW + p.x);
		const rx::Band plain = p.route == 0 ? rx::kBandRoad : rx::kBandRail;
		const rx::Band conn = p.route == 0 ? rx::kBandRoadTrade : rx::kBandRailTrade;
		const rx::Band asRead = rx::bandFromFeed(p.route, p.state, (p.state == 2 || p.state == 3) ? 4u : 0u);
		if(off.plots[i].band != asRead)   // off: today's band, byte for byte
			wrong++;
		if(p.onConnection)
		{
			offPlain += off.plots[i].band == plain ? 1 : 0;
			onConn += on.plots[i].band == conn ? 1 : 0;
			if(on.plots[i].band != conn)
				printf("  RoadConnectionAnyOwner: plot (%d,%d) owner %d state %d: band %u on, want %u\n", p.x, p.y, p.owner,
				       p.state, (unsigned)on.plots[i].band, (unsigned)conn);
		}
		else
			unchanged += on.plots[i].band == off.plots[i].band ? 1 : 0;
	}
	const int nConn = 5, nOther = (int)(sizeof(kAnyOwnerPlots) / sizeof(kAnyOwnerPlots[0])) - nConn;
	CHECK(wrong == 0 && offPlain == nConn);   // off: the connection's unowned and foreign plots plain, as stock
	CHECK(onConn == nConn);                    // on: every one of them in the connection band
	CHECK(unchanged == nOther);                // on: the rest as off (state 6 / 7, the plain road nobody uses, pillaged)
	CHECK(on.plots[8 * kAW + 5].band == rx::kBandRoadPillaged);
	// the whole map: on = the reference (as if the DLL had handed state 6 / 7), off = the reference nowhere on those plots
	bool sameRef = on.plots.size() == ref.plots.size();
	for(size_t i = 0; sameRef && i < on.plots.size(); ++i)
		sameRef = on.plots[i].band == ref.plots[i].band;
	CHECK(sameRef);
	// the drawn decals, with the stock connection look (0) and a chosen one (road 5, railroad 4): on is byte for byte the
	// reference's production, off differs from it (the negative), off is today's (the table without any bit)
	for(int look = 0; look < 2; ++look)
	{
		RoadLayoutChoice c;
		c.roadConn = look ? 5 : 0;
		c.railConn = look ? 4 : 0;
		const rx::LayoutOptions o = RoadStyleFor(c);
		rx::Network n0, n1, n2;
		rx::RoadDecals d0, d1, d2;
		CHECK(rx::produce(off, o, n0, d0).ok() && rx::produce(on, o, n1, d1).ok() && rx::produce(ref, o, n2, d2).ok());
		CHECK(!d0.empty() && SameRoadDecals(d1, d2));
		CHECK(!SameRoadDecals(d0, d1));
		uint32_t moved = 0;   // decals on the connection's plain plots that changed
		for(size_t k = 0; k < d0.decals.size() && k < d1.decals.size(); ++k)
			moved += d0.decals[k].hash != d1.decals[k].hash ? 1 : 0;
		if(!moved)
			printf("  RoadConnectionAnyOwner look %d: no decal changed\n", look);
		CHECK(moved > 0);
	}
}

// ---- ticket 5169: a branch off a city connection drawn plain (fork #41's second report, research/05 extras.md X3.18) ----
// A road connection on row 4 of a 14 x 12 table: (2,4) .. (9,4), player 0's, with (4,4) and (5,4) on nobody's land (state
// 0, the feed's bit 5 when RoadConnectionAnyOwner is on); plain branches (state 0, on no connection) of two plots off (5,4)
// to the north-east and off (8,4) to the north-west. Under every connection look 1-6 (srv_extra_roads.cpp RoadStyleFor) a
// connection plot's piece that ends only on an edge leaving the connection is drawn plain; with the key on the unowned
// plots are connection plots like the owned ones (the production byte for byte that of the table with state 6 there).
namespace
{
const uint32_t kBW = 14, kBH = 12;
float HalfPos(uint16_t h)   // a non-negative half float (the decal vertices' positions in their rectangle)
{
	const int e = (h >> 10) & 31, man = h & 1023;
	return e ? ldexpf(1.0f + man / 1024.0f, e - 15) : ldexpf(man / 1024.0f, -14);
}
// decal k's vertices: the largest and smallest distance (iso) from its own centre line. Ticket 5698: two lanes close into
// one track over the last kLaneMergeHold + kLaneMergeLength of an end on a seam with a one-strip neighbour (fork #103), so
// on a piece long enough (more than twice that and 5 more) only the vertices whose nearest point on the line lies farther
// than that (and half a sample) from both ends count; a shorter piece counts all of them, as before.
void PieceSpread(const c5r::extras::roads::RoadDecals& r, size_t k, float& lo, float& hi)
{
	namespace rx = c5r::extras::roads;
	std::vector<float> p;
	for(uint32_t j = r.lineStart[k]; j < r.lineStart[k + 1]; ++j)
		if(r.lines[2 * j] == r.lines[2 * j])   // not the NaN pair
		{
			p.push_back(r.lines[2 * j]);
			p.push_back(r.lines[2 * j + 1]);
		}
	float total = 0;
	for(size_t i = 0; i + 3 < p.size(); i += 2)
		total += sqrtf((p[i + 2] - p[i]) * (p[i + 2] - p[i]) + (p[i + 3] - p[i + 1]) * (p[i + 3] - p[i + 1]));
	const float zone = rx::kLaneMergeHold + rx::kLaneMergeLength + 0.5f;
	const bool skipEnds = total > 2 * zone + 5;
	const c5r::decal::Decal& d = r.decals[k];
	lo = 1e9f;
	hi = 0;
	for(uint32_t v = d.firstVertex; v < d.firstVertex + d.vertexCount; ++v)
	{
		const float x = d.rect[0] + HalfPos(r.vertices[v].px) * (d.rect[2] - d.rect[0]);
		const float y = (d.rect[1] + HalfPos(r.vertices[v].py) * (d.rect[3] - d.rect[1])) * rx::kIsoY;
		float best = 1e9f, bestArc = 0, acc = 0;
		for(size_t i = 0; i + 3 < p.size(); i += 2)
		{
			const float ex = p[i + 2] - p[i], ey = p[i + 3] - p[i + 1], l2 = ex * ex + ey * ey;
			float t = l2 > 1e-12f ? ((x - p[i]) * ex + (y - p[i + 1]) * ey) / l2 : 0.0f;
			t = t < 0 ? 0 : t > 1 ? 1 : t;
			const float dx = x - (p[i] + ex * t), dy = y - (p[i + 1] + ey * t);
			const float dist = sqrtf(dx * dx + dy * dy);
			if(dist < best)
			{
				best = dist;
				bestArc = acc + t * sqrtf(l2);
			}
			acc += sqrtf(l2);
		}
		if(skipEnds && (bestArc <= zone || bestArc >= total - zone))
			continue;
		lo = fminf(lo, best);
		hi = fmaxf(hi, best);
	}
}
// mode 0: the key off; 1: on (bit 5 on the unowned connection plots); 2: the reference (state 6 on them)
std::vector<SrvFeed::PlotRecord> BranchTable(int mode)
{
	namespace rx = c5r::extras::roads;
	std::vector<SrvFeed::PlotRecord> t(kBW * kBH);
	for(SrvFeed::PlotRecord& r : t)
	{
		memset(&r, 0, sizeof(r));
		r.terrain = r.feature = r.route = r.owner = -1;
		r.resource = r.improvement = -1;
		r.improvementState = r.routeState = -1;
		r.fow = 3;
	}
	auto set = [&](int x, int y, int owner, int state, bool bit) {
		SrvFeed::PlotRecord& r = t[(size_t)(y * (int)kBW + x)];
		r.route = 0;
		r.owner = (int8_t)owner;
		r.routeState = (int8_t)state;
		if(bit)
			r.flags = (uint8_t)(r.flags | SrvFeed::kPlotFlagConnectionAnyOwner);
	};
	for(int x = 2; x <= 9; ++x)
	{
		const bool unowned = x == 4 || x == 5;
		set(x, 4, unowned ? -1 : 0, unowned && mode != 2 ? 0 : 6, unowned && mode == 1);
	}
	rx::MapIn shape;   // for the neighbours
	shape.width = kBW;
	shape.height = kBH;
	shape.plots.resize(kBW * kBH);
	const int from[2][3] = {{5, 4, 1}, {8, 4, 2}};   // x, y, direction (1 north-east, 2 north-west)
	for(const auto& b : from)
	{
		int x = b[0], y = b[1];
		for(int s = 0; s < 2; ++s)
		{
			int nx, ny;
			rx::neighbour(shape, x, y, b[2], nx, ny);
			x = nx;
			y = ny;
			set(x, y, 0, 0, false);
		}
	}
	return t;
}
}  // namespace

static void TestConnectionBranch()
{
	namespace rx = c5r::extras::roads;
	rx::MapIn off, on, ref;
	CHECK(RoadMapFromTable(BranchTable(0), kBW, kBH, false, off));
	CHECK(RoadMapFromTable(BranchTable(1), kBW, kBH, false, on));
	CHECK(RoadMapFromTable(BranchTable(2), kBW, kBH, false, ref));
	for(int look = 0; look <= 7; ++look)   // 7: ticket 5853
	{
		RoadLayoutChoice c;
		c.roadConn = look;
		const rx::LayoutOptions o = RoadStyleFor(c);
		const float w = rx::drawnHalfWidth(rx::kBandRoadTrade, o), plainW = rx::bandLook(rx::kBandRoad).halfWidth;
		const bool lanes = rx::drawnLanes(rx::kBandRoadTrade, o);
		for(int mode = 0; mode < 2; ++mode)
		{
			const rx::MapIn& m = mode ? on : off;
			rx::Network n;
			rx::RoadDecals d, dr;
			CHECK(rx::produce(m, o, n, d).ok());
			if(mode)
			{   // on: the unowned plots drawn as the owned ones, the branch rule included
				rx::Network nr;
				CHECK(rx::produce(ref, o, nr, dr).ok() && SameRoadDecals(d, dr));
			}
			if(!look)
				continue;   // the stock connection band: one width, nothing to tell apart by geometry
			// the connection plots' pieces: the ones ending on a branch's edge plain, the rest in the look
			int plainPieces = 0, lookPieces = 0;
			for(size_t k = 0; k < d.decals.size(); ++k)
			{
				const uint32_t i = d.owner[k];
				if(m.plots[i].band != rx::kBandRoadTrade)
					continue;
				float lo, hi;
				PieceSpread(d, k, lo, hi);
				const bool inLook = lanes ? lo > 0.5f * (rx::drawnLaneCentre(rx::kBandRoadTrade, o) - rx::drawnLaneHalf(rx::kBandRoadTrade, o)) * w
				                          : hi > 0.5f * (w + plainW);
				(inLook ? lookPieces : plainPieces)++;
			}
			// off: (4,4) and (5,4) are plain plots, so (3,4) and (6,4) end the connection there (their pieces stay in the
			// look up to the edge's middle) and the branch off (5,4) leaves a plain plot: one plain piece, off (8,4); on:
			// both branches leave a connection plot: two plain pieces
			const int want = mode ? 2 : 1;
			if(plainPieces != want)
				printf("  connection branch: look %d key %s: %d plain pieces on connection plots (want %d), %d in the look\n", look,
				       mode ? "on" : "off", plainPieces, want, lookPieces);
			CHECK(plainPieces == want && lookPieces > 0);
		}
	}
}

// Ticket 5244 (fork #58; research/05 extras.md X3.22): two road connections on neighbouring rows (route state 6, rows 4
// and 5, x 2..11), through the producer's path (RoadMapFromTable + RoadStyleFor), RoadLayout 1 and 2 (junction through),
// every look 1-6: a piece of a connection plot ending on the middle of a rung (an edge between the rows' inner plots,
// x 4..9) is drawn plain, never in the look; under layout 2 there are such pieces. Against main's roads.cpp every rung
// piece was in the look.
static void TestConnectionRungs()
{
	namespace rx = c5r::extras::roads;
	std::vector<SrvFeed::PlotRecord> t(kBW * kBH);
	for(SrvFeed::PlotRecord& r : t)
	{
		memset(&r, 0, sizeof(r));
		r.terrain = r.feature = r.route = r.owner = -1;
		r.resource = r.improvement = -1;
		r.improvementState = r.routeState = -1;
		r.fow = 3;
	}
	for(int y = 4; y <= 5; ++y)
		for(int x = 2; x <= 11; ++x)
		{
			SrvFeed::PlotRecord& r = t[(size_t)(y * (int)kBW + x)];
			r.route = 0;
			r.owner = 0;
			r.routeState = 6;
		}
	rx::MapIn m;
	CHECK(RoadMapFromTable(t, kBW, kBH, false, m));
	for(int layout = 1; layout <= 2; ++layout)
		for(int look = 1; look <= 7; ++look)   // 7: ticket 5853
		{
			RoadLayoutChoice c;
			c.layout = layout;
			c.roadConn = look;
			const rx::LayoutOptions o = RoadStyleFor(c);
			const float w = rx::drawnHalfWidth(rx::kBandRoadTrade, o), plainW = rx::bandLook(rx::kBandRoad).halfWidth;
			const bool lanes = rx::drawnLanes(rx::kBandRoadTrade, o);
			rx::Network n;
			rx::RoadDecals d;
			CHECK(rx::produce(m, o, n, d).ok());
			int rungPieces = 0, rungInLook = 0;
			for(size_t k = 0; k < d.decals.size(); ++k)
			{
				const uint32_t i = d.owner[k];
				const int x = (int)(i % kBW), y = (int)(i / kBW);
				if(x < 4 || x > 9)
					continue;
				// the piece's two ends (iso), against the middles of the plot's edges to the other row's inner plots
				uint32_t a = d.lineStart[k], b = d.lineStart[k + 1];
				while(b > a && std::isnan(d.lines[2 * (b - 1)]))
					--b;
				if(b - a < 2)
					continue;
				const float ends[2][2] = {{d.lines[2 * a], d.lines[2 * a + 1]}, {d.lines[2 * (b - 1)], d.lines[2 * (b - 1) + 1]}};
				bool rung = false;
				for(int dir = 0; dir < 6 && !rung; ++dir)
				{
					int nx, ny;
					if(!rx::neighbour(m, x, y, dir, nx, ny) || ny == y || nx < 4 || nx > 9)
						continue;
					float ax, ay, bx, by;
					rx::plotCentre(x, y, ax, ay);
					rx::plotCentre(nx, ny, bx, by);
					const float mx = (ax + bx) / 2, my = (ay + by) / 2 * rx::kIsoY;
					for(const auto& e : ends)
						if(std::fabs(e[0] - mx) < 0.5f && std::fabs(e[1] - my) < 0.5f)
							rung = true;
				}
				if(!rung)
					continue;
				++rungPieces;
				float lo, hi;
				PieceSpread(d, k, lo, hi);
				if(lanes ? lo > 0.5f * (rx::drawnLaneCentre(rx::kBandRoadTrade, o) - rx::drawnLaneHalf(rx::kBandRoadTrade, o)) * w
				         : hi > 0.5f * (w + plainW))
					++rungInLook;
			}
			if(rungInLook)
				printf("  connection rungs: layout %d look %d: %d of %d rung pieces in the look (want 0)\n", layout, look, rungInLook,
				       rungPieces);
			CHECK(rungInLook == 0);
			if(layout == 2)
				CHECK(rungPieces > 0);
		}
	printf("ok   ticket 5244: rungs between parallel connections drawn plain (%d checks so far)\n", g_pass);
}

// Ticket 5192 (fork #44; research/05 extras.md X3.21): RoadMapFromTable marks a fort or citadel on a route plot as a hub
// (PlotIn::city = kHubFort) from the improvement types the feed's snapshot loop published by art define
// (SrvRoadHubImprovementTagSeen, srv_extra_roads.cpp). Against main this file does not link (no such function): the
// failing-first of the server side; the generator's own is roads_test.cpp fort_and_citadel_neighbours_join_it.
void SrvRoadHubImprovementTagSeen(int improvementId, const char* artDefineTag);
void SrvRoadHubIdsReset();

static void TestFortHubs()
{
	namespace rx = c5r::extras::roads;
	const uint32_t W = 14, H = 12;
	const int kFort = 7, kCitadel = 9, kFarm = 11;
	std::vector<SrvFeed::PlotRecord> t(W * H);
	for(SrvFeed::PlotRecord& r : t)
	{
		memset(&r, 0, sizeof(r));
		r.terrain = r.feature = r.route = r.owner = -1;
		r.resource = r.improvement = -1;
		r.improvementState = r.routeState = -1;
		r.fow = 3;
	}
	auto road = [&](int x, int y, int improvement) -> SrvFeed::PlotRecord& {
		SrvFeed::PlotRecord& r = t[(size_t)y * W + (size_t)x];
		r.route = 0;
		r.routeState = 0;
		r.known = 2;
		r.improvement = (int16_t)improvement;
		return r;
	};
	// a fort on a road at (8,4) with a road on each of its six neighbours (the 5173 ring)
	road(8, 4, kFort);
	rx::MapIn grid;
	grid.width = W;
	grid.height = H;
	grid.plots.resize(W * H);
	for(int d = 0; d < 6; ++d)
	{
		int nx, ny;
		if(rx::neighbour(grid, 8, 4, d, nx, ny))
			road(nx, ny, -1);
	}
	road(3, 4, kCitadel);                                     // a citadel on a road, roads west and east of it
	road(2, 4, -1);
	road(4, 4, -1);
	road(10, 8, kFort).flags = 2;                             // a pillaged fort on a road (still a fort)
	road(11, 8, -1);
	SrvFeed::PlotRecord& noRoad = t[8 * W + 3];               // a citadel without a road of its own, roads around it
	noRoad.improvement = (int16_t)kCitadel;
	road(2, 8, -1);
	road(4, 8, -1);
	road(6, 10, kFarm);                                       // a farm on a road: not a hub
	road(5, 10, -1);
	road(1, 1, -1).flags = 16;                                // a city: kHubCity as before, whatever the ids
	road(2, 1, -1);
	SrvFeed::PlotRecord& unseen = road(12, 1, kFort);         // a fort the active team has not revealed
	unseen.fow = 0;
	road(11, 1, -1);

	SrvRoadHubIdsReset();
	rx::MapIn before, after;
	CHECK(RoadMapFromTable(t, W, H, false, before));
	// no type published yet (RoadLayout 0 never makes a producer that reads it; or before the first snapshot): the map as
	// before 5192, the city its only hub
	int hubsBefore = 0;
	for(const rx::PlotIn& p : before.plots)
		hubsBefore += p.city ? 1 : 0;
	CHECK(hubsBefore == 1 && before.plots[1 * W + 1].city == rx::kHubCity);
	// the snapshot's loop: every type once, the farm's, an unnamed one, ids out of range, a null tag
	SrvRoadHubImprovementTagSeen(0, "ART_DEF_IMPROVEMENT_NONE");
	SrvRoadHubImprovementTagSeen(kFort, "ART_DEF_IMPROVEMENT_FORT");
	SrvRoadHubImprovementTagSeen(kCitadel, "ART_DEF_IMPROVEMENT_CITADEL");
	SrvRoadHubImprovementTagSeen(kFarm, "ART_DEF_IMPROVEMENT_FARM");
	SrvRoadHubImprovementTagSeen(-1, "ART_DEF_IMPROVEMENT_FORT");
	SrvRoadHubImprovementTagSeen(100000, "ART_DEF_IMPROVEMENT_FORT");
	SrvRoadHubImprovementTagSeen(4, nullptr);
	SrvRoadHubImprovementTagSeen(5, "ART_DEF_IMPROVEMENT_FORTRESS");   // a whole-string compare, not a prefix
	CHECK(RoadMapFromTable(t, W, H, false, after));
	auto hubAt = [&](int x, int y) { return (int)after.plots[(size_t)y * W + (size_t)x].city; };
	CHECK(hubAt(8, 4) == rx::kHubFort);
	CHECK(hubAt(3, 4) == rx::kHubFort);
	CHECK(hubAt(10, 8) == rx::kHubFort);
	CHECK(hubAt(3, 8) == rx::kHubNone && after.plots[8 * W + 3].band == rx::kBandNone);   // no road: not joined
	CHECK(hubAt(6, 10) == rx::kHubNone);
	CHECK(hubAt(1, 1) == rx::kHubCity);
	CHECK(hubAt(12, 1) == rx::kHubNone && after.plots[1 * W + 12].band == rx::kBandNone);   // not revealed
	int changed = 0;
	for(size_t i = 0; i < after.plots.size(); ++i)
		changed += (after.plots[i].band != before.plots[i].band || after.plots[i].city != before.plots[i].city) ? 1 : 0;
	CHECK(changed == 3);   // the three forts and citadels on roads, nothing else
	// the generator: every road plot next to the fort is joined to it, the citadel on its line joined both ways
	rx::Network n;
	CHECK(rx::buildNetwork(after, n).ok());
	CHECK(n.edges[4 * W + 8] == 0x3F);
	CHECK(n.edges[4 * W + 3] == 0x09);
	rx::Network nb;
	CHECK(rx::buildNetwork(before, nb).ok());
	if(nb.edges[4 * W + 8] == 0x3F)
		printf("  fort hubs: without the mark the ring is joined to the fort's plot by every spoke too (hash order)\n");
	// render_roadlayout_state: the fort as ":2", read back the same; a text of 0 / 1 marks (every bundle before 5192)
	// reads and writes back byte for byte; 3 is refused
	const std::string s = RoadSpanText(after);
	CHECK(s.find(" 64:1:2") != std::string::npos);   // (8,4): index 4 * 14 + 8
	rx::MapIn back;
	std::string why;
	CHECK(ParseRoadSpanText(s, back, why) && RoadSpanText(back) == s);
	const std::string old = RoadSpanText(before);
	CHECK(old.find(":2") == std::string::npos && ParseRoadSpanText(old, back, why) && RoadSpanText(back) == old);
	CHECK(!ParseRoadSpanText("rl1 12 10 0 1 5:1:3", back, why));
	CHECK(ParseRoadSpanText("rl1 12 10 0 2 5:1:2 6:1:1", back, why) && back.plots[5].city == 2 && back.plots[6].city == 1);
	SrvRoadHubIdsReset();
	rx::MapIn reset;
	CHECK(RoadMapFromTable(t, W, H, false, reset) && RoadSpanText(reset) == old);
	printf("ok   ticket 5192: fort and citadel hubs (%d checks so far)\n", g_pass);
}

// Ticket 5241 (fork #57; research/05 extras.md X4c): RoadMapFromTable carries the feed's river edges (riverEdges, only with
// known bit 2) onto both route plots of each edge (PlotIn::river), so the generator stops the roads at the river's banks;
// render_roadlayout_state writes them as a fourth field only where there are any, and every older text reads and writes
// back byte for byte.
static void TestRiverEdges()
{
	namespace rx = c5r::extras::roads;
	const uint32_t W = 12, H = 10;
	std::vector<SrvFeed::PlotRecord> t(W * H);
	for(SrvFeed::PlotRecord& r : t)
	{
		memset(&r, 0, sizeof(r));
		r.terrain = r.feature = r.route = r.owner = -1;
		r.resource = r.improvement = -1;
		r.improvementState = r.routeState = -1;
		r.fow = 3;
		r.known = 1 | SrvFeed::kPlotKnownRiverEdges;   // getters read, river edges among them
	}
	auto at = [&](int x, int y) -> SrvFeed::PlotRecord& { return t[(size_t)y * W + (size_t)x]; };
	auto road = [&](int x, int y) {
		at(x, y).route = 0;
		at(x, y).routeState = 0;
		at(x, y).known |= 2;
	};
	for(int x = 2; x <= 8; ++x)
		road(x, 4);
	road(5, 3);                    // (5,4)'s south-east neighbour (row 4 even: SE = (x, y - 1))
	at(4, 4).riverEdges = 1;       // W of river: the river on (4,4)'s east edge, to (5,4): both route plots
	at(7, 4).riverEdges = 2 | 4;   // NW and NE of river: its south-east and south-west edges, to (7,3) / (6,3): no route
	                               // there, so (7,4) alone carries them (ticket 5763; nothing until then)
	at(2, 5).riverEdges = 4;       // NE of river: its south-west edge, to the route plot (2,4) (row 5 odd): (2,4) carries it
	at(2, 7).riverEdges = 7;       // no route on or around it: nothing
	rx::MapIn m;
	CHECK(RoadMapFromTable(t, W, H, false, m));
	auto riv = [&](int x, int y) { return (unsigned)m.plots[(size_t)y * W + (size_t)x].river; };
	CHECK(riv(4, 4) == (1u << 0) && riv(5, 4) == (1u << 3));   // both sides of the east edge
	CHECK(rx::riverOn(m, 4, 4, 0) && rx::riverOn(m, 5, 4, 3) && !rx::riverOn(m, 5, 4, 0));
	CHECK(riv(7, 4) == ((1u << 5) | (1u << 4)) && riv(7, 3) == 0 && riv(6, 3) == 0);
	CHECK(riv(2, 4) == (1u << 1) && riv(2, 5) == 0 && riv(2, 7) == 0);
	int any = 0;
	for(const rx::PlotIn& p : m.plots)
		any += p.river ? 1 : 0;
	CHECK(any == 4);
	// NW of river on (5,4): its south-east edge, to the route plot (5,3) (row 3 odd: its NW neighbour is (5,4))
	at(5, 4).riverEdges = 2;
	CHECK(RoadMapFromTable(t, W, H, false, m));
	CHECK(riv(5, 4) == ((1u << 3) | (1u << 5)) && riv(5, 3) == (1u << 2));
	// a record whose river edges were never read (known bit 2 clear, e.g. a bundle recorded before ticket 0631): none
	for(SrvFeed::PlotRecord& r : t)
		r.known = (uint8_t)(r.known & ~SrvFeed::kPlotKnownRiverEdges);
	rx::MapIn old;
	CHECK(RoadMapFromTable(t, W, H, false, old));
	for(const rx::PlotIn& p : old.plots)
		CHECK(p.river == 0);
	// render_roadlayout_state: the fourth field only where there are river edges; the older form unchanged and read back
	const std::string s = RoadSpanText(m), so = RoadSpanText(old);
	CHECK(s.find(" 52:1:0:1") != std::string::npos);   // (4,4): index 4 * 12 + 4
	CHECK(so.find(":0:") == std::string::npos && so.find(" 52:1:0 ") != std::string::npos);
	rx::MapIn back;
	std::string why;
	CHECK(ParseRoadSpanText(s, back, why) && RoadSpanText(back) == s && back.plots[52].river == 1);
	CHECK(ParseRoadSpanText(so, back, why) && RoadSpanText(back) == so && back.plots[52].river == 0);
	CHECK(!ParseRoadSpanText("rl1 12 10 0 1 5:1:0:0", back, why));    // a fourth field of 0 is never written
	CHECK(!ParseRoadSpanText("rl1 12 10 0 1 5:1:0:64", back, why));   // six edges only
	CHECK(!ParseRoadSpanText("rl1 12 10 0 1 5:1:0:3x", back, why));
	CHECK(!ParseRoadSpanText("rl1 12 10 0 1 5:1:0x", back, why));
	CHECK(ParseRoadSpanText("rl1 12 10 0 2 5:1:0:9 6:2:1", back, why) && back.plots[5].river == 9 && back.plots[6].river == 0);
	printf("ok   ticket 5241: river edges (%d checks so far)\n", g_pass);
}

// Ticket 5763 (fork #103): a connection that goes on by river is led on to the river on the product's path, from the feed's
// records to the drawn pieces. The reporter's picture: a city, a road west of it, then two plots side by side, west and
// north-west of that road, both at one river: both are in the DLL's set (two equally near ways to the river). Until 5763
// RoadMapFromTable marked a river edge only between two route plots, so neither road reached the river; and the two ends
// were joined to each other instead. Also a lone end (one road, one river edge) and, at looks 0, no road to the river.
static void TestRiverEnds()
{
	namespace rx = c5r::extras::roads;
	const uint32_t W = 12, H = 10;
	for(int lone = 0; lone < 2; ++lone)
		for(int look : {0, 1, 4, 6})
		{
			std::vector<SrvFeed::PlotRecord> t(W * H);
			for(SrvFeed::PlotRecord& r : t)
			{
				memset(&r, 0, sizeof(r));
				r.terrain = r.feature = r.route = r.owner = -1;
				r.resource = r.improvement = -1;
				r.improvementState = r.routeState = -1;
				r.fow = 3;
				r.known = 3 | SrvFeed::kPlotKnownRiverEdges;
			}
			auto at = [&](int x, int y) -> SrvFeed::PlotRecord& { return t[(size_t)y * W + (size_t)x]; };
			auto road = [&](int x, int y, int state) {
				at(x, y).route = 0;
				at(x, y).routeState = (int8_t)state;
			};
			road(7, 4, 0);             // the city
			at(7, 4).flags |= 16;
			road(6, 4, 6);             // K
			road(5, 4, 6);             // E1, west of K
			if(!lone)
				road(5, 5, 6);         // E2, north-west of K and north-east of E1 (row 4 even)
			at(4, 4).riverEdges = 1;   // the plot west of E1 has the river on its east edge
			at(4, 5).riverEdges = 1;   // and the one west of E2 (row 5 odd)
			rx::MapIn m;
			CHECK(RoadMapFromTable(t, W, H, false, m));
			srvextras::RoadLayoutChoice ch;
			ch.layout = 1;
			ch.roadConn = look;
			const rx::LayoutOptions o = RoadStyleFor(ch);
			rx::Network n;
			rx::RoadDecals d;
			CHECK(rx::produce(m, o, n, d).ok());
			auto idx = [&](int x, int y) { return (size_t)y * W + (size_t)x; };
			const int k = n.edges[idx(6, 4)];   // K's edges west (E1) and north-west (E2), and E1 - E2
			const int tri = ((k >> 3) & 1) + ((k >> 2) & 1) + ((n.edges[idx(5, 4)] >> 1) & 1);
			CHECK(tri == (lone ? 1 : look == 0 ? 3 : 2));   // at looks 0 5759's rule closes the triangle
			for(int e = 0; e < (lone ? 1 : 2); ++e)
			{
				const int x = 5, y = 4 + e;
				float cx, cy, best = 1e9f;
				rx::plotCentre(x, y, cx, cy);
				for(size_t pc = 0; pc + 1 < d.lineStart.size(); ++pc)
					for(uint32_t j = d.lineStart[pc]; d.owner[pc] == idx(x, y) && j < d.lineStart[pc + 1]; ++j)
						if(!isnan(d.lines[2 * j]))   // the west edge's middle: 32 samples from the centre
							best = (std::min)(best, hypotf(d.lines[2 * j] - (cx - 32.0f), d.lines[2 * j + 1] - cy * rx::kIsoY));
				const bool reaches = fabsf(best - o.riverGap) < 0.1f;
				if(reaches != (look != 0))
					printf("  5763 %s look %d: plot (%d,%d)'s road ends %.2f from the river\n", lone ? "lone end" : "two ends", look, x, y, best);
				CHECK(reaches == (look != 0));
			}
		}
	printf("ok   ticket 5763: river ends on the product's path (%d checks so far)\n", g_pass);
}

// Ticket 5851 (fork #103): a connection that goes on along a lake. TestRiverEnds' shapes with water west of E1 and E2 in
// place of the river: a lake of 5 plots (under MIN_WATER_SIZE_FOR_OCEAN) marks the west shore of both ends, and under a
// connection look their roads run on to it; the sea (the five western columns, 50 plots) marks nothing and the roads end
// as before; at looks 0 nothing changes. The marks go through the span text and back.
static void TestLakeShores()
{
	namespace rx = c5r::extras::roads;
	const uint32_t W = 12, H = 10;
	for(int sea = 0; sea < 2; ++sea)
		for(int fog = 0; fog < 2; ++fog)
			for(int look : {0, 1, 4, 6})
			{
				std::vector<SrvFeed::PlotRecord> t(W * H);
				for(SrvFeed::PlotRecord& r : t)
				{
					memset(&r, 0, sizeof(r));
					r.terrain = r.feature = r.route = r.owner = -1;
					r.resource = r.improvement = -1;
					r.improvementState = r.routeState = -1;
					r.plotType = 2;   // land
					r.fow = 3;
					r.known = 3 | SrvFeed::kPlotKnownRiverEdges;
				}
				auto at = [&](int x, int y) -> SrvFeed::PlotRecord& { return t[(size_t)y * W + (size_t)x]; };
				auto road = [&](int x, int y, int state) {
					at(x, y).route = 0;
					at(x, y).routeState = (int8_t)state;
				};
				road(7, 4, 0);   // the city
				at(7, 4).flags |= 16;
				road(6, 4, 6);   // K
				road(5, 4, 6);   // E1
				road(5, 5, 6);   // E2
				if(sea)
				{
					for(int y = 0; y < (int)H; ++y)
						for(int x = 0; x < 5; ++x)
							at(x, y).plotType = 3;
				}
				else
				{
					const int lake[5][2] = {{4, 4}, {4, 5}, {3, 4}, {3, 5}, {4, 3}};
					for(const auto& p : lake)
						at(p[0], p[1]).plotType = 3;
				}
				if(fog)
					at(3, 4).fow = 0;   // a lake plot not revealed: the body is the map's, as the DLL's
				rx::MapIn m;
				CHECK(RoadMapFromTable(t, W, H, false, m));
				auto idx = [&](int x, int y) { return (size_t)y * W + (size_t)x; };
				CHECK(((m.plots[idx(5, 4)].lake >> 3) & 1) == (sea ? 0 : 1));   // E1's west neighbour (4,4)
				CHECK(((m.plots[idx(5, 5)].lake >> 3) & 1) == (sea ? 0 : 1));   // E2's west neighbour (4,5)
				CHECK(m.plots[idx(6, 4)].lake == 0 && m.plots[idx(4, 4)].lake == 0);   // K is no shore; a lake plot has no mark
				{   // the span text carries the marks
					rx::MapIn back;
					std::string why;
					CHECK(ParseRoadSpanText(RoadSpanText(m), back, why));
					bool same = back.plots.size() == m.plots.size();
					for(size_t i = 0; same && i < m.plots.size(); ++i)
						same = back.plots[i].lake == m.plots[i].lake && back.plots[i].river == m.plots[i].river &&
						       back.plots[i].band == m.plots[i].band;
					CHECK(same);
				}
				srvextras::RoadLayoutChoice ch;
				ch.layout = 1;
				ch.roadConn = look;
				const rx::LayoutOptions o = RoadStyleFor(ch);
				rx::Network n;
				rx::RoadDecals d;
				CHECK(rx::produce(m, o, n, d).ok());
				for(int e = 0; e < 2; ++e)
				{
					const int x = 5, y = 4 + e;
					float cx, cy, best = 1e9f;
					rx::plotCentre(x, y, cx, cy);
					for(size_t pc = 0; pc + 1 < d.lineStart.size(); ++pc)
						for(uint32_t j = d.lineStart[pc]; d.owner[pc] == idx(x, y) && j < d.lineStart[pc + 1]; ++j)
							if(!isnan(d.lines[2 * j]))   // the west edge's middle: 32 samples from the centre
								best = (std::min)(best, hypotf(d.lines[2 * j] - (cx - 32.0f), d.lines[2 * j + 1] - cy * rx::kIsoY));
					const bool want = !sea && look != 0;
					const bool reaches = fabsf(best - o.riverGap) < 0.1f;
					if(reaches != want)
						printf("  5851 %s fog %d look %d: plot (%d,%d)'s road ends %.2f from the west edge\n", sea ? "sea" : "lake",
						       fog, look, x, y, best);
					CHECK(reaches == want);
				}
			}
	{   // the span text's refusals
		rx::MapIn m;
		std::string why;
		CHECK(ParseRoadSpanText("rl1 4 4 0 1 5:1:0:0:8", m, why) && m.plots[5].lake == 8 && m.plots[5].river == 0);
		CHECK(!ParseRoadSpanText("rl1 4 4 0 1 5:1:0:0:0", m, why));    // a lake field of 0
		CHECK(!ParseRoadSpanText("rl1 4 4 0 1 5:1:0:0:64", m, why));   // a seventh edge
		CHECK(!ParseRoadSpanText("rl1 4 4 0 1 5:1:0:0", m, why));      // a river field of 0 without a lake field
	}
	printf("ok   ticket 5851: lake shores on the product's path (%d checks so far)\n", g_pass);
}

int main()
{
	TestBuild();
	TestOutlineGpu();
	TestModule();
	TestRoadLayoutChoice();
	TestConnectionAnyOwner();
	TestConnectionBranch();
	TestConnectionRungs();
	TestFortHubs();
	TestRiverEdges();
	TestRiverEnds();
	TestLakeShores();
#if defined(EXTRAS_TEST_INJECT_FAIL)
	CHECK(false);   // the runner's negative: this build must fail
#endif
	printf("test_extras: %d passed, %d failed\n", g_pass, g_fail);
	return g_fail ? 1 : 0;
}
