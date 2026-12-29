// minimap_copy.h - the EXE's minimap texture as a CopyResource target, inside shell_composite.dll (epic 0377; ticket
// 5200 R2, the probe of premise M2; ticket 5203 builds the server's copy on the same functions). Written 2026-12-01 for
// this repository (GPL-3.0-or-later). Findings and how to run it: research/05-graphics-composition/minimap-server.md 1.5.
//
// What the EXE does (minimap-server.md 1, R1 [L]): its Minimap system owns one texture (320 x 190 on build 4390913) and
// raises Events.MinimapTextureBroadcastEvent(handle, width, height, paddingX) at the load and on
// UI.RequestMinimapBroadcast(); the panel shows the texture through that handle. The handle is an index of the EXE's view
// table (pxw_tex_views: 12 bytes per handle, the first words D3D11 views), the same table overlay_tap.cpp reads.
//
// Two parts:
//   1. the reusable part (MinimapCopy_*): resolve a handle through a view table with guarded reads to the texture behind
//      it, judge whether CopyResource may write it from a texture of ours, copy into it under SEH. No state, no log; 5203
//      calls these with its own shared textures as the source.
//   2. the probe (MinimapProbe_*; composite key minimap_probe, a TEST switch, default 0): at every Present it reads the
//      main section's VPShellMinimap block (written by the proxy's bridge, shell_shared.h), resolves the handle again
//      whenever the block's sequence changed, logs one line with the texture's description, and with minimap_probe=2 copies
//      a fixed test pattern (an 8 x 8 checker of two colours, a green top-left cell and a 1-px red border) into the EXE's
//      texture at every Present. Any failure logs one LOUD line and turns the probe off until the next load (a block with
//      another load generation); never a crash, never a wait.
// Safety: every read of EXE memory goes through a guarded read (bounds + SEH), the EXE is checked by a byte pattern
// before the first read, and the only write is CopyResource into the EXE's own texture on the EXE's own device (a GPU
// copy: no code byte, no EXE data written, D228). The test pattern is the probe's only source.
#pragma once
#include <windows.h>
#include <d3d11.h>
#include <d3d11_1.h>   // ticket 5203: ID3D11Device1 (OpenSharedResourceByName)
#include <stdint.h>
#include <stddef.h>
#include "shell_shared.h"

// ---- 1. the reusable part ---------------------------------------------------------------------------------------------
enum MinimapResolveResult
{
	MMR_OK = 0,
	MMR_NO_HANDLE = 1,      // handle 0 or not below the table's bound
	MMR_UNREADABLE = 2,     // the table entry could not be read
	MMR_NO_VIEW = 3,        // no word of the entry is a D3D11 view or texture made by this device's runtime
	MMR_FAULT = 4,          // an access violation in the view object (stale or not a view)
	MMR_OTHER_DEVICE = 5,   // the texture belongs to another device than the one given
};
enum MinimapViewKind { MMV_NONE = 0, MMV_SRV = 1, MMV_RTV = 2, MMV_TEXTURE = 3 };

// The vtables of a texture, a shader resource view and a render target view made on dev: a table word is taken for a
// D3D11 object only when its first pointer is one of these (as overlay_tap.cpp's check).
struct MinimapViewRefs
{
	ID3D11Device* dev;      // not AddRef'd: identity only
	uintptr_t vt[3];        // texture, SRV, RTV
};
bool MinimapCopy_MakeRefs(ID3D11Device* dev, MinimapViewRefs* refs);

struct MinimapTarget
{
	uint32_t handle;
	uint32_t entry[2];      // the entry's first two words as read
	int word;               // which word the texture came from (0 or 1), -1 none
	int viewKind;           // MinimapViewKind of that word
	uint32_t viewFormat;    // the view's DXGI format (0 for a texture word)
	ID3D11Texture2D* tex;   // AddRef'd (MinimapCopy_Release)
	D3D11_TEXTURE2D_DESC desc;
};

// handle -> viewTab + 12 * handle -> the texture behind the first D3D11 word. MMR_OK fills out (tex AddRef'd); else a
// MinimapResolveResult with one line in why.
uint32_t MinimapCopy_Resolve(const MinimapViewRefs& refs, uintptr_t viewTab, uint32_t viewMax, uint32_t handle,
                             MinimapTarget* out, char* why, size_t whyN);
void MinimapCopy_Release(MinimapTarget* t);

// Whether CopyResource may write a texture of this description from a source of ours made with MinimapCopy_SourceDesc:
// usage DEFAULT or STAGING (not IMMUTABLE, not DYNAMIC), one sample, no depth-stencil binding. False with the reason.
bool MinimapCopy_Copyable(const D3D11_TEXTURE2D_DESC& d, char* why, size_t whyN);
// The description of a source for target d: the same size, mips, array, format and sample count; usage DEFAULT, bound
// as a shader resource, no CPU access, no misc flags.
D3D11_TEXTURE2D_DESC MinimapCopy_SourceDesc(const D3D11_TEXTURE2D_DESC& d);
// Whether src may be copied into target (CopyResource's rules: the same size, mips, array, sample count and format).
bool MinimapCopy_SourceFits(const D3D11_TEXTURE2D_DESC& target, const D3D11_TEXTURE2D_DESC& src, char* why, size_t whyN);
// CopyResource(t.tex, src) under SEH; false with why on an exception or a source that does not fit.
bool MinimapCopy_CopyInto(ID3D11DeviceContext* ctx, const MinimapTarget& t, ID3D11Texture2D* src, char* why, size_t whyN);
// "320 x 190, mips 1, array 1, format 28, samples 1/0, usage 0, bind 0x28, cpu 0x0, misc 0x0"
void MinimapCopy_DescText(const D3D11_TEXTURE2D_DESC& d, char* out, size_t n);
const char* MinimapCopy_ViewKindName(int kind);
// The block under its seqlock: true when seq was even, non-zero and unchanged across the copy and the version is known.
bool MinimapCopy_ReadBlock(const VPShellHeader* hdr, VPShellMinimap* out);

