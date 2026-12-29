// unit_filter_host.cpp - the stand-in host of the unit-draw filter (epic 0040, issue 4752; shell/tests/test_unit_filter.py).
// Written 2026-11-17 for this repository (GPL-3.0-or-later). Test program only, never shipped.
//
// A D3D11 program like the EXE in the respects the filter depends on, and its own "server": it creates the main section
// (VPShellHeader + the mode word, as server.exe does), loads shell_composite.dll, waits until the composite's inline hooks
// are in place, then draws every frame the same twelve cells on the immediate context and twelve on a deferred context
// (recorded, finished, executed), each cell a triangle into its own 8 x 8 part of a render target with one (VS, PS) pair:
//
//   cell entry                      VS (program)            PS (program)            dropped while the latch says so
//   0    DrawIndexedInstanced       0 VS 29a0b061           2 PS 60d270e1 (90)      yes
//   1    DrawIndexed                0                       3 PS 5def4f99 (89)      yes
//   2    Draw                       1 VS 82e59838           4 PS 0e7a3566 (87)      yes
//   3    DrawInstanced              0                       2                       yes
//   4    DrawIndexedInstancedIndirect 0                     2                       yes
//   5    DrawInstancedIndirect      0                       3                       yes
//   6    DrawIndexedInstanced       other                   other                   no (unmarked)
//   7    DrawIndexedInstanced       5 VS 8cb52b96 (mask)    6 PS 72c27aea (mask)    no (the mask pass)
//   8    DrawIndexedInstanced       other                   2                       no (second check: not its pair's VS)
//   9    DrawIndexedInstanced       1                       2                       no (second check)
//   10   DrawIndexedInstanced       10 VS da2382af (sel.)   11 PS 8d853988 (sel.)   no (the selection effect)
//   11   DrawIndexedInstanced       1                       other                   no (material 88's case: VS shared, PS not in the table)
// and one DrawAuto on the immediate context with the pair (0, 2) bound (no pixel: counted only). After Present it reads
// the target back: a cell holding its PS's colour passed ('P'), one still cleared was dropped ('D'), anything else is 'X'.
// One log line per frame: "F <n> imm=<12 chars> def=<12 chars> latched=<w> lpresent=<n> dropped=<n> passed_set=<n>
// fstate=0x<filterState>" (filterState: issue 4761).
//
// The programs' shaders are this host's own (compiled at run time by d3dcompiler_47, distinct per program); their SHA-256
// digests go to the composite in a test table (unit_filter_table, written by the test from --dump's files). Recognition:
//   default     path 1: the shaders are created after the composite's hooks are in place;
//   --fake-exe  path 2: the shaders are created before the composite is loaded, and a fake EXE image (reserved region,
//               VPSHELL_EXE_BASE) holds the camera validation's patterns (exe_camera.h), the filter's create sites, handle
//               globals, shader level, device, renderer counts and per-stage object arrays (unit-draw-filter.md 3.2), the
//               program blobs at their VAs; --fake-bad KIND breaks one piece (the composite must refuse, nothing marked).
// Options: --dll P --log P --section NAME --frames N --hold-ms N --word F:W[:mid] (repeatable: at frame F write word W at
// the frame's start or after the immediate cells) --server ok|pid0|pidother|stale|nomagic|none|zeroblock --stale-until F
// --dump DIR (write the 24 shaders (14 units + other, 10 model)' bytecode files and exit) --wait-hooks all|present (present: only the Present hook is
// awaited, for runs with hook_units=0) --ring ok|stale|pidother|failed|stopped|nomagic|rebuilding (issue 4761: the
// liveness in the frame section's server block, the main header's magic and serverPid 0; --stale-until applies to it).
// --tailread ROUNDS [--tr-adapter N] (ticket 0758): only the tail read's offline cases (TailReadBench), then exit.
// --directread ROUNDS [--tr-adapter N] (ticket 0878): only the direct maps' read cases (DirectReadBench), then exit.
// --race N (ticket 5221, with --models): a worker thread records the skinned cells N times on a second deferred context
// while this thread maps their ids on the immediate context (MRace); one "R <f> draws= maps=" line per frame.
// --bb-worker N (ticket 5246, with --models): from frame 1 a worker thread records a model draw N times into the swap chain's
// back buffer and N times into the offscreen model target, alternating, on a deferred context of its own (MBbWorker); the
// back buffer's own Release is counted per thread (its vtable slot, BbRelease); one "BB <f> draws= rel_worker= rel_main="
// line per frame.
// --fork (ticket 4788, with --fake-exe and particle_tap=1): the Fork-like draws and the particle tap's reader (FRead below);
// --fake-bad fblob breaks a Fork program's blob (the tap's path 2 must refuse alone).
// --stall F:before|after (ticket 5728): no Present for --stall-ms (default 1800) in frame F, before its draws or after them;
// the server's heartbeat is silent meanwhile. Ticket 5889 (the latch kept while what it relies on lives): --stall-beat beats
// the heartbeat every 100 ms during the stall (a live server while the EXE freezes); --stall-draw draws the unit cells on the
// immediate context every 100 ms during the stall without a Present (the Present hook lost); --stall-other-chain: a second
// swap chain (own window and device, made before the composite is loaded) presents once 300 ms into the stall;
// --stall-ini KEY=VALUE writes [composite] KEY=VALUE into the composite's ini 300 ms into the stall (a live switch).
// --map-at F (ticket 5987, repeatable): before frame F's draws the camera block's gridSeq counts up, as at the end of a map and at the
// next one's start. Needs camera_test=stall in the composite's ini: else the composite writes its own block over it at every Present.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <shellapi.h>
#include <d3d11.h>
#include <d3dcompiler.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <vector>
#include <algorithm>
#include "shell_shared.h"
#include "shell_model_tap.h"
#include "shell_model_scene.h"
#include "../../server/src/render/landmarks/srv_model_r5.h"   // ticket 5774: the server's own choice of a tap's records (--server-draw)
#include "vp_frame.h"
#include "exe_camera.h"
#include "shell_particle_tap.h"   // ticket 4788 (--fork)
#include "fork_programs.h"
#include "../composite/tail_read.h"   // ticket 0758: --tailread (the composite's tail read, offline)

template <class T> static void SafeRelease(T*& p) { if (p) { p->Release(); p = nullptr; } }

static FILE* g_log;
static LARGE_INTEGER g_freq;
static int64_t Qpc() { LARGE_INTEGER t; QueryPerformanceCounter(&t); return t.QuadPart; }
static void Log(const char* fmt, ...)
{
	char buf[1024];
	va_list ap; va_start(ap, fmt); _vsnprintf_s(buf, _TRUNCATE, fmt, ap); va_end(ap);
	SYSTEMTIME st; GetLocalTime(&st);
	if (g_log) { fprintf(g_log, "[%02d:%02d:%02d.%03d] %s\n", st.wHour, st.wMinute, st.wSecond, st.wMilliseconds, buf); fflush(g_log); }
}

// ---------------------------------------------------------------------------------------------------------------------
// Options
// ---------------------------------------------------------------------------------------------------------------------
struct WordAt { int frame; uint32_t word; bool mid; };
// zeroblock: a live server whose mode block is all zero (a producer older than 4753: no writerPid, no word)
enum { SRV_OK, SRV_PID0, SRV_PIDOTHER, SRV_STALE, SRV_NOMAGIC, SRV_NONE, SRV_ZEROBLOCK, SRV_COUNT };
static const wchar_t* kSrvNames[] = { L"ok", L"pid0", L"pidother", L"stale", L"nomagic", L"none", L"zeroblock" };
// --ring KIND (issue 4761): the product's handover=ring form of the server: the main header's magic and serverPid stay 0
// and the liveness is in the <section>.Frame section's server block (vp_frame.h): ok (magic, version, serverPid = this
// process, state READY, a fresh heartbeat), stale (heartbeat 10 s old), pidother (serverPid is not the mode block's
// writerPid), failed / stopped (state FAILED / STOPPED), nomagic (magic 0), rebuilding (state REBUILDING: still live)
enum { RING_NONE, RING_OK, RING_STALE, RING_PIDOTHER, RING_FAILED, RING_STOPPED, RING_NOMAGIC, RING_REBUILDING, RING_COUNT };
static const wchar_t* kRingNames[] = { L"none", L"ok", L"stale", L"pidother", L"failed", L"stopped", L"nomagic", L"rebuilding" };
enum { BAD_NONE, BAD_LEVEL, BAD_BLOB, BAD_PUSH, BAD_CALL, BAD_STORE, BAD_PATTERN, BAD_HANDLE, BAD_NULLOBJ, BAD_STAGE, BAD_VSPTR, BAD_DEVICE,
	BAD_MBLOB, BAD_MSTORE, BAD_FBLOB, BAD_COUNT };   // ticket 4874: mblob, mstore break a model program's site only
static const wchar_t* kBadNames[] = { L"none", L"level", L"blob", L"push", L"call", L"store", L"pattern", L"handle", L"nullobj", L"stage", L"vsptr", L"device",
	L"mblob", L"mstore", L"fblob" };
// ticket 4874: --mset KIND, the identity set the host (as the server) publishes
enum { MSET_OK, MSET_NONE, MSET_TORN, MSET_BADHASH, MSET_BADMAGIC, MSET_PIDOTHER, MSET_BADVERSION, MSET_BOUNDS, MSET_GEN, MSET_COUNT };
static const wchar_t* kMsetNames[] = { L"ok", L"none", L"torn", L"badhash", L"badmagic", L"pidother", L"badversion", L"bounds", L"gen" };
static struct
{
	wchar_t dll[MAX_PATH] = L"", log[MAX_PATH] = L"", section[128] = L"", dump[MAX_PATH] = L"";
	int frames = 12, holdMs = 1500, server = SRV_OK, staleUntil = -1, bad = BAD_NONE, ring = RING_NONE;
	bool fakeExe = false;
	bool waitPresentOnly = false;   // --wait-hooks present: hook_units=0 runs (the filter's own hooks are not expected)
	std::vector<WordAt> words;
	// ticket 4874: the model scene (see the model section below)
	bool models = false;            // --models: draw the model cells, play the server's part of the model tap
	int mset = 0;                   // --mset KIND (MSET_*)
	uint32_t want = 0;              // --want BITS: the server's wantBits
	bool deferEarly = false;        // --defer-early: the deferred list is recorded before the immediate context's Maps
	int minst = 2;                  // --minst N: instances of the block cell (a big N exhausts the tap's budget)
	int setAt = 0;                  // --set-at F: the identity set is published at frame F (before: none)
	bool early = false;              // --early: the model resources are created before the composite is loaded
	int writeAt = -1;               // --write-at F: UpdateSubresource of t0 (texture 0) at frame F (its identity is cleared)
	int stallAt = -1;               // --stall F:before|after (ticket 5728): no Present for 1.8 s in frame F, before its draws or after
	bool stallAfter = false;        // them, so the composite clears its latch there (ticket 0040's one-second rule)
	int stallMs = 1800;             // ticket 5889: --stall-ms N, the stall's length
	bool stallBeat = false;         // ticket 5889: --stall-beat (see the top)
	bool stallDraw = false;         // ticket 5889: --stall-draw
	bool stallOther = false;        // ticket 5889: --stall-other-chain
	wchar_t stallIni[128] = L"";    // ticket 5889: --stall-ini KEY=VALUE
	// ticket 4879: --cpu draws two CPU-built cells (R32, immutable: block programs with 32-B vertices, material 3 with
	// 20-B ones) on the immediate context; --cpu-set held|never|always: when the host (as the server) puts their keys into
	// the identity set (held: once it has read both cells' buffers from the geometry section and found their bytes equal)
	bool cpu = false;
	int cpuSet = 0;
	int cpuStop = -1;                // ticket 0597: --cpu-stop F (see g_cStopped)
	int cpuLate = 0;                 // ticket 0597: --cpu-late F: cell 1 is drawn only from frame F
	int cpuPad = 0;                  // ticket 0597: --cpu-pad N: cell 1's vertex buffer is 60 + N bytes (3 vertices used)
	int cpuOver = 0;                 // ticket 5857: --cpu-over N: cell 0 draws 3 + N of its 6 indices (D3D reads 0 past the end)
	int race = 0;                    // ticket 5221: --race N (with --models): see MRace
	int bbWorker = 0;                // ticket 5246: --bb-worker N (with --models): see MBbWorker
	bool cpuFrag = false;            // ticket 0597: --cpu-frag: cell 0's vertex buffer is 112 bytes, its last 16 chosen so that the
	                                 // compositor copies it before the index buffer (lower table slot: unit_filter.cpp GeomSlot)
	// ticket 0719 (the composite's cached map): --map-mode whole|split|noover: how the slot-1 instance buffer is written each
	// frame (whole: one WRITE_DISCARD map; split: WRITE_DISCARD of its first half, then WRITE_NO_OVERWRITE of the rest; noover:
	// created with initial data and only ever mapped WRITE_NO_OVERWRITE); --map-pad N: N bytes after the instances that no
	// draw reads, written every frame (past the copy's high-water mark); --map-def: the deferred context maps the ids and the
	// palette buffers (WRITE_DISCARD, same contents) before its cells; --map-check: after each frame's command list ran, the
	// three buffers are copied to staging buffers and compared with what the host wrote ("B <f> inst=<r> ids=<r> pal=<r>",
	// r = ok or bad@<byte>)
	int mapMode = 0;
	int mapPad = 0;
	bool mapDef = false;
	// ticket 5234: --map-def-one ids|pal: the deferred context maps ONLY that buffer (WRITE_DISCARD), with contents of its own
	// (ids 2, 1, 0; the palette's values negated), before its cells; the other buffer stays the immediate context's
	int mapDefOne = 0;               // 0 none, 1 ids, 2 pal
	bool mapCheck = false;
	// ticket 5776: --inst-lead F:N (repeatable, ascending F): from frame F on, N bytes of other models' instances are written
	// before the cells' instances, so the slot-1 stream grows (or shrinks) and the cells' draws read at its end
	std::vector<WordAt> leads;
	// ticket 5776: --server-draw: the model cells are blended (half of the cell's colour over what is there), and after the
	// EXE's draws the host draws, as the server, each cell its tap of the frame before holds as DROPPED or HELD, and one it
	// knows that the tap lacks (the server's store); see MServerDraw
	bool serverDraw = false;
	// ticket 5774, with --server-draw: --hide F:MASK (repeatable): from frame F on the cells in MASK (bits 0..8 immediate, 9..17
	// deferred) are out of the camera's view: neither the EXE nor the server's store draws them. --set-keys F:MASK (repeatable):
	// at frame F the server publishes a new generation of the identity set with the cells 0..4 in MASK only. --server-lag F
	// (repeatable): the server draws frame F from the tap before the last one (a tap it did not get)
	std::vector<WordAt> hides, setKeys;
	std::vector<int> lags;
	std::vector<int> mapAt;          // ticket 5987: --map-at F
	int tailRead = 0;                // ticket 0758: --tailread ROUNDS (TailReadBench below; no composite, no section)
	int trAdapter = -1;              // ticket 0758: --tr-adapter N (DXGI order; -1 = the default adapter)
	int directRead = 0;              // ticket 0878: --directread ROUNDS (DirectReadBench below; no composite, no section)
	bool fork = false;               // ticket 4788: --fork (the Fork-like draws and the particle tap's reader)
} O;
enum { MM_WHOLE, MM_SPLIT, MM_NOOVER, MM_COUNT };
static const wchar_t* kMapModeNames[] = { L"whole", L"split", L"noover" };
enum { CS_HELD, CS_NEVER, CS_ALWAYS, CS_COUNT };
static const wchar_t* kCpuSetNames[] = { L"held", L"never", L"always" };

// ---------------------------------------------------------------------------------------------------------------------
// Shaders: 12 programs (unit_programs.h order: 0..4 DROP, 5..11 KEEP) and the "other" pair (ids 12 VS, 13 PS); ticket
// 4874: ids 14..23 = the ten model programs (shell_model_scene.h order: 0 VS, 1 PS, 2 PS, 3 VS, 4 VS, 5 VS, 6 PS, 7 PS,
// 8 VS, 9 VS), compiled and created always (the fake image holds their sites too), drawn only with --models
// ---------------------------------------------------------------------------------------------------------------------
enum { NSH = 36, MSH0 = 14, FSH0 = 24 };   // ticket 4788: ids 24..35 = the 12 Fork-like programs (kVPForkPrograms order)
static const bool kIsVs[NSH] = { true, true, false, false, false, true, false, false, true, false, true, false, true, false,
	true, false, false, true, true, true, false, false, true, true,
	true, true, false, false, false, false, false, false, false, false, false, false };
static ID3DBlob* g_code[NSH];
static ID3D11VertexShader* g_vsObj[NSH];
static ID3D11PixelShader* g_psObj[NSH];

static void Colour(int id, float c[3])
{
	if (id >= FSH0) { c[0] = 230.0f / 255.0f; c[1] = (float)(10 + (id - FSH0) * 19) / 255.0f; c[2] = 60.0f / 255.0f; return; }   // ticket 4788
	if (id >= MSH0) { c[0] = (float)(20 + (id - MSH0) * 23) / 255.0f; c[1] = 90.0f / 255.0f; c[2] = (float)(240 - (id - MSH0) * 20) / 255.0f; return; }
	c[0] = (float)((id + 1) * 17) / 255.0f; c[1] = 200.0f / 255.0f; c[2] = (float)(250 - id * 13) / 255.0f;
}

static bool Compile()
{
	for (int id = 0; id < NSH; ++id)
	{
		char src[512];
		if (kIsVs[id])
			_snprintf_s(src, _TRUNCATE, "float4 main(uint v : SV_VertexID) : SV_Position { float2 t = float2((v << 1) & 2, v & 2); "
				"return float4(t * float2(2, -2) + float2(-1, 1), %.3f, 1); }", 0.05 + 0.01 * id);
		else
		{
			float c[3]; Colour(id, c);
			_snprintf_s(src, _TRUNCATE, "float4 main(float4 p : SV_Position) : SV_Target { return float4(%.6f, %.6f, %.6f, 1); }", c[0], c[1], c[2]);
		}
		ID3DBlob* err = nullptr;
		HRESULT hr = D3DCompile(src, strlen(src), nullptr, nullptr, nullptr, "main", kIsVs[id] ? "vs_4_0" : "ps_4_0", D3DCOMPILE_OPTIMIZATION_LEVEL1, 0, &g_code[id], &err);
		if (FAILED(hr)) { Log("compile %d failed 0x%08X: %s", id, hr, err ? (const char*)err->GetBufferPointer() : ""); SafeRelease(err); return false; }
		SafeRelease(err);
	}
	return true;
}

static bool CreateShaders(ID3D11Device* dev)
{
	for (int id = 0; id < NSH; ++id)
	{
		HRESULT hr = kIsVs[id] ? dev->CreateVertexShader(g_code[id]->GetBufferPointer(), g_code[id]->GetBufferSize(), nullptr, &g_vsObj[id])
		                       : dev->CreatePixelShader(g_code[id]->GetBufferPointer(), g_code[id]->GetBufferSize(), nullptr, &g_psObj[id]);
		if (FAILED(hr)) { Log("create %d failed 0x%08X", id, hr); return false; }
	}
	return true;
}

// ---------------------------------------------------------------------------------------------------------------------
// Fake EXE image for path 2 (the facts of unit-draw-filter.md 3.2, written down here independently of unit_filter.cpp)
// ---------------------------------------------------------------------------------------------------------------------
struct Site { uint32_t va, pushAt, callAt, storeAt, handleGlobal; };
// 0..11 the units' programs; 12..21 (ticket 4874) the model programs, from render/evidence/0561/4874/p5_sites.txt
static const int kNSites = 34;   // ticket 4788: 22..33 the Fork programs, from render/evidence/0042/4788/fork_sites.py's output
static inline int SiteShader(int i) { return i < 12 ? i : i < 22 ? MSH0 + (i - 12) : FSH0 + (i - 22); }   // the host's shader id of site i
static const Site kSites[kNSites] = {
	{ 0x6803140u, 0x4ee8e2u, 0x4ee8edu, 0x4ee907u, 0x2de1d5cu }, { 0x68005d0u, 0x4ee885u, 0x4ee890u, 0x4ee89au, 0x2de1d50u },
	{ 0x6813630u, 0x4eea2bu, 0x4eea36u, 0x4eea4bu, 0x2de1d8cu }, { 0x6811108u, 0x4ee9f5u, 0x4eea00u, 0x4eea15u, 0x2de1d84u },
	{ 0x680cc38u, 0x4ee989u, 0x4ee994u, 0x4ee9a9u, 0x2de1d74u }, { 0x6804e48u, 0x4ee902u, 0x4ee90du, 0x4ee922u, 0x2de1d60u },
	{ 0x6815328u, 0x4eea46u, 0x4eea51u, 0x4eea67u, 0x2de1d90u }, { 0x6812da0u, 0x4eea10u, 0x4eea1bu, 0x4eea30u, 0x2de1d88u },
	{ 0x6802938u, 0x4ee8c2u, 0x4ee8cdu, 0x4ee8e7u, 0x2de1d58u }, { 0x680e7f0u, 0x4ee9a4u, 0x4ee9afu, 0x4ee9c4u, 0x2de1d78u },
	{ 0x677f838u, 0x4edb5cu, 0x4edb67u, 0x4edb81u, 0x2de1a94u }, { 0x678a7e0u, 0x4edc03u, 0x4edc0eu, 0x4edc23u, 0x2de1aacu },
	{ 0x619f1e8u, 0x4ebbebu, 0x4ebbf6u, 0x4ebc0du, 0x2de158cu }, { 0x61a7d00u, 0x4ebcb4u, 0x4ebcbfu, 0x4ebcd4u, 0x2de15a8u },
	{ 0x61a56e8u, 0x4ebc7eu, 0x4ebc89u, 0x4ebc9eu, 0x2de15a0u }, { 0x619be88u, 0x4ebb91u, 0x4ebb9cu, 0x4ebbb6u, 0x2de1580u },
	{ 0x61a0cb0u, 0x4ebc28u, 0x4ebc33u, 0x4ebc4du, 0x2de1594u }, { 0x61a0320u, 0x4ebc08u, 0x4ebc13u, 0x4ebc2du, 0x2de1590u },
	{ 0x61a9c98u, 0x4ebccfu, 0x4ebcdau, 0x4ebcf1u, 0x2de15acu }, { 0x61a76f8u, 0x4ebc99u, 0x4ebca4u, 0x4ebcb9u, 0x2de15a4u },
	{ 0x619e9b0u, 0x4ebbceu, 0x4ebbd9u, 0x4ebbf0u, 0x2de1588u }, { 0x61a2bb8u, 0x4ebc48u, 0x4ebc53u, 0x4ebc68u, 0x2de1598u },
	{ 0x67712a8u, 0x4ed81bu, 0x4ed826u, 0x4ed840u, 0x2de1a04u }, { 0x6772b50u, 0x4ed83bu, 0x4ed846u, 0x4ed85bu, 0x2de1a08u },
	{ 0x6774468u, 0x4ed856u, 0x4ed861u, 0x4ed876u, 0x2de1a0cu }, { 0x6774918u, 0x4ed871u, 0x4ed87cu, 0x4ed891u, 0x2de1a10u },
	{ 0x6774ef0u, 0x4ed88cu, 0x4ed897u, 0x4ed8acu, 0x2de1a14u }, { 0x6775550u, 0x4ed8a7u, 0x4ed8b2u, 0x4ed8c7u, 0x2de1a18u },
	{ 0x6775ca0u, 0x4ed8c2u, 0x4ed8cdu, 0x4ed8e2u, 0x2de1a1cu }, { 0x6776230u, 0x4ed8ddu, 0x4ed8e8u, 0x4ed8fdu, 0x2de1a20u },
	{ 0x67768b0u, 0x4ed8f8u, 0x4ed903u, 0x4ed918u, 0x2de1a24u }, { 0x6776e80u, 0x4ed913u, 0x4ed91eu, 0x4ed933u, 0x2de1a28u },
	{ 0x6777578u, 0x4ed92eu, 0x4ed939u, 0x4ed94eu, 0x2de1a2cu }, { 0x6777f30u, 0x4ed949u, 0x4ed954u, 0x4ed96bu, 0x2de1a30u },
};
static const uint32_t kCreateVs = 0x8bbc40u, kCreatePs = 0x8bbbf0u, kRenderer = 0x3010570u, kDevice = 0x301057cu, kLevel = 0x2e49edcu,
	kPsObj = 0x300df68u, kVsObj = 0x300ef68u, kVsBc = 0x3006f68u, kVsSize = 0x3005f68u, kImageEnd = 0x6848000u;

