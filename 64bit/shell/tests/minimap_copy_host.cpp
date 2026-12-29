// minimap_copy_host.cpp - unit test of composite/minimap_copy.cpp (ticket 5200, epic 0377 R2). Written 2026-12-01 for this
// repository (GPL-3.0-or-later). A console program, never loaded into the game: a real D3D11 device on WARP and a synthetic
// view table in this process's memory (12 bytes per handle, as the EXE's: research/05-graphics-composition/
// overlay-system.md 3), the probe's byte pattern on fake images of every known build, and the probe end to end on a fake
// main section with the proxy's VPShellMinimap block. Prints "minimap_copy_host: OK <n> checks" and exits 0, or names every
// failed check and exits 1. -v prints the probe's log.
#include <windows.h>
#include <d3d11.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <string>
#include "minimap_copy.h"
#include "shell_exe.h"

static int g_checks, g_fails;
static bool g_verbose;
#define CHECK(c) do { ++g_checks; if (!(c)) { ++g_fails; printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)

static std::string g_logText;
static void Log(const char* fmt, ...)
{
	char b[2048];
	va_list ap; va_start(ap, fmt); _vsnprintf_s(b, _TRUNCATE, fmt, ap); va_end(ap);
	g_logText += b; g_logText += "\n";
	if (g_verbose) printf("  log: %s\n", b);
}
static size_t LogMark() { return g_logText.size(); }
static bool LogHasSince(size_t mark, const char* s) { return g_logText.find(s, mark) != std::string::npos; }

static ID3D11Device* g_dev;
static ID3D11DeviceContext* g_ctx;

static ID3D11Texture2D* MakeTex(ID3D11Device* dev, UINT w, UINT h, DXGI_FORMAT f, D3D11_USAGE usage = D3D11_USAGE_DEFAULT,
                                UINT bind = D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_RENDER_TARGET, UINT mips = 1)
{
	D3D11_TEXTURE2D_DESC d = {};
	d.Width = w; d.Height = h; d.MipLevels = mips; d.ArraySize = 1; d.Format = f; d.SampleDesc.Count = 1; d.Usage = usage;
	d.BindFlags = bind; d.CPUAccessFlags = usage == D3D11_USAGE_DYNAMIC ? D3D11_CPU_ACCESS_WRITE : 0;
	std::string zeros((size_t)w * h * 8, '\0');
	D3D11_SUBRESOURCE_DATA sd[16] = {};
	for (UINT m = 0; m < mips && m < 16; ++m) { sd[m].pSysMem = zeros.data(); sd[m].SysMemPitch = w * 8; }
	ID3D11Texture2D* t = nullptr;
	if (FAILED(dev->CreateTexture2D(&d, sd, &t))) return nullptr;
	return t;
}

// mip 0 of t read back: the number of texels that differ from the pattern (R and B swapped for bgra); -1 on a failure
static long PatternDiff(ID3D11Texture2D* t, bool bgra)
{
	D3D11_TEXTURE2D_DESC d; t->GetDesc(&d);
	d.MipLevels = 1; d.Usage = D3D11_USAGE_STAGING; d.BindFlags = 0; d.CPUAccessFlags = D3D11_CPU_ACCESS_READ; d.MiscFlags = 0;
	ID3D11Texture2D* st = nullptr;
	if (FAILED(g_dev->CreateTexture2D(&d, nullptr, &st))) return -1;
	g_ctx->CopySubresourceRegion(st, 0, 0, 0, 0, t, 0, nullptr);
	D3D11_MAPPED_SUBRESOURCE m;
	long bad = -1;
	if (SUCCEEDED(g_ctx->Map(st, 0, D3D11_MAP_READ, 0, &m)))
	{
		bad = 0;
		for (UINT y = 0; y < d.Height; ++y)
			for (UINT x = 0; x < d.Width; ++x)
			{
				uint32_t want = MinimapProbe_PatternTexel(x, y, d.Width, d.Height);
				if (bgra) want = (want & 0xFF00FF00u) | ((want & 0xFFu) << 16) | ((want >> 16) & 0xFFu);
				if (((const uint32_t*)((const char*)m.pData + (size_t)y * m.RowPitch))[x] != want) ++bad;
			}
		g_ctx->Unmap(st, 0);
	}
	st->Release();
	return bad;
}

// ---- the synthetic view table and main section ------------------------------------------------------------------------
enum { kMax = 64 };
static uint32_t g_tab[3 * kMax];
static __declspec(align(64)) unsigned char g_section[VPSHELL_SECTION_BYTES];
static VPShellHeader* Hdr() { return (VPShellHeader*)g_section; }
static uint32_t g_broadcasts;

// the proxy's write, as proxy_ui_bridge_rt.cpp makes it (odd, fields, even)
static void WriteBlock(uint32_t handle, uint32_t w, uint32_t h, int32_t padX, uint32_t loadGen, uint32_t version = VPSHELL_MINIMAP_VERSION, bool leaveOdd = false)
{
	VPShellMinimap* b = VPSHELL_MINIMAP(Hdr());
	b->seq++; if (!(b->seq & 1)) b->seq++;
	b->version = version; b->writerPid = GetCurrentProcessId(); b->loadGen = loadGen; b->broadcasts = ++g_broadcasts;
	b->handle = handle; b->width = w; b->height = h; b->paddingX = padX; b->argFlags = 0;
	LARGE_INTEGER q; QueryPerformanceCounter(&q); b->writtenQpc = q.QuadPart;
	if (!leaveOdd) b->seq++;
}

static MinimapProbeEnv Env(int probe)
{
	MinimapProbeEnv e = {};
	e.dev = g_dev; e.ctx = g_ctx; e.hdr = Hdr(); e.exeBase = 0; e.exeValidated = 0; e.probe = probe; e.log = Log;
	return e;
}
static void Present(int probe, int n = 1) { for (int i = 0; i < n; ++i) MinimapProbe_OnPresent(Env(probe)); }

