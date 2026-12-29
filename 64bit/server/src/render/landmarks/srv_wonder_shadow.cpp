// srv_wonder_shadow.cpp - the moved wonder's shadow under [Extras] WonderPlacement (ticket 5529; srv_wonder_shadow.h).
// The mask's behaviour is research/05-graphics-composition/wonder-placement.md 7.10.1, the resample's unit-combat-server.md
// 9.2 R1; the programs are the EXE's, found in the install's .shader section by their SHA-256 at run time (D83), except the
// quality-1 combine pass, which is this file's own. Written 2026-12-12 for this repository (GPL-3.0-or-later).
#include "srv_wonder_shadow.h"
#include <d3dcompiler.h>
#include <algorithm>
#include <cmath>
#include <cstring>
#include "c5r/shaders/shadersection.h"
#include "c5r/units/draw.h"
#include "srv_unit_shadow.h"   // the ShadowShader resample programs' digests (ticket 4785)

namespace srvwonders {

using srvrender::SafeRelease;

const char* const kMaskVsSha = "0a3f22302743255df376ee566adf5d2a8c857d161685e3f9773382eab2957a08";
const char* const kMaskPsSha = "e12e9eaf3aebf079e54cc2fb470eee76096792217d89e371488cedfa0710c8c1";

namespace {

const DXGI_FORMAT kRaw = DXGI_FORMAT_R16G16B16A16_FLOAT;
const DXGI_FORMAT kBlur = DXGI_FORMAT_R16_UNORM;
const UINT kCb1Bytes = 352;   // the EXE's mask cb1 (22 rows; the VS reads rows 0-3, the PS row 20)

// quality 1's combine (7.10.2 point 4): t0 the map in (ShadowRaw as tapped), t1 the stock masks alone; full-screen triangle
const char kCombine[] =
    "Texture2D<float4> tapT : register(t0);\n"
    "Texture2D<float4> stockT : register(t1);\n"
    "float4 vs_main(uint id : SV_VertexID) : SV_Position {\n"
    "  float2 p = float2((id << 1) & 2, id & 2);\n"
    "  return float4(p * float2(2, -2) + float2(-1, 1), 0, 1); }\n"
    "float4 ps_main(float4 pos : SV_Position) : SV_Target {\n"
    "  int3 q = int3((int2)pos.xy, 0);\n"
    "  float4 t = tapT.Load(q);\n"
    "  float4 s = stockT.Load(q);\n"
    "  float a = max(0.0, t.a - s.a);\n"
    "  float3 keep = max(0.0, 1.0 - (1.0 - t.rgb) / max(1.0 - s.rgb, 1e-6));\n"
    "  float3 c = s.rgb < 0.999 ? keep : saturate(a).xxx;\n"   // 0.999 = kQ1Full
    "  return float4(c, a); }\n";

bool Compile(const char* entry, const char* target, ID3DBlob** out, std::string& why)
{
	ID3DBlob* err = nullptr;
	const HRESULT hr = D3DCompile(kCombine, sizeof(kCombine) - 1, "wonder_shadow_combine", nullptr, nullptr, entry, target,
	                              D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, out, &err);
	if(FAILED(hr))
	{
		why = std::string("wonder shadow: D3DCompile ") + entry + (err ? std::string(": ") + (const char*)err->GetBufferPointer() : "");
		SafeRelease(err);
		return false;
	}
	SafeRelease(err);
	return true;
}

int64_t OriginKey(float v) { return (int64_t)std::llround((double)v * 16.0); }

bool Fail(std::string& why, const char* w)
{
	why = w;
	return false;
}

}  // namespace

// ---- the jobs (pure) ----

ShadowJob* ShadowJobs::find(uint32_t file, uint32_t part, const float stock[16])
{
	for(ShadowJob& e : m_jobs)
		if(e.file == file && e.part == part && OriginKey(e.stock[12]) == OriginKey(stock[12]) &&
		   OriginKey(e.stock[13]) == OriginKey(stock[13]) && OriginKey(e.stock[14]) == OriginKey(stock[14]))
			return &e;
	return nullptr;
}

bool ShadowJobs::add(const ShadowJob& j)
{
	if(ShadowJob* e = find(j.file, j.part, j.stock))
	{
		e->held = true;
		return false;
	}
	m_jobs.push_back(j);
	m_jobs.back().held = true;
	m_jobs.back().absent = 0;
	return true;
}

void ShadowJobs::see(uint32_t file, uint32_t part, const float stock[16])
{
	if(ShadowJob* e = find(file, part, stock))
		e->held = true;
}

void ShadowJobs::beginTap()
{
	for(ShadowJob& e : m_jobs)
		e.held = false;
}

size_t ShadowJobs::endTap(const JobTap& t)
{
	const size_t before = m_jobs.size();
	m_jobs.erase(std::remove_if(m_jobs.begin(), m_jobs.end(),
	                            [&](ShadowJob& j) {
		                            if(j.held)
			                            j.absent = 0;
		                            else if(t.evidence && t.haveVp && (j.bit & t.tappedBits) &&
		                                    PointOnScreen(j.stock[12], j.stock[13], j.stock[14], t.vp, t.period))
			                            return ++j.absent >= kJobAbsentTaps;
		                            return false;
	                            }),
	             m_jobs.end());
	return before - m_jobs.size();
}

void ShadowJobs::clear() { m_jobs.clear(); }

size_t ShadowJobs::prune(const std::vector<std::pair<int32_t, int32_t>>& cities)
{
	const size_t before = m_jobs.size();
	m_jobs.erase(std::remove_if(m_jobs.begin(), m_jobs.end(),
	                            [&](const ShadowJob& j) {
		                            return std::find(cities.begin(), cities.end(), std::make_pair(j.cityX, j.cityY)) == cities.end();
	                            }),
	             m_jobs.end());
	return before - m_jobs.size();
}

void JobRows(const float rows[16], int k, float period, float out[16])
{
	memcpy(out, rows, 16 * sizeof(float));
	out[12] += (float)k * period;
}

namespace {
bool OriginReaches(float x, float y, float z, const float m[16])
{
	const float cx = x * m[0] + y * m[4] + z * m[8] + m[12];
	const float cy = x * m[1] + y * m[5] + z * m[9] + m[13];
	const float cw = x * m[3] + y * m[7] + z * m[11] + m[15];
	if(!(cw > 1e-6f))
		return true;   // not an orthographic light: no culling
	const float sx = std::sqrt(m[0] * m[0] + m[4] * m[4] + m[8] * m[8]);
	const float sy = std::sqrt(m[1] * m[1] + m[5] * m[5] + m[9] * m[9]);
	const float rx = 1.0f + kJobRadius * sx / cw, ry = 1.0f + kJobRadius * sy / cw;
	return std::fabs(cx / cw) <= rx && std::fabs(cy / cw) <= ry;
}
}  // namespace

bool JobReachesMap(const ShadowJob& j, const float sm0[16], float period)
{
	const bool wraps = std::isfinite(period) && period > 0;
	for(int k = wraps ? -1 : 0; k <= (wraps ? 1 : 0); ++k)
		for(const float* r : {j.stock, j.moved})
			if(OriginReaches(r[12] + (float)k * (wraps ? period : 0.0f), r[13], r[14], sm0))
				return true;
	return false;
}

bool PointOnScreen(float x, float y, float z, const float m[16], float period)
{
	const bool wraps = std::isfinite(period) && period > 0;
	for(int k = wraps ? -1 : 0; k <= (wraps ? 1 : 0); ++k)
	{
		const float px = x + (float)k * (wraps ? period : 0.0f);
		const float cx = px * m[0] + y * m[4] + z * m[8] + m[12];
		const float cy = px * m[1] + y * m[5] + z * m[9] + m[13];
		const float cz = px * m[2] + y * m[6] + z * m[10] + m[14];
		const float cw = px * m[3] + y * m[7] + z * m[11] + m[15];
		if(cw > 1e-6f && std::fabs(cx) <= kJobOnScreen * cw && std::fabs(cy) <= kJobOnScreen * cw && cz >= 0.0f && cz <= cw)
			return true;
	}
	return false;
}

bool WonderShadowWanted(size_t reachingJobs, uint32_t quality, bool haveSrv, uint32_t rawW, uint32_t rawH, const char** why)
{
	const char* w = nullptr;
	if(!reachingJobs)
		w = "no moved wonder reaches the shadow map";
	else if(quality == 0 || !haveSrv)
		w = "quality 0 (no texture)";
	else if(quality > 3)
		w = "quality out of range";
	else if(!rawW || !rawH)
		w = "no ShadowRaw size in the slot";
	if(why)
		*why = w ? w : "";
	return w == nullptr;
}

// ---- the GPU module ----

void WonderShadow::releaseTargets()
{
	SafeRelease(m_rawSrv);
	SafeRelease(m_rawRtv);
	SafeRelease(m_raw);
	SafeRelease(m_outSrv);
	SafeRelease(m_outRtv);
	SafeRelease(m_out);
	m_rawW = m_rawH = 0;
	memset(&m_outDesc, 0, sizeof(m_outDesc));
}

void WonderShadow::release()
{
	releaseTargets();
	SafeRelease(m_maskVs);
	SafeRelease(m_maskPs);
	SafeRelease(m_maskIl);
	SafeRelease(m_resVs);
	SafeRelease(m_resPs);
	SafeRelease(m_resIl);
	SafeRelease(m_cmbVs);
	SafeRelease(m_cmbPs);
	SafeRelease(m_quadVb);
	SafeRelease(m_quadIb);
	SafeRelease(m_resCb);
	SafeRelease(m_cb0);
	SafeRelease(m_cb1);
	SafeRelease(m_samp);
	SafeRelease(m_maskBlend);
	SafeRelease(m_add);
	SafeRelease(m_sub);
	SafeRelease(m_off);
	SafeRelease(m_maskRs);
	SafeRelease(m_quadRs);
	SafeRelease(m_ds);
	memset(m_resVals, 0, sizeof(m_resVals));
	m_dev = nullptr;
}

bool WonderShadow::init(ID3D11Device* dev, const std::wstring& exePath, std::string& why)
{
	release();
	c5r::shaders::ShaderSection sec;
	const c5r::Status s = sec.open(exePath);
	if(!s.ok())
	{
		why = "wonder shadow: the EXE's .shader section could not be read: " + s.str();
		return false;
	}
	const char* want[4] = {kMaskVsSha, kMaskPsSha, srvrender::kUnitShadowResampleVsSha, srvrender::kUnitShadowResamplePsSha};
	const c5r::shaders::ShaderBlob* got[4] = {nullptr, nullptr, nullptr, nullptr};
	for(const c5r::shaders::ShaderBlob& b : sec.blobs())
	{
		if(got[0] && got[1] && got[2] && got[3])
			break;
		const std::string h = c5r::units::sha256Hex(b.bytes, b.size);
		for(int i = 0; i < 4; ++i)
			if(!got[i] && h == want[i])
				got[i] = &b;
	}
	return initWith(dev, got[0] ? got[0]->bytes : nullptr, got[0] ? got[0]->size : 0, got[1] ? got[1]->bytes : nullptr,
	                got[1] ? got[1]->size : 0, got[2] ? got[2]->bytes : nullptr, got[2] ? got[2]->size : 0,
	                got[3] ? got[3]->bytes : nullptr, got[3] ? got[3]->size : 0, why);
}

bool WonderShadow::initWith(ID3D11Device* dev, const void* maskVs, size_t maskVsBytes, const void* maskPs, size_t maskPsBytes,
                            const void* resVs, size_t resVsBytes, const void* resPs, size_t resPsBytes, std::string& why)
{
	release();
	if(!dev)
	{
		why = "wonder shadow: no device";
		return false;
	}
	if(!maskVs || !maskPs || !resVs || !resPs)
	{
		why = std::string("wonder shadow: not in the EXE's .shader section:") + (!maskVs ? " the mask VS 0a3f2230" : "") +
		      (!maskPs ? " the mask PS e12e9eaf" : "") + (!resVs ? " the resample VS c7615a1d" : "") + (!resPs ? " the resample PS be955cbb" : "");
		return false;
	}
	m_dev = dev;
	auto fail = [&](const char* what) {
		why = std::string("wonder shadow: ") + what + " failed";
		release();
		return false;
	};
	if(FAILED(dev->CreateVertexShader(maskVs, maskVsBytes, nullptr, &m_maskVs)) ||
	   FAILED(dev->CreatePixelShader(maskPs, maskPsBytes, nullptr, &m_maskPs)) ||
	   FAILED(dev->CreateVertexShader(resVs, resVsBytes, nullptr, &m_resVs)) ||
	   FAILED(dev->CreatePixelShader(resPs, resPsBytes, nullptr, &m_resPs)))
		return fail("CreateVertexShader / CreatePixelShader of the EXE's programs");
	// the material-3 vertex (20 B: half4 position, half4 normal, half2 uv; c5r::landmarks::inputElements(Single))
	const D3D11_INPUT_ELEMENT_DESC mil[] = {
	    {"POSITION", 0, DXGI_FORMAT_R16G16B16A16_FLOAT, 0, 0, D3D11_INPUT_PER_VERTEX_DATA, 0},
	    {"NORMAL", 0, DXGI_FORMAT_R16G16B16A16_FLOAT, 0, 8, D3D11_INPUT_PER_VERTEX_DATA, 0},
	    {"TEXCOORD", 0, DXGI_FORMAT_R16G16_FLOAT, 0, 16, D3D11_INPUT_PER_VERTEX_DATA, 0},
	};
	if(FAILED(dev->CreateInputLayout(mil, 3, maskVs, maskVsBytes, &m_maskIl)))
		return fail("CreateInputLayout for the mask VS");
	// the resample quad (srv_unit_shadow.cpp; unit-combat-server.md 9.2)
	const D3D11_INPUT_ELEMENT_DESC ril[] = {
	    {"POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 0, D3D11_INPUT_PER_VERTEX_DATA, 0},
	    {"NORMAL", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 12, D3D11_INPUT_PER_VERTEX_DATA, 0},
	    {"TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT, 0, 24, D3D11_INPUT_PER_VERTEX_DATA, 0},
	};
	if(FAILED(dev->CreateInputLayout(ril, 3, resVs, resVsBytes, &m_resIl)))
		return fail("CreateInputLayout for the resample VS");
	ID3DBlob *cv = nullptr, *cp = nullptr;
	if(!Compile("vs_main", "vs_5_0", &cv, why) || !Compile("ps_main", "ps_5_0", &cp, why))
	{
		SafeRelease(cv);
		SafeRelease(cp);
		const std::string w = why;
		release();
		why = w;
		return false;
	}
	const bool ok = SUCCEEDED(dev->CreateVertexShader(cv->GetBufferPointer(), cv->GetBufferSize(), nullptr, &m_cmbVs)) &&
	                SUCCEEDED(dev->CreatePixelShader(cp->GetBufferPointer(), cp->GetBufferSize(), nullptr, &m_cmbPs));
	SafeRelease(cv);
	SafeRelease(cp);
	if(!ok)
		return fail("CreateVertexShader / CreatePixelShader of the combine pass");
	if(!makeStatic(why))
	{
		const std::string w = why;
		release();
		why = w;
		return false;
	}
	return true;
}

bool WonderShadow::makeStatic(std::string& why)
{
	ID3D11Device* dev = m_dev;
	const float v[4][8] = {{1, 1, 0, 1, 1, 0, 1, 0}, {-1, 1, 0, -1, 1, 0, 0, 0}, {1, -1, 0, 1, -1, 0, 1, 1}, {-1, -1, 0, -1, -1, 0, 0, 1}};
	const uint32_t idx[6] = {2, 1, 0, 3, 1, 2};
	D3D11_BUFFER_DESC bd = {};
	D3D11_SUBRESOURCE_DATA sd = {};
	bd.Usage = D3D11_USAGE_IMMUTABLE;
	bd.ByteWidth = sizeof(v);
	bd.BindFlags = D3D11_BIND_VERTEX_BUFFER;
	sd.pSysMem = v;
	if(FAILED(dev->CreateBuffer(&bd, &sd, &m_quadVb)))
		return Fail(why, "wonder shadow:CreateBuffer (quad vertices) failed");
	bd.ByteWidth = sizeof(idx);
	bd.BindFlags = D3D11_BIND_INDEX_BUFFER;
	sd.pSysMem = idx;
	if(FAILED(dev->CreateBuffer(&bd, &sd, &m_quadIb)))
		return Fail(why, "wonder shadow:CreateBuffer (quad indices) failed");
	bd.Usage = D3D11_USAGE_DYNAMIC;
	bd.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
	bd.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
	bd.ByteWidth = 16;
	if(FAILED(dev->CreateBuffer(&bd, nullptr, &m_resCb)))
		return Fail(why, "wonder shadow:CreateBuffer (resample cb1) failed");
	bd.ByteWidth = 256;
	if(FAILED(dev->CreateBuffer(&bd, nullptr, &m_cb0)))
		return Fail(why, "wonder shadow:CreateBuffer (mask cb0) failed");
	bd.ByteWidth = kCb1Bytes;
	if(FAILED(dev->CreateBuffer(&bd, nullptr, &m_cb1)))
		return Fail(why, "wonder shadow:CreateBuffer (mask cb1) failed");
	D3D11_SAMPLER_DESC smp = {};
	smp.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
	smp.AddressU = smp.AddressV = smp.AddressW = D3D11_TEXTURE_ADDRESS_WRAP;
	smp.ComparisonFunc = D3D11_COMPARISON_NEVER;
	smp.MaxLOD = D3D11_FLOAT32_MAX;
	if(FAILED(dev->CreateSamplerState(&smp, &m_samp)))
		return Fail(why, "wonder shadow:CreateSamplerState failed");
	D3D11_BLEND_DESC bl = {};
	D3D11_RENDER_TARGET_BLEND_DESC& rt = bl.RenderTarget[0];
	rt.RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
	rt.BlendEnable = TRUE;
	rt.SrcBlend = D3D11_BLEND_SRC_ALPHA;   // the EXE's mask blend (7.10.1)
	rt.DestBlend = D3D11_BLEND_INV_SRC_ALPHA;
	rt.BlendOp = D3D11_BLEND_OP_ADD;
	rt.SrcBlendAlpha = rt.DestBlendAlpha = D3D11_BLEND_ONE;
	rt.BlendOpAlpha = D3D11_BLEND_OP_ADD;
	if(FAILED(dev->CreateBlendState(&bl, &m_maskBlend)))
		return Fail(why, "wonder shadow:CreateBlendState (mask) failed");
	rt.SrcBlend = rt.DestBlend = D3D11_BLEND_ONE;
	if(FAILED(dev->CreateBlendState(&bl, &m_add)))
		return Fail(why, "wonder shadow:CreateBlendState (add) failed");
	rt.BlendOp = rt.BlendOpAlpha = D3D11_BLEND_OP_REV_SUBTRACT;
	if(FAILED(dev->CreateBlendState(&bl, &m_sub)))
		return Fail(why, "wonder shadow:CreateBlendState (subtract) failed");
	rt.BlendEnable = FALSE;
	rt.BlendOp = rt.BlendOpAlpha = D3D11_BLEND_OP_ADD;
	if(FAILED(dev->CreateBlendState(&bl, &m_off)))
		return Fail(why, "wonder shadow:CreateBlendState (off) failed");
	D3D11_RASTERIZER_DESC rs = {};
	rs.FillMode = D3D11_FILL_SOLID;
	rs.CullMode = D3D11_CULL_FRONT;   // the EXE's mask state (7.10.1)
	rs.FrontCounterClockwise = TRUE;
	rs.DepthClipEnable = TRUE;
	if(FAILED(dev->CreateRasterizerState(&rs, &m_maskRs)))
		return Fail(why, "wonder shadow:CreateRasterizerState (mask) failed");
	rs.CullMode = D3D11_CULL_NONE;
	rs.FrontCounterClockwise = FALSE;
	if(FAILED(dev->CreateRasterizerState(&rs, &m_quadRs)))
		return Fail(why, "wonder shadow:CreateRasterizerState (quad) failed");
	D3D11_DEPTH_STENCIL_DESC ds = {};   // depth off, stencil off
	if(FAILED(dev->CreateDepthStencilState(&ds, &m_ds)))
		return Fail(why, "wonder shadow:CreateDepthStencilState failed");
	return true;
}

bool WonderShadow::makeTargets(const D3D11_TEXTURE2D_DESC& in, uint32_t rawW, uint32_t rawH, std::string& why)
{
	releaseTargets();
	D3D11_TEXTURE2D_DESC d = {};
	d.Width = rawW;
	d.Height = rawH;
	d.MipLevels = 1;
	d.ArraySize = 1;
	d.Format = kRaw;
	d.SampleDesc.Count = 1;
	d.Usage = D3D11_USAGE_DEFAULT;
	d.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;
	HRESULT hr = m_dev->CreateTexture2D(&d, nullptr, &m_raw);
	if(SUCCEEDED(hr))
		hr = m_dev->CreateRenderTargetView(m_raw, nullptr, &m_rawRtv);
	if(SUCCEEDED(hr))
		hr = m_dev->CreateShaderResourceView(m_raw, nullptr, &m_rawSrv);
	D3D11_TEXTURE2D_DESC o = d;
	o.Width = in.Width;
	o.Height = in.Height;
	o.Format = in.Format;
	if(SUCCEEDED(hr))
		hr = m_dev->CreateTexture2D(&o, nullptr, &m_out);
	if(SUCCEEDED(hr))
		hr = m_dev->CreateRenderTargetView(m_out, nullptr, &m_outRtv);
	if(SUCCEEDED(hr))
		hr = m_dev->CreateShaderResourceView(m_out, nullptr, &m_outSrv);
	if(FAILED(hr))
	{
		char b[200];
		snprintf(b, sizeof(b), "wonder shadow: the targets could not be made (raw %ux%u, map %ux%u format %u, hr 0x%08lX)", rawW, rawH,
		         in.Width, in.Height, (unsigned)in.Format, (unsigned long)hr);
		why = b;
		releaseTargets();
		return false;
	}
	m_rawW = rawW;
	m_rawH = rawH;
	m_outDesc = o;
	targetsMade++;
	return true;
}

bool WonderShadow::drawMasks(ID3D11DeviceContext* ctx, ID3D11RenderTargetView* rtv, uint32_t w, uint32_t h, const float sm0[16],
                             float period, const std::vector<ShadowJob>& jobs, bool stock, const MeshFn& mesh)
{
	if(!ready() || !ctx || !rtv || !sm0 || !mesh)
		return false;
	const bool wraps = std::isfinite(period) && period > 0;
	ctx->OMSetRenderTargets(1, &rtv, nullptr);
	D3D11_VIEWPORT vp = {0, 0, (float)w, (float)h, 0, 1};
	ctx->RSSetViewports(1, &vp);
	ctx->RSSetState(m_maskRs);
	ctx->OMSetDepthStencilState(m_ds, 0);
	const float bf[4] = {0, 0, 0, 0};
	ctx->OMSetBlendState(m_maskBlend, bf, 0xFFFFFFFFu);
	ctx->IASetInputLayout(m_maskIl);
	ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
	ctx->HSSetShader(nullptr, nullptr, 0);
	ctx->DSSetShader(nullptr, nullptr, 0);
	ctx->GSSetShader(nullptr, nullptr, 0);
	ctx->VSSetShader(m_maskVs, nullptr, 0);
	ctx->PSSetShader(m_maskPs, nullptr, 0);
	ctx->VSSetConstantBuffers(0, 1, &m_cb0);
	ctx->PSSetConstantBuffers(0, 1, &m_cb0);
	ctx->VSSetConstantBuffers(1, 1, &m_cb1);
	ctx->PSSetConstantBuffers(1, 1, &m_cb1);
	ctx->PSSetSamplers(0, 1, &m_samp);
	bool all = true;
	float lastWater = -1e30f;
	for(const ShadowJob& j : jobs)
	{
		MaskMesh mm;
		if(!mesh(j.file, j.part, mm) || !mm.vb || !mm.ib || !mm.indexCount)
		{
			partsMissing++;
			all = false;
			continue;
		}
		if(j.waterZ != lastWater)
		{
			// cb1: rows 0-3 ShadowMatrix0, row 20 (water height, 0, 0, 0); the rest 0 (read by neither program)
			D3D11_MAPPED_SUBRESOURCE m;
			if(FAILED(ctx->Map(m_cb1, 0, D3D11_MAP_WRITE_DISCARD, 0, &m)))
			{
				all = false;
				continue;
			}
			memset(m.pData, 0, kCb1Bytes);
			memcpy(m.pData, sm0, 64);
			const float r20[4] = {j.waterZ, 0, 0, 0};
			memcpy((uint8_t*)m.pData + 20 * 16, r20, 16);
			ctx->Unmap(m_cb1, 0);
			lastWater = j.waterZ;
		}
		const UINT off = 0;
		ctx->IASetVertexBuffers(0, 1, &mm.vb, &mm.stride, &off);
		ctx->IASetIndexBuffer(mm.ib, mm.indexFormat, 0);
		ctx->PSSetShaderResources(0, 1, &mm.t0);
		for(int k = wraps ? -1 : 0; k <= (wraps ? 1 : 0); ++k)
		{
			float rows[16];
			JobRows(stock ? j.stock : j.moved, k, wraps ? period : 0.0f, rows);
			D3D11_MAPPED_SUBRESOURCE m;
			if(FAILED(ctx->Map(m_cb0, 0, D3D11_MAP_WRITE_DISCARD, 0, &m)))
			{
				all = false;
				continue;
			}
			memset(m.pData, 0, 256);
			memcpy(m.pData, rows, 64);
			ctx->Unmap(m_cb0, 0);
			ctx->DrawIndexed(mm.indexCount, mm.firstIndex, mm.baseVertex);
		}
		jobsDrawn++;
	}
	ID3D11ShaderResourceView* nullSrv[1] = {nullptr};
	ctx->PSSetShaderResources(0, 1, nullSrv);
	ctx->OMSetRenderTargets(0, nullptr, nullptr);
	ctx->OMSetBlendState(nullptr, bf, 0xFFFFFFFFu);
	return all;
}

void WonderShadow::resample(ID3D11DeviceContext* ctx, ID3D11ShaderResourceView* rawSrv, uint32_t rawW, uint32_t rawH,
                            ID3D11RenderTargetView* rtv, uint32_t outW, uint32_t outH, int mode)
{
	const float c[4] = {1.0f / (float)rawW, 1.0f / (float)rawH, -1.0f / (float)rawW, -1.0f / (float)rawH};
	if(memcmp(c, m_resVals, sizeof(c)) != 0)
	{
		D3D11_MAPPED_SUBRESOURCE m;
		if(SUCCEEDED(ctx->Map(m_resCb, 0, D3D11_MAP_WRITE_DISCARD, 0, &m)))
		{
			memcpy(m.pData, c, sizeof(c));
			ctx->Unmap(m_resCb, 0);
			memcpy(m_resVals, c, sizeof(c));
		}
	}
	ID3D11ShaderResourceView* nullSrv[1] = {nullptr};
	ctx->OMSetRenderTargets(1, &rtv, nullptr);
	D3D11_VIEWPORT vp = {0, 0, (float)outW, (float)outH, 0, 1};
	ctx->RSSetViewports(1, &vp);
	ctx->RSSetState(m_quadRs);
	ctx->OMSetDepthStencilState(m_ds, 0);
	const float bf[4] = {0, 0, 0, 0};
	ctx->OMSetBlendState(mode == 1 ? m_add : mode == 2 ? m_sub : m_off, bf, 0xFFFFFFFFu);
	const UINT stride = 32, off = 0;
	ctx->IASetVertexBuffers(0, 1, &m_quadVb, &stride, &off);
	ctx->IASetIndexBuffer(m_quadIb, DXGI_FORMAT_R32_UINT, 0);
	ctx->IASetInputLayout(m_resIl);
	ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
	ctx->HSSetShader(nullptr, nullptr, 0);
	ctx->DSSetShader(nullptr, nullptr, 0);
	ctx->GSSetShader(nullptr, nullptr, 0);
	ctx->VSSetShader(m_resVs, nullptr, 0);
	ctx->PSSetShader(m_resPs, nullptr, 0);
	ctx->VSSetConstantBuffers(1, 1, &m_resCb);
	ctx->PSSetConstantBuffers(1, 1, &m_resCb);
	ctx->PSSetShaderResources(0, 1, &rawSrv);
	ctx->PSSetSamplers(0, 1, &m_samp);
	ctx->DrawIndexed(6, 0, 0);
	ctx->PSSetShaderResources(0, 1, nullSrv);
	ctx->OMSetRenderTargets(0, nullptr, nullptr);
	ctx->OMSetBlendState(nullptr, bf, 0xFFFFFFFFu);
}

void WonderShadow::combineQ1(ID3D11DeviceContext* ctx, ID3D11ShaderResourceView* in, uint32_t w, uint32_t h)
{
	ID3D11ShaderResourceView* nullSrv[2] = {nullptr, nullptr};
	ctx->OMSetRenderTargets(1, &m_outRtv, nullptr);
	D3D11_VIEWPORT vp = {0, 0, (float)w, (float)h, 0, 1};
	ctx->RSSetViewports(1, &vp);
	ctx->RSSetState(m_quadRs);
	ctx->OMSetDepthStencilState(m_ds, 0);
	const float bf[4] = {0, 0, 0, 0};
	ctx->OMSetBlendState(m_off, bf, 0xFFFFFFFFu);
	ctx->IASetInputLayout(nullptr);
	ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
	ctx->HSSetShader(nullptr, nullptr, 0);
	ctx->DSSetShader(nullptr, nullptr, 0);
	ctx->GSSetShader(nullptr, nullptr, 0);
	ctx->VSSetShader(m_cmbVs, nullptr, 0);
	ctx->PSSetShader(m_cmbPs, nullptr, 0);
	ID3D11ShaderResourceView* srv[2] = {in, m_rawSrv};
	ctx->PSSetShaderResources(0, 2, srv);
	ctx->Draw(3, 0);
	ctx->PSSetShaderResources(0, 2, nullSrv);
	ctx->OMSetRenderTargets(0, nullptr, nullptr);
	ctx->OMSetBlendState(nullptr, bf, 0xFFFFFFFFu);
}

namespace {
bool MapDesc(ID3D11ShaderResourceView* in, D3D11_TEXTURE2D_DESC& td)
{
	ID3D11Resource* res = nullptr;
	in->GetResource(&res);
	ID3D11Texture2D* tex = nullptr;
	if(res)
		res->QueryInterface(__uuidof(ID3D11Texture2D), (void**)&tex);
	SafeRelease(res);
	if(!tex)
		return false;
	tex->GetDesc(&td);
	SafeRelease(tex);
	return true;
}
bool DescFits(const D3D11_TEXTURE2D_DESC& td, uint32_t quality, uint32_t rawW, uint32_t rawH)
{
	return td.MipLevels == 1 && td.ArraySize == 1 &&
	       (quality == 1 ? (td.Format == kRaw && td.Width == rawW && td.Height == rawH) : td.Format == kBlur);
}
}  // namespace

bool WonderShadow::predict(ID3D11ShaderResourceView* in, uint32_t quality, uint32_t rawW, uint32_t rawH, ID3D11ShaderResourceView** out) const
{
	if(out)
		*out = nullptr;
	if(!ready() || !in || !rawW || !rawH || quality < 1 || quality > 3)
		return true;   // apply() refuses
	D3D11_TEXTURE2D_DESC td;
	if(!MapDesc(in, td) || !DescFits(td, quality, rawW, rawH))
		return true;   // apply() refuses
	if(!m_out || td.Width != m_outDesc.Width || td.Height != m_outDesc.Height || td.Format != m_outDesc.Format || rawW != m_rawW ||
	   rawH != m_rawH)
		return false;   // apply() makes its targets: a new map
	if(out)
		*out = m_outSrv;
	return true;
}

ID3D11ShaderResourceView* WonderShadow::apply(ID3D11DeviceContext* ctx, ID3D11ShaderResourceView* in, uint32_t quality, uint32_t rawW,
                                              uint32_t rawH, const float sm0[16], float period, const std::vector<ShadowJob>& jobs,
                                              const MeshFn& mesh, std::string& why)
{
	const int64_t q0 = srvrender::Qpc();
	if(!ready() || !ctx || !in || !sm0 || !mesh || jobs.empty() || !rawW || !rawH || quality < 1 || quality > 3)
	{
		refused++;
		why = !ready() ? "not initialised" : !in ? "no map" : jobs.empty() ? "no job" : !mesh || !sm0 ? "no mesh source or matrix"
		                                                                                              : "quality or raw size out of range";
		return nullptr;
	}
	ID3D11Resource* res = nullptr;
	in->GetResource(&res);
	ID3D11Texture2D* tex = nullptr;
	if(res)
		res->QueryInterface(__uuidof(ID3D11Texture2D), (void**)&tex);
	SafeRelease(res);
	if(!tex)
	{
		refused++;
		why = "the map's srv is not a Texture2D";
		return nullptr;
	}
	D3D11_TEXTURE2D_DESC td;
	tex->GetDesc(&td);
	const bool q1 = quality == 1;
	if(!DescFits(td, quality, rawW, rawH))
	{
		SafeRelease(tex);
		refused++;
		char b[160];
		snprintf(b, sizeof(b), "the map %ux%u format %u does not fit quality %u with ShadowRaw %ux%u", td.Width, td.Height, (unsigned)td.Format,
		         quality, rawW, rawH);
		why = b;
		return nullptr;
	}
	if(!m_out || td.Width != m_outDesc.Width || td.Height != m_outDesc.Height || td.Format != m_outDesc.Format || rawW != m_rawW ||
	   rawH != m_rawH)
	{
		if(!makeTargets(td, rawW, rawH, why))
		{
			SafeRelease(tex);
			refused++;
			return nullptr;
		}
	}
	ID3D11ShaderResourceView* nullSrv[2] = {nullptr, nullptr};
	ctx->PSSetShaderResources(0, 2, nullSrv);
	ctx->OMSetRenderTargets(0, nullptr, nullptr);
	const float zero[4] = {0, 0, 0, 0};   // ShadowRaw's clear value
	if(q1)
	{
		SafeRelease(tex);
		ctx->ClearRenderTargetView(m_rawRtv, zero);
		drawMasks(ctx, m_rawRtv, rawW, rawH, sm0, period, jobs, true, mesh);
		combineQ1(ctx, in, rawW, rawH);
		drawMasks(ctx, m_outRtv, rawW, rawH, sm0, period, jobs, false, mesh);
		appliedQ1++;
	}
	else
	{
		ctx->CopyResource(m_out, tex);
		SafeRelease(tex);
		ctx->ClearRenderTargetView(m_rawRtv, zero);
		drawMasks(ctx, m_rawRtv, rawW, rawH, sm0, period, jobs, true, mesh);
		resample(ctx, m_rawSrv, rawW, rawH, m_outRtv, m_outDesc.Width, m_outDesc.Height, 2);
		ctx->ClearRenderTargetView(m_rawRtv, zero);
		drawMasks(ctx, m_rawRtv, rawW, rawH, sm0, period, jobs, false, mesh);
		resample(ctx, m_rawSrv, rawW, rawH, m_outRtv, m_outDesc.Width, m_outDesc.Height, 1);
	}
	applied++;
	lastCpuMs = srvrender::QpcToMs(srvrender::Qpc() - q0);
	maxCpuMs = (std::max)(maxCpuMs, lastCpuMs);
	return m_outSrv;
}

}  // namespace srvwonders
