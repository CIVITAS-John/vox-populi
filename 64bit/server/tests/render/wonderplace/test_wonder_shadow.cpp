// test_wonder_shadow.cpp - the tests of server/src/render/landmarks/srv_wonder_shadow.{h,cpp} (ticket 5529; research/05
// wonder-placement.md 7.10). Written 2026-12-12 for this repository (GPL-3.0-or-later). Test program only.
//
// A WARP device, the EXE's material-3 mask programs and ShadowShader resample programs from C5R_EXE (read-only), and
// synthetic meshes: a flat square (half size 40 world units, both windings) in the material-3 vertex form, with a 4 x 4 t0
// of one alpha (file 0: 0.8, file 1: 1.0, file 2: 0.25). ShadowMatrix0 is an orthographic top view (x, y / 256: the map
// covers +-256 world units); ShadowRaw 256 x 256, ShadowBlur 128 x 128. A "map" is made the way the EXE makes it: the
// casters' masks drawn with the mask programs into a cleared raw target, resampled (quality 3 / 2) or kept (quality 1).
// Cases:
//   jobs            ShadowJobs: one job per (file, part, stock origin to 1/16), prune by city, clear
//   taken_away      FAILING-FIRST (ticket 5547): a half-built wonder that is cancelled or lost to a rival: its job goes after
//                   kJobAbsentTaps whole taps that show the spot without it, and no earlier
//   finished        FAILING-FIRST (ticket 5547): a half-built part gives way to the finished one: at no tap without a job,
//                   at the end one; the map equals the one with the finished wonder alone
//   out_of_sight    ticket 5547: off screen (a pan, a zoom), a cut tap, its class not tapped, no camera, held in fog: kept
//   on_screen       PointOnScreen: inside, the edge, behind, beyond the far plane, a wrap copy
//   reach           JobReachesMap: inside, outside, a wrap copy brought inside
//   wanted          WonderShadowWanted's rule, every refusal named
//   init_refused    a missing program, no device, a file that is not the EXE: init fails with the reason; apply refuses
//   water_half      the mask PS halves alpha below the job's waterZ (cb1[20].x bound per job)
//   moved_q3        FAILING-FIRST: the map with the wonder at A, merged for the job A -> B, equals the map with it at B
//                   (no shadow left at A, the shadow at B) within 3 of 65,535
//   other_caster    the same with another caster C beside A: C's shadow is kept
//   overlap         C overlapping A, both below saturation: still exact
//   saturated_hole  C (alpha 1) on A (alpha 1): the named difference of 7.10.2 point 2, a hole only where both were
//   moved_q1        quality 1 (the float map, over-blend colour, summed alpha): exact within 4e-3
//   q1_full_alpha   quality 1 with A of alpha 1 over C: the fallback saturate(alpha - alpha_A)
//   wrap            a job near the map's edge with a wrap period: its copy one period away is drawn too
//   refusals        no job, quality 0, a map that does not fit the quality: null, counted, why named
//   predict         the record-ahead prediction: not predictable before the targets exist, the map after, again not
//                   after a size change
// C5_WS_TEST_BEFORE=1: the merge cases take the input map as the result (the picture before this ticket: the shadow stays
// at the stock spot), so that the failing-first case can be shown failing.
// C5_WS_TEST_NO_ABSENCE=1: no tap is evidence of an absence (the jobs as before ticket 5547: until a load or the city's end).
// Output: `CASE <name> PASS|FAIL <detail>`; exit code = failed cases, 2 no case matches, 99 no WARP device or C5R_EXE.
#include "srv_wonder_shadow.h"
#include "srv_render_common.h"
#include <d3d11.h>
#include <algorithm>
#include <cmath>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <string>
#include <vector>

using namespace srvwonders;
using srvrender::SafeRelease;