static uint8_t* g_fake;
static uint8_t* g_renderer;
static inline uint8_t* FA(uint32_t va) { return g_fake + (va - VPEXE_IMAGE_BASE); }
static bool Commit(uint32_t va, size_t n)
{
	uintptr_t a = (uintptr_t)FA(va) & ~(uintptr_t)0xFFF, e = ((uintptr_t)FA(va) + n + 0xFFF) & ~(uintptr_t)0xFFF;
	return VirtualAlloc((void*)a, e - a, MEM_COMMIT, PAGE_READWRITE) != nullptr;
}
static void Put(uint32_t va, const void* p, size_t n) { memcpy(FA(va), p, n); }
static void Put32(uint32_t va, uint32_t v) { memcpy(FA(va), &v, 4); }
static uint32_t Abs(uint32_t va) { return (uint32_t)(uintptr_t)FA(va); }

static bool FakeExe(ID3D11Device* dev)
{
	g_fake = (uint8_t*)VirtualAlloc(nullptr, kImageEnd - VPEXE_IMAGE_BASE, MEM_RESERVE, PAGE_NOACCESS);
	if (!g_fake) { Log("fake EXE: reserve failed %u", GetLastError()); return false; }
	const uint32_t base = (uint32_t)(uintptr_t)g_fake;
	// Ticket 4964 (minimal, until 4965 converts this host): the camera part is laid out from the build table for build
	// 4390913, the build this host's other addresses are.
	const int build = kVpExeBuild4390913;
	VPCamSetBuild(build);
	bool ok = Commit(VPEXE_IMAGE_BASE, 0x1000);
	for (int i = 0; i < kVPCamNumSigs; ++i) ok = ok && Commit(VpExeVa(build, kVPCamSigs[i].sym), 96);
	ok = ok && Commit(VPCAM_VA_APP, 4) && Commit(VPCAM_VA_NUMVIEWS, 0x100) && Commit(VPCAM_VA_GRID, 0x100) && Commit(VPCAM_VA_PROJ, 0x140) && Commit(VPCAM_VA_VIEWPORT, 24);
	// the filter's pieces
	ok = ok && Commit(0x8bbbf0u, 0xC0) && Commit(0x4e5c20u, 8) && Commit(0x4e6099u, 8) && Commit(0x4edb50u, 0xE0) && Commit(0x4ee880u, 0x200);
	ok = ok && Commit(0x2de1a90u, 0x400) && Commit(kLevel, 4) && Commit(kVsSize, 0x1000) && Commit(kVsBc, 0x1000) && Commit(kPsObj, 0x2000) && Commit(kRenderer, 0x10);
	ok = ok && Commit(0x4ebb80u, 0x180) && Commit(0x2de1580u, 0x40);   // ticket 4874: the model programs' sites and handles
	ok = ok && Commit(0x4ed800u, 0x180) && Commit(0x2de1a00u, 0x40);   // ticket 4788: the Fork programs' sites and handles
	for (int i = 0; i < kNSites; ++i) ok = ok && Commit(kSites[i].va, g_code[SiteShader(i)]->GetBufferSize());
	if (!ok) { Log("fake EXE: commit failed %u", GetLastError()); return false; }
	uint8_t* b = g_fake;
	VpExeFakeHeader(b, build);
	if (!VpExeLaySigs(build, base, g_fake, kImageEnd - VPEXE_IMAGE_BASE, kVPCamSigs, kVPCamNumSigs, -1)) { Log("fake EXE: a camera pattern does not expand"); return false; }
	// instruction patterns: the create functions, the init's renderer and level reads
	struct P { uint32_t va; uint8_t n; uint8_t bytes[6]; int reloc; uint32_t relocVa; };
	const P pats[] = {
		{ 0x8bbbf0u, 1, { 0xA1 }, 1, kDevice }, { 0x8bbc11u, 6, { 0x8B, 0x8E, 0x5C, 0x04, 0x00, 0x00 }, -1, 0 }, { 0x8bbc1bu, 3, { 0x89, 0x14, 0x8D }, 3, kPsObj },
		{ 0x8bbc40u, 1, { 0xA1 }, 1, kDevice }, { 0x8bbc67u, 6, { 0x8B, 0x8E, 0x58, 0x04, 0x00, 0x00 }, -1, 0 }, { 0x8bbc73u, 3, { 0x89, 0x14, 0x8D }, 3, kVsObj },
		{ 0x8bbc8fu, 3, { 0x89, 0x1C, 0x95 }, 3, kVsBc }, { 0x8bbc9cu, 3, { 0x89, 0x3C, 0x85 }, 3, kVsSize },
		{ 0x4e5c20u, 2, { 0x8B, 0x0D }, 2, kRenderer }, { 0x4e6099u, 1, { 0xA1 }, 1, kLevel },
	};
	int pi = 0;
	for (const P& p : pats)
	{
		Put(p.va, p.bytes, p.n);
		if (p.reloc >= 0) Put32(p.va + p.reloc, Abs(p.relocVa));
		if (O.bad == BAD_PATTERN && pi == 2) FA(p.va)[1] ^= 0x01;
		++pi;
	}
	// the renderer, the device, the level
	g_renderer = (uint8_t*)calloc(1, 0x500);
	*(uint32_t*)(g_renderer + 0x458) = 128;   // VS count
	*(uint32_t*)(g_renderer + 0x45c) = 362;   // PS count
	Put32(kRenderer, (uint32_t)(uintptr_t)g_renderer);
	Put32(kDevice, O.bad == BAD_DEVICE ? 0x12345678u : (uint32_t)(uintptr_t)dev);
	Put32(kLevel, O.bad == BAD_LEVEL ? 9u : 10u);
	// the programs: create site, handle, object, blob
	uint16_t nextVs = 40, nextPs = 100;
	for (int i = 0; i < kNSites; ++i)
	{
		const Site& s = kSites[i];
		const int sh = SiteShader(i);
		const bool vs = kIsVs[sh];
		uint8_t push[5] = { 0x68 }; uint32_t a = Abs(s.va); memcpy(push + 1, &a, 4);
		if (O.bad == BAD_PUSH && i == 3) push[2] ^= 0x10;
		Put(s.pushAt, push, 5);
		uint8_t call[5] = { 0xE8 }; int32_t rel = (int32_t)((vs ? kCreateVs : kCreatePs) - (s.callAt + 5)); memcpy(call + 1, &rel, 4);
		if (O.bad == BAD_CALL && i == 1) call[1] ^= 0x04;
		Put(s.callAt, call, 5);
		uint8_t store[6] = { 0x66, 0xA3 }; uint32_t g = Abs(s.handleGlobal); memcpy(store + 2, &g, 4);
		if (O.bad == BAD_STORE && i == 5) store[0] = 0x90;
		Put(s.storeAt, store, 6);
		const uint16_t h = vs ? nextVs++ : nextPs++;
		Put(s.handleGlobal, &h, 2);
		const size_t size = g_code[sh]->GetBufferSize();
		Put(s.va, g_code[sh]->GetBufferPointer(), size);
		if (O.bad == BAD_BLOB && i == 2) FA(s.va)[size - 3] ^= 0x01;
		if (O.bad == BAD_MBLOB && i == 14) FA(s.va)[size - 3] ^= 0x01;   // ticket 4874: a model program's blob (PS f0e1f0a6's site)
		if (O.bad == BAD_MSTORE && i == 16) store[0] = 0x90, Put(s.storeAt, store, 6);   // a model program's handle store
		if (O.bad == BAD_FBLOB && i == 24) FA(s.va)[size - 3] ^= 0x01;   // ticket 4788: a Fork program's blob (PS 70ed01e8's site)
		if (vs)
		{
			Put32(kVsObj + 4 * h, (uint32_t)(uintptr_t)g_vsObj[sh]);
			Put32(kVsBc + 4 * h, O.bad == BAD_VSPTR && i == 0 ? Abs(s.va) + 4 : Abs(s.va));
			Put32(kVsSize + 4 * h, (uint32_t)size);
		}
		else
		{
			void* obj = g_psObj[sh];
			if (O.bad == BAD_NULLOBJ && i == 6) obj = nullptr;
			if (O.bad == BAD_STAGE && i == 2) obj = g_vsObj[0];
			Put32(kPsObj + 4 * h, (uint32_t)(uintptr_t)obj);
			if (O.bad == BAD_HANDLE && i == 4) { uint16_t big = 362; Put(s.handleGlobal, &big, 2); }
		}
	}
	wchar_t hex[16]; _snwprintf_s(hex, _TRUNCATE, L"%08X", base);
	SetEnvironmentVariableW(L"VPSHELL_EXE_BASE", hex);
	Log("fake EXE: image at 0x%08X, bad=%ls", base, kBadNames[O.bad]);
	return true;
}

// ---------------------------------------------------------------------------------------------------------------------
// The section ("the server")
// ---------------------------------------------------------------------------------------------------------------------
static HANDLE g_sec;
static VPShellHeader* g_hdr;
static VPShellMode* Mode() { return g_hdr ? VPSHELL_MODE(g_hdr) : nullptr; }
static HANDLE g_fsec;                // --ring: the <section>.Frame section (issue 4761)
static VPFrameServer* g_fsrv;

static bool MakeSection()
{
	if (O.server == SRV_NONE) return true;
	g_sec = CreateFileMappingW(INVALID_HANDLE_VALUE, nullptr, PAGE_READWRITE, 0, VPSHELL_SECTION_BYTES, O.section);
	if (!g_sec) { Log("section: CreateFileMapping failed %u", GetLastError()); return false; }
	g_hdr = (VPShellHeader*)MapViewOfFile(g_sec, FILE_MAP_ALL_ACCESS, 0, 0, VPSHELL_SECTION_BYTES);
	if (!g_hdr) return false;
	const uint32_t pid = GetCurrentProcessId();
	g_hdr->version = VPSHELL_VERSION;
	g_hdr->serverPid = O.server == SRV_PID0 ? 0 : pid;
	g_hdr->qpcFrequency = g_freq.QuadPart;
	g_hdr->heartbeatQpc = Qpc();
	Mode()->writerPid = O.server == SRV_PIDOTHER ? pid + 1 : O.server == SRV_ZEROBLOCK ? 0 : pid;
	Mode()->word = 0;
	MemoryBarrier();
	g_hdr->magic = O.server == SRV_NOMAGIC ? 0 : VPSHELL_MAGIC;
	if (O.ring != RING_NONE)
	{
		// the product's ring form: nothing of the liveness in the main header (4757 #4248)
		g_hdr->magic = 0;
		g_hdr->serverPid = 0;
		wchar_t n[192];
		_snwprintf_s(n, _TRUNCATE, L"%ls%ls", O.section, VPFRAME_SECTION_SUFFIX);
		g_fsec = CreateFileMappingW(INVALID_HANDLE_VALUE, nullptr, PAGE_READWRITE, 0, VPFRAME_SECTION_BYTES, n);
		if (!g_fsec) { Log("frame section: CreateFileMapping failed %u", GetLastError()); return false; }
		void* p = MapViewOfFile(g_fsec, FILE_MAP_ALL_ACCESS, 0, 0, VPFRAME_SECTION_BYTES);
		if (!p) return false;
		g_fsrv = VPFRAME_SERVER(p);
		g_fsrv->version = VPFRAME_VERSION;
		g_fsrv->serverPid = O.ring == RING_PIDOTHER ? pid + 1 : pid;
		g_fsrv->state = O.ring == RING_FAILED ? VPFS_FAILED : O.ring == RING_STOPPED ? VPFS_STOPPED : O.ring == RING_REBUILDING ? VPFS_REBUILDING : VPFS_READY;
		g_fsrv->qpcFrequency = g_freq.QuadPart;
		g_fsrv->heartbeatQpc = Qpc();
		MemoryBarrier();
		g_fsrv->magic = O.ring == RING_NOMAGIC ? 0 : VPFRAME_MAGIC;
		Log("frame section %ls: ring=%ls magic=%08X serverPid=%u state=%u", n, kRingNames[O.ring], g_fsrv->magic, g_fsrv->serverPid, g_fsrv->state);
	}
	Log("section %ls: server=%ls serverPid=%u writerPid=%u magic=%08X", O.section, kSrvNames[O.server], g_hdr->serverPid, Mode()->writerPid, g_hdr->magic);
	return true;
}

static void Heartbeat(int frame)
{
	if (!g_hdr) return;
	const bool stale = O.server == SRV_STALE && (O.staleUntil < 0 || frame < O.staleUntil);
	InterlockedExchange64(&g_hdr->heartbeatQpc, stale ? Qpc() - 10 * g_freq.QuadPart : Qpc());
	if (g_fsrv)
	{
		const bool rstale = O.ring == RING_STALE && (O.staleUntil < 0 || frame < O.staleUntil);
		InterlockedExchange64(&g_fsrv->heartbeatQpc, rstale ? Qpc() - 10 * g_freq.QuadPart : Qpc());
	}
}

static void ApplyWords(int frame, bool mid)
{
	for (const WordAt& w : O.words)
		if (w.frame == frame && w.mid == mid && Mode())
		{
			Mode()->word = w.word;
			InterlockedIncrement((volatile LONG*)&Mode()->changes);
			Log("word 0x%X written at frame %d (%s)", w.word, frame, mid ? "mid-frame" : "frame start");
		}
}

// ---------------------------------------------------------------------------------------------------------------------
// Drawing
// ---------------------------------------------------------------------------------------------------------------------
enum { E_DII, E_DI, E_D, E_DINST, E_DIIIND, E_DINSTIND };
struct Cell { int entry, vs, ps; };
static const Cell kCells[12] = {
	{ E_DII, 0, 2 }, { E_DI, 0, 3 }, { E_D, 1, 4 }, { E_DINST, 0, 2 }, { E_DIIIND, 0, 2 }, { E_DINSTIND, 0, 3 },
	{ E_DII, 12, 13 }, { E_DII, 5, 6 }, { E_DII, 12, 2 }, { E_DII, 1, 2 }, { E_DII, 10, 11 }, { E_DII, 1, 13 } };
static const int kCellPx = 8, kCells2 = 24;

static ID3D11Device* g_dev;
static ID3D11DeviceContext* g_imm;
static ID3D11DeviceContext* g_def;
static IDXGISwapChain* g_sc;
static ID3D11Texture2D* g_rt;
static ID3D11RenderTargetView* g_rtv;
static ID3D11Texture2D* g_stage;
static ID3D11Buffer* g_ib;
static ID3D11Buffer* g_argsII;
static ID3D11Buffer* g_argsInst;
static ID3D11Buffer* g_soVb;

static bool Resources()
{
	D3D11_TEXTURE2D_DESC td = {};
	td.Width = kCellPx * kCells2; td.Height = kCellPx; td.MipLevels = 1; td.ArraySize = 1; td.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
	td.SampleDesc.Count = 1; td.Usage = D3D11_USAGE_DEFAULT; td.BindFlags = D3D11_BIND_RENDER_TARGET;
	if (FAILED(g_dev->CreateTexture2D(&td, nullptr, &g_rt)) || FAILED(g_dev->CreateRenderTargetView(g_rt, nullptr, &g_rtv))) return false;
	td.Usage = D3D11_USAGE_STAGING; td.BindFlags = 0; td.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
	if (FAILED(g_dev->CreateTexture2D(&td, nullptr, &g_stage))) return false;
	const uint16_t idx[3] = { 0, 1, 2 };
	D3D11_BUFFER_DESC bd = {}; bd.ByteWidth = 8; bd.Usage = D3D11_USAGE_DEFAULT; bd.BindFlags = D3D11_BIND_INDEX_BUFFER;
	D3D11_SUBRESOURCE_DATA sd = { idx };
	if (FAILED(g_dev->CreateBuffer(&bd, &sd, &g_ib))) return false;
	const UINT a1[5] = { 3, 1, 0, 0, 0 }, a2[4] = { 3, 1, 0, 0 };
	bd.ByteWidth = 20; bd.BindFlags = 0; bd.MiscFlags = D3D11_RESOURCE_MISC_DRAWINDIRECT_ARGS; sd.pSysMem = a1;
	if (FAILED(g_dev->CreateBuffer(&bd, &sd, &g_argsII))) return false;
	bd.ByteWidth = 16; sd.pSysMem = a2;
	if (FAILED(g_dev->CreateBuffer(&bd, &sd, &g_argsInst))) return false;
	bd.ByteWidth = 256; bd.BindFlags = D3D11_BIND_VERTEX_BUFFER | D3D11_BIND_STREAM_OUTPUT; bd.MiscFlags = 0;
	if (FAILED(g_dev->CreateBuffer(&bd, nullptr, &g_soVb))) return false;
	return true;
}

static void DrawCells(ID3D11DeviceContext* c, int firstCell)
{
	c->OMSetRenderTargets(1, &g_rtv, nullptr);
	c->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
	c->IASetInputLayout(nullptr);
	c->IASetIndexBuffer(g_ib, DXGI_FORMAT_R16_UINT, 0);
	for (int i = 0; i < 12; ++i)
	{
		const Cell& k = kCells[i];
		D3D11_VIEWPORT vp = { (float)((firstCell + i) * kCellPx), 0, (float)kCellPx, (float)kCellPx, 0, 1 };
		c->RSSetViewports(1, &vp);
		c->VSSetShader(g_vsObj[k.vs], nullptr, 0);
		c->PSSetShader(g_psObj[k.ps], nullptr, 0);
		switch (k.entry)
		{
		case E_DII: c->DrawIndexedInstanced(3, 1, 0, 0, 0); break;
		case E_DI: c->DrawIndexed(3, 0, 0); break;
		case E_D: c->Draw(3, 0); break;
		case E_DINST: c->DrawInstanced(3, 1, 0, 0); break;
		case E_DIIIND: c->DrawIndexedInstancedIndirect(g_argsII, 0); break;
		case E_DINSTIND: c->DrawInstancedIndirect(g_argsInst, 0); break;
		}
	}
}

// ticket 5728: the stall of --stall; the server's heartbeat goes on after it (it did not stall). Ticket 5889: what goes on
// during it (--stall-beat, --stall-draw, --stall-other-chain, --stall-ini)
static IDXGISwapChain* g_sc2;   // ticket 5889: --stall-other-chain
static void Stall(int frame, bool after)
{
	if (frame != O.stallAt || after != O.stallAfter) return;
	if (!O.stallBeat && !O.stallDraw && !O.stallOther && !O.stallIni[0]) Sleep(O.stallMs);
	else
	{
		const int64_t t0 = Qpc();
		bool once = false;
		int beats = 0, draws = 0;
		for (;;)
		{
			const double ms = (double)(Qpc() - t0) * 1000.0 / (double)g_freq.QuadPart;
			if (ms >= O.stallMs) break;
			if (O.stallBeat) { Heartbeat(frame); beats++; }
			if (O.stallDraw) { DrawCells(g_imm, 0); g_imm->Flush(); draws++; }
			if (!once && ms >= 300.0)
			{
				once = true;
				if (g_sc2) { g_sc2->Present(0, 0); Log("stall: the second swap chain presented at %.0f ms", ms); }
				if (O.stallIni[0])
				{
					wchar_t kv[128]; wcsncpy_s(kv, O.stallIni, _TRUNCATE);
					wchar_t* eq = wcschr(kv, L'=');
					wchar_t ini[MAX_PATH]; wcsncpy_s(ini, O.dll, _TRUNCATE);
					wchar_t* slash = wcsrchr(ini, L'\\');
					if (eq && slash)
					{
						*eq = 0;
						wcscpy_s(slash + 1, MAX_PATH - (slash + 1 - ini), L"shell_composite.ini");
						const BOOL ok = WritePrivateProfileStringW(L"composite", kv, eq + 1, ini);
						Log("stall: wrote [composite] %ls=%ls into %ls at %.0f ms (%s)", kv, eq + 1, ini, ms, ok ? "ok" : "FAILED");
					}
					else Log("stall: --stall-ini needs KEY=VALUE and a --dll path");
				}
			}
			Sleep(100);
		}
		Log("stall: %d beats, %d draw rounds", beats, draws);
	}
	Heartbeat(frame);
	Log("stalled %.1f s in frame %d (%s the draws)%s%s%s%s", O.stallMs / 1000.0, frame, after ? "after" : "before", O.stallBeat ? " beat" : "",
	    O.stallDraw ? " draw" : "", O.stallOther ? " other-chain" : "", O.stallIni[0] ? " ini" : "");
}