int main(int argc, char** argv)
{
	g_verbose = argc > 1 && !strcmp(argv[1], "-v");
	D3D_FEATURE_LEVEL fl;
	if (FAILED(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0, nullptr, 0, D3D11_SDK_VERSION, &g_dev, &fl, &g_ctx)))
	{
		printf("minimap_copy_host: FAILED: no WARP device\n");
		return 1;
	}

	// ---- 1. the view table's byte pattern on fake images of every known build ---------------------------------------
	{
		for (int b = 0; b < kVpExeBuildCount; ++b)
		{
			const uint32_t bytes = MinimapProbe_ImageBytes(b);
			if (!bytes) { printf("minimap_copy_host: build %s does not carry the pattern (skipped as a fake image)\n", VpExeBuildLabel(b)); continue; }
			unsigned char* img = (unsigned char*)VirtualAlloc(nullptr, bytes, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
			CHECK(img != nullptr);
			if (!img) continue;
			const uint32_t base = (uint32_t)(uintptr_t)img;
			char why[300] = "";
			CHECK(MinimapProbe_ExeViewTable(base, why, sizeof(why)) == 0);   // zeros: no PE header of a known build
			CHECK(MinimapProbe_WritePatterns(b, base, bytes, -1));
			why[0] = 0;
			const uintptr_t tab = MinimapProbe_ExeViewTable(base, why, sizeof(why));
			CHECK(tab != 0 && tab == ShellExeAddr(b, VPX_pxw_tex_views, base) && why[0] == 0);
			CHECK(MinimapProbe_WritePatterns(b, base, bytes, 0));
			CHECK(MinimapProbe_ExeViewTable(base, why, sizeof(why)) == 0 && strstr(why, " does not match on ") != nullptr);
			CHECK(MinimapProbe_WritePatterns(b, base, bytes, -1));
			CHECK(ShellExeTestDrop("pxw_tex_views"));
			CHECK(MinimapProbe_ExeViewTable(base, why, sizeof(why)) == 0 && strstr(why, "pxw_tex_views") != nullptr);
			ShellExeTestDrop("");
			CHECK(MinimapProbe_ExeViewTable(base, why, sizeof(why)) != 0);
			ShellExeTestForgetBuild(base);
			CHECK(MinimapProbe_ExeViewTable(base, why, sizeof(why)) == 0);
			VirtualFree(img, 0, MEM_RELEASE);
			printf("minimap_copy_host: patterns on %s: done\n", VpExeBuildLabel(b));
		}
		printf("minimap_copy_host: patterns: done\n");
	}

	// ---- 2. the reusable part: resolve, copy rules, copy ---------------------------------------------------------------
	ID3D11Texture2D* mm = MakeTex(g_dev, 320, 190, DXGI_FORMAT_R8G8B8A8_UNORM);
	ID3D11ShaderResourceView* srv = nullptr; ID3D11RenderTargetView* rtv = nullptr;
	CHECK(mm && SUCCEEDED(g_dev->CreateShaderResourceView(mm, nullptr, &srv)) && SUCCEEDED(g_dev->CreateRenderTargetView(mm, nullptr, &rtv)));
	ID3D11Texture2D* small2 = MakeTex(g_dev, 160, 100, DXGI_FORMAT_R8G8B8A8_UNORM);
	ID3D11ShaderResourceView* smallSrv = nullptr;
	CHECK(small2 && SUCCEEDED(g_dev->CreateShaderResourceView(small2, nullptr, &smallSrv)));
	ID3D11Texture2D* bgra = MakeTex(g_dev, 320, 190, DXGI_FORMAT_B8G8R8A8_UNORM);
	ID3D11ShaderResourceView* bgraSrv = nullptr;
	CHECK(bgra && SUCCEEDED(g_dev->CreateShaderResourceView(bgra, nullptr, &bgraSrv)));
	ID3D11Texture2D* half = MakeTex(g_dev, 320, 190, DXGI_FORMAT_R16G16B16A16_FLOAT);
	ID3D11ShaderResourceView* halfSrv = nullptr;
	CHECK(half && SUCCEEDED(g_dev->CreateShaderResourceView(half, nullptr, &halfSrv)));
	ID3D11Texture2D* imm = MakeTex(g_dev, 320, 190, DXGI_FORMAT_R8G8B8A8_UNORM, D3D11_USAGE_IMMUTABLE, D3D11_BIND_SHADER_RESOURCE);
	ID3D11ShaderResourceView* immSrv = nullptr;
	CHECK(imm && SUCCEEDED(g_dev->CreateShaderResourceView(imm, nullptr, &immSrv)));
	// another device's texture (WARP twice: the same vtables, another device)
	ID3D11Device* dev2 = nullptr; ID3D11DeviceContext* ctx2 = nullptr;
	CHECK(SUCCEEDED(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0, nullptr, 0, D3D11_SDK_VERSION, &dev2, &fl, &ctx2)));
	ID3D11Texture2D* other = dev2 ? MakeTex(dev2, 320, 190, DXGI_FORMAT_R8G8B8A8_UNORM) : nullptr;
	ID3D11ShaderResourceView* otherSrv = nullptr;
	CHECK(other && SUCCEEDED(dev2->CreateShaderResourceView(other, nullptr, &otherSrv)));
	// reserved, uncommitted pages: reads there fault
	unsigned char* reserved = (unsigned char*)VirtualAlloc(nullptr, 0x10000, MEM_RESERVE, PAGE_READWRITE);
	CHECK(reserved != nullptr);
	uint32_t fakeObj[4] = { 0, 0, 0, 0 }; fakeObj[0] = (uint32_t)(uintptr_t)&fakeObj[1];   // its vtable is not D3D11's

	g_tab[3 * 33 + 0] = (uint32_t)(uintptr_t)srv;  g_tab[3 * 33 + 1] = (uint32_t)(uintptr_t)rtv;   // the EXE's shape: SRV, RTV
	g_tab[3 * 34 + 1] = (uint32_t)(uintptr_t)rtv;                                                  // RTV in word 1 only
	g_tab[3 * 35 + 0] = (uint32_t)(uintptr_t)mm;                                                   // a texture itself
	g_tab[3 * 36 + 0] = (uint32_t)(uintptr_t)fakeObj;                                              // not a D3D11 object
	g_tab[3 * 37 + 0] = (uint32_t)(uintptr_t)reserved + 0x100;                                     // its vtable read faults
	g_tab[3 * 38 + 0] = (uint32_t)(uintptr_t)otherSrv;                                             // another device
	g_tab[3 * 39 + 0] = (uint32_t)(uintptr_t)smallSrv;                                             // 160 x 100
	g_tab[3 * 40 + 0] = (uint32_t)(uintptr_t)bgraSrv;                                              // B8G8R8A8
	g_tab[3 * 41 + 0] = (uint32_t)(uintptr_t)halfSrv;                                              // R16G16B16A16_FLOAT
	g_tab[3 * 42 + 0] = (uint32_t)(uintptr_t)immSrv;                                               // IMMUTABLE
	{
		MinimapViewRefs refs;
		CHECK(MinimapCopy_MakeRefs(g_dev, &refs) && refs.dev == g_dev && refs.vt[0] && refs.vt[1] && refs.vt[2]);
		char why[400];
		MinimapTarget t;
		const uintptr_t tab = (uintptr_t)g_tab;
		CHECK(MinimapCopy_Resolve(refs, tab, kMax, 33, &t, why, sizeof(why)) == MMR_OK);
		CHECK(t.tex == mm && t.word == 0 && t.viewKind == MMV_SRV && t.viewFormat == DXGI_FORMAT_R8G8B8A8_UNORM);
		CHECK(t.desc.Width == 320 && t.desc.Height == 190 && t.desc.Format == DXGI_FORMAT_R8G8B8A8_UNORM && t.desc.Usage == D3D11_USAGE_DEFAULT);
		CHECK(MinimapCopy_Copyable(t.desc, why, sizeof(why)));
		// the copy: a source of the target's description with the pattern, read back
		{
			ID3D11Texture2D* src = nullptr;
			D3D11_TEXTURE2D_DESC sd = MinimapCopy_SourceDesc(t.desc);
			std::string px((size_t)320 * 190 * 4, '\0');
			for (UINT y = 0; y < 190; ++y) for (UINT x = 0; x < 320; ++x) ((uint32_t*)&px[0])[y * 320 + x] = MinimapProbe_PatternTexel(x, y, 320, 190);
			D3D11_SUBRESOURCE_DATA init = { px.data(), 320 * 4, 0 };
			CHECK(SUCCEEDED(g_dev->CreateTexture2D(&sd, &init, &src)));
			CHECK(PatternDiff(mm, false) > 0);
			CHECK(MinimapCopy_CopyInto(g_ctx, t, src, why, sizeof(why)));
			CHECK(PatternDiff(mm, false) == 0);
			// a source of another size is refused before CopyResource
			ID3D11Texture2D* wrong = MakeTex(g_dev, 160, 100, DXGI_FORMAT_R8G8B8A8_UNORM);
			CHECK(!MinimapCopy_CopyInto(g_ctx, t, wrong, why, sizeof(why)) && strstr(why, "the source is 160 x 100") != nullptr);
			if (wrong) wrong->Release();
			if (src) src->Release();
		}
		MinimapCopy_Release(&t);
		CHECK(t.tex == nullptr && t.word == -1);
		CHECK(MinimapCopy_Resolve(refs, tab, kMax, 34, &t, why, sizeof(why)) == MMR_OK && t.word == 1 && t.viewKind == MMV_RTV && t.tex == mm);
		MinimapCopy_Release(&t);
		CHECK(MinimapCopy_Resolve(refs, tab, kMax, 35, &t, why, sizeof(why)) == MMR_OK && t.viewKind == MMV_TEXTURE && t.viewFormat == 0 && t.tex == mm);
		MinimapCopy_Release(&t);
		// the failures
		CHECK(MinimapCopy_Resolve(refs, tab, kMax, 0, &t, why, sizeof(why)) == MMR_NO_HANDLE && t.tex == nullptr);
		CHECK(MinimapCopy_Resolve(refs, tab, kMax, kMax, &t, why, sizeof(why)) == MMR_NO_HANDLE);
		CHECK(MinimapCopy_Resolve(refs, tab, kMax, 50, &t, why, sizeof(why)) == MMR_NO_VIEW);   // an empty entry
		CHECK(MinimapCopy_Resolve(refs, tab, kMax, 36, &t, why, sizeof(why)) == MMR_NO_VIEW && strstr(why, "no D3D11 view") != nullptr);
		CHECK(MinimapCopy_Resolve(refs, tab, kMax, 37, &t, why, sizeof(why)) == MMR_FAULT);
		CHECK(MinimapCopy_Resolve(refs, (uintptr_t)reserved, kMax, 33, &t, why, sizeof(why)) == MMR_UNREADABLE && strstr(why, "unreadable") != nullptr);
		CHECK(MinimapCopy_Resolve(refs, tab, kMax, 38, &t, why, sizeof(why)) == MMR_OTHER_DEVICE && t.tex == nullptr);
		// the copy rules
		D3D11_TEXTURE2D_DESC d = {}; mm->GetDesc(&d);
		CHECK(MinimapCopy_Copyable(d, why, sizeof(why)));
		D3D11_TEXTURE2D_DESC e = d; e.Usage = D3D11_USAGE_IMMUTABLE;
		CHECK(!MinimapCopy_Copyable(e, why, sizeof(why)) && strstr(why, "IMMUTABLE") != nullptr);
		e = d; e.Usage = D3D11_USAGE_DYNAMIC;
		CHECK(!MinimapCopy_Copyable(e, why, sizeof(why)) && strstr(why, "DYNAMIC") != nullptr);
		e = d; e.SampleDesc.Count = 4;
		CHECK(!MinimapCopy_Copyable(e, why, sizeof(why)) && strstr(why, "multisampled") != nullptr);
		e = d; e.BindFlags = D3D11_BIND_DEPTH_STENCIL; e.Format = DXGI_FORMAT_D24_UNORM_S8_UINT;
		CHECK(!MinimapCopy_Copyable(e, why, sizeof(why)) && strstr(why, "depth") != nullptr);
		e = d; e.Usage = D3D11_USAGE_STAGING; e.BindFlags = 0;
		CHECK(MinimapCopy_Copyable(e, why, sizeof(why)));
		const D3D11_TEXTURE2D_DESC s = MinimapCopy_SourceDesc(d);
		CHECK(s.Width == 320 && s.Height == 190 && s.Format == d.Format && s.Usage == D3D11_USAGE_DEFAULT && s.MiscFlags == 0 && s.CPUAccessFlags == 0);
		CHECK(MinimapCopy_SourceFits(d, s, why, sizeof(why)));
		e = s; e.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
		CHECK(!MinimapCopy_SourceFits(d, e, why, sizeof(why)));
		char text[200]; MinimapCopy_DescText(d, text, sizeof(text));
		CHECK(strstr(text, "320 x 190, mips 1, array 1, format 28, samples 1/0, usage 0") != nullptr);
		// the block's seqlock
		VPShellMinimap b;
		memset(g_section, 0, sizeof(g_section));
		CHECK(!MinimapCopy_ReadBlock(Hdr(), &b));                     // never written
		WriteBlock(33, 320, 190, 3, 1);
		CHECK(MinimapCopy_ReadBlock(Hdr(), &b) && b.handle == 33 && b.width == 320 && b.height == 190 && b.paddingX == 3 && b.seq == 2);
		WriteBlock(33, 320, 190, 3, 1, VPSHELL_MINIMAP_VERSION, true);
		CHECK(!MinimapCopy_ReadBlock(Hdr(), &b));                     // odd: being written
		VPSHELL_MINIMAP(Hdr())->seq++;
		WriteBlock(33, 320, 190, 3, 1, 99);
		CHECK(!MinimapCopy_ReadBlock(Hdr(), &b));                     // an unknown version
		printf("minimap_copy_host: resolve: done\n");
	}

	// ---- 3. the probe end to end on the synthetic table and a fake main section -----------------------------------------
	{
		memset(g_section, 0, sizeof(g_section));
		MinimapProbe_TestViewTable((uintptr_t)g_tab, kMax);
		// clear the target first, so that the pattern seen later is the probe's
		{
			const float zero[4] = { 0, 0, 0, 0 };
			g_ctx->ClearRenderTargetView(rtv, zero);
			CHECK(PatternDiff(mm, false) > 0);
		}
		size_t mk = LogMark();
		Present(2, 3);   // no block yet: on, nothing resolved
		MinimapProbeStats st = MinimapProbe_Stats();
		CHECK(st.state == MMP_RUN && st.resolved == 0 && st.copies == 0);
		CHECK(LogHasSince(mk, "minimap_probe: TEST: a synthetic view table"));
		// the load's broadcast: resolved once, logged once, the pattern copied at every Present
		mk = LogMark();
		WriteBlock(33, 320, 190, 3, 1);
		Present(2, 5);
		st = MinimapProbe_Stats();
		CHECK(st.state == MMP_RUN && st.resolved == 1 && st.copies == 5 && st.handle == 33 && st.copyable == 1 && st.loadGen == 1);
		CHECK(LogHasSince(mk, "CopyResource ALLOWED") && LogHasSince(mk, "size equals the broadcast") && LogHasSince(mk, "word 0 a shader resource view"));
		CHECK(LogHasSince(mk, "test pattern made (320 x 190, 1 mips"));
		CHECK(PatternDiff(mm, false) == 0);
		// the same block again: no new resolve
		Present(2, 2);
		CHECK(MinimapProbe_Stats().resolved == 1 && MinimapProbe_Stats().copies == 7);
		// RequestMinimapBroadcast: a new sequence, resolved again
		WriteBlock(33, 320, 190, 3, 1);
		Present(2);
		CHECK(MinimapProbe_Stats().resolved == 2 && MinimapProbe_Stats().copies == 8);
		// a block being written is not taken
		WriteBlock(39, 160, 100, 0, 1, VPSHELL_MINIMAP_VERSION, true);
		Present(2);
		CHECK(MinimapProbe_Stats().resolved == 2 && MinimapProbe_Stats().copies == 9);
		VPSHELL_MINIMAP(Hdr())->seq++;   // the writer finished: handle 39 is 160 x 100, as the block says
		mk = LogMark();
		Present(2);
		CHECK(MinimapProbe_Stats().resolved == 3 && MinimapProbe_Stats().state == MMP_RUN);
		CHECK(PatternDiff(small2, false) == 0);
		// a wrong-size texture: LOUD, off for the load
		mk = LogMark();
		const uint32_t loud0 = MinimapProbe_Stats().loudLines;
		const uint64_t c0 = MinimapProbe_Stats().copies;
		WriteBlock(39, 320, 190, 3, 1);
		Present(2, 3);
		st = MinimapProbe_Stats();
		CHECK(st.state == MMP_LOAD_OFF && st.loudLines == loud0 + 1 && st.copies == c0);
		CHECK(LogHasSince(mk, "size DIFFERS FROM the broadcast") && LogHasSince(mk, "LOUD: the texture of handle 39 is 160 x 100, the broadcast says 320 x 190"));
		// another broadcast of the same load stays off; the next load is on again
		WriteBlock(33, 320, 190, 3, 1);
		Present(2, 2);
		CHECK(MinimapProbe_Stats().state == MMP_LOAD_OFF && MinimapProbe_Stats().copies == c0);
		mk = LogMark();
		WriteBlock(33, 320, 190, 3, 2);
		Present(2, 2);
		st = MinimapProbe_Stats();
		CHECK(st.state == MMP_RUN && st.copies == c0 + 2 && st.loadGen == 2 && LogHasSince(mk, "load gen 1 -> 2: on again"));
		// a bad handle, an unreadable entry, a fault, another device, IMMUTABLE, a format without a pattern: each LOUD, off
		struct Bad { uint32_t handle; const char* text; } bads[] = {
			{ 0, "is not a view table index" }, { 50, "no D3D11 view or texture" }, { 37, "fault reading the object" },
			{ 38, "belongs to another device" }, { 42, "NOT allowed: usage IMMUTABLE" }, { 41, "no test pattern: format 10" },
		};
		uint32_t gen = 3;
		for (size_t i = 0; i < sizeof(bads) / sizeof(bads[0]); ++i)
		{
			mk = LogMark();
			const uint32_t l0 = MinimapProbe_Stats().loudLines;
			const uint64_t k0 = MinimapProbe_Stats().copies;
			WriteBlock(bads[i].handle, 320, 190, 3, gen++);
			Present(2, 2);
			st = MinimapProbe_Stats();
			CHECK(st.state == MMP_LOAD_OFF && st.loudLines == l0 + 1 && st.copies == k0);
			if (!LogHasSince(mk, bads[i].text)) printf("  (case handle %u: '%s' not in the log)\n", bads[i].handle, bads[i].text);
			CHECK(LogHasSince(mk, bads[i].text));
		}
		// a B8G8R8A8 target: the pattern with R and B swapped in memory (the same colours on the panel)
		WriteBlock(40, 320, 190, 3, gen++);
		Present(2, 2);
		CHECK(MinimapProbe_Stats().state == MMP_RUN && PatternDiff(bgra, true) == 0);
		// minimap_probe=1: resolved and logged, no copy
		{
			const float zero[4] = { 0, 0, 0, 0 };
			g_ctx->ClearRenderTargetView(rtv, zero);
		}
		Present(0);
		CHECK(MinimapProbe_Stats().state == MMP_OFF);
		mk = LogMark();
		const uint32_t r0 = MinimapProbe_Stats().resolved;
		const uint64_t k1 = MinimapProbe_Stats().copies;
		WriteBlock(33, 320, 190, 3, gen++);
		Present(1, 3);
		CHECK(MinimapProbe_Stats().resolved == r0 + 1 && MinimapProbe_Stats().copies == k1 && PatternDiff(mm, false) > 0);
		CHECK(LogHasSince(mk, "CopyResource ALLOWED") && !LogHasSince(mk, "test pattern made"));
		// 1 -> 2 at run time: the pattern is made at the next Present without a new broadcast
		Present(2, 2);
		CHECK(MinimapProbe_Stats().copies == k1 + 2 && PatternDiff(mm, false) == 0);
		// the composite releases its resources (resize): the same block is resolved again at the next Present
		MinimapProbe_Shutdown("test resize");
		Present(2);
		CHECK(MinimapProbe_Stats().resolved == r0 + 2 && MinimapProbe_Stats().copies == k1 + 3);
		// ticket 5949: 450 broadcasts use up the part's 400 ordinary lines; the faults below are written all the same
		mk = LogMark();
		for (int i = 0; i < 450; ++i) { WriteBlock(33, 320, 190, 3, gen); Present(1); }
		CHECK(LogHasSince(mk, "minimap_probe: 400 ordinary lines written in this process, the limit"));
		gen++;
		// an unreadable table: LOUD, off for the load
		MinimapProbe_TestViewTable((uintptr_t)reserved, kMax);
		mk = LogMark();
		WriteBlock(33, 320, 190, 3, gen++);
		Present(2, 2);
		CHECK(MinimapProbe_Stats().state == MMP_LOAD_OFF && LogHasSince(mk, "unreadable"));
		// probe 0: off, released
		Present(0);
		CHECK(MinimapProbe_Stats().state == MMP_OFF);
		// without a test table and without a validated EXE: refused for the process, never a read
		MinimapProbe_TestViewTable(0, 0);
		mk = LogMark();
		WriteBlock(33, 320, 190, 3, gen++);
		Present(2, 2);
		CHECK(MinimapProbe_Stats().state == MMP_FAILED && LogHasSince(mk, "REFUSED: the composite did not validate the EXE image"));
		printf("minimap_copy_host: probe: done\n");
	}

	// ---- 4. ticket 5203: the server's minimap copy (part 3) end to end -------------------------------------------------
	// A fake server in this process makes the two shared textures by the block's name rule (R8G8B8A8_TYPELESS, keyed mutex,
	// NT handle), writes them under the keyed mutex and publishes the server part; the composite's part 3 opens them by name
	// on the same WARP device and copies into the target of handle 33 (R8G8B8A8_UNORM: the same typeless group).
	{
		memset(g_section, 0, sizeof(g_section));
		MinimapProbe_TestViewTable((uintptr_t)g_tab, kMax);
		MinimapServer_ResetForTest();
		ID3D11Device1* dev1 = nullptr;
		CHECK(SUCCEEDED(g_dev->QueryInterface(__uuidof(ID3D11Device1), (void**)&dev1)) && dev1);
		VPShellMinimapLive* L = VPSHELL_MMLIVE(Hdr());
		MinimapServerEnv env = {};
		env.dev = g_dev; env.dev1 = dev1; env.ctx = g_ctx; env.hdr = Hdr(); env.enabled = 1; env.log = Log;
		const uint32_t pid = GetCurrentProcessId();
		ID3D11Texture2D* stex[2] = {};
		IDXGIKeyedMutex* skm[2] = {};
		HANDLE sh[2] = {};
		auto makeServer = [&](uint32_t epoch, UINT w, UINT h) -> bool {
			bool ok = true;
			for (int i = 0; i < 2; ++i)
			{
				if (skm[i]) { skm[i]->Release(); skm[i] = nullptr; }
				if (stex[i]) { stex[i]->Release(); stex[i] = nullptr; }
				if (sh[i]) { CloseHandle(sh[i]); sh[i] = nullptr; }
				D3D11_TEXTURE2D_DESC d = {};
				d.Width = w; d.Height = h; d.MipLevels = 1; d.ArraySize = 1; d.Format = DXGI_FORMAT_R8G8B8A8_TYPELESS;
				d.SampleDesc.Count = 1; d.Usage = D3D11_USAGE_DEFAULT; d.BindFlags = D3D11_BIND_SHADER_RESOURCE;
				d.MiscFlags = D3D11_RESOURCE_MISC_SHARED_KEYEDMUTEX | D3D11_RESOURCE_MISC_SHARED_NTHANDLE;
				if (FAILED(g_dev->CreateTexture2D(&d, nullptr, &stex[i]))) { ok = false; continue; }
				IDXGIResource1* r = nullptr;
				wchar_t name[96];
				_snwprintf_s(name, 96, _TRUNCATE, VPSHELL_MMLIVE_TEXTURE_FMT, pid, epoch, (uint32_t)i);
				if (FAILED(stex[i]->QueryInterface(__uuidof(IDXGIResource1), (void**)&r)) ||
				    FAILED(r->CreateSharedHandle(nullptr, DXGI_SHARED_RESOURCE_READ | DXGI_SHARED_RESOURCE_WRITE, name, &sh[i])))
					ok = false;
				if (r) r->Release();
				if (FAILED(stex[i]->QueryInterface(__uuidof(IDXGIKeyedMutex), (void**)&skm[i]))) ok = false;
			}
			return ok;
		};
		// the server's write of slot i (key 0 or 1, as srv_minimap.cpp) with the pattern, R and B swapped when bgra
		auto serverWrite = [&](int i, bool bgra) -> bool {
			if (!skm[i]) return false;
			HRESULT hr = skm[i]->AcquireSync(0, 0);
			if (hr != S_OK) hr = skm[i]->AcquireSync(1, 0);
			if (hr != S_OK) return false;
			D3D11_TEXTURE2D_DESC d; stex[i]->GetDesc(&d);
			std::string px((size_t)d.Width * d.Height * 4, '\0');
			uint32_t* p = (uint32_t*)&px[0];
			for (UINT y = 0; y < d.Height; ++y)
				for (UINT x = 0; x < d.Width; ++x)
				{
					uint32_t c = MinimapProbe_PatternTexel(x, y, d.Width, d.Height);
					if (bgra) c = (c & 0xFF00FF00u) | ((c & 0xFFu) << 16) | ((c >> 16) & 0xFFu);
					p[y * d.Width + x] = c;
				}
			g_ctx->UpdateSubresource(stex[i], 0, nullptr, px.data(), d.Width * 4, 0);
			skm[i]->ReleaseSync(1);
			return true;
		};
		uint32_t seqS = 0;
		auto publish = [&](uint32_t state, uint32_t epoch, UINT w, UINT h, uint32_t slot, uint64_t picSeq, uint32_t loadGen) {
			L->seqS = ++seqS; if (!(L->seqS & 1)) L->seqS = ++seqS;
			L->serverPid = pid; L->state = state; L->epoch = epoch; L->width = w; L->height = h; L->dxgiFormat = DXGI_FORMAT_R8G8B8A8_TYPELESS;
			L->newestSlot = slot; L->picSeq = picSeq; L->picBoxGen = 1; L->picLoadGen = loadGen;
			L->seqS = ++seqS;
			LARGE_INTEGER q; QueryPerformanceCounter(&q); L->heartbeatQpc = q.QuadPart;
		};
		auto presentS = [&](int n) { for (int k = 0; k < n; ++k) MinimapServer_OnPresent(env); };
		auto clearTarget = [&]() { const float zero[4] = { 0, 0, 0, 0 }; g_ctx->ClearRenderTargetView(rtv, zero); };
		const bool made = makeServer(1, 320, 190);
		CHECK(made);
		// nothing published: one look, nothing done
		presentS(3);
		CHECK(MinimapServer_Stats().copyState == VPMMC_NONE && MinimapServer_Stats().copies == 0 && L->copyState == 0);
		// published, no broadcast yet: WAITING
		CHECK(serverWrite(0, false));
		publish(VPMMS_PUBLISHING, 1, 320, 190, 0, 1, 7);
		size_t mk = LogMark();
		presentS(1);
		CHECK(L->copyState == VPMMC_WAITING && MinimapServer_Stats().copies == 0);
		CHECK(LogHasSince(mk, "minimap_server: TEST: a synthetic view table"));
		// the load's broadcast (gen 7): resolved, opened, copied once, LIVE with a fresh liveQpc
		clearTarget();
		WriteBlock(33, 320, 190, 3, 7);
		mk = LogMark();
		presentS(1);
		MinimapServerStats ss = MinimapServer_Stats();
		CHECK(ss.copies == 1 && ss.resolves == 1 && ss.opens == 2 && ss.copyState == VPMMC_LIVE);
		CHECK(L->copyState == VPMMC_LIVE && L->ackLoadGen == 7 && L->ackServerPid == pid && L->ackEpoch == 1 && L->liveQpc != 0 &&
		      L->copies == 1 && L->ackPicSeqLo == 1);
		CHECK(PatternDiff(mm, false) == 0);
		CHECK(LogHasSince(mk, "handle 33 resolved") && LogHasSince(mk, "two textures opened") && LogHasSince(mk, "LIVE"));
		// the same picture: no copy at the next Presents (the copy is per picture, not per Present)
		presentS(4);
		CHECK(MinimapServer_Stats().copies == 1 && L->copyState == VPMMC_LIVE);
		// a new picture in slot 1: copied
		CHECK(serverWrite(1, true));
		publish(VPMMS_PUBLISHING, 1, 320, 190, 1, 2, 7);
		presentS(2);
		CHECK(MinimapServer_Stats().copies == 2 && PatternDiff(mm, true) == 0 && L->ackPicSeqLo == 2);
		// a pulse frame of the proxy (the EXE rendered into the texture): the same picture copied again
		clearTarget();
		L->pulses = L->pulses + 1;
		presentS(1);
		CHECK(MinimapServer_Stats().copies == 3 && MinimapServer_Stats().pulseCopies == 1 && PatternDiff(mm, true) == 0);
		// the slot's keyed mutex held by the server: busy, retried at the next Present
		CHECK(skm[0] && skm[0]->AcquireSync(1, 0) == S_OK);
		{
			// publish slot 0 as newest while the "server" still holds it (a writer that has not released yet)
			publish(VPMMS_PUBLISHING, 1, 320, 190, 0, 3, 7);
			presentS(1);
			CHECK(MinimapServer_Stats().busy >= 1 && MinimapServer_Stats().copies == 3);
			skm[0]->ReleaseSync(1);
			presentS(1);
			CHECK(MinimapServer_Stats().copies == 4 && PatternDiff(mm, false) == 0);
		}
		// a stale heartbeat: not LIVE (the proxy keeps the EXE's minimap)
		L->heartbeatQpc = 1;
		presentS(1);
		CHECK(L->copyState == VPMMC_WAITING);
		publish(VPMMS_PUBLISHING, 1, 320, 190, 0, 3, 7);
		presentS(1);
		CHECK(L->copyState == VPMMC_LIVE);
		// the composite releases its resources (resize): opened and resolved again at the next Present
		MinimapServer_Shutdown("test resize");
		const uint32_t r0 = MinimapServer_Stats().resolves, o0 = MinimapServer_Stats().opens;
		clearTarget();
		presentS(1);
		CHECK(MinimapServer_Stats().resolves == r0 + 1 && MinimapServer_Stats().opens == o0 + 2 && PatternDiff(mm, false) == 0);
		// a new load (gen 8): no copy of gen 7's picture into it (picLoadGen must match), not LIVE until the server's picture
		WriteBlock(33, 320, 190, 3, 8);
		const uint64_t k0 = MinimapServer_Stats().copies;
		presentS(2);
		CHECK(MinimapServer_Stats().copies == k0 && L->copyState == VPMMC_WAITING && L->ackLoadGen == 8);
		publish(VPMMS_PUBLISHING, 1, 320, 190, 0, 4, 8);
		presentS(1);
		CHECK(MinimapServer_Stats().copies == k0 + 1 && L->copyState == VPMMC_LIVE);
		// the server recreates its textures (epoch 2): reopened by the new names
		CHECK(makeServer(2, 320, 190) && serverWrite(0, false));
		publish(VPMMS_PUBLISHING, 2, 320, 190, 0, 5, 8);
		const uint32_t o1 = MinimapServer_Stats().opens;
		presentS(1);
		CHECK(MinimapServer_Stats().opens == o1 + 2 && L->ackEpoch == 2 && L->copyState == VPMMC_LIVE);
		// ticket 5204's follow-up (minimap-server.md 4.11): the return to live. Until here the proxy's bit was never cleared
		// (bitCleared 0): the EXE may draw its own after any copy. The first Present that sees the bit cleared copies the same
		// picture once more; then nothing until something changes.
		{
			const uint64_t c0 = MinimapServer_Stats().copies;
			const uint32_t p0 = MinimapServer_Stats().pulseCopies;
			clearTarget();
			L->bitCleared = 1;
			mk = LogMark();
			presentS(1);
			CHECK(MinimapServer_Stats().copies == c0 + 1 && MinimapServer_Stats().reliveCopies == 1 && PatternDiff(mm, false) == 0);
			CHECK(LogHasSince(mk, "the proxy's bit is cleared again"));
			presentS(3);
			CHECK(MinimapServer_Stats().copies == c0 + 1);
			// a Present held over 1 s: the proxy sets the bit back (a live loss) and the EXE draws its own picture (cleared
			// target): no copy while the bit is set (the EXE would draw over it)
			L->bitCleared = 0;
			L->liveLosses = L->liveLosses + 1;
			clearTarget();
			presentS(2);
			CHECK(MinimapServer_Stats().copies == c0 + 1 && PatternDiff(mm, false) != 0);
			// back to live, the same picture seq and no pulse: copied again at once (before the fix the EXE's frame stayed)
			L->bitCleared = 1;
			presentS(1);
			CHECK(MinimapServer_Stats().copies == c0 + 2 && MinimapServer_Stats().reliveCopies == 2 && PatternDiff(mm, false) == 0);
			presentS(2);
			CHECK(MinimapServer_Stats().copies == c0 + 2);
			// a loss and a return between two Presents (no Present saw the bit set): liveLosses moved, copied again
			clearTarget();
			L->liveLosses = L->liveLosses + 1;
			presentS(1);
			CHECK(MinimapServer_Stats().copies == c0 + 3 && MinimapServer_Stats().reliveCopies == 3 && PatternDiff(mm, false) == 0);
			// the return to live while the server holds the slot: busy, the copy stays pending and is made at the next Present
			L->bitCleared = 0;
			presentS(1);
			clearTarget();
			CHECK(skm[0] && skm[0]->AcquireSync(1, 0) == S_OK);
			L->bitCleared = 1;
			const uint32_t b0 = MinimapServer_Stats().busy;
			presentS(1);
			CHECK(MinimapServer_Stats().busy == b0 + 1 && MinimapServer_Stats().copies == c0 + 3);
			skm[0]->ReleaseSync(1);
			presentS(1);
			CHECK(MinimapServer_Stats().copies == c0 + 4 && MinimapServer_Stats().reliveCopies == 4 && PatternDiff(mm, false) == 0);
			presentS(2);
			CHECK(MinimapServer_Stats().copies == c0 + 4 && MinimapServer_Stats().pulseCopies == p0 && L->copyState == VPMMC_LIVE);
			L->bitCleared = 0;
		}
		// ticket 5729: the minimap switched off in a running game: the proxy's block says OFF while the server still publishes,
		// even a new picture: nothing is copied over the EXE's own (the cleared target), not LIVE. On again: the newest
		// picture is copied at the first Present and LIVE is back, 0-1-0-1
		for (int round = 0; round < 2; ++round)
		{
			const uint64_t c0 = MinimapServer_Stats().copies;
			const uint64_t seq = 6 + 2 * (uint64_t)round;
			L->boxState = VPMMBOX_OFF;
			L->bitCleared = 0;
			L->liveLosses = L->liveLosses + 1;
			clearTarget();
			publish(VPMMS_PUBLISHING, 2, 320, 190, 0, seq, 8);
			mk = LogMark();
			presentS(3);
			CHECK(MinimapServer_Stats().copies == c0 && L->copyState == VPMMC_NONE && PatternDiff(mm, false) != 0);
			CHECK(LogHasSince(mk, "the game draws its own minimap again"));
			L->boxState = VPMMBOX_OK;
			presentS(1);
			CHECK(MinimapServer_Stats().copies == c0 + 1 && L->copyState == VPMMC_LIVE && PatternDiff(mm, false) == 0);
			// the same picture over the EXE's own frames of the time in between (the EXE drew after the copy, the bit then cleared)
			clearTarget();
			L->bitCleared = 1;
			presentS(1);
			CHECK(MinimapServer_Stats().copies == c0 + 2 && PatternDiff(mm, false) == 0);
		}
		L->bitCleared = 0;
		// the server stops publishing: NONE
		publish(VPMMS_WAITING, 2, 320, 190, 0, 5, 8);
		presentS(1);
		CHECK(L->copyState == VPMMC_NONE);
		// a server size the target does not take: LOUD, FAILED for this load and epoch
		CHECK(makeServer(3, 160, 100) && serverWrite(0, false));
		publish(VPMMS_PUBLISHING, 3, 160, 100, 0, 6, 8);
		WriteBlock(33, 320, 190, 3, 8);
		mk = LogMark();
		presentS(2);
		CHECK(L->copyState == VPMMC_FAILED && LogHasSince(mk, "does not take the server's 160 x 100"));
		// a target that cannot be resolved: FAILED, LOUD
		CHECK(makeServer(4, 320, 190) && serverWrite(0, false));
		publish(VPMMS_PUBLISHING, 4, 320, 190, 0, 7, 9);
		WriteBlock(50, 320, 190, 3, 9);
		mk = LogMark();
		presentS(1);
		CHECK(L->copyState == VPMMC_FAILED && LogHasSince(mk, "NOT resolved"));
		// no texture by that name (the server's epoch names textures that do not exist): WAITING, LOUD, retried later
		WriteBlock(33, 320, 190, 3, 10);
		publish(VPMMS_PUBLISHING, 99, 320, 190, 0, 8, 10);
		mk = LogMark();
		presentS(1);
		CHECK(L->copyState == VPMMC_WAITING && LogHasSince(mk, "OpenSharedResourceByName"));
		// the kill switch: nothing at all
		const MinimapServerStats before = MinimapServer_Stats();
		env.enabled = 0;
		presentS(3);
		CHECK(MinimapServer_Stats().opens == before.opens && MinimapServer_Stats().copies == before.copies);
		for (int i = 0; i < 2; ++i) { if (skm[i]) skm[i]->Release(); if (stex[i]) stex[i]->Release(); if (sh[i]) CloseHandle(sh[i]); }
		MinimapServer_Shutdown("test end");
		if (dev1) dev1->Release();
		// the family rule
		CHECK(MinimapCopy_SameRgba8Family(DXGI_FORMAT_R8G8B8A8_TYPELESS, DXGI_FORMAT_R8G8B8A8_UNORM) &&
		      MinimapCopy_SameRgba8Family(DXGI_FORMAT_R8G8B8A8_UNORM_SRGB, DXGI_FORMAT_R8G8B8A8_TYPELESS) &&
		      !MinimapCopy_SameRgba8Family(DXGI_FORMAT_B8G8R8A8_UNORM, DXGI_FORMAT_R8G8B8A8_TYPELESS));
		printf("minimap_copy_host: server copy: done (%llu copies)\n", (unsigned long long)MinimapServer_Stats().copies);
	}

	if (g_fails) { printf("minimap_copy_host: FAILED %d of %d checks\n", g_fails, g_checks); return 1; }
	printf("minimap_copy_host: OK %d checks\n", g_checks);
	return 0;
}
