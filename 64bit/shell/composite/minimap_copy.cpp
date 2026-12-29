// minimap_copy.cpp - the EXE's minimap texture as a CopyResource target (epic 0377; ticket 5200 R2, the probe of premise
// M2; ticket 5203 builds the server's copy on part 1). Written 2026-12-01 for this repository (GPL-3.0-or-later).
// Contract and safety rules: minimap_copy.h. How to run the probe and what it found: research/05-graphics-composition/
// minimap-server.md 1.5. Nothing of the EXE is in this file but the view table pattern's few bytes, the same row
// overlay_tap.cpp, shadow_tap.cpp and fow_models.cpp check (D83).
#include "minimap_copy.h"
#include "log_lines.h"   // ticket 5949: how many lines each part may write
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "shell_exe.h"   // the EXE build table (epic 0590): the view table by symbol, its pattern checked per build

// ---- the EXE (addresses from the build table, D202; overlay-system.md 3 for the table) ---------------------------------
// pxw_tex_views: texture handle -> {view, view2, ?}, 12 bytes per handle. The handle bound is overlay_tap.cpp's.
#define MM_VIEWTAB_MAX 0x3000u
#define X(sym, name, text) { sym, name, text },
static const ShellExePat kMmSigs[] = {
	X(VPX_bake_texcreate_viewtab, "texture creation: the view table, 12 bytes per handle", "89 8C 00 R(pxw_tex_views) 89 94 00 R(bake_viewtab_view2)")
};
#undef X
#define MM_NSIGS ((int)(sizeof(kMmSigs) / sizeof(kMmSigs[0])))
static const int kMmNeed[] = { VPX_pxw_tex_views, VPX_bake_texcreate_viewtab, VPX_bake_viewtab_view2 };
#define MM_NNEED ((int)(sizeof(kMmNeed) / sizeof(kMmNeed[0])))

// =====================================================================================================================
// 1. the reusable part
// =====================================================================================================================

// A byte loop under SEH, no memcpy of a wild address (as overlay_tap.cpp's SafeRead).
#if defined(__SANITIZE_ADDRESS__)
__declspec(no_sanitize_address)
#endif
static bool MmSafeRead(uintptr_t a, void* out, size_t n, bool* fault)
{
	if (a < 0x10000 || n == 0 || n > 0x10000 || a + n < a || a + n > 0xFFFF0000u) return false;
	__try
	{
		volatile const unsigned char* s = (volatile const unsigned char*)a;
		unsigned char* d = (unsigned char*)out;
		for (size_t i = 0; i < n; ++i) d[i] = s[i];
		return true;
	}
	__except (EXCEPTION_EXECUTE_HANDLER)
	{
		*fault = true;
		return false;
	}
}

bool MinimapCopy_MakeRefs(ID3D11Device* dev, MinimapViewRefs* refs)
{
	memset(refs, 0, sizeof(*refs));
	if (!dev) return false;
	D3D11_TEXTURE2D_DESC d = {};
	d.Width = d.Height = 4; d.MipLevels = 1; d.ArraySize = 1; d.Format = DXGI_FORMAT_R8G8B8A8_UNORM; d.SampleDesc.Count = 1;
	d.Usage = D3D11_USAGE_DEFAULT; d.BindFlags = D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_RENDER_TARGET;
	ID3D11Texture2D* t = nullptr; ID3D11ShaderResourceView* s = nullptr; ID3D11RenderTargetView* r = nullptr;
	const bool ok = SUCCEEDED(dev->CreateTexture2D(&d, nullptr, &t)) && SUCCEEDED(dev->CreateShaderResourceView(t, nullptr, &s)) &&
		SUCCEEDED(dev->CreateRenderTargetView(t, nullptr, &r));
	if (ok) { refs->dev = dev; refs->vt[0] = *(uintptr_t*)t; refs->vt[1] = *(uintptr_t*)s; refs->vt[2] = *(uintptr_t*)r; }
	if (r) r->Release();
	if (s) s->Release();
	if (t) t->Release();
	return ok;
}

// The object of a table word -> its texture, under SEH (the object may be stale). kind: MMV_TEXTURE or a view's kind.
struct MmObjOut { ID3D11Texture2D* tex; uint32_t viewFormat; ID3D11Device* dev; };
static bool MmTextureOf(uintptr_t obj, int kind, MmObjOut* o)
{
	o->tex = nullptr; o->viewFormat = 0; o->dev = nullptr;
	__try
	{
		IUnknown* u = (IUnknown*)obj;
		if (kind == MMV_TEXTURE)
		{
			if (FAILED(u->QueryInterface(__uuidof(ID3D11Texture2D), (void**)&o->tex))) o->tex = nullptr;
		}
		else
		{
			ID3D11View* v = nullptr;
			if (SUCCEEDED(u->QueryInterface(__uuidof(ID3D11View), (void**)&v)) && v)
			{
				ID3D11ShaderResourceView* srv = nullptr;
				ID3D11RenderTargetView* rtv = nullptr;
				if (kind == MMV_SRV && SUCCEEDED(u->QueryInterface(__uuidof(ID3D11ShaderResourceView), (void**)&srv)) && srv)
				{
					D3D11_SHADER_RESOURCE_VIEW_DESC sd; srv->GetDesc(&sd); o->viewFormat = (uint32_t)sd.Format; srv->Release();
				}
				else if (kind == MMV_RTV && SUCCEEDED(u->QueryInterface(__uuidof(ID3D11RenderTargetView), (void**)&rtv)) && rtv)
				{
					D3D11_RENDER_TARGET_VIEW_DESC rd; rtv->GetDesc(&rd); o->viewFormat = (uint32_t)rd.Format; rtv->Release();
				}
				ID3D11Resource* r = nullptr;
				v->GetResource(&r);
				v->Release();
				if (r)
				{
					if (FAILED(r->QueryInterface(__uuidof(ID3D11Texture2D), (void**)&o->tex))) o->tex = nullptr;
					r->Release();
				}
			}
		}
		if (o->tex) o->tex->GetDevice(&o->dev);
		return true;
	}
	__except (EXCEPTION_EXECUTE_HANDLER)
	{
		o->tex = nullptr;   // a reference taken before the fault is leaked rather than released on a broken object
		o->dev = nullptr;
		return false;
	}
}

// IUnknown identity of two COM objects (a device may be handed out through another interface pointer).
static bool SameObject(IUnknown* a, IUnknown* b)
{
	if (a == b) return true;
	if (!a || !b) return false;
	IUnknown* ua = nullptr; IUnknown* ub = nullptr;
	a->QueryInterface(__uuidof(IUnknown), (void**)&ua);
	b->QueryInterface(__uuidof(IUnknown), (void**)&ub);
	const bool same = ua && ua == ub;
	if (ua) ua->Release();
	if (ub) ub->Release();
	return same;
}