static void Classify(const uint8_t* row, int firstCell, char* out)
{
	for (int i = 0; i < 12; ++i)
	{
		const uint8_t* p = row + ((firstCell + i) * kCellPx + kCellPx / 4) * 4;   // a pixel inside the cell's triangle
		float c[3]; Colour(kCells[i].ps, c);
		bool col = true;
		for (int k = 0; k < 3; ++k) if (abs((int)p[k] - (int)(c[k] * 255.0f + 0.5f)) > 1) col = false;
		out[i] = col ? 'P' : (p[0] == 0 && p[1] == 0 && p[2] == 0) ? 'D' : 'X';
	}
	out[12] = 0;
}

// ---------------------------------------------------------------------------------------------------------------------
// Ticket 4874: the model scene (--models). Nine cells per context, on the immediate and the deferred context, into a
// render target of their own with a depth view (cells 7 and 8 without one: the shadow mask's form):
//   cell  class    VS / PS (model program)   mesh  t0   set bits    dropped while
//   0     block    0 7ec4e9a5 / 1 c704c80b   0     0    cities      cities latched
//   1     single   3 c4bb25da / 2 f0e1f0a6   1     0    cities      cities latched (DrawIndexed; cb0 mapped per draw)
//   2     inst     0 / 2                     2     0    landmarks   landmarks latched
//   3     skinned  4 7a9e17f6 / 2            3     0    landmarks   landmarks latched (slot 1 ids, palette t27)
//   4     skinned  4 / 2                     4     0    cities      cities latched (two instances)
//   5     inst     0 / 2                     5     0    -           never (not in the set)
//   6     inst     0 / 2                     2     1    -           never (the same buffers and range, another t0)
//   7     inst     0 / 2                     2     0    landmarks   never (no depth view bound)
//   8     mask     5 88c2b7d4 / 7 e12e9eaf   2     0    -           never (pass 1, kept)
// The host also plays the server's part: the identity set section (keys computed here with the header's own hash
// functions over the bytes it uploaded), the control block's wantBits and setGeneration, and the reader of the tap's
// frames, which checks each frame's records against what it drew (keys, instance rows, cb0, palette, cb1, the PS t2-t4
// identities) and acks. One line per frame: "M <f> imm=<9> def=<9> fs2=0x.. dc= dl= pc= pl= seq= nd= ndrop= check=..".
// ---------------------------------------------------------------------------------------------------------------------
enum { MC_BLOCK, MC_SINGLE, MC_INST, MC_SKIN, MC_MASK };
struct MCell { int cls; int vsM, psM; int mesh; int tex0; int dsv; uint8_t setBits; };
static const int kMCells = 9;
static const MCell kMCellsT[kMCells] = {
	{ MC_BLOCK, 0, 1, 0, 0, 1, VPMODE_CITIES }, { MC_SINGLE, 3, 2, 1, 0, 1, VPMODE_CITIES }, { MC_INST, 0, 2, 2, 0, 1, VPMODE_LANDMARKS },
	{ MC_SKIN, 4, 2, 3, 0, 1, VPMODE_LANDMARKS }, { MC_SKIN, 4, 2, 4, 0, 1, VPMODE_CITIES }, { MC_INST, 0, 2, 5, 0, 1, 0 },
	{ MC_INST, 0, 2, 2, 1, 1, 0 }, { MC_INST, 0, 2, 2, 0, 0, VPMODE_LANDMARKS }, { MC_MASK, 5, 7, 2, 0, 0, 0 } };
static const int kMMeshes = 6;
static ID3D11Buffer* g_mIb[kMMeshes];
static ID3D11Buffer* g_mVb[kMMeshes];
static uint8_t g_mIbBytes[kMMeshes][16], g_mVbBytes[kMMeshes][64];
static ID3D11Texture2D* g_mTex[6];             // t0 (two), t1, t2, t3, t4
static ID3D11ShaderResourceView* g_mSrv[6];
static uint64_t g_mTexId[6];
static ID3D11Buffer* g_mInst;                  // slot 1, stride 64 (block instances, then the landmark instance)
static ID3D11Buffer* g_mIds;                   // slot 1, stride 4 (skinned ids)
static ID3D11Buffer* g_mPal;                   // t27: 3 ids x 96 rows
static ID3D11ShaderResourceView* g_mPalSrv;
static ID3D11Buffer* g_mCb0;                   // VS b0 (256 B), mapped per single draw on the drawing context
static ID3D11Buffer* g_mCb1;                   // VS b1 and PS b1 (352 B), mapped per frame on the immediate context
static ID3D11Texture2D* g_mRt;
static ID3D11RenderTargetView* g_mRtv;
static ID3D11Texture2D* g_mDs;
static ID3D11DepthStencilView* g_mDsv;
static ID3D11Texture2D* g_mStage;
static ID3D11Texture2D* g_sStage;              // ticket 5776: --server-draw: the model target after the server's part
static ID3D11BlendState* g_mHalf;   // ticket 5776: --server-draw: source x factor + target x (1 - factor)
static std::vector<float> g_instData, g_palData;   // this frame's contents (the reader's expectation)
static std::vector<uint8_t> g_instPad;              // ticket 0719: this frame's --map-pad bytes (after the instances)
static ID3D11Buffer* g_bStage;                      // ticket 0719: --map-check's read-back buffer
static float g_cb1Data[88];
static float g_cb0Data[2][16];                      // [0] immediate, [1] deferred: rows 0-3 of the single cell
static uint32_t g_idsData[3] = { 1, 0, 2 };         // cell 3: id 1; cell 4: ids 0, 2
static uint32_t g_idsDef[3] = { 2, 1, 0 };          // ticket 5234: --map-def-one ids: the deferred context's own ids
static std::vector<float> g_palDef;                 // ticket 5234: --map-def-one pal: the deferred context's own palette
// ticket 5234: what a context's skinned draws read this frame (the deferred one's own buffer under --map-def-one)
static const uint32_t* IdsOf(bool deferred) { return deferred && O.mapDefOne == 1 ? g_idsDef : g_idsData; }
static const float* PalOf(bool deferred) { return deferred && O.mapDefOne == 2 ? g_palDef.data() : g_palData.data(); }
static const int kMInstLand = 1;                    // instances of the landmark cells
static HANDLE g_msetMap;
static VPModelSetHeader* g_mset;
static HANDLE g_mctlMap;
static VPShellModelTapControl* g_mctl;
static uint32_t g_msetGen;

static bool CResources();        // ticket 4879 (the CPU-built cells, below)
static void CPublish(int f);
static bool MBuf(UINT bytes, UINT bind, D3D11_USAGE usage, const void* init, ID3D11Buffer** out, UINT misc = 0)
{
	D3D11_BUFFER_DESC bd = {}; bd.ByteWidth = bytes; bd.Usage = usage; bd.BindFlags = bind; bd.MiscFlags = misc;
	bd.CPUAccessFlags = usage == D3D11_USAGE_DYNAMIC ? D3D11_CPU_ACCESS_WRITE : 0;
	D3D11_SUBRESOURCE_DATA sd = { init };
	return SUCCEEDED(g_dev->CreateBuffer(&bd, init ? &sd : nullptr, out));
}

// a texture with a full mip chain of RGBA8 bytes filled from `seed`; its identity computed with the header's rule
static bool MTex(int i, UINT w, UINT h, UINT mips, int seed)
{
	std::vector<std::vector<uint8_t>> lv(mips);
	D3D11_SUBRESOURCE_DATA sd[8] = {};
	for (UINT m = 0; m < mips; ++m)
	{
		const UINT mw = std::max(1u, w >> m), mh = std::max(1u, h >> m);
		lv[m].resize((size_t)mw * mh * 4);
		for (size_t k = 0; k < lv[m].size(); ++k) lv[m][k] = (uint8_t)(seed * 31 + m * 7 + k * 13);
		sd[m].pSysMem = lv[m].data(); sd[m].SysMemPitch = mw * 4;
	}
	D3D11_TEXTURE2D_DESC td = {};
	td.Width = w; td.Height = h; td.MipLevels = mips; td.ArraySize = 1; td.Format = DXGI_FORMAT_R8G8B8A8_UNORM; td.SampleDesc.Count = 1;
	td.Usage = D3D11_USAGE_DEFAULT; td.BindFlags = D3D11_BIND_SHADER_RESOURCE;
	if (FAILED(g_dev->CreateTexture2D(&td, sd, &g_mTex[i])) || FAILED(g_dev->CreateShaderResourceView(g_mTex[i], nullptr, &g_mSrv[i]))) return false;
	const uint32_t m = VPModelTextureMip(w, h, mips);
	g_mTexId[i] = VPModelTextureHash(lv[m].data(), std::max(1u, w >> m) * 4, std::max(1u, w >> m), std::max(1u, h >> m), DXGI_FORMAT_R8G8B8A8_UNORM);
	return true;
}

static bool MResources()
{
	for (int m = 0; m < kMMeshes; ++m)
	{
		uint16_t idx[8] = { (uint16_t)(100 + m), 0, 1, 2, (uint16_t)m, (uint16_t)m, 7, 9 };
		float vb[16];
		for (int k = 0; k < 16; ++k) vb[k] = (float)(m * 10 + k);
		memcpy(g_mIbBytes[m], idx, 16); memcpy(g_mVbBytes[m], vb, 64);
		if (!MBuf(16, D3D11_BIND_INDEX_BUFFER, D3D11_USAGE_IMMUTABLE, idx, &g_mIb[m]) || !MBuf(64, D3D11_BIND_VERTEX_BUFFER, D3D11_USAGE_IMMUTABLE, vb, &g_mVb[m])) return false;
	}
	// t0 (two: 256 x 256 with 3 mips, the identity is mip 2), t1 64 x 64, t2-t4 8 x 8
	if (!MTex(0, 256, 256, 3, 1) || !MTex(1, 256, 256, 3, 2) || !MTex(2, 64, 64, 1, 3) || !MTex(3, 8, 8, 1, 4) || !MTex(4, 8, 8, 1, 5) || !MTex(5, 8, 8, 1, 6)) return false;
	if (O.cpu && !CResources()) return false;   // ticket 4879
	UINT instBytes = 64u * (O.minst + kMInstLand) + (UINT)O.mapPad;   // ticket 0719: --map-pad
	UINT leadMax = 0;
	for (const WordAt& w : O.leads) leadMax = std::max(leadMax, (UINT)w.word);
	instBytes += leadMax;   // ticket 5776: --inst-lead
	std::vector<uint8_t> instInit(O.mapMode == MM_NOOVER ? instBytes : 0, 0);
	if (O.mapCheck)   // ticket 0719: one staging buffer the size of the largest checked buffer
	{
		D3D11_BUFFER_DESC sd = {}; sd.ByteWidth = std::max(instBytes, 3u * 96u * 16u); sd.Usage = D3D11_USAGE_STAGING; sd.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
		if (FAILED(g_dev->CreateBuffer(&sd, nullptr, &g_bStage))) return false;
	}
	if (!MBuf(instBytes, D3D11_BIND_VERTEX_BUFFER, D3D11_USAGE_DYNAMIC, instInit.empty() ? nullptr : instInit.data(), &g_mInst) ||
	    !MBuf(64, D3D11_BIND_VERTEX_BUFFER, D3D11_USAGE_DYNAMIC, nullptr, &g_mIds) ||
	    !MBuf(3 * 96 * 16, D3D11_BIND_SHADER_RESOURCE, D3D11_USAGE_DYNAMIC, nullptr, &g_mPal) ||
	    !MBuf(256, D3D11_BIND_CONSTANT_BUFFER, D3D11_USAGE_DYNAMIC, nullptr, &g_mCb0) ||
	    !MBuf(352, D3D11_BIND_CONSTANT_BUFFER, D3D11_USAGE_DYNAMIC, nullptr, &g_mCb1)) return false;
	D3D11_SHADER_RESOURCE_VIEW_DESC vd = {}; vd.Format = DXGI_FORMAT_R32G32B32A32_FLOAT; vd.ViewDimension = D3D11_SRV_DIMENSION_BUFFER;
	vd.Buffer.FirstElement = 0; vd.Buffer.NumElements = 3 * 96;
	if (FAILED(g_dev->CreateShaderResourceView(g_mPal, &vd, &g_mPalSrv))) return false;
	D3D11_TEXTURE2D_DESC td = {};
	td.Width = kCellPx * kMCells * 2; td.Height = kCellPx; td.MipLevels = 1; td.ArraySize = 1; td.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
	td.SampleDesc.Count = 1; td.Usage = D3D11_USAGE_DEFAULT; td.BindFlags = D3D11_BIND_RENDER_TARGET;
	if (FAILED(g_dev->CreateTexture2D(&td, nullptr, &g_mRt)) || FAILED(g_dev->CreateRenderTargetView(g_mRt, nullptr, &g_mRtv))) return false;
	td.Format = DXGI_FORMAT_D24_UNORM_S8_UINT; td.BindFlags = D3D11_BIND_DEPTH_STENCIL;
	if (FAILED(g_dev->CreateTexture2D(&td, nullptr, &g_mDs)) || FAILED(g_dev->CreateDepthStencilView(g_mDs, nullptr, &g_mDsv))) return false;
	td.Format = DXGI_FORMAT_R8G8B8A8_UNORM; td.Usage = D3D11_USAGE_STAGING; td.BindFlags = 0; td.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
	if (FAILED(g_dev->CreateTexture2D(&td, nullptr, &g_mStage))) return false;
	if (O.serverDraw)   // ticket 5776
	{
		D3D11_BLEND_DESC bl = {};
		D3D11_RENDER_TARGET_BLEND_DESC& t = bl.RenderTarget[0];
		t.BlendEnable = TRUE; t.BlendOp = t.BlendOpAlpha = D3D11_BLEND_OP_ADD; t.RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
		t.SrcBlend = t.SrcBlendAlpha = D3D11_BLEND_BLEND_FACTOR; t.DestBlend = t.DestBlendAlpha = D3D11_BLEND_INV_BLEND_FACTOR;
		if (FAILED(g_dev->CreateBlendState(&bl, &g_mHalf)) || FAILED(g_dev->CreateTexture2D(&td, nullptr, &g_sStage))) return false;
	}
	return true;
}

static void MKey(int cell, VPModelKey& k)
{
	const MCell& c = kMCellsT[cell];
	memset(&k, 0, sizeof(k));
	k.ib = VPModelHash64(g_mIbBytes[c.mesh] + 2, 14);
	k.vb = VPModelHash64(g_mVbBytes[c.mesh], 64);
	k.t0 = g_mTexId[c.tex0]; k.t1 = g_mTexId[2];
	k.startIndex = 1; k.indexCount = 3; k.baseVertex = 0; k.flags = 0;
}

// a write map of [at, at + n) of b (the bytes from p)
static void MMap(ID3D11DeviceContext* c, ID3D11Buffer* b, const void* p, size_t n, D3D11_MAP type = D3D11_MAP_WRITE_DISCARD, size_t at = 0)
{
	D3D11_MAPPED_SUBRESOURCE m;
	if (SUCCEEDED(c->Map(b, 0, type, 0, &m))) { memcpy((uint8_t*)m.pData + at, p, n); c->Unmap(b, 0); }
	else Log("Map type %d failed", (int)type);
}

// ticket 5776: the bytes of other models' instances before the cells' in frame f (--inst-lead)
static UINT MHide(int f)   // ticket 5774
{
	UINT m = 0;
	for (const WordAt& w : O.hides) if (f >= w.frame) m = (UINT)w.word;
	return m;
}
static UINT MLead(int f)
{
	UINT n = 0;
	for (const WordAt& w : O.leads) if (f >= w.frame) n = (UINT)w.word;
	return n;
}

// the instance buffer's contents in frame f: --inst-lead's bytes, the cells' instances, the --map-pad bytes
static std::vector<uint8_t> MInstAll(int f)
{
	const size_t lead = MLead(f);
	std::vector<uint8_t> all(lead + g_instData.size() * 4 + g_instPad.size());
	for (size_t k = 0; k < lead; ++k) all[k] = (uint8_t)(f * 11 + k * 3 + 5);
	memcpy(all.data() + lead, g_instData.data(), g_instData.size() * 4);
	if (!g_instPad.empty()) memcpy(all.data() + lead + g_instData.size() * 4, g_instPad.data(), g_instPad.size());
	return all;
}

// ticket 0719: the instance buffer as --map-mode writes it
static void MInstMaps(int f)
{
	const std::vector<uint8_t> all = MInstAll(f);
	if (O.mapMode == MM_WHOLE) MMap(g_imm, g_mInst, all.data(), all.size());
	else if (O.mapMode == MM_NOOVER) MMap(g_imm, g_mInst, all.data(), all.size(), D3D11_MAP_WRITE_NO_OVERWRITE);
	else
	{
		const size_t h = (all.size() / 2) & ~(size_t)15;
		MMap(g_imm, g_mInst, all.data(), h);
		MMap(g_imm, g_mInst, all.data() + h, all.size() - h, D3D11_MAP_WRITE_NO_OVERWRITE, h);
	}
}

// ticket 0719: --map-check: what the driver holds of [0, n) of b, against the bytes the host wrote; "ok" or "bad@<byte>"
static void MCheckOne(ID3D11Buffer* b, const void* want, UINT n, char* out, size_t outN)
{
	const D3D11_BOX box = { 0, 0, 0, n, 1, 1 };
	g_imm->CopySubresourceRegion(g_bStage, 0, 0, 0, 0, b, 0, &box);
	D3D11_MAPPED_SUBRESOURCE m;
	if (FAILED(g_imm->Map(g_bStage, 0, D3D11_MAP_READ, 0, &m))) { _snprintf_s(out, outN, _TRUNCATE, "mapfail"); return; }
	const uint8_t* g = (const uint8_t*)m.pData; const uint8_t* w = (const uint8_t*)want;
	UINT k = 0;
	while (k < n && g[k] == w[k]) ++k;
	g_imm->Unmap(g_bStage, 0);
	if (k == n) _snprintf_s(out, outN, _TRUNCATE, "ok"); else _snprintf_s(out, outN, _TRUNCATE, "bad@%u", k);
}

static void MCheckBuffers(int f)
{
	const std::vector<uint8_t> inst = MInstAll(f);
	char a[32], b[32], c[32], d[32];
	MCheckOne(g_mInst, inst.data(), (UINT)inst.size(), a, sizeof(a));
	// ticket 5234: after the deferred list ran, a buffer it mapped holds its contents
	MCheckOne(g_mIds, IdsOf(true), (UINT)sizeof(g_idsData), b, sizeof(b));
	MCheckOne(g_mPal, PalOf(true), (UINT)(g_palData.size() * 4), c, sizeof(c));
	MCheckOne(g_mCb1, g_cb1Data, (UINT)sizeof(g_cb1Data), d, sizeof(d));   // ticket 0925: a constant buffer written whole each frame
	Log("B %d inst=%s ids=%s pal=%s cb1=%s", f, a, b, c, d);
}

// the immediate context's once-per-frame writes (as the EXE's streams 850, 857, 860 and the cb1s)
static void MFrameMaps(int f)
{
	g_instData.assign((size_t)16 * (O.minst + kMInstLand), 0.0f);
	for (size_t i = 0; i < g_instData.size(); ++i) g_instData[i] = (float)(f * 1000 + (int)i);
	g_instPad.assign((size_t)O.mapPad, 0);
	for (size_t k = 0; k < g_instPad.size(); ++k) g_instPad[k] = (uint8_t)(f * 7 + k * 13 + 1);
	g_palData.assign(3 * 96 * 4, 0.0f);
	for (size_t i = 0; i < g_palData.size(); ++i) g_palData[i] = (float)(f * 100000 + (int)i) * 0.5f;
	g_palDef.assign(g_palData.size(), 0.0f);   // ticket 5234
	for (size_t i = 0; i < g_palDef.size(); ++i) g_palDef[i] = -1.0f - g_palData[i];
	for (int i = 0; i < 88; ++i) g_cb1Data[i] = (float)(f * 7 + i) * 0.25f;
	MInstMaps(f);
	MMap(g_imm, g_mIds, g_idsData, sizeof(g_idsData));
	MMap(g_imm, g_mPal, g_palData.data(), g_palData.size() * 4);
	MMap(g_imm, g_mCb1, g_cb1Data, sizeof(g_cb1Data));
}

static void MBlend(ID3D11DeviceContext* c, bool on)
{
	if (!O.serverDraw) return;
	const float half[4] = { 0.5f, 0.5f, 0.5f, 0.5f };
	c->OMSetBlendState(on ? g_mHalf : nullptr, half, 0xFFFFFFFFu);
}