namespace {

ID3D11Device* g_dev = nullptr;
ID3D11DeviceContext* g_ctx = nullptr;
std::wstring g_exe;
bool g_before = false;
bool g_noAbsence = false;

void HostLog(const char*) {}

uint16_t Half(float f)
{
	// exact for the values used here (0, +-40, 0.5, 1, small integers); no NaN / inf / denormal handling
	if(f == 0.0f)
		return 0;
	uint32_t x;
	memcpy(&x, &f, 4);
	const uint32_t sign = (x >> 16) & 0x8000u;
	const int e = (int)((x >> 23) & 0xFF) - 127 + 15;
	const uint32_t m = (x >> 13) & 0x3FFu;
	if(e <= 0)
		return (uint16_t)sign;
	return (uint16_t)(sign | ((uint32_t)e << 10) | m);
}

float FromHalf(uint16_t h)
{
	const uint32_t e = (h >> 10) & 0x1F, m = h & 0x3FF;
	float v = e == 0 ? (float)m / 1024.0f / 16384.0f : (1.0f + (float)m / 1024.0f) * powf(2.0f, (float)e - 15.0f);
	return (h & 0x8000) ? -v : v;
}

const uint32_t kRawW = 256, kRawH = 256, kBlurW = 128, kBlurH = 128;
const float kHalfSize = 40.0f;

struct Tex
{
	ID3D11Texture2D* t = nullptr;
	ID3D11ShaderResourceView* srv = nullptr;
	ID3D11RenderTargetView* rtv = nullptr;
	bool make(uint32_t w, uint32_t h, DXGI_FORMAT f)
	{
		D3D11_TEXTURE2D_DESC d = {};
		d.Width = w;
		d.Height = h;
		d.MipLevels = 1;
		d.ArraySize = 1;
		d.Format = f;
		d.SampleDesc.Count = 1;
		d.Usage = D3D11_USAGE_DEFAULT;
		d.BindFlags = D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_RENDER_TARGET;
		return SUCCEEDED(g_dev->CreateTexture2D(&d, nullptr, &t)) && SUCCEEDED(g_dev->CreateShaderResourceView(t, nullptr, &srv)) &&
		       SUCCEEDED(g_dev->CreateRenderTargetView(t, nullptr, &rtv));
	}
	void clear()
	{
		const float z[4] = {0, 0, 0, 0};
		g_ctx->ClearRenderTargetView(rtv, z);
	}
	~Tex()
	{
		SafeRelease(rtv);
		SafeRelease(srv);
		SafeRelease(t);
	}
};

std::vector<uint8_t> ReadBack(ID3D11ShaderResourceView* v, uint32_t bpp)
{
	ID3D11Resource* r = nullptr;
	v->GetResource(&r);
	ID3D11Texture2D* src = nullptr;
	r->QueryInterface(__uuidof(ID3D11Texture2D), (void**)&src);
	r->Release();
	std::vector<uint8_t> out;
	if(!src)
		return out;
	D3D11_TEXTURE2D_DESC d;
	src->GetDesc(&d);
	d.Usage = D3D11_USAGE_STAGING;
	d.BindFlags = 0;
	d.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
	d.MiscFlags = 0;
	ID3D11Texture2D* st = nullptr;
	if(SUCCEEDED(g_dev->CreateTexture2D(&d, nullptr, &st)))
	{
		g_ctx->CopyResource(st, src);
		D3D11_MAPPED_SUBRESOURCE m;
		if(SUCCEEDED(g_ctx->Map(st, 0, D3D11_MAP_READ, 0, &m)))
		{
			out.resize((size_t)d.Width * d.Height * bpp);
			for(uint32_t y = 0; y < d.Height; ++y)
				memcpy(&out[(size_t)y * d.Width * bpp], (const uint8_t*)m.pData + (size_t)y * m.RowPitch, (size_t)d.Width * bpp);
			g_ctx->Unmap(st, 0);
		}
		st->Release();
	}
	src->Release();
	return out;
}

std::vector<uint16_t> ReadR16(ID3D11ShaderResourceView* v)
{
	const std::vector<uint8_t> b = ReadBack(v, 2);
	std::vector<uint16_t> o(b.size() / 2);
	if(!o.empty())
		memcpy(o.data(), b.data(), b.size());
	return o;
}

// rgba floats of a R16G16B16A16_FLOAT texture
std::vector<float> ReadRaw(ID3D11ShaderResourceView* v)
{
	const std::vector<uint8_t> b = ReadBack(v, 8);
	std::vector<float> o(b.size() / 2);
	for(size_t i = 0; i < o.size(); ++i)
	{
		uint16_t h;
		memcpy(&h, &b[i * 2], 2);
		o[i] = FromHalf(h);
	}
	return o;
}

// ---- the synthetic meshes ----
struct Mesh
{
	ID3D11Buffer* vb = nullptr;
	ID3D11Buffer* ib = nullptr;
	ID3D11Texture2D* tex = nullptr;
	ID3D11ShaderResourceView* srv = nullptr;
	void release()
	{
		SafeRelease(srv);
		SafeRelease(tex);
		SafeRelease(ib);
		SafeRelease(vb);
	}
	~Mesh() { release(); }
};
Mesh g_mesh[3];
const float kAlpha[3] = {204.0f / 255.0f, 1.0f, 64.0f / 255.0f};

bool MakeMeshes()
{
	const float s = kHalfSize;
	const float p[4][2] = {{-s, -s}, {s, -s}, {s, s}, {-s, s}};
	uint16_t v[4][10];
	for(int i = 0; i < 4; ++i)
	{
		const uint16_t vals[10] = {Half(p[i][0]), Half(p[i][1]), 0, 0, 0, 0, Half(1.0f), 0, Half(p[i][0] > 0 ? 1.0f : 0.0f),
		                           Half(p[i][1] > 0 ? 1.0f : 0.0f)};
		memcpy(v[i], vals, sizeof(vals));
	}
	const uint16_t idx[13] = {0, 0, 1, 2, 0, 2, 3, 0, 2, 1, 0, 3, 2};   // a pad index first (the library's form), both windings
	for(int m = 0; m < 3; ++m)
	{
		D3D11_BUFFER_DESC bd = {};
		D3D11_SUBRESOURCE_DATA sd = {};
		bd.Usage = D3D11_USAGE_IMMUTABLE;
		bd.ByteWidth = sizeof(v);
		bd.BindFlags = D3D11_BIND_VERTEX_BUFFER;
		sd.pSysMem = v;
		if(FAILED(g_dev->CreateBuffer(&bd, &sd, &g_mesh[m].vb)))
			return false;
		bd.ByteWidth = sizeof(idx);
		bd.BindFlags = D3D11_BIND_INDEX_BUFFER;
		sd.pSysMem = idx;
		if(FAILED(g_dev->CreateBuffer(&bd, &sd, &g_mesh[m].ib)))
			return false;
		uint8_t px[4 * 4 * 4];
		for(int i = 0; i < 16; ++i)
		{
			px[i * 4] = px[i * 4 + 1] = px[i * 4 + 2] = 255;
			px[i * 4 + 3] = (uint8_t)lround(kAlpha[m] * 255.0f);
		}
		D3D11_TEXTURE2D_DESC td = {};
		td.Width = td.Height = 4;
		td.MipLevels = 1;
		td.ArraySize = 1;
		td.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
		td.SampleDesc.Count = 1;
		td.Usage = D3D11_USAGE_IMMUTABLE;
		td.BindFlags = D3D11_BIND_SHADER_RESOURCE;
		D3D11_SUBRESOURCE_DATA tsd = {px, 16, 0};
		if(FAILED(g_dev->CreateTexture2D(&td, &tsd, &g_mesh[m].tex)) || FAILED(g_dev->CreateShaderResourceView(g_mesh[m].tex, nullptr, &g_mesh[m].srv)))
			return false;
	}
	return true;
}

const MeshFn kMeshFn = [](uint32_t file, uint32_t part, MaskMesh& mm) {
	(void)part;
	if(file > 2)
		return false;
	mm.vb = g_mesh[file].vb;
	mm.ib = g_mesh[file].ib;
	mm.indexFormat = DXGI_FORMAT_R16_UINT;
	mm.stride = 20;
	mm.indexCount = 12;
	mm.firstIndex = 1;
	mm.baseVertex = 0;
	mm.t0 = g_mesh[file].srv;
	return true;
};

// orthographic top view: clip = (x / 256, y / 256, 0.001 z + 0.5, 1)
void Sm0(float m[16])
{
	memset(m, 0, 16 * sizeof(float));
	m[0] = 1.0f / 256.0f;
	m[5] = 1.0f / 256.0f;
	m[10] = 0.001f;
	m[14] = 0.5f;
	m[15] = 1.0f;
}

void Rows(float x, float y, float z, float r[16])
{
	memset(r, 0, 16 * sizeof(float));
	r[0] = r[5] = r[10] = r[15] = 1.0f;
	r[12] = x;
	r[13] = y;
	r[14] = z;
}

ShadowJob Job(uint32_t file, float sx, float sy, float mx, float my, float z = 20.0f)
{
	ShadowJob j;
	j.file = file;
	Rows(sx, sy, z, j.stock);
	Rows(mx, my, z, j.moved);
	j.cityX = 1;
	j.cityY = 2;
	return j;
}

// a caster that does not move (stock = moved)
ShadowJob Caster(uint32_t file, float x, float y) { return Job(file, x, y, x, y); }

// the EXE's way: the casters' masks (stock rows) into a cleared raw target, then (quality 2 / 3) resampled into a blur map
bool MakeRaw(WonderShadow& ws, Tex& raw, const std::vector<ShadowJob>& casters, bool stock, float period = 0.0f)
{
	float sm0[16];
	Sm0(sm0);
	raw.clear();
	return ws.drawMasks(g_ctx, raw.rtv, kRawW, kRawH, sm0, period, casters, stock, kMeshFn);
}
bool MakeBlur(WonderShadow& ws, Tex& raw, Tex& blur, const std::vector<ShadowJob>& casters, bool stock)
{
	if(!MakeRaw(ws, raw, casters, stock))
		return false;
	ws.resample(g_ctx, raw.srv, kRawW, kRawH, blur.rtv, kBlurW, kBlurH, 0);
	return true;
}

ID3D11ShaderResourceView* Apply(WonderShadow& ws, ID3D11ShaderResourceView* in, uint32_t q, const std::vector<ShadowJob>& jobs, std::string& w,
                                float period = 0.0f)
{
	if(g_before)
		return in;   // the picture before ticket 5529: the tapped map as it is
	float sm0[16];
	Sm0(sm0);
	return ws.apply(g_ctx, in, q, kRawW, kRawH, sm0, period, jobs, kMeshFn, w);
}

#define CHECK(c)                                                                                                                         \
	do                                                                                                                                     \
	{                                                                                                                                      \
		if(!(c))                                                                                                                           \
		{                                                                                                                                  \
			char b_[400];                                                                                                                  \
			snprintf(b_, sizeof(b_), "line %d: %s %s", __LINE__, #c, extra.c_str());                                                      \
			why = b_;                                                                                                                      \
			return false;                                                                                                                  \
		}                                                                                                                                  \
	} while(0)

bool Init(WonderShadow& ws, std::string& why)
{
	if(!ws.init(g_dev, g_exe, why))
	{
		why = "init: " + why;
		return false;
	}
	return true;
}

struct Cmp
{
	int maxd = 0;
	size_t over = 0, shaded = 0;
};
Cmp Compare(const std::vector<uint16_t>& a, const std::vector<uint16_t>& b, int tol)
{
	Cmp c;
	for(size_t i = 0; i < a.size() && i < b.size(); ++i)
	{
		const int d = abs((int)a[i] - (int)b[i]);
		c.maxd = std::max(c.maxd, d);
		c.over += d > tol;
		c.shaded += (a[i] || b[i]);
	}
	return c;
}
std::string Say(const Cmp& c)
{
	char b[96];
	snprintf(b, sizeof(b), "(max diff %d, %zu texels over the tolerance, %zu shaded)", c.maxd, c.over, c.shaded);
	return b;
}
// the blur texel under world (x, y) (the top view: u = x / 512 + 0.5, v = 0.5 - y / 512)
size_t BlurAt(float x, float y)
{
	const int i = (int)((x / 512.0f + 0.5f) * kBlurW), j = (int)((0.5f - y / 512.0f) * kBlurH);
	return (size_t)std::min(std::max(j, 0), (int)kBlurH - 1) * kBlurW + (size_t)std::min(std::max(i, 0), (int)kBlurW - 1);
}
size_t RawAt(float x, float y)
{
	const int i = (int)((x / 512.0f + 0.5f) * kRawW), j = (int)((0.5f - y / 512.0f) * kRawH);
	return (size_t)std::min(std::max(j, 0), (int)kRawH - 1) * kRawW + (size_t)std::min(std::max(i, 0), (int)kRawW - 1);
}

// ---- cases ----
bool CaseJobs(std::string& why)
{
	std::string extra;
	ShadowJobs js;
	CHECK(js.empty() && js.add(Job(0, -100, 0, 100, 0)) && js.size() == 1);
	CHECK(!js.add(Job(0, -100.01f, 0, 50, 0)) && js.size() == 1);   // the same stock origin to 1/16
	ShadowJob p1 = Job(0, -100, 0, 100, 0);
	p1.part = 1;
	CHECK(js.add(p1) && js.size() == 2);                            // another part of the wonder
	ShadowJob other = Job(1, 30, 30, 60, 60);
	other.cityX = 7;
	other.cityY = 8;
	CHECK(js.add(other) && js.size() == 3);
	std::vector<std::pair<int32_t, int32_t>> cities = {{1, 2}};
	CHECK(js.prune(cities) == 1 && js.size() == 2);                 // city (7, 8) razed
	cities.clear();
	CHECK(js.prune(cities) == 2 && js.empty());
	CHECK(js.add(Job(0, 0, 0, 1, 1)));
	js.clear();
	CHECK(js.empty());
	float r[16], o[16];
	Rows(5, 6, 7, r);
	JobRows(r, -1, 400.0f, o);
	CHECK(o[12] == -395.0f && o[13] == 6.0f && o[14] == 7.0f && o[0] == 1.0f);
	return true;
}

// ---- ticket 5547: the parts that the game takes away ----
// A top view of the world round (cx, cy), half as wide as `half`: clip = the point's offset over it, w 1
void TopView(float cx, float cy, float half, float m[16])
{
	memset(m, 0, 16 * sizeof(float));
	m[0] = 1.0f / half;
	m[5] = 1.0f / half;
	m[10] = 0.001f;
	m[12] = -cx / half;
	m[13] = -cy / half;
	m[14] = 0.5f;
	m[15] = 1.0f;
}

// One tap with the camera over (cx, cy): the jobs of `shows` held, then the evidence. Returns the jobs dropped.
size_t Tap(ShadowJobs& js, const std::vector<ShadowJob>& shows, float cx, float cy, float half, bool whole = true, uint32_t bits = 1u,
           bool camera = true, float period = 0)
{
	js.beginTap();
	for(const ShadowJob& j : shows)
		js.add(j);
	JobTap t;
	t.evidence = whole && !g_noAbsence;
	t.tappedBits = bits;
	t.haveVp = camera;
	t.period = period;
	TopView(cx, cy, half, t.vp);
	return js.endTap(t);
}

ShadowJob Part(uint32_t part, uint32_t file = 0)
{
	ShadowJob j = Job(file, -100, 0, 100, 0);
	j.part = part;
	j.bit = 1u;
	return j;
}

bool CaseTakenAway(std::string& why)
{
	std::string extra;
	ShadowJobs js;
	const ShadowJob half0 = Part(1), half1 = Part(2), other = [] {
		ShadowJob j = Job(1, 60, 60, 120, 60);
		j.bit = 1u;
		return j;
	}();
	for(int i = 0; i < 5; ++i)
		CHECK(Tap(js, {half0, half1, other}, 0, 0, 256) == 0 && js.size() == 3);
	// the production is changed, or a rival finishes the wonder: the parts are gone, the other wonder stands
	for(int i = 1; i < kJobAbsentTaps; ++i)
		CHECK(Tap(js, {other}, 0, 0, 256) == 0 && js.size() == 3);
	CHECK(Tap(js, {other}, 0, 0, 256) == 2 && js.size() == 1 && js.jobs()[0].file == 1);
	// begun again: a job again; a part missing in fewer taps than the rule's stays
	CHECK(Tap(js, {other, half0}, 0, 0, 256) == 0 && js.size() == 2);
	for(int i = 1; i < kJobAbsentTaps; ++i)
		Tap(js, {other}, 0, 0, 256);
	CHECK(Tap(js, {other, half0}, 0, 0, 256) == 0 && js.size() == 2);
	for(int i = 1; i < kJobAbsentTaps; ++i)
		Tap(js, {other}, 0, 0, 256);
	CHECK(js.size() == 2);   // the count began anew with the sighting
	// nothing of the wonders' class left in the tap at all
	CHECK(Tap(js, {}, 0, 0, 256) == 1 && js.size() == 1);
	for(int i = 1; i < kJobAbsentTaps; ++i)
		Tap(js, {}, 0, 0, 256);
	CHECK(js.empty());
	return true;
}

bool MergeQ3(const std::vector<ShadowJob>& before, const std::vector<ShadowJob>& after, const std::vector<ShadowJob>& jobs, int tol,
             std::vector<uint16_t>* outPx, std::vector<uint16_t>* refPx, std::vector<uint16_t>* inPx, std::string& why);

bool CaseFinished(std::string& why)
{
	std::string extra;
	ShadowJobs js;
	const ShadowJob half = Part(1, 2), whole = Part(0, 2);   // alpha 0.25: two masks at one spot add up below saturation
	for(int i = 0; i < 3; ++i)
		Tap(js, {half}, 0, 0, 256);
	for(int i = 0; i < kJobAbsentTaps + 2; ++i)
	{
		Tap(js, {whole}, 0, 0, 256);
		bool there = false;
		for(const ShadowJob& j : js.jobs())
			there = there || j.part == 0;
		CHECK(there);   // the finished part's job from the first tap on: no frame without a shadow
	}
	CHECK(js.size() == 1 && js.jobs()[0].part == 0);
	return MergeQ3({Caster(2, -100, 0)}, {Caster(2, 100, 0)}, js.jobs(), 3, nullptr, nullptr, nullptr, why);
}

bool CaseOutOfSight(std::string& why)
{
	std::string extra;
	ShadowJobs js;
	const ShadowJob a = Part(1);
	Tap(js, {a}, 0, 0, 256);
	// a pan away and back, 40 units a tap: the EXE stops drawing the part once it is off screen (half a screen of 256 here)
	for(float x = 0; x <= 2000; x += 40)
		CHECK(Tap(js, std::fabs(-100 - x) < 300 ? std::vector<ShadowJob>{a} : std::vector<ShadowJob>{}, x, 0, 256) == 0);
	for(float x = 2000; x >= 0; x -= 40)
		CHECK(Tap(js, std::fabs(-100 - x) < 300 ? std::vector<ShadowJob>{a} : std::vector<ShadowJob>{}, x, 0, 256) == 0);
	// a fast pan whose first taps with the spot on screen lack the part (the cull of the frame before)
	for(int n = 0; n < 6; ++n)
	{
		Tap(js, {}, 900, 0, 256);
		for(int i = 1; i < kJobAbsentTaps; ++i)
			Tap(js, {}, 0, 0, 256);
		CHECK(Tap(js, {a}, 0, 0, 256) == 0 && js.size() == 1);
	}
	// a zoom in on another spot and out again: off screen at the near end
	for(float h = 256; h >= 32; h *= 0.8f)
		CHECK(Tap(js, 150 < h * 1.2f ? std::vector<ShadowJob>{a} : std::vector<ShadowJob>{}, 50, 0, h) == 0);
	for(int i = 0; i < 20; ++i)
		CHECK(Tap(js, {}, 50, 0, 32) == 0);
	// on screen, but the tap proves nothing: cut or without a record for a bound; the class not tapped; no camera
	for(int i = 0; i < 20; ++i)
		CHECK(Tap(js, {}, 0, 0, 256, false) == 0 && Tap(js, {}, 0, 0, 256, true, 2u) == 0 &&
		      Tap(js, {}, 0, 0, 256, true, 1u, false) == 0);
	CHECK(js.size() == 1);
	// in fog the game goes on drawing the part: held, by the EXE's own draw too (see)
	for(int i = 0; i < 20; ++i)
	{
		js.beginTap();
		js.see(a.file, a.part, a.stock);
		JobTap t;
		t.evidence = t.haveVp = true;
		t.tappedBits = 1u;
		TopView(0, 0, 256, t.vp);
		CHECK(js.endTap(t) == 0 && js.size() == 1);
	}
	return true;
}

bool CaseOnScreen(std::string& why)
{
	std::string extra;
	float m[16];
	TopView(0, 0, 100, m);
	CHECK(PointOnScreen(0, 0, 20, m, 0) && PointOnScreen(97, -97, 20, m, 0));
	CHECK(!PointOnScreen(99, 0, 20, m, 0) && !PointOnScreen(0, -99, 20, m, 0));   // the last 2 % are no evidence
	CHECK(!PointOnScreen(0, 0, 600, m, 0) && !PointOnScreen(0, 0, -600, m, 0));   // beyond the far plane, before the near one
	CHECK(!PointOnScreen(1000, 0, 20, m, 0) && PointOnScreen(1000, 0, 20, m, 1000) && PointOnScreen(-1000, 0, 20, m, 1000));
	m[15] = -1.0f;
	CHECK(!PointOnScreen(0, 0, 20, m, 0));   // behind the camera
	return true;
}

bool CaseReach(std::string& why)
{
	std::string extra;
	float sm0[16];
	Sm0(sm0);
	CHECK(JobReachesMap(Job(0, 0, 0, 0, 0), sm0, 0));
	CHECK(JobReachesMap(Job(0, 440, 0, 440, 0), sm0, 0));              // within 256 + kJobRadius
	CHECK(!JobReachesMap(Job(0, 1000, 0, 1000, 0), sm0, 0));
	CHECK(JobReachesMap(Job(0, 1000, 0, 100, 0), sm0, 0));              // the moved origin is inside
	CHECK(JobReachesMap(Job(0, 1000, 0, 1000, 0), sm0, 1200.0f));       // its copy at -200
	CHECK(!JobReachesMap(Job(0, 1000, 0, 1000, 0), sm0, 3000.0f));
	CHECK(!JobReachesMap(Job(0, 0, 1000, 0, 1000), sm0, 1200.0f));      // the wrap is in x only
	return true;
}

bool CaseWanted(std::string& why)
{
	std::string extra;
	const char* w = nullptr;
	CHECK(WonderShadowWanted(1, 3, true, 2554, 1411, &w) && !strcmp(w, ""));
	CHECK(WonderShadowWanted(2, 1, true, 2554, 1411, &w));
	CHECK(!WonderShadowWanted(0, 3, true, 2554, 1411, &w) && strstr(w, "no moved wonder"));
	CHECK(!WonderShadowWanted(1, 0, false, 2554, 1411, &w) && strstr(w, "quality 0"));
	CHECK(!WonderShadowWanted(1, 4, true, 2554, 1411, &w) && strstr(w, "out of range"));
	CHECK(!WonderShadowWanted(1, 3, true, 0, 1411, &w) && strstr(w, "no ShadowRaw size"));
	CHECK(!WonderShadowWanted(1, 3, true, 2554, 0, nullptr));
	return true;
}

bool CaseInitRefused(std::string& why)
{
	std::string extra;
	WonderShadow ws;
	std::string w;
	const char x[4] = {1, 2, 3, 4};
	CHECK(!ws.initWith(g_dev, nullptr, 0, x, 4, x, 4, x, 4, w) && w.find("the mask VS 0a3f2230") != std::string::npos && !ws.ready());
	CHECK(!ws.initWith(g_dev, x, 4, x, 4, x, 4, nullptr, 0, w) && w.find("the resample PS be955cbb") != std::string::npos &&
	      w.find("mask") == std::string::npos);
	CHECK(!ws.initWith(nullptr, x, 4, x, 4, x, 4, x, 4, w) && w.find("no device") != std::string::npos);
	CHECK(!ws.initWith(g_dev, x, 4, x, 4, x, 4, x, 4, w) && w.find("CreateVertexShader / CreatePixelShader") != std::string::npos &&
	      !ws.ready());
	CHECK(!ws.init(g_dev, L"C:\\no\\such\\CivilizationV_DX11.exe", w) && w.find(".shader section could not be read") != std::string::npos);
	float sm0[16];
	Sm0(sm0);
	std::vector<ShadowJob> jobs = {Job(0, -100, 0, 100, 0)};
	CHECK(ws.apply(g_ctx, nullptr, 3, kRawW, kRawH, sm0, 0, jobs, kMeshFn, w) == nullptr && w == "not initialised" && ws.refused == 1);
	return true;
}

bool CaseWaterHalf(std::string& why)
{
	std::string extra;
	WonderShadow ws;
	if(!Init(ws, why))
		return false;
	Tex raw;
	CHECK(raw.make(kRawW, kRawH, DXGI_FORMAT_R16G16B16A16_FLOAT));
	ShadowJob hi = Caster(0, -100, 0), lo = Caster(0, 100, 0);
	Rows(-100, 0, 20.0f, hi.stock);   // above the water height
	Rows(100, 0, 5.0f, lo.stock);     // below it: alpha halved
	CHECK(MakeRaw(ws, raw, {hi, lo}, true));
	std::vector<float> px = ReadRaw(raw.srv);
	const float aHi = px[RawAt(-100, 0) * 4 + 3], aLo = px[RawAt(100, 0) * 4 + 3], rHi = px[RawAt(-100, 0) * 4];
	char b[160];
	snprintf(b, sizeof(b), "(alpha above %.4f, below %.4f, r above %.4f)", aHi, aLo, rHi);
	extra = b;
	CHECK(fabs(aHi - kAlpha[0]) < 0.004f && fabs(aLo - kAlpha[0] / 2) < 0.004f);
	CHECK(fabs(rHi - kAlpha[0]) < 0.004f);   // the colour over-blends (1, 1, 1) by alpha onto 0
	CHECK(px[RawAt(0, 0) * 4 + 3] == 0.0f);
	// the job's waterZ is the value bound: 0 keeps the low one whole
	lo.waterZ = 0.0f;
	CHECK(MakeRaw(ws, raw, {lo}, true));
	px = ReadRaw(raw.srv);
	CHECK(fabs(px[RawAt(100, 0) * 4 + 3] - kAlpha[0]) < 0.004f);
	return true;
}

// in: the map of `before` casters; jobs merged; ref: the map of `after` casters; compare within tol
bool MergeQ3(const std::vector<ShadowJob>& before, const std::vector<ShadowJob>& after, const std::vector<ShadowJob>& jobs, int tol,
             std::vector<uint16_t>* outPx, std::vector<uint16_t>* refPx, std::vector<uint16_t>* inPx, std::string& why)
{
	std::string extra;
	WonderShadow ws;
	if(!Init(ws, why))
		return false;
	Tex raw, in, ref;
	CHECK(raw.make(kRawW, kRawH, DXGI_FORMAT_R16G16B16A16_FLOAT) && in.make(kBlurW, kBlurH, DXGI_FORMAT_R16_UNORM) &&
	      ref.make(kBlurW, kBlurH, DXGI_FORMAT_R16_UNORM));
	CHECK(MakeBlur(ws, raw, in, before, true) && MakeBlur(ws, raw, ref, after, true));
	std::string w;
	ID3D11ShaderResourceView* out = Apply(ws, in.srv, 3, jobs, w);
	extra = w;
	CHECK(out != nullptr);
	const std::vector<uint16_t> o = ReadR16(out), r = ReadR16(ref.srv), i = ReadR16(in.srv);
	if(outPx)
		*outPx = o;
	if(refPx)
		*refPx = r;
	if(inPx)
		*inPx = i;
	if(tol < 0)
		return true;
	const Cmp c = Compare(o, r, tol);
	extra = Say(c);
	CHECK(c.over == 0 && c.shaded > 0);
	why = extra;
	return true;
}

bool CaseMovedQ3(std::string& why)
{
	std::string extra;
	const ShadowJob a = Job(0, -100, 0, 100, 0);
	std::vector<uint16_t> o, r, i;
	if(!MergeQ3({a}, {Caster(0, 100, 0)}, {a}, 3, &o, &r, &i, why))
		return false;
	char b[160];
	snprintf(b, sizeof(b), "(stock spot: in %u -> out %u; moved spot: in %u -> out %u, ref %u) %s", i[BlurAt(-100, 0)], o[BlurAt(-100, 0)],
	         i[BlurAt(100, 0)], o[BlurAt(100, 0)], r[BlurAt(100, 0)], why.c_str());
	extra = b;
	CHECK(i[BlurAt(-100, 0)] > 40000 && o[BlurAt(-100, 0)] <= 3);   // no shadow left where the EXE put the wonder
	CHECK(o[BlurAt(100, 0)] > 40000);                               // the shadow under the moved one
	why = extra;
	return true;
}

bool CaseOtherCaster(std::string& why)
{
	const ShadowJob a = Job(0, -100, 0, 100, 0), c = Caster(0, -100, 100);
	return MergeQ3({c, a}, {c, Caster(0, 100, 0)}, {a}, 3, nullptr, nullptr, nullptr, why);
}

bool CaseOverlap(std::string& why)
{
	// C (alpha 0.25) half over A's stock spot (alpha 0.25): the sum stays below 1 everywhere (0.25 over 0.8 would be 1.05 and
	// saturate: the first run of 2026-12-12 took that pair and measured the clamp, max 3,328 on 195 texels)
	const ShadowJob a = Job(2, -100, 0, 100, 0), c = Caster(2, -80, 20);
	return MergeQ3({c, a}, {c, Caster(2, 100, 0)}, {a}, 3, nullptr, nullptr, nullptr, why);
}

bool CaseSaturatedHole(std::string& why)
{
	std::string extra;
	// C (alpha 1) half over A's stock spot (alpha 1): where both lay the tap was 1, and tap - R(A) leaves a hole in C's shadow
	const ShadowJob a = Job(1, -100, 0, 100, 0), c = Caster(1, -60, 0);
	std::vector<uint16_t> o, r;
	if(!MergeQ3({c, a}, {c, Caster(1, 100, 0)}, {a}, -1, &o, &r, nullptr, why))
		return false;
	// texels lighter than the reference: only between x -100 and -20 (A's square over C's: x -100..-60 +-40) and never
	// darker; the moved spot exact
	size_t holes = 0, outside = 0, darker = 0;
	for(uint32_t j = 0; j < kBlurH; ++j)
		for(uint32_t i = 0; i < kBlurW; ++i)
		{
			const size_t k = (size_t)j * kBlurW + i;
			const float x = ((i + 0.5f) / kBlurW - 0.5f) * 512.0f;
			const int d = (int)r[k] - (int)o[k];
			if(d < -3)
				darker++;
			if(d > 3)
			{
				holes++;
				if(x < -110.0f || x > -10.0f)
					outside++;
			}
		}
	char b[160];
	snprintf(b, sizeof(b), "(hole texels %zu, of them outside the overlap %zu, darker %zu, centre %u of ref %u)", holes, outside, darker,
	         o[BlurAt(-80, 0)], r[BlurAt(-80, 0)]);
	extra = b;
	CHECK(holes > 0 && outside == 0 && darker == 0);
	CHECK(o[BlurAt(-80, 0)] < 1000 && r[BlurAt(-80, 0)] > 60000);   // the named difference, measured
	CHECK(abs((int)o[BlurAt(100, 0)] - (int)r[BlurAt(100, 0)]) <= 3);
	why = extra;
	return true;
}

bool MergeQ1(const std::vector<ShadowJob>& before, const std::vector<ShadowJob>& after, const std::vector<ShadowJob>& jobs, float tol,
             std::string& why)
{
	std::string extra;
	WonderShadow ws;
	if(!Init(ws, why))
		return false;
	Tex in, ref;
	CHECK(in.make(kRawW, kRawH, DXGI_FORMAT_R16G16B16A16_FLOAT) && ref.make(kRawW, kRawH, DXGI_FORMAT_R16G16B16A16_FLOAT));
	CHECK(MakeRaw(ws, in, before, true) && MakeRaw(ws, ref, after, true));
	std::string w;
	ID3D11ShaderResourceView* out = Apply(ws, in.srv, 1, jobs, w);
	extra = w;
	CHECK(out != nullptr);
	const std::vector<float> o = ReadRaw(out), r = ReadRaw(ref.srv);
	float maxR = 0, maxA = 0;
	size_t over = 0;
	for(size_t k = 0; k + 3 < o.size() && k + 3 < r.size(); k += 4)
	{
		const float dr = fabsf(o[k] - r[k]), da = fabsf(o[k + 3] - r[k + 3]);
		maxR = std::max(maxR, dr);
		maxA = std::max(maxA, da);
		over += dr > tol || da > tol;
	}
	char b[160];
	snprintf(b, sizeof(b), "(max diff r %.5f, alpha %.5f; %zu texels over %.4f; stock spot r %.4f -> %.4f)", maxR, maxA, over, tol,
	         ReadRaw(in.srv)[RawAt(-100, 0) * 4], o[RawAt(-100, 0) * 4]);
	extra = b;
	CHECK(over == 0);
	why = extra;
	return true;
}

bool CaseMovedQ1(std::string& why)
{
	const ShadowJob a = Job(0, -100, 0, 100, 0), c = Caster(2, -80, 20);
	return MergeQ1({c, a}, {c, Caster(0, 100, 0)}, {a}, 4e-3f, why);
}

bool CaseQ1FullAlpha(std::string& why)
{
	// A of alpha 1 over C of alpha 0.25: r carries nothing of C under A; the fallback saturate(alpha - alpha_A) = 0.25 = C's r
	const ShadowJob a = Job(1, -100, 0, 100, 0), c = Caster(2, -100, 0);
	return MergeQ1({c, a}, {c, Caster(1, 100, 0)}, {a}, 4e-3f, why);
}

bool CaseWrap(std::string& why)
{
	std::string extra;
	WonderShadow ws;
	if(!Init(ws, why))
		return false;
	Tex raw;
	CHECK(raw.make(kRawW, kRawH, DXGI_FORMAT_R16G16B16A16_FLOAT));
	const ShadowJob a = Caster(0, -230, 0);
	auto right = [&]() {
		const std::vector<float> px = ReadRaw(raw.srv);
		size_t n = 0;
		for(uint32_t j = 0; j < kRawH; ++j)
			for(uint32_t i = kRawW / 2; i < kRawW; ++i)
				n += px[((size_t)j * kRawW + i) * 4 + 3] > 0.0f;
		return n;
	};
	CHECK(MakeRaw(ws, raw, {a}, true, 0.0f));
	const size_t none = right();
	CHECK(MakeRaw(ws, raw, {a}, true, 400.0f));   // the copy at x 170
	const size_t copy = right();
	char b[96];
	snprintf(b, sizeof(b), "(texels right of centre: %zu without the period, %zu with it)", none, copy);
	extra = b;
	CHECK(none == 0 && copy > 100);
	why = extra;
	return true;
}

bool CaseRefusals(std::string& why)
{
	std::string extra;
	WonderShadow ws;
	if(!Init(ws, why))
		return false;
	Tex blur, raw;
	CHECK(blur.make(kBlurW, kBlurH, DXGI_FORMAT_R16_UNORM) && raw.make(kRawW, kRawH, DXGI_FORMAT_R16G16B16A16_FLOAT));
	float sm0[16];
	Sm0(sm0);
	std::string w;
	const std::vector<ShadowJob> none, jobs = {Job(0, -100, 0, 100, 0)};
	CHECK(ws.apply(g_ctx, blur.srv, 3, kRawW, kRawH, sm0, 0, none, kMeshFn, w) == nullptr && w == "no job" && ws.refused == 1);
	CHECK(ws.apply(g_ctx, blur.srv, 0, kRawW, kRawH, sm0, 0, jobs, kMeshFn, w) == nullptr && w.find("quality") != std::string::npos);
	CHECK(ws.apply(g_ctx, blur.srv, 1, kRawW, kRawH, sm0, 0, jobs, kMeshFn, w) == nullptr && w.find("does not fit quality 1") != std::string::npos);
	CHECK(ws.apply(g_ctx, raw.srv, 3, kRawW, kRawH, sm0, 0, jobs, kMeshFn, w) == nullptr && w.find("does not fit quality 3") != std::string::npos);
	CHECK(ws.apply(g_ctx, blur.srv, 3, 0, kRawH, sm0, 0, jobs, kMeshFn, w) == nullptr);
	CHECK(ws.apply(g_ctx, blur.srv, 3, kRawW, kRawH, nullptr, 0, jobs, kMeshFn, w) == nullptr);
	CHECK(ws.refused == 6 && ws.applied == 0 && ws.targetsMade == 0 && ws.mergedSrv() == nullptr);
	// a part that cannot be had is counted; the others are drawn
	const std::vector<ShadowJob> mixed = {Job(9, -100, 0, 100, 0), Job(0, -100, 0, 100, 0)};
	CHECK(ws.apply(g_ctx, blur.srv, 3, kRawW, kRawH, sm0, 0, mixed, kMeshFn, w) != nullptr && ws.partsMissing == 2 && ws.applied == 1);
	return true;
}

bool CasePredict(std::string& why)
{
	std::string extra;
	WonderShadow ws;
	ID3D11ShaderResourceView* p = reinterpret_cast<ID3D11ShaderResourceView*>(1);
	Tex blur, smallMap, raw;
	CHECK(blur.make(kBlurW, kBlurH, DXGI_FORMAT_R16_UNORM) && smallMap.make(64, 64, DXGI_FORMAT_R16_UNORM) &&
	      raw.make(kRawW, kRawH, DXGI_FORMAT_R16G16B16A16_FLOAT));
	CHECK(ws.predict(blur.srv, 3, kRawW, kRawH, &p) && p == nullptr);   // not initialised: apply() refuses
	if(!Init(ws, why))
		return false;
	CHECK(!ws.predict(blur.srv, 3, kRawW, kRawH, &p));                   // the targets are made in that call
	float sm0[16];
	Sm0(sm0);
	std::string w;
	const std::vector<ShadowJob> jobs = {Job(0, -100, 0, 100, 0)};
	ID3D11ShaderResourceView* out = ws.apply(g_ctx, blur.srv, 3, kRawW, kRawH, sm0, 0, jobs, kMeshFn, w);
	CHECK(out && ws.predict(blur.srv, 3, kRawW, kRawH, &p) && p == out);
	CHECK(ws.apply(g_ctx, blur.srv, 2, kRawW, kRawH, sm0, 0, jobs, kMeshFn, w) == out && ws.targetsMade == 1);   // same map
	CHECK(!ws.predict(smallMap.srv, 3, kRawW, kRawH, &p));                  // another size: new targets
	CHECK(!ws.predict(blur.srv, 3, kRawW, 128, &p));                     // another raw size: new targets
	CHECK(ws.predict(blur.srv, 1, kRawW, kRawH, &p) && p == nullptr);    // refused: the map does not fit quality 1
	CHECK(ws.predict(blur.srv, 0, kRawW, kRawH, &p) && p == nullptr);
	return true;
}

struct Case
{
	const char* name;
	bool (*fn)(std::string&);
};
const Case kCases[] = {
    {"jobs", CaseJobs},
    {"taken_away", CaseTakenAway},
    {"finished", CaseFinished},
    {"out_of_sight", CaseOutOfSight},
    {"on_screen", CaseOnScreen},
    {"reach", CaseReach},
    {"wanted", CaseWanted},
    {"init_refused", CaseInitRefused},
    {"water_half", CaseWaterHalf},
    {"moved_q3", CaseMovedQ3},
    {"other_caster", CaseOtherCaster},
    {"overlap", CaseOverlap},
    {"saturated_hole", CaseSaturatedHole},
    {"moved_q1", CaseMovedQ1},
    {"q1_full_alpha", CaseQ1FullAlpha},
    {"wrap", CaseWrap},
    {"refusals", CaseRefusals},
    {"predict", CasePredict},
};

}  // namespace

int main(int argc, char** argv)
{
	srvrender::LogOpen(nullptr, HostLog);
	const char* e = getenv("C5R_EXE");
	if(!e || !*e)
	{
		printf("test_wonder_shadow: C5R_EXE not set (the mask and resample programs come from the EXE)\n");
		return 99;
	}
	g_exe.assign(e, e + strlen(e));
	const char* before = getenv("C5_WS_TEST_BEFORE");
	g_before = before && !strcmp(before, "1");
	if(g_before)
		printf("test_wonder_shadow: C5_WS_TEST_BEFORE=1: the merge cases take the input map as the result (the picture before "
		       "ticket 5529)\n");
	const char* noAbsence = getenv("C5_WS_TEST_NO_ABSENCE");
	g_noAbsence = noAbsence && !strcmp(noAbsence, "1");
	if(g_noAbsence)
		printf("test_wonder_shadow: C5_WS_TEST_NO_ABSENCE=1: no job goes for an absence (before ticket 5547)\n");
	const D3D_FEATURE_LEVEL fl = D3D_FEATURE_LEVEL_11_0;
	if(FAILED(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0, &fl, 1, D3D11_SDK_VERSION, &g_dev, nullptr, &g_ctx)))
	{
		printf("test_wonder_shadow: no WARP device\n");
		return 99;
	}
	if(!MakeMeshes())
	{
		printf("test_wonder_shadow: the synthetic meshes could not be made\n");
		return 99;
	}
	int fails = 0, run = 0;
	for(const Case& c : kCases)
	{
		bool want = argc < 2;
		for(int i = 1; i < argc; ++i)
			if(!strcmp(argv[i], c.name) || !strcmp(argv[i], "all"))
				want = true;
		if(!want)
			continue;
		std::string why;
		const bool ok = c.fn(why);
		run++;
		fails += ok ? 0 : 1;
		printf("CASE %s %s %s\n", c.name, ok ? "PASS" : "FAIL", why.c_str());
	}
	if(!run)
	{
		printf("test_wonder_shadow: no case matches\n");
		return 2;
	}
	for(Mesh& m : g_mesh)
		m.release();
	g_ctx->Release();
	g_dev->Release();
	return fails;
}