uint32_t MinimapCopy_Resolve(const MinimapViewRefs& refs, uintptr_t viewTab, uint32_t viewMax, uint32_t handle,
                             MinimapTarget* out, char* why, size_t whyN)
{
	memset(out, 0, sizeof(*out));
	out->handle = handle; out->word = -1;
	if (!handle || handle >= viewMax)
	{
		_snprintf_s(why, whyN, _TRUNCATE, "handle %u is not a view table index (1..%u)", handle, viewMax ? viewMax - 1 : 0);
		return MMR_NO_HANDLE;
	}
	bool fault = false;
	uint32_t ent[2] = {};
	if (!MmSafeRead(viewTab + 12u * handle, ent, 8, &fault))
	{
		_snprintf_s(why, whyN, _TRUNCATE, "the view table entry of handle %u is unreadable%s", handle, fault ? " (fault)" : "");
		return MMR_UNREADABLE;
	}
	out->entry[0] = ent[0]; out->entry[1] = ent[1];
	for (int k = 0; k < 2; ++k)
	{
		if (!ent[k]) continue;
		uintptr_t vt = 0;
		fault = false;
		if (!MmSafeRead(ent[k], &vt, sizeof(vt), &fault))
		{
			if (fault) { _snprintf_s(why, whyN, _TRUNCATE, "fault reading the object 0x%08X of handle %u", ent[k], handle); return MMR_FAULT; }
			continue;
		}
		const int kind = vt == refs.vt[0] ? MMV_TEXTURE : vt == refs.vt[1] ? MMV_SRV : vt == refs.vt[2] ? MMV_RTV : MMV_NONE;
		if (kind == MMV_NONE) continue;
		MmObjOut o;
		if (!MmTextureOf(ent[k], kind, &o)) { _snprintf_s(why, whyN, _TRUNCATE, "fault in the object 0x%08X of handle %u", ent[k], handle); return MMR_FAULT; }
		if (!o.tex) continue;
		const bool sameDev = refs.dev && SameObject(o.dev, refs.dev);
		if (o.dev) o.dev->Release();
		if (!sameDev)
		{
			o.tex->Release();
			_snprintf_s(why, whyN, _TRUNCATE, "handle %u: the texture belongs to another device", handle);
			return MMR_OTHER_DEVICE;
		}
		out->tex = o.tex; out->word = k; out->viewKind = kind; out->viewFormat = o.viewFormat;
		o.tex->GetDesc(&out->desc);
		return MMR_OK;
	}
	_snprintf_s(why, whyN, _TRUNCATE, "handle %u: no D3D11 view or texture in its table entry (%08X %08X; a debugging layer such "
		"as RenderDoc wraps them)", handle, ent[0], ent[1]);
	return MMR_NO_VIEW;
}

void MinimapCopy_Release(MinimapTarget* t)
{
	if (t->tex) t->tex->Release();
	memset(t, 0, sizeof(*t));
	t->word = -1;
}

static bool IsDepthFormat(DXGI_FORMAT f)
{
	return f == DXGI_FORMAT_D32_FLOAT_S8X24_UINT || f == DXGI_FORMAT_D32_FLOAT || f == DXGI_FORMAT_D24_UNORM_S8_UINT ||
		f == DXGI_FORMAT_D16_UNORM;
}

bool MinimapCopy_Copyable(const D3D11_TEXTURE2D_DESC& d, char* why, size_t whyN)
{
	if (d.Usage == D3D11_USAGE_IMMUTABLE) { _snprintf_s(why, whyN, _TRUNCATE, "usage IMMUTABLE: never a copy destination"); return false; }
	if (d.Usage == D3D11_USAGE_DYNAMIC) { _snprintf_s(why, whyN, _TRUNCATE, "usage DYNAMIC: the GPU cannot write it (Map only)"); return false; }
	if (d.SampleDesc.Count != 1) { _snprintf_s(why, whyN, _TRUNCATE, "multisampled (%u samples)", d.SampleDesc.Count); return false; }
	if ((d.BindFlags & D3D11_BIND_DEPTH_STENCIL) || IsDepthFormat(d.Format)) { _snprintf_s(why, whyN, _TRUNCATE, "a depth-stencil texture"); return false; }
	if (!d.Width || !d.Height || !d.MipLevels || !d.ArraySize) { _snprintf_s(why, whyN, _TRUNCATE, "an empty description"); return false; }
	if (why && whyN) why[0] = 0;
	return true;
}

D3D11_TEXTURE2D_DESC MinimapCopy_SourceDesc(const D3D11_TEXTURE2D_DESC& d)
{
	D3D11_TEXTURE2D_DESC s = d;
	s.SampleDesc.Count = 1; s.SampleDesc.Quality = 0;
	s.Usage = D3D11_USAGE_DEFAULT; s.BindFlags = D3D11_BIND_SHADER_RESOURCE; s.CPUAccessFlags = 0; s.MiscFlags = 0;
	return s;
}

bool MinimapCopy_SourceFits(const D3D11_TEXTURE2D_DESC& t, const D3D11_TEXTURE2D_DESC& s, char* why, size_t whyN)
{
	if (t.Width != s.Width || t.Height != s.Height || t.MipLevels != s.MipLevels || t.ArraySize != s.ArraySize ||
	    t.SampleDesc.Count != s.SampleDesc.Count || t.Format != s.Format)
	{
		_snprintf_s(why, whyN, _TRUNCATE, "the source is %u x %u, mips %u, array %u, samples %u, format %u; the target %u x %u, "
			"mips %u, array %u, samples %u, format %u", s.Width, s.Height, s.MipLevels, s.ArraySize, s.SampleDesc.Count, s.Format,
			t.Width, t.Height, t.MipLevels, t.ArraySize, t.SampleDesc.Count, t.Format);
		return false;
	}
	if (why && whyN) why[0] = 0;
	return true;
}

static bool MmCopy(ID3D11DeviceContext* ctx, ID3D11Texture2D* dst, ID3D11Texture2D* src, DWORD* code)
{
	__try { ctx->CopyResource(dst, src); return true; }
	__except (EXCEPTION_EXECUTE_HANDLER) { *code = GetExceptionCode(); return false; }
}

bool MinimapCopy_CopyInto(ID3D11DeviceContext* ctx, const MinimapTarget& t, ID3D11Texture2D* src, char* why, size_t whyN)
{
	if (!ctx || !t.tex || !src) { _snprintf_s(why, whyN, _TRUNCATE, "no context, target or source"); return false; }
	D3D11_TEXTURE2D_DESC sd; src->GetDesc(&sd);
	if (!MinimapCopy_SourceFits(t.desc, sd, why, whyN)) return false;
	DWORD code = 0;
	if (!MmCopy(ctx, t.tex, src, &code)) { _snprintf_s(why, whyN, _TRUNCATE, "exception 0x%08X in CopyResource", code); return false; }
	return true;
}

void MinimapCopy_DescText(const D3D11_TEXTURE2D_DESC& d, char* out, size_t n)
{
	_snprintf_s(out, n, _TRUNCATE, "%u x %u, mips %u, array %u, format %u, samples %u/%u, usage %u, bind 0x%X, cpu 0x%X, misc 0x%X",
		d.Width, d.Height, d.MipLevels, d.ArraySize, (unsigned)d.Format, d.SampleDesc.Count, d.SampleDesc.Quality,
		(unsigned)d.Usage, d.BindFlags, d.CPUAccessFlags, d.MiscFlags);
}

const char* MinimapCopy_ViewKindName(int kind)
{
	switch (kind)
	{
	case MMV_SRV: return "shader resource view";
	case MMV_RTV: return "render target view";
	case MMV_TEXTURE: return "texture";
	default: return "none";
	}
}