static void MDrawCells(ID3D11DeviceContext* c, int firstCell, int f, int ctxIdx)
{
	MBlend(c, true);
	if (O.mapDef && ctxIdx == 1)   // ticket 0719: the deferred context's own WRITE_DISCARD maps (this frame's contents; not with --defer-early)
	{
		MMap(c, g_mIds, g_idsData, sizeof(g_idsData));
		MMap(c, g_mPal, g_palData.data(), g_palData.size() * 4);
	}
	if (O.mapDefOne == 1 && ctxIdx == 1) MMap(c, g_mIds, g_idsDef, sizeof(g_idsDef));   // ticket 5234
	if (O.mapDefOne == 2 && ctxIdx == 1) MMap(c, g_mPal, g_palDef.data(), g_palDef.size() * 4);
	c->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
	c->IASetInputLayout(nullptr);
	ID3D11Buffer* cbs[2] = { g_mCb0, g_mCb1 };
	c->VSSetConstantBuffers(0, 2, cbs);
	c->PSSetConstantBuffers(1, 1, &g_mCb1);
	ID3D11ShaderResourceView* env[3] = { g_mSrv[3], g_mSrv[4], g_mSrv[5] };
	c->PSSetShaderResources(2, 3, env);
	c->PSSetShaderResources(1, 1, &g_mSrv[2]);
	for (int i = 0; i < kMCells; ++i)
	{
		const MCell& k = kMCellsT[i];
		if ((MHide(f) >> (ctxIdx * kMCells + i)) & 1u) continue;   // ticket 5774
		c->OMSetRenderTargets(1, &g_mRtv, k.dsv ? g_mDsv : nullptr);
		D3D11_VIEWPORT vp = { (float)((firstCell + i) * kCellPx), 0, (float)kCellPx, (float)kCellPx, 0, 1 };
		c->RSSetViewports(1, &vp);
		c->VSSetShader(g_vsObj[MSH0 + k.vsM], nullptr, 0);
		c->PSSetShader(g_psObj[MSH0 + k.psM], nullptr, 0);
		c->IASetIndexBuffer(g_mIb[k.mesh], DXGI_FORMAT_R16_UINT, 0);
		c->PSSetShaderResources(0, 1, &g_mSrv[k.tex0]);
		const UINT stride0 = 16, off0 = 0;
		c->IASetVertexBuffers(0, 1, &g_mVb[k.mesh], &stride0, &off0);
		if (k.cls == MC_SINGLE)
		{
			for (int r = 0; r < 16; ++r) g_cb0Data[ctxIdx][r] = (float)(f * 50 + ctxIdx * 20 + r);
			MMap(c, g_mCb0, g_cb0Data[ctxIdx], 64);   // per draw on the drawing context (as the EXE's 256-B cb0)
			c->DrawIndexed(3, 1, 0);
			continue;
		}
		if (k.cls == MC_SKIN)
		{
			const UINT stride1 = 4, off1 = i == 3 ? 0u : 4u;
			c->IASetVertexBuffers(1, 1, &g_mIds, &stride1, &off1);
			c->VSSetShaderResources(27, 1, &g_mPalSrv);
			c->DrawIndexedInstanced(3, i == 3 ? 1 : 2, 1, 0, 0);
			continue;
		}
		const UINT stride1 = 64, off1 = MLead(f) + (k.cls == MC_BLOCK ? 0u : 64u * O.minst);   // ticket 5776: the lead
		c->IASetVertexBuffers(1, 1, &g_mInst, &stride1, &off1);
		c->DrawIndexedInstanced(3, k.cls == MC_BLOCK ? O.minst : kMInstLand, 1, 0, 0);
	}
	ID3D11Buffer* nb[2] = {};
	const UINT z[2] = {};
	c->IASetVertexBuffers(0, 2, nb, z, z);
	MBlend(c, false);
}

// ---------------------------------------------------------------------------------------------------------------------
// Ticket 5221 (fork #50): --race N. The EXE records its deferred contexts on worker threads while its render thread maps
// the instance buffers on the immediate context. Each frame from frame 1, after the frame's own lists are executed and
// before its Present, a worker thread records the two skinned cells
// (3 and 4) N times on a second deferred context of its own (which never maps the ids, so its draws read the immediate
// context's copy of them: a pending copy), while this thread maps the ids 2N times on the immediate context. The list is
// finished and released, never executed (its records are never placed; the frame's own cells and checks are as without
// --race). With the composite's TEST ONLY keys model_test_copy_move=1 (every Unmap copy moves the copy to fresh memory and
// releases the old one) and model_test_read_spin, a draw that reads the immediate context's copy without the copy lock
// reads released memory: an access violation in the draw detour, the filters off (filterState 0x302), as in fork #50.
// ---------------------------------------------------------------------------------------------------------------------
static ID3D11DeviceContext* g_def2;
static volatile LONG g_raceDraws;

static DWORD WINAPI MRaceWorker(void*)
{
	ID3D11DeviceContext* c = g_def2;
	c->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
	c->IASetInputLayout(nullptr);
	ID3D11Buffer* cbs[2] = { g_mCb0, g_mCb1 };
	c->VSSetConstantBuffers(0, 2, cbs);
	c->PSSetConstantBuffers(1, 1, &g_mCb1);
	ID3D11ShaderResourceView* env[3] = { g_mSrv[3], g_mSrv[4], g_mSrv[5] };
	c->PSSetShaderResources(2, 3, env);
	c->PSSetShaderResources(1, 1, &g_mSrv[2]);
	c->OMSetRenderTargets(1, &g_mRtv, g_mDsv);
	D3D11_VIEWPORT vp = { 0, 0, (float)kCellPx, (float)kCellPx, 0, 1 };
	c->RSSetViewports(1, &vp);
	c->VSSetShaderResources(27, 1, &g_mPalSrv);
	for (int k = 0; k < O.race; ++k)
		for (int i = 3; i <= 4; ++i)
		{
			const MCell& m = kMCellsT[i];
			c->VSSetShader(g_vsObj[MSH0 + m.vsM], nullptr, 0);
			c->PSSetShader(g_psObj[MSH0 + m.psM], nullptr, 0);
			c->IASetIndexBuffer(g_mIb[m.mesh], DXGI_FORMAT_R16_UINT, 0);
			c->PSSetShaderResources(0, 1, &g_mSrv[m.tex0]);
			const UINT stride0 = 16, off0 = 0, stride1 = 4, off1 = i == 3 ? 0u : 4u;
			c->IASetVertexBuffers(0, 1, &g_mVb[m.mesh], &stride0, &off0);
			c->IASetVertexBuffers(1, 1, &g_mIds, &stride1, &off1);
			c->DrawIndexedInstanced(3, i == 3 ? 1 : 2, 1, 0, 0);
			InterlockedIncrement(&g_raceDraws);
		}
	ID3D11Buffer* nb[2] = {};
	const UINT z[2] = {};
	c->IASetVertexBuffers(0, 2, nb, z, z);
	ID3D11CommandList* cl = nullptr;
	if (SUCCEEDED(c->FinishCommandList(FALSE, &cl)) && cl) cl->Release();
	return 0;
}

// false: the worker could not be started
static bool MRace(int f)
{
	HANDLE t = CreateThread(nullptr, 0, MRaceWorker, nullptr, 0, nullptr);
	if (!t) { Log("R %d worker thread failed %u", f, GetLastError()); return false; }
	int maps = 0;   // at least 2N maps, and on while the worker records
	do { MMap(g_imm, g_mIds, g_idsData, sizeof(g_idsData)); ++maps; } while (maps < 2 * O.race || WaitForSingleObject(t, 0) == WAIT_TIMEOUT);
	WaitForSingleObject(t, INFINITE);
	CloseHandle(t);
	Log("R %d draws=%ld maps=%d", f, g_raceDraws, maps);
	return true;
}

// ---------------------------------------------------------------------------------------------------------------------
// Ticket 5246 (fork #50 on 0.1b7): --bb-worker N. The EXE draws its scene, cities and landmarks included, into the swap
// chain's back buffer (MSAASamples 1) on deferred contexts recorded by its worker threads. The back buffer's reference
// count is the swap chain's, in dxgi; an overlay (RTSS) rewrites dxgi's functions while the game runs, so a worker thread
// that runs the back buffer's AddRef/Release can execute a half-written jump (0895's race, hooks-overlays-and-ceg.md 7).
// This mode counts that exposure: the back buffer object gets a vtable copy of its own whose Release (slot 2) counts the
// calls per thread (this host's main thread or another) and calls the runtime's. From frame 1, after the frame's own lists,
// a worker thread records on a second deferred context of its own, N times, the block cell (0) into the back buffer (with
// a depth view of its size) and into the offscreen model target, alternating, so that each draw is a target change for the
// composite's model filter; the list is finished and released, never executed. Expected with the fix: no Release of the
// back buffer on the worker (the composite answers a back-buffer view from its own record); before it, two per change.
// ---------------------------------------------------------------------------------------------------------------------
static ID3D11Texture2D* g_bbTex;
static ID3D11RenderTargetView* g_bbRtv;
static ID3D11Texture2D* g_bbDs;
static ID3D11DepthStencilView* g_bbDsv;
static void** g_bbVtOrig;
static void* g_bbVt[64];
static DWORD g_mainTid;
static volatile LONG g_bbRelWorker, g_bbRelMain, g_bbDraws;
typedef ULONG(STDMETHODCALLTYPE* PFN_Release)(IUnknown*);

static ULONG STDMETHODCALLTYPE BbRelease(IUnknown* u)
{
	InterlockedIncrement(GetCurrentThreadId() == g_mainTid ? &g_bbRelMain : &g_bbRelWorker);
	return ((PFN_Release)g_bbVtOrig[2])(u);
}

static bool MBbSetup()
{
	g_mainTid = GetCurrentThreadId();
	if (FAILED(g_sc->GetBuffer(0, __uuidof(ID3D11Texture2D), (void**)&g_bbTex)) || !g_bbTex) return false;
	D3D11_TEXTURE2D_DESC td; g_bbTex->GetDesc(&td);
	if (FAILED(g_dev->CreateRenderTargetView(g_bbTex, nullptr, &g_bbRtv))) return false;
	td.Format = DXGI_FORMAT_D24_UNORM_S8_UINT; td.BindFlags = D3D11_BIND_DEPTH_STENCIL; td.Usage = D3D11_USAGE_DEFAULT; td.CPUAccessFlags = 0; td.MiscFlags = 0;
	td.MipLevels = 1; td.ArraySize = 1; td.SampleDesc.Count = 1; td.SampleDesc.Quality = 0;
	if (FAILED(g_dev->CreateTexture2D(&td, nullptr, &g_bbDs)) || FAILED(g_dev->CreateDepthStencilView(g_bbDs, nullptr, &g_bbDsv))) return false;
	// the back buffer's own vtable copy (the object's first pointer; every view's GetResource returns this object)
	g_bbVtOrig = *(void***)g_bbTex;
	memcpy(g_bbVt, g_bbVtOrig, sizeof(g_bbVt));
	g_bbVt[2] = (void*)&BbRelease;
	*(void***)g_bbTex = g_bbVt;
	Log("bb-worker: back buffer %p %ux%u, its Release counted (vtable %p -> %p)", (void*)g_bbTex, td.Width, td.Height, (void*)g_bbVtOrig, (void*)g_bbVt);
	return true;
}

static DWORD WINAPI MBbWorkerThread(void*)
{
	ID3D11DeviceContext* c = g_def2;
	c->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
	c->IASetInputLayout(nullptr);
	ID3D11Buffer* cbs[2] = { g_mCb0, g_mCb1 };
	c->VSSetConstantBuffers(0, 2, cbs);
	c->PSSetConstantBuffers(1, 1, &g_mCb1);
	ID3D11ShaderResourceView* env[3] = { g_mSrv[3], g_mSrv[4], g_mSrv[5] };
	c->PSSetShaderResources(2, 3, env);
	c->PSSetShaderResources(1, 1, &g_mSrv[2]);
	D3D11_VIEWPORT vp = { 0, 0, (float)kCellPx, (float)kCellPx, 0, 1 };
	const MCell& m = kMCellsT[0];   // the block cell
	for (int k = 0; k < 2 * O.bbWorker; ++k)
	{
		const bool bb = (k & 1) == 0;
		c->OMSetRenderTargets(1, bb ? &g_bbRtv : &g_mRtv, bb ? g_bbDsv : g_mDsv);
		c->RSSetViewports(1, &vp);
		c->VSSetShader(g_vsObj[MSH0 + m.vsM], nullptr, 0);
		c->PSSetShader(g_psObj[MSH0 + m.psM], nullptr, 0);
		c->IASetIndexBuffer(g_mIb[m.mesh], DXGI_FORMAT_R16_UINT, 0);
		c->PSSetShaderResources(0, 1, &g_mSrv[m.tex0]);
		const UINT stride0 = 16, off0 = 0, stride1 = 64, off1 = 0;
		c->IASetVertexBuffers(0, 1, &g_mVb[m.mesh], &stride0, &off0);
		c->IASetVertexBuffers(1, 1, &g_mInst, &stride1, &off1);
		c->DrawIndexedInstanced(3, O.minst, 1, 0, 0);
		InterlockedIncrement(&g_bbDraws);
	}
	ID3D11Buffer* nb[2] = {};
	const UINT z[2] = {};
	c->IASetVertexBuffers(0, 2, nb, z, z);
	ID3D11RenderTargetView* nr = nullptr;
	c->OMSetRenderTargets(1, &nr, nullptr);
	ID3D11CommandList* cl = nullptr;
	if (SUCCEEDED(c->FinishCommandList(FALSE, &cl)) && cl) cl->Release();
	return 0;
}

// false: the worker could not be started
static bool MBbWorker(int f)
{
	HANDLE t = CreateThread(nullptr, 0, MBbWorkerThread, nullptr, 0, nullptr);
	if (!t) { Log("BB %d worker thread failed %u", f, GetLastError()); return false; }
	WaitForSingleObject(t, INFINITE);
	CloseHandle(t);
	Log("BB %d draws=%ld rel_worker=%ld rel_main=%ld", f, g_bbDraws, g_bbRelWorker, g_bbRelMain);
	return true;
}

static void MClassify(const uint8_t* row, int firstCell, int f, char* out)
{
	for (int i = 0; i < kMCells; ++i)
	{
		const uint8_t* p = row + ((firstCell + i) * kCellPx + kCellPx / 4) * 4;
		float c[3]; Colour(MSH0 + kMCellsT[i].psM, c);
		bool col = true;
		const float one = O.serverDraw ? 0.5f : 1.0f;   // ticket 5776: one blended draw
		for (int k = 0; k < 3; ++k) if (abs((int)p[k] - (int)(c[k] * one * 255.0f + 0.5f)) > 1) col = false;
		out[i] = col ? 'P' : (p[0] == 0 && p[1] == 0 && p[2] == 0) ? 'D' : 'X';
		if (((MHide(f) >> (firstCell + i)) & 1u) && out[i] == 'D') out[i] = 'H';   // ticket 5774: not submitted
	}
	out[kMCells] = 0;
}

// ---------------------------------------------------------------------------------------------------------------------
// Ticket 5776: --server-draw, the picture of both sides. Under exact lockstep the server draws frame P from the tap of P - 1
// (lategame-model-flash.md): the records DROPPED or HELD there; a model it knows that the tap lacks comes from its store.
// After the EXE's draws of frame f the host draws those cells into the same target with the same blending and the cell's
// pixel shader (the VS is the host's "other" one, no model pair: the composite passes it). One line per frame: "X <f>
// imm=<9 digits> def=<9 digits> fnv=<hash of the pixel row>": how often each cell was drawn by the two sides together
// (0 a hole, 1 right, 2 twice = denser).
// Ticket 5774: which records of the tap those are is asked of the server's own header (srv_model_r5.h), under the compositor's
// word (VPMTAP_RULE_NEXT) or, without it, by the rules before (0788's flags, 0789's R5 by the set and the server's mode bits);
// the store bridges a library cell for one tap that lacks it, or one that was out of view (a skinned cell is never in it).
// ---------------------------------------------------------------------------------------------------------------------
struct STap
{
	bool have[2][kMCells]; uint8_t flags[2][kMCells]; uint8_t inSet[kMCells];   // [context][cell]: its record; the set the next frame's drops use
	uint32_t boxFlags, setGen;
};
static STap g_sTap, g_sTapOld;                                    // the newest tap, and the one before it
static bool g_sKnown[2][kMCells]; static int g_sAbsent[2][kMCells];   // the store: drawn once; taps that lacked it while in view
static uint8_t g_sSet = 0x1F;                                     // the cells 0..4 in the set last published

// the cell's key is the server's by the tap's word: some record of it (either context) without EXE_NEXT
static bool SNamed(const STap& t, int i)
{
	return (t.have[0][i] && srvmodels::ServerDrawsNext(t.flags[0][i])) || (t.have[1][i] && srvmodels::ServerDrawsNext(t.flags[1][i]));
}

static bool SDraws(const STap& t, bool next, int f, int d, int i)
{
	const bool rule = srvmodels::TapRule(t.boxFlags, next);
	const uint32_t own = Mode() ? Mode()->word : 0u;   // the server's own mode bits now
	const bool owned = t.setGen && (t.inSet[i]) && (own & kMCellsT[i].setBits);
	if (t.have[d][i])
	{
		const uint8_t fl = t.flags[d][i];
		if (rule) return srvmodels::ServerDrawsNext(fl);
		return (fl & (VPMTAP_DRAW_DROPPED | VPMTAP_DRAW_HELD)) || (owned && !(fl & VPMTAP_DRAW_UNHASHED) && !srvmodels::R5LeavesToExe(fl, false));
	}
	if (!g_sKnown[d][i] || kMCellsT[i].cls == MC_SKIN || ((MHide(f) >> (d * kMCells + i)) & 1u)) return false;
	return rule ? SNamed(t, i) : owned;
}

static void MServerDraw(int f)
{
	const bool lag = std::find(O.lags.begin(), O.lags.end(), f) != O.lags.end();
	const STap& t = lag ? g_sTapOld : g_sTap;
	MBlend(g_imm, true);
	g_imm->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
	g_imm->IASetInputLayout(nullptr);
	g_imm->OMSetRenderTargets(1, &g_mRtv, nullptr);
	g_imm->VSSetShader(g_vsObj[12], nullptr, 0);
	for (int d = 0; d < 2; ++d)
		for (int i = 0; i < kMCells; ++i)
		{
			if (!SDraws(t, !lag, f, d, i)) continue;
			if (t.have[d][i]) g_sKnown[d][i] = true;
			D3D11_VIEWPORT vp = { (float)((d * kMCells + i) * kCellPx), 0, (float)kCellPx, (float)kCellPx, 0, 1 };
			g_imm->RSSetViewports(1, &vp);
			g_imm->PSSetShader(g_psObj[MSH0 + kMCellsT[i].psM], nullptr, 0);
			g_imm->Draw(3, 0);
		}
	MBlend(g_imm, false);
	g_imm->CopyResource(g_sStage, g_mRt);
}

static void MServerCount(int f)
{
	D3D11_MAPPED_SUBRESOURCE m;
	if (FAILED(g_imm->Map(g_sStage, 0, D3D11_MAP_READ, 0, &m))) { Log("Map (server's part) failed"); return; }
	const uint8_t* row = (const uint8_t*)m.pData + (size_t)m.RowPitch * (kCellPx / 2);
	char n[2][16] = {};
	for (int d = 0; d < 2; ++d)
		for (int i = 0; i < kMCells; ++i)
		{
			const uint8_t* p = row + ((d * kMCells + i) * kCellPx + kCellPx / 4) * 4;
			float c[3]; Colour(MSH0 + kMCellsT[i].psM, c);
			n[d][i] = '?';
			for (int q = 0; q < 3; ++q)
			{
				const float part = q == 0 ? 0.0f : q == 1 ? 0.5f : 0.75f;
				bool eq = true;
				for (int k = 0; k < 3; ++k) if (abs((int)p[k] - (int)(c[k] * part * 255.0f + 0.5f)) > 1) eq = false;
				if (eq) n[d][i] = (char)('0' + q);
			}
		}
	const uint64_t fnv = VPModelHash64(row, (size_t)kMCells * 2 * kCellPx * 4);
	g_imm->Unmap(g_sStage, 0);
	Log("X %d imm=%s def=%s fnv=%016llx rule=%d", f, n[0], n[1], (unsigned long long)fnv, (g_sTap.boxFlags & VPMTAP_RULE_NEXT) ? 1 : 0);   // rule: this frame's tap (ticket 5774)
}

static uint32_t ServerPid() { return GetCurrentProcessId(); }

// the identity set section (the server's): keys of the cells with set bits (cell 7 shares cell 2's key)
static bool MMakeSet()
{
	if (O.mset == MSET_NONE) return true;
	wchar_t n[64]; _snwprintf_s(n, _TRUNCATE, VPSHELL_MODELSET_FMT, GetCurrentProcessId());
	const uint32_t bytes = 64 + 64 * 8;
	g_msetMap = CreateFileMappingW(INVALID_HANDLE_VALUE, nullptr, PAGE_READWRITE, 0, bytes, n);
	if (!g_msetMap) return false;
	g_mset = (VPModelSetHeader*)MapViewOfFile(g_msetMap, FILE_MAP_ALL_ACCESS, 0, 0, bytes);
	if (!g_mset) return false;
	VPModelSetKey* keys = (VPModelSetKey*)((uint8_t*)g_mset + 64);
	uint32_t nk = 0;
	for (int i = 0; i < 5; ++i)
	{
		VPModelSetKey& k = keys[nk++];
		memset(&k, 0, sizeof(k));
		MKey(i, k.key);
		k.bits = kMCellsT[i].setBits;
		k.cls = VPMODEL_CLASS_NONE;
	}
	g_msetGen = 1;
	g_mset->seq = O.mset == MSET_TORN ? 1u : 0u;
	g_mset->magic = O.mset == MSET_BADMAGIC ? 0x12345678u : VPSHELL_MODELSET_MAGIC;
	g_mset->version = O.mset == MSET_BADVERSION ? 99u : VPSHELL_MODELSET_VERSION;
	g_mset->headerBytes = sizeof(VPModelSetHeader); g_mset->keyBytes = sizeof(VPModelSetKey);
	g_mset->generation = O.mset == MSET_GEN ? 7u : g_msetGen;
	g_mset->keyCount = O.mset == MSET_BOUNDS ? 100000u : nk;
	g_mset->keyOffset = 64;
	g_mset->serverPid = O.mset == MSET_PIDOTHER ? ServerPid() + 1 : ServerPid();
	g_mset->fnv1a64 = VPModelHash64(keys, (size_t)nk * sizeof(VPModelSetKey)) ^ (O.mset == MSET_BADHASH ? 1u : 0u);
	Log("model set %ls: %u keys, kind %ls", n, nk, kMsetNames[O.mset]);
	if (O.cpu && O.cpuSet == CS_ALWAYS) CPublish(-1);   // ticket 4879: the CPU keys before any buffer is held
	return true;
}

// ticket 5774: --set-keys: the set again with the cells of `mask` only, a new generation
static void SPublish(int f, uint8_t mask)
{
	if (!g_mset || (g_sSet == mask && g_msetGen > 1)) return;
	VPModelSetKey* keys = (VPModelSetKey*)((uint8_t*)g_mset + 64);
	uint32_t nk = 0;
	g_mset->seq++;
	for (int i = 0; i < 5; ++i)
	{
		if (!((mask >> i) & 1)) continue;
		VPModelSetKey& k = keys[nk++];
		memset(&k, 0, sizeof(k));
		MKey(i, k.key);
		k.bits = kMCellsT[i].setBits;
		k.cls = VPMODEL_CLASS_NONE;
	}
	g_msetGen++;
	g_mset->generation = g_msetGen;
	g_mset->keyCount = nk;
	g_mset->fnv1a64 = VPModelHash64(keys, (size_t)nk * sizeof(VPModelSetKey));
	g_mset->seq++;
	g_sSet = mask;
	Log("set keys 0x%X published in generation %u at frame %d (%u keys)", mask, g_msetGen, f, nk);
}