// ---- 2. the probe (ticket 5200) ----------------------------------------------------------------------------------------
struct MinimapProbeEnv
{
	ID3D11Device* dev;            // the EXE's device (the composite's target device)
	ID3D11DeviceContext* ctx;     // its immediate context
	VPShellHeader* hdr;           // the mapped main section (null when not open)
	uint32_t exeBase;             // module base of the EXE
	int32_t exeValidated;         // > 0 when the composite validated the EXE image
	int probe;                    // minimap_probe: 0 off, 1 resolve and log, 2 also copy the test pattern at every Present
	void (*log)(const char* fmt, ...);
};
// Render thread, every Present of the target swap chain. One flag test when probe is 0.
void MinimapProbe_OnPresent(const MinimapProbeEnv& env);
// The composite releases its device resources (resize, retarget, unload): the target and the pattern are dropped and the
// next Present resolves the handle of the current block again.
void MinimapProbe_Shutdown(const char* why);

// Tests (shell/tests/minimap_copy_host.cpp): the EXE's checks are skipped and this table is read instead (0 = the EXE).
void MinimapProbe_TestViewTable(uintptr_t viewTab, uint32_t viewMax);
// The EXE checks on the image at base: the build, the carried symbols and the view table's byte pattern. The table's
// address, or 0 with why.
uintptr_t MinimapProbe_ExeViewTable(uint32_t base, char* why, size_t whyN);
// Fake images for the pattern tests (ShellExeSpan / ShellExeLay of the probe's pattern table).
uint32_t MinimapProbe_ImageBytes(int build);
bool MinimapProbe_WritePatterns(int build, uint32_t base, uint32_t imageBytes, int broken);
enum { MMP_OFF = 0, MMP_RUN = 1, MMP_LOAD_OFF = 2, MMP_FAILED = 3 };
struct MinimapProbeStats
{
	int state;                    // MMP_*
	uint32_t blocksSeen;          // block sequences acted on
	uint32_t resolved, resolveFailures;
	uint64_t copies;
	uint32_t loudLines;
	uint32_t loadGen;             // the block's load generation last acted on
	uint32_t handle;              // the handle resolved last (0 none)
	int copyable;                 // the last resolved texture: 1 CopyResource may write it, 0 not
};
MinimapProbeStats MinimapProbe_Stats();
// The test pattern's texel (x, y) of a w x h image, as R, G, B, A bytes in memory order (0xAABBGGRR).
uint32_t MinimapProbe_PatternTexel(uint32_t x, uint32_t y, uint32_t w, uint32_t h);

// ---- 3. the server's minimap copy (ticket 5203; research/05-graphics-composition/minimap-server.md 4) -----------------
// At every Present of the target swap chain: when the server publishes (VPShellMinimapLive's server part, shell_shared.h)
// and the proxy's broadcast block names the EXE's minimap texture, the newest of the server's two shared textures is
// copied into it (keyed mutex key 1 held for the copy) whenever the server's picture sequence changed, the proxy gave a
// pulse frame (the EXE's own render wrote the texture in it) or the target was resolved anew. The copy state goes into the
// block's compositor part (LIVE with a fresh liveQpc at every Present while: the target resolved for the block's load
// generation, the server publishing with a heartbeat younger than kMmsHeartbeatMs, a copy of this load done and the last
// copy succeeded); the proxy clears the EXE's minimap view bit only while it reads LIVE. Any failure: one LOUD line (their
// bound: log_lines.h), the state FAILED until another server epoch or load generation; the EXE then draws its own minimap.
// The probe (part 2) and this part never run together: with minimap_probe not 0 this part does nothing.
struct MinimapServerEnv
{
	ID3D11Device* dev;            // the EXE's device
	ID3D11Device1* dev1;          // the same, ID3D11Device1 (OpenSharedResourceByName); null: nothing is opened
	ID3D11DeviceContext* ctx;
	VPShellHeader* hdr;           // the mapped main section (null when not open)
	uint32_t exeBase;
	int32_t exeValidated;
	int enabled;                  // composite key minimap_server (default 1; 0 = this part never runs: a kill switch)
	void (*log)(const char* fmt, ...);
};
enum { kMmsHeartbeatMs = 2000 };
void MinimapServer_OnPresent(const MinimapServerEnv& env);
// The composite releases its device resources (resize, retarget, unload): the opened textures and the target are dropped;
// the next Present opens and resolves again.
void MinimapServer_Shutdown(const char* why);
struct MinimapServerStats
{
	int copyState;                // VPShellMmCopyState
	uint32_t resolves, resolveFailures, opens, openFailures;
	uint64_t copies;
	uint32_t copyFailures, busy;  // busy: the slot's keyed mutex held by the server at a Present (the copy is retried)
	uint32_t pulseCopies;         // copies made because the proxy gave a pulse frame
	uint32_t reliveCopies;        // copies made because the proxy's bit was cleared again after it was set (4.11)
	uint32_t loudLines;
	uint32_t loadGen, epoch, serverPid;
};
MinimapServerStats MinimapServer_Stats();
void MinimapServer_ResetForTest();
// The R8G8B8A8 family (TYPELESS, UNORM, UNORM_SRGB, UINT, SNORM, SINT): CopyResource's "same typeless group" rule.
bool MinimapCopy_SameRgba8Family(uint32_t a, uint32_t b);