bool MinimapCopy_ReadBlock(const VPShellHeader* hdr, VPShellMinimap* out)
{
	if (!hdr) return false;
	const VPShellMinimap* b = VPSHELL_MINIMAP(hdr);
	for (int tries = 0; tries < 4; ++tries)
	{
		const uint32_t s0 = b->seq;
		if (s0 == 0) return false;
		if (s0 & 1) { YieldProcessor(); continue; }
		MemoryBarrier();
		memcpy(out, (const void*)b, sizeof(*out));
		MemoryBarrier();
		if (b->seq == s0 && out->seq == s0) return out->version == VPSHELL_MINIMAP_VERSION;
	}
	return false;
}

// =====================================================================================================================
// 2. the probe
// =====================================================================================================================
static int g_state = MMP_OFF;
static bool g_started;                 // the EXE checks ran (or the test table was taken) in this process
static uintptr_t g_viewTab;
static uint32_t g_viewMax;
static uintptr_t g_testTab;            // MinimapProbe_TestViewTable
static uint32_t g_testMax;
static MinimapViewRefs g_refs;
static MinimapTarget g_t = { 0, { 0, 0 }, -1, 0, 0, nullptr, {} };
static ID3D11Texture2D* g_pattern;
static D3D11_TEXTURE2D_DESC g_patternDesc;
static uint32_t g_seenSeq;             // the block sequence acted on last (0 = none)
static uint32_t g_loadGen;             // its load generation
static bool g_haveTarget;
static MinimapProbeStats g_st;
static void (*g_log)(const char*, ...);
static vplines::ModuleLog g_lines = { "minimap_probe", 400 };
static double g_qpcMs;
static int64_t g_lastCopyLogQpc;
static uint64_t g_copiesAtLog;

#define MLOG(...) do { if (g_lines.Ordinary(g_log)) g_log(__VA_ARGS__); } while (0)

static void Loud(const char* fmt, ...)
{
	char b[600];
	va_list a; va_start(a, fmt); _vsnprintf_s(b, sizeof(b), _TRUNCATE, fmt, a); va_end(a);
	g_st.loudLines++;
	g_lines.Loud(g_log, (double)GetTickCount64(), "minimap_probe: LOUD: %s", b);
}

static void DropTarget()
{
	MinimapCopy_Release(&g_t);
	g_haveTarget = false;
}

static void DropAll()
{
	DropTarget();
	if (g_pattern) { g_pattern->Release(); g_pattern = nullptr; }
	memset(&g_patternDesc, 0, sizeof(g_patternDesc));
	memset(&g_refs, 0, sizeof(g_refs));
}

// A failure: one LOUD line, the probe stays off until a block of another load generation.
static void OffForLoad(const char* fmt, ...)
{
	char b[500];
	va_list a; va_start(a, fmt); _vsnprintf_s(b, sizeof(b), _TRUNCATE, fmt, a); va_end(a);
	Loud("%s - the probe is off until the next load (load gen %u)", b, g_loadGen);
	DropTarget();
	g_state = MMP_LOAD_OFF;
}

uint32_t MinimapProbe_PatternTexel(uint32_t x, uint32_t y, uint32_t w, uint32_t h)
{
	if (x == 0 || y == 0 || x + 1 >= w || y + 1 >= h) return 0xFF0000FFu;          // the 1-px red border
	const uint32_t cx = w >= 8 ? x * 8u / w : x, cy = h >= 8 ? y * 8u / h : y;
	if (cx == 0 && cy == 0) return 0xFF00C800u;                                     // green top-left cell: orientation
	return ((cx + cy) & 1u) ? 0xFFC83C28u : 0xFFE6E6E6u;                          // blue (40, 60, 200) / light grey
}

static bool IsRgba8(DXGI_FORMAT f) { return f >= DXGI_FORMAT_R8G8B8A8_TYPELESS && f <= DXGI_FORMAT_R8G8B8A8_SINT; }
static bool IsBgra8(DXGI_FORMAT f)
{
	return f == DXGI_FORMAT_B8G8R8A8_UNORM || f == DXGI_FORMAT_B8G8R8X8_UNORM || f == DXGI_FORMAT_B8G8R8A8_TYPELESS ||
		f == DXGI_FORMAT_B8G8R8A8_UNORM_SRGB || f == DXGI_FORMAT_B8G8R8X8_TYPELESS || f == DXGI_FORMAT_B8G8R8X8_UNORM_SRGB;
}

// The pattern texture for target d (every mip and array slice: the pattern at that mip's size). Null with why.
static ID3D11Texture2D* MakePattern(ID3D11Device* dev, const D3D11_TEXTURE2D_DESC& d, char* why, size_t whyN)
{
	const bool bgra = IsBgra8(d.Format);
	if (!IsRgba8(d.Format) && !bgra)
	{
		_snprintf_s(why, whyN, _TRUNCATE, "format %u: the test pattern is written for R8G8B8A8 and B8G8R8A8 only", (unsigned)d.Format);
		return nullptr;
	}
	if (d.MipLevels > 16 || d.ArraySize > 64 || d.Width > 4096 || d.Height > 4096)
	{
		_snprintf_s(why, whyN, _TRUNCATE, "%u x %u, %u mips, array %u: larger than the probe's pattern", d.Width, d.Height, d.MipLevels, d.ArraySize);
		return nullptr;
	}
	const D3D11_TEXTURE2D_DESC s = MinimapCopy_SourceDesc(d);
	const uint32_t subs = s.MipLevels * s.ArraySize;
	D3D11_SUBRESOURCE_DATA* sd = (D3D11_SUBRESOURCE_DATA*)calloc(subs, sizeof(D3D11_SUBRESOURCE_DATA));
	uint32_t** px = (uint32_t**)calloc(s.MipLevels, sizeof(uint32_t*));
	bool ok = sd && px;
	for (uint32_t m = 0; ok && m < s.MipLevels; ++m)
	{
		const uint32_t w = s.Width >> m ? s.Width >> m : 1, h = s.Height >> m ? s.Height >> m : 1;
		px[m] = (uint32_t*)malloc((size_t)w * h * 4);
		if (!px[m]) { ok = false; break; }
		for (uint32_t y = 0; y < h; ++y)
			for (uint32_t x = 0; x < w; ++x)
			{
				uint32_t c = MinimapProbe_PatternTexel(x, y, w, h);
				if (bgra) c = (c & 0xFF00FF00u) | ((c & 0xFFu) << 16) | ((c >> 16) & 0xFFu);   // R and B swapped
				px[m][y * w + x] = c;
			}
		for (uint32_t a = 0; a < s.ArraySize; ++a)
		{
			D3D11_SUBRESOURCE_DATA& e = sd[D3D11CalcSubresource(m, a, s.MipLevels)];
			e.pSysMem = px[m]; e.SysMemPitch = w * 4;
		}
	}
	ID3D11Texture2D* t = nullptr;
	HRESULT hr = E_OUTOFMEMORY;
	if (ok) hr = dev->CreateTexture2D(&s, sd, &t);
	if (px) for (uint32_t m = 0; m < s.MipLevels; ++m) free(px[m]);
	free(px); free(sd);
	if (FAILED(hr) || !t) { _snprintf_s(why, whyN, _TRUNCATE, "CreateTexture2D of the pattern failed 0x%08X", (unsigned)hr); return nullptr; }
	return t;
}