// the control block (the compositor's): open it once it exists, write wantBits and setGeneration
static void MControl(int f)
{
	if (!g_mctl)
	{
		wchar_t n[64]; _snwprintf_s(n, _TRUNCATE, VPSHELL_MODELTAP_CONTROL_FMT, GetCurrentProcessId());
		g_mctlMap = OpenFileMappingW(FILE_MAP_ALL_ACCESS, FALSE, n);
		if (!g_mctlMap) return;
		g_mctl = (VPShellModelTapControl*)MapViewOfFile(g_mctlMap, FILE_MAP_ALL_ACCESS, 0, 0, VPSHELL_MODELTAP_CONTROL_BYTES);
		if (!g_mctl) return;
		Log("model control open at frame %d: magic %08X slots %u slot %u bytes", f, g_mctl->magic, g_mctl->slots, g_mctl->slotBytes);
	}
	for (const WordAt& w : O.setKeys) if (w.frame == f) SPublish(f, (uint8_t)w.word);   // ticket 5774
	g_mctl->wantBits = O.want;
	if (O.mset != MSET_NONE && f >= O.setAt && g_mctl->setGeneration != g_msetGen)
	{
		g_mctl->setGeneration = g_msetGen;
		Log("model set generation %u published at frame %d", g_msetGen, f);
	}
}

static bool RowsEq(const float* got, const float* want, size_t floats) { return !memcmp(got, want, floats * 4); }

// ---------------------------------------------------------------------------------------------------------------------
// Ticket 4879: the CPU-built cells (--cpu). Two cells on the immediate context into a target of their own with a depth
// view: C0 the block programs (VS 0 / PS 1) with an R32 index buffer and a 32-B vertex buffer, one slot-1 instance (a
// wall's form); C1 material 3 (VS 3 / PS 2) with the same R32 index buffer and a 20-B vertex buffer, VS cb0 mapped per
// draw (the Great Wall's and a bridge's form). All three buffers IMMUTABLE with initial data. The host as the server reads
// the geometry section (Local\VPShellModelGeom.<pid>), compares each entry's bytes with what it uploaded, and (--cpu-set
// held) publishes the two keys in a new identity set generation once all three buffers are entries.
// One line per frame: "C <f> cells=<2> held=<n> geom_gen=<g> set_gen=<s> check=<ok|...>".
// ---------------------------------------------------------------------------------------------------------------------
static ID3D11Buffer* g_cIb;
static ID3D11Buffer* g_cVb[2];
static uint8_t g_cIbBytes[24], g_cVbBytes[2][96 + 4096];
static UINT g_cVbN[2] = { 96, 60 };   // ticket 0597: the vertex buffers' sizes (--cpu-pad)
static const UINT kCStride[2] = { 32, 20 };
static ID3D11Texture2D* g_cRt;
static ID3D11RenderTargetView* g_cRtv;
static ID3D11Texture2D* g_cDs;
static ID3D11DepthStencilView* g_cDsv;
static ID3D11Texture2D* g_cStage;
static char g_cCells[3] = "PP";
static bool g_cPublished;
static HANDLE g_cGeomMap;
static const uint8_t* g_cGeom;
// ticket 0597: --cpu-stop <frame>: from that frame on the cell whose vertex buffer is an entry of the section is no longer
// drawn (its buffer goes unnamed: the LRU may free it when the section is full); -1 = none chosen yet
static unsigned g_cHeldMask;
static int g_cStopped = -1;
static bool g_cLateNow;   // ticket 0597: this frame's cell 1 was not drawn (--cpu-late)
static uint32_t g_cOfs[3] = { 0xFFFFFFFFu, 0xFFFFFFFFu, 0xFFFFFFFFu };   // ticket 0597: the entries' offsets (ib, vb0, vb1)
// unit_filter.cpp's GeomSlot (the record table's slot of a buffer; the compositor's copy order is the slot order)
static unsigned CSlot(uint64_t h, uint32_t kind) { return (unsigned)((h ^ (h >> 29) ^ kind) * 2654435761u) & 4095u; }

static bool CResources()
{
	const uint32_t idx[6] = { 0, 1, 2, 2, 1, 0 };
	memcpy(g_cIbBytes, idx, sizeof(idx));
	for (int c = 0; c < 2; ++c)
		for (UINT k = 0; k < g_cVbN[c]; ++k) g_cVbBytes[c][k] = (uint8_t)(c * 50 + k * 3 + 1);
	if (O.cpuFrag)   // ticket 0597: the 16 pad bytes of cell 0's vertex buffer chosen for a slot well below the index buffer's
	{
		const unsigned si = CSlot(VPModelGeomHash(VPMGEOM_KIND_INDEX32, g_cIbBytes, 24), VPMGEOM_KIND_INDEX32);
		for (uint32_t seed = 0; seed < 100000; ++seed)
		{
			memcpy(g_cVbBytes[0] + 96, &seed, 4);
			const unsigned sv = CSlot(VPModelGeomHash(VPMGEOM_KIND_VERTEX, g_cVbBytes[0], g_cVbN[0]), VPMGEOM_KIND_VERTEX);
			if (sv + 8 < si) { Log("cpu-frag: seed %u, slots vb0 %u ib %u", seed, sv, si); break; }
		}
	}
	if (!MBuf(24, D3D11_BIND_INDEX_BUFFER, D3D11_USAGE_IMMUTABLE, g_cIbBytes, &g_cIb)) return false;
	for (int c = 0; c < 2; ++c)
		if (!MBuf(g_cVbN[c], D3D11_BIND_VERTEX_BUFFER, D3D11_USAGE_IMMUTABLE, g_cVbBytes[c], &g_cVb[c])) return false;
	D3D11_TEXTURE2D_DESC td = {};
	td.Width = kCellPx * 2; td.Height = kCellPx; td.MipLevels = 1; td.ArraySize = 1; td.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
	td.SampleDesc.Count = 1; td.Usage = D3D11_USAGE_DEFAULT; td.BindFlags = D3D11_BIND_RENDER_TARGET;
	if (FAILED(g_dev->CreateTexture2D(&td, nullptr, &g_cRt)) || FAILED(g_dev->CreateRenderTargetView(g_cRt, nullptr, &g_cRtv))) return false;
	td.Format = DXGI_FORMAT_D24_UNORM_S8_UINT; td.BindFlags = D3D11_BIND_DEPTH_STENCIL;
	if (FAILED(g_dev->CreateTexture2D(&td, nullptr, &g_cDs)) || FAILED(g_dev->CreateDepthStencilView(g_cDs, nullptr, &g_cDsv))) return false;
	td.Format = DXGI_FORMAT_R8G8B8A8_UNORM; td.Usage = D3D11_USAGE_STAGING; td.BindFlags = 0; td.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
	return SUCCEEDED(g_dev->CreateTexture2D(&td, nullptr, &g_cStage));
}

static void CKey(int c, VPModelKey& k)
{
	memset(&k, 0, sizeof(k));
	k.ib = VPModelGeomHash(VPMGEOM_KIND_INDEX32, g_cIbBytes, 24);
	k.vb = VPModelGeomHash(VPMGEOM_KIND_VERTEX, g_cVbBytes[c], g_cVbN[c]);
	k.t0 = g_mTexId[0]; k.t1 = g_mTexId[2];
	k.startIndex = 0; k.indexCount = 3 + (c == 0 ? (uint32_t)O.cpuOver : 0u); k.baseVertex = 0; k.flags = VPMKEY_INDEX32;
}
static int CCellOf(const VPModelKey& k)
{
	for (int c = 0; c < 2; ++c) { VPModelKey w; CKey(c, w); if (!memcmp(&w, &k, sizeof(w))) return c; }
	return -1;
}

static void CDraw(int f)
{
	ID3D11DeviceContext* c = g_imm;
	const float black[4] = { 0, 0, 0, 0 };
	c->ClearRenderTargetView(g_cRtv, black);
	c->ClearDepthStencilView(g_cDsv, D3D11_CLEAR_DEPTH | D3D11_CLEAR_STENCIL, 1.0f, 0);
	c->OMSetRenderTargets(1, &g_cRtv, g_cDsv);
	c->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
	c->IASetInputLayout(nullptr);
	ID3D11Buffer* cbs[2] = { g_mCb0, g_mCb1 };
	c->VSSetConstantBuffers(0, 2, cbs);
	c->PSSetConstantBuffers(1, 1, &g_mCb1);
	ID3D11ShaderResourceView* env[3] = { g_mSrv[3], g_mSrv[4], g_mSrv[5] };
	c->PSSetShaderResources(2, 3, env);
	c->PSSetShaderResources(0, 1, &g_mSrv[0]);
	c->PSSetShaderResources(1, 1, &g_mSrv[2]);
	c->IASetIndexBuffer(g_cIb, DXGI_FORMAT_R32_UINT, 0);
	for (int i = 0; i < 2; ++i)
	{
		if (i == g_cStopped) continue;   // ticket 0597: --cpu-stop
		if (i == 1 && f < O.cpuLate) continue;   // ticket 0597: --cpu-late
		D3D11_VIEWPORT vp = { (float)(i * kCellPx), 0, (float)kCellPx, (float)kCellPx, 0, 1 };
		c->RSSetViewports(1, &vp);
		c->VSSetShader(g_vsObj[MSH0 + (i == 0 ? 0 : 3)], nullptr, 0);
		c->PSSetShader(g_psObj[MSH0 + (i == 0 ? 1 : 2)], nullptr, 0);
		const UINT off0 = 0;
		c->IASetVertexBuffers(0, 1, &g_cVb[i], &kCStride[i], &off0);
		if (i == 0)
		{
			const UINT stride1 = 64, off1 = 0;
			c->IASetVertexBuffers(1, 1, &g_mInst, &stride1, &off1);
			c->DrawIndexedInstanced(3 + (UINT)O.cpuOver, 1, 0, 0, 0);
		}
		else
		{
			float cb0[16];
			for (int r = 0; r < 16; ++r) cb0[r] = (float)(f * 3 + r) * 0.5f;
			MMap(c, g_mCb0, cb0, 64);
			c->DrawIndexed(3, 0, 0);
		}
	}
	ID3D11Buffer* nb[2] = {};
	const UINT z[2] = {};
	c->IASetVertexBuffers(0, 2, nb, z, z);
}

static void CClassify()
{
	D3D11_MAPPED_SUBRESOURCE m;
	g_cCells[0] = g_cCells[1] = 'X';
	if (FAILED(g_imm->Map(g_cStage, 0, D3D11_MAP_READ, 0, &m))) return;
	const uint8_t* row = (const uint8_t*)m.pData + (size_t)m.RowPitch * (kCellPx / 2);
	for (int i = 0; i < 2; ++i)
	{
		const uint8_t* p = row + (i * kCellPx + kCellPx / 4) * 4;
		float col[3]; Colour(MSH0 + (i == 0 ? 1 : 2), col);
		bool same = true;
		for (int k = 0; k < 3; ++k) if (abs((int)p[k] - (int)(col[k] * 255.0f + 0.5f)) > 1) same = false;
		g_cCells[i] = same ? 'P' : (p[0] == 0 && p[1] == 0 && p[2] == 0) ? 'D' : 'X';
	}
	if (g_cStopped >= 0) g_cCells[g_cStopped] = 'S';   // ticket 0597: not drawn (--cpu-stop)
	if (g_cLateNow) g_cCells[1] = 'L';   // ticket 0597: not drawn yet (--cpu-late)
	g_imm->Unmap(g_cStage, 0);
}

// the identity set's CPU keys: a new generation with the five model keys and the two CPU keys
static void CPublish(int f)
{
	if (!g_mset || g_cPublished) return;
	VPModelSetKey* keys = (VPModelSetKey*)((uint8_t*)g_mset + 64);
	uint32_t nk = g_mset->keyCount;
	g_mset->seq++;
	for (int c = O.cpuOver > 3 ? 1 : 0; c < 2; ++c)   // ticket 5857: a range past the buffer never becomes a key of the server's
	{
		VPModelSetKey& k = keys[nk++];
		memset(&k, 0, sizeof(k));
		CKey(c, k.key);
		k.bits = VPMODE_CITIES;
		k.cls = VPMODEL_CLASS_NONE;
	}
	std::sort(keys, keys + nk, [](const VPModelSetKey& a, const VPModelSetKey& b) { return memcmp(&a.key, &b.key, sizeof(VPModelKey)) < 0; });
	g_msetGen++;
	g_mset->generation = g_msetGen;
	g_mset->keyCount = nk;
	g_mset->fnv1a64 = VPModelHash64(keys, (size_t)nk * sizeof(VPModelSetKey));
	g_mset->seq++;
	g_cPublished = true;
	Log("cpu keys published in set generation %u at frame %d (%u keys)", g_msetGen, f, nk);
}

// the geometry section, as the server reads it: how many of the three buffers are entries with equal bytes
static int CHeld(uint32_t& gen, char* why, size_t whyN)
{
	gen = 0;
	if (!g_cGeom)
	{
		wchar_t n[64]; _snwprintf_s(n, _TRUNCATE, VPSHELL_MODELGEOM_FMT, GetCurrentProcessId());
		g_cGeomMap = OpenFileMappingW(FILE_MAP_READ, FALSE, n);
		if (!g_cGeomMap) return 0;
		g_cGeom = (const uint8_t*)MapViewOfFile(g_cGeomMap, FILE_MAP_READ, 0, 0, 0);
		if (!g_cGeom) return 0;
	}
	const VPModelGeomHeader* h = (const VPModelGeomHeader*)g_cGeom;
	if (h->seq & 1) return 0;
	if (h->magic != VPSHELL_MODELGEOM_MAGIC || h->version != VPSHELL_MODELGEOM_VERSION) { _snprintf_s(why, whyN, _TRUNCATE, "geom header"); return 0; }
	gen = h->generation;
	const VPModelGeomEntry* e = (const VPModelGeomEntry*)(g_cGeom + sizeof(VPModelGeomHeader));
	const uint8_t* data = g_cGeom + h->dataOffset;
	struct B { uint32_t kind; const uint8_t* p; uint32_t n, stride; } bufs[3] = {
		{ VPMGEOM_KIND_INDEX32, g_cIbBytes, 24, 4 }, { VPMGEOM_KIND_VERTEX, g_cVbBytes[0], g_cVbN[0], 32 }, { VPMGEOM_KIND_VERTEX, g_cVbBytes[1], g_cVbN[1], 20 } };
	int held = 0;
	g_cHeldMask = 0;
	g_cOfs[0] = g_cOfs[1] = g_cOfs[2] = 0xFFFFFFFFu;
	for (int bi = 0; bi < 3; ++bi)
	{
		const B& b = bufs[bi];
		const uint64_t hash = VPModelGeomHash(b.kind, b.p, b.n);
		for (uint32_t i = 0; i < h->maxEntries; ++i)
		{
			if (e[i].kind != b.kind || e[i].hash != hash) continue;
			if (e[i].bytes != b.n || e[i].stride != b.stride || memcmp(data + e[i].offset, b.p, b.n))
				{ _snprintf_s(why, whyN, _TRUNCATE, "geom entry %u: bytes or stride differ", i); return held; }
			held++;
			g_cHeldMask |= 1u << bi;   // ticket 0597: 1 the index buffer, 2 C0's vertex buffer, 4 C1's
			g_cOfs[bi] = e[i].offset;
			break;
		}
	}
	return held;
}

// read this frame's tap (copy, then check), check the records against what was drawn; the result goes to the M line
static uint32_t g_mHeldRecs;   // ticket 0788: HELD records of the last tap read (the "H" line)
// ticket 0876 step 2: the last tap frame's image hash (header excluded: the bytes after it), its size and counts (the "K"
// line), so two runs of the same scene under different composite keys can be compared frame by frame
static uint64_t g_mFnv;
static uint32_t g_mBytes, g_mRows, g_mConsts, g_mTargets;
static uint32_t g_mLatched, g_mCleared;   // ticket 5728: the last tap's latchedBits and the classes marked cleared (the "L" line)
static uint32_t g_mBoxFlags;   // ticket 5979: and its whole boxFlags word
static void MReadTap(int f, const char* imm, const char* def, char* res, size_t resN, uint64_t& seqOut, uint32_t& ndOut, uint32_t& ndropOut)
{
	seqOut = 0; ndOut = ndropOut = 0; g_mHeldRecs = 0;
	g_mFnv = 0; g_mBytes = g_mRows = g_mConsts = g_mTargets = 0;
	g_mLatched = g_mCleared = g_mBoxFlags = 0;
	_snprintf_s(res, resN, _TRUNCATE, "noctl");
	if (!g_mctl) return;
	const uint32_t s0 = g_mctl->seq;
	MemoryBarrier();
	const uint64_t seq = g_mctl->frameSeq; const uint32_t slot = g_mctl->slot, bytes = g_mctl->frameBytes, slotBytes = g_mctl->slotBytes;
	const uint64_t fnv = g_mctl->fnv1a64;
	MemoryBarrier();
	if ((s0 & 1) || g_mctl->seq != s0) { _snprintf_s(res, resN, _TRUNCATE, "torn"); return; }
	seqOut = seq;
	if (!seq) { _snprintf_s(res, resN, _TRUNCATE, "noframe"); return; }
	wchar_t n[64]; _snwprintf_s(n, _TRUNCATE, VPSHELL_MODELTAP_DATA_FMT, GetCurrentProcessId());
	HANDLE h = OpenFileMappingW(FILE_MAP_READ, FALSE, n);
	if (!h) { _snprintf_s(res, resN, _TRUNCATE, "nodata"); return; }
	const uint64_t at = (uint64_t)slot * slotBytes;
	const uint8_t* v = (const uint8_t*)MapViewOfFile(h, FILE_MAP_READ, (DWORD)(at >> 32), (DWORD)at, slotBytes);
	std::vector<uint8_t> img(bytes);
	if (v) { memcpy(img.data(), v, bytes); UnmapViewOfFile(v); }
	CloseHandle(h);
	if (!v || bytes < sizeof(VPModelTapFrame)) { _snprintf_s(res, resN, _TRUNCATE, "noview"); return; }
	const VPModelTapFrame* fr = (const VPModelTapFrame*)img.data();
	if (fr->magic != VPSHELL_MODELTAP_MAGIC || fr->version != VPSHELL_MODELTAP_VERSION || fr->frameSeq != seq || fr->imageBytes != bytes) { _snprintf_s(res, resN, _TRUNCATE, "header"); return; }
	if (VPModelHash64(img.data() + fr->headerBytes, bytes - fr->headerBytes) != fnv || fr->fnv1a64 != fnv) { _snprintf_s(res, resN, _TRUNCATE, "hash"); return; }
	g_mLatched = fr->latchedBits; g_mCleared = VPMTAP_LATCH_CLEARED(fr->boxFlags);
	g_mBoxFlags = fr->boxFlags;
	g_mFnv = fnv; g_mBytes = bytes; g_mRows = fr->rowCount; g_mConsts = fr->constCount; g_mTargets = fr->targetCount;   // ticket 0876 step 2
	if ((uint64_t)fr->drawOffset + (uint64_t)fr->drawCount * sizeof(VPModelTapDraw) > bytes || (uint64_t)fr->rowOffset + (uint64_t)fr->rowCount * 16 > bytes ||
	    (uint64_t)fr->constOffset + (uint64_t)fr->constCount * 16 > bytes || (uint64_t)fr->targetOffset + (uint64_t)fr->targetCount * 32 > bytes)
		{ _snprintf_s(res, resN, _TRUNCATE, "bounds"); return; }
	const VPModelTapDraw* d = (const VPModelTapDraw*)(img.data() + fr->drawOffset);
	const float (*rows)[4] = (const float (*)[4])(img.data() + fr->rowOffset);
	const VPModelTapConst* k = (const VPModelTapConst*)(img.data() + fr->constOffset);
	ndOut = fr->drawCount;
	// every dropped cell has exactly one DROPPED record with its key and its context; every DROPPED record is a dropped cell
	int wantDrops = 0;
	for (int i = 0; i < kMCells; ++i) wantDrops += (imm[i] == 'D') + (def[i] == 'D');
	if (O.cpu) wantDrops += (g_cCells[0] == 'D') + (g_cCells[1] == 'D');   // ticket 4879
	uint32_t ndrop = 0;
	if (O.serverDraw)   // ticket 5776: what the server draws in the next frame
	{
		g_sTapOld = g_sTap;
		memset(&g_sTap, 0, sizeof(g_sTap));
		g_sTap.boxFlags = fr->boxFlags; g_sTap.setGen = fr->setGeneration;
		for (int i = 0; i < kMCells; ++i) g_sTap.inSet[i] = i < 5 && ((g_sSet >> i) & 1);
		for (uint32_t r = 0; r < fr->drawCount; ++r)
			for (int i = 0; i < kMCells; ++i)
			{
				VPModelKey want; MKey(i, want);
				if (memcmp(&want, &d[r].key, sizeof(want))) continue;
				const int ctx = (d[r].flags & VPMTAP_DRAW_DEFERRED) ? 1 : 0;
				g_sTap.have[ctx][i] = true; g_sTap.flags[ctx][i] = d[r].flags;
				break;
			}
		for (int c = 0; c < 2; ++c)
			for (int i = 0; i < kMCells; ++i)
			{
				if (g_sTap.have[c][i]) g_sAbsent[c][i] = 0;
				else if (!((MHide(f) >> (c * kMCells + i)) & 1u) && ++g_sAbsent[c][i] >= 2) g_sKnown[c][i] = false;   // R3
				// a cell dropped without a record (a lost one) is right only when the tap before named its key as the server's
				const char* cells = c ? def : imm;
				if (cells[i] == 'D' && !g_sTap.have[c][i] && srvmodels::TapRule(g_sTapOld.boxFlags, true) && SNamed(g_sTapOld, i)) --wantDrops;
			}
	}
	for (uint32_t r = 0; r < fr->drawCount; ++r)
	{
		const VPModelTapDraw& x = d[r];
		if (x.flags & VPMTAP_DRAW_HELD) g_mHeldRecs++;   // ticket 0788 (a held record is passed: never DROPPED as well)
		if (!(x.flags & VPMTAP_DRAW_DROPPED)) continue;
		ndrop++;
		if (x.key.flags & VPMKEY_INDEX32)   // ticket 4879: a CPU-built cell's record
		{
			const int cc = CCellOf(x.key);
			if (!O.cpu || cc < 0 || g_cCells[cc] != 'D') { _snprintf_s(res, resN, _TRUNCATE, "record %u: an R32 record of no dropped CPU cell", r); return; }
			if (x.instanceCount != 1 || x.instRows != 4 || (x.flags & VPMTAP_DRAW_DEFERRED)) { _snprintf_s(res, resN, _TRUNCATE, "record %u (cpu cell %d): form", r, cc); return; }
			if (cc == 0 && !RowsEq(rows[x.instRow], g_instData.data(), 16)) { _snprintf_s(res, resN, _TRUNCATE, "record %u (cpu cell 0): instance row", r); return; }
			continue;
		}
		const bool deferred = (x.flags & VPMTAP_DRAW_DEFERRED) != 0;
		const char* cells = deferred ? def : imm;
		int cell = -1;
		for (int i = 0; i < kMCells && cell < 0; ++i)
		{
			VPModelKey want; MKey(i, want);
			if (cells[i] == 'D' && !memcmp(&want, &x.key, sizeof(want))) cell = i;
		}
		if (cell < 0) { _snprintf_s(res, resN, _TRUNCATE, "record %u: no dropped cell with its key", r); return; }
		const MCell& c = kMCellsT[cell];
		if (x.env[0] != g_mTexId[3] || x.env[1] != g_mTexId[4] || x.env[2] != g_mTexId[5]) { _snprintf_s(res, resN, _TRUNCATE, "record %u: env", r); return; }
		const uint32_t total = x.instRows * x.instanceCount;
		if ((uint64_t)x.instRow + total > fr->rowCount) { _snprintf_s(res, resN, _TRUNCATE, "record %u: rows out of bounds", r); return; }
		if (c.cls == MC_BLOCK || c.cls == MC_INST)
		{
			const size_t first = c.cls == MC_BLOCK ? 0 : (size_t)16 * O.minst;
			if (x.instRows != 4 || x.instanceCount != (uint32_t)(c.cls == MC_BLOCK ? O.minst : kMInstLand) || !RowsEq(rows[x.instRow], g_instData.data() + first, (size_t)4 * total))
				{ _snprintf_s(res, resN, _TRUNCATE, "record %u (cell %d): instance rows", r, cell); return; }
		}
		else if (c.cls == MC_SINGLE)
		{
			if (x.instRows != 4 || x.instanceCount != 1 || !RowsEq(rows[x.instRow], g_cb0Data[deferred ? 1 : 0], 16))
				{ _snprintf_s(res, resN, _TRUNCATE, "record %u (cell %d): cb0 rows", r, cell); return; }
		}
		else if (c.cls == MC_SKIN)
		{
			const int n0 = cell == 3 ? 0 : 1, cnt = cell == 3 ? 1 : 2;
			const uint32_t* ids = IdsOf(deferred);   // ticket 5234: the ids and the palette this context's draws read
			const float* pal = PalOf(deferred);
			if (x.instRows != 96 || x.instanceCount != (uint32_t)cnt || x.skinId0 != ids[n0]) { _snprintf_s(res, resN, _TRUNCATE, "record %u (cell %d): skinned form", r, cell); return; }
			for (int q = 0; q < cnt; ++q)
				if (!RowsEq(rows[x.instRow + 96 * q], pal + (size_t)96 * 4 * ids[n0 + q], 96 * 4))
					{ _snprintf_s(res, resN, _TRUNCATE, "record %u (cell %d): palette rows", r, cell); return; }
		}
		if (x.vsCb1 >= fr->constCount || x.psCb1 != x.vsCb1 || k[x.vsCb1].rows != 22 || !RowsEq(rows[k[x.vsCb1].firstRow], g_cb1Data, 88))
			{ _snprintf_s(res, resN, _TRUNCATE, "record %u (cell %d): cb1", r, cell); return; }
	}
	ndropOut = ndrop;
	if ((int)ndrop != wantDrops) { _snprintf_s(res, resN, _TRUNCATE, "%u dropped records for %d dropped cells", ndrop, wantDrops); return; }
	if (fr->dropped[0] + fr->dropped[1] != ndrop) { _snprintf_s(res, resN, _TRUNCATE, "header dropped %u+%u != %u", fr->dropped[0], fr->dropped[1], ndrop); return; }
	_snprintf_s(res, resN, _TRUNCATE, "ok");
	g_mctl->ackServerPid = ServerPid();
	g_mctl->ackResult = 0;
	MemoryBarrier();
	g_mctl->ackFrameSeq = seq;
	(void)f;
}

