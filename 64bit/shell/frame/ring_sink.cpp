// ring_sink.cpp - the ring sink (issue 3302, epic 3300): producer side of shell/common/vp_frame.h, x64.
// A ring of shared textures (colour B8G8R8A8_UNORM + depth R32_FLOAT per slot, NT handles by name, no keyed mutex),
// the slot rule (Dekker handshake with the composite's slot claim), and either a shared fence (VPSYNC_FENCE: Signal +
// Flush, READY at submit) or CPU sync (VPSYNC_CPU: READY after the GPU finished). Never blocks except the CPU mode's
// GPU wait in end(), which is bounded (2 s, then Error; a frame the composite waits for under lockstep: its deadline,
// ticket 5167; both in the render thread's running time, a standstill counting 1 s, ticket 5927).
//
// Atomicity: the x64 side's aligned 64-bit loads and stores are single accesses. The x86 consumer uses interlocked
// 64-bit operations for the fields it writes outside a seqlock (ring_source.cpp).
#include "ring_sink.h"
#include <d3d11_4.h>
#include <dxgi1_2.h>
#include <d3dcompiler.h>
#include "../../ipc/src/run_clock.h"   // ticket 5927: the CPU-sync wait's limit counts running time (ticket 5789's rule)
#pragma comment(lib, "d3dcompiler.lib")