uintptr_t MinimapProbe_ExeViewTable(uint32_t base, char* why, size_t whyN)
{
	const int build = ShellExeResolve(base, kMmNeed, MM_NNEED, why, whyN);
	if (build < 0) return 0;
	if (!ShellExeCheck(build, base, kMmSigs, MM_NSIGS, why, whyN)) return 0;
	return ShellExeAddr(build, VPX_pxw_tex_views, base);
}

uint32_t MinimapProbe_ImageBytes(int build) { return ShellExeSpan(build, kMmSigs, MM_NSIGS); }

bool MinimapProbe_WritePatterns(int build, uint32_t base, uint32_t imageBytes, int broken)
{
	return ShellExeLay(build, base, imageBytes, kMmSigs, MM_NSIGS, broken);
}

void MinimapProbe_TestViewTable(uintptr_t viewTab, uint32_t viewMax)
{
	g_testTab = viewTab; g_testMax = viewMax;
	g_started = false;   // the next Present takes the table
	if (g_state == MMP_FAILED) g_state = MMP_OFF;
}

MinimapProbeStats MinimapProbe_Stats() { MinimapProbeStats s = g_st; s.state = g_state; return s; }

// The table to read: the test table, or the EXE's after its checks (once per process; a refusal is final).
static bool Start(const MinimapProbeEnv& env)
{
	g_started = true;
	if (g_testTab)
	{
		g_viewTab = g_testTab; g_viewMax = g_testMax;
		MLOG("minimap_probe: TEST: a synthetic view table in this process (%u handles), the EXE is not read", g_viewMax);
		return true;
	}
	if (env.exeValidated <= 0 || !env.exeBase)
	{
		Loud("REFUSED: the composite did not validate the EXE image - the probe never reads it (off for this process)");
		g_state = MMP_FAILED;
		return false;
	}
	char why[300] = "";
	g_viewTab = MinimapProbe_ExeViewTable(env.exeBase, why, sizeof(why));
	if (!g_viewTab)
	{
		Loud("REFUSED: %s - the probe never reads this EXE (off for this process)", why);
		g_state = MMP_FAILED;
		return false;
	}
	g_viewMax = MM_VIEWTAB_MAX;
	MLOG("minimap_probe: EXE pattern matches (%d): the view table is read through the build table", MM_NSIGS);
	return true;
}

// A new block sequence: resolve its handle and log the texture (one line), make the pattern with probe 2.
static void OnBlock(const MinimapProbeEnv& env, const VPShellMinimap& b)
{
	g_st.blocksSeen++;
	DropTarget();
	if (!g_refs.dev || g_refs.dev != env.dev)
	{
		if (!MinimapCopy_MakeRefs(env.dev, &g_refs)) { OffForLoad("D3D11 reference objects could not be made on the EXE's device"); return; }
		if (g_pattern) { g_pattern->Release(); g_pattern = nullptr; }
	}
	char why[400] = "";
	const uint32_t r = MinimapCopy_Resolve(g_refs, g_viewTab, g_viewMax, b.handle, &g_t, why, sizeof(why));
	g_st.handle = b.handle;
	if (r != MMR_OK)
	{
		g_st.resolveFailures++;
		OffForLoad("broadcast %u (load gen %u, block seq %u): handle %u, %u x %u, paddingX %d: NOT resolved (%u): %s", b.broadcasts,
			b.loadGen, b.seq, b.handle, b.width, b.height, b.paddingX, r, why);
		return;
	}
	g_st.resolved++;
	char desc[200]; MinimapCopy_DescText(g_t.desc, desc, sizeof(desc));
	char cwhy[160] = "";
	const bool copyable = MinimapCopy_Copyable(g_t.desc, cwhy, sizeof(cwhy));
	g_st.copyable = copyable ? 1 : 0;
	const bool sizeOk = g_t.desc.Width == b.width && g_t.desc.Height == b.height;
	MLOG("minimap_probe: broadcast %u (load gen %u, block seq %u): handle %u, %u x %u, paddingX %d -> view table words %08X %08X, "
		"word %d a %s (view format %u), texture %s; CopyResource %s%s; size %s the broadcast", b.broadcasts, b.loadGen, b.seq,
		b.handle, b.width, b.height, b.paddingX, g_t.entry[0], g_t.entry[1], g_t.word, MinimapCopy_ViewKindName(g_t.viewKind),
		g_t.viewFormat, desc, copyable ? "ALLOWED (from a DEFAULT-usage source of the same description)" : "NOT allowed: ",
		copyable ? "" : cwhy, sizeOk ? "equals" : "DIFFERS FROM");
	if (!sizeOk) { OffForLoad("the texture of handle %u is %u x %u, the broadcast says %u x %u", b.handle, g_t.desc.Width, g_t.desc.Height, b.width, b.height); return; }
	if (!copyable) { OffForLoad("CopyResource may not write the texture of handle %u: %s", b.handle, cwhy); return; }
	g_haveTarget = true;
}

// minimap_probe=2: the pattern for the current target (made at the first Present that needs it, again when the target's
// description changed; a change of minimap_probe from 1 to 2 takes effect at the next Present).
static bool EnsurePattern(const MinimapProbeEnv& env)
{
	const D3D11_TEXTURE2D_DESC sdesc = MinimapCopy_SourceDesc(g_t.desc);
	if (g_pattern && memcmp(&sdesc, &g_patternDesc, sizeof(sdesc)) != 0) { g_pattern->Release(); g_pattern = nullptr; }
	if (g_pattern) return true;
	char why[300] = "";
	g_pattern = MakePattern(env.dev, g_t.desc, why, sizeof(why));
	if (!g_pattern) { OffForLoad("no test pattern: %s", why); return false; }
	g_patternDesc = sdesc;
	MLOG("minimap_probe: test pattern made (%u x %u, %u mips: an 8 x 8 checker of light grey and blue, the top-left cell green, "
		"a 1-px red border); copied into handle %u at every Present", sdesc.Width, sdesc.Height, sdesc.MipLevels, g_t.handle);
	return true;
}

static void Work(const MinimapProbeEnv& env)
{
	VPShellMinimap b;
	if (MinimapCopy_ReadBlock(env.hdr, &b) && b.seq != g_seenSeq)
	{
		g_seenSeq = b.seq;
		if (b.loadGen != g_loadGen || g_st.blocksSeen == 0)
		{
			if (g_state == MMP_LOAD_OFF) MLOG("minimap_probe: load gen %u -> %u: on again", g_loadGen, b.loadGen);
			g_loadGen = b.loadGen; g_st.loadGen = b.loadGen;
			if (g_state == MMP_LOAD_OFF) g_state = MMP_RUN;
		}
		if (g_state == MMP_RUN) OnBlock(env, b);
	}
	if (g_state != MMP_RUN || env.probe < 2 || !g_haveTarget || !EnsurePattern(env)) return;
	char why[300] = "";
	if (!MinimapCopy_CopyInto(env.ctx, g_t, g_pattern, why, sizeof(why))) { OffForLoad("copy %llu failed: %s", (unsigned long long)g_st.copies + 1, why); return; }
	g_st.copies++;
	LARGE_INTEGER q; QueryPerformanceCounter(&q);
	if (g_st.copies == 1 || (q.QuadPart - g_lastCopyLogQpc) * g_qpcMs >= 60000.0)
	{
		MLOG("minimap_probe: %llu copies of the test pattern into handle %u (%llu since the last line)", (unsigned long long)g_st.copies,
			g_t.handle, (unsigned long long)(g_st.copies - g_copiesAtLog));
		g_lastCopyLogQpc = q.QuadPart; g_copiesAtLog = g_st.copies;
	}
}