// the first 5 bytes of each implementation the composite must hook (MinHook writes a jump there)
struct Prologue { const char* what; const uint8_t* addr; uint8_t orig[5]; };
static Prologue g_pro[8];
static int g_nPro;
// ---------------------------------------------------------------------------------------------------------------------
// Ticket 4788 (E3a, the particle tap; effects-server.md 5): --fork draws Fork-like draws every frame from one dynamic index
// buffer (R16, quads of 6 indices 4q, 4q+1, 4q+2, 4q+2, 4q+1, 4q+3), one dynamic vertex buffer (stride 68, the EXE's Fork
// vertex size) and one dynamic VS/PS cb1 (128 bytes), all written by WRITE_DISCARD maps on the immediate context with
// contents that name the frame (vertex v of frame f: u32 f, u32 v, then bytes (f * 7 + v * 13 + k) & 0xFF; cb1: u32 f, then
// (f * 5 + k) & 0xFF). The draws (the host's Fork-like programs, shader ids FSH0 + the kVPForkPrograms index):
//   immediate  A (0, 2) DII 6 at 0;  B (0, 4) DII 12 at 6, additive blend;  C (1, 10) DrawIndexed 18 at 18 (its quads
//              begin 2 vertices later, 4788 a3: FIndex; the tap copies one quad more on each side: FFirst, FCount);  D (1, 2) DII 6
//              at 36: no Fork pair (not recorded, counted as not_pair)
//   deferred   E (0, 3) DII 6 at 42;  F (0, 8) DII 24 at 48 (recorded, finished and executed with the units' deferred cells)
// After each Present the host reads the tap's section as a reader would (shell_particle_tap.h) and checks the newest frame:
// the records are A, B, C, E, F in that order (E and F deferred), their bytes equal what the frame named by the vertex
// bytes wrote, and the hash. 4788 a3: B and F bind a second t0 equal to the first in size, format, mips and content (another
// object); every record's t0 session key (texKey[0], VPPTAP_VERSION 2) is set and stays the same for its texture over the
// frames (ka: the first texture's, kb: the second's). One line per frame: "PT <f> seq=<s> new=<0|1> nd=<n> imm=<k> def=<k>
// hf=<frame> nobytes=<k> notpair=<k> rf=<record 0's frame> ka=<key> kb=<key> check=<ok|...>", or "PT <f> section=none".
// ---------------------------------------------------------------------------------------------------------------------
static ID3D11Buffer* g_fIb;
static ID3D11Buffer* g_fVb;
static ID3D11Buffer* g_fCb;
static ID3D11Texture2D* g_fRt;
static ID3D11RenderTargetView* g_fRtv;
static ID3D11Texture2D* g_fTex;
static ID3D11ShaderResourceView* g_fSrv;
static ID3D11Texture2D* g_fTex2;             // 4788 a3: a second t0 of the same size, format, mips and content (another object)
static ID3D11ShaderResourceView* g_fSrv2;
static ID3D11BlendState* g_fAdd;
static const UINT kFQuads = 64, kFStride = 68, kFCb = 128;
struct FDrawDef { uint8_t vs, ps; bool deferred, dii; UINT count, start; bool additive; bool tex2; };
static const FDrawDef kFDraws[] = {
	{ 0, 2, false, true, 6, 0, false, false }, { 0, 4, false, true, 12, 6, true, true }, { 1, 10, false, false, 18, 18, false, false },
	{ 1, 2, false, true, 6, 36, false, false }, { 0, 3, true, true, 6, 42, false, false }, { 0, 8, true, true, 24, 48, false, true } };
static const int kFDrawN = (int)(sizeof(kFDraws) / sizeof(kFDraws[0]));
static const int kFRecN = 5;   // D is no pair
static uint64_t g_fSeenSeq;
static uint32_t g_fKey[2];                   // 4788 a3: the session keys the reader saw for t0 (texture 1, texture 2)

static bool FResources()
{
	D3D11_BUFFER_DESC bd = {};
	bd.Usage = D3D11_USAGE_DYNAMIC; bd.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
	bd.ByteWidth = kFQuads * 6 * 2; bd.BindFlags = D3D11_BIND_INDEX_BUFFER;
	if (FAILED(g_dev->CreateBuffer(&bd, nullptr, &g_fIb))) return false;
	bd.ByteWidth = kFQuads * 4 * kFStride; bd.BindFlags = D3D11_BIND_VERTEX_BUFFER;
	if (FAILED(g_dev->CreateBuffer(&bd, nullptr, &g_fVb))) return false;
	bd.ByteWidth = kFCb; bd.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
	if (FAILED(g_dev->CreateBuffer(&bd, nullptr, &g_fCb))) return false;
	D3D11_TEXTURE2D_DESC td = {};
	td.Width = 16; td.Height = 16; td.MipLevels = 1; td.ArraySize = 1; td.Format = DXGI_FORMAT_R8G8B8A8_UNORM; td.SampleDesc.Count = 1;
	td.Usage = D3D11_USAGE_DEFAULT; td.BindFlags = D3D11_BIND_RENDER_TARGET;
	if (FAILED(g_dev->CreateTexture2D(&td, nullptr, &g_fRt)) || FAILED(g_dev->CreateRenderTargetView(g_fRt, nullptr, &g_fRtv))) return false;
	std::vector<uint32_t> px(8 * 8, 0x80FF8040u);
	D3D11_SUBRESOURCE_DATA sd = { px.data(), 8 * 4, 0 };
	td.Width = 8; td.Height = 8; td.Usage = D3D11_USAGE_IMMUTABLE; td.BindFlags = D3D11_BIND_SHADER_RESOURCE;
	if (FAILED(g_dev->CreateTexture2D(&td, &sd, &g_fTex)) || FAILED(g_dev->CreateShaderResourceView(g_fTex, nullptr, &g_fSrv))) return false;
	if (FAILED(g_dev->CreateTexture2D(&td, &sd, &g_fTex2)) || FAILED(g_dev->CreateShaderResourceView(g_fTex2, nullptr, &g_fSrv2))) return false;
	D3D11_BLEND_DESC bl = {};
	bl.RenderTarget[0].BlendEnable = TRUE; bl.RenderTarget[0].SrcBlend = D3D11_BLEND_ONE; bl.RenderTarget[0].DestBlend = D3D11_BLEND_ONE;
	bl.RenderTarget[0].BlendOp = D3D11_BLEND_OP_ADD; bl.RenderTarget[0].SrcBlendAlpha = D3D11_BLEND_ONE; bl.RenderTarget[0].DestBlendAlpha = D3D11_BLEND_ZERO;
	bl.RenderTarget[0].BlendOpAlpha = D3D11_BLEND_OP_ADD; bl.RenderTarget[0].RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
	return SUCCEEDED(g_dev->CreateBlendState(&bl, &g_fAdd));
}

// 4788 a3: quads 3..5 (draw C) begin 2 vertices later, as J1 found 1,073 live draws do (effects-server.md 5.10)
static uint16_t FIndex(UINT i) { const UINT q = i / 6, k = i % 6; static const uint8_t c[6] = { 0, 1, 2, 2, 1, 3 }; return (uint16_t)(4 * q + c[k] + (q >= 3 && q <= 5 ? 2 : 0)); }
// the tap's copied vertex range of a quad draw (one quad more on each side, clamped to the buffer)
static UINT FFirst(UINT start) { const UINT q0 = start / 6 * 4; return q0 >= 4 ? q0 - 4 : 0; }
static UINT FCount(UINT start, UINT count) { const UINT f = FFirst(start), e = start / 6 * 4 + count / 6 * 4 + 4; return (e > kFQuads * 4 ? kFQuads * 4 : e) - f; }
static uint8_t FVtxByte(uint32_t f, uint32_t v, uint32_t k)
{
	if (k < 4) return (uint8_t)(f >> (8 * k));
	if (k < 8) return (uint8_t)(v >> (8 * (k - 4)));
	return (uint8_t)((f * 7u + v * 13u + k) & 0xFFu);
}
static uint8_t FCbByte(uint32_t f, uint32_t k) { return k < 4 ? (uint8_t)(f >> (8 * k)) : (uint8_t)((f * 5u + k) & 0xFFu); }

static void FMaps(int f)
{
	D3D11_MAPPED_SUBRESOURCE m;
	if (SUCCEEDED(g_imm->Map(g_fIb, 0, D3D11_MAP_WRITE_DISCARD, 0, &m)))
	{
		for (UINT i = 0; i < kFQuads * 6; ++i) ((uint16_t*)m.pData)[i] = FIndex(i);
		g_imm->Unmap(g_fIb, 0);
	}
	if (SUCCEEDED(g_imm->Map(g_fVb, 0, D3D11_MAP_WRITE_DISCARD, 0, &m)))
	{
		uint8_t* p = (uint8_t*)m.pData;
		for (UINT v = 0; v < kFQuads * 4; ++v) for (UINT k = 0; k < kFStride; ++k) p[v * kFStride + k] = FVtxByte((uint32_t)f, v, k);
		g_imm->Unmap(g_fVb, 0);
	}
	if (SUCCEEDED(g_imm->Map(g_fCb, 0, D3D11_MAP_WRITE_DISCARD, 0, &m)))
	{
		for (UINT k = 0; k < kFCb; ++k) ((uint8_t*)m.pData)[k] = FCbByte((uint32_t)f, k);
		g_imm->Unmap(g_fCb, 0);
	}
}

static void FDraw(ID3D11DeviceContext* c, bool deferred)
{
	c->OMSetRenderTargets(1, &g_fRtv, nullptr);
	const D3D11_VIEWPORT vp = { 0, 0, 16, 16, 0, 1 };
	c->RSSetViewports(1, &vp);
	c->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
	c->IASetInputLayout(nullptr);
	c->IASetIndexBuffer(g_fIb, DXGI_FORMAT_R16_UINT, 0);
	const UINT stride = kFStride, off = 0;
	c->IASetVertexBuffers(0, 1, &g_fVb, &stride, &off);
	c->VSSetConstantBuffers(1, 1, &g_fCb);
	c->PSSetConstantBuffers(1, 1, &g_fCb);
	c->PSSetShaderResources(0, 1, &g_fSrv);
	for (int i = 0; i < kFDrawN; ++i)
	{
		const FDrawDef& d = kFDraws[i];
		if (d.deferred != deferred) continue;
		c->OMSetBlendState(d.additive ? g_fAdd : nullptr, nullptr, 0xFFFFFFFFu);
		c->PSSetShaderResources(0, 1, d.tex2 ? &g_fSrv2 : &g_fSrv);
		c->VSSetShader(g_vsObj[FSH0 + d.vs], nullptr, 0);
		c->PSSetShader(g_psObj[FSH0 + d.ps], nullptr, 0);
		if (d.dii) c->DrawIndexedInstanced(d.count, 1, d.start, 0, 0);
		else c->DrawIndexed(d.count, d.start, 0);
	}
	c->OMSetBlendState(nullptr, nullptr, 0xFFFFFFFFu);
	ID3D11Buffer* nb = nullptr; ID3D11ShaderResourceView* ns = nullptr; const UINT z = 0;
	c->IASetVertexBuffers(0, 1, &nb, &z, &z);
	c->VSSetConstantBuffers(1, 1, &nb);
	c->PSSetConstantBuffers(1, 1, &nb);
	c->PSSetShaderResources(0, 1, &ns);
}

// the reader: the newest published frame, checked whole (seqlock, header, hash, records, bytes)
static void FRead(int f)
{
	wchar_t name[64]; _snwprintf_s(name, _TRUNCATE, VPPTAP_SECTION_FMT, GetCurrentProcessId());
	HANDLE h = OpenFileMappingW(FILE_MAP_READ, FALSE, name);
	if (!h) { Log("PT %d section=none", f); return; }
	char why[160] = "ok";
	uint64_t seq = 0; uint32_t nd = 0, nimm = 0, ndef = 0, nob = 0, notPair = 0; uint32_t hf = 0xFFFFFFFFu; int isNew = 0; uint32_t rf0 = 0;   // rf0: record 0's recordFrame (4788 a3)
	const VPParticleTapControl* ctl = (const VPParticleTapControl*)MapViewOfFile(h, FILE_MAP_READ, 0, 0, sizeof(VPParticleTapControl));
	std::vector<uint8_t> img;
	if (!ctl) _snprintf_s(why, _TRUNCATE, "control view failed");
	else
	{
		VPParticleTapControl c = {};
		for (int tries = 0; tries < 100; ++tries)
		{
			const uint32_t s0 = ctl->seq;
			if (s0 & 1) { Sleep(1); continue; }
			memcpy(&c, (const void*)ctl, sizeof(c));
			MemoryBarrier();
			if (ctl->seq == s0) break;
		}
		seq = c.frameSeq;
		if (c.magic != VPPTAP_MAGIC || c.version != VPPTAP_VERSION) _snprintf_s(why, _TRUNCATE, "control magic/version");
		else if (c.state != VPPTAP_STATE_RUNNING) _snprintf_s(why, _TRUNCATE, "state %u", c.state);
		else if (seq && seq != g_fSeenSeq)
		{
			isNew = 1;
			g_fSeenSeq = seq;
			const uint64_t off = (uint64_t)c.slotOffset + (uint64_t)c.slot * c.slotBytes;
			const uint8_t* v = (const uint8_t*)MapViewOfFile(h, FILE_MAP_READ, (DWORD)(off >> 32), (DWORD)off, c.frameBytes);
			if (!v) _snprintf_s(why, _TRUNCATE, "slot view failed");
			else { img.assign(v, v + c.frameBytes); UnmapViewOfFile(v); }
			if ((ctl->seq & 1u) || ctl->frameSeq != seq) _snprintf_s(why, _TRUNCATE, "torn (moved while read)");
			else if (!img.empty())
			{
				const VPParticleTapFrame* fr = (const VPParticleTapFrame*)img.data();
				if (img.size() < sizeof(*fr) || fr->magic != VPPTAP_MAGIC || fr->headerBytes != sizeof(*fr) || fr->drawBytes != sizeof(VPParticleTapDraw)
				    || fr->frameSeq != seq || fr->imageBytes != img.size())
					_snprintf_s(why, _TRUNCATE, "frame header");
				else if (VPPTapFnv(img.data() + fr->headerBytes, fr->imageBytes - fr->headerBytes) != fr->fnv1a64 || fr->fnv1a64 != c.fnv1a64)
					_snprintf_s(why, _TRUNCATE, "hash");
				else if ((uint64_t)fr->drawOffset + (uint64_t)fr->drawCount * sizeof(VPParticleTapDraw) > fr->imageBytes)
					_snprintf_s(why, _TRUNCATE, "draws out of the image");
				else
				{
					nd = fr->drawCount; notPair = fr->notPair;
					if (nd) rf0 = ((const VPParticleTapDraw*)(img.data() + fr->drawOffset))->recordFrame;
					const VPParticleTapDraw* d = (const VPParticleTapDraw*)(img.data() + fr->drawOffset);
					static const int kRec[kFRecN] = { 0, 1, 2, 4, 5 };   // kFDraws rows recorded, in execution order
					if (nd != (uint32_t)kFRecN) _snprintf_s(why, _TRUNCATE, "%u records, want %d", nd, kFRecN);
					for (uint32_t i = 0; i < nd && i < (uint32_t)kFRecN && !strcmp(why, "ok"); ++i)
					{
						const FDrawDef& w = kFDraws[kRec[i]];
						const VPParticleTapDraw& r = d[i];
						(r.flags & VPPTAP_F_DEFERRED ? ndef : nimm)++;
						if (r.vs != w.vs || r.ps != w.ps || !(r.flags & VPPTAP_F_DEFERRED) != !w.deferred || r.indexCount != w.count || r.startIndex != w.start
						    || r.order != i || r.vbStride != kFStride || r.ibFormat != (uint32_t)DXGI_FORMAT_R16_UINT)
							{ _snprintf_s(why, _TRUNCATE, "record %u differs (vs %u ps %u flags 0x%X count %u start %u)", i, r.vs, r.ps, r.flags, r.indexCount, r.startIndex); break; }
						if (r.blendEnable != (w.additive ? 1u : 0u) || (w.additive && (r.srcBlend != D3D11_BLEND_ONE || r.destBlend != D3D11_BLEND_ONE)))
							{ _snprintf_s(why, _TRUNCATE, "record %u blend %u %u %u", i, r.blendEnable, r.srcBlend, r.destBlend); break; }
						if (r.tex[0].width != 8 || r.tex[0].height != 8 || r.tex[1].width != 0)
							{ _snprintf_s(why, _TRUNCATE, "record %u textures %ux%u %ux%u", i, r.tex[0].width, r.tex[0].height, r.tex[1].width, r.tex[1].height); break; }
						// 4788 a3: t0's session key (VPPTAP_VERSION 2): set, stable over frames, one per texture object (the two
						// textures are equal in size, format, mips and content), its first-use frame at most the record's; no t1
						{
							uint32_t& want = g_fKey[w.tex2 ? 1 : 0];
							const uint32_t k = r.texKey[0];
							if (k == 0 || k == VPPTAP_KEY_FULL || r.texKey[1] != 0 || (k >> 8) > r.recordFrame)
								{ _snprintf_s(why, _TRUNCATE, "record %u keys 0x%X 0x%X (record frame %u)", i, k, r.texKey[1], r.recordFrame); break; }
							if (!want) want = k;
							if (k != want) { _snprintf_s(why, _TRUNCATE, "record %u key 0x%X, earlier 0x%X", i, k, want); break; }
						}
						if (r.flags & VPPTAP_F_NOBYTES) { ++nob; continue; }
						if (r.idxSize != w.count * 2 || r.firstVertex != FFirst(w.start) || r.vertexCount != FCount(w.start, w.count)
						    || r.vtxSize != FCount(w.start, w.count) * kFStride || r.cbSize != kFCb || !(r.flags & VPPTAP_F_VTX_QUADS)
						    || (r.flags & (VPPTAP_F_VTX_OUTSIDE | VPPTAP_F_STALE | VPPTAP_F_TRACK_MISMATCH)))
							{ _snprintf_s(why, _TRUNCATE, "record %u sizes %u %u %u first %u count %u flags 0x%X", i, r.idxSize, r.vtxSize, r.cbSize, r.firstVertex, r.vertexCount, r.flags); break; }
						if ((uint64_t)r.cbOffset + r.cbSize > img.size() || (uint64_t)r.vtxOffset + r.vtxSize > img.size() || (uint64_t)r.idxOffset + r.idxSize > img.size())
							{ _snprintf_s(why, _TRUNCATE, "record %u bytes out of the image", i); break; }
						const uint16_t* ix = (const uint16_t*)(img.data() + r.idxOffset);
						for (UINT k = 0; k < w.count && !strcmp(why, "ok"); ++k)
							if (ix[k] != FIndex(w.start + k)) _snprintf_s(why, _TRUNCATE, "record %u index %u", i, k);
						const uint8_t* vb = img.data() + r.vtxOffset;
						const uint32_t rf = *(const uint32_t*)vb;
						if (hf == 0xFFFFFFFFu) hf = rf;
						if (rf != hf || (int)rf > f || (int)rf < f - 6) { if (!strcmp(why, "ok")) _snprintf_s(why, _TRUNCATE, "record %u names frame %u (frame %d, first %u)", i, rf, f, hf); break; }
						const UINT v0 = r.firstVertex;   // 4788 a3: the copied range starts one quad before the draw's
						for (UINT v = 0; v < r.vtxSize / kFStride && !strcmp(why, "ok"); ++v)
							for (UINT k = 0; k < kFStride; ++k)
								if (vb[v * kFStride + k] != FVtxByte(rf, v0 + v, k)) { _snprintf_s(why, _TRUNCATE, "record %u vertex %u byte %u", i, v, k); break; }
						const uint8_t* cbp = img.data() + r.cbOffset;
						for (UINT k = 0; k < kFCb && !strcmp(why, "ok"); ++k)
							if (cbp[k] != FCbByte(rf, k)) _snprintf_s(why, _TRUNCATE, "record %u cb byte %u", i, k);
					}
					if (!strcmp(why, "ok") && notPair != 1) _snprintf_s(why, _TRUNCATE, "not_pair %u, want 1", notPair);
				}
			}
		}
		UnmapViewOfFile(ctl);
	}
	CloseHandle(h);
	Log("PT %d seq=%llu new=%d nd=%u imm=%u def=%u hf=%d nobytes=%u notpair=%u rf=%u ka=%u kb=%u check=%s", f, (unsigned long long)seq, isNew, nd, nimm, ndef,
	    hf == 0xFFFFFFFFu ? -1 : (int)hf, nob, notPair, rf0, g_fKey[0], g_fKey[1], why);
}