namespace vpframe {

using ring::Qpc;
using ring::SafeRelease;

static const uint32_t kMaxDim = 16384;
static const uint32_t kDepthNdcZ = 1;          // shell_shared.h VPDEPTH_NDC_Z
static const double kCpuWaitLimitMs = 2000.0;  // CPU mode: a GPU that does not finish a frame in 2 s is an error (under
                                               // lockstep: by the camera's deadline, if later; ticket 5167)

// Ticket 0809: the resolve of a multisampled world into the slot. One full-screen triangle, two targets: the colour is
// the plain mean of the samples (rgb = mean(c.rgb), a = mean(a)) and the depth the nearest sample (NDC z, smaller =
// nearer, 1.0 = nothing drawn), so the EXE's later draws lose to a server edge that covers any part of the pixel.
// Ticket 5153 (fork #37, 2026-12-02): was rgb = sum(c * a) / sum(a) (0 where sum(a) = 0), right only for a composite that
// draws the slot with straight alpha. The shipped composite draws it opaque (shell_composite.ini blend=opaque), where the
// stock equivalent of drawing each sample on its own is the plain mean, as the EXE's own resolve does. A colour with
// alpha 0 is real world content: the polar ice's underwater skirt (IceShader returns alpha 0 below the water and its
// blend copies the source alpha, research polar-ice.md 14) came out black at MSAA > 1.
static const char kResolveHlsl[] =
	"Texture2DMS<float4> C : register(t0);\n"
	"Texture2DMS<float> D : register(t1);\n"
	"float4 VS(uint id : SV_VertexID) : SV_Position { float2 uv = float2((id << 1) & 2, id & 2); return float4(uv * float2(2, -2) + float2(-1, 1), 0, 1); }\n"
	"struct O { float4 c : SV_Target0; float d : SV_Target1; };\n"
	"O PS(float4 p : SV_Position) {\n"
	"  int2 xy = int2(p.xy); uint w, h, n; C.GetDimensions(w, h, n);\n"
	"  float4 s = 0; float d = 1;\n"
	"  [loop] for (uint i = 0; i < n; ++i) { s += C.Load(xy, i); d = min(d, D.Load(xy, i)); }\n"
	"  O o; o.c = s / n; o.d = d; return o; }\n";

RingSink::RingSink() {}
RingSink::~RingSink() { release(); }

static inline void SeqBegin(volatile uint32_t* seq) { *seq = *seq | 1u; MemoryBarrier(); }
static inline void SeqEnd(volatile uint32_t* seq) { MemoryBarrier(); *seq = *seq + 1u; }

// Ticket 5167: the publish block's deadlineQpc when the composite waits for frame `frameId` under lockstep (lockstep = 1 and
// the block's frame is this one), read under the block's seqlock; 0 otherwise (or while the block is being written).
// Ticket 5931: the composite may move deadlineQpc for the same frame with one 64-bit store and seq unchanged: one 64-bit read,
// so that a 32-bit build (the compile check, the tests) cannot see half of it either.
static int64_t LockstepDeadline(void* sec, int64_t frameId)
{
	VPFramePublish* pub = VPFRAME_PUBLISH(sec);
	for (int tries = 0; tries < 8; ++tries)
	{
		const uint32_t s0 = pub->seq;
		MemoryBarrier();
		if (!s0 || (s0 & 1u)) { YieldProcessor(); continue; }
		const int64_t id = pub->frameId, dl = InterlockedCompareExchange64((volatile LONGLONG*)&pub->deadlineQpc, 0, 0);
		const uint32_t ls = pub->lockstep;
		MemoryBarrier();
		if (pub->seq != s0) continue;
		return ls == 1 && id == frameId ? dl : 0;
	}
	return 0;
}

// Ticket 5927: the CPU-sync GPU wait of end() (tickets 5167, 5235), apart from the device so that a stand-in GPU and a
// stand-in clock drive it (shell/frame/tests/test_cpu_wait_clock.cpp compiles this file in). look(): the GPU's answer
// (S_OK done, S_FALSE not yet, a failure); removed(): the device's removed reason (S_OK while it works); now(): QPC.
// failAtOnce: the TEST switch testCpuWait with ms = 0 (the wait reports its timeout at its first look).
// The limit: kCpuWaitLimitMs, or up to the frame's lockstep deadline when that is later (5167); the device's removed reason
// every 100 ms of wall time (5235).
// Ticket 5927: the limit counts the render thread's running time, not wall time (ipc/src/run_clock.h, ticket 5789's rule:
// one step of the loop counts at most 1 s). A standstill inside the wait (a system sleep, a suspended process, a paused VM)
// gave the frame up at the first look after it when the GPU had not finished, and the deadline was then past for every
// redraw of that camera: a GPU slower than 2 s a frame (VMware SVGA 3D, K55) then never published it, and the composite's
// exact wait, which does not count the standstill (ticket 0997), ended the game after lockstep_hung_ms of its running time
// (research/05-graphics-composition/route-s-outer-bound.md 10.6). A GPU that never finishes is still given up: after the
// limit in running time, at the latest after limit / 1 s steps of any length.
enum { kCpuWaitDone = 0, kCpuWaitRemoved = 1, kCpuWaitFailed = 2 };
static const uint32_t kCpuWaitStandstillLines = 3;   // standstill lines per wait (the done or failed line counts them all)
struct CpuWaitResult
{
	int end = kCpuWaitDone;
	HRESULT hr = S_OK;          // the last look's answer
	HRESULT removed = S_OK;     // kCpuWaitRemoved: the device's removed reason
	int64_t wallTicks = 0;      // from f0 to the end
	uint64_t countedTicks = 0;  // of them counted against the limit
	uint64_t limitTicks = 0;    // the limit
	uint32_t standstills = 0;   // steps not counted whole
	bool pastNoted = false;     // the wait ran past 2 s inside the lockstep deadline
};

template <class Look, class Removed, class Now>
static CpuWaitResult CpuWait(Look look, Removed removed, Now now_, int64_t f0, int64_t fq, int64_t deadline, int64_t frameId,
	bool failAtOnce, const ring::Logger& log)
{
	CpuWaitResult out;
	const uint64_t limit2s = (uint64_t)(kCpuWaitLimitMs * (double)fq / 1000.0);
	const uint64_t toDeadline = deadline > f0 ? (uint64_t)(deadline - f0) : 0;
	out.limitTicks = toDeadline > limit2s ? toDeadline : limit2s;
	vpipc::RunClock clock;   // ticket 5927
	clock.begin((uint64_t)f0);
	// Ticket 5235 (K60, fork #53): the device's removed reason is read every 100 ms of the spin. DXVK (Proton
	// Experimental) removes a device whose GPU submission runs over 5 s, and no query of it completes again: before this,
	// the spin found that only at the deadline (30 s a frame live, three devices in about 95 s).
	const int64_t removedEvery = fq / 10;
	int64_t nextRemovedCheck = f0 + removedEvery;
	for (unsigned spins = 0;; ++spins)
	{
		HRESULT hr = failAtOnce ? S_FALSE : look();
		const int64_t now = now_();
		const uint64_t notCounted = clock.step((uint64_t)now, (uint64_t)fq);
		out.hr = hr;
		out.wallTicks = now - f0;
		out.countedTicks = clock.counted;
		out.standstills = clock.standstills;
		if (notCounted && clock.standstills <= kCpuWaitStandstillLines)   // ticket 5927
			log("ring sink: GPU wait for frame %lld was not run for %.1f s (a standstill: a system sleep, a suspended process); "
				"1 s of it counted, %.0f ms of running time of its limit %.0f ms (ticket 5927)", (long long)frameId,
				(double)(notCounted + (uint64_t)fq) / fq, (double)clock.counted * 1000.0 / fq, (double)out.limitTicks * 1000.0 / fq);
		if (hr == S_OK)
		{
			if (out.pastNoted)
				log("ring sink: GPU of frame %lld done after %.0f ms (past the 2 s limit, inside the lockstep deadline; ticket 5167)",
					(long long)frameId, (double)(now - f0) * 1000.0 / fq);
			if (clock.standstills)
				log("ring sink: GPU of frame %lld done after %.0f ms, %.0f ms of running time (%u standstill%s not counted; ticket 5927)",
					(long long)frameId, (double)(now - f0) * 1000.0 / fq, (double)clock.counted * 1000.0 / fq, clock.standstills,
					clock.standstills == 1 ? "" : "s");
			return out;
		}
		if (!out.pastNoted && clock.counted > limit2s && out.limitTicks > limit2s)
		{
			out.pastNoted = true;
			log("ring sink: GPU wait for frame %lld passed 2 s; the composite waits for it under lockstep: waiting up to its "
				"deadline, %.1f s more (ticket 5167)", (long long)frameId, (double)(out.limitTicks - clock.counted) / fq);
		}
		if (now >= nextRemovedCheck)   // ticket 5235
		{
			nextRemovedCheck = now + removedEvery;
			const HRESULT rr = removed();
			if (rr != S_OK)
			{
				log("ring sink: GPU wait for frame %lld failed (0x%08lX) after %.0f ms: the device is removed (0x%08lX)%s "
					"(ticket 5235)", (long long)frameId, hr, (double)(now - f0) * 1000.0 / fq, (unsigned long)rr,
					ring::UnderWine() ? "; under Wine, DXVK removes a device when one GPU submission runs over 5 s" : "");
				out.end = kCpuWaitRemoved;
				out.removed = rr;
				return out;
			}
		}
		if (failAtOnce || FAILED(hr) || clock.counted > out.limitTicks)
		{
			char ran[128] = "";   // ticket 5927: the running time when a standstill was not counted
			if (clock.standstills)
				_snprintf_s(ran, sizeof(ran), _TRUNCATE, ", %.0f ms of running time (%u standstill%s not counted; ticket 5927)",
					(double)clock.counted * 1000.0 / fq, clock.standstills, clock.standstills == 1 ? "" : "s");
			log("ring sink: GPU wait for frame %lld failed (0x%08lX) after %.0f ms%s", (long long)frameId, hr,
				(double)(now - f0) * 1000.0 / fq, ran);
			out.end = kCpuWaitFailed;
			return out;
		}
		if (spins > 64) SwitchToThread(); else YieldProcessor();
	}
}

bool RingSink::open(ID3D11Device* dev, ID3D11DeviceContext* ctx, const SinkConfig& cfg)
{
	if (m_sec) release();
	if (!dev || !ctx || !cfg.baseName || !*cfg.baseName || wcslen(cfg.baseName) >= _countof(m_base) - 32)
	{
		m_log("ring sink: open refused: no device, context or base name (or the name is too long)");
		return false;
	}
	m_dev = dev; m_ctx = ctx; m_cfg = cfg;
	wcscpy_s(m_base, cfg.baseName);
	m_cfg.baseName = m_base;

	void* sec = ring::MapSection(m_base, m_map);
	if (!sec) { m_log("ring sink: section %ls%ls not mapped (%lu)", m_base, VPFRAME_SECTION_SUFFIX, GetLastError()); return false; }
	VPFrameServer* srv = VPFRAME_SERVER(sec);
	if (srv->magic == VPFRAME_MAGIC && srv->serverPid != GetCurrentProcessId() && srv->state != VPFS_STOPPED)
	{
		// Another server may still be alive on this section: refuse rather than take over its slots.
		HANDLE hp = OpenProcess(SYNCHRONIZE, FALSE, srv->serverPid);
		bool alive = hp && WaitForSingleObject(hp, 0) == WAIT_TIMEOUT;
		if (hp) CloseHandle(hp);
		if (alive)
		{
			m_log("ring sink: section %ls%ls is served by live pid %u: refused", m_base, VPFRAME_SECTION_SUFFIX, srv->serverPid);
			UnmapViewOfFile(sec); CloseHandle(m_map); m_map = nullptr;
			return false;
		}
		m_log("ring sink: taking over the section from dead pid %u (generation %u)", srv->serverPid, VPFRAME_RING(sec)->generation);
	}
	m_sec = sec;
	m_cam = ring::OpenEvent_(m_base, VPFRAME_CAM_EVENT_SUFFIX);
	m_frm = ring::OpenEvent_(m_base, VPFRAME_FRM_EVENT_SUFFIX);
	if (!m_cam || !m_frm) { m_log("ring sink: events not created (%lu)", GetLastError()); release(); return false; }

	// Fence (VPSYNC_FENCE): only when the device answers ID3D11Device5 / ID3D11DeviceContext4 and a shared fence can be made.
	// A new fence per generation (newFence): when a process that opened a shared fence ends, Windows completes that
	// fence to UINT64_MAX [L 2026-11-13, research renderer-in-server-design.md 4.4], so a fence never outlives its consumer.
	// Ticket 0875: the failing step is kept (m_fenceWhy); the LOUD line comes with the first generation that falls back.
	HRESULT qi = dev->QueryInterface(__uuidof(ID3D11Device5), (void**)&m_dev5);
	if (SUCCEEDED(qi)) qi = ctx->QueryInterface(__uuidof(ID3D11DeviceContext4), (void**)&m_ctx4);
	if (SUCCEEDED(qi) && m_testNoCtx4) qi = (HRESULT)m_testNoCtx4;   // test switch (stand-in only)
	if (SUCCEEDED(qi))
	{
		if (!newFence())
			m_log("ring sink: shared fence unavailable: CPU sync only (%s, hr 0x%08lX)", ring::SyncWhyText(m_fenceWhy), (unsigned long)m_fenceCode);
	}
	else
	{
		SafeRelease(m_dev5); SafeRelease(m_ctx4);
		m_fenceWhy = VPSYNCW_SRV_NO_CTX4; m_fenceCode = (uint32_t)qi;
		m_log("ring sink: no ID3D11Device5/ID3D11DeviceContext4 (hr 0x%08lX): CPU sync only", (unsigned long)qi);
	}
	D3D11_QUERY_DESC qd = { D3D11_QUERY_EVENT, 0 };
	if (FAILED(dev->CreateQuery(&qd, &m_doneQuery))) { m_log("ring sink: CreateQuery failed"); release(); return false; }

	// Initialise the server and ring blocks (we are their only writer from now on); magic last.
	srv->magic = 0;
	MemoryBarrier();
	VPFrameRing* rg = VPFRAME_RING(sec);
	if (rg->generation > m_gen) m_gen = rg->generation;   // names stay unique across restarts and reopenings
	srv->version = VPFRAME_VERSION;
	srv->serverPid = GetCurrentProcessId();
	srv->state = VPFS_STARTING;
	srv->failReason = VPFSF_NONE;
	srv->qpcFrequency = ring::QpcFreq();
	srv->heartbeatQpc = Qpc();
	srv->lastDrawnFrameId = 0;
	srv->drawsTotal = srv->camerasSkipped = srv->skippedBusyTotal = srv->drawErrorsTotal = 0;
	SeqBegin(&rg->seq);
	rg->slotCount = 0; rg->width = rg->height = 0; rg->sync = VPSYNC_NONE;
	rg->srvFenceHandleInExe = 0; rg->exePidForHandle = 0;
	rg->adapterLuid = cfg.adapterLuid;
	SeqEnd(&rg->seq);
	rg->latestSlot = -1;
	rg->latestFrameId = 0;
	resetSlotRecords();
	m_haveRing = false;
	m_ackReqSeq = 0;
	m_latestSlot = -1;
	m_begun = -1;
	m_regenFailQpc = 0;
	srv->state = VPFS_READY;
	MemoryBarrier();
	srv->magic = VPFRAME_MAGIC;
	m_log("ring sink: open on %ls (pid %u, fence %s, generation base %u)", m_base, srv->serverPid, m_fence ? "yes" : "no", m_gen);
	return true;
}

uint64_t RingSink::fenceCompleted() const { return m_fence ? m_fence->GetCompletedValue() : 0; }

int RingSink::freeSlots() const
{
	if (!m_sec || !m_haveRing) return 0;
	const VPFramePublish* pub = VPFRAME_PUBLISH(m_sec);
	int n = 0;
	for (uint32_t s = 0; s < m_slotCount; ++s)
		if ((int)s != m_latestSlot && pub->slotInUse[s] <= pub->slotReleased[s]) ++n;
	return n;
}

bool RingSink::newFence()
{
	if (m_fenceShared) { CloseHandle(m_fenceShared); m_fenceShared = nullptr; }
	SafeRelease(m_fence);
	m_fenceValue = 0;
	if (!m_dev5 || !m_ctx4) return false;   // m_fenceWhy stays VPSYNCW_SRV_NO_CTX4 (open)
	// ticket 0875: m_testRefuseFence (stand-in only) answers CreateFence with that HRESULT, as a driver that refuses it
	HRESULT hr = m_testRefuseFence ? (HRESULT)m_testRefuseFence
		: m_dev5->CreateFence(0, D3D11_FENCE_FLAG_SHARED, __uuidof(ID3D11Fence), (void**)&m_fence);
	uint32_t why = VPSYNCW_SRV_CREATE_FENCE;
	if (SUCCEEDED(hr)) { why = VPSYNCW_SRV_SHARED_HANDLE; hr = m_fence->CreateSharedHandle(nullptr, GENERIC_ALL, nullptr, &m_fenceShared); }
	if (FAILED(hr))
	{
		m_fenceWhy = why; m_fenceCode = (uint32_t)hr;
		m_log("ring sink: %s failed 0x%08lX", why == VPSYNCW_SRV_CREATE_FENCE ? "CreateFence(SHARED)" : "CreateSharedHandle", hr);
		SafeRelease(m_fence); m_fenceShared = nullptr;
		return false;
	}
	m_fenceWhy = VPSYNCW_NONE; m_fenceCode = 0;
	return true;
}

void RingSink::setState(uint32_t state, uint32_t failReason)
{
	if (!m_sec) return;
	VPFrameServer* srv = VPFRAME_SERVER(m_sec);
	srv->failReason = failReason;
	MemoryBarrier();
	srv->state = state;
}

void RingSink::resetSlotRecords()
{
	for (uint32_t s = 0; s < VPFRAME_MAX_SLOTS; ++s)
	{
		VPFrameSlot* r = VPFRAME_SLOT(m_sec, s);
		SeqBegin(&r->seq);
		r->state = VPSLOT_EMPTY;
		r->frameId = 0;
		r->fenceValue = 0;
		SeqEnd(&r->seq);
	}
}

void RingSink::releaseTextures()
{
	for (auto& s : m_slots)
	{
		SafeRelease(s.rtv); SafeRelease(s.depthRtv); SafeRelease(s.colour); SafeRelease(s.depth);
		if (s.hColour) { CloseHandle(s.hColour); s.hColour = nullptr; }
		if (s.hDepth) { CloseHandle(s.hDepth); s.hDepth = nullptr; }
	}
	SafeRelease(m_dsv); SafeRelease(m_privDepth);
	SafeRelease(m_msRtv); SafeRelease(m_msColourSrv); SafeRelease(m_msColour);
	SafeRelease(m_msDsv); SafeRelease(m_msDepthSrv); SafeRelease(m_msDepth);
	m_samples = 1;
	m_haveRing = false;
	m_slotCount = 0;
}

// Ticket 0809: the resolve's programs and timer queries (made at the first multisampled generation, kept until release()).
void RingSink::releaseResolve()
{
	SafeRelease(m_rvs); SafeRelease(m_rps);
	for (auto& t : m_rt) { SafeRelease(t.dis); SafeRelease(t.t0); SafeRelease(t.t1); t.pending = false; }
	m_resolveTried = false;
	m_rtNext = 0;
}

bool RingSink::resolveProgram()
{
	if (m_rvs && m_rps) return true;
	if (m_resolveTried) return false;   // failed once on this device: single-sampled from now on (logged then)
	m_resolveTried = true;
	ID3DBlob* b = nullptr; ID3DBlob* e = nullptr;
	HRESULT hr = D3DCompile(kResolveHlsl, sizeof(kResolveHlsl) - 1, "ring_resolve", nullptr, nullptr, "VS", "vs_4_1", 0, 0, &b, &e);
	if (SUCCEEDED(hr)) hr = m_dev->CreateVertexShader(b->GetBufferPointer(), b->GetBufferSize(), nullptr, &m_rvs);
	SafeRelease(b);
	if (SUCCEEDED(hr))
	{
		SafeRelease(e);
		hr = D3DCompile(kResolveHlsl, sizeof(kResolveHlsl) - 1, "ring_resolve", nullptr, nullptr, "PS", "ps_4_1", 0, 0, &b, &e);
		if (SUCCEEDED(hr)) hr = m_dev->CreatePixelShader(b->GetBufferPointer(), b->GetBufferSize(), nullptr, &m_rps);
		SafeRelease(b);
	}
	if (FAILED(hr))
	{
		m_log("LOUD: ring sink: the multisample resolve program was not made (0x%08lX%s%s): the world is drawn single-sampled (ticket 0809)",
			(unsigned long)hr, e ? ": " : "", e ? (const char*)e->GetBufferPointer() : "");
		SafeRelease(e); SafeRelease(m_rvs); SafeRelease(m_rps);
		return false;
	}
	SafeRelease(e);
	D3D11_QUERY_DESC qd = { D3D11_QUERY_TIMESTAMP_DISJOINT, 0 }, qt = { D3D11_QUERY_TIMESTAMP, 0 };
	for (auto& t : m_rt)
		if (FAILED(m_dev->CreateQuery(&qd, &t.dis)) || FAILED(m_dev->CreateQuery(&qt, &t.t0)) || FAILED(m_dev->CreateQuery(&qt, &t.t1)))
		{ SafeRelease(t.dis); SafeRelease(t.t0); SafeRelease(t.t1); }
	return true;
}

uint32_t RingSink::pickSamples(uint32_t want)
{
	uint32_t cap = m_cfg.maxSamples ? m_cfg.maxSamples : 1;
	if (want > cap) want = cap;
	if (want > D3D11_MAX_MULTISAMPLE_SAMPLE_COUNT) want = D3D11_MAX_MULTISAMPLE_SAMPLE_COUNT;
	for (uint32_t n = want; n > 1; --n)
	{
		UINT qc = 0, qd = 0;
		if (SUCCEEDED(m_dev->CheckMultisampleQualityLevels(DXGI_FORMAT_B8G8R8A8_UNORM, n, &qc)) && qc &&
			SUCCEEDED(m_dev->CheckMultisampleQualityLevels(DXGI_FORMAT_D32_FLOAT, n, &qd)) && qd)
			return n;
	}
	return 1;
}

bool RingSink::makeMsTargets(uint32_t w, uint32_t h, uint32_t n)
{
	D3D11_TEXTURE2D_DESC td = {};
	td.Width = w; td.Height = h; td.MipLevels = 1; td.ArraySize = 1; td.SampleDesc.Count = n; td.SampleDesc.Quality = 0;
	td.Usage = D3D11_USAGE_DEFAULT;
	td.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
	td.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;
	HRESULT hr = m_dev->CreateTexture2D(&td, nullptr, &m_msColour);
	if (SUCCEEDED(hr)) hr = m_dev->CreateRenderTargetView(m_msColour, nullptr, &m_msRtv);
	if (SUCCEEDED(hr)) hr = m_dev->CreateShaderResourceView(m_msColour, nullptr, &m_msColourSrv);
	if (SUCCEEDED(hr))
	{
		td.Format = DXGI_FORMAT_R32_TYPELESS;
		td.BindFlags = D3D11_BIND_DEPTH_STENCIL | D3D11_BIND_SHADER_RESOURCE;
		hr = m_dev->CreateTexture2D(&td, nullptr, &m_msDepth);
	}
	if (SUCCEEDED(hr))
	{
		D3D11_DEPTH_STENCIL_VIEW_DESC dv = {};
		dv.Format = DXGI_FORMAT_D32_FLOAT; dv.ViewDimension = D3D11_DSV_DIMENSION_TEXTURE2DMS;
		hr = m_dev->CreateDepthStencilView(m_msDepth, &dv, &m_msDsv);
	}
	if (SUCCEEDED(hr))
	{
		D3D11_SHADER_RESOURCE_VIEW_DESC sv = {};
		sv.Format = DXGI_FORMAT_R32_FLOAT; sv.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2DMS;
		hr = m_dev->CreateShaderResourceView(m_msDepth, &sv, &m_msDepthSrv);
	}
	for (uint32_t s = 0; s < m_slotCount && SUCCEEDED(hr); ++s)
		hr = m_dev->CreateRenderTargetView(m_slots[s].depth, nullptr, &m_slots[s].depthRtv);
	if (FAILED(hr))
	{
		m_log("LOUD: ring sink: %u-sample targets %ux%u not made (0x%08lX): the world is drawn single-sampled (ticket 0809)", n, w, h,
			(unsigned long)hr);
		SafeRelease(m_msRtv); SafeRelease(m_msColourSrv); SafeRelease(m_msColour);
		SafeRelease(m_msDsv); SafeRelease(m_msDepthSrv); SafeRelease(m_msDepth);
		for (auto& s : m_slots) SafeRelease(s.depthRtv);
		return false;
	}
	return true;
}

// Ticket 0809: the multisampled world into slot s (colour and depth in one pass). The pipeline state this touches is
// saved and put back, so the host's next frame starts from what it left (as the single-sampled path's CopyResource).
void RingSink::resolveInto(int s)
{
	ID3D11DeviceContext* c = m_ctx;
	// saved state
	ID3D11RenderTargetView* oRtv[2] = {}; ID3D11DepthStencilView* oDsv = nullptr;
	c->OMGetRenderTargets(2, oRtv, &oDsv);
	ID3D11BlendState* oBlend = nullptr; float oFactor[4] = {}; UINT oMask = 0;
	c->OMGetBlendState(&oBlend, oFactor, &oMask);
	ID3D11DepthStencilState* oDs = nullptr; UINT oRef = 0;
	c->OMGetDepthStencilState(&oDs, &oRef);
	ID3D11RasterizerState* oRs = nullptr; c->RSGetState(&oRs);
	UINT nVp = D3D11_VIEWPORT_AND_SCISSORRECT_OBJECT_COUNT_PER_PIPELINE;
	D3D11_VIEWPORT oVp[D3D11_VIEWPORT_AND_SCISSORRECT_OBJECT_COUNT_PER_PIPELINE];
	c->RSGetViewports(&nVp, oVp);
	ID3D11InputLayout* oIl = nullptr; c->IAGetInputLayout(&oIl);
	D3D11_PRIMITIVE_TOPOLOGY oTopo = D3D11_PRIMITIVE_TOPOLOGY_UNDEFINED; c->IAGetPrimitiveTopology(&oTopo);
	ID3D11VertexShader* oVs = nullptr; c->VSGetShader(&oVs, nullptr, nullptr);
	ID3D11PixelShader* oPs = nullptr; c->PSGetShader(&oPs, nullptr, nullptr);
	ID3D11GeometryShader* oGs = nullptr; c->GSGetShader(&oGs, nullptr, nullptr);
	ID3D11HullShader* oHs = nullptr; c->HSGetShader(&oHs, nullptr, nullptr);
	ID3D11DomainShader* oDsh = nullptr; c->DSGetShader(&oDsh, nullptr, nullptr);
	ID3D11ShaderResourceView* oSrv[2] = {}; c->PSGetShaderResources(0, 2, oSrv);

	ResolveTimer* t = nullptr;
	if (m_rt[m_rtNext].dis && !m_rt[m_rtNext].pending) t = &m_rt[m_rtNext];
	if (t) { c->Begin(t->dis); c->End(t->t0); }

	ID3D11RenderTargetView* rts[2] = { m_slots[s].rtv, m_slots[s].depthRtv };
	c->OMSetRenderTargets(2, rts, nullptr);
	c->OMSetBlendState(nullptr, nullptr, 0xFFFFFFFFu);
	c->OMSetDepthStencilState(nullptr, 0);
	c->RSSetState(nullptr);
	D3D11_VIEWPORT vp = { 0, 0, (float)m_w, (float)m_h, 0, 1 };
	c->RSSetViewports(1, &vp);
	c->IASetInputLayout(nullptr);
	c->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
	c->VSSetShader(m_rvs, nullptr, 0);
	c->PSSetShader(m_rps, nullptr, 0);
	c->GSSetShader(nullptr, nullptr, 0);
	c->HSSetShader(nullptr, nullptr, 0);
	c->DSSetShader(nullptr, nullptr, 0);
	ID3D11ShaderResourceView* srv[2] = { m_msColourSrv, m_msDepthSrv };
	c->PSSetShaderResources(0, 2, srv);
	c->Draw(3, 0);
	ID3D11ShaderResourceView* none[2] = {};
	c->PSSetShaderResources(0, 2, none);
	c->OMSetRenderTargets(0, nullptr, nullptr);

	if (t) { c->End(t->t1); c->End(t->dis); t->pending = true; m_rtNext = (m_rtNext + 1) % 4; }

	// put back
	c->PSSetShaderResources(0, 2, oSrv);
	c->OMSetRenderTargets(2, oRtv, oDsv);
	c->OMSetBlendState(oBlend, oFactor, oMask);
	c->OMSetDepthStencilState(oDs, oRef);
	c->RSSetState(oRs);
	if (nVp) c->RSSetViewports(nVp, oVp);
	c->IASetInputLayout(oIl);
	c->IASetPrimitiveTopology(oTopo);
	c->VSSetShader(oVs, nullptr, 0);
	c->PSSetShader(oPs, nullptr, 0);
	c->GSSetShader(oGs, nullptr, 0);
	c->HSSetShader(oHs, nullptr, 0);
	c->DSSetShader(oDsh, nullptr, 0);
	for (auto* p : oSrv) SafeRelease(p);
	for (auto* p : oRtv) SafeRelease(p);
	SafeRelease(oDsv); SafeRelease(oBlend); SafeRelease(oDs); SafeRelease(oRs); SafeRelease(oIl);
	SafeRelease(oVs); SafeRelease(oPs); SafeRelease(oGs); SafeRelease(oHs); SafeRelease(oDsh);

	// earlier timings that have landed (never waits)
	for (auto& r : m_rt)
	{
		if (!r.pending) continue;
		D3D11_QUERY_DATA_TIMESTAMP_DISJOINT dj = {}; UINT64 a = 0, b = 0;
		if (c->GetData(r.dis, &dj, sizeof(dj), D3D11_ASYNC_GETDATA_DONOTFLUSH) != S_OK) continue;
		const bool ok = c->GetData(r.t0, &a, sizeof(a), D3D11_ASYNC_GETDATA_DONOTFLUSH) == S_OK &&
			c->GetData(r.t1, &b, sizeof(b), D3D11_ASYNC_GETDATA_DONOTFLUSH) == S_OK;
		r.pending = false;
		if (ok && !dj.Disjoint && dj.Frequency && b >= a) { m_rtSumMs += (double)(b - a) * 1000.0 / (double)dj.Frequency; m_rtN++; }
	}
}

double RingSink::takeResolveGpuMs(int64_t* frames)
{
	const double ms = m_rtN ? m_rtSumMs / (double)m_rtN : -1.0;
	if (frames) *frames = m_rtN;
	m_rtSumMs = 0; m_rtN = 0;
	return ms;
}

static bool MakeShared(ID3D11Device* dev, const D3D11_TEXTURE2D_DESC& td, const wchar_t* name, ID3D11Texture2D*& tex, HANDLE& h,
	const ring::Logger& log)
{
	HRESULT hr = dev->CreateTexture2D(&td, nullptr, &tex);
	if (FAILED(hr)) { log("ring sink: CreateTexture2D(%ls) failed 0x%08lX", name, hr); return false; }
	IDXGIResource1* r1 = nullptr;
	hr = tex->QueryInterface(__uuidof(IDXGIResource1), (void**)&r1);
	if (SUCCEEDED(hr)) hr = r1->CreateSharedHandle(nullptr, DXGI_SHARED_RESOURCE_READ | DXGI_SHARED_RESOURCE_WRITE, name, &h);
	SafeRelease(r1);
	if (FAILED(hr)) { log("ring sink: CreateSharedHandle(%ls) failed 0x%08lX", name, hr); h = nullptr; return false; }
	return true;
}

// Ticket 0875: false only when the process is known to have ended (no such pid, or its handle is signalled); a process
// this one may not open counts as alive.
static bool ProcessAlive(uint32_t pid)
{
	HANDLE h = OpenProcess(SYNCHRONIZE, FALSE, pid);
	if (!h) return GetLastError() != ERROR_INVALID_PARAMETER;
	const bool alive = WaitForSingleObject(h, 0) == WAIT_TIMEOUT;
	CloseHandle(h);
	return alive;
}

bool RingSink::regenerate(uint32_t slots, uint32_t w, uint32_t h, uint32_t sync, uint32_t exePid, uint32_t reqSeq, uint32_t reqWhy,
	uint32_t reqCode, uint32_t reqSamples)
{
	VPFrameRing* rg = VPFRAME_RING(m_sec);
	// Answer "no ring" first, so the consumer never pairs the old generation's names with new slot records.
	SeqBegin(&rg->seq);
	rg->slotCount = 0;
	SeqEnd(&rg->seq);
	rg->latestSlot = -1;
	rg->latestFrameId = 0;
	m_latestSlot = -1;
	releaseTextures();
	resetSlotRecords();
	m_ackReqSeq = reqSeq;

	if (w == 0 || h == 0 || w > kMaxDim || h > kMaxDim)
	{
		m_log("ring sink: request %ux%u refused (1..%u)", w, h, kMaxDim);
		return false;
	}
	if (slots < VPFRAME_MIN_SLOTS || slots > VPFRAME_MAX_SLOTS)
	{
		uint32_t c = slots < VPFRAME_MIN_SLOTS ? VPFRAME_MIN_SLOTS : VPFRAME_MAX_SLOTS;
		m_log("ring sink: %u slots requested, clamped to %u", slots, c);
		slots = c;
	}
	uint32_t useSync = (sync == VPSYNC_CPU) ? VPSYNC_CPU : VPSYNC_FENCE;
	uint32_t handleInExe = 0;
	// ticket 0875: why this generation runs CPU sync (VPFrameSyncWhy) and the failing call's code
	uint32_t why = VPSYNCW_NONE, whyCode = 0;
	bool exeGone = false;   // the EXE named by the request has ended: its CPU generation is no fallback (no LOUD line)
	if (useSync == VPSYNC_CPU) { why = reqWhy ? reqWhy : VPSYNCW_CONFIG; whyCode = reqWhy ? reqCode : 0; }
	if (useSync == VPSYNC_FENCE)
	{
		if (!exePid) { useSync = VPSYNC_CPU; why = VPSYNCW_SRV_NO_EXE_PID; }
		else if (!newFence()) { useSync = VPSYNC_CPU; why = m_fenceWhy ? m_fenceWhy : VPSYNCW_SRV_CREATE_FENCE; whyCode = m_fenceCode; }
		else
		{
			HANDLE hp = OpenProcess(PROCESS_DUP_HANDLE, FALSE, exePid);
			HANDLE dup = nullptr;
			if (hp && DuplicateHandle(GetCurrentProcess(), m_fenceShared, hp, &dup, 0, FALSE, DUPLICATE_SAME_ACCESS))
				handleInExe = (uint32_t)(uintptr_t)dup;
			else
			{
				const DWORD err = GetLastError();
				// ticket 0875 [L 2026-11-28 test_lockstep]: when the EXE ends, its fence completes to UINT64_MAX, tick()
				// regenerates for the same request, and the duplicate into the ended (or ending) EXE fails (error 5): that
				// is the game's end, not a driver's refusal
				exeGone = !ProcessAlive(exePid);
				m_log("ring sink: fence handle not duplicated into pid %u (%lu): CPU sync for this generation%s", exePid, err,
					exeGone ? " (that process has ended)" : "");
				useSync = VPSYNC_CPU; why = VPSYNCW_SRV_DUPLICATE; whyCode = err;
			}
			if (hp) CloseHandle(hp);
		}
	}

	uint32_t gen = ++m_gen;
	uint32_t pid = GetCurrentProcessId();
	D3D11_TEXTURE2D_DESC td = {};
	td.Width = w; td.Height = h; td.MipLevels = 1; td.ArraySize = 1; td.SampleDesc.Count = 1;
	td.Usage = D3D11_USAGE_DEFAULT;
	td.MiscFlags = D3D11_RESOURCE_MISC_SHARED_NTHANDLE | D3D11_RESOURCE_MISC_SHARED;
	bool ok = true;
	// ticket 0862: the two extra bind flags below are for DXVK only; on Windows the textures stay as they were
	const bool dxvk = ring::UnderWine();
	// ticket 0809: the world's sample count (the request's, capped by maxSamples and the device); with more than 1 the slot
	// depth is also a render target (the resolve writes it) and the host draws into private multisampled targets
	m_askSamples = reqSamples ? reqSamples : 1;
	uint32_t nSamples = m_askSamples > 1 ? pickSamples(m_askSamples) : 1;
	if (nSamples > 1 && !resolveProgram()) nSamples = 1;
	for (uint32_t s = 0; s < slots && ok; ++s)
	{
		wchar_t n[256];
		td.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
		td.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;
		ok = ring::TexName(n, 256, m_base, pid, gen, s, L'C') && MakeShared(m_dev, td, n, m_slots[s].colour, m_slots[s].hColour, m_log);
		if (ok) ok = SUCCEEDED(m_dev->CreateRenderTargetView(m_slots[s].colour, nullptr, &m_slots[s].rtv));
		td.Format = DXGI_FORMAT_R32_FLOAT;
		// under Wine also a render target: end()'s CopyResource from the D32 depth is a draw in DXVK (Wine, Proton), which
		// needs a colour attachment, and DXVK cannot add that usage to a shared image later (the copy then does nothing)
		td.BindFlags = D3D11_BIND_SHADER_RESOURCE | ((dxvk || nSamples > 1) ? D3D11_BIND_RENDER_TARGET : 0u);
		if (ok) ok = ring::TexName(n, 256, m_base, pid, gen, s, L'D') && MakeShared(m_dev, td, n, m_slots[s].depth, m_slots[s].hDepth, m_log);
	}
	if (ok)
	{
		D3D11_TEXTURE2D_DESC dd = {};
		dd.Width = w; dd.Height = h; dd.MipLevels = 1; dd.ArraySize = 1; dd.SampleDesc.Count = 1;
		// under Wine a shader resource too: the source of that copy, sampled by DXVK's draw (without it DXVK makes the
		// image again)
		dd.Format = DXGI_FORMAT_R32_TYPELESS; dd.Usage = D3D11_USAGE_DEFAULT;
		dd.BindFlags = D3D11_BIND_DEPTH_STENCIL | (dxvk ? D3D11_BIND_SHADER_RESOURCE : 0u);
		ok = SUCCEEDED(m_dev->CreateTexture2D(&dd, nullptr, &m_privDepth));
		D3D11_DEPTH_STENCIL_VIEW_DESC dv = {};
		dv.Format = DXGI_FORMAT_D32_FLOAT; dv.ViewDimension = D3D11_DSV_DIMENSION_TEXTURE2D;
		if (ok) ok = SUCCEEDED(m_dev->CreateDepthStencilView(m_privDepth, &dv, &m_dsv));
		if (!ok) m_log("ring sink: private depth buffer %ux%u not created", w, h);
	}
	if (!ok)
	{
		releaseTextures();
		if (handleInExe)
		{
			// take the duplicated handle back out of the EXE (it was never published)
			HANDLE hp = OpenProcess(PROCESS_DUP_HANDLE, FALSE, exePid);
			if (hp) { DuplicateHandle(hp, (HANDLE)(uintptr_t)handleInExe, nullptr, nullptr, 0, FALSE, DUPLICATE_CLOSE_SOURCE); CloseHandle(hp); }
		}
		if (deviceLost()) m_log("ring sink: device removed while creating generation %u", gen);
		return false;
	}
	m_slotCount = slots; m_w = w; m_h = h; m_sync = useSync;
	m_samples = 1;
	if (nSamples > 1 && makeMsTargets(w, h, nSamples)) m_samples = nSamples;   // else single-sampled (LOUD line logged)
	SeqBegin(&rg->seq);
	rg->generation = gen;
	rg->slotCount = slots;
	rg->width = w; rg->height = h;
	rg->colourFormat = DXGI_FORMAT_B8G8R8A8_UNORM;
	rg->depthFormat = DXGI_FORMAT_R32_FLOAT;
	rg->depthEncoding = kDepthNdcZ;
	rg->sync = useSync;
	rg->ackReqSeq = reqSeq;
	rg->adapterLuid = m_cfg.adapterLuid;
	rg->srvFenceHandleInExe = handleInExe;
	rg->exePidForHandle = handleInExe ? exePid : 0;
	rg->syncWhy = useSync == VPSYNC_CPU ? why : VPSYNCW_NONE;   // ticket 0875
	rg->syncWhyCode = useSync == VPSYNC_CPU ? whyCode : 0;
	rg->drawSamples = m_samples;   // ticket 0809
	// the textures' NT handles in this process, kept open until releaseTextures(): the composite duplicates them from here
	for (uint32_t s = 0; s < VPFRAME_MAX_SLOTS; ++s)
	{
		rg->slotHandle[s][0] = s < slots ? (uint32_t)(uintptr_t)m_slots[s].hColour : 0;
		rg->slotHandle[s][1] = s < slots ? (uint32_t)(uintptr_t)m_slots[s].hDepth : 0;
	}
	SeqEnd(&rg->seq);
	m_haveRing = true;
	if (useSync == VPSYNC_FENCE) { why = VPSYNCW_NONE; whyCode = 0; }
	m_why = why; m_whyCode = whyCode;
	const bool fallback = ring::SyncWhyIsFallback(why) && !exeGone;
	char because[200] = "";
	if (fallback) _snprintf_s(because, _TRUNCATE, " (%s, %s 0x%08lX)", ring::SyncWhyText(why), ring::SyncWhyCodeName(why), (unsigned long)whyCode);
	else if (why) _snprintf_s(because, _TRUNCATE, " (%s)", ring::SyncWhyText(why));
	m_log("ring sink: generation %u: %u slots %ux%u sync %s%s (fence handle 0x%x in pid %u), answers request %u", gen, slots, w, h,
		useSync == VPSYNC_FENCE ? "fence" : "cpu", because, handleInExe, handleInExe ? exePid : 0, reqSeq);
	// ticket 0809: the world's sample count, when the request asked for more than one (a plain line once per distinct answer)
	if (m_askSamples > 1 && (m_samples != m_loggedSamples))
	{
		m_loggedSamples = m_samples;
		m_log("ring sink: generation %u: the world is drawn at %u samples and resolved into the slots (the composite's scene "
			"target has %u; render_msaa_max %u) (ticket 0809)", gen, m_samples, m_askSamples, m_cfg.maxSamples);
	}
	// ticket 0875 (epic 0686 F1): a fallback to CPU sync is LOUD, once per distinct reason of this sink (a resize makes a
	// generation with the same reason: the plain line above); the fence's return after one is a plain line
	if (fallback)
	{
		m_cpuFallbacks++;
		if (why != m_loudWhy || whyCode != m_loudCode)
		{
			m_loudWhy = why; m_loudCode = whyCode;
			m_log("LOUD: ring sync: generation %u runs CPU sync, not the fence: %s (%s 0x%08lX; %s); the server's whole GPU time of every "
				"frame is now on the lockstep chain, about +2.8 ms a frame on NVIDIA (ticket 0875)", gen, ring::SyncWhyText(why),
				ring::SyncWhyCodeName(why), (unsigned long)whyCode,
				why <= VPSYNCW_EXE_OPEN_FENCE ? "the EXE's request named it" : "the server's own step");
		}
	}
	else if (useSync == VPSYNC_FENCE && m_loudWhy)
	{
		m_log("ring sync: generation %u runs the fence again (after CPU sync: %s)", gen, ring::SyncWhyText(m_loudWhy));
		m_loudWhy = VPSYNCW_NONE; m_loudCode = 0;
	}
	return true;
}

void RingSink::tick(int64_t nowQpc)
{
	if (!m_sec) return;
	VPFrameServer* srv = VPFRAME_SERVER(m_sec);
	srv->heartbeatQpc = nowQpc ? nowQpc : Qpc();
	if (m_begun >= 0) return;   // never regenerate under a begun frame
	VPFramePublish* pub = VPFRAME_PUBLISH(m_sec);
	if (m_haveRing && m_sync == VPSYNC_FENCE && m_fence)
	{
		uint64_t done = m_fence->GetCompletedValue();
		if (done > m_fenceValue)
		{
			// Completed beyond what we signalled: a process that opened the fence ended (Windows completes it to
			// UINT64_MAX), so it no longer orders anything. Same request, new generation, new fence.
			m_log("ring sink: fence completed 0x%llX beyond the signalled %llu (its consumer ended): new generation", done, m_fenceValue);
			if (!regenerate(m_slotCount, m_w, m_h, VPSYNC_FENCE, pub->exePid, m_ackReqSeq, 0, 0, m_askSamples)) srv->drawErrorsTotal++;
			return;
		}
	}
	uint32_t rs = pub->reqSeq;
	MemoryBarrier();
	uint32_t slots = pub->reqSlots, w = pub->reqWidth, h = pub->reqHeight, sync = pub->reqSync, exePid = pub->exePid;
	uint32_t reqWhy = pub->reqSyncWhy, reqCode = pub->reqSyncCode;   // ticket 0875
	uint32_t reqSamples = pub->reqSamples;                           // ticket 0809 (0 from a composite before it = 1)
	MemoryBarrier();
	if (pub->reqSeq != rs || rs == 0) return;      // being written, or no request yet
	if (rs == m_ackReqSeq) return;                // answered (a failed answer is retried only on a new request)
	if (!slots) slots = m_cfg.slots;
	if (!sync) { sync = m_cfg.sync; reqWhy = reqCode = 0; }
	if (!regenerate(slots, w, h, sync, exePid, rs, reqWhy, reqCode, reqSamples))
		srv->drawErrorsTotal++;
}

SinkStatus RingSink::begin(const FrameInfo& f, FrameTargets& out)
{
	(void)f;
	out = FrameTargets();
	if (!m_sec || !m_haveRing) return SinkStatus::NotReady;
	if (m_begun >= 0) abandon();
	VPFramePublish* pub = VPFRAME_PUBLISH(m_sec);
	// Candidates: every slot but the newest READY one, oldest frame first (EMPTY = 0 first).
	int order[VPFRAME_MAX_SLOTS]; int n = 0;
	for (uint32_t s = 0; s < m_slotCount; ++s) if ((int)s != m_latestSlot) order[n++] = (int)s;
	for (int i = 1; i < n; ++i)
		for (int j = i; j > 0 && VPFRAME_SLOT(m_sec, order[j])->frameId < VPFRAME_SLOT(m_sec, order[j - 1])->frameId; --j)
		{ int t = order[j]; order[j] = order[j - 1]; order[j - 1] = t; }
	for (int i = 0; i < n; ++i)
	{
		int s = order[i];
		VPFrameSlot* r = VPFRAME_SLOT(m_sec, s);
		uint32_t oldState = r->state;
		SeqBegin(&r->seq);               // odd: the slot claim of the composite now fails
		r->state = VPSLOT_DRAWING;
		MemoryBarrier();                  // Dekker: our store above before our loads below
		int64_t inUse = pub->slotInUse[s], released = pub->slotReleased[s];
		if (inUse > released)
		{
			r->state = oldState;          // the composite holds it, or its GPU still reads it
			SeqEnd(&r->seq);
			continue;
		}
		m_begun = s;
		m_beginQpc = Qpc();
		out.colour = m_samples > 1 ? m_msRtv : m_slots[s].rtv;   // ticket 0809: the multisampled targets, resolved at end()
		out.depth = m_samples > 1 ? m_msDsv : m_dsv;
		out.width = m_w; out.height = m_h;
		out.samples = m_samples;
		return SinkStatus::Ok;
	}
	VPFRAME_SERVER(m_sec)->skippedBusyTotal++;
	return SinkStatus::Busy;
}

HRESULT RingSink::removedReason() const
{
	if (m_testLost) return DXGI_ERROR_DEVICE_RESET;   // ticket 5235 (TEST ONLY): testCpuWaitLost fired
	return m_dev ? m_dev->GetDeviceRemovedReason() : S_OK;
}

bool RingSink::deviceLost()
{
	HRESULT r = removedReason();
	return r == DXGI_ERROR_DEVICE_REMOVED || r == DXGI_ERROR_DEVICE_RESET || r == DXGI_ERROR_DEVICE_HUNG ||
		r == DXGI_ERROR_DRIVER_INTERNAL_ERROR || r == DXGI_ERROR_INVALID_CALL;
}

SinkStatus RingSink::end(const FrameInfo& f, const DrawReport& rep)
{
	if (!m_sec || m_begun < 0) return SinkStatus::Error;
	int s = m_begun;
	VPFrameSlot* r = VPFRAME_SLOT(m_sec, s);
	if (m_samples > 1)
		resolveInto(s);                                    // ticket 0809: colour and depth of the multisampled world
	else
		m_ctx->CopyResource(m_slots[s].depth, m_privDepth);   // D32 -> R32F (one typeless family): the slot's NDC z
	uint64_t fv = 0;
	if (m_sync == VPSYNC_FENCE)
	{
		fv = ++m_fenceValue;
		HRESULT hr = m_ctx4->Signal(m_fence, fv);
		m_ctx->Flush();
		if (FAILED(hr)) { m_log("ring sink: Signal failed 0x%08lX", hr); abandon(); VPFRAME_SERVER(m_sec)->drawErrorsTotal++; return deviceLost() ? SinkStatus::DeviceLost : SinkStatus::Error; }
	}
	int64_t submit = Qpc();
	if (m_sync == VPSYNC_CPU)
	{
		m_ctx->End(m_doneQuery);
		m_ctx->Flush();
		// Ticket 5931: the deadline before f0. After f0, a standstill between the two reads, over which the composite moved the
		// deadline, made the limit the standstill longer: a GPU that never finishes then held the game up to the busy cap.
		const int64_t deadline = LockstepDeadline(m_sec, f.frameId);
		int64_t f0 = Qpc(), fq = ring::QpcFreq();
		// ticket 5167 (TEST ONLY, testCpuWait): this wait reports its timeout at once, or its GPU counts as busy for a while
		++m_cpuWaits;
		const bool testHit = m_testCpuWaitAt > 0 && m_cpuWaits == m_testCpuWaitAt;
		const bool testFail = testHit && !m_testCpuWaitMs;
		const int64_t testBusyUntil = testHit && m_testCpuWaitMs ? f0 + (int64_t)m_testCpuWaitMs * fq / 1000 : 0;
		if (testHit)
			m_log("ring sink: TEST: render_test_cpu_wait at frame %lld (CPU wait %lld): %s", (long long)f.frameId, (long long)m_cpuWaits,
				testFail ? "the wait reports its timeout" : "the GPU counts as busy");
		if (m_testLostAt > 0 && m_cpuWaits == m_testLostAt && !m_testLost)   // ticket 5235 (TEST ONLY)
		{
			m_testLost = true;
			m_log("ring sink: TEST: render_test_cpu_wait_lost at frame %lld (CPU wait %lld): the device counts as removed "
				"(DXGI_ERROR_DEVICE_RESET), its GPU never finishes", (long long)f.frameId, (long long)m_cpuWaits);
		}
		// Ticket 5167 (K55, fork #40): the limit is 2 s, but a frame the composite waits for under lockstep is waited for up to
		// the camera's deadline (exact mode: publish + lockstep_hung_ms). A frame given up at 2 s while the composite still
		// waited for it ended the game (VMware SVGA 3D: 1.3-2 s GPU frames for seconds at a time); this spin counts as busy
		// with progress in the server's busy watch (0922), so the composite keeps waiting. The bounded mode's deadline
		// (publish + the bound, at most 10 ms) is below 2 s, so it keeps the 2 s limit.
		// The wait itself: CpuWait above (ticket 5927)
		if (!m_testSkipCpuWait)
		{
			const CpuWaitResult w = CpuWait(
				[&]() -> HRESULT {
					HRESULT hr = m_ctx->GetData(m_doneQuery, nullptr, 0, 0);
					if (hr == S_OK && testBusyUntil && Qpc() < testBusyUntil) hr = S_FALSE;
					if (m_testLost) hr = S_FALSE;   // ticket 5235 (TEST ONLY): a removed device's query never completes (DXVK)
					return hr;
				},
				[&]() { return removedReason(); }, []() { return Qpc(); }, f0, fq, deadline, f.frameId,
				testFail, m_log);
			if (w.end != kCpuWaitDone)
			{
				abandon();
				VPFRAME_SERVER(m_sec)->drawErrorsTotal++;
				if (w.end == kCpuWaitRemoved) return SinkStatus::DeviceLost;
				return deviceLost() ? SinkStatus::DeviceLost : SinkStatus::Error;
			}
		}
	}
	if (deviceLost()) { abandon(); return SinkStatus::DeviceLost; }
	// The slot record (seq is odd since begin), then latest, then the event.
	r->frameId = f.frameId;
	r->fenceValue = fv;
	r->camPublishQpc = f.publishQpc;
	r->wakeQpc = f.wakeQpc;
	r->submitQpc = submit;
	r->readyQpc = Qpc();
	r->cpuMs = rep.cpuMs;
	r->gpuMs = rep.gpuMs;
	r->drawResult = rep.result;
	r->tilesDrawn = rep.tilesDrawn;
	r->tilesUnbaked = rep.tilesUnbaked >= 0 ? (uint32_t)rep.tilesUnbaked : 0;
	r->unbakedCounted = rep.tilesUnbaked >= 0 ? 1u : 0u;
	r->proj22 = f.proj22; r->proj32 = f.proj32; r->nearZ = f.nearZ; r->farZ = f.farZ;
	r->state = VPSLOT_READY;
	SeqEnd(&r->seq);
	VPFrameRing* rg = VPFRAME_RING(m_sec);
	m_latestSlot = s;
	rg->latestSlot = s;
	MemoryBarrier();
	rg->latestFrameId = f.frameId;
	VPFrameServer* srv = VPFRAME_SERVER(m_sec);
	srv->lastDrawnFrameId = f.frameId;
	srv->drawsTotal++;
	if (rep.result == VPDRAW_ERROR) srv->drawErrorsTotal++;
	m_begun = -1;
	SetEvent(m_frm);
	return SinkStatus::Ok;
}

void RingSink::abandon()
{
	if (!m_sec || m_begun < 0) return;
	// The host may have cleared or drawn into the slot: its old picture is gone, so it becomes EMPTY.
	VPFrameSlot* r = VPFRAME_SLOT(m_sec, m_begun);
	r->state = VPSLOT_EMPTY;
	r->frameId = 0;
	r->fenceValue = 0;
	SeqEnd(&r->seq);
	m_begun = -1;
}

void RingSink::release()
{
	if (m_begun >= 0) abandon();
	releaseTextures();
	releaseResolve();   // ticket 0809
	m_rtSumMs = 0; m_rtN = 0; m_loggedSamples = 0;
	if (m_sec)
	{
		VPFrameServer* srv = VPFRAME_SERVER(m_sec);
		if (srv->serverPid == GetCurrentProcessId())
		{
			VPFrameRing* rg = VPFRAME_RING(m_sec);
			SeqBegin(&rg->seq);
			rg->slotCount = 0;
			rg->srvFenceHandleInExe = 0;
			SeqEnd(&rg->seq);
			rg->latestSlot = -1;
			rg->latestFrameId = 0;
			srv->state = VPFS_STOPPED;
			MemoryBarrier();
			srv->magic = 0;
		}
		UnmapViewOfFile(m_sec);
		m_sec = nullptr;
	}
	if (m_map) { CloseHandle(m_map); m_map = nullptr; }
	if (m_cam) { CloseHandle(m_cam); m_cam = nullptr; }
	if (m_frm) { CloseHandle(m_frm); m_frm = nullptr; }
	if (m_fenceShared) { CloseHandle(m_fenceShared); m_fenceShared = nullptr; }
	SafeRelease(m_fence);
	SafeRelease(m_doneQuery);
	SafeRelease(m_ctx4);
	SafeRelease(m_dev5);
	m_dev = nullptr; m_ctx = nullptr;
	m_haveRing = false;
}

}  // namespace vpframe