static bool SafeWork(const MinimapProbeEnv& env, DWORD* code)
{
	__try { Work(env); return true; }
	__except (EXCEPTION_EXECUTE_HANDLER) { *code = GetExceptionCode(); return false; }
}

void MinimapProbe_OnPresent(const MinimapProbeEnv& env)
{
	if (!env.probe)
	{
		if (g_state != MMP_OFF && g_state != MMP_FAILED)
		{
			if (env.log) env.log("minimap_probe: off (minimap_probe=0) after %llu copies; target and pattern released", (unsigned long long)g_st.copies);
			DropAll();
			g_state = MMP_OFF;
			g_seenSeq = 0;
		}
		return;
	}
	g_log = env.log;
	if (!g_qpcMs) { LARGE_INTEGER f; QueryPerformanceFrequency(&f); g_qpcMs = 1000.0 / (double)f.QuadPart; }
	if (g_state == MMP_FAILED || !env.dev || !env.ctx || !env.hdr) return;
	if (g_state == MMP_OFF)
	{
		MLOG("minimap_probe: on (minimap_probe=%d, TEST ONLY, ticket 5200): %s", env.probe,
			env.probe >= 2 ? "resolve and log the minimap texture, copy the test pattern into it at every Present" : "resolve and log the minimap texture");
		g_state = MMP_RUN;
	}
	if (!g_started && !Start(env)) return;
	DWORD code = 0;
	if (!SafeWork(env, &code))
	{
		DropTarget();
		Loud("exception 0x%08X in the per-Present work - the probe is off until the next load (load gen %u)", code, g_loadGen);
		g_state = MMP_LOAD_OFF;
	}
}

void MinimapProbe_Shutdown(const char* why)
{
	g_lines.End(g_log);
	if (!g_t.tex && !g_pattern && !g_refs.dev) return;
	MLOG("minimap_probe: target and pattern released (%s); the next Present resolves the current block again", why ? why : "");
	DropAll();
	g_seenSeq = 0;
}

// =====================================================================================================================
// 3. the server's minimap copy (ticket 5203)
// =====================================================================================================================
bool MinimapCopy_SameRgba8Family(uint32_t a, uint32_t b)
{
	return IsRgba8((DXGI_FORMAT)a) && IsRgba8((DXGI_FORMAT)b);
}