static void Remember(const char* what, void* obj, int slot)
{
	Prologue& p = g_pro[g_nPro++];
	p.what = what; p.addr = (const uint8_t*)(*(void***)obj)[slot]; memcpy(p.orig, p.addr, 5);
}
static bool AllHooked() { for (int i = 0; i < g_nPro; ++i) if (!memcmp(g_pro[i].addr, g_pro[i].orig, 5)) return false; return true; }

static LRESULT CALLBACK WndProc(HWND h, UINT m, WPARAM w, LPARAM l) { return DefWindowProcW(h, m, w, l); }

static int Run()
{
	if (!Compile()) return 5;
	if (O.dump[0])
	{
		for (int id = 0; id < NSH; ++id)
		{
			wchar_t p[MAX_PATH]; _snwprintf_s(p, _TRUNCATE, L"%ls\\shader%02d.bin", O.dump, id);
			FILE* f = nullptr;
			if (_wfopen_s(&f, p, L"wb") || !f) return 7;
			fwrite(g_code[id]->GetBufferPointer(), 1, g_code[id]->GetBufferSize(), f);
			fclose(f);
		}
		Log("dumped %d shaders to %ls", NSH, O.dump);
		return 0;
	}
	WNDCLASSW wc = {}; wc.lpfnWndProc = WndProc; wc.hInstance = GetModuleHandleW(nullptr); wc.lpszClassName = L"VPUnitFilterHost";
	RegisterClassW(&wc);
	HWND wnd = CreateWindowExW(0, wc.lpszClassName, L"unit_filter_host", WS_OVERLAPPEDWINDOW, 0, 0, 256, 96, nullptr, nullptr, wc.hInstance, nullptr);
	ShowWindow(wnd, SW_SHOWNOACTIVATE);
	DXGI_SWAP_CHAIN_DESC sd = {};
	sd.BufferDesc.Width = 192; sd.BufferDesc.Height = 32; sd.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
	sd.SampleDesc.Count = 1; sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT; sd.BufferCount = 2; sd.OutputWindow = wnd; sd.Windowed = TRUE;
	sd.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
	D3D_FEATURE_LEVEL fl;
	HRESULT hr = D3D11CreateDeviceAndSwapChain(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, 0, nullptr, 0, D3D11_SDK_VERSION, &sd, &g_sc, &g_dev, &fl, &g_imm);
	if (FAILED(hr)) { Log("device failed 0x%08X", hr); return 4; }
	if (FAILED(g_dev->CreateDeferredContext(0, &g_def))) { Log("deferred context failed"); return 4; }
	Log("device %p FL %x immediate %p deferred %p", g_dev, fl, g_imm, g_def);
	if (!Resources()) { Log("resources failed"); return 4; }
	if (!MakeSection()) return 4;
	if (O.fakeExe && (!CreateShaders(g_dev) || !FakeExe(g_dev))) return 4;

	// slots: ID3D11Device CreateVertexShader 12, CreatePixelShader 15; ID3D11DeviceContext PSSetShader 9, DrawIndexedInstanced 20;
	// IDXGISwapChain Present 8 (d3d11.h / dxgi.h declaration order; the composite takes its slots from the SDK's C declarations)
	Remember("Present", g_sc, 8);
	if (!O.waitPresentOnly)
	{
		Remember("CreateVertexShader", g_dev, 12);
		Remember("CreatePixelShader", g_dev, 15);
		Remember("immediate PSSetShader", g_imm, 9);
		Remember("immediate DrawIndexedInstanced", g_imm, 20);
		Remember("deferred PSSetShader", g_def, 9);
		Remember("deferred DrawIndexedInstanced", g_def, 20);
	}
	// ticket 4874: --early creates the model meshes and textures before the composite is loaded: not in its creation table (the read-back finds them)
	if (O.models && O.early && !MResources()) { Log("model resources failed"); return 4; }
	if (O.stallOther)   // ticket 5889: the second swap chain, before the composite is loaded (no factory hook sees its creation)
	{
		HWND wnd2 = CreateWindowExW(0, wc.lpszClassName, L"unit_filter_host 2", WS_OVERLAPPEDWINDOW, 0, 120, 128, 64, nullptr, nullptr, wc.hInstance, nullptr);
		ShowWindow(wnd2, SW_SHOWNOACTIVATE);
		DXGI_SWAP_CHAIN_DESC sd2 = sd;
		sd2.BufferDesc.Width = 64; sd2.BufferDesc.Height = 16; sd2.OutputWindow = wnd2;
		ID3D11Device* dev2 = nullptr; ID3D11DeviceContext* imm2 = nullptr;
		if (FAILED(D3D11CreateDeviceAndSwapChain(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, 0, nullptr, 0, D3D11_SDK_VERSION, &sd2, &g_sc2, &dev2, nullptr, &imm2)))
			{ Log("--stall-other-chain: the second device failed"); return 4; }
		Log("second swap chain %p (window %p)", g_sc2, wnd2);
	}
	HMODULE dll = LoadLibraryW(O.dll);
	if (!dll) { Log("LoadLibrary(%ls) failed %u", O.dll, GetLastError()); return 6; }
	Log("loaded %ls", O.dll);
	// ticket 0876: the composite's model publication may run on its worker; the EXE's next camera publish waits for it, this
	// host (which reads the tap right after its Present) waits here instead (absent from a composite before 0876: no wait)
	typedef int(__cdecl* PFN_PubWait)(void);
	const PFN_PubWait pubWait = (PFN_PubWait)GetProcAddress(dll, "VPShell_ModelPublishWait");
	Log("publish wait export %s", pubWait ? "found" : "absent");
	const int64_t t0 = Qpc();
	while (!AllHooked())
	{
		if (Qpc() - t0 > 20 * g_freq.QuadPart)
		{
			for (int i = 0; i < g_nPro; ++i) if (!memcmp(g_pro[i].addr, g_pro[i].orig, 5)) Log("not hooked: %s %p", g_pro[i].what, g_pro[i].addr);
			return 3;
		}
		Heartbeat(0);
		g_sc->Present(0, 0);
		Sleep(10);
	}
	Log("hooks in place after %.0f ms", (double)(Qpc() - t0) * 1000.0 / g_freq.QuadPart);
	if (!O.fakeExe && !CreateShaders(g_dev)) return 4;
	if (O.fork && !FResources()) { Log("--fork: resources failed"); return 4; }   // ticket 4788 (after the hooks: t0's creation is hashed)
	// ticket 4874: the model meshes and textures are created after the composite's hooks are in place (as the EXE's game
	// load comes after the composite), so their creations are hashed
	if (O.models && ((!O.early && !MResources()) || !MMakeSet())) { Log("model resources or set section failed"); return 4; }
	if (O.race && (!O.models || FAILED(g_dev->CreateDeferredContext(0, &g_def2)))) { Log("--race: needs --models and a second deferred context"); return 4; }   // ticket 5221
	if (O.bbWorker && (!O.models || (!g_def2 && FAILED(g_dev->CreateDeferredContext(0, &g_def2))) || !MBbSetup()))   // ticket 5246
		{ Log("--bb-worker: needs --models, a second deferred context and the back buffer's views"); return 4; }
	if (O.models)
	{
		// one Present before frame 0, so the composite's control block exists and the server's set and want bits are in
		// it before frame 0's Present latches the first word (a server sets its bits only after its set is applied)
		Heartbeat(0);
		g_sc->Present(0, 0);
		if (pubWait) pubWait();
		MControl(0);
	}

	for (int f = 0; f < O.frames; ++f)
	{
		Heartbeat(f);
		ApplyWords(f, false);
		for (int at : O.mapAt) if (at == f && g_hdr) VPSHELL_CAMERA(g_hdr)->gridSeq++;   // ticket 5987
		Stall(f, false);   // ticket 5728
		const float black[4] = { 0, 0, 0, 0 };
		g_imm->ClearRenderTargetView(g_rtv, black);
		if (O.models)   // ticket 4874: the model scene's immediate part (its deferred part follows the units' deferred cells)
		{
			MControl(f);
			if (f == O.writeAt)   // a later write into t0 (texture 0): the composite clears its identity
			{
				std::vector<uint8_t> z((size_t)256 * 256 * 4, 0x55);
				g_imm->UpdateSubresource(g_mTex[0], 0, nullptr, z.data(), 256 * 4, 0);
				Log("t0 written by UpdateSubresource at frame %d", f);
			}
			if (O.deferEarly) MDrawCells(g_def, kMCells, f, 1);   // recorded before the immediate context's Maps
			MFrameMaps(f);
			g_imm->ClearRenderTargetView(g_mRtv, black);
			g_imm->ClearDepthStencilView(g_mDsv, D3D11_CLEAR_DEPTH | D3D11_CLEAR_STENCIL, 1.0f, 0);
			MDrawCells(g_imm, 0, f, 0);
			if (O.cpu) { g_cLateNow = f < O.cpuLate; CDraw(f); }   // ticket 4879 (0597: --cpu-late)
		}
		if (O.fork) { FMaps(f); FDraw(g_imm, false); }   // ticket 4788
		DrawCells(g_imm, 0);
		ApplyWords(f, true);
		// DrawAuto with the pair (0, 2): counted (dropped or passed), draws nothing (the buffer was never a stream-output target)
		const UINT stride = 16, off = 0;
		g_imm->IASetVertexBuffers(0, 1, &g_soVb, &stride, &off);
		g_imm->VSSetShader(g_vsObj[0], nullptr, 0);
		g_imm->PSSetShader(g_psObj[2], nullptr, 0);
		g_imm->DrawAuto();
		ID3D11Buffer* nullVb = nullptr;
		g_imm->IASetVertexBuffers(0, 1, &nullVb, &stride, &off);
		if (O.fork) FDraw(g_def, true);   // ticket 4788
		DrawCells(g_def, 12);
		if (O.models && !O.deferEarly) MDrawCells(g_def, kMCells, f, 1);
		ID3D11CommandList* cl = nullptr;
		if (FAILED(g_def->FinishCommandList(FALSE, &cl))) { Log("FinishCommandList failed"); return 4; }
		g_imm->ExecuteCommandList(cl, FALSE);
		cl->Release();
		// ticket 5221: after the frame's own lists are placed, so the race's records (never placed) take only the record
		// budget the frame's cells left (Reserve: half the tap slot per Present); the frame's drops and checks stay as without it
		if (O.race && f >= 1 && !MRace(f)) return 4;
		if (O.bbWorker && f >= 1 && !MBbWorker(f)) return 4;   // ticket 5246
		if (O.models && O.mapCheck) MCheckBuffers(f);   // ticket 0719
		g_imm->CopyResource(g_stage, g_rt);
		if (O.models) g_imm->CopyResource(g_mStage, g_mRt);
		if (O.models && O.serverDraw) MServerDraw(f);   // ticket 5776
		if (O.models && O.cpu) g_imm->CopyResource(g_cStage, g_cRt);
		Stall(f, true);   // ticket 5728
		g_sc->Present(0, 0);
		if (pubWait) pubWait();   // ticket 0876
		if (O.models && O.cpu) CClassify();
		D3D11_MAPPED_SUBRESOURCE m;
		if (FAILED(g_imm->Map(g_stage, 0, D3D11_MAP_READ, 0, &m))) { Log("Map failed"); return 4; }
		const uint8_t* row = (const uint8_t*)m.pData + (size_t)m.RowPitch * (kCellPx / 2);
		char imm[16], def[16];
		Classify(row, 0, imm);
		Classify(row, 12, def);
		g_imm->Unmap(g_stage, 0);
		VPShellMode* md = Mode();
		Log("F %d imm=%s def=%s latched=%u lpresent=%u dropped=%u passed_set=%u fstate=0x%X", f, imm, def, md ? md->latchedWord : 0,
			md ? md->latchedPresent : 0, md ? md->droppedTotal : 0, md ? md->passedSetTotal : 0, md ? md->filterState : 0);
		if (O.fork) FRead(f);   // ticket 4788
		if (O.models)
		{
			D3D11_MAPPED_SUBRESOURCE mm;
			if (FAILED(g_imm->Map(g_mStage, 0, D3D11_MAP_READ, 0, &mm))) { Log("Map (models) failed"); return 4; }
			const uint8_t* mrow = (const uint8_t*)mm.pData + (size_t)mm.RowPitch * (kCellPx / 2);
			char mi[16], mdf[16];
			MClassify(mrow, 0, f, mi);
			MClassify(mrow, kMCells, f, mdf);
			g_imm->Unmap(g_mStage, 0);
			char res[160]; uint64_t seq; uint32_t nd, ndrop;
			MReadTap(f, mi, mdf, res, sizeof(res), seq, nd, ndrop);
			Log("M %d imm=%s def=%s fs2=0x%X dc=%u dl=%u pc=%u pl=%u seq=%llu nd=%u ndrop=%u check=%s", f, mi, mdf, md ? VPMODE_FILTERSTATE2(md) : 0,
				md ? VPMODE_DROPPED_CITIES(md) : 0, md ? VPMODE_DROPPED_LANDMARKS(md) : 0, md ? VPMODE_PASSEDSET_CITIES(md) : 0, md ? VPMODE_PASSEDSET_LANDMARKS(md) : 0,
				(unsigned long long)seq, nd, ndrop, res);
			if (O.serverDraw) MServerCount(f);   // ticket 5776
			Log("H %d nheld=%u", f, g_mHeldRecs);   // ticket 0788
			Log("L %d latched=0x%X cleared=0x%X box=0x%X", f, g_mLatched, g_mCleared, g_mBoxFlags);   // tickets 5728, 5979
			Log("K %d fnv=%016llx bytes=%u rows=%u consts=%u targets=%u", f, (unsigned long long)g_mFnv, g_mBytes, g_mRows, g_mConsts, g_mTargets);   // ticket 0876 step 2
			if (O.cpu)   // ticket 4879: the server's part for the CPU-built cells
			{
				uint32_t ggen = 0; char why[96] = "ok";
				const int held = CHeld(ggen, why, sizeof(why));
				if (held == 3 && O.cpuSet == CS_HELD) CPublish(f);
				Log("C %d cells=%s held=%d geom_gen=%u set_gen=%u check=%s", f, g_cCells, held, ggen, g_mset ? g_mset->generation : 0u, why);
				if (O.cpuStop >= 0 && f >= O.cpuStop && g_cStopped < 0)   // ticket 0597: stop the cell whose vertex buffer is held
				{
					g_cStopped = (g_cHeldMask & 2u) ? 0 : (g_cHeldMask & 4u) ? 1 : 0;
					Log("Cstop %d cell=%d mask=%u ofs=%d/%d/%d", f, g_cStopped, g_cHeldMask, (int)g_cOfs[0], (int)g_cOfs[1], (int)g_cOfs[2]);
				}
			}
		}
		MSG msg; while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) DispatchMessageW(&msg);
	}
	const int64_t h0 = Qpc();
	while ((Qpc() - h0) * 1000 < (int64_t)O.holdMs * g_freq.QuadPart)
	{
		Heartbeat(O.frames);
		g_sc->Present(0, 0);
		Sleep(15);
		MSG msg; while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) DispatchMessageW(&msg);
	}
	Log("done");
	return 0;
}

// ---------------------------------------------------------------------------------------------------------------------
// Ticket 0758: --tailread ROUNDS. The composite's tail read (shell/composite/tail_read.h, used by unit_filter.cpp OnUnmap)
// over the cases of 0757's bench (shell/evidence/0757/tailread/tailread.cpp): a 256 KB DYNAMIC vertex buffer mapped
// WRITE_DISCARD, its first half written (the EXE's part), then [half + soff, half + soff + n) read, at every level this CPU
// has (memcpy, sse4.1, avx2), into a destination at offset doff of a guarded buffer. Each read is compared with memcpy's of
// the same map, read before or after it alternately (bad), the bytes around the destination must stay untouched (guard),
// and with fill=full (the whole buffer written in this map: the tail is the host's bytes) memcpy's read must equal what the
// host wrote (pattern). src=cached repeats it on ordinary memory. The bench's tails (4, 16, 40, 84, 128 KB, page-aligned
// source, doff 0 and 8: the shadow is realloc'd) run ROUNDS rounds with the median time; the edge cases (unaligned source,
// lengths around 16, 32, 64 and a page, destinations at offset 1 and 8) run once each. Lines:
//   "TR cpu=<best level> adapter=<name> vendor=0x<id>"
//   "TC src=dyn|cached fill=half|full|- level=<name> soff=<o> n=<bytes> doff=<o> rounds=<r> med_us=<t> bad=<k> guard=<k> pattern=<k>"
//   "TR cases=<c> bad=<k> guard=<k> pattern=<k>"
// Exit 0 when all three are 0, 1 otherwise, 3 when the device or the buffer cannot be made.
// ---------------------------------------------------------------------------------------------------------------------
static int TailReadBench(int rounds)
{
	const int best = TailReadLevel();
	ID3D11Device* dev = nullptr;
	ID3D11DeviceContext* imm = nullptr;
	D3D_FEATURE_LEVEL fl;
	IDXGIAdapter1* pick = nullptr;   // --tr-adapter N: DXGI's adapter N (the laptop's P3000 is not the default adapter)
	if (O.trAdapter >= 0)
	{
		IDXGIFactory1* fac = nullptr;
		if (FAILED(CreateDXGIFactory1(__uuidof(IDXGIFactory1), (void**)&fac)) || FAILED(fac->EnumAdapters1((UINT)O.trAdapter, &pick)))
		{ SafeRelease(fac); Log("TR adapter %d not found", O.trAdapter); return 3; }
		SafeRelease(fac);
	}
	HRESULT hr = D3D11CreateDevice(pick, pick ? D3D_DRIVER_TYPE_UNKNOWN : D3D_DRIVER_TYPE_HARDWARE, nullptr, 0, nullptr, 0, D3D11_SDK_VERSION, &dev, &fl, &imm);
	SafeRelease(pick);
	if (FAILED(hr)) { Log("TR D3D11CreateDevice failed 0x%08lX", hr); return 3; }
	DXGI_ADAPTER_DESC ad = {};
	IDXGIDevice* xd = nullptr;
	IDXGIAdapter* xa = nullptr;
	if (SUCCEEDED(dev->QueryInterface(__uuidof(IDXGIDevice), (void**)&xd)) && SUCCEEDED(xd->GetAdapter(&xa))) xa->GetDesc(&ad);
	SafeRelease(xa);
	SafeRelease(xd);
	char name[128] = "";
	WideCharToMultiByte(CP_UTF8, 0, ad.Description, -1, name, (int)sizeof(name), nullptr, nullptr);
	for (char* c = name; *c; ++c) if (*c == ' ') *c = '_';
	Log("TR cpu=%s adapter=%s vendor=0x%04X", kTailReadNames[best], name, ad.VendorId);
	const UINT kBuf = 256u * 1024u, kHalf = kBuf / 2, kGuard = 64u;
	D3D11_BUFFER_DESC bd = {};
	bd.ByteWidth = kBuf; bd.Usage = D3D11_USAGE_DYNAMIC; bd.BindFlags = D3D11_BIND_VERTEX_BUFFER; bd.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
	ID3D11Buffer* b = nullptr;
	if (FAILED(dev->CreateBuffer(&bd, nullptr, &b))) { Log("TR CreateBuffer failed"); SafeRelease(imm); SafeRelease(dev); return 3; }
	std::vector<uint8_t> src(kBuf), cached(kBuf), ref(kBuf), dst(kBuf + 2 * kGuard + 16);
	for (UINT i = 0; i < kBuf; ++i) { src[i] = (uint8_t)(i * 131u + 7u); cached[i] = (uint8_t)((i * 29u + 3u) ^ (i >> 12)); }
	struct Case { uint32_t soff, n, doff; int rounds; };
	std::vector<Case> cases;
	const uint32_t tails[] = { 4096, 16384, 40960, 86016, 131072 };   // the bench's (0754's moving / rest tail: 41 / 86 KB)
	for (uint32_t n : tails) for (uint32_t d : { 0u, 8u }) cases.push_back({ 0u, n, d, rounds });
	const uint32_t soffs[] = { 0, 4, 16, 20, 36, 4084 };
	const uint32_t lens[] = { 1, 15, 16, 17, 31, 33, 63, 64, 65, 255, 257, 4084, 4196, 86116 };
	for (uint32_t so : soffs) for (uint32_t n : lens) for (uint32_t d : { 0u, 1u, 8u }) cases.push_back({ so, n, d, 1 });
	unsigned nCases = 0, allBad = 0, allGuard = 0, allPat = 0;
	for (int kind = 0; kind < 3; ++kind)   // 0 dyn/half, 1 dyn/full, 2 cached
	{
		for (int level = TAILREAD_COPY; level <= best; ++level)
		{
			for (const Case& c : cases)
			{
				std::vector<double> t;
				unsigned bad = 0, guard = 0, pat = 0;
				for (int i = 0; i < c.rounds; ++i)
				{
					const uint8_t* s = nullptr;
					bool mapped = false;
					if (kind < 2)
					{
						D3D11_MAPPED_SUBRESOURCE mp = {};
						if (FAILED(imm->Map(b, 0, D3D11_MAP_WRITE_DISCARD, 0, &mp))) { Log("TR Map failed"); SafeRelease(b); SafeRelease(imm); SafeRelease(dev); return 3; }
						mapped = true;
						uint8_t* p = (uint8_t*)mp.pData;
						memcpy(p, src.data(), kind == 1 ? kBuf : kHalf);
						s = p + kHalf + c.soff;
					}
					else s = cached.data() + kHalf + c.soff;
					memset(dst.data(), 0xCD, dst.size());
					uint8_t* const d = dst.data() + kGuard + c.doff;
					const bool refFirst = (i & 1) != 0;
					if (refFirst) memcpy(ref.data(), s, c.n);
					const int64_t t0 = Qpc();
					TailRead(level, d, s, c.n);
					const int64_t t1 = Qpc();
					if (!refFirst) memcpy(ref.data(), s, c.n);
					if (memcmp(d, ref.data(), c.n)) ++bad;
					for (size_t k = 0; k < dst.size(); ++k)
						if ((k < kGuard + c.doff || k >= kGuard + c.doff + c.n) && dst[k] != 0xCD) { ++guard; break; }
					if (kind == 1 && memcmp(ref.data(), src.data() + kHalf + c.soff, c.n)) ++pat;
					if (kind == 2 && memcmp(ref.data(), cached.data() + kHalf + c.soff, c.n)) ++pat;
					if (mapped) imm->Unmap(b, 0);
					if ((i & 15) == 15) imm->Flush();
					t.push_back((double)(t1 - t0) * 1e6 / (double)g_freq.QuadPart);
				}
				std::sort(t.begin(), t.end());
				Log("TC src=%s fill=%s level=%s soff=%u n=%u doff=%u rounds=%d med_us=%.2f bad=%u guard=%u pattern=%u", kind < 2 ? "dyn" : "cached",
				    kind == 0 ? "half" : kind == 1 ? "full" : "-", kTailReadNames[level], c.soff, c.n, c.doff, c.rounds, t[t.size() / 2], bad, guard, pat);
				++nCases; allBad += bad; allGuard += guard; allPat += pat;
			}
			imm->Flush();
		}
	}
	Log("TR cases=%u bad=%u guard=%u pattern=%u", nCases, allBad, allGuard, allPat);
	SafeRelease(b); SafeRelease(imm); SafeRelease(dev);
	return allBad || allGuard || allPat ? 1 : 0;
}

// ---------------------------------------------------------------------------------------------------------------------
// Ticket 0878: --directread ROUNDS. The composite's read of a DIRECT map at Unmap (unit_filter.cpp OnUnmap: the bytes the
// EXE wrote into the driver's pointer itself, read with tail_read.h's TailRead at g_directLevel) over the direct path's
// kinds, each written whole by the host in the map, then [0, n) read at every level this CPU has into a guarded
// destination at offset doff (0 and 8), compared with memcpy's of the same map (bad, read before or after alternately),
// with the host's bytes (pattern) and for writes outside the destination (guard):
//   cb      a DYNAMIC constant buffer of n bytes, WRITE_DISCARD (the EXE's ~880-4,050 maps a present: 256-352 B in the
//           stand-in, about 250-370 B live)
//   vbno    a 256 KB DYNAMIC vertex buffer, WRITE_NO_OVERWRITE, [0, n) written
//   vbdisc  the same buffer, WRITE_DISCARD, [0, n) written (model_map_cache=0: every map direct)
// The time of one read (TSC, calibrated against QPC) per round: median and mean in ns. VirtualQuery's protection of each
// kind's pointer (the composite's map_direct_wc test: PAGE_WRITECOMBINE 0x400 / PAGE_NOCACHE 0x200) is logged once. Lines:
//   "DR cpu=<best> adapter=<name> vendor=0x<id> tsc_mhz=<f>"
//   "DK kind=<k> n=<bytes> protect=0x<p> wc=<0|1> region_kb=<VirtualQuery's RegionSize> vq_ns=<one VirtualQuery's time>"
//   "DC kind=<k> n=<bytes> level=<name> doff=<o> rounds=<r> med_ns=<t> mean_ns=<t> bad=<k> guard=<k> pattern=<k>"
//   "DR cases=<c> bad=<k> guard=<k> pattern=<k>"
// Exit 0 when all three are 0, 1 otherwise, 3 when the device or a buffer cannot be made.
// ---------------------------------------------------------------------------------------------------------------------
static int DirectReadBench(int rounds)
{
	const int best = TailReadLevel();
	ID3D11Device* dev = nullptr;
	ID3D11DeviceContext* imm = nullptr;
	D3D_FEATURE_LEVEL fl;
	IDXGIAdapter1* pick = nullptr;
	if (O.trAdapter >= 0)
	{
		IDXGIFactory1* fac = nullptr;
		if (FAILED(CreateDXGIFactory1(__uuidof(IDXGIFactory1), (void**)&fac)) || FAILED(fac->EnumAdapters1((UINT)O.trAdapter, &pick)))
		{ SafeRelease(fac); Log("DR adapter %d not found", O.trAdapter); return 3; }
		SafeRelease(fac);
	}
	HRESULT hr = D3D11CreateDevice(pick, pick ? D3D_DRIVER_TYPE_UNKNOWN : D3D_DRIVER_TYPE_HARDWARE, nullptr, 0, nullptr, 0, D3D11_SDK_VERSION, &dev, &fl, &imm);
	SafeRelease(pick);
	if (FAILED(hr)) { Log("DR D3D11CreateDevice failed 0x%08lX", hr); return 3; }
	DXGI_ADAPTER_DESC ad = {};
	IDXGIDevice* xd = nullptr;
	IDXGIAdapter* xa = nullptr;
	if (SUCCEEDED(dev->QueryInterface(__uuidof(IDXGIDevice), (void**)&xd)) && SUCCEEDED(xd->GetAdapter(&xa))) xa->GetDesc(&ad);
	SafeRelease(xa);
	SafeRelease(xd);
	char name[128] = "";
	WideCharToMultiByte(CP_UTF8, 0, ad.Description, -1, name, (int)sizeof(name), nullptr, nullptr);
	for (char* c = name; *c; ++c) if (*c == ' ') *c = '_';
	// the TSC against QPC over about 50 ms
	const int64_t q0 = Qpc();
	const uint64_t c0 = __rdtsc();
	while ((double)(Qpc() - q0) / (double)g_freq.QuadPart < 0.05) {}
	const double tscPerNs = (double)(__rdtsc() - c0) / ((double)(Qpc() - q0) * 1e9 / (double)g_freq.QuadPart);
	Log("DR cpu=%s adapter=%s vendor=0x%04X tsc_mhz=%.0f", kTailReadNames[best], name, ad.VendorId, tscPerNs * 1000.0);
	const UINT kVb = 256u * 1024u, kGuard = 64u;
	struct Kind { const char* name; UINT bind; UINT width; D3D11_MAP map; std::vector<uint32_t> ns; };
	Kind kinds[3] = {
		{ "cb", D3D11_BIND_CONSTANT_BUFFER, 0, D3D11_MAP_WRITE_DISCARD, { 256, 352, 4096, 65536 } },
		{ "vbno", D3D11_BIND_VERTEX_BUFFER, kVb, D3D11_MAP_WRITE_NO_OVERWRITE, { 256, 4096, 65536, 262144 } },
		{ "vbdisc", D3D11_BIND_VERTEX_BUFFER, kVb, D3D11_MAP_WRITE_DISCARD, { 256, 4096, 65536, 262144 } },
	};
	std::vector<uint8_t> src(kVb + 4096), ref(kVb), dst(kVb + 2 * kGuard + 16);
	for (size_t i = 0; i < src.size(); ++i) src[i] = (uint8_t)(i * 151u + 11u);
	unsigned nCases = 0, allBad = 0, allGuard = 0, allPat = 0;
	for (Kind& k : kinds)
	{
		for (uint32_t n : k.ns)
		{
			D3D11_BUFFER_DESC bd = {};
			bd.ByteWidth = k.width ? k.width : n; bd.Usage = D3D11_USAGE_DYNAMIC; bd.BindFlags = k.bind; bd.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
			ID3D11Buffer* b = nullptr;
			if (FAILED(dev->CreateBuffer(&bd, nullptr, &b))) { Log("DR CreateBuffer %s %u failed", k.name, n); SafeRelease(imm); SafeRelease(dev); return 3; }
			bool told = false;
			for (int level = TAILREAD_COPY; level <= best; ++level)
			{
				for (uint32_t doff : { 0u, 8u })
				{
					std::vector<double> t;
					unsigned bad = 0, guard = 0, pat = 0;
					for (int i = 0; i < rounds; ++i)
					{
						D3D11_MAPPED_SUBRESOURCE mp = {};
						if (FAILED(imm->Map(b, 0, k.map, 0, &mp))) { Log("DR Map %s failed", k.name); SafeRelease(b); SafeRelease(imm); SafeRelease(dev); return 3; }
						uint8_t* p = (uint8_t*)mp.pData;
						const uint8_t* want = src.data() + (i * 64) % 4096;   // other bytes each round
						memcpy(p, want, n);
						if (!told)
						{
							MEMORY_BASIC_INFORMATION mi = {};
							const uint64_t v0 = __rdtsc();
							for (int q = 0; q < 64; ++q) VirtualQuery(p, &mi, sizeof(mi));   // the composite's cost per new region
							const double vqNs = (double)(__rdtsc() - v0) / tscPerNs / 64.0;
							Log("DK kind=%s n=%u protect=0x%lX wc=%d region_kb=%u vq_ns=%.0f", k.name, n, mi.Protect,
							    (mi.Protect & (PAGE_WRITECOMBINE | PAGE_NOCACHE)) ? 1 : 0, (unsigned)(mi.RegionSize / 1024), vqNs);
							told = true;
						}
						memset(dst.data(), 0xCD, dst.size());
						uint8_t* const d = dst.data() + kGuard + doff;
						const bool refFirst = (i & 1) != 0;
						if (refFirst) memcpy(ref.data(), p, n);
						_mm_lfence();
						const uint64_t t0 = __rdtsc();
						TailRead(level, d, p, n);
						_mm_lfence();
						const uint64_t t1 = __rdtsc();
						if (!refFirst) memcpy(ref.data(), p, n);
						if (memcmp(d, ref.data(), n)) ++bad;
						for (size_t q = 0; q < dst.size(); ++q)
							if ((q < kGuard + doff || q >= kGuard + doff + n) && dst[q] != 0xCD) { ++guard; break; }
						if (memcmp(ref.data(), want, n)) ++pat;
						imm->Unmap(b, 0);
						if ((i & 15) == 15) imm->Flush();
						t.push_back((double)(t1 - t0) / tscPerNs);
					}
					std::sort(t.begin(), t.end());
					double sum = 0;
					for (double x : t) sum += x;
					Log("DC kind=%s n=%u level=%s doff=%u rounds=%d med_ns=%.0f mean_ns=%.0f bad=%u guard=%u pattern=%u", k.name, n, kTailReadNames[level], doff,
					    rounds, t[t.size() / 2], sum / (double)t.size(), bad, guard, pat);
					++nCases; allBad += bad; allGuard += guard; allPat += pat;
				}
				imm->Flush();
			}
			SafeRelease(b);
		}
	}
	Log("DR cases=%u bad=%u guard=%u pattern=%u", nCases, allBad, allGuard, allPat);
	SafeRelease(imm); SafeRelease(dev);
	return allBad || allGuard || allPat ? 1 : 0;
}

int WINAPI wWinMain(HINSTANCE, HINSTANCE, LPWSTR, int)
{
	QueryPerformanceFrequency(&g_freq);
	int argc = 0;
	wchar_t** argv = CommandLineToArgvW(GetCommandLineW(), &argc);
	for (int i = 1; i < argc; ++i)
	{
		const wchar_t* a = argv[i];
		const wchar_t* v = i + 1 < argc ? argv[i + 1] : L"";
		auto pick = [&](const wchar_t* const* names, int n) { for (int k = 0; k < n; ++k) if (!_wcsicmp(v, names[k])) return k; return -1; };
		if (!wcscmp(a, L"--dll")) { wcsncpy_s(O.dll, v, _TRUNCATE); ++i; }
		else if (!wcscmp(a, L"--log")) { wcsncpy_s(O.log, v, _TRUNCATE); ++i; }
		else if (!wcscmp(a, L"--section")) { wcsncpy_s(O.section, v, _TRUNCATE); ++i; }
		else if (!wcscmp(a, L"--dump")) { wcsncpy_s(O.dump, v, _TRUNCATE); ++i; }
		else if (!wcscmp(a, L"--frames")) { O.frames = _wtoi(v); ++i; }
		else if (!wcscmp(a, L"--hold-ms")) { O.holdMs = _wtoi(v); ++i; }
		else if (!wcscmp(a, L"--stale-until")) { O.staleUntil = _wtoi(v); ++i; }
		else if (!wcscmp(a, L"--fake-exe")) O.fakeExe = true;
		else if (!wcscmp(a, L"--wait-hooks")) { if (!_wcsicmp(v, L"present")) O.waitPresentOnly = true; else if (_wcsicmp(v, L"all")) return 2; ++i; }
		else if (!wcscmp(a, L"--server")) { O.server = pick(kSrvNames, SRV_COUNT); ++i; if (O.server < 0) return 2; }
		else if (!wcscmp(a, L"--ring")) { O.ring = pick(kRingNames, RING_COUNT); ++i; if (O.ring < 0) return 2; }
		else if (!wcscmp(a, L"--fake-bad")) { O.bad = pick(kBadNames, BAD_COUNT); ++i; if (O.bad < 0) return 2; }
		else if (!wcscmp(a, L"--models")) O.models = true;
		else if (!wcscmp(a, L"--fork")) O.fork = true;   // ticket 4788
		else if (!wcscmp(a, L"--mset")) { O.mset = pick(kMsetNames, MSET_COUNT); ++i; if (O.mset < 0) return 2; }
		else if (!wcscmp(a, L"--want")) { O.want = (uint32_t)wcstoul(v, nullptr, 0); ++i; }
		else if (!wcscmp(a, L"--defer-early")) O.deferEarly = true;
		else if (!wcscmp(a, L"--minst")) { O.minst = _wtoi(v); ++i; if (O.minst < 1 || O.minst > 8192) return 2; }
		else if (!wcscmp(a, L"--set-at")) { O.setAt = _wtoi(v); ++i; }
		else if (!wcscmp(a, L"--early")) O.early = true;
		else if (!wcscmp(a, L"--write-at")) { O.writeAt = _wtoi(v); ++i; }
		else if (!wcscmp(a, L"--stall"))   // ticket 5728
		{
			O.stallAt = _wtoi(v); ++i;
			const wchar_t* c = wcschr(v, L':');
			if (!c || (wcscmp(c, L":before") && wcscmp(c, L":after"))) return 2;
			O.stallAfter = !wcscmp(c, L":after");
		}
		else if (!wcscmp(a, L"--stall-ms")) { O.stallMs = _wtoi(v); ++i; if (O.stallMs < 100 || O.stallMs > 60000) return 2; }   // ticket 5889
		else if (!wcscmp(a, L"--stall-beat")) O.stallBeat = true;
		else if (!wcscmp(a, L"--stall-draw")) O.stallDraw = true;
		else if (!wcscmp(a, L"--stall-other-chain")) O.stallOther = true;
		else if (!wcscmp(a, L"--stall-ini")) { wcsncpy_s(O.stallIni, v, _TRUNCATE); ++i; if (!wcschr(O.stallIni, L'=')) return 2; }
		else if (!wcscmp(a, L"--cpu")) O.cpu = true;
		else if (!wcscmp(a, L"--cpu-set")) { O.cpuSet = pick(kCpuSetNames, CS_COUNT); ++i; if (O.cpuSet < 0) return 2; }
		else if (!wcscmp(a, L"--cpu-stop")) { O.cpuStop = _wtoi(v); ++i; if (O.cpuStop < 0) return 2; }
		else if (!wcscmp(a, L"--cpu-frag")) { O.cpuFrag = true; g_cVbN[0] = 112u; }
		else if (!wcscmp(a, L"--cpu-late")) { O.cpuLate = _wtoi(v); ++i; if (O.cpuLate < 0) return 2; }
		else if (!wcscmp(a, L"--map-mode")) { O.mapMode = pick(kMapModeNames, MM_COUNT); ++i; if (O.mapMode < 0) return 2; }
		else if (!wcscmp(a, L"--map-pad")) { O.mapPad = _wtoi(v); ++i; if (O.mapPad < 0 || O.mapPad > (1 << 22) || (O.mapPad & 15)) return 2; }
		else if (!wcscmp(a, L"--map-def")) O.mapDef = true;
		else if (!wcscmp(a, L"--map-def-one"))   // ticket 5234
		{
			if (!v) return 2;
			O.mapDefOne = !wcscmp(v, L"ids") ? 1 : !wcscmp(v, L"pal") ? 2 : -1;
			++i;
			if (O.mapDefOne < 0) return 2;
		}
		else if (!wcscmp(a, L"--race")) { O.race = _wtoi(v); ++i; if (O.race < 1 || O.race > 100000) return 2; }   // ticket 5221
		else if (!wcscmp(a, L"--bb-worker")) { O.bbWorker = _wtoi(v); ++i; if (O.bbWorker < 1 || O.bbWorker > 100000) return 2; }   // ticket 5246
		else if (!wcscmp(a, L"--map-check")) O.mapCheck = true;
		else if (!wcscmp(a, L"--server-draw")) O.serverDraw = true;   // ticket 5776
		else if (!wcscmp(a, L"--server-lag")) { O.lags.push_back(_wtoi(v)); ++i; }   // ticket 5774
		else if (!wcscmp(a, L"--map-at")) { O.mapAt.push_back(_wtoi(v)); ++i; }   // ticket 5987
		else if (!wcscmp(a, L"--hide") || !wcscmp(a, L"--set-keys"))   // ticket 5774
		{
			WordAt w = {};
			wchar_t* e = nullptr;
			w.frame = (int)wcstol(v, &e, 10);
			if (!e || *e != L':') return 2;
			w.word = (uint32_t)wcstoul(e + 1, nullptr, 0);
			(a[2] == L'h' ? O.hides : O.setKeys).push_back(w);
			++i;
		}
		else if (!wcscmp(a, L"--inst-lead"))   // ticket 5776
		{
			WordAt w = {}; const wchar_t* c = wcschr(v, L':'); ++i;
			w.frame = _wtoi(v); w.word = c ? (uint32_t)_wtoi(c + 1) : 1u;
			if (w.word % 64 || w.word > (1u << 22)) return 2;
			O.leads.push_back(w);
		}
		else if (!wcscmp(a, L"--tailread")) { O.tailRead = _wtoi(v); ++i; if (O.tailRead < 1 || O.tailRead > 100000) return 2; }
		else if (!wcscmp(a, L"--directread")) { O.directRead = _wtoi(v); ++i; if (O.directRead < 1 || O.directRead > 100000) return 2; }
		else if (!wcscmp(a, L"--tr-adapter")) { O.trAdapter = _wtoi(v); ++i; if (O.trAdapter < 0 || O.trAdapter > 15) return 2; }
		else if (!wcscmp(a, L"--cpu-over")) { O.cpuOver = _wtoi(v); ++i; if (O.cpuOver < 0 || O.cpuOver > 300) return 2; }
		else if (!wcscmp(a, L"--cpu-pad")) { O.cpuPad = _wtoi(v); ++i; if (O.cpuPad < 0 || O.cpuPad > 4096 - 36) return 2; g_cVbN[1] = 60u + (UINT)O.cpuPad; }
		else if (!wcscmp(a, L"--word"))
		{
			WordAt w = {};
			wchar_t* e = nullptr;
			w.frame = (int)wcstol(v, &e, 10);
			if (!e || *e != L':') return 2;
			w.word = (uint32_t)wcstoul(e + 1, &e, 0);
			w.mid = e && !_wcsicmp(e, L":mid");
			O.words.push_back(w);
			++i;
		}
		else return 2;
	}
	if (O.log[0]) _wfopen_s(&g_log, O.log, L"w");
	if (O.tailRead)   // ticket 0758
	{
		const int trc = TailReadBench(O.tailRead);
		Log("exit %d", trc);
		if (g_log) fclose(g_log);
		return trc;
	}
	if (O.directRead)   // ticket 0878
	{
		const int drc = DirectReadBench(O.directRead);
		Log("exit %d", drc);
		if (g_log) fclose(g_log);
		return drc;
	}
	if (!O.dump[0] && (!O.dll[0] || (O.server != SRV_NONE && !O.section[0]))) { Log("--dll and --section are needed"); return 2; }
	int rc = Run();
	Log("exit %d", rc);
	if (g_log) fclose(g_log);
	return rc;
}