namespace
{
struct MmsState
{
	bool started;                     // the view table was taken (or refused) in this process
	bool refused;                     // the EXE was refused: this part never reads it
	uintptr_t viewTab;
	uint32_t viewMax;
	MinimapViewRefs refs;
	MinimapTarget t;
	bool haveTarget;
	uint32_t blockSeq;                // the broadcast block's seq the target was resolved for
	uint32_t loadGen;
	uint32_t failedLoadGen;           // FAILED for this load generation (0 none)
	uint32_t failedEpoch;             // ... or for this server epoch
	uint32_t failedPid;
	ID3D11Texture2D* src[VPSHELL_MMLIVE_SLOTS];
	IDXGIKeyedMutex* km[VPSHELL_MMLIVE_SLOTS];
	uint32_t srcPid, srcEpoch;
	uint32_t openRetry;               // Presents until the next open try after a failure
	uint64_t copiedSeq;               // the server's picSeq copied last (0 none)
	uint32_t copiedPulses;            // the proxy's pulse count at the last copy
	uint32_t copiedLosses;            // the proxy's liveLosses at the last copy made while its bit was cleared
	bool bitSetSeen;                  // a Present saw the proxy's bit set (bitCleared 0) since the last such copy
	bool copiedThisLoad;
	bool lastCopyOk;
	MinimapServerStats st;
	void (*log)(const char*, ...);
	vplines::ModuleLog lines = { "minimap_server", 300 };
	double msPerTick;
};
MmsState g_ms;

#define MSLOG(...) do { if (g_ms.lines.Ordinary(g_ms.log)) g_ms.log(__VA_ARGS__); } while (0)

void MsLoud(const char* fmt, ...)
{
	g_ms.st.loudLines++;
	char b[600];
	va_list a; va_start(a, fmt); _vsnprintf_s(b, sizeof(b), _TRUNCATE, fmt, a); va_end(a);
	g_ms.lines.Loud(g_ms.log, (double)GetTickCount64(), "minimap_server: LOUD: %s", b);
}

void MsCloseSources()
{
	for (uint32_t i = 0; i < VPSHELL_MMLIVE_SLOTS; ++i)
	{
		if (g_ms.km[i]) { g_ms.km[i]->Release(); g_ms.km[i] = nullptr; }
		if (g_ms.src[i]) { g_ms.src[i]->Release(); g_ms.src[i] = nullptr; }
	}
	g_ms.srcPid = g_ms.srcEpoch = 0;
}

void MsDropTarget()
{
	MinimapCopy_Release(&g_ms.t);
	g_ms.haveTarget = false;
	g_ms.blockSeq = 0;
}

struct ServerPart
{
	uint32_t pid, state, epoch, width, height, format, newestSlot, picLoadGen;
	uint64_t picSeq;
};
bool MsReadServer(const VPShellMinimapLive* L, ServerPart* s)
{
	for (int i = 0; i < 4; ++i)
	{
		const uint32_t s0 = L->seqS;
		if (s0 == 0) return false;
		if (s0 & 1) { YieldProcessor(); continue; }
		MemoryBarrier();
		s->pid = L->serverPid; s->state = L->state; s->epoch = L->epoch; s->width = L->width; s->height = L->height;
		s->format = L->dxgiFormat; s->newestSlot = L->newestSlot; s->picLoadGen = L->picLoadGen; s->picSeq = L->picSeq;
		MemoryBarrier();
		if (L->seqS == s0) return true;
	}
	return false;
}

void MsPublish(VPShellMinimapLive* L, int state, const ServerPart& s)
{
	g_ms.st.copyState = state;
	L->copyState = (uint32_t)state;
	L->ackServerPid = s.pid;
	L->ackEpoch = s.epoch;
	L->ackLoadGen = g_ms.loadGen;
	L->copies = (uint32_t)g_ms.st.copies;
	L->copyFailures = g_ms.st.copyFailures;
	L->ackPicSeqLo = (uint32_t)g_ms.copiedSeq;
	if (state == VPMMC_LIVE)
	{
		LARGE_INTEGER q; QueryPerformanceCounter(&q);
		InterlockedExchange64(&L->liveQpc, q.QuadPart);
	}
}

bool MsStart(const MinimapServerEnv& env)
{
	g_ms.started = true;
	if (g_testTab)
	{
		g_ms.viewTab = g_testTab; g_ms.viewMax = g_testMax;
		MSLOG("minimap_server: TEST: a synthetic view table in this process (%u handles), the EXE is not read", g_ms.viewMax);
		return true;
	}
	if (env.exeValidated <= 0 || !env.exeBase)
	{
		g_ms.refused = true;
		MsLoud("REFUSED: the composite did not validate the EXE image: the server's minimap is never copied (the EXE draws its own)");
		return false;
	}
	char why[300] = "";
	g_ms.viewTab = MinimapProbe_ExeViewTable(env.exeBase, why, sizeof(why));
	if (!g_ms.viewTab)
	{
		g_ms.refused = true;
		MsLoud("REFUSED: %s: the server's minimap is never copied in this process (the EXE draws its own)", why);
		return false;
	}
	g_ms.viewMax = MM_VIEWTAB_MAX;
	MSLOG("minimap_server: on: the EXE's minimap texture is found through the view table (pattern matches); the server's "
	      "picture is copied into it at Present (ticket 5203)");
	return true;
}

// The target of the block (a new block seq or load generation): resolved and checked against the server's size and format.
bool MsResolve(const MinimapServerEnv& env, const VPShellMinimap& b, const ServerPart& s)
{
	MsDropTarget();
	if (!g_ms.refs.dev || g_ms.refs.dev != env.dev)
	{
		if (!MinimapCopy_MakeRefs(env.dev, &g_ms.refs)) { MsLoud("D3D11 reference objects could not be made on the EXE's device"); return false; }
	}
	char why[400] = "";
	g_ms.st.resolves++;
	const uint32_t r = MinimapCopy_Resolve(g_ms.refs, g_ms.viewTab, g_ms.viewMax, b.handle, &g_ms.t, why, sizeof(why));
	if (r != MMR_OK)
	{
		g_ms.st.resolveFailures++;
		MsLoud("broadcast %u (load gen %u): handle %u NOT resolved (%u): %s", b.broadcasts, b.loadGen, b.handle, r, why);
		return false;
	}
	char cwhy[160] = "";
	if (!MinimapCopy_Copyable(g_ms.t.desc, cwhy, sizeof(cwhy)))
	{
		MsLoud("CopyResource may not write the texture of handle %u: %s", b.handle, cwhy);
		MsDropTarget();
		return false;
	}
	if (g_ms.t.desc.Width != s.width || g_ms.t.desc.Height != s.height || g_ms.t.desc.MipLevels != 1 || g_ms.t.desc.ArraySize != 1 ||
	    !MinimapCopy_SameRgba8Family(g_ms.t.desc.Format, s.format))
	{
		char d[200]; MinimapCopy_DescText(g_ms.t.desc, d, sizeof(d));
		MsLoud("the EXE's minimap texture (%s) does not take the server's %u x %u format %u", d, s.width, s.height, s.format);
		MsDropTarget();
		return false;
	}
	g_ms.haveTarget = true;
	g_ms.blockSeq = b.seq;
	char d[200]; MinimapCopy_DescText(g_ms.t.desc, d, sizeof(d));
	MSLOG("minimap_server: broadcast %u (load gen %u): handle %u resolved, %s; the server's %u x %u pictures are copied into it",
	      b.broadcasts, b.loadGen, b.handle, d, s.width, s.height);
	return true;
}

bool MsOpen(const MinimapServerEnv& env, const ServerPart& s)
{
	MsCloseSources();
	if (!env.dev1) { MsLoud("no ID3D11Device1 on the EXE's device: the server's textures cannot be opened"); return false; }
	for (uint32_t i = 0; i < VPSHELL_MMLIVE_SLOTS; ++i)
	{
		wchar_t name[96];
		_snwprintf_s(name, 96, _TRUNCATE, VPSHELL_MMLIVE_TEXTURE_FMT, s.pid, s.epoch, i);
		g_ms.st.opens++;
		HRESULT hr = env.dev1->OpenSharedResourceByName(name, DXGI_SHARED_RESOURCE_READ | DXGI_SHARED_RESOURCE_WRITE,
			__uuidof(ID3D11Texture2D), (void**)&g_ms.src[i]);
		if (FAILED(hr) || !g_ms.src[i])
		{
			g_ms.src[i] = nullptr;
			g_ms.st.openFailures++;
			MsLoud("OpenSharedResourceByName('%ls') failed 0x%08X", name, (unsigned)hr);
			MsCloseSources();
			return false;
		}
		hr = g_ms.src[i]->QueryInterface(__uuidof(IDXGIKeyedMutex), (void**)&g_ms.km[i]);
		if (FAILED(hr) || !g_ms.km[i])
		{
			g_ms.km[i] = nullptr;
			g_ms.st.openFailures++;
			MsLoud("the server's texture '%ls' has no keyed mutex (0x%08X)", name, (unsigned)hr);
			MsCloseSources();
			return false;
		}
	}
	g_ms.srcPid = s.pid;
	g_ms.srcEpoch = s.epoch;
	MSLOG("minimap_server: the server's two textures opened (server pid %u, epoch %u)", s.pid, s.epoch);
	return true;
}

// One copy of slot `slot` into the target under its keyed mutex (key 1 held for the copy, released as 1). 1 done, 0 busy
// (the server holds it: retried at the next Present), -1 failed.
int MsCopy(const MinimapServerEnv& env, uint32_t slot)
{
	IDXGIKeyedMutex* km = g_ms.km[slot];
	HRESULT hr = km->AcquireSync(1, 0);
	if (hr == (HRESULT)WAIT_TIMEOUT) { g_ms.st.busy++; return 0; }
	if (FAILED(hr)) { g_ms.st.copyFailures++; MsLoud("AcquireSync(1) of slot %u failed 0x%08X", slot, (unsigned)hr); return -1; }
	char why[300] = "";
	D3D11_TEXTURE2D_DESC sd; g_ms.src[slot]->GetDesc(&sd);
	bool ok = false;
	if (sd.Width != g_ms.t.desc.Width || sd.Height != g_ms.t.desc.Height || sd.MipLevels != g_ms.t.desc.MipLevels ||
	    sd.ArraySize != 1 || sd.SampleDesc.Count != 1 || !MinimapCopy_SameRgba8Family(sd.Format, g_ms.t.desc.Format))
		_snprintf_s(why, sizeof(why), _TRUNCATE, "the server's slot %u is %u x %u format %u", slot, sd.Width, sd.Height, (unsigned)sd.Format);
	else
	{
		DWORD code = 0;
		ok = MmCopy(env.ctx, g_ms.t.tex, g_ms.src[slot], &code);
		if (!ok) _snprintf_s(why, sizeof(why), _TRUNCATE, "exception 0x%08X in CopyResource", code);
	}
	km->ReleaseSync(1);
	if (!ok) { g_ms.st.copyFailures++; MsLoud("copy of slot %u failed: %s", slot, why); return -1; }
	g_ms.st.copies++;
	return 1;
}

// Ticket 5207 (minimap-server.md 4.13): a DIAGNOSTIC dump of the pulse frame. With the environment variable
// C5_MMPULSE_DUMP=<folder> in the game process (read once; unset: nothing, the default), the first 40 Presents at which
// the proxy's pulse count moved write the EXE's minimap texture as it is at that Present (the EXE's own render of the
// pulse frame, which the UI has already drawn into the back buffer of the frame being presented) to
// <folder>/pulse-<n>-pre.bmp, and after the server's picture is copied over it, <folder>/pulse-<n>-post.bmp (what the next
// frame shows). 320 x 190 BGRA BMPs, a staging copy and a Map on the EXE's device (about a millisecond, only at those
// Presents). One line per dump.
struct PulseDump
{
	bool read;
	wchar_t dir[260];
	uint32_t done;
	ID3D11Texture2D* staging;
	ID3D11Device* stagingDev;
};
PulseDump g_pd;
const uint32_t kPulseDumpMax = 40;

bool PdOn()
{
	if (!g_pd.read)
	{
		g_pd.read = true;
		const DWORD n = GetEnvironmentVariableW(L"C5_MMPULSE_DUMP", g_pd.dir, 260);
		if (n == 0 || n >= 260) g_pd.dir[0] = 0;
		else MSLOG("minimap_server: DIAGNOSTIC: C5_MMPULSE_DUMP set: the first %u pulse frames' minimap textures are dumped (ticket 5207)",
		           kPulseDumpMax);
	}
	return g_pd.dir[0] != 0 && g_pd.done < kPulseDumpMax;
}

void PdWrite(const MinimapServerEnv& env, uint32_t n, const char* tag, uint32_t pulses, uint64_t picSeq)
{
	const D3D11_TEXTURE2D_DESC& d = g_ms.t.desc;
	if (!g_pd.staging || g_pd.stagingDev != env.dev)
	{
		if (g_pd.staging) { g_pd.staging->Release(); g_pd.staging = nullptr; }
		D3D11_TEXTURE2D_DESC sd = d;
		sd.Usage = D3D11_USAGE_STAGING;
		sd.BindFlags = 0;
		sd.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
		sd.MiscFlags = 0;
		sd.SampleDesc.Count = 1;
		sd.SampleDesc.Quality = 0;
		if (FAILED(env.dev->CreateTexture2D(&sd, nullptr, &g_pd.staging))) { g_pd.staging = nullptr; MsLoud("pulse dump: no staging texture"); g_pd.done = kPulseDumpMax; return; }
		g_pd.stagingDev = env.dev;
	}
	env.ctx->CopyResource(g_pd.staging, g_ms.t.tex);
	D3D11_MAPPED_SUBRESOURCE m;
	if (FAILED(env.ctx->Map(g_pd.staging, 0, D3D11_MAP_READ, 0, &m))) { MsLoud("pulse dump: Map failed"); return; }
	wchar_t path[400];
	_snwprintf_s(path, 400, _TRUNCATE, L"%s\\pulse-%03u-%S.bmp", g_pd.dir, n, tag);
	const uint32_t w = d.Width, h = d.Height;
	const bool bgra = d.Format == DXGI_FORMAT_B8G8R8A8_UNORM || d.Format == DXGI_FORMAT_B8G8R8A8_TYPELESS ||
		d.Format == DXGI_FORMAT_B8G8R8A8_UNORM_SRGB;
	HANDLE f = CreateFileW(path, GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
	bool ok = f != INVALID_HANDLE_VALUE;
	if (ok)
	{
		#pragma pack(push, 1)
		struct { uint16_t type; uint32_t size; uint32_t res; uint32_t off; } fh = {0x4D42, 54 + 4 * w * h, 0, 54};
		struct { uint32_t sz; int32_t w, h; uint16_t planes, bpp; uint32_t comp, img, xr, yr, used, imp; } ih =
			{40, (int32_t)w, -(int32_t)h, 1, 32, 0, 4 * w * h, 2835, 2835, 0, 0};
		#pragma pack(pop)
		DWORD wr = 0;
		ok = WriteFile(f, &fh, sizeof(fh), &wr, nullptr) && WriteFile(f, &ih, sizeof(ih), &wr, nullptr);
		static uint8_t row[4 * 4096];
		if (w > 4096) ok = false;
		for (uint32_t y = 0; ok && y < h; ++y)
		{
			const uint8_t* s = (const uint8_t*)m.pData + (size_t)y * m.RowPitch;
			for (uint32_t x = 0; x < w; ++x)
			{
				row[4 * x + 0] = bgra ? s[4 * x + 0] : s[4 * x + 2];
				row[4 * x + 1] = s[4 * x + 1];
				row[4 * x + 2] = bgra ? s[4 * x + 2] : s[4 * x + 0];
				row[4 * x + 3] = s[4 * x + 3];
			}
			ok = WriteFile(f, row, 4 * w, &wr, nullptr) != 0;
		}
		CloseHandle(f);
	}
	env.ctx->Unmap(g_pd.staging, 0);
	LARGE_INTEGER q; QueryPerformanceCounter(&q);
	MSLOG("minimap_server: DIAGNOSTIC: pulse dump %u %s (pulses %u, picture seq %llu, qpc %lld): %s", n, tag, pulses,
	      (unsigned long long)picSeq, (long long)q.QuadPart, ok ? "written" : "NOT written");
}

void MsWork(const MinimapServerEnv& env)
{
	VPShellMinimapLive* L = VPSHELL_MMLIVE(env.hdr);
	ServerPart s;
	memset(&s, 0, sizeof(s));
	const bool haveServer = MsReadServer(L, &s) && s.pid != 0;
	// Ticket 5729: boxState OFF = the proxy gave the minimap back to the EXE (the option switched off in a running game, or
	// the box refused). The server's newest picture may still be there for some frames: it is not copied over the EXE's own.
	const bool proxyOff = L->boxState == VPMMBOX_OFF;
	if (!haveServer || s.state != VPMMS_PUBLISHING || proxyOff)
	{
		if (proxyOff && g_ms.st.copyState == VPMMC_LIVE) MSLOG("minimap_server: the game draws its own minimap again: not live");
		// nothing to copy: the EXE draws its own minimap (the proxy keeps the bit)
		else if (g_ms.st.copyState == VPMMC_LIVE) MSLOG("minimap_server: the server stopped publishing (state %u): not live", s.state);
		if (g_ms.st.copyState != VPMMC_NONE) MsPublish(L, VPMMC_NONE, s);
		g_ms.st.copyState = VPMMC_NONE;
		return;
	}
	// the server's heartbeat
	const int64_t hb = InterlockedCompareExchange64(&L->heartbeatQpc, 0, 0);
	LARGE_INTEGER q; QueryPerformanceCounter(&q);
	const bool fresh = hb != 0 && (double)(q.QuadPart - hb) * g_ms.msPerTick < (double)kMmsHeartbeatMs;
	VPShellMinimap b;
	if (!MinimapCopy_ReadBlock(env.hdr, &b))
	{
		MsPublish(L, VPMMC_WAITING, s);   // no broadcast yet in this load
		return;
	}
	if (b.loadGen != g_ms.loadGen)
	{
		if (g_ms.loadGen) MSLOG("minimap_server: load gen %u -> %u", g_ms.loadGen, b.loadGen);
		g_ms.loadGen = b.loadGen;
		g_ms.copiedThisLoad = false;
		g_ms.copiedSeq = 0;
		MsDropTarget();
	}
	if (g_ms.failedLoadGen == b.loadGen && g_ms.failedPid == s.pid && g_ms.failedEpoch == s.epoch)
	{
		MsPublish(L, VPMMC_FAILED, s);
		return;
	}
	if (!g_ms.haveTarget || g_ms.blockSeq != b.seq || g_ms.refs.dev != env.dev)
	{
		if (!MsResolve(env, b, s))
		{
			g_ms.failedLoadGen = b.loadGen; g_ms.failedPid = s.pid; g_ms.failedEpoch = s.epoch;
			MsPublish(L, VPMMC_FAILED, s);
			return;
		}
		g_ms.copiedSeq = 0;   // copy into the new target at once
	}
	if (g_ms.srcPid != s.pid || g_ms.srcEpoch != s.epoch || !g_ms.src[0])
	{
		if (g_ms.openRetry) { g_ms.openRetry--; MsPublish(L, VPMMC_WAITING, s); return; }
		if (!MsOpen(env, s)) { g_ms.openRetry = 60; MsPublish(L, VPMMC_WAITING, s); return; }
		g_ms.copiedSeq = 0;
	}
	const uint32_t pulses = L->pulses;
	// The return to live (ticket 5204's follow-up, minimap-server.md 4.11): while the proxy keeps view bit 0x80000 set (its
	// route not live: a Present held over 1 s, a stale heartbeat, or before the first clear) the EXE draws its own picture
	// into the texture whenever its redraw word is set. Once a Present sees the bit cleared again, nothing in the EXE draws
	// there any more, so the server's newest picture is copied once more, even when neither picSeq nor the pulses moved;
	// a live loss between two Presents that never showed the bit set (liveLosses moved) counts the same.
	const uint32_t bitNow = L->bitCleared;
	const uint32_t losses = L->liveLosses;
	if (bitNow == 0) g_ms.bitSetSeen = true;
	const bool relive = bitNow == 1 && (g_ms.bitSetSeen || losses != g_ms.copiedLosses);
	const bool want = s.picSeq != 0 && s.picLoadGen == b.loadGen &&
		(s.picSeq != g_ms.copiedSeq || pulses != g_ms.copiedPulses || relive);
	if (want && s.newestSlot < VPSHELL_MMLIVE_SLOTS)
	{
		const bool forPulse = s.picSeq == g_ms.copiedSeq && pulses != g_ms.copiedPulses;
		const bool forRelive = s.picSeq == g_ms.copiedSeq && pulses == g_ms.copiedPulses && relive;
		// ticket 5207: the pulse frame's texture before the copy (what this Present shows), then after it
		const uint32_t pd = (pulses != g_ms.copiedPulses && g_ms.copiedThisLoad && PdOn()) ? ++g_pd.done : 0;
		if (pd) PdWrite(env, pd, "pre", pulses, s.picSeq);
		const int r = MsCopy(env, s.newestSlot);
		if (pd && r > 0) PdWrite(env, pd, "post", pulses, s.picSeq);
		if (r > 0)
		{
			if (forPulse) g_ms.st.pulseCopies++;
			if (forRelive)
			{
				g_ms.st.reliveCopies++;
				if (g_ms.st.reliveCopies <= 20)
					MSLOG("minimap_server: the proxy's bit is cleared again (live losses %u): picture seq %llu copied again over the "
					      "EXE's own (%u such copies)", losses, (unsigned long long)s.picSeq, g_ms.st.reliveCopies);
			}
			if (bitNow == 1) { g_ms.bitSetSeen = false; g_ms.copiedLosses = losses; }
			if (!g_ms.copiedThisLoad)
				MSLOG("minimap_server: first copy of load gen %u: picture seq %llu, slot %u", b.loadGen, (unsigned long long)s.picSeq, s.newestSlot);
			g_ms.copiedSeq = s.picSeq;
			g_ms.copiedPulses = pulses;
			g_ms.copiedThisLoad = true;
			g_ms.lastCopyOk = true;
		}
		else if (r < 0)
		{
			g_ms.lastCopyOk = false;
			g_ms.failedLoadGen = b.loadGen; g_ms.failedPid = s.pid; g_ms.failedEpoch = s.epoch;
			MsPublish(L, VPMMC_FAILED, s);
			return;
		}
	}
	const bool live = g_ms.copiedThisLoad && g_ms.lastCopyOk && fresh;
	if ((live ? 1 : 0) != (g_ms.st.copyState == VPMMC_LIVE ? 1 : 0))
		MSLOG("minimap_server: %s (load gen %u, server pid %u epoch %u, picture seq %llu, copies %llu%s)", live ? "LIVE" : "not live",
		      b.loadGen, s.pid, s.epoch, (unsigned long long)s.picSeq, (unsigned long long)g_ms.st.copies,
		      fresh ? "" : ", the server's heartbeat is stale");
	MsPublish(L, live ? VPMMC_LIVE : VPMMC_WAITING, s);
}

bool MsSafeWork(const MinimapServerEnv& env, DWORD* code)
{
	__try { MsWork(env); return true; }
	__except (EXCEPTION_EXECUTE_HANDLER) { *code = GetExceptionCode(); return false; }
}
}  // namespace

void MinimapServer_OnPresent(const MinimapServerEnv& env)
{
	if (!env.enabled || !env.hdr || !env.dev || !env.ctx) return;
	if (g_ms.refused) return;
	g_ms.log = env.log;
	if (!g_ms.msPerTick) { LARGE_INTEGER f; QueryPerformanceFrequency(&f); g_ms.msPerTick = 1000.0 / (double)f.QuadPart; }
	// one look at the server part before anything else: no server minimap, no work (one cache line read)
	if (VPSHELL_MMLIVE(env.hdr)->seqS == 0 && g_ms.st.copyState == VPMMC_NONE) return;
	if (!g_ms.started && !MsStart(env)) return;
	DWORD code = 0;
	if (!MsSafeWork(env, &code))
	{
		MsDropTarget();
		MsCloseSources();
		g_ms.st.copyFailures++;
		g_ms.failedLoadGen = g_ms.loadGen;
		MsLoud("exception 0x%08X in the per-Present work: not live until another load or server epoch", code);
		g_ms.st.copyState = VPMMC_FAILED;
		VPSHELL_MMLIVE(env.hdr)->copyState = VPMMC_FAILED;
	}
}

void MinimapServer_Shutdown(const char* why)
{
	g_ms.lines.End(g_ms.log);
	if (!g_ms.t.tex && !g_ms.src[0] && !g_ms.refs.dev) return;
	MSLOG("minimap_server: target and the server's textures released (%s); the next Present opens and resolves again", why ? why : "");
	MsDropTarget();
	MsCloseSources();
	memset(&g_ms.refs, 0, sizeof(g_ms.refs));
	g_ms.copiedSeq = 0;
}

MinimapServerStats MinimapServer_Stats()
{
	MinimapServerStats s = g_ms.st;
	s.loadGen = g_ms.loadGen; s.epoch = g_ms.srcEpoch; s.serverPid = g_ms.srcPid;
	return s;
}

void MinimapServer_ResetForTest()
{
	MsDropTarget();
	MsCloseSources();
	memset(&g_ms.refs, 0, sizeof(g_ms.refs));
	void (*log)(const char*, ...) = g_ms.log;
	g_ms = MmsState();
	g_ms.t.word = -1;
	g_ms.log = log;
}
