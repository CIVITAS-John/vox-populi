// srv_render_scene.cpp - the terrain scene (issue 3301). Origin: srv_render_scene.h (ported from
// shell/server/shell_server.cpp --scene terrain at commit b4f7748; that file is unchanged).
#include "srv_render_scene.h"
#include "srv_scene_sources.h"   // epic 0301, issue 3903: SettleResult
#include "srv_render_host.h"     // ticket 0674: render_fow_mask_window
#include "exe_camera.h"
#include "c5r/gamefs/gamefiles.h"
#include "c5r/shaders/shadersection.h"   // issue 4308: the ice's programs
#include "srv_options.h"                 // ticket 4938: SrvOptions() for the extras' effective state
#include "vp64_options.h"
#include "vp_pacing.h"                   // ticket 0688: the pass's stage marks (shell/common)
#include <cstdarg>   // ticket 5801
#include <algorithm>
#include <cmath>
#include <cstdio>    // ticket 5553: the W6 check's fatal line
#include <cstdlib>
#include <map>
#include <mutex>
#include <vector>

namespace srvrender {

namespace c5t = c5r::terrain;
namespace c5h = c5r::heightfield;

namespace {
// Ticket 5554 (design 3 step 1, row S4 of pan-coherence.md 5.20.11): the recordings' draw-stage time on the calling thread,
// added only where a pass timer runs (the render thread: vppacing::CurrentPass is thread-local, null on a pool worker, whose
// stage marks count nothing either). The render thread reads its own as a window (Scene::draw: the draw's start to the mid
// mark), so that drawMidTicks leaves out exactly the recording its own draw stage counted, whichever list ran there and
// whether at its record point, at its own join or helped at another join (W4). A worker's copy is read by nobody.
int64_t& RaPassDrawTicks()
{
	static thread_local int64_t t = 0;
	return t;
}

void RaAddPassDraw(int64_t ticks)
{
	if(vppacing::CurrentPass())
		RaPassDrawTicks() += ticks;
}

// ticket 5554: the lists' names in the LOUD lines (as 0753's and 5553's)
// (ticket 5804: the arc moved from M to E, after the units)
const char* const kRaWhat[kSceneLists] = {"the terrain", "the extras to the trees", "the arc, the cloud planes and the path"};

// Ticket 5052 (T): the fog scene's plot table for the units' $(TERRAIN), beside each setPlotStates before beginFrame (the
// same width and height as the states; key = the fog scene's read count). No fog scene or no good read: null (every unit
// DIRT, counted plotNoTable). The units copy only with UnitsOptions::triggerTerrain on. unit-combat-server.md 18.25.3.
void HandPlotTable(srvunits::SceneUnits& units, const FowScene& fow)
{
	size_t n = 0;
	uint32_t key = 0;
	const SrvFeed::PlotRecord* p = fow.plotTable(n, key);
	units.setPlotTable(p, n, fow.tableWidth(), fow.tableHeight(), key);
}

enum { TS_NO_CAMERA, TS_OK, TS_STALE, TS_HIDDEN, TS_SRV_INCONSISTENT, TS_NO_FIELD, TS_COUNT };
const char* kTsNames[TS_COUNT] = {"NO_CAMERA", "OK", "STALE", "HIDDEN", "SRV_INCONSISTENT", "NO_FIELD"};
const char* kTapStateNames[] = {"NONE", "WRITING", "READY", "RELEASED", "FAILED", "OFF"};
// ackResult values (shell_shared.h VPShellTap: 0 ok, > 0 c5r::Err, -1 hash, -2 open, -3 stale)
enum { TAPACK_OK = 0, TAPACK_HASH = -1, TAPACK_OPEN = -2, TAPACK_STALE = -3 };
void RoadsLog(void*, const char* line) { RNote("%s", line); }   // ticket 4934: the road producer's lines

uint64_t Fnv1a64(const uint8_t* p, size_t n)
{
	uint64_t h = 0xcbf29ce484222325ull;
	for(size_t i = 0; i < n; ++i)
	{
		h ^= p[i];
		h *= 0x100000001b3ull;
	}
	return h;
}

bool ServerConsistent(const VPShellCamera& c, float& rot, float& trans, float& wrapErr)
{
	VPCamConsistency(c.camWorld, c.view[0], rot, trans);
	wrapErr = 0;
	for(uint32_t i = 1; i < c.numViews && i < 4; ++i)
		wrapErr = std::max(wrapErr, VPCamWrapError(c.view[0], c.view[i], c.wrapPeriod));
	bool finite = true;
	for(int k = 0; k < 16; ++k)
		if(!(fabsf(c.proj[k]) < 1e30f))
			finite = false;
	// issue 3015: the server's own check of every matrix it draws with
	const uint32_t nv = c.numViews >= 1 && c.numViews <= 4 ? c.numViews : 1;
	if(!VPCamAllFinite(c.camWorld, 16) || !VPCamAllFinite(&c.view[0][0], 16 * (int)nv))
		finite = false;
	return finite && c.numViews >= 1 && c.numViews <= 4 && rot <= VPCAM_TOL_ROT && trans <= VPCAM_TOL_TRANS && wrapErr <= VPCAM_TOL_WRAP;
}
ID3D11ShaderResourceView* OnePixel(ID3D11Device* dev, uint32_t rgba);   // issue 4308 (below)

// issue 3704: the tap's reader as the scene's overlay source
class TapOverlaySource : public OverlaySource
{
public:
	TapOverlaySource(VPShellHeader* hdr, ID3D11Device* dev) : m_r(hdr, dev) {}
	bool acquire(OverlayFrame& out) override { return m_r.acquire(out); }
	OverlayTapReader::State state() const override { return m_r.state(); }
	uint32_t failReason() const override { return m_r.failReason(); }
	std::string why() const override { return m_r.lastWhy(); }
	int64_t staleCount() const override { return m_r.stale; }
	int64_t staleLongestPresents() const override { return m_r.staleLongestPresents; }
	int64_t refusedCount() const override { return m_r.refused; }

private:
	OverlayTapReader m_r;
};

bool Finite16(const float* m)
{
	for(int i = 0; i < 16; ++i)
		if(!std::isfinite(m[i]))
			return false;
	return true;
}

// p moved by `shift` world units in x: P'(x) = P(x + shift), i.e. Translation(shift) * P (row vectors)
void MoveX(const float* p, double shift, float* out)
{
	memcpy(out, p, 16 * sizeof(float));
	for(int j = 0; j < 4; ++j)
		out[12 + j] = (float)(shift * p[j] + (double)p[12 + j]);
}
}  // namespace

std::unique_ptr<OverlaySource> MakeTapOverlaySource(VPShellHeader* hdr, ID3D11Device* dev)
{
	return std::unique_ptr<OverlaySource>(new TapOverlaySource(hdr, dev));
}

const char* OverlayStateName(OverlayTapReader::State s)
{
	switch(s)
	{
	case OverlayTapReader::State::Absent: return "ABSENT";
	case OverlayTapReader::State::Off: return "OFF";
	case OverlayTapReader::State::Waiting: return "WAITING";
	case OverlayTapReader::State::Active: return "ACTIVE";
	case OverlayTapReader::State::Failed: return "FAILED";
	}
	return "?";
}

const char* OverlayFailName(uint32_t reason)
{
	static const char* kNames[] = {"NONE", "PATTERN", "HANDLE", "DESC", "SHARED", "EXCEPTION", "VIEWS", "KILLED", "VERSION"};
	return reason < sizeof(kNames) / sizeof(kNames[0]) ? kNames[reason] : "?";
}

int PlayerTessSubdiv()
{
	static const int value = []() {
		std::wstring docs;
		wchar_t env[MAX_PATH * 2];
		const DWORD n = GetEnvironmentVariableW(L"C5_DOCUMENTS", env, MAX_PATH * 2);
		if(n > 0 && n < MAX_PATH * 2)
			docs.assign(env, n);
		else
		{
			typedef HRESULT(WINAPI * PFN)(HWND, int, HANDLE, DWORD, LPWSTR);
			HMODULE sh = LoadLibraryW(L"shell32.dll");
			PFN f = sh ? (PFN)GetProcAddress(sh, "SHGetFolderPathW") : nullptr;
			wchar_t w[MAX_PATH];
			if(f && f(nullptr, 0x0005 /* CSIDL_PERSONAL */, nullptr, 0, w) == S_OK)
				docs = w;
		}
		std::string text, from = "no Documents folder (C5_DOCUMENTS not set, SHGetFolderPathW failed)";
		if(!docs.empty())
		{
			const std::wstring path = docs + L"\\My Games\\Sid Meier's Civilization 5\\GraphicsSettingsDX11.ini";
			from = Narrow(path);
			FILE* fp = nullptr;
			if(_wfopen_s(&fp, path.c_str(), L"rb") || !fp)
				from += " (not readable)";
			else
			{
				char buf[4096];
				size_t got;
				while(text.size() < (1u << 20) && (got = fread(buf, 1, sizeof(buf), fp)) > 0)
					text.append(buf, got);
				fclose(fp);
			}
		}
		const c5r::terrain::TessSubdivSetting s = c5r::terrain::tessSubdivFromIni(text);
		RNote("terrain: BicubicTerrainTessSubdiv %d (%s%s%s; '%s')", s.value, s.found ? "read '" : "", s.found ? (s.read + "', ").c_str() : "",
		      s.why.c_str(), from.c_str());
		return s.value;
	}();
	return value;
}

bool OverlayCopiesFromFrame(const OverlayFrame& f, float wrapPeriod, OverlayCopies& out, std::string& why)
{
	out = OverlayCopies();
	if(f.numViews == 0 || f.numViews > VPSHELL_OVERLAY_MAX_VIEWS)
	{
		why = "numViews " + std::to_string(f.numViews) + " outside 1.." + std::to_string(VPSHELL_OVERLAY_MAX_VIEWS);
		return false;
	}
	for(uint32_t v = 0; v < f.numViews; ++v)
		if(!Finite16(f.overlayProj[v]))
		{
			why = "the OverlayProj of view " + std::to_string(v) + " is not finite";
			return false;
		}
	const float* p0 = f.overlayProj[0];
	if(p0[0] == 0.0f || p0[5] == 0.0f)
	{
		why = "view 0's OverlayProj has a zero x or y scale";
		return false;
	}
	memcpy(out.proj[1], p0, sizeof(out.proj[1]));
	const bool wraps = std::isfinite(wrapPeriod) && wrapPeriod > 0;
	for(uint32_t v = 1; v < f.numViews; ++v)
	{
		const float* p = f.overlayProj[v];
		int k = 0;
		if(wraps)
		{
			// the same x / y mapping but for the x translation: the four xy members of the upper 2 x 2 and ty within 1e-4
			// relative. The z / w members are not compared: the EXE's wrap view differs there by up to 1.5e-5 (3701's live
			// read of 0xDA1690 + 0x40, 2026-11-14: [14] 0.4999847 against 0.5, [10] -0.49999997, [15] 0.99999994).
			bool same = true;
			const int xy[5] = {0, 1, 4, 5, 13};
			for(int i : xy)
				same = same && std::fabs(p[i] - p0[i]) <= 1e-4f * std::max(std::fabs(p0[i]), i == 13 ? 1.0f : std::fabs(p0[0]));
			const double d = ((double)p[12] - (double)p0[12]) / (double)p0[0];   // world units
			const double kk = std::floor(d / wrapPeriod + 0.5);
			if(same && (kk == 1.0 || kk == -1.0) && std::fabs(d - kk * wrapPeriod) <= 0.5)
				k = (int)kk;
		}
		if(k == 0 || out.fromExe[k + 1])
		{
			out.unmatchedViews++;
			continue;
		}
		memcpy(out.proj[k + 1], p, sizeof(out.proj[k + 1]));
		out.fromExe[k + 1] = true;
	}
	for(int k = -1; k <= 1; k += 2)
		if(!out.fromExe[k + 1])
			MoveX(p0, wraps ? (double)k * wrapPeriod : 0.0, out.proj[k + 1]);
	return true;
}

Scene::Scene() {}

Scene::~Scene()
{
	releaseDevice();
	detach();
	if(m_farmCutSets && CutOverlaySlot().active())
		CutOverlaySlot().set(nullptr);   // ticket 4853: this scene's footprints leave the process-wide cut overlay
	if(m_roadsCutSeen && CutOverlaySlot().roadsActive())
		CutOverlaySlot().setRoads(nullptr, nullptr);   // ticket 4934: the same for the roads' cut
	if(m_wcutSet && CutOverlaySlot().wondersActive())
		CutOverlaySlot().setWonders(nullptr, nullptr);   // ticket 5887: the same for the moved wonders' clearing
}

bool Scene::attach(const std::wstring& section)
{
	detach();
	m_section = CreateFileMappingW(INVALID_HANDLE_VALUE, nullptr, PAGE_READWRITE, 0, VPSHELL_SECTION_BYTES, section.c_str());
	if(!m_section)
	{
		RNote("LOUD: scene: CreateFileMapping('%ls') failed %lu", section.c_str(), GetLastError());
		return false;
	}
	m_hdr = (VPShellHeader*)MapViewOfFile(m_section, FILE_MAP_ALL_ACCESS, 0, 0, VPSHELL_SECTION_BYTES);
	if(!m_hdr)
	{
		RNote("LOUD: scene: MapViewOfFile('%ls') failed %lu", section.c_str(), GetLastError());
		CloseHandle(m_section);
		m_section = nullptr;
		return false;
	}
	m_water.attach(m_hdr);   // issue 3607
	m_sectionName = section;
	if(m_farm)
		m_farm->setPointSection(section);   // ticket 0657: <section>.Farm, the buildings' points for the EXE's placer
	if(m_unitsMode)   // epic 0040, issue 4753 (a writer made later attaches in unitsModeOn); writes only while on
		m_unitsMode->attach(VPSHELL_MODE(m_hdr));
	if(m_models)      // epic 0561, ticket 4875: the model bits' writer (a module made later attaches in configureModels)
		modelsJoined()->attachMode(VPSHELL_MODE(m_hdr));   // ticket 5708: after the poll's job
	srvbox::Attach(VPSHELL_EXEBOX(m_hdr));   // ticket 5109: the proxy's box block for the install clocks (srv_exe_box.h)
	VPSHELL_OVERLAY(m_hdr)->refused = m_unitsRefused ? VPREF_UNITS : 0u;   // ticket 5731: an earlier server's goes, before the pid
	publishOverlays(true);   // ticket 5729: this server's pid and state in the section
	return true;
}

void Scene::detach()
{
	if(m_hdr)
	{
		srvbox::Detach(VPSHELL_EXEBOX(m_hdr));   // ticket 5109
		InterlockedExchange((volatile LONG*)&VPSHELL_OVERLAY(m_hdr)->bits, 0);   // ticket 5729: nobody draws from here
	}
	m_decalReader.reset();   // issue 4105
	decalCloseControl();
	m_decalPid = 0;
	if(m_loadProc)   // ticket 0958
		CloseHandle(m_loadProc);
	m_loadProc = nullptr;
	m_loadPid = 0;
	m_water.attach(nullptr);
	if(m_unitsMode)   // issue 4753
		m_unitsMode->attach(nullptr);
	if(m_models)      // ticket 4875
	{
		joinModelsJob(ModelsPollJob::kAtOther, false);   // ticket 5708 (R3; the destructor's path: nothing thrown)
		m_models->attachMode(nullptr);
	}
	if(m_hdr)
		UnmapViewOfFile(m_hdr);
	m_hdr = nullptr;
	if(m_section)
		CloseHandle(m_section);
	m_section = nullptr;
}

c5r::Status Scene::init(ID3D11Device* dev, ID3D11DeviceContext* ctx, const SceneOptions& o)
{
	releaseDevice();
	{
		// ticket 5730: while a switch of ServerUnits to 0 waits or hands over, the units are drawn as before it (o has the new
		// values already when the scene is initialised again meanwhile)
		const bool passes = m_opt.unitsOpt.passes;
		const int positions = m_opt.unitsPositions;
		m_opt = o;
		if(m_unitsOffDue || m_unitsHand.toExe())
		{
			m_opt.unitsOpt.passes = passes;
			m_opt.unitsPositions = positions;
		}
	}
	m_dev = dev;
	if(!m_jobs)   // ticket 0711 (J1): the frame-jobs pool, once per Scene (it lives across device rebuilds)
	{
		m_jobs.reset(new FrameJobs());
		FrameJobs::Options jo;
		jo.workers = o.frameJobs;
		jo.jitter = o.frameJobsJitter;
		jo.help = o.frameJobsHelp;   // ticket 5250
		std::string jwhy;
		if(!m_jobs->start(jo, jwhy))
			RNote("LOUD: %s (ticket 0711)", jwhy.c_str());
		if(o.frameJobsJitter)
			FrameJobsSetOwnerChecksFatal(true);   // R2: a TEST key of the jobs makes every owner violation fatal
		RNote("frame jobs: %d worker%s (render_frame_jobs, ticket 0711): the units' begin %s%s", m_jobs->workers(),
		      m_jobs->workers() == 1 ? "" : "s", m_jobs->workers() ? "forked after the camera is fixed, joined before the units' cast"
		                                                           : "runs inline at its join (no worker)",
		      o.frameJobsJitter ? "; LOUD: TEST KEY render_test_frame_jobs_jitter=1: 0-5 ms sleeps at each fork and job start, owner "
		                          "checks fatal" : "");
		RNote("frame jobs: help %s (render_frame_jobs_help, ticket 5250): the units' evaluation %s", FrameJobsHelpName(o.frameJobsHelp),
		      o.frameJobsHelp == kFrameJobsHelpAll    ? "is a pure range taken by the job's thread, the render thread at the join and an "
		                                                "idle worker"
		      : o.frameJobsHelp == kFrameJobsHelpJoin ? "is a pure range taken by the job's thread and the render thread at the join"
		                                              : "runs in order on the job's thread (no helper)");
	}
	{   // ticket 0753 (J3): record ahead (SceneOptions::recordAhead), resolved on this device; the deferred context made here
		D3D11_FEATURE_DATA_THREADING th = {};
		m_raDriverLists = dev && SUCCEEDED(dev->CheckFeatureSupport(D3D11_FEATURE_THREADING, &th, sizeof(th))) && th.DriverCommandLists;
		const int jobs = m_jobs ? m_jobs->workers() : 0;
		const bool want = o.recordAhead == 1 || (o.recordAhead < 0 && m_raDriverLists && jobs > 0);
		m_raOn = false;
		if(want && dev)
		{   // ticket 5553 (design 3 step 0, W1): one deferred context per list (T, M, E), all three or none
			HRESULT hr = S_OK;
			for(int i = 0; i < kSceneLists && SUCCEEDED(hr); ++i)
			{
				hr = dev->CreateDeferredContext(0, &m_ra[i].ctx);
				if(SUCCEEDED(hr) && !m_ra[i].ctx)
					hr = E_POINTER;
			}
			if(SUCCEEDED(hr))
				m_raOn = true;
			else
			{
				for(RaList& l : m_ra)
					SafeRelease(l.ctx);
				RNote("LOUD: record ahead: CreateDeferredContext failed 0x%08X: every stage is drawn inline at its place "
				      "(ticket 0753)", (unsigned)hr);
			}
		}
		// ticket 5553 (W6, TEST ONLY): C5_RENDER_TEST_RECORD_AHEAD_FRAME_SKEW = N adds N to the frame id every list is stamped
		// with, so that the execute's check finds a mismatch (the failing-first test of the check). Taken only with record ahead
		// on and the TEST key render_test_record_ahead_always=1, LOUD; anything but a whole number is ignored, LOUD
		m_raTestFrameSkew = 0;
		{
			char v[32] = {};
			const DWORD n = GetEnvironmentVariableA("C5_RENDER_TEST_RECORD_AHEAD_FRAME_SKEW", v, (DWORD)sizeof(v));
			if(n > 0 && n < sizeof(v))
			{
				char* end = nullptr;
				const long long k = strtoll(v, &end, 10);
				if(!m_raOn || !o.recordAheadAlways)
					RNote("LOUD: TEST C5_RENDER_TEST_RECORD_AHEAD_FRAME_SKEW=%s ignored: only with record ahead on and "
					      "render_test_record_ahead_always=1 (ticket 5553)", v);
				else if(end == v || *end)
					RNote("LOUD: TEST C5_RENDER_TEST_RECORD_AHEAD_FRAME_SKEW=%s ignored: not a whole number (ticket 5553)", v);
				else
				{
					m_raTestFrameSkew = k;
					RNote("LOUD: TEST C5_RENDER_TEST_RECORD_AHEAD_FRAME_SKEW=%lld: every recorded list is stamped with the frame id "
					      "plus %lld, so its execute finds a mismatch (ticket 5553, W6)", k, k);
				}
			}
		}
		RNote("record ahead: %s (render_record_ahead=%s, ticket 0753): driver command lists %s, frame-jobs workers %d%s%s",
		      !m_raOn ? "off"
		      : o.recordAheadEndOnly ? "on, the end only (TEST KEY render_test_record_ahead_end_only=1): the draw stage's end (arc, cloud "
		                               "planes, particles, path) recorded while the units' job runs, executed at its place"
		                             : "on: the terrain draw, the extras to the trees, and the draw stage's end (arc, cloud planes, "
		                               "particles, path) recorded while the units' job runs, each executed at its place",
		      o.recordAhead < 0 ? "auto" : o.recordAhead ? "1" : "0", m_raDriverLists ? "yes" : "no (the runtime replays a list's calls)",
		      jobs, o.recordAhead == 1 && !m_raDriverLists ? "; LOUD: on by the key without driver command lists" : "",
		      m_raOn && o.recordAheadAlways ? "; LOUD: TEST KEY render_test_record_ahead_always=1: recorded on every draw" : "");
		// ticket 5554 (design 3 step 1, W9; research/07 architect-2026-12-12-record-on-worker.md 4): the lists as frame jobs only
		// with record ahead on (its three contexts), at least one pool worker and a device that is not single-threaded; auto
		// is off in this ticket (the default's A/B is a later ticket); 1 also without driver command lists (as A4's 1: the
		// runtime records the lists, LOUD). Any TEST key with the jobs on makes the owner checks fatal (W5)
		m_raJobs = false;
		m_raJobLists = 0;
		{
			const UINT flags = dev ? dev->GetCreationFlags() : 0u;
			const bool single = (flags & D3D11_CREATE_DEVICE_SINGLETHREADED) != 0;
			const bool prevent = (flags & D3D11_CREATE_DEVICE_PREVENT_INTERNAL_THREADING_OPTIMIZATIONS) != 0;
			const unsigned lists = o.recordAheadJobsLists >= 1 && o.recordAheadJobsLists <= 7 ? (unsigned)o.recordAheadJobsLists : 7u;
			const char* why = o.recordAheadJobs < 0 ? "auto is off until the default's A/B"
			                  : o.recordAheadJobs == 0 ? "render_record_ahead_jobs=0"
			                  : !m_raOn ? "record ahead is off"
			                  : jobs < 1 ? "no frame-jobs worker"
			                  : single ? "the device is single-threaded" : nullptr;
			m_raJobs = why == nullptr;
			m_raJobLists = m_raJobs ? lists : 0u;
			const bool testKey = o.frameJobsJitter || o.recordAheadAlways || o.recordAheadEndOnly || o.recordAheadJobsLists != 0;
			if(m_raJobs && testKey)
				FrameJobsSetOwnerChecksFatal(true);   // W5: fatal with any TEST key while the lists are jobs
			char ls[8] = {};
			{
				size_t k = 0;
				for(int i = 0; i < kSceneLists; ++i)
					if(m_raJobLists & (1u << i))
						ls[k++] = "TME"[i];
				if(!k)
					ls[0] = '-';
			}
			RNote("record ahead jobs: %s (render_record_ahead_jobs=%s, ticket 5554): lists %s; device flags 0x%X (single-threaded %s, "
			      "PREVENT_INTERNAL_THREADING_OPTIMIZATIONS %s), driver command lists %s, frame-jobs workers %d%s%s%s%s",
			      m_raJobs ? "on: each recorded list a frame job on its own context, joined at its place" : "off",
			      o.recordAheadJobs < 0 ? "auto" : o.recordAheadJobs ? "1" : "0", ls, (unsigned)flags, single ? "yes" : "no",
			      prevent ? "set" : "not set", m_raDriverLists ? "yes" : "no", jobs, why ? ": " : "", why ? why : "",
			      m_raJobs && !m_raDriverLists ? "; LOUD: on by the key without driver command lists" : "",
			      !m_raJobs ? ""
			      : o.recordAheadJobsLists ? "; LOUD: TEST KEY render_test_record_ahead_jobs_lists: only these lists are jobs, owner "
			                                 "checks fatal"
			      : testKey ? "; LOUD: a TEST key is set: owner checks fatal" : "");
		}
		// ticket 5554 (TEST ONLY): the log-order and the throw seams of the jobs' tests (srv_render_scene.h m_raTestJobLog)
		m_raTestJobLog = false;
		m_raTestThrow = 0;
		{
			char v[16] = {};
			const DWORD n = GetEnvironmentVariableA("C5_RENDER_TEST_RECORD_AHEAD_JOBS_LOG", v, (DWORD)sizeof(v));
			if(n > 0 && n < sizeof(v))
			{
				if(!m_raOn || !o.recordAheadAlways || strcmp(v, "1") != 0)
					RNote("LOUD: TEST C5_RENDER_TEST_RECORD_AHEAD_JOBS_LOG=%s ignored: only 1, with record ahead on and "
					      "render_test_record_ahead_always=1 (ticket 5554)", v);
				else
				{
					m_raTestJobLog = true;
					RNote("LOUD: TEST C5_RENDER_TEST_RECORD_AHEAD_JOBS_LOG=1: each recording writes three numbered lines, each join one "
					      "line before them (ticket 5554, W8)");
				}
			}
			char t[16] = {};
			const DWORD nt = GetEnvironmentVariableA("C5_RENDER_TEST_RECORD_AHEAD_JOBS_THROW", t, (DWORD)sizeof(t));
			if(nt > 0 && nt < sizeof(t))
			{
				unsigned bits = 0;
				bool bad = false;
				for(const char* c = t; *c; ++c)
					if(*c == 't')
						bits |= 1u << kSceneListT;
					else if(*c == 'm')
						bits |= 1u << kSceneListM;
					else if(*c == 'e')
						bits |= 1u << kSceneListE;
					else
						bad = true;
				if(!m_raOn || !o.recordAheadAlways || bad || !bits)
					RNote("LOUD: TEST C5_RENDER_TEST_RECORD_AHEAD_JOBS_THROW=%s ignored: only the letters t, m, e, with record ahead "
					      "on and render_test_record_ahead_always=1 (ticket 5554)", t);
				else
				{
					m_raTestThrow = bits;
					RNote("LOUD: TEST C5_RENDER_TEST_RECORD_AHEAD_JOBS_THROW=%s: those lists' recordings throw (ticket 5554, W7)", t);
				}
			}
		}
	}
	if(m_units)   // epic 0375, issue 4454
		m_units->setDevice(dev);
	if(m_models && !m_liveSameDevice)  // epic 0561, ticket 4875: the model renderer is made on this device at the module's next
		modelsJoined()->setDevice(dev); // poll (ticket 5670: a live re-init on the same device keeps the one it has)
	// epic 0040, issue 4753: the mode writer's options (its state is kept across devices)
	if(m_unitsMode)
		m_unitsMode->setOptions(o.unitsReadyHoldMs, m_opt.unitsPositions == SceneOptions::kUnitsPositionsExe);
	m_r = new c5t::Renderer();
	const int64_t q0 = Qpc();
	// issue 0188: the install gives the terrain its distance-fog ramp (fogramp.dds as t2), issue 0189 its spec map
	// (specscreenmap.dds as t9 of pass 0). An install without either is LOUD and the terrain is drawn without distance fog
	// and without spec, as the residency goes on without an install (3308).
	// issue 0198: one index of the install for this init, read by the terrain (fog ramp, spec map, shadow ColorKey) and
	// the water module's waves, instead of one each (gamefs::GameFiles::open costs 1.3-1.5 s on an install,
	// terrain-surface.md 6); it lives until the end of this init only, as the modules' own did.
	c5r::gamefs::GameFiles files;
	double indexMs = 0;
	bool filesOk = false;
	c5r::Status st = c5r::Status::Ok();
	if(!o.install.empty())
	{
		const int64_t qi = Qpc();
		st = files.open(o.install);
		indexMs = QpcToMs(Qpc() - qi);
		filesOk = st.ok();
		if(st.ok())
			st = m_r->init(dev, o.exe, files);
		if(!st.ok())
			RNote("LOUD: terrain: no distance fog and no spec: the install '%ls' gave no fog ramp or spec map: %s", o.install.c_str(),
			      st.str().c_str());
	}
	if(o.install.empty() || !st.ok())
		st = m_r->init(dev, o.exe, L"");
	if(!st.ok())
	{
		RNote("LOUD: terrain: renderer init with '%ls' failed: %s", o.exe.c_str(), st.str().c_str());
		return st;
	}
	m_rInit = true;
	if(o.install.empty())   // a test or tool configuration: a plain note (the product always names its install)
		RNote("terrain: no install given: the terrain is drawn without distance fog and spec (issues 0188, 0189)");
	RNote("terrain scene: EXE '%ls' (shaders read in %.1f ms, the install's index %.1f ms of it, shared with the waves %d), colour %d, fallback %d, pass %d, tess %.2f, water %d, tile plots %d, tile d4 %d, distance fog %d, spec map %d",
	      o.exe.c_str(), QpcToMs(Qpc() - q0), indexMs, filesOk ? 1 : 0, (int)o.color, (int)o.fallback, o.pass, o.tess, (int)o.water, o.tilePlots, o.tileD4,
	      m_r->fogRamp() ? 1 : 0, m_r->specMap() ? 1 : 0);
	RNote("terrain: factor-2 grid %s (ticket 5701, [Renderer] TerrainFactor2Grid or render_factor2_grid)",
	      m_opt.factor2Grid ? "on: the main passes at TessFactor 2 as the shared grid, no hull or domain stage"
	                        : "off: the tessellated draw");
	// ticket 5175 ([Extras] FixFieldsOverRoads): the fields' priority cap on the composed set, either path; before the new
	// residency takes the set in force (ticket 5732: after it, a change in the running game waited for the game's next set)
	if(o.farmFieldsUnderRoutes != m_fieldCap.on())
		m_fieldCap.setOn(o.farmFieldsUnderRoutes);
	if(o.tiles == SceneOptions::kTilesTap)
		m_tap.reset(new ExeCacheTap(m_hdr, (uint32_t)o.tilePlots));
	else if(o.tiles == SceneOptions::kTilesBake)
	{
		// issue 3308: the server's own bake (epic 3400's Residency over the pipeline baker)
		ResidencySourceConfig bc = o.bake;
		bc.decals = o.decals != 0;   // issue 4105: render_decals
		bc.decalTrace = o.decalTrace;
		if(bc.decals && bc.decalLooseRoots.empty())
			bc.decalLooseRoots = ModFolders();
		m_res.reset(new ResidencySource(bc));
		const c5r::Status rs = m_res->init(dev, ctx);
		std::string dwhy;
		if(!rs.ok() && m_res->decalInitFailed(dwhy))
			decalFail(dwhy + " (the EXE's TerrainDecalShader blobs; '" + Narrow(o.exe) + "')");   // issue 4105: an install failure
		if(rs.ok() && m_decalReader)
		{   // issue 4105: a device rebuild: the new residency takes the set in force
			std::string why;
			if(!m_res->setDecals(composedDecals(m_decalReader->current()), why))   // epic 0431: with the Tree_Shadow decals
				decalFail(why);
		}
		if(!rs.ok())
		{
			m_sourceFailures++;
			RNote("LOUD: residency: not started (baker %s, install '%ls'): %s; the terrain is drawn without caches (fallback colour)",
			      o.bake.pipeline ? "pipeline" : "stand-in", o.bake.install.c_str(), rs.str().c_str());
			m_res.reset();
		}
		else if(o.tilePlots && o.tilePlots != 1)
			RNote("LOUD: residency: render_tile_plots=%d fixes another tile size than the bake's 1: the residency will refuse the field",
			      o.tilePlots);
	}
	else
		RNote("terrain scene: render_tiles=none: no tile caches (fallback colour)");
	{   // issue 3607: the water module (a failure leaves the placeholder plane; logged once, not LOUD)
		WaterSceneOptions wo;
		wo.mode = o.water ? o.waterMode : WaterSceneOptions::kOff;
		wo.freeze = o.waterFreeze;
		wo.exe = o.exe;
		wo.gameDir = o.install;
		wo.files = filesOk ? &files : nullptr;   // issue 0198: the waves read the scene's index (else they open their own)
		m_water.init(dev, wo);
	}
	// issue 3704: the overlay source (render_overlay=1)
	if(o.overlay && m_hdr)
		m_ovl = MakeTapOverlaySource(m_hdr, dev);
	else
		RNote("terrain scene: render_overlay=0: no overlay (terrain t1 and water t9 transparent)");
	m_ovlHave = false;
	m_ovlLoggedState = -1;
	{   // issue 3954: the fog of war (render_fow); a module that cannot start is reported at the first frame (the install)
		FowSceneOptions fo;
		fo.on = o.fow != 0;
		fo.overlay = o.overlay != 0 && m_hdr;
		fo.level = o.fowLevel;
		fo.exe = o.exe;
		fo.gameDir = o.install;
		fo.freeze = o.waterFreeze;
		fo.installWaitMs = o.fowWaitMs;
		fo.maskWindowCamera = RenderFowMaskWindowOption() != kFowMaskWindowPair;   // ticket 0674: render_fow_mask_window
		m_fow.init(dev, fo);
		if(fo.on)
			RNote("fog: render_fow_mask_window=%s (ticket 0674)", RenderFowMaskWindowName(RenderFowMaskWindowOption()));
		// ticket 0793: the overlay's history (render_fow_overlay_history as ParseHostConfig read it; the environment's
		// C5_RENDER_FOW_OVERLAY_HISTORY overrides it)
		char hv[8] = "";
		const DWORD hn = GetEnvironmentVariableA("C5_RENDER_FOW_OVERLAY_HISTORY", hv, (DWORD)sizeof(hv));
		const bool hEnv = hn > 0 && hn < sizeof(hv);
		if(hEnv)
		{
			std::string why;
			if(!ParseRenderFowOverlayHistory(hv, why))
				RNote("LOUD: fog: %s (C5_RENDER_FOW_OVERLAY_HISTORY ignored)", why.c_str());
		}
		m_ovlHistOn = RenderFowOverlayHistoryOption();
		if(fo.on)
			RNote("fog: render_fow_overlay_history=%s%s (ticket 0793: the overlay's leading edge from the whole-map history)",
			      RenderFowOverlayHistoryName(m_ovlHistOn), hEnv ? " by C5_RENDER_FOW_OVERLAY_HISTORY" : "");
	}
	{   // issue 4308: the models' shadow (a reader per EXE pid on this device, made in poll()) and the polar ice
		m_shHave = false;
		m_shLoggedState = -1;
		m_shPid = 0;
		if(o.shadow)
			RNote("terrain scene: render_shadow=1: the shadow tap's triple as terrain t3 / Arg6 / ShadowMatrix0 and water t13 / 0x220 / "
			      "ShadowMatrix0 (install bound %.0f ms)",
			      o.shadowWaitMs);
		else
			RNote("terrain scene: render_shadow=0: no models' shadow (terrain t3 and water t13 as before 4308)");
		if(o.ice)
		{
			m_ice = new c5r::ice::Renderer();
			std::string why;
			if(!filesOk)
				why = "no game install to read the ice's textures from ('" + Narrow(o.install) + "')";
			else
			{
				c5r::shaders::ShaderSection sec;
				c5r::Status s1 = sec.open(o.exe);
				if(s1.ok())
					s1 = m_ice->init(dev, sec, files);
				if(!s1.ok())
					why = "the ice module did not start (IceShader programs of '" + Narrow(o.exe) + "', the install's ice textures): " + s1.str();
			}
			if(why.empty())
			{
				m_iceWhite = OnePixel(dev, 0xFFFFFFFFu);
				m_iceBlack = OnePixel(dev, 0xFF000000u);
				if(!m_iceWhite || !m_iceBlack)
					why = "the ice's fog-off constants could not be made";
			}
			if(why.empty())
			{
				m_iceReady = true;
				iceApply();   // a device rebuild: the last good mesh again
				RNote("terrain scene: render_ice=1: the ice tap's mesh drawn after the ocean, before the waves and the cloud planes "
				      "(install bound %.0f ms, 0 = none)%s",
				      o.iceWaitMs, m_iceMesh ? "; the kept mesh re-applied" : "");
			}
			else
				iceFail(why);
		}
		else
			RNote("terrain scene: render_ice=0: no polar ice");
	}
	{   // epic 0431, ticket 4554: the trees (render_forest); made once, kept across device rebuilds (records, layouts, decals)
		if(o.forest && !m_forest)
		{
			m_forest = MakeSceneForest();
			if(!m_forest)
				RNote("LOUD: forest: render_forest=1 but this program does not link server/src/forest/: no trees");
		}
		else if(!o.forest)
			m_forest.reset();
		if(m_forest)
		{
			ForestSceneOptions fo;
			fo.on = true;
			fo.exe = o.exe;
			fo.files = filesOk ? &files : nullptr;   // issue 0198's shared index (init only)
			fo.gameDir = o.install;
			fo.seed = o.forestSeed;
			fo.idsWaitMs = o.forestIdsWaitMs;
			fo.cutWaitMs = o.forestCutWaitMs;     // ticket 4553's reader (made once the EXE's pid is known)
			fo.cutForceFail = o.forestCutFail;
			fo.asyncCompose = o.forestDecalAsync;   // ticket 5226
			fo.shadowAhead = o.forestShadowAhead;   // ticket 5243
			m_forest->init(dev, fo);
			RNote(o.forestShadowAhead ? "forest: render_forest_shadow_ahead=1: every forest / jungle plot's Tree_Shadow decal is made ahead "
			                            "(at the table's apply and a record's change, refreshed after a cut change), so a plot's first "
			                            "build in a view changes no decal (ticket 5243)"
			                          : "forest: render_forest_shadow_ahead=0: a plot's Tree_Shadow decal is made at its first build in a "
			                            "view (ticket 5243)");
			RNote(o.forestDecalAsync ? "forest: render_forest_decal_async=1: a change of the Tree_Shadow decals is merged into the decal set "
			                           "on a worker; the residency gets each change after the set holding it (ticket 5226)"
			                         : "forest: render_forest_decal_async=0: the Tree_Shadow decals are merged into the decal set on the "
			                           "render thread at every change (ticket 5226)");
		}
		else
			RNote("terrain scene: render_forest=0: no trees");
	}
	{   // epic 0528, ticket 4852: the server's farm fields (render_farmfields); made once, its worker and cache kept
		farmInit(o);
		RNote("terrain scene: render_farm_fields_under_routes=%d: %s", o.farmFieldsUnderRoutes ? 1 : 0,
		      o.farmFieldsUnderRoutes ? "farm fields at or above the routes' priority 0.7 drawn at 0.65, under the roads"
		                              : "farm fields at the priorities the game gives them");
	}
	{   // ticket 4934 (epic 0454): FixRoadLayout (render_roadlayout); made once, its worker kept
		if(o.roadLayout && !m_roads)
		{
			m_roads = srvextras::MakeSceneRoads();
			if(!m_roads)
				RNote("LOUD: terrain scene: render_roadlayout=1 but this program does not link server/src/extras/: the tap's roads as they are");
			else
			{
				m_roads->setLog(&RoadsLog, nullptr);
				srvextras::SceneRoadsOptions ro;
				ro.threaded = o.roadThreaded;
				m_roads->setOptions(ro);
				std::shared_ptr<FowPlotTable> table(MakeFeedPlotTable().release());
				m_roads->setTable([table](std::vector<SrvFeed::PlotRecord>& out, uint32_t& gen, uint32_t& w, uint32_t& h) {
					if(table)
						table->copy(out, gen, w, h);
				});
				// ticket 0979: the rubble stamps' silhouette from the route albedo, read on the producer's worker through the
				// decal pass's view (the install with the mods' folders, issue 4105); no install: the keep-outs alone
				if(!o.install.empty())
				{
					const std::wstring install = o.install;
					const std::vector<std::wstring> roots = ModFolders();
					m_roads->loadRubbleFrom([install, roots](const char* name, std::vector<uint8_t>& bytes, std::string& origin,
					                                         std::string& why) -> bool {
						c5r::gamefs::GameFiles fs;
						c5r::gamefs::GameFiles::Options fo;
						fo.extraLooseRoots = roots;
						c5r::Status st = fs.open(install, fo);
						if(st.ok() && !fs.exists(name))
							st = c5r::Status::fail(c5r::Err::NotFound, std::string(name) + " not in the install's index");
						if(st.ok())
							st = fs.read(name, bytes, &origin);
						if(!st.ok())
							return why = st.str(), false;
						return true;
					});
				}
				RNote("terrain scene: render_roadlayout=1: the server lays out the roads and railroads (FixRoadLayout, style (e)); the tap's "
				      "route curves dropped");
			}
		}
		else if(!o.roadLayout && m_roads)
		{
			m_roads.reset();
			if(CutOverlaySlot().roadsActive())
				CutOverlaySlot().setRoads(nullptr, nullptr);
			m_roadsCutSeen = 0;
			RNote("terrain scene: render_roadlayout=0: the decal tap's roads as they are");
		}
	}
	// ticket 5729: an overlay once switched in the running game keeps its pass (Scene::overlaysLive says why)
	m_arcOn = o.arc || m_arcKept;
	m_pathOn = o.path || m_pathKept;
	arcInit(dev, o, filesOk ? &files : nullptr);    // ticket 0199 part 2: the ranged-attack arc (render_arc)
	pathInit(dev, o, filesOk ? &files : nullptr);   // ticket 0300 part 2: the move-order path's models (render_path)
	publishOverlays(true);
	// epic 0454, ticket 4938: the extras' effective state once per Scene (SrvOptions(): the server's options file, the
	// offline player's defaults and --option), then their device (a failure is the extra's own line; it is off for the session)
	if(!m_extrasConfigured)
		configureExtras(SrvOptions(), o.fow != 0);
	if(m_extras)
		m_extras->initDevice(dev);
	if(m_haveGrid)
	{
		RNote("terrain: re-applying the kept field (%ux%u plots, load seq %u) on the new device", m_grid.mapW, m_grid.mapH, m_fieldLoadSeq);
		applyField(m_fieldTilePlots ? m_fieldTilePlots : wantTilePlots());
	}
	m_dirty = true;
	return st;
}

void Scene::releaseSource()
{
	if(m_res)
	{
		if(const c5r::bake::ResidencyStats* s = m_res->stats())
		{
			m_resPrev[0] += s->bakes;
			m_resPrev[1] += s->rebakes;
			m_resPrev[2] += s->failures;
			m_resPrev[3] += s->grayFrames;
			m_resPrev[4] += s->grayFramesAfterAhead;
		}
		m_resPrev[5] += m_res->plotsChanged;
		{   // issue 4105
			const DecalBakeCounters& d = m_res->decalCounters();
			m_decalPrev.sets += d.sets;
			m_decalPrev.setsRefused += d.setsRefused;
			m_decalPrev.changes += d.changes;
			m_decalPrev.changesAll += d.changesAll;
			m_decalPrev.changesSkipped += d.changesSkipped;
			m_decalPrev.raises += d.raises;
			m_decalPrev.bakesWithDecals += d.bakesWithDecals;
			m_decalPrev.decalsDrawn += d.decalsDrawn;
			m_decalPrev.bakesFailed += d.bakesFailed;
			m_decalPrev.namesResolved += d.namesResolved;
		}
		m_res->release();
	}
	m_res.reset();
}

void Scene::releaseDevice()
{
	if(!m_ovlJobs.empty())     // ticket 5801: passes being made on this device: thrown away, init makes them again
	{
		m_liveWorker->finishAll(this);
		m_ovlJobs.clear();
	}
	joinModelsJob(ModelsPollJob::kAtOther, false);   // ticket 5708 (R3): the model poll's job ends before the device goes
	joinUnitsJob(false);       // ticket 0711 (R3): a forked begin ends before the module loses its device
	raJoinAll();               // ticket 5554 (W6): a list's job ends before its context and targets go
	dropRecorded();            // ticket 0753 (J3): a recorded list and the deferred context go with the device
	for(RaList& l : m_ra)      // ticket 5553 (W1): the three contexts
		SafeRelease(l.ctx);
	m_raOn = false;
	m_raIn = RaInputs();       // ticket 5553: the values hold views of this device (not referenced)
	m_pathDepthPick = ScenePathDepth();
	if(m_units)                // epic 0375, issue 4454: the drawing renderer goes with the device (tables, allocator kept)
		m_units->setDevice(nullptr);
	if(m_models && !m_liveSameDevice)   // epic 0561, ticket 4875: the model renderer goes with the device (library, tap
		m_models->setDevice(nullptr);    // kept); ticket 5670: not at a live re-init on the same device (see applyLiveOptions)
	m_water.releaseDevice();   // issue 3607
	m_fow.releaseDevice();     // issue 3954 (the plot table and the install's outcome are kept)
	if(m_forest)               // epic 0431, ticket 4554 (records, layouts and decals kept)
		m_forest->releaseDevice();
	m_arcR.reset();            // ticket 0199 part 2 (the arrow record and its settings kept; the mesh is uploaded again)
	m_arcC.ready = false;
	if(m_extras)               // epic 0454, ticket 4938 (each extra's state kept; its geometry is uploaded again)
		m_extras->releaseDevice();
	m_pathR.reset();           // ticket 0300 part 2 (the models, the path and the instance list kept; uploaded again at init)
	m_pathC.ready = false;
	publishOverlays(false);    // ticket 5729: not ready from here; init sets the bits again
	SafeRelease(m_pathDepth);
	SafeRelease(m_pathDepthTex);
	m_ovl.reset();            // issue 3704: the reader's textures belong to this device
	m_shSrc.reset();           // issue 4308: the shadow reader's textures belong to this device
	m_shHave = false;
	m_shExternal = false;
	m_shPid = 0;
	m_lastShadow = c5t::Shadow();
	m_lastShHave = false;
	WaterSceneShadow(&m_water, nullptr, 0.0f, nullptr);
	m_unitShadow.reset();      // ticket 4785: its programs and targets belong to this device (made again at the next frame)
	m_unitShadowTried = false;
	if(m_ice)                  // issue 4308: the ice module (its source and the last good mesh are kept)
	{
		m_ice->release();
		delete m_ice;
		m_ice = nullptr;
	}
	m_iceReady = false;
	SafeRelease(m_iceWhite);
	SafeRelease(m_iceBlack);
	m_ovlHave = false;
	m_lastOverlay = c5t::Overlay();
	m_boundOverlay = c5t::Overlay();
	m_ovlResample.release();   // ticket 0674
	releaseSource();
	if(m_tap)
	{
		// the source's counters outlive it (device rebuilds, the totals line at the end)
		m_tapPrev[0] += m_tap->cacheOpened;
		m_tapPrev[1] += m_tap->cacheMissing;
		m_tapPrev[2] += m_tap->cacheRefused;
		m_tapPrev[3] += m_tap->manifestErrors;
		m_tapPrev[4] += m_tap->plotsChanged;
		m_tap->release();
	}
	m_tap.reset();
	if(m_r)
	{
		m_r->release();
		delete m_r;
		m_r = nullptr;
	}
	m_rInit = false;
	m_haveField = false;
	m_dev = nullptr;
}

uint32_t Scene::wantTilePlots() const
{
	if(m_opt.tilePlots)
		return (uint32_t)m_opt.tilePlots;
	if(m_res)
		return m_res->wantedTilePlots();   // issue 3308: the bake's tile, one plot
	VPShellBakeTap bt;
	if(m_hdr && SnapBlock(VPSHELL_BAKETAP(m_hdr), bt) && bt.state == VPBAKE_ACTIVE && bt.tilePlotsX == bt.tilePlotsY &&
	   bt.tilePlotsX >= 1 && bt.tilePlotsX <= c5t::kMaxTilePlots)
		return bt.tilePlotsX;
	return c5t::kDefaultTilePlots;
}

// Issue 4305: each terrain tile's style (t6 / t7) from the residency's art types, the same array its bake reads
// (srv_residency_source.h artTypes; the DLL's map = the field's rows - 4). False: no art types yet (the styles stay as
// they are: Generic after a new field) or setTileStyles refused them (LOUD).
static bool ApplyTileStyles(c5r::terrain::Renderer& r, const ResidencySource& res)
{
	const uint8_t* art = nullptr;
	uint32_t ax = 0, ay = 0;
	bool wrap = false;
	if(!res.artTypes(art, ax, ay, wrap))
		return false;
	const c5r::Status st = r.setTileStyles(art, ax, ay, wrap);
	if(!st.ok())
		RNote("LOUD: terrain: setTileStyles(%ux%u plots) failed: %s; the tiles keep their styles", ax, ay, st.str().c_str());
	return st.ok();
}

// Builds the renderer's tiles from the kept grid. Errors are logged and counted (the field is then not drawn).
bool Scene::applyField(uint32_t tilePlots)
{
	if(!m_rInit)
		return false;
	const int64_t q0 = Qpc();
	const c5r::Status st = m_r->setHeightField(m_grid, tilePlots);
	if(!st.ok())
	{
		fieldErrors++;
		m_haveField = false;
		RNote("LOUD: terrain: setHeightField(%ux%u plots, tile plots %u) failed: %s", m_grid.mapW, m_grid.mapH, tilePlots, st.str().c_str());
		return false;
	}
	const c5t::TileGrid tg = m_r->tileGrid();
	m_haveField = true;
	m_fieldTilePlots = tilePlots;
	m_dirty = true;
	const int64_t q1 = Qpc();   // epic 0465, ticket 4909: the parts' times (live-terrain.md 8.14)
	if(TileCacheSource* s = source())
		s->onField(m_dev, m_grid, tilePlots, m_fieldLoadSeq);
	const int64_t q2 = Qpc();
	if(m_res)   // issue 4305: the tile styles of the art types the residency's bake takes for this field
	{
		ApplyTileStyles(*m_r, *m_res);
		m_res->takeStylesChanged();
	}
	const int64_t q3 = Qpc();
	m_water.onField(m_grid, m_fieldLoadSeq);   // issue 3607
	const int64_t q4 = Qpc();
	if(m_forest)
		m_forest->onField(m_grid, m_fieldLoadSeq);   // epic 0431, ticket 4554
	const int64_t q5 = Qpc();
	if(m_farm)
	{   // epic 0528, ticket 4852: the decals' world rectangle (TDS+0x6C, (0, 0, samples - 1)) and the game's seed
		const float wr[4] = {0.0f, 0.0f, (float)m_grid.samplesX - 1.0f, (float)m_grid.samplesY - 1.0f};
		m_farm->setGameSeed(m_grid.mapSeed);
		m_farm->setCutFrame(m_grid.ox, m_grid.oy);   // ticket 4853: the footprint's frame for the forest's cut lookups
		m_farm->setPointFrame(m_grid.sx, m_grid.sy, m_grid.ox, m_grid.oy);   // ticket 0657: the EXE's world frame of the points
		m_farm->setFieldMargin(c5r::heightfield::marginLeft(m_grid.wrapX));   // ticket 5850: the margin columns of a map that does not wrap
		m_farm->setWorld(wr, m_fieldLoadSeq);
		// ticket 5660 (farm-fields-layout.md 20): the coast lines' seed, the hosted DLL's mapRandomSeed (as live terrain reads it,
		// srv_liveterrain_seed.cpp; a pure getter, read again here once per load); none in the test and tool builders
		uint32_t seed = 0;
		std::string why;
		const liveterrain::MapSeedFn seedFn = liveterrain::GetMapSeedSource();
		bool have = seedFn && seedFn(seed, why);
		if(!seedFn)
			why = "no map seed reader in this process";
		else if(have && !seed)
		{
			have = false;
			why = "the hosted DLL's mapRandomSeed is 0";
		}
		m_farm->setCoastSource(have, seed, m_grid.wrapX != 0, m_fieldLoadSeq, why);
	}
	if(m_roads)
	{   // ticket 4934: the same world rectangle, the plot grid's wrap and the cut grid's frame
		const float wr[4] = {0.0f, 0.0f, (float)m_grid.samplesX - 1.0f, (float)m_grid.samplesY - 1.0f};
		m_roads->setWorld(wr, m_fieldLoadSeq, m_grid.wrapX != 0, m_grid.ox, m_grid.oy);
	}
	RNote("terrain: field %ux%u plots (%ux%u samples, wrap %d, water z %.3f) as %ux%u tiles of %u plots in %.1f ms (setHeightField %.1f, "
	      "tile source %.1f, styles %.1f, water %.1f, trees %.1f, farm %.1f)",
	      m_grid.mapW, m_grid.mapH, m_grid.samplesX, m_grid.samplesY, (int)m_grid.wrapX, m_grid.waterZ, tg.tilesX, tg.tilesY, tilePlots,
	      QpcToMs(Qpc() - q0), QpcToMs(q1 - q0), QpcToMs(q2 - q1), QpcToMs(q3 - q2), QpcToMs(q4 - q3), QpcToMs(q5 - q4),
	      QpcToMs(Qpc() - q5));
	m_gridFrameLogged = -1;   // ticket 5701: the first frame on this field logs its kind again
	if(m_opt.factor2Grid)   // ticket 5701: the grid's one-time costs before the first frame drawn on this field
		warmFactor2Grid(nullptr, "the field");
	return true;
}

// Ticket 5701 (srv_render_scene.h): the factor-2 grid's warm-up. The camera looks straight down on the field's middle from
// 400 world units (30 degrees of view: a few tiles), the colour is the module's constant (no tile cache, no EXE pixel
// shader input needed: every tile in view is drawn), and each LOD level is drawn once at TessFactor 2 with the grid, so
// that each level's triangle list exists and the grid VS has been compiled and used. The renderer's LOD state is not
// moved (fixed levels), no GPU timing query is issued (o.gpuTiming false) and the target and depth buffer are this
// call's own, released at its end.
void Scene::warmFactor2Grid(ID3D11DeviceContext* ctx, const char* why)
{
	if(!m_rInit || !m_haveField || !m_dev || !m_r)
		return;
	raMay(m_ownTerrain, "Scene::warmFactor2Grid");   // ticket 5554 (W5): the render thread's, as applyField's setHeightField
	const int64_t q0 = Qpc();
	ID3D11DeviceContext* own = nullptr;
	if(!ctx)
	{
		m_dev->GetImmediateContext(&own);
		ctx = own;
	}
	const uint32_t kSide = 64;
	ID3D11Texture2D* tex = nullptr;
	ID3D11RenderTargetView* rtv = nullptr;
	ID3D11Texture2D* dtex = nullptr;
	ID3D11DepthStencilView* dsv = nullptr;
	D3D11_TEXTURE2D_DESC td = {};
	td.Width = td.Height = kSide;
	td.MipLevels = td.ArraySize = 1;
	td.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
	td.SampleDesc.Count = 1;
	td.Usage = D3D11_USAGE_DEFAULT;
	td.BindFlags = D3D11_BIND_RENDER_TARGET;
	D3D11_TEXTURE2D_DESC dd = td;
	dd.Format = DXGI_FORMAT_D32_FLOAT;
	dd.BindFlags = D3D11_BIND_DEPTH_STENCIL;
	std::string fail;
	if(!ctx)
		fail = "no device context";
	else if(FAILED(m_dev->CreateTexture2D(&td, nullptr, &tex)) || FAILED(m_dev->CreateRenderTargetView(tex, nullptr, &rtv)) ||
	        FAILED(m_dev->CreateTexture2D(&dd, nullptr, &dtex)) || FAILED(m_dev->CreateDepthStencilView(dtex, nullptr, &dsv)))
		fail = "its 64 x 64 target could not be made";
	uint32_t drawn = 0, levels = 0;
	if(fail.empty())
	{
		const float cx = (float)m_grid.samplesX * 0.5f * m_grid.sx - m_grid.ox;   // world = sample * s - o (terrain.cpp)
		const float cy = (float)m_grid.samplesY * 0.5f * m_grid.sy - m_grid.oy;
		const float height = 400.0f, nearZ = 1.0f, farZ = 3000.0f;
		c5t::Camera cam;
		const float v[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, -cx, -cy, -height, 1};
		const float ys = 1.0f / std::tan(15.0f * 3.14159265f / 180.0f);
		const float p[16] = {ys, 0, 0, 0, 0, ys, 0, 0, 0, 0, farZ / (nearZ - farZ), -1, 0, 0, nearZ * farZ / (nearZ - farZ), 0};
		memcpy(cam.view, v, sizeof(v));
		memcpy(cam.proj, p, sizeof(p));
		cam.width = cam.height = kSide;
		c5t::Options op;
		op.tessFactor = 2.0f;
		op.lodSubdiv = m_opt.lodSubdiv;
		op.tileD4 = (uint32_t)m_opt.tileD4;
		op.color = c5t::ColorSource::Constant;
		op.fallback = c5t::ColorSource::Constant;
		op.water = false;
		op.clearDepth = true;
		op.gpuTiming = false;
		op.factor2Grid = true;
		for(int l = 0; l <= c5t::kMaxLodLevel && fail.empty(); ++l)
		{
			op.lodLevel = l;
			c5t::FrameStats fs;
			const c5r::Status st = m_r->draw(ctx, rtv, dsv, cam, op, &fs);
			if(!st.ok())
				fail = "level " + std::to_string(l) + ": " + st.str();
			else if(fs.factor2Grid)
			{
				levels++;
				drawn += fs.tilesDrawn;
			}
		}
	}
	if(ctx && rtv)
		ctx->OMSetRenderTargets(0, nullptr, nullptr);   // nothing of this call stays bound (each frame binds its own targets)
	SafeRelease(dsv);
	SafeRelease(dtex);
	SafeRelease(rtv);
	SafeRelease(tex);
	if(own)
		own->Release();
	if(!fail.empty())
		RNote("LOUD: terrain: factor-2 grid: the warm-up after %s failed: %s; the first frame drawn with the grid makes what is "
		      "missing (ticket 5701)", why, fail.c_str());
	else
		RNote("terrain: factor-2 grid: warmed after %s in %.1f ms (%u of %d levels drawn with the grid, %u tiles; ticket 5701)", why,
		      QpcToMs(Qpc() - q0), levels, c5t::kMaxLodLevel + 1, drawn);
}

void Scene::writeTapAck(uint32_t loadSeq, uint32_t copySeq, int32_t result)
{
	VPShellTap* tap = VPSHELL_TAP(m_hdr);
	tap->ackServerPid = GetCurrentProcessId();
	InterlockedExchange((volatile LONG*)&tap->ackResult, result);
	// issue 3206: the DLL accepts an ack only when ackCopySeq == copySeq
	InterlockedExchange((volatile LONG*)&tap->ackCopySeq, (LONG)copySeq);
	MemoryBarrier();
	InterlockedExchange((volatile LONG*)&tap->ackLoadSeq, (LONG)loadSeq);   // written last
}

// The farm producer as o.farmfields wants it: made, or dropped with its footprints; as it is already: nothing made. In init,
// and at a load's field when the option changed for this load (ticket 5732; no device object hangs on it).
void Scene::farmInit(const SceneOptions& o)
{
	if(o.farmfields && !m_farm)
	{
		m_farm.reset(new FarmFieldsProducer());
		FarmFieldsOptions fo;
		fo.removeTapFarm = !o.farmKeepTap;
		fo.idsWaitMs = o.farmIdsWaitMs;
		fo.threaded = o.farmThreaded;
		{   // ticket 5670: [Extras] FixPillageAtOnce as the renderer's values in force give it (the start read until a live
			// revision; a live change makes this producer again, Scene::applyLiveOptions), not once per process
			const Vp64Opt::ExtraState pe = Vp64Opt::Extra(SrvLiveOptions::Render(nullptr, nullptr), Vp64Opt::kFixPillageAtOnce);
			fo.pillageAtOnce = pe.on ? 1 : 0;
			RNote("farmfields: [Extras] FixPillageAtOnce %s: a farm's fields %s (tickets 0891, 5670)", pe.on ? "on" : "off",
			      pe.on ? "follow its pillaged state at once" : "keep the look the load made, as stock");
		}
		m_farm->setOptions(fo);
		m_farm->loadFarmTypesFrom(o.install, ModFolders());   // farm_types.xml on the producer's worker
		if(!m_sectionName.empty())
			m_farm->setPointSection(m_sectionName);   // ticket 0657
		RNote("terrain scene: render_farmfields=1: the server lays out the farm fields (the tap's farm records %s)",
		      o.farmKeepTap ? "kept" : "dropped");
	}
	else if(!o.farmfields)
	{
		m_farm.reset();
		if(CutOverlaySlot().active())
			CutOverlaySlot().set(nullptr);   // ticket 4853: no footprints of the server's own
		m_farmCutSeen = 0;
		RNote("terrain scene: render_farmfields=0: the decal tap's farm fields as they are");
	}
}

// The tap block: a READY copy of a load not acknowledged yet is opened, checked, copied, closed and acknowledged
// (ackResult first, then ackLoadSeq), then its tiles are built (shell_server.cpp TapPoll).
void Scene::tapPoll()
{
	VPShellTap tb;
	if(!SnapBlock(VPSHELL_TAP(m_hdr), tb))
		return;
	if(tb.state != m_tapLoggedState)
	{
		RNote("terrain: tap block state %s (load seq %u, fail reason %u, %llu payload bytes, section '%.64ls')",
		      tb.state < 6 ? kTapStateNames[tb.state] : "?", tb.loadSeq, tb.failReason, (unsigned long long)tb.payloadBytes,
		      tb.sectionName);
		m_tapLoggedState = tb.state;
	}
	// Step 4 of the protocol (issue 3206): no field of the current load while the DLL's copy is gone: ask once per copy.
	if((tb.state == VPTAP_RELEASED || (tb.state == VPTAP_FAILED && tb.failReason == VPTAPF_ACK_TIMEOUT)) &&
	   !(m_haveGrid && m_fieldLoadSeq == tb.loadSeq) &&
	   !(m_tapRequested && m_tapRequestLoad == tb.loadSeq && m_tapRequestCopy == tb.copySeq))
	{
		VPShellCamera c2;
		if(SnapCamera(m_hdr, c2) && c2.gridValid == 1 && c2.gridSeq == tb.loadSeq)
		{
			const uint32_t r = (uint32_t)InterlockedIncrement((volatile LONG*)&VPSHELL_TAP(m_hdr)->requestSeq);
			m_tapRequested = true;
			m_tapRequestLoad = tb.loadSeq;
			m_tapRequestCopy = tb.copySeq;
			tapRequests++;
			RNote("terrain: tap of load seq %u is %s (copy %u) and this server has no field of it: new copy requested (requestSeq %u)",
			      tb.loadSeq, tb.state == VPTAP_RELEASED ? "RELEASED" : "FAILED ACK_TIMEOUT", tb.copySeq, r);
		}
	}
	if(tb.state != VPTAP_READY)
		return;
	if(m_tapAckedAny && tb.loadSeq == m_tapAcked && tb.copySeq == m_tapAckedCopy)
		return;
	const int64_t q0 = Qpc();
	int32_t result = TAPACK_OK;
	std::string why;
	tb.sectionName[63] = 0;
	VPShellCamera cam;
	const bool haveCam = SnapCamera(m_hdr, cam) && cam.gridValid == 1;
	if(haveCam && cam.gridSeq != tb.loadSeq)
	{
		result = TAPACK_STALE;
		why = "stale: the camera block's grid seq is " + std::to_string(cam.gridSeq) + ", the tap's load seq " + std::to_string(tb.loadSeq);
	}
	HANDLE h = nullptr;
	const uint8_t* view = nullptr;
	size_t size = 0;
	c5h::HeightGrid g;
	if(result == TAPACK_OK)
	{
		h = OpenFileMappingW(FILE_MAP_READ, FALSE, tb.sectionName);
		view = h ? (const uint8_t*)MapViewOfFile(h, FILE_MAP_READ, 0, 0, 0) : nullptr;
		if(!view)
		{
			const DWORD le = GetLastError();
			if(h)
				CloseHandle(h);
			h = nullptr;
			result = TAPACK_OPEN;
			why = "cannot open section '" + Narrow(tb.sectionName) + "' (error " + std::to_string(le) + ")";
		}
		else
		{
			MEMORY_BASIC_INFORMATION mbi = {};
			size = VirtualQuery(view, &mbi, sizeof(mbi)) ? mbi.RegionSize : 0;
		}
	}
	if(result == TAPACK_OK && (tb.payloadBytes > size || tb.payloadBytes < c5h::kTapHeaderSize))
	{
		result = (int32_t)c5r::Err::Truncated;
		why = "payload " + std::to_string(tb.payloadBytes) + " bytes, section view " + std::to_string(size) + " bytes";
	}
	if(result == TAPACK_OK && tb.fnv1a64)
	{
		const uint64_t hsh = Fnv1a64(view, (size_t)tb.payloadBytes);
		if(hsh != tb.fnv1a64)
		{
			result = TAPACK_HASH;
			char b[96];
			_snprintf_s(b, sizeof(b), _TRUNCATE, "FNV-1a 64 %016llX, the block says %016llX", (unsigned long long)hsh,
			            (unsigned long long)tb.fnv1a64);
			why = b;
		}
	}
	if(result == TAPACK_OK)
	{
		const c5r::Status st = c5h::readTap(view, (size_t)tb.payloadBytes, g);
		if(!st.ok())
		{
			result = (int32_t)st.code;
			why = st.str();
		}
		// epic 0301, issue 3904: the recorder's hand-off point, for a copy the checks below will accept (the same tests, made
		// before the unmap), with the payload cut to the tap's size
		else if(m_fieldSink && g.mapW == tb.mapW && g.mapH == tb.mapH && g.samplesX == tb.samplesX && g.samplesY == tb.samplesY &&
		        (!haveCam || (cam.samplesX == g.samplesX && cam.samplesY == g.samplesY)))
			m_fieldSink(m_fieldSinkCtx, tb.loadSeq, view, c5h::tapSize(g.mapW, g.mapH, !g.mat.empty()));
	}
	if(view)
		UnmapViewOfFile(view);
	if(h)
		CloseHandle(h);
	if(result == TAPACK_OK && (g.mapW != tb.mapW || g.mapH != tb.mapH || g.samplesX != tb.samplesX || g.samplesY != tb.samplesY))
	{
		result = (int32_t)c5r::Err::BadLayout;
		why = "map size: C5HF " + std::to_string(g.mapW) + "x" + std::to_string(g.mapH) + " plots, the tap block " +
		      std::to_string(tb.mapW) + "x" + std::to_string(tb.mapH) + " (samples " + std::to_string(tb.samplesX) + "x" +
		      std::to_string(tb.samplesY) + ")";
	}
	if(result == TAPACK_OK && haveCam && (cam.samplesX != g.samplesX || cam.samplesY != g.samplesY))
	{
		result = (int32_t)c5r::Err::BadLayout;
		why = "map size: C5HF " + std::to_string(g.samplesX) + "x" + std::to_string(g.samplesY) + " samples, the camera block's grid " +
		      std::to_string(cam.samplesX) + "x" + std::to_string(cam.samplesY);
	}
	writeTapAck(tb.loadSeq, tb.copySeq, result);   // the DLL may close its section now
	m_tapAckedAny = true;
	m_tapAcked = tb.loadSeq;
	m_tapAckedCopy = tb.copySeq;
	m_tapLastResult = result;
	if(result != TAPACK_OK)
	{
		tapErrors++;
		RNote("terrain: tap load seq %u refused (ackResult %d): %s", tb.loadSeq, result, why.c_str());
		return;
	}
	tapLoads++;
	RNote("terrain: tap load seq %u read: %ux%u plots, %llu bytes%s, copied and acknowledged in %.1f ms", tb.loadSeq, g.mapW, g.mapH,
	      (unsigned long long)tb.payloadBytes, tb.fnv1a64 ? ", hash ok" : ", no hash", QpcToMs(Qpc() - q0));
	liveTerrainJoin();   // epic 0465, ticket 4909: a live apply's page worker reads m_grid until it ends
	m_grid = std::move(g);
	m_haveGrid = true;
	m_wonderDirty = m_wonderOn;   // ticket 5512: the corner heights from the new field
	m_fieldLoadSeq = tb.loadSeq;
	if(m_nextLoad && m_nextLoad(m_opt))   // ticket 5732: the options that count from this load, before anything reads the field
	{
		farmInit(m_opt);
		m_farmRejoin = m_farmRejoin || !m_opt.farmfields;   // paid by farmRejoinStep
	}
	applyField(wantTilePlots());
}

const char* Scene::pollPartName(int i)
{
	static const char* const kNames[kPpCount] = {"units",   "tap",     "water", "overlay", "decal",   "shadow",       "ice",  "forest",
	                                             "forest_decal", "roads", "farm", "models",  "residency", "live_terrain", "tiles"};
	return i >= 0 && i < kPpCount ? kNames[i] : "?";
}

void Scene::resetPollSplit()   // ticket 5226
{
	for(double& v : m_pollMs)
		v = 0;
	if(m_models)
	{
		if(m_modelsJob.inFlight())
			m_modelsResetOwed = true;   // ticket 5708: applied after the job's join (the job's own poll split goes with it)
		else
			m_models->resetPollSplit();
	}
}

void Scene::modelsPollSplitText(char* out, size_t n) const   // ticket 5226
{
	if(!n)
		return;
	out[0] = 0;
	if(m_models && !m_modelsJob.inFlight())   // ticket 5708: nothing while the poll's job owns the module (log only)
		m_models->pollSplitText(out, n);
}

void Scene::modelsFrameSplitText(double stageMs, char* out, size_t n) const   // ticket 5538
{
	if(!n)
		return;
	out[0] = 0;
	if(m_models && !m_modelsJob.inFlight())   // ticket 5708: nothing while the poll's job owns the module (log only)
		m_models->frameSplitText(stageMs, out, n);
}

namespace {
// ticket 5226: one Qpc a step of Scene::poll, the time since the step before added to its part
struct PollLap
{
	double* ms;
	int64_t t;
	explicit PollLap(double* m) : ms(m), t(Qpc()) {}
	void mark(int part)
	{
		const int64_t n = Qpc();
		ms[part] += QpcToMs(n - t);
		t = n;
	}
};
}  // namespace

void Scene::poll()
{
	PollLap lap(m_pollMs);   // ticket 5226
	if(m_units)   // epic 0375, issue 4454: the unit database's generation, the pre-check's end
	{
		m_units->poll();
		// epic 0040, issue 4753: a readiness lost between frames clears the unit bit at once; the loss bound (D125's step)
		if(m_unitsMode)
			m_unitsMode->onPoll(m_units->ready(), Qpc());
		unitsLiveStep();   // ticket 5730: nothing without a switch
		if(m_units->takeOpened())   // ticket 5801: what was read for a switch is in force: a frame with it
			m_dirty = true;
	}
	overlaysPoll();   // ticket 5801: nothing without a switch
	lap.mark(kPpUnits);
	if(!m_hdr)
	{
		// epic 0301, issue 3903: the offline player's form (no section, the inputs from a bundle): the overlay source and
		// the residency's redraw flag only. server.exe always attaches, so its path below is unchanged.
		overlayPoll();
		shadowPoll();   // issue 4308 (the player's sources)
		icePoll();
		if(m_forest && m_forest->poll())   // epic 0431, ticket 4554: the published feature ids
			m_dirty = true;
		forestDecalPoll();
		roadsDecalPoll();  // ticket 4934 (before the farm: roads -> farm -> forest)
		farmDecalPoll();   // epic 0528, ticket 4852
		if(m_models && modelsJoined()->poll(Qpc()))   // ticket 4875: the layer's open (the player's frames come by loadImage)
			m_dirty = true;
		if(m_rInit && m_res && m_res->takeVisibleChanged())
			m_dirty = true;
		if(m_rInit && m_res && m_haveField && m_res->takeStylesChanged() && ApplyTileStyles(*m_r, *m_res))   // issue 4305
			m_dirty = true;
		return;
	}
	tapPoll();
	lap.mark(kPpTap);   // ticket 5226: each step's time (pollSplit)
	m_water.poll();   // issue 3607: the water tap (acked in every mode)
	lap.mark(kPpWater);
	overlayPoll();    // issue 3704
	lap.mark(kPpOverlay);
	decalPoll();      // issue 4105
	lap.mark(kPpDecal);
	shadowPoll();     // issue 4308
	lap.mark(kPpShadow);
	icePoll();
	lap.mark(kPpIce);
	if(m_forest)   // epic 0431, ticket 4554: the cut tap's reader for this EXE (ticket 4553), the published feature ids
	{
		m_forest->setExePid(exePid());
		if(m_forest->poll())
			m_dirty = true;
	}
	lap.mark(kPpForest);
	forestDecalPoll();
	lap.mark(kPpForestDecal);
	roadsDecalPoll();  // ticket 4934
	lap.mark(kPpRoads);
	farmDecalPoll();   // epic 0528, ticket 4852
	lap.mark(kPpFarm);
	if(m_models)       // epic 0561, ticket 4875: the model tap for this EXE, the identity set, the model bits
	{
		joinModelsJob(ModelsPollJob::kAtFork, true);   // ticket 5708: a job of an earlier pass still in flight
		wonderWorldPoll();   // ticket 5512: nothing with WonderPlacement off
		wonderGroundPoll();  // ticket 5885: the moved wonders' painted ground (nothing with WonderPlacement never on)
		wonderCutPoll();     // ticket 5887: and their tree clearing (nothing with WonderPlacement never on)
		m_models->setExePid(exePid());
		modelsPollStep();    // ticket 5708: inline, or forked as the poll's job
	}
	lap.mark(kPpModels);
	if(!m_rInit)
		return;
	if(m_res)
	{
		// issue 3308: the residency's visible tile got its cache in idle(): draw again with the last camera
		if(m_res->takeVisibleChanged())
			m_dirty = true;
		// issue 4305: the art types changed after the field (a table that came later, a new load's): the styles again
		if(m_haveField && m_res->takeStylesChanged() && ApplyTileStyles(*m_r, *m_res))
			m_dirty = true;
		lap.mark(kPpResidency);
		liveTerrainStep();   // epic 0465, ticket 4907: live terrain (srv_liveterrain_scene.cpp)
		lap.mark(kPpLiveTerrain);
		return;
	}
	if(!m_tap)
		return;
	if(m_tap->poll(*m_r))
		m_dirty = true;
	lap.mark(kPpTiles);
	// issue 3306: the source asks for another tile size (srv_tile_source.h wantedTilePlots); rebuild from the kept field,
	// then let the source apply what it waited for in the same iteration. A fixed render_tile_plots is never overridden.
	const uint32_t want = m_tap->wantedTilePlots();
	if(want && want != m_fieldTilePlots && !m_opt.tilePlots && m_haveGrid && m_haveField)
	{
		if(applyField(want) && m_tap->poll(*m_r))
			m_dirty = true;
	}
}

bool Scene::decide(SceneFrame& out)
{
	if(!m_hdr)
		return false;
	VPShellCamera c;
	const bool got = SnapCamera(m_hdr, c);
	const int64_t pc = InterlockedCompareExchange64(&VPSHELL_CAMERA(m_hdr)->presentCount, 0, 0);
	int st = TS_NO_CAMERA;
	m_notMapStamp = -1;
	if(got)
	{
		if(c.seq != m_lastCamSeq)
		{
			m_lastCamSeq = c.seq;
			camBlocksTotal++;
			m_blocksSec++;
		}
		float rot = 0, trans = 0, wrapErr = 0;
		const int64_t lag = pc - c.frameStamp;
		if(lag > m_opt.staleFrames)
			st = TS_STALE;
		else if(c.status != VPCAM_OK)
		{
			st = TS_HIDDEN;
			// ticket 5806: the strategic view over the map whose field and camera we hold (not another load's)
			if(c.status == VPCAM_NOT_MAP && m_haveCam && m_haveField && c.gridValid == 1 && c.gridSeq == m_cam.gridSeq &&
			   (!m_fieldLoadSeq || c.gridSeq == m_fieldLoadSeq))
				m_notMapStamp = c.frameStamp;
		}
		else if(!ServerConsistent(c, rot, trans, wrapErr))
		{
			st = TS_SRV_INCONSISTENT;
			if(m_state != TS_SRV_INCONSISTENT)
				RNote("terrain: camera block says OK but fails the server's own check: rot %.2e trans %.3f wrap %.3f views %u (frame %lld)",
				      rot, trans, wrapErr, c.numViews, (long long)c.frameStamp);
		}
		else
		{
			st = TS_OK;
			m_cam = c;
			m_haveCam = true;
		}
	}
	else if(m_haveCam)
		st = m_state;   // torn snapshot: keep the state for one iteration
	if(st == TS_OK && !m_haveField)
		st = TS_NO_FIELD;
	// a field from the tap belongs to one load: once the camera block's grid is another load's (map change), the old
	// field is not drawn until the new load's tap arrives
	if(st == TS_OK && m_fieldLoadSeq && m_cam.gridValid == 1 && m_cam.gridSeq != m_fieldLoadSeq)
		st = TS_NO_FIELD;
	// ticket 0691 (cand4's hang, 2026-11-23): a camera refused for the field is HELD (reported to the composite, which does
	// not wait for it): the new load's field comes from the composite's tap only after more EXE Presents (its reload gate:
	// 30 with the camera OK), which an exact lockstep wait for this frame would never let happen
	m_fieldHoldFrame = (st == TS_NO_FIELD && m_haveCam && m_cam.frameStamp > 0) ? m_cam.frameStamp : 0;
	// presents the game showed with a kept (old) frame
	if(m_lastPc >= 0 && pc > m_lastPc && (st == TS_STALE || st == TS_HIDDEN || st == TS_SRV_INCONSISTENT))
	{
		const int64_t d = pc - m_lastPc;
		if(st == TS_STALE)
		{
			staleTotal += d;
			m_staleSec += (int)d;
		}
		else
		{
			hiddenTotal += d;
			m_hiddenSec += (int)d;
		}
	}
	m_lastPc = pc;
	if(st != m_state)
	{
		RNote("terrain: state %s -> %s (camera status %s, present %lld, block frame %lld, seq %u)", m_state < 0 ? "-" : kTsNames[m_state],
		      kTsNames[st], got ? VPCamStatusName(c.status) : "-", (long long)pc, got ? (long long)c.frameStamp : -1LL, got ? c.seq : 0);
		m_state = st;
	}
	if(st != TS_OK)
		return false;
	unseenLine();
	// ticket 5708: a redraw of the camera already drawn is decided by m_dirty, which the model poll's job may still set: join
	// it first (a new camera is drawn whatever m_dirty says, so its pass does not wait here)
	if(m_cam.frameStamp == m_lastDrawnStamp && !m_dirty && m_modelsJob.inFlight())
		joinModelsJob(ModelsPollJob::kAtDecide, true);
	if(m_cam.frameStamp == m_lastDrawnStamp && !m_dirty)
		return false;
	{   // issue 3954: the fog holds the frame until it can be drawn; never a game frame without it (srv_fow_scene.h admit)
		const OverlayTapReader::State os = m_ovl ? m_ovl->state() : OverlayTapReader::State::Absent;
		m_fow.setExePid(exePid());   // ticket 0339: the mask handed to the EXE's model draws (srv_fow_mask_pub.h)
		if(!m_fow.admit(m_cam, m_grid.mapW, m_grid.mapH, m_grid.wrapX, m_ovl ? &os : nullptr, m_ovlHave ? &m_ovlFrame : nullptr, QpcToMs(Qpc())))
		{
			if(m_res && m_rInit)   // ticket 0424: Scene::idle bakes this held camera's visible set (srv_residency_source.h)
				m_res->noteHeldView(m_cam);
			return false;
		}
	}
	out.cam = m_cam;
	out.frameId = m_cam.frameStamp;
	return true;
}

// epic 0375, issue 4454: the unit scene's camera of a draw
static srvunits::UnitsCamera UnitsCameraOf(const SceneFrame& f)
{
	srvunits::UnitsCamera uc;
	memcpy(uc.view, f.cam.view[0], sizeof(uc.view));
	memcpy(uc.proj, f.cam.proj, sizeof(uc.proj));
	memcpy(uc.camWorld, f.cam.camWorld, sizeof(uc.camWorld));
	uc.wrapPeriod = f.cam.wrapPeriod;
	uc.frameId = f.frameId;
	uc.nowMs = f.nowMs;
	// ticket 5819: a leader's screen; in a network game the EXE does not hold the game behind it: there nothing stands
	uc.noWorld = (f.cam.flags & VPCAM_FLAG_NO_WORLD) != 0 && !SrvLiveOptions::RenderNetworkGame();
	return uc;
}

bool Scene::closeUnseen(double nowMs)
{
	if(m_notMapStamp <= (std::max)(m_lastDrawnStamp, m_unseenStamp) || !m_units || !m_haveGrid || !m_units->fightWaits())
		return false;
	SceneFrame f;
	f.cam = m_cam;
	f.cam.flags &= ~VPCAM_FLAG_NO_WORLD;   // ticket 5819: the last map camera may be a leader's screen's
	f.frameId = m_notMapStamp;
	f.nowMs = nowMs;
	const int64_t t0 = Qpc();
	handFog();
	if(!m_units->closeUnseen(UnitsCameraOf(f), &m_grid))
		return false;
	const double ms = QpcToMs(Qpc() - t0);
	if(!m_unseenN++)
		m_unseenFirst = f.frameId;
	m_unseenStamp = f.frameId;
	m_unseenMs += ms;
	m_unseenMaxMs = (std::max)(m_unseenMaxMs, ms);
	return true;
}

// the stretch's one line, when the map is back
void Scene::unseenLine()
{
	if(!m_unseenN)
		return;
	RNote("units: the strategic view with a fight open: %lld frames closed without a picture (%lld-%lld), %.2f ms each, at most %.2f (ticket 5806)",
	      (long long)m_unseenN, (long long)m_unseenFirst, (long long)m_unseenStamp, m_unseenMs / (double)m_unseenN, m_unseenMaxMs);
	m_unseenN = 0;
	m_unseenMs = m_unseenMaxMs = 0;
}

c5r::Status Scene::draw(ID3D11DeviceContext* ctx, ID3D11RenderTargetView* rtv, ID3D11DepthStencilView* dsv, uint32_t w, uint32_t h,
                        const SceneFrame& f, c5t::FrameStats& fs)
{
	if(!m_rInit)
		return c5r::Status::fail(c5r::Err::NotFound, "renderer not initialised");
	// ticket 0711 (J1): the units' begin forked once the camera is fixed: by the host right after decide(), else here (the
	// players, a recording host: the same fork and join, R8); joined before the units' first use below, and on every return
	// of this draw by the guard (R3; its join does not throw)
	if(m_unitsForked && (m_unitsForkFrame != f.frameId || !(m_unitsForkNowMs == f.nowMs)) && !m_unitsForkMismatchSaid)
	{
		m_unitsForkMismatchSaid = true;
		RNote("LOUD: frame jobs: the units' begin was forked for frame %lld (clock %.3f) but frame %lld (clock %.3f) is drawn: the "
		      "fork's camera is used (ticket 0711; said once)",
		      (long long)m_unitsForkFrame, m_unitsForkNowMs, (long long)f.frameId, f.nowMs);
	}
	if(!m_unitsForked)
		forkFrameJobs(f);
	m_unitsOurs = unitsFrameIsOurs(f.frameId);   // ticket 5730: one answer for the frame's reflection, scene pass and particles
	struct JoinAtEnd
	{
		Scene& s;
		~JoinAtEnd()
		{
			s.raJoinAll();      // ticket 5554 (W6): every list's job joined before anything is released (no rethrow here)
			s.dropRecorded();   // ticket 0753: a list recorded ahead whose place this draw did not reach (counted)
			s.joinUnitsJob(false);
		}
	} joinAtEnd{*this};
	m_renderThread = GetCurrentThreadId();   // ticket 5554 (the TEST lines say which thread recorded)
	m_drawHeadTicks = m_drawMidTicks = m_raRecordTicks = 0;
	m_raPassDraw0 = RaPassDrawTicks();
	m_raExecFrameMs = m_raRecordFrameMs = 0;
	m_raRecording = false;      // ticket 5553 (set by this draw's record point)
	m_pathDepthAhead = false;   // ticket 0753 (set again by this draw's record ahead)
	m_pathDepthPick = ScenePathDepth();
	if(TileCacheSource* src = source())
	{
		ViewInfo vi;
		vi.frameId = f.frameId;
		memcpy(vi.camWorld, f.cam.camWorld, sizeof(vi.camWorld));
		memcpy(vi.view, f.cam.view[0], sizeof(vi.view));
		memcpy(vi.proj, f.cam.proj, sizeof(vi.proj));
		vi.width = w;
		vi.height = h;
		vi.readQpc = f.cam.readQpc;   // ticket 5831
		// the tap's budget as before (2 ms); the residency's from render_bake_budget_ms (shell_server's --bake-pump-ms)
		vppacing::StageScope pace(vppacing::kStPreDraw, &Qpc);   // ticket 0688: the pre-draw bakes and copies
		src->beforeDraw(ctx, *m_r, vi, m_res ? m_res->budgetMs() : 2.0);
	}
	c5t::Camera cam;
	memcpy(cam.view, f.cam.view[0], sizeof(cam.view));
	memcpy(cam.proj, f.cam.proj, sizeof(cam.proj));
	memcpy(cam.camWorld, f.cam.camWorld, sizeof(cam.camWorld));
	cam.width = w;
	cam.height = h;   // the target; the projection maps the EXE's back buffer onto it
	c5t::Options op;
	op.pass = m_opt.pass;
	op.tessFactor = (float)m_opt.tess;
	op.lodSubdiv = m_opt.lodSubdiv;   // ticket 5676: the player's BicubicTerrainTessSubdiv (server.exe), else 2
	op.factor2Grid = m_opt.factor2Grid;   // ticket 5701: [Renderer] TerrainFactor2Grid (the record ahead's T copies op)
	op.tileD4 = (uint32_t)m_opt.tileD4;
	// issue 0191: the EXE's LOD (c5r::terrain kLodExe, the default) scales by the EXE's back-buffer width [0x301056C]: the
	// camera block's viewport width (D3DVIEWPORT9 0x2DD1FB8, back-buffer pixels) [I that the two are equal], else the target's
	op.lodWidth = f.cam.vpW ? f.cam.vpW : w;
	op.color = m_opt.color;
	op.fallback = m_opt.fallback;
	op.constantRgba = m_opt.constantRgba;
	// issue 3607: the module's water, or the placeholder plane when it cannot draw (the reason logged once per load)
	// epic 0301, issue 3903: the clock passed in (SceneFrame::nowMs); negative = the wall clock, read here as before
	const bool waterDraws = m_water.decide(f.cam, f.nowMs >= 0 ? f.nowMs : QpcToMs(Qpc()));
	op.water = m_water.placeholder();
	op.clearRgba = 0;
	op.clearDepth = true;
	// issue 3704: the overlay pair of decision 2 (i), each wrap copy with its EXE view's matrix
	if(m_ovlHave)
	{
		OverlayCopies oc;
		std::string why;
		if(OverlayCopiesFromFrame(m_ovlFrame, f.cam.wrapPeriod, oc, why))
		{
			op.overlay.srv = m_ovlFrame.srv;
			memcpy(op.overlay.proj, oc.proj, sizeof(op.overlay.proj));
			ovlDerivedCopies += (oc.fromExe[0] ? 0 : 1) + (oc.fromExe[2] ? 0 : 1);
			// ticket 0793: every received overlay into the whole-map history (view 0's window as the EXE wrote it; the map
			// keyed by the camera block's world box, wrap and grid seq), read by the move below on a camera-window frame
			if(m_ovlHistOn && m_ovlFrame.srv && m_fow.state() != FowScene::kOff && m_fow.maskWindowCamera())
			{
				c5r::fow::OverlayWorld hw;
				hw.x0 = f.cam.aabbMin[0];
				hw.x1 = f.cam.aabbMax[0];
				hw.y0 = f.cam.aabbMin[1];
				hw.y1 = f.cam.aabbMax[1];
				hw.wrapPeriod = f.cam.wrapX && std::isfinite(f.cam.wrapPeriod) && f.cam.wrapPeriod > 0 ? f.cam.wrapPeriod : 0.0;
				hw.key = f.cam.gridSeq;
				ovlHistOffers++;
				const bool noWorld = !(std::isfinite(hw.x0) && std::isfinite(hw.x1) && std::isfinite(hw.y0) && std::isfinite(hw.y1) &&
				                       hw.x1 > hw.x0 && hw.y1 > hw.y0);
				const c5r::Status hs = noWorld ? c5r::Status::fail(c5r::Err::BadLayout, "no world box in the camera block")
				                               : m_ovlResample.remember(ctx, m_ovlFrame.srv, oc.proj[1], hw, m_ovlFrame.generation);
				if(!hs.ok())
				{
					ovlHistFails++;
					if(hs.str() != m_ovlHistLastErr)
						RNote("%soverlay history: overlay of generation %u not kept (%lld so far): %s; the leading edge of a camera-window "
						      "frame stays transparent where the pair does not reach (ticket 0793)",
						      noWorld ? "" : "LOUD: ", m_ovlFrame.generation, (long long)ovlHistFails, hs.str().c_str());
					m_ovlHistLastErr = hs.str();
				}
				else
					m_ovlHistLastErr.clear();
			}
			ovlUnmatchedViews += oc.unmatchedViews;
			if(oc.unmatchedViews && m_ovlLastBad != "unmatched")
				RNote("LOUD: overlay: %u of %u EXE views fit no wrap copy (generation %u, wrap period %.3f): drawn with view 0's matrix moved",
				      oc.unmatchedViews, m_ovlFrame.numViews, m_ovlFrame.generation, f.cam.wrapPeriod);
			m_ovlLastBad = oc.unmatchedViews ? "unmatched" : "";
		}
		else
		{
			ovlBadPairs++;
			if(why != m_ovlLastBad)
				RNote("LOUD: overlay: pair of generation %u not bound: %s (frame drawn without the overlay; %lld so far)", m_ovlFrame.generation,
				      why.c_str(), (long long)ovlBadPairs);
			m_ovlLastBad = why;
		}
	}
	m_lastOverlay = op.overlay;   // the received pair (the recorder writes it; ticket 0674 keeps it so)
	// issue 3954: the fog's mask of this frame (rebuilt when the fog or the pair changed) as water and river t10 and, with
	// the cloud base and FOWAnim, as the terrain's c5t::Options::fow (3953's t4 / t5 / FOWAnim; fog-of-war.md 7.4). The mask
	// is placed by the overlay's window: the bound pair's copy matrices, else (the tap lost or stale) the fog's kept pair's.
	// Ticket 0674 (pan-coherence.md 3): on a frame whose mask window was made from camera N (its view left the pair's window)
	// the readers that share one matrix for the overlay and the mask (terrain t1 / t4, water and river t9 / t10, the trees)
	// take that window, and the overlay of frame N-1 is moved into it (c5r::fow::OverlayResampler, view 0's two windows;
	// where the pair's window does not reach, ticket 0793's history of earlier overlays where it holds the ground, else
	// transparent); a failed move binds no overlay for that frame (counted, LOUD
	// once per reason). The water's overlay is set after this block so that it gets the same window.
	{
		// epic 0301, issue 3911 (MC #1450): the clock passed in (SceneFrame::nowMs, as the water's above); negative = the wall
		// clock, read here as before
		const int paceBefore = vppacing::PassMark(vppacing::kStFog, &Qpc);   // ticket 0688
		ID3D11ShaderResourceView* fowMask = m_fow.beforeWorld(ctx, f.cam, m_ovlHave ? &m_ovlFrame : nullptr, f.nowMs >= 0 ? f.nowMs : QpcToMs(Qpc()),
		                                                      m_haveGrid ? &m_grid : nullptr);
		vppacing::PassMark(paceBefore, &Qpc);
		const FowTerrainInputs& fi = m_fow.terrainInputs();
		m_drawFog = fi;   // ticket 5554: the models' fog inputs of this frame (modelsFrameTextures), before any job owns the fog
		bool fowPlaced = false;
		if(fi.on && fi.cameraWindow)
		{
			OverlayFrame win;
			win.numViews = fi.windowViews;
			memcpy(win.overlayProj, fi.windowProj, sizeof(win.overlayProj));
			OverlayCopies oc;
			std::string why;
			if(OverlayCopiesFromFrame(win, f.cam.wrapPeriod, oc, why))
			{
				ID3D11ShaderResourceView* moved = nullptr;
				if(op.overlay.srv)
				{
					const c5r::Status rs = m_ovlResample.resample(ctx, op.overlay.srv, op.overlay.proj[1], oc.proj[1]);
					if(rs.ok())
					{
						moved = m_ovlResample.srv();
						ovlResampled++;
						m_ovlResampleSec++;
						m_ovlResampleLastErr.clear();
					}
					else
					{
						ovlResampleFails++;
						if(rs.str() != m_ovlResampleLastErr)
							RNote("LOUD: overlay: the move into the fog's camera window failed (frame %lld, %lld so far): %s; drawn without the "
							      "overlay this frame, the fog's mask placed by its window (ticket 0674)",
							      (long long)f.frameId, (long long)ovlResampleFails, rs.str().c_str());
						m_ovlResampleLastErr = rs.str();
					}
				}
				else
					ovlCamWinNoOverlay++;
				op.overlay.srv = moved;
				memcpy(op.overlay.proj, oc.proj, sizeof(op.overlay.proj));
				fowPlaced = true;
			}
		}
		if(fowPlaced)
		{
			// ticket 0674: placed by the camera window above
		}
		else if(fi.on && op.overlay.srv)
			fowPlaced = true;
		else if(fi.on)
		{
			OverlayFrame kept;
			OverlayCopies oc;
			std::string why;
			if(m_fow.keptPair(kept) && OverlayCopiesFromFrame(kept, f.cam.wrapPeriod, oc, why))
			{
				memcpy(op.overlay.proj, oc.proj, sizeof(op.overlay.proj));   // t1 stays the transparent default
				fowPlaced = true;
			}
		}
		if(fi.on && fowPlaced)
		{
			op.fow.enabled = true;
			op.fow.mask = fi.mask;
			op.fow.cloudBase = fi.cloudBase;
			memcpy(op.fow.anim, fi.fowAnim, sizeof(op.fow.anim));
		}
		WaterSceneFow(&m_water, fowPlaced ? fowMask : nullptr, fowPlaced ? op.overlay.proj : nullptr);
	}
	m_boundOverlay = op.overlay;   // ticket 0674
	WaterSceneOverlay(&m_water, op.overlay.srv, op.overlay.proj);
	// issue 4308: the shadow triple of this frame (texels, matrices and strength of one EXE frame) for the terrain and the
	// water; quality 0 (no texture) = the modules' no-shadow path with strength 0
	m_lastShHave = false;
	if(m_shHave)
	{
		if(m_shFrame.srv)
		{
			ShadowCopies sc;
			std::string why;
			if(ShadowCopiesFromFrame(m_shFrame, f.cam.wrapPeriod, sc, why))
			{
				op.shadow.srv = m_shFrame.srv;
				op.shadow.strength = m_shFrame.strength;
				memcpy(op.shadow.matrix, sc.matrix, sizeof(op.shadow.matrix));
				m_shc.derivedCopies += (sc.fromExe[0] ? 0 : 1) + (sc.fromExe[2] ? 0 : 1);
				m_shc.unmatchedViews += sc.unmatchedViews;
				if(sc.unmatchedViews && m_shLastBad != "unmatched")
					RNote("LOUD: shadow: %u of %u EXE views fit no wrap copy (generation %u, wrap period %.3f): drawn with view 0's matrix moved",
					      sc.unmatchedViews, m_shFrame.numViews, m_shFrame.generation, f.cam.wrapPeriod);
				m_shLastBad = sc.unmatchedViews ? "unmatched" : "";
				m_lastShHave = true;
			}
			else
			{
				m_shc.badTriples++;
				if(why != m_shLastBad)
					RNote("LOUD: shadow: triple of generation %u not bound: %s (frame drawn without the shadow; %lld so far)", m_shFrame.generation,
					      why.c_str(), (long long)m_shc.badTriples);
				m_shLastBad = why;
			}
		}
		else
			m_lastShHave = true;   // quality 0
	}
	if(m_lastShHave)
	{
		m_lastShFrame = m_shFrame;
		WaterSceneShadow(&m_water, op.shadow.srv, op.shadow.srv ? op.shadow.strength : 0.0f, op.shadow.matrix);
	}
	else
		WaterSceneShadow(&m_water, nullptr, 0.0f, nullptr);
	m_lastShadow = op.shadow;
	// issue 4308: the ice's inputs of this frame (drawn by IceHook at its place below)
	m_iceWanted = false;
	m_iceDrawnFrame = false;
	if(m_opt.ice && m_iceReady && m_ice->hasMesh() && m_haveGrid)
	{
		c5r::ice::FrameInputs& ii = m_iceIn;
		ii = c5r::ice::FrameInputs();
		ii.cam = cam;
		memcpy(ii.overlayProj, op.overlay.proj[1], sizeof(ii.overlayProj));
		const FowTerrainInputs& fi2 = m_fow.terrainInputs();
		if(op.fow.enabled)
		{
			ii.fowMask = op.fow.mask;
			ii.cloudBase = op.fow.cloudBase;
			memcpy(ii.fowAnim, op.fow.anim, sizeof(ii.fowAnim));
		}
		else
		{   // the terrain's fog-off picture: the mask visible, no cloud
			ii.fowMask = m_iceWhite;
			ii.cloudBase = m_iceBlack;
			memcpy(ii.fowAnim, fi2.fowAnim, sizeof(ii.fowAnim));
		}
		const c5r::water::World wd = c5r::water::worldFromGrid(m_grid);
		ii.worldWidth = wd.width;
		ii.wrapX = m_grid.wrapX && wd.width > 0;
		ii.fogRamp = m_r->fogRamp();
		ii.fowLut = m_r->fowLut(0);   // [0xD90E60]: the Generic TerrainFOW volume
		m_iceWanted = true;
	}
	// epic 0042, ticket 4785: the server's units cast into the tapped map before the terrain and the water sample it (the
	// units' frame begun here when the step runs)
	// ticket 0707: the units' frame begun here (plot copies, beginFrame) and their cast into the shadow map count to the
	// `units` mark, as when the units are begun below; `terrain` holds only the clear and the terrain draw (pan-coherence.md
	// 5.12: the begin was 70-80 % of the `terrain` stage on the laptop)
	vppacing::PassMark(vppacing::kStUnits, &Qpc);   // ticket 0688: the layers' marks (the host's pass; none offline)
	if(const vppacing::PassTimer* pt = vppacing::CurrentPass())   // ticket 0711: the draw stage's head (drawHeadTicks)
		m_drawHeadTicks = pt->t[vppacing::kStDraw];
	// ticket 0753 (J3, research/07 architect-2026-11-25-frame-gap-route.md 5): while the units' job is in flight (its join is
	// in unitShadowStep or, without the shadow step, before the reflection pass below), the draw stage's end is recorded into
	// a command list on this thread; drawEnd executes it at the stage's place. Its CPU inputs are final here (the fog's after
	// beforeWorld above, the path's from the feed before decide; pan-coherence.md 5.20's table)
	// Step 2 (5.20.3): before it, the terrain draw and the middle stretch (arc, extras, the path's depth copy, forest) into
	// two lists, with the Options the shadow step will produce; checked after the step
	// Ticket 5560: this draw's request is cleared here, before the record point, not after the terrain's place: the recorded
	// arc (growing) and path (destination ring turning) set m_dirty for the next frame inside recordAhead, and a clear after
	// it lost that request, so a still camera stopped drawing them (pan-coherence.md 5.20.10). Nothing between here and the
	// terrain's place sets it otherwise (the feeds and polls run outside the draw).
	m_dirty = false;
	if(m_raOn)
		recordAhead(rtv, dsv, w, h, f, cam, op);
	const bool unitsBegun = unitShadowStep(ctx, f, op);
	// ticket 5547 (5529's module, landmarks/srv_wonder_shadow.h; research/05 wonder-placement.md 7.10): [Extras]
	// WonderPlacement's moved wonders take their shadow along (the stock spot's subtracted, the moved spot's added, by the
	// EXE's own mask and resample programs) on the map the units' step left for the terrain and the water. Only while the
	// extra is in effect (m_wonderOn: a live switch-off stops it at once, the layer's session jobs stay unused); the layer
	// hands no map when no moved wonder reaches the slot's map, at quality 0, or after a refusal (logged there, LOUD, once
	// per reason). recordTerrain predicts the same call. The model tap's poll may be a frame job in flight here (ticket 5708)
	// and adds to the jobs this step reads: joined first, as the drawing pass's first use of the module (kAtBegin: this frame
	// takes the poll's "changed"); with the extra off the join stays at beginFrame below
	if(m_wonderOn && m_models && m_lastShHave && op.shadow.srv)
	{
		const ShadowFrame& wsf = m_shFrame;
		std::string wsWhy;
		ID3D11ShaderResourceView* ws =
		    modelsJoined(ModelsPollJob::kAtBegin)->wonderShadow(ctx, op.shadow.srv, wsf.quality, wsf.rawWidth, wsf.rawHeight,
		                                                        wsf.matrices[0], f.cam.wrapPeriod, wsWhy);
		(void)wsWhy;   // a refusal is logged by the layer itself (LOUD, once per reason) and counted on the models line
		if(ws)
		{
			op.shadow.srv = ws;
			m_lastShadow.srv = ws;
			WaterSceneShadow(&m_water, ws, op.shadow.strength, op.shadow.matrix);
		}
	}
	vppacing::PassMark(vppacing::kStTerrain, &Qpc);
	// ticket 5554 (W6): T joined at the terrain's place (a join that would wait records E first, W4); its hand-back counted
	raJoin(kSceneListT, {&m_raJobE}, true);
	if(m_ra[kSceneListT].list)
		raCheckPrediction(op, f.frameId);   // ticket 0753: a missed prediction drops T (drawn inline below; 5553: T only)
	c5r::Status ds = c5r::Status::Ok();
	if(raTake(kSceneListT, f.frameId, "the terrain"))
	{   // ticket 0753: the clear and the terrain draw as recorded, with the draw's GPU timing around the execute
		const int64_t q0 = Qpc();
		raMay(m_ownTerrain, "Renderer::gpuTimingBegin (the terrain's place)");   // ticket 5554 (W5): T joined, M not forked
		m_r->gpuTimingBegin(ctx);
		ctx->ExecuteCommandList(m_ra[kSceneListT].list, FALSE);
		m_r->gpuTimingEnd(ctx);
		SafeRelease(m_ra[kSceneListT].list);
		fs = m_raTerrainFs;
		ds = m_raTerrainDs;
		m_rac.terrainLists++;
		raExecuted(q0);
	}
	else
	{
		const float clear[4] = {0, 0, 0, 0};   // transparent outside the terrain
		ctx->ClearRenderTargetView(rtv, clear);
		raMay(m_ownTerrain, "Renderer::draw (the terrain's place)");   // ticket 5554 (W5)
		ds = m_r->draw(ctx, rtv, dsv, cam, op, &fs);
	}
	raReleasePrediction();   // ticket 5553 (row T4): T's place passed, its list executed or gone
	m_lastDrawnStamp = f.frameId;   // (ticket 5560: m_dirty was cleared before the record point above)
	if(!ds.ok())
	{
		drawErrTotal++;
		m_drawErrSec++;
		const std::string e = ds.str();
		if(e != m_lastDrawError || drawErrTotal <= 3)
			RNote("terrain: draw failed (frame %lld): %s", (long long)f.frameId, e.c_str());
		m_lastDrawError = e;
		return ds;
	}
	m_lastDrawError.clear();
	// ticket 5701: with the key on, one line each time the frames change between the grid and the tessellated draw (the
	// first frame after a field or a switch included): the proof in a log that the frames themselves use the grid
	if(m_opt.factor2Grid)
	{
		const int g = fs.factor2Grid ? 1 : 0;
		if(g != m_gridFrameLogged)
			RNote("terrain: factor-2 grid: frame %lld drawn %s (TessFactor %.2f, LOD level %d, %u tiles; ticket 5701)", (long long)f.frameId,
			      g ? "with the grid" : "tessellated (the grid takes TessFactor 2 only)", fs.tessFactorUsed, fs.lodLevel, fs.tilesDrawn);
		m_gridFrameLogged = g;
	}
	else
		m_gridFrameLogged = -1;
	// ticket 5553 (design 3 step 0, W1): M's record point, after T's place (the terrain's execute and its timing brackets):
	// the arc to the trees on M's own context with the Options as the shadow step left them (row M12) and the record point's
	// values; executed at the middle's place below. Ticket 5554 (W1): forked here as M's job (after T's join and the terrain's
	// execute with its timing brackets), or recorded here on the render thread
	if(m_raRecording && !m_opt.recordAheadEndOnly)
		recordMiddle(op);
	vppacing::PassMark(vppacing::kStUnits, &Qpc);   // ticket 0688
	// epic 0375, issue 4455 (decision 7 (c)): the units' frame (lists and plans) before the water; with render_units_passes=1
	// their reflection pass is drawn by the water scene's models hook into t4 with 0382's reflection camera (the EXE's
	// 0xDA1990 / 0xDA1A90, view-projection 0xDA1890 = WaterFrame 0x160: water-system.md 13.6; unit-server-scene.md 7)
	if(m_units && !m_unitsParked && !unitsBegun)   // ticket 4785: begun before the terrain when the units cast into the shadow map
	{
		// issue 4463: other teams' units only on plots the active team sees (the EXE's drawn set, unit-server-scene.md 3.2);
		// no fog states (render_fow=0): no filter, said once by the unit scene. Ticket 0711 (J1): the plot states and table
		// were handed and the begin forked by forkFrameJobs at the top of draw(); joined here, before the reflection pass
		if(!m_unitsForked)
			forkFrameJobs(f);
		joinUnitsJob(true, {&m_raJobM, &m_raJobE});   // ticket 5554 (W4): a join that would wait records the queued lists first
	}
	// epic 0561, ticket 4875 (R1): the model tap of this frame's Present (its VS cb1 holds this camera), before the water's
	// reflection pass and the scene pass draw it. Ticket 4882: the records are drawn at this frame's camera and fog placement
	// (the tap is a Present behind under lockstep, city-renderer.md 11.11): view 0 x projection as D3DXMatrixMultiply, and
	// with the fog placed the OverlayProj of view 0 and FOWAnim that the terrain's fog uses this frame
	vppacing::PassMark(vppacing::kStModels, &Qpc);   // ticket 0688
	if(m_models)
	{
		srvmodels::FrameTextures& mc = m_modelsCam;
		mc = srvmodels::FrameTextures();
		for(int i = 0; i < 4; ++i)
			for(int j = 0; j < 4; ++j)
			{
				float a = cam.view[i * 4 + 0] * cam.proj[0 * 4 + j];
				a += cam.view[i * 4 + 1] * cam.proj[1 * 4 + j];
				a += cam.view[i * 4 + 2] * cam.proj[2 * 4 + j];
				a += cam.view[i * 4 + 3] * cam.proj[3 * 4 + j];
				mc.viewProj[i * 4 + j] = a;
			}
		mc.haveViewProj = true;
		mc.haveEye = srvmodels::FrameEye(cam.camWorld, mc.viewProj, mc.eye);   // ticket 0598: view 0's eye (PS cb1 row 16), both passes
		if(op.fow.enabled)
		{
			mc.haveFog = true;
			memcpy(mc.overlayProj, op.overlay.proj[1], sizeof(mc.overlayProj));
			memcpy(mc.overlayProjWrap[0], op.overlay.proj[0], sizeof(mc.overlayProjWrap[0]));   // ticket 0652: copies -1, +1
			memcpy(mc.overlayProjWrap[1], op.overlay.proj[2], sizeof(mc.overlayProjWrap[1]));
			memcpy(mc.fowAnim, op.fow.anim, sizeof(mc.fowAnim));
		}
		mc.wrapPeriod = f.cam.wrapPeriod;   // ticket 0652: the wrap copies of the tapped records (city-renderer.md 17)
		// ticket 5708: the model poll's job joined here, the module's first use in the drawing pass (its wait is in the models
		// stage); the stages above ran while it did
		modelsJoined(ModelsPollJob::kAtBegin)->beginFrame(m_hdr ? f.cam.frameStamp : 0);
	}
	vppacing::PassMark(vppacing::kStWater, &Qpc);   // ticket 0688 (the ice with it)
	if(waterDraws)
	{
		// after the terrain, into its colour and depth (water-system.md 13); an error is counted by the water scene and
		// leaves this frame without water (the terrain frame stands)
		c5r::water::FrameStats wfs;
		WaterSceneAfterOcean(&m_water, m_iceWanted ? &Scene::IceHook : nullptr, this);   // issue 4308: the ice's place
		// issue 0382: the ice into the water's reflection target with its camera (polar-ice.md 13; srv_water_scene.h)
		const WaterReflectionFn reflIce = [](void* u, ID3D11DeviceContext* c, ID3D11RenderTargetView* r, ID3D11DepthStencilView* d,
		                                     const c5r::terrain::Camera& rc, float camZ, uint32_t* n) {
			Scene& s = *static_cast<Scene*>(u);
			c5r::ice::FrameInputs in = s.m_iceIn;   // the frame's inputs, view 0's OverlayProj; the reflection camera and target
			in.cam = rc;
			in.haveFogCamZ = true;                  // row 29.y takes the scene camera's z (polar-ice.md 7)
			in.fogCamZ = camZ;
			c5r::ice::FrameStats st;
			const c5r::Status ds2 = s.m_ice->draw(c, r, d, in, &st);
			*n = st.draws;
			return ds2;
		};
		WaterSceneReflection(&m_water, m_iceWanted ? reflIce : nullptr, this);
		// epic 0375: the units into the same target with the same camera, before the ice (srv_water_scene.h)
		const WaterReflectionFn reflUnits = [](void* u, ID3D11DeviceContext* c, ID3D11RenderTargetView* r, ID3D11DepthStencilView* d,
		                                       const c5r::terrain::Camera& rc, float, uint32_t* n) {
			Scene& s = *static_cast<Scene*>(u);
			float vp[16];   // view x proj, as D3DXMatrixMultiply (0xDA1890)
			for(int i = 0; i < 4; ++i)
				for(int j = 0; j < 4; ++j)
				{
					float a = rc.view[i * 4 + 0] * rc.proj[0 * 4 + j];
					a += rc.view[i * 4 + 1] * rc.proj[1 * 4 + j];
					a += rc.view[i * 4 + 2] * rc.proj[2 * 4 + j];
					a += rc.view[i * 4 + 3] * rc.proj[3 * 4 + j];
					vp[i * 4 + j] = a;
				}
			if(s.m_units && s.m_unitsOurs && s.m_opt.unitsOpt.passes)   // ticket 5730: m_unitsOurs
				s.m_units->drawReflection(c, r, d, rc.width, vp);   // failures are counted and LOUD by the unit scene
			// epic 0561, ticket 4875: the cities and landmarks the compositor dropped from the reflection target (their
			// own records carry the EXE's reflection camera in VS cb1); depth decides against the units' reflection
			if(s.m_models)
			{
				srvmodels::FrameTextures ft = s.modelsFrameTextures();
				memcpy(ft.viewProj, vp, sizeof(ft.viewProj));   // ticket 4882: the reflection camera (the EXE's 0xDA1890)
				ft.haveViewProj = true;
				s.modelsJoined()->drawReflection(c, r, d, rc.width, rc.height, ft);   // ticket 5708: joined at beginFrame
			}
			*n = 0;
			return c5r::Status::Ok();
		};
		WaterSceneReflectionModels(&m_water, ((m_units && m_unitsOurs && m_opt.unitsOpt.passes) || m_models) ? reflUnits : nullptr, this);
		m_water.draw(ctx, rtv, dsv, cam, &wfs);
		WaterSceneReflectionModels(&m_water, nullptr, nullptr);
		WaterSceneReflection(&m_water, nullptr, nullptr);
		WaterSceneAfterOcean(&m_water, nullptr, nullptr);
	}
	// issue 4308: no water drawn (or it failed before its place): the ice after the terrain, before the cloud planes
	if(m_iceWanted && !m_iceDrawnFrame)
		IceHook(this, ctx, rtv, dsv);
	vppacing::PassMark(vppacing::kStDraw, &Qpc);   // ticket 0688: the extras, the path's depth (ticket 5804: no longer the arc)
	raJoin(kSceneListM, {&m_raJobE}, true);   // ticket 5554 (W6): M joined at the middle's place (W4: E recorded first if queued)
	const bool midListed = raTake(kSceneListM, f.frameId, kRaWhat[kSceneListM]);   // ticket 0753 (step 2): as recorded
	if(midListed)
	{
		const int64_t q0 = Qpc();
		ctx->ExecuteCommandList(m_ra[kSceneListM].list, FALSE);
		SafeRelease(m_ra[kSceneListM].list);
		m_rac.midLists++;
		raExecuted(q0);
	}
	else
	{
		// Ticket 5804 (live-options.md 6.15): the ranged-attack arc is no longer drawn here (0199's place, before the trees and
		// the units) but at the start of the draw stage's end (drawEnd, list E), after the units: its depth pre-pass hid every
		// tree, building and figure drawn after it and behind it.
		// epic 0454, ticket 4938: the extras on the ground, before the trees, the cities and the units (so
		// that those stand on them), into the same colour and depth; nothing without an extra in effect. Ticket 5554 (W5): in a
		// draw that recorded, the record point's fog view (E's job may own the fog scene here; the same values, row M6)
		extrasDraw(ctx, rtv, dsv, w, h, f, fogViewHere("FowScene::view (the middle's place)"));
		// ticket 0300 part 2: the depth of the terrain, the water and the ice, for the path's models (drawn at the end of the
		// world pass but not hidden by the trees or the units, as stock's; path-models.md 7.4)
		pathDepthAtPlace(ctx, dsv);
	}
	// epic 0431, ticket 4554: the Screen Overlay pass and the trees after the water and the ice, before the units and the
	// cloud planes (stock's order: trees.md 11.1), with this frame's terrain camera and Options (op: the overlay pair, the fog
	// of war); failures in play are counted and LOUD by the forest scene, the frame stands
	vppacing::PassMark(vppacing::kStForest, &Qpc);   // ticket 0688
	m_raRecordTicks = RaPassDrawTicks() - m_raPassDraw0;   // ticket 5554 (S4): this thread's recordings in the draw stage so far
	if(const vppacing::PassTimer* pt = vppacing::CurrentPass())   // ticket 0711: the draw stage after the water (drawMidTicks)
		m_drawMidTicks = pt->t[vppacing::kStDraw] - m_drawHeadTicks - m_raRecordTicks;   // ticket 0753: the end's recording is the end's
	if(m_forest && !midListed)
	{
		raMay(m_ownForest, "SceneForest::drawStage (the middle's place)");   // ticket 5554 (W5)
		raMay(m_ownTerrain, "SceneForest::drawStage's terrain renderer (the middle's place)");
		// ticket 5554: in a draw that recorded, FOWAnim of the record point's fog view (row M11: the same value)
		m_forest->drawStage(ctx, rtv, dsv, w, h, f.cam, *m_r, cam, op, fogViewHere("FowScene::terrainInputs (the trees)").fowAnim);
	}
	vppacing::PassMark(vppacing::kStModels, &Qpc);   // ticket 0688
	// epic 0561, ticket 4875: the cities and landmarks the compositor dropped, after the trees and before the units (stock's
	// world pass B: Forest 0x80, then City, then Unit; arrows-and-movement-path.md 1.7), with the server's own fog (PS t7,
	// t8); failures are counted and LOUD by the module, the frame stands
	if(m_models)
		modelsJoined()->drawScene(ctx, rtv, dsv, w, h, modelsFrameTextures());   // ticket 5708: joined at beginFrame
	// epic 0375, issue 4454: the units' scene pass after the water and the ice, before the cloud planes (stock draws models
	// before them, fog-of-war.md 5.4; unit-server-scene.md 7), into the sink's colour and depth; failures are counted and
	// LOUD by the unit scene, the frame stands
	vppacing::PassMark(vppacing::kStUnits, &Qpc);   // ticket 0688
	if(m_units && !m_unitsParked)
	{
		if(m_unitsOurs)
			m_units->drawScene(ctx, rtv, dsv, w, h, UnitsCameraOf(f), m_haveGrid ? &m_grid : nullptr);
		else
			m_units->skipScene();   // ticket 5730: the EXE draws this frame's units
		unitsFrameDone();   // epic 0040, issue 4753: the mode word's unit bit from this frame's readiness
	}
	unitsHandFrameDone();   // ticket 5730
	// ticket 4790 (route S stage B, E5; render_particles, default 0, D255): the Fork particles of the particle-only
	// VisEffects after the units' pass and before the cloud planes (stock draws them after the units), the three wrap
	// copies sorted together; failures are LOUD once and turn the route off for the load, the frame stands. Off: no call
	// ticket 4989: also while an attached unit extra draws its own particles (AircraftDamageSmoke; off: no call, as before)
	if(m_units && m_unitsOurs && (m_opt.unitsOpt.particles || m_units->extraParticles()))
		m_units->drawParticles(ctx, rtv, dsv, w, h, UnitsCameraOf(f));
	vppacing::PassMark(vppacing::kStDraw, &Qpc);   // ticket 0688: the cloud planes, the path (ticket 5804: the arc before them)
	if(m_models)   // ticket 4875: the model bits from this frame's readiness (srv_models_mode.h)
		modelsJoined()->frameDone(Qpc());
	drawEnd(ctx, rtv, dsv, w, h, f);   // the arc, the cloud planes and the path (ticket 0753: recorded ahead or drawn here)
	m_lastStats = fs;
	if(m_lastShHave && op.shadow.srv)   // issue 4308
	{
		m_shc.boundFrames++;
		m_shBoundSec++;
	}
	else if(m_lastShHave)
		m_shc.q0Frames++;
	else
		m_shc.noneFrames++;
	if(m_lastShHave)
	{
		m_shc.generation = m_shFrame.generation;
		m_shc.quality = m_shFrame.quality;
		m_shc.strength = m_shFrame.strength;
		m_shc.numViews = m_shFrame.numViews;
		m_shc.format = m_shFrame.format;
	}
	if(fs.overlayBound)
	{
		ovlBoundFrames++;
		m_ovlBoundSec++;
	}
	else
		ovlNoneFrames++;
	drawnTotal++;
	m_drawnSec++;
	m_cpuSumSec += fs.cpuMs;
	if(fs.gpuMs >= 0)
	{
		m_gpuSumSec += fs.gpuMs;
		m_gpuMaxSec = std::max(m_gpuMaxSec, fs.gpuMs);
		m_gpuNSec++;
	}
	return ds;
}

void Scene::secondLine(char* out, size_t n)
{
	VPShellTap tb = {};
	const bool tapOk = m_hdr && SnapBlock(VPSHELL_TAP(m_hdr), tb);
	char tapLine[1600] = "bake=-";
	if(TileCacheSource* s = source())
		s->statsLine(tapLine, sizeof(tapLine));
	_snprintf_s(out, n, _TRUNCATE,
	            "terrain 1s: state=%s drawn=%d blocks=%d stale=%d hidden=%d draw_err=%d gpu_ms=%.3f gpu_max_ms=%.3f cpu_ms=%.3f "
	            "tiles=%u culled=%u nocache=%u | tap=%s load_seq=%u loads=%lld tap_err=%lld ack=%d field_err=%lld | %s | tot_drawn=%lld "
	            "tot_draw_err=%lld tot_stale=%lld tot_hidden=%lld tot_blocks=%lld",
	            m_state < 0 ? "-" : kTsNames[m_state], m_drawnSec, m_blocksSec, m_staleSec, m_hiddenSec, m_drawErrSec,
	            m_gpuNSec ? m_gpuSumSec / m_gpuNSec : -1.0, m_gpuNSec ? m_gpuMaxSec : -1.0, m_drawnSec ? m_cpuSumSec / m_drawnSec : -1.0,
	            m_lastStats.tilesDrawn, m_lastStats.tilesCulled, m_lastStats.tilesWithoutCache,
	            tapOk && tb.state < 6 ? kTapStateNames[tb.state] : "-", tapOk ? tb.loadSeq : 0, (long long)tapLoads, (long long)tapErrors,
	            m_tapLastResult, (long long)fieldErrors, tapLine, (long long)drawnTotal, (long long)drawErrTotal, (long long)staleTotal,
	            (long long)hiddenTotal, (long long)camBlocksTotal);
	{   // issue 3607
		const size_t used = strlen(out);
		if(used + 4 < n)
		{
			memcpy(out + used, " | ", 4);
			m_water.secondLine(out + used + 3, n - used - 3);
		}
	}
	{   // issue 3704
		const size_t used = strlen(out);
		_snprintf_s(out + used, n - used, _TRUNCATE, " | overlay=%s bound=%d gen=%u pairs=%lld stale=%lld refused=%lld derived=%lld unmatched=%lld bad=%lld",
		            m_ovl ? OverlayStateName(m_ovl->state()) : "NONE", m_ovlBoundSec, m_ovlHave ? m_ovlFrame.generation : 0, (long long)ovlPairs,
		            (long long)(m_ovl ? m_ovl->staleCount() : 0), (long long)(m_ovl ? m_ovl->refusedCount() : 0), (long long)ovlDerivedCopies,
		            (long long)ovlUnmatchedViews, (long long)ovlBadPairs);
	}
	{   // issue 0191: the LOD of the last draw (c5r::terrain::FrameStats; terrain-surface.md 7)
		const size_t used = strlen(out);
		_snprintf_s(out + used, n - used, _TRUNCATE, " | lod L=%d mip=%.0f step=%.4g tess=%.0f min=%.4f value=%.4f visible=%u",
		            m_lastStats.lodLevel, m_lastStats.lodMip, m_lastStats.lodStep, m_lastStats.tessFactorUsed, m_lastStats.lodMin,
		            m_lastStats.lodValue, m_lastStats.lodVisible);
	}
	{   // issue 0189: the pass of the last draw's tiles (pass 0 where the tile has a t8) and the spec switch FlagB
		const size_t used = strlen(out);
		// list_*: the pass of each tile of the EXE's visible list (the tiles the EXE draws), -1 when not counted
		_snprintf_s(out + used, n - used, _TRUNCATE, " | pass p0=%u p1=%u spec=%d list_p0=%d list_p1=%d list_nocache=%d list_p0_hash=%08x",
		            m_lastStats.tilesPass0, m_lastStats.tilesPass1, m_lastStats.specOn ? 1 : 0,
		            m_lastStats.listCounted ? (int)m_lastStats.listPass0 : -1, m_lastStats.listCounted ? (int)m_lastStats.listPass1 : -1,
		            m_lastStats.listCounted ? (int)m_lastStats.listNoCache : -1, m_lastStats.listCounted ? m_lastStats.listPass0Hash : 0u);
	}
	if(m_res)
	{   // issue 0371: a line of its own (the terrain line's residency part is cut at its buffer): the near pairs and what each
		// drawn tile's t0 was (c5r::terrain::CacheKind: BC1, the near pair of 256 / 512); list_*: over the EXE's visible list
		// (-1 when not counted), the census of terrain-bake-passes.md 3.5.1 / 3.5.2
		const c5r::terrain::FrameStats& t = m_lastStats;
		const c5r::bake::ResidencyStats* s = m_res ? m_res->stats() : nullptr;
		RLog("near 1s: on=%d held256=%u held512=%u drawn256=%u drawn512=%u free256=%u free512=%u tex=%u mb=%.1f upres=%lld "
		     "upres_hinted=%lld upres_listed=%lld upres_fresh=%lld short=%lld bake_failed=%lld cam_moving_frames=%lld cam_settled_frames=%lld | t0 bc1=%u n256=%u n512=%u list_bc1=%d "
		     "list_n256=%d list_n512=%d list_nocache=%d",
		     m_res && m_res->nearOn() ? 1 : 0, s ? s->nearHeld256 : 0u, s ? s->nearHeld512 : 0u, s ? s->nearDrawn256 : 0u,
		     s ? s->nearDrawn512 : 0u, s ? s->nearFree256 : 0u, s ? s->nearFree512 : 0u, s ? s->nearTextures : 0u,
		     s ? s->nearBytes / 1048576.0 : 0.0, s ? (long long)s->nearUpres : 0LL,
		     s ? (long long)s->nearUpresHinted : 0LL, s ? (long long)s->nearUpresListed : 0LL,   // ticket 5884
		     s ? (long long)s->nearUpresFresh : 0LL, s ? (long long)s->nearShort : 0LL,
		     s ? (long long)s->nearBakeFailures : 0LL, m_res ? (long long)m_res->movingFrames() : 0LL,
		     m_res ? (long long)m_res->settledFrames() : 0LL, t.drawnKind[1], t.drawnKind[2], t.drawnKind[3],
		     t.listCounted ? (int)t.listKind[1] : -1, t.listCounted ? (int)t.listKind[2] : -1,
		     t.listCounted ? (int)t.listKind[3] : -1, t.listCounted ? (int)t.listNoCache : -1);
	}
	{   // issue 3954: a line of its own (appended here it was cut off by the host's 4,096-byte line, live 2026-11-14 23:19)
		char fl[640];   // ticket 0674: camwin= and the overlay's moves added
		m_fow.secondLine(fl, sizeof(fl));
		// ticket 0674: overlays moved into the fog's camera window this second, failed moves in total
		const size_t used = strlen(fl);
		_snprintf_s(fl + used, sizeof(fl) - used, _TRUNCATE, " ovl_moved=%d ovl_move_fail=%lld", m_ovlResampleSec, (long long)ovlResampleFails);
		m_ovlResampleSec = 0;
		{   // ticket 0793: this second's leading edges filled whole from the history / with ground it never held
			const c5r::fow::OverlayHistoryStats hs = m_ovlResample.historyStats();
			const size_t u2 = strlen(fl);
			_snprintf_s(fl + u2, sizeof(fl) - u2, _TRUNCATE, " ovl_hist=%llu ovl_hole=%llu", (unsigned long long)(hs.stripFilled - m_ovlHistFilledMark),
			            (unsigned long long)(hs.stripHoles - m_ovlHistHolesMark));
			m_ovlHistFilledMark = hs.stripFilled;
			m_ovlHistHolesMark = hs.stripHoles;
			m_ovlHistStripsMark = hs.strips;
		}
		RLog("fog 1s: %s", fl);
	}
	if(m_raOn)   // ticket 0753 (J3): record ahead, a line of its own
	{
		SceneRecordAheadCounters& r = m_rac;
		// ticket 5553 (W8 part): per list (t, m, e) the lists recorded this second, their mean recording time and the places
		// drawn inline in a draw that recorded; in the totals also the frame-id mismatches (W6)
		auto mean = [&](int i) { return r.listRecordedSec[i] ? r.listRecordMsSec[i] / (double)r.listRecordedSec[i] : 0.0; };
		RLog("record ahead 1s: lists=%lld not_forked=%lld record_ms_mean=%.3f record_ms_max=%.3f exec_ms_mean=%.3f exec_ms_max=%.3f "
		     "t_rec=%lld t_rec_ms_mean=%.3f t_inline=%lld m_rec=%lld m_rec_ms_mean=%.3f m_inline=%lld e_rec=%lld e_rec_ms_mean=%.3f "
		     "e_inline=%lld | "
		     "total lists=%lld not_forked=%lld finish_failed=%lld dropped=%lld timed=%lld driver_lists=%d terrain_lists=%lld "
		     "mid_lists=%lld no_prediction=%lld mispredicted=%lld end_only=%d t_inline=%lld m_inline=%lld e_inline=%lld "
		     "frame_mismatch=%lld",
		     (long long)r.listsSec, (long long)r.notForkedSec, r.listsSec ? r.recordMsSec / r.listsSec : 0.0, r.recordMsMaxSec,
		     r.listsSec ? r.execMsSec / r.listsSec : 0.0, r.execMsMaxSec, (long long)r.listRecordedSec[kSceneListT], mean(kSceneListT),
		     (long long)r.listInlineSec[kSceneListT], (long long)r.listRecordedSec[kSceneListM], mean(kSceneListM),
		     (long long)r.listInlineSec[kSceneListM], (long long)r.listRecordedSec[kSceneListE], mean(kSceneListE),
		     (long long)r.listInlineSec[kSceneListE], (long long)r.lists, (long long)r.notForked,
		     (long long)r.finishFailed, (long long)r.dropped, (long long)r.timedLists, m_raDriverLists ? 1 : 0,
		     (long long)r.terrainLists, (long long)r.midLists, (long long)r.noPrediction, (long long)r.mispredicted,
		     m_opt.recordAheadEndOnly ? 1 : 0, (long long)r.listInline[kSceneListT], (long long)r.listInline[kSceneListM],
		     (long long)r.listInline[kSceneListE], (long long)r.frameMismatch);
		// ticket 5554 (design 3 step 1, W8): per list, how this second's recorded lists were made (a worker, the render thread
		// at a join, of those helped at an earlier join) and the wait at the list's join (mean over its joins, max); 0 with the
		// jobs off. A line of its own (the line above is near the log's line body)
		if(m_raJobs || r.listJoins[kSceneListT] || r.listJoins[kSceneListM] || r.listJoins[kSceneListE])
		{
			auto wmean = [&](int i) { return r.listJoinsSec[i] ? r.listJoinWaitMsSec[i] / (double)r.listJoinsSec[i] : 0.0; };
			RLog("record ahead jobs 1s: t_wk=%lld t_join=%lld t_help=%lld t_wait_ms_mean=%.3f t_wait_ms_max=%.3f m_wk=%lld m_join=%lld "
			     "m_help=%lld m_wait_ms_mean=%.3f m_wait_ms_max=%.3f e_wk=%lld e_join=%lld e_help=%lld e_wait_ms_mean=%.3f "
			     "e_wait_ms_max=%.3f | total jobs=%d lists=%u t_wk=%lld t_join=%lld t_help=%lld m_wk=%lld m_join=%lld m_help=%lld "
			     "e_wk=%lld e_join=%lld e_help=%lld job_failures=%lld",
			     (long long)r.listWorkerSec[kSceneListT], (long long)r.listAtJoinSec[kSceneListT], (long long)r.listHelpedSec[kSceneListT],
			     wmean(kSceneListT), r.listJoinWaitMaxMsSec[kSceneListT], (long long)r.listWorkerSec[kSceneListM],
			     (long long)r.listAtJoinSec[kSceneListM], (long long)r.listHelpedSec[kSceneListM], wmean(kSceneListM),
			     r.listJoinWaitMaxMsSec[kSceneListM], (long long)r.listWorkerSec[kSceneListE], (long long)r.listAtJoinSec[kSceneListE],
			     (long long)r.listHelpedSec[kSceneListE], wmean(kSceneListE), r.listJoinWaitMaxMsSec[kSceneListE], m_raJobs ? 1 : 0,
			     m_raJobs ? m_raJobLists : 0u, (long long)r.listWorker[kSceneListT], (long long)r.listAtJoin[kSceneListT],
			     (long long)r.listHelped[kSceneListT], (long long)r.listWorker[kSceneListM], (long long)r.listAtJoin[kSceneListM],
			     (long long)r.listHelped[kSceneListM], (long long)r.listWorker[kSceneListE], (long long)r.listAtJoin[kSceneListE],
			     (long long)r.listHelped[kSceneListE], (long long)r.jobFailures);
		}
		r.listsSec = r.notForkedSec = 0;
		r.recordMsSec = r.recordMsMaxSec = r.execMsSec = r.execMsMaxSec = 0;
		for(int i = 0; i < kSceneLists; ++i)
		{
			r.listRecordedSec[i] = r.listInlineSec[i] = 0;
			r.listRecordMsSec[i] = 0;
			r.listWorkerSec[i] = r.listAtJoinSec[i] = r.listHelpedSec[i] = r.listJoinsSec[i] = 0;   // ticket 5554
			r.listJoinWaitMsSec[i] = r.listJoinWaitMaxMsSec[i] = 0;
		}
	}
	if(m_units)   // epic 0375, issue 4454: a line of its own
	{
		char ul[4096];   // ticket 5273: 2048 -> 4096 (with the extras' and the mode's parts the line passes 2,000 bytes)
		m_units->secondLine(ul, sizeof(ul));
		if(m_unitsMode)   // epic 0040, issue 4753: bit= and the loss counters
			m_unitsMode->appendLine(ul, sizeof(ul));
		unitsHandText(ul, sizeof(ul));   // ticket 5730: nothing without a switch
		RLog("%s", ul);
	}
	if(m_models)   // ticket 5708: the model poll's job joined before the module's lines; its own line
	{
		joinModelsJob(ModelsPollJob::kAtLine, true);
		if(m_modelsJob.sec.forks || m_modelsJob.sec.joins)
			RLog("models job 1s: %s", ModelsPollJob::line(m_modelsJob.sec).c_str());
		m_modelsJob.sec = ModelsPollJob::Counts();
	}
	if(m_models && m_models->on())   // epic 0561, ticket 4875: a line of its own
	{
		char ml[2048];   // ticket 4882: 1536 -> 2048 (the camera and input counters)
		m_models->line(ml, sizeof(ml));
		RLog("%s", ml);
		m_models->storeLine(ml, sizeof(ml));   // ticket 0789: the model store's counters, a line of their own
		if(ml[0])
			RLog("%s", ml);
		m_models->acceptLine(ml, sizeof(ml));   // ticket 5226 (log only): the layer's accepts by caller
		if(ml[0])
			RLog("%s", ml);
	}
	if(m_forest)   // epic 0431, ticket 4554: a line of its own
	{
		char fl[1024];
		m_forest->secondLine(fl, sizeof(fl));
		RLog("%s", fl);
	}
	{   // issue 4308: the shadow and the ice, a line of their own
		RLog("shadow 1s: shadow=%s bound=%d q=%u strength=%.4f views=%u fmt=%u gen=%u triples=%lld refused=%lld stale=%lld derived=%lld "
		     "unmatched=%lld bad=%lld frames_bound=%lld frames_q0=%lld frames_none=%lld failed=%d | ice=%s drawn=%d gen=%u load=%u chunks=%u "
		     "copies=%u draws=%u indices=%llu meshes=%lld mesh_refused=%lld draw_err=%lld frames=%lld failed=%d",
		     !m_opt.shadow ? "NONE(render_shadow=0)" : m_shSrc ? ShadowStateName(m_shSrc->state()) : "NONE", m_shBoundSec, m_shc.quality,
		     m_shc.strength, m_shc.numViews, m_shc.format, m_shc.generation, (long long)m_shc.triples,
		     (long long)(m_shSrc ? m_shSrc->refusedCount() : 0), (long long)(m_shSrc ? m_shSrc->staleCount() : 0), (long long)m_shc.derivedCopies,
		     (long long)m_shc.unmatchedViews, (long long)m_shc.badTriples, (long long)m_shc.boundFrames, (long long)m_shc.q0Frames,
		     (long long)m_shc.noneFrames, (int)m_shFailed, !m_opt.ice ? "NONE(render_ice=0)" : m_iceSrc ? IceStateName(m_iceSrc->state()) : "NONE",
		     m_iceDrawnSec, m_iceGen, m_iceLoadSeq, m_icec.chunks, m_icec.copies, m_icec.draws, (unsigned long long)m_icec.indices,
		     (long long)m_icec.meshes, (long long)m_icec.meshRefused, (long long)m_icec.drawErrors, (long long)m_icec.drawnFrames,
		     (int)m_iceFailed);
	}
	if(m_units && m_opt.unitsShadow && m_opt.shadow)   // ticket 4785: the units' shadow, a line of its own
	{
		const UnitShadow* us = m_unitShadow.get();
		RLog("unitshadow 1s: ready=%d bit=%u merged=%lld merged_total=%lld q1=%lld flag_frames=%lld not_merged=%lld mask_fails=%lld "
		     "refused=%llu targets=%llu raw=%ux%u cpu_ms_last=%.3f cpu_ms_max=%.3f cpu_ms_mean=%.3f why=%s",
		     us && us->ready() ? 1 : 0, m_unitsMode && m_unitsMode->unitShadowBit() ? 1u : 0u, (long long)m_usc.mergedSec,
		     (long long)m_usc.mergedFrames, (long long)m_usc.mergedQ1, (long long)m_usc.flagFrames, (long long)m_usc.notMerged,
		     (long long)m_usc.maskFails, (unsigned long long)(us ? us->refused : 0), (unsigned long long)(us ? us->targetsMade : 0),
		     us ? us->rawW() : 0u, us ? us->rawH() : 0u, us ? us->lastCpuMs : 0.0, us ? us->maxCpuMs : 0.0,
		     us && us->applied ? us->sumCpuMs / (double)us->applied : 0.0, m_usc.lastWhy.empty() ? "-" : m_usc.lastWhy.c_str());
		m_usc.mergedSec = 0;
	}
	m_shBoundSec = 0;
	m_iceDrawnSec = 0;
	m_ovlBoundSec = 0;
	m_drawnSec = m_drawErrSec = m_staleSec = m_hiddenSec = m_blocksSec = 0;
	m_gpuSumSec = m_gpuMaxSec = m_cpuSumSec = 0;
	m_gpuNSec = 0;
}

void Scene::totalsLine(char* out, size_t n)
{
	// ticket 0753 (J3); ticket 5553: also when every list was recorded but none executed (frame-id mismatches: lists 0), as
	// m_raOn is off again by the time the totals are written
	if(m_raOn || m_rac.lists || m_rac.finishFailed || m_rac.frameMismatch || m_rac.listRecorded[kSceneListT] ||
	   m_rac.listRecorded[kSceneListM] || m_rac.listRecorded[kSceneListE])
		RNote("record ahead totals: lists %lld not forked %lld finish failed %lld dropped %lld timed %lld record ms %.1f exec ms %.1f "
		      "driver lists %d terrain lists %lld mid lists %lld no prediction %lld mispredicted %lld; per list (ticket 5553) "
		      "recorded t %lld m %lld e %lld, record ms t %.1f m %.1f e %.1f, inline t %lld m %lld e %lld, frame mismatches %lld",
		      (long long)m_rac.lists, (long long)m_rac.notForked, (long long)m_rac.finishFailed, (long long)m_rac.dropped,
		      (long long)m_rac.timedLists, m_rac.recordMsTotal, m_rac.execMsTotal, m_raDriverLists ? 1 : 0,
		      (long long)m_rac.terrainLists, (long long)m_rac.midLists, (long long)m_rac.noPrediction, (long long)m_rac.mispredicted,
		      (long long)m_rac.listRecorded[kSceneListT], (long long)m_rac.listRecorded[kSceneListM],
		      (long long)m_rac.listRecorded[kSceneListE], m_rac.listRecordMs[kSceneListT], m_rac.listRecordMs[kSceneListM],
		      m_rac.listRecordMs[kSceneListE], (long long)m_rac.listInline[kSceneListT], (long long)m_rac.listInline[kSceneListM],
		      (long long)m_rac.listInline[kSceneListE], (long long)m_rac.frameMismatch);
	// ticket 5554 (design 3 step 1, W8): the lists as frame jobs, a line of its own
	if(m_raJobs || m_rac.listJoins[kSceneListT] || m_rac.listJoins[kSceneListM] || m_rac.listJoins[kSceneListE] || m_rac.jobFailures)
		RNote("record ahead jobs totals: lists %u (bits T 1, M 2, E 4); recorded by a worker t %lld m %lld e %lld, by the render thread "
		      "at a join t %lld m %lld e %lld, of those helped t %lld m %lld e %lld; joins t %lld m %lld e %lld, join wait ms t %.1f m %.1f "
		      "e %.1f, max t %.3f m %.3f e %.3f; job failures %lld",
		      m_raJobs ? m_raJobLists : 0u, (long long)m_rac.listWorker[kSceneListT], (long long)m_rac.listWorker[kSceneListM],
		      (long long)m_rac.listWorker[kSceneListE], (long long)m_rac.listAtJoin[kSceneListT], (long long)m_rac.listAtJoin[kSceneListM],
		      (long long)m_rac.listAtJoin[kSceneListE], (long long)m_rac.listHelped[kSceneListT], (long long)m_rac.listHelped[kSceneListM],
		      (long long)m_rac.listHelped[kSceneListE], (long long)m_rac.listJoins[kSceneListT], (long long)m_rac.listJoins[kSceneListM],
		      (long long)m_rac.listJoins[kSceneListE], m_rac.listJoinWaitMs[kSceneListT], m_rac.listJoinWaitMs[kSceneListM],
		      m_rac.listJoinWaitMs[kSceneListE], m_rac.listJoinWaitMaxMs[kSceneListT], m_rac.listJoinWaitMaxMs[kSceneListM],
		      m_rac.listJoinWaitMaxMs[kSceneListE], (long long)m_rac.jobFailures);
	if(m_units)   // epic 0375, issue 4454: a line of its own (the host's line is 4,096 bytes)
	{
		char ul[4096];   // ticket 5273: as the 1 s line's (the extras' part is a line of its own since 5273)
		m_units->totalsLine(ul, sizeof(ul));
		RNote("%s", ul);
		// epic 0040, issue 4753: a line of its own (the totals line is near the log's 1,536-byte body already)
		if(m_unitsMode)
		{
			char ml[1024] = "units mode totals:";
			m_unitsMode->appendLine(ml, sizeof(ml));
			unitsHandText(ml, sizeof(ml));   // ticket 5730
			RNote("%s", ml);
		}
	}
	if(m_models)   // ticket 5708
	{
		joinModelsJob(ModelsPollJob::kAtLine, false);
		if(m_modelsJob.total.forks)
			RNote("totals models job: %s", ModelsPollJob::line(m_modelsJob.total).c_str());
	}
	if(m_models && m_models->on())   // epic 0561, ticket 4875
	{
		char ml[2048] = "";
		m_models->line(ml, sizeof(ml));
		RNote("totals %s", ml);
		m_models->storeLine(ml, sizeof(ml));   // ticket 0789
		if(ml[0])
			RNote("totals %s", ml);
		m_models->acceptLine(ml, sizeof(ml));   // ticket 5226
		if(ml[0])
			RNote("totals %s", ml);
	}
	if(m_extras)   // epic 0454, ticket 4938: a line of its own
	{
		char el[1024] = "";
		m_extras->totalsLine(el, sizeof(el));
		RNote("totals %s", el);
	}
	if(m_fow.state() != FowScene::kOff)   // ticket 0674: a line of its own (the terrain totals line is near its 4,096 bytes)
		RNote("mask window totals (0674): render_fow_mask_window %s, camera window frames %lld, footprint errors %lld, overlays moved "
		      "into the camera window %lld, move failures %lld, camera window frames without an overlay %lld",
		      m_fow.maskWindowCamera() ? "camera" : "pair", (long long)m_fow.cameraWindowFrames, (long long)m_fow.footprintErrors,
		      (long long)ovlResampled, (long long)ovlResampleFails, (long long)ovlCamWinNoOverlay);
	if(m_fow.state() != FowScene::kOff)   // ticket 0793: a line of its own
	{
		const c5r::fow::OverlayHistoryStats hs = m_ovlResample.historyStats();
		RNote("overlay history totals (0793): render_fow_overlay_history %s, offers %lld, refused %lld, absorbed %llu, skipped %llu, "
		      "remember failures %llu, clears %llu, leading edges %llu, filled whole %llu, with a hole %llu, edge cells %llu held %llu, "
		      "history %ux%u (%.3f texels per world unit)",
		      RenderFowOverlayHistoryName(m_ovlHistOn), (long long)ovlHistOffers, (long long)ovlHistFails, (unsigned long long)hs.absorbed,
		      (unsigned long long)hs.skipped, (unsigned long long)hs.rememberFails, (unsigned long long)hs.clears,
		      (unsigned long long)hs.strips, (unsigned long long)hs.stripFilled, (unsigned long long)hs.stripHoles,
		      (unsigned long long)hs.stripCells, (unsigned long long)hs.stripCellsHeld, hs.width, hs.height, hs.texelsPerUnit);
	}
	if(m_forest)   // epic 0431, ticket 4554: a line of its own
	{
		char fl[1024];
		m_forest->totalsLine(fl, sizeof(fl));
		RNote("%s", fl);
	}
	if(m_farm)   // epic 0528, ticket 4852: a line of its own
	{
		char fl[1024];
		m_farm->totalsLine(fl, sizeof(fl));
		RNote("%s farm_cut_sets=%lld", fl, (long long)m_farmCutSets);   // ticket 4853: footprints handed to the forest's cut
	}
	if(m_fieldCap.on())   // ticket 5175: [Extras] FixFieldsOverRoads, a line of its own
		RNote("field cap totals: sets=%lld sets_capped=%lld fields_capped=%llu last_fields=%u", (long long)m_fieldCap.sets(),
		      (long long)m_fieldCap.setsCapped(), (unsigned long long)m_fieldCap.fieldsCapped(), m_fieldCap.last().capped);
	if(m_wground.sets() || m_wgroundSeen)   // ticket 5885: only once a moved wonder's ground was looked for
		RNote("wonder ground totals: sets=%lld moved=%llu left=%llu last_moves=%u last_matched=%u last_moved=%u last_left=%u changes=%lld "
		      "rects=%lld snapshot=%llu",
		      (long long)m_wground.sets(), (unsigned long long)m_wground.movedTotal(), (unsigned long long)m_wground.leftTotal(),
		      m_wground.last().moves, m_wground.last().movesMatched, m_wground.last().moved, m_wground.last().left,
		      (long long)m_wgroundChanges, (long long)m_wgroundTiles, (unsigned long long)m_wgroundSeen);
	if(m_wcutBuilds || m_wcutSet)   // ticket 5887: only once a moved wonder's tree cut was built
		RNote("wonder cut totals: builds=%lld sets=%lld census=%lld in_force=%d last_moves=%u last_with_cut=%u last_stock=%llu "
		      "last_clear=%llu last_kept=%llu last_add=%llu last_refused=%u",
		      (long long)m_wcutBuilds, (long long)m_wcutSets, (long long)m_wcutCensus, m_wcutSet ? 1 : 0, m_wcutLast.moves,
		      m_wcutLast.withCut, (unsigned long long)m_wcutLast.stockCells, (unsigned long long)m_wcutLast.clearCells,
		      (unsigned long long)m_wcutLast.keptCells, (unsigned long long)m_wcutLast.addCells, m_wcutLast.badTriangles);
	if(m_roads)   // ticket 4934: a line of its own
	{
		char rl[1024];
		m_roads->totalsLine(rl, sizeof(rl));
		RNote("%s", rl);
	}
	_snprintf_s(out, n, _TRUNCATE,
	            "terrain totals: drawn %lld draw errors %lld stale presents %lld hidden presents %lld camera blocks %lld tap loads %lld "
	            "tap errors %lld tap requests %lld field errors %lld cache opened %lld cache missing %lld cache refused %lld manifest errors %lld "
	            "source plots changed %lld lost plots changed %lld",
	            (long long)drawnTotal, (long long)drawErrTotal, (long long)staleTotal, (long long)hiddenTotal, (long long)camBlocksTotal,
	            (long long)tapLoads, (long long)tapErrors, (long long)tapRequests, (long long)fieldErrors,
	            (long long)(m_tapPrev[0] + (m_tap ? m_tap->cacheOpened : 0)), (long long)(m_tapPrev[1] + (m_tap ? m_tap->cacheMissing : 0)),
	            (long long)(m_tapPrev[2] + (m_tap ? m_tap->cacheRefused : 0)), (long long)(m_tapPrev[3] + (m_tap ? m_tap->manifestErrors : 0)),
	            (long long)(m_tapPrev[4] + (m_tap ? m_tap->plotsChanged : 0) + m_resPrev[5] + (m_res ? m_res->plotsChanged : 0)),
	            (long long)m_plotsChangedNoSource);
	{   // issue 3607
		const size_t used = strlen(out);
		if(used + 4 < n)
		{
			memcpy(out + used, "; ", 3);
			m_water.totalsLine(out + used + 2, n - used - 2);
		}
	}
	{   // issue 3704
		const size_t used = strlen(out);
		_snprintf_s(out + used, n - used, _TRUNCATE,
		            "; overlay totals: frames with %lld without %lld pairs %lld derived copies %lld unmatched views %lld bad pairs %lld failed %d "
		            "stale episodes %lld longest %lld Presents refused %lld",
		            (long long)ovlBoundFrames, (long long)ovlNoneFrames, (long long)ovlPairs, (long long)ovlDerivedCopies,
		            (long long)ovlUnmatchedViews, (long long)ovlBadPairs, (int)m_ovlFailed,
		            (long long)(m_ovl ? m_ovl->staleCount() : 0), (long long)(m_ovl ? m_ovl->staleLongestPresents() : 0),
		            (long long)(m_ovl ? m_ovl->refusedCount() : 0));
	}
	{   // issue 3954
		const size_t used = strlen(out);
		if(used + 4 < n)
		{
			memcpy(out + used, "; ", 3);
			m_fow.totalsLine(out + used + 2, n - used - 2);
		}
	}
	{   // issue 4308
		const size_t used = strlen(out);
		_snprintf_s(out + used, n - used, _TRUNCATE,
		            "; shadow totals: frames bound %lld quality 0 %lld without %lld triples %lld derived copies %lld unmatched views %lld "
		            "bad triples %lld readers %lld failed %d; ice totals: meshes %lld refused %lld frames drawn %lld draw errors %lld "
		            "generation %u readers %lld failed %d",
		            (long long)m_shc.boundFrames, (long long)m_shc.q0Frames, (long long)m_shc.noneFrames, (long long)m_shc.triples,
		            (long long)m_shc.derivedCopies, (long long)m_shc.unmatchedViews, (long long)m_shc.badTriples, (long long)m_shc.readers,
		            (int)m_shFailed, (long long)m_icec.meshes, (long long)m_icec.meshRefused, (long long)m_icec.drawnFrames,
		            (long long)m_icec.drawErrors, m_iceGen, (long long)m_icec.readers, (int)m_iceFailed);
	}
	if(m_units && m_opt.unitsShadow && m_opt.shadow)   // ticket 4785
	{
		const size_t used = strlen(out);
		_snprintf_s(out + used, n - used, _TRUNCATE,
		            "; unit shadow totals: merged %lld quality 1 %lld flag frames %lld not merged %lld mask fails %lld",
		            (long long)m_usc.mergedFrames, (long long)m_usc.mergedQ1, (long long)m_usc.flagFrames, (long long)m_usc.notMerged,
		            (long long)m_usc.maskFails);
	}
	// issue 3308: the residency's totals (all sources of the run: device rebuilds start new ones)
	if(m_opt.tiles == SceneOptions::kTilesBake)
	{
		const c5r::bake::ResidencyStats* s = m_res ? m_res->stats() : nullptr;
		const size_t used = strlen(out);
		_snprintf_s(out + used, n - used, _TRUNCATE,
		            "; residency totals: bakes %lld rebakes %lld failed %lld gray frames %lld gray after ahead %lld source failures %lld",
		            (long long)(m_resPrev[0] + (s ? s->bakes : 0)), (long long)(m_resPrev[1] + (s ? s->rebakes : 0)),
		            (long long)(m_resPrev[2] + (s ? s->failures : 0)), (long long)(m_resPrev[3] + (s ? s->grayFrames : 0)),
		            (long long)(m_resPrev[4] + (s ? s->grayFramesAfterAhead : 0)), (long long)m_sourceFailures);
	}
	if(m_opt.decals && m_opt.tiles == SceneOptions::kTilesBake)
	{   // issue 4105
		const DecalBakeCounters cur = m_res ? m_res->decalCounters() : DecalBakeCounters();
		const DecalBakeCounters& p = m_decalPrev;
		const size_t used = strlen(out);
		_snprintf_s(out + used, n - used, _TRUNCATE,
		            "; decal totals: generation %u sets %lld refused %lld in-play faults %lld changes %lld raises %lld skipped %lld bakes with "
		            "decals %lld decal bakes failed %lld sets refused by names %lld install failure %d readers %lld",
		            m_dcount.generation, (long long)m_dcount.sets, (long long)m_dcount.refused, (long long)m_dcount.inPlayFaults,
		            (long long)m_dcount.changesDrained, (long long)(p.raises + cur.raises), (long long)(p.changesSkipped + cur.changesSkipped),
		            (long long)(p.bakesWithDecals + cur.bakesWithDecals), (long long)(p.bakesFailed + cur.bakesFailed),
		            (long long)(p.setsRefused + cur.setsRefused), (int)m_decalFailed, (long long)m_dcount.readers);
	}
}

void OverlayFatalStep(Scene& s, void (*fatal)(int code, const char* why), bool& done)
{
	std::string why;
	if(done || !s.overlayFailed(why))
		return;
	done = true;
	if(fatal)
	{
		RNote("overlay: the 64-bit path cannot go on: %s; the server ends (exit code %d)", why.c_str(), kOverlayFatalExitCode);
		fatal(kOverlayFatalExitCode, why.c_str());
	}
	else
		RNote("overlay: %s; no fatal hook (HostConfig::fatal): the server draws on without the overlay", why.c_str());
}

// issue 3704: the newest pair; a new one asks for a redraw (the camera may stand still while a highlight changes)
void Scene::overlayPoll()
{
	if(!m_ovl)
		return;
	OverlayFrame f;
	const bool got = m_ovl->acquire(f) && f.srv;
	const OverlayTapReader::State st = m_ovl->state();
	if((int)st != m_ovlLoggedState)
	{
		if(st != OverlayTapReader::State::Failed)
			RNote("overlay: source state %s -> %s%s%s", m_ovlLoggedState < 0 ? "-" : OverlayStateName((OverlayTapReader::State)m_ovlLoggedState),
			      OverlayStateName(st), m_ovl->why().empty() ? "" : ": ", m_ovl->why().c_str());
		m_ovlLoggedState = (int)st;
	}
	if(st == OverlayTapReader::State::Failed && !m_ovlFailed)
	{
		// MC #701 (a), decision 5: the tap could not install; the host ends the server with this text (the fatal route)
		char b[160];
		_snprintf_s(b, sizeof(b), _TRUNCATE, "overlay tap FAILED (VPOVL_FAILED reason %u %s): ", m_ovl->failReason(),
		            OverlayFailName(m_ovl->failReason()));
		m_ovlFailWhy = std::string(b) + (m_ovl->why().empty() ? std::string("(no text)") : m_ovl->why()) +
		               "; the borders, highlights and selection cannot be drawn";   // decision 5, D125
		m_ovlFailed = true;
		RNote("LOUD: %s", m_ovlFailWhy.c_str());
	}
	if(got)
	{
		if(!m_ovlHave || f.generation != m_ovlFrame.generation || f.srv != m_ovlFrame.srv || f.slot != m_ovlFrame.slot)
		{
			ovlPairs++;
			m_dirty = true;
		}
		m_ovlFrame = f;
		m_ovlHave = true;
	}
	else
	{
		if(m_ovlHave)
			m_dirty = true;
		m_ovlHave = false;
	}
}

void Scene::idle(ID3D11DeviceContext* ctx, double budgetMs)
{
	if(m_models)   // epic 0561, ticket 4875: more library files made drawable (the identity set grows with them)
	{
		if(m_modelsIdleTaken)
			m_modelsIdleTaken = false;   // ticket 5708: the poll's job of this pass runs it, after the poll as here
		else
			modelsJoined(ModelsPollJob::kAtIdle)->idle(budgetMs);
	}
	if(!m_res || !m_rInit)
		return;
	m_res->prepareHeld(ctx, *m_r);   // ticket 0424: the visible set of a frame the fog holds (no per-frame budget)
	m_res->idle(ctx, budgetMs);
	if(m_res->takeVisibleChanged())
		m_dirty = true;
}

// ---- issue 4105: the decals (srv_render_scene.h, the block comment above DecalFatalStep) ----------------------------------

namespace {
const char* DecalStateName(uint32_t s)
{
	static const char* k[] = {"NONE", "WRITING", "READY", "FAILED", "OFF"};
	return s < 5 ? k[s] : "?";
}
const char* DecalFailName(uint32_t f)
{
	static const char* k[] = {"NONE", "PATTERN", "SEH", "LAYOUT", "TOO_BIG", "SECTION", "NAMES", "ACK_TIMEOUT"};
	return f < 8 ? k[f] : "?";
}
bool DecalLoudDue(int64_t n) { return n <= 20 || n % 100 == 0; }
}  // namespace

void Scene::decalCloseControl()
{
	if(m_decalCtl)
		UnmapViewOfFile((LPCVOID)m_decalCtl);
	m_decalCtl = nullptr;
	if(m_decalCtlMap)
		CloseHandle(m_decalCtlMap);
	m_decalCtlMap = nullptr;
}

void Scene::decalFail(const std::string& why)
{
	if(m_decalFailed)
		return;
	m_decalFailed = true;
	m_decalFailWhy = "decals cannot install: " + why +
	                 "; roads, railroads, farm fields and river beds cannot be drawn";   // decision 6 of epic 0166, D118, D125
	RNote("LOUD: %s", m_decalFailWhy.c_str());
}

void Scene::decalPoll()
{
	if(!m_opt.decals || !m_hdr || m_opt.tiles != SceneOptions::kTilesBake)
		return;
	const int64_t now = Qpc();
	// the EXE's pid: the field tap's block (written by the DLL inside the EXE at the load), before it the overlay tap's
	// (written by the composite from its first Present), so that the reader takes the generations of the load as they come
	VPShellTap tb;
	VPShellOverlayTap ob;
	uint32_t pid = SnapBlock(VPSHELL_TAP(m_hdr), tb) ? tb.exePid : 0;
	if(!pid && SnapBlock(VPSHELL_OVERLAYTAP(m_hdr), ob))
		pid = ob.exePid;
	if(pid && pid != m_decalPid)
	{
		if(m_decalPid)
			RNote("decals: the EXE's pid changed (%u -> %u): a new reader", m_decalPid, pid);
		m_decalReader.reset(new DecalTapReader(pid));
		decalCloseControl();
		m_decalCtlNextOpen = 0;
		m_decalPid = pid;
		m_decalRefusedSeen = 0;
		m_decalLoggedState = m_decalLoggedFail = 0xFFFFFFFFu;
		m_dcount.readers++;
		RNote("decals: reader for EXE pid %u (control section Local\\VPShellDecalTap.%u), install bound %.0f ms", m_decalPid, m_decalPid,
		      m_opt.decalWaitMs);
	}
	VPShellDecalTapControl cb = {};
	bool haveBlock = false;
	if(m_decalReader)
	{
		const bool got = m_decalReader->poll();
		// the control block's state and fail reason (a read-only view of our own, looked for every 250 ms while absent)
		if(!m_decalCtl && now >= m_decalCtlNextOpen)
		{
			wchar_t name[64];
			_snwprintf_s(name, _countof(name), _TRUNCATE, VPSHELL_DECALTAP_CONTROL_FMT, m_decalPid);
			m_decalCtlMap = OpenFileMappingW(FILE_MAP_READ, FALSE, name);
			m_decalCtl = m_decalCtlMap ? (const VPShellDecalTapControl*)MapViewOfFile(m_decalCtlMap, FILE_MAP_READ, 0, 0,
			                                                                         sizeof(VPShellDecalTapControl))
			                           : nullptr;
			if(!m_decalCtl)
			{
				decalCloseControl();
				m_decalCtlNextOpen = now + QpcFreq() / 4;
			}
		}
		haveBlock = m_decalCtl && SnapBlock(m_decalCtl, cb) && cb.magic == VPSHELL_DECAL_MAGIC;
		if(haveBlock)
		{
			// ticket 0958: a change the tap published (other than a FAILED it retries) is the decal wait's own progress
			if(m_decalCtlSeqSeen && cb.seq != m_decalCtlSeqSeen && cb.state != VPDTAP_FAILED)
				m_decalMarkMs = QpcToMs(now);
			m_decalCtlSeqSeen = cb.seq;
			m_dcount.state = cb.state;
			m_dcount.failReason = cb.failReason;
			if(cb.state != m_decalLoggedState || (cb.state == VPDTAP_FAILED && cb.failReason != m_decalLoggedFail))
			{
				const bool install = cb.state == VPDTAP_FAILED && (cb.failReason == VPDTAP_FAIL_PATTERN || cb.failReason == VPDTAP_FAIL_SEH);
				if(cb.state == VPDTAP_FAILED && !install)
				{
					m_dcount.inPlayFaults++;
					RNote("LOUD: decals: in play: the tap says FAILED %s (generation %u in force, the tap retries): the last good set "
					      "stays (%lld in-play faults so far)",
					      DecalFailName(cb.failReason), m_dcount.generation, (long long)m_dcount.inPlayFaults);
				}
				else
					RNote("decals: tap state %s%s%s (generation %u, load %u)", DecalStateName(cb.state), cb.state == VPDTAP_FAILED ? " " : "",
					      cb.state == VPDTAP_FAILED ? DecalFailName(cb.failReason) : "", cb.generation, cb.loadSeq);
				m_decalLoggedState = cb.state;
				m_decalLoggedFail = cb.failReason;
			}
			if(cb.state == VPDTAP_FAILED && (cb.failReason == VPDTAP_FAIL_PATTERN || cb.failReason == VPDTAP_FAIL_SEH))
				decalFail(std::string("the decal tap is FAILED ") + DecalFailName(cb.failReason) +
				          (cb.failReason == VPDTAP_FAIL_PATTERN ? " (the EXE's byte patterns do not match: this EXE cannot be read)"
				                                                 : " (an access fault while reading the EXE: the tap is off for the life of the EXE)"));
			if(cb.state == VPDTAP_OFF && !m_decalOffLogged)
			{
				m_decalOffLogged = true;
				RNote("LOUD: decals: the tap is OFF (the composite's decal_tap=0, a test switch): no decals are drawn");
			}
		}
		if(got)
		{
			const std::shared_ptr<const c5r::decal::DecalSet> cur = m_decalReader->current();
			if(cur)
			{
				m_dcount.sets++;
				m_dcount.generation = cur->generation;
				m_decalEverSet = true;
				if(haveBlock && cb.generation == cur->generation && cb.readyQpc)
					m_dcount.lastReadyToAppliedMs = QpcToMs(now - cb.readyQpc);
				RNote("decals: generation %u applied by the reader (published at qpc %.3f ms, %.1f ms before)", cur->generation,
				      haveBlock && cb.generation == cur->generation ? QpcToMs(cb.readyQpc) : -1.0, m_dcount.lastReadyToAppliedMs);
				std::string why;
				if(m_res && roadsHoldTap(cur))
					m_decalRoadsHeld = true;   // ticket 4934 W1: roadsDecalPoll hands the residency this set when the roads' compose is in
				else if(m_res && !m_res->setDecals(composedDecals(cur), why))   // epic 0431: with the Tree_Shadow decals
					decalFail(why);
				else
					m_decalRoadsHeld = false;
			}
		}
		// ticket 4934 W1 (extras.md X3.9a): while the roads' compose of the tap set in force runs on the producer's worker, its
		// changes wait in the reader's queue (bounded: an overflow becomes one change of every tile), so that no tile they raise
		// bakes with the previous composed set; composeReady bounds the wait (composeHoldMs, then the compose runs here, LOUD)
		const bool roadsHold = m_res && m_decalReader && roadsHoldTap(m_decalReader->current());
		if(!roadsHold && m_decalRoadsHeld && m_res)
		{   // the hold ended on this poll (the producer's fallback, or a compose roadsDecalPoll has not handed on yet)
			m_decalRoadsHeld = false;
			std::string why;
			if(!m_res->setDecals(composedDecals(m_decalReader->current()), why))
				decalFail(why);
		}
		// in play: images the reader refused (torn, hash, a bad record): the last good set stays
		const DecalTapCounters c = m_decalReader->counters();
		if(c.refused > m_decalRefusedSeen)
		{
			m_dcount.inPlayFaults += (int64_t)(c.refused - m_decalRefusedSeen);
			m_dcount.refused = (int64_t)c.refused;
			m_decalRefusedSeen = c.refused;
			if(DecalLoudDue(m_dcount.refused))
				RNote("LOUD: decals: in play: an image was refused (ackResult %d: %s); the last good set (generation %u) stays (%lld refused so far)",
				      m_decalReader->lastResult(), m_decalReader->lastWhy().c_str(), m_dcount.generation, (long long)m_dcount.refused);
		}
		// the changes, once the residency has a field; until then they wait in the reader's queue (bounded)
		if(m_res && m_res->fieldReady() && !roadsHold && m_decalReader->drainChanges(m_decalChanges))
		{
			m_dcount.changesDrained += (int64_t)m_decalChanges.size();
			const double signal = haveBlock && cb.readyQpc ? QpcToMs(cb.readyQpc) : QpcToMs(now);
			m_res->decalChanges(m_decalChanges, signal);
			m_decalChanges.clear();
		}
	}
	// install: a decal set within decalWaitMs after the first field with a valid camera grid (not with the tap OFF).
	// Ticket 0491 (fog-of-war.md 7.6): the wait counts from the EXE's progress, not only from the field. On 9074's huge late
	// loads the EXE is still loading after the map's first frame: its first map scene (the overlay tap's first copy of this
	// load) came 12.4-13.7 s after it, and the decal tap's builds restarted while the EXE's decal batches still moved; T1100
	// failed here 20.0 s after the field twice (runs a1, d1), and with a long bound (d2) the first set came 22.7 s after the
	// field, 9.0 s after the first map scene. So with an overlay source decalWaitMs counts from the EXE's first map scene of
	// this load (a pair of another generation than at the wait's start); until that scene comes the wait lasts up to
	// decalWaitMs * kDecalSlowFactor from the field (120 s at the product's 20 s), one note when decalWaitMs passes. Without an
	// overlay source the wait counts from the field as before. A tap that never publishes still fails: decalWaitMs after the
	// first map scene, or at the bound. Ticket 0958 (terrain-bake-slow-first-use.md 7.6): both counts are LoadWaitClocks (time
	// without load progress: the EXE's reads, a change the decal tap published; of a stall of the server itself at most
	// kLoadWaitStepCapMs counts), so a slow disk holds the wait while the EXE still reads; the record moved into Scene's members.
	if(!m_decalEverSet && !m_decalFailed && m_haveField)
	{
		static const double kDecalSlowFactor = 6.0;
		const double nowMs = QpcToMs(now);
		VPShellCamera cam;
		if(!m_decalWaitFrom && SnapCamera(m_hdr, cam) && cam.gridValid == 1)
		{
			m_decalWaitFrom = now;
			m_decalPairGen0 = m_ovlHave ? m_ovlFrame.generation : 0;
			m_decalSceneFrom = 0;
			m_decalSlowNoted = m_decalHeldNoted = false;
			m_decalClockField.start(nowMs);
			m_decalClockScene.stop();
		}
		if(m_decalWaitFrom && m_ovl && !m_decalSceneFrom && m_ovlHave && m_ovlFrame.generation != m_decalPairGen0)
		{
			m_decalSceneFrom = now;
			m_decalClockScene.start(nowMs);
			if(m_decalSlowNoted)
				RNote("decals: the EXE drew its first map scene of the load %.0f ms after the field (overlay pair generation %u): the "
				      "decal wait's %.0f ms count from here (ticket 0491)", QpcToMs(now - m_decalWaitFrom), m_ovlFrame.generation,
				      m_opt.decalWaitMs);
		}
		const double mark = m_decalWaitFrom ? loadProgressMark(now, m_decalMarkMs) : -1.0;
		m_decalClockField.step(nowMs, mark, "decals", "decal set");   // ticket 5109: the notes from the field's clock only
		m_decalClockScene.step(nowMs, mark);
		const double waited = m_decalWaitFrom ? QpcToMs(now - m_decalWaitFrom) : 0.0;
		const double slowMs = m_opt.decalWaitMs * kDecalSlowFactor;
		// the wait's own start: the first map scene with an overlay source, else the field
		const bool counting = !m_ovl || m_decalSceneFrom != 0;
		const LoadWaitClock& own = !m_ovl ? m_decalClockField : m_decalClockScene;
		const double sinceStart = counting ? own.countedMs : 0.0;
		const double fieldCounted = m_decalClockField.countedMs;
		if(m_decalWaitFrom && !(haveBlock && cb.state == VPDTAP_OFF) &&
		   ((counting && sinceStart > m_opt.decalWaitMs) || fieldCounted > slowMs))
		{
			char b[900];
			_snprintf_s(b, sizeof(b), _TRUNCATE,
			            "no decal set within %.0f ms after the load (EXE pid %u; control block %s, state %s %s, generation %u; the reader: "
			            "%llu refused, last: %s; %.0f ms after the field, %s; the slow-load bound %.0f ms, ticket 0491; %s)",
			            m_opt.decalWaitMs, m_decalPid, haveBlock ? "present" : "absent (a composite without the decal tap?)",
			            haveBlock ? DecalStateName(cb.state) : "-", haveBlock && cb.state == VPDTAP_FAILED ? DecalFailName(cb.failReason) : "",
			            haveBlock ? cb.generation : 0, m_decalReader ? (unsigned long long)m_decalReader->counters().refused : 0ull,
			            m_decalReader && !m_decalReader->lastWhy().empty() ? m_decalReader->lastWhy().c_str() : "-", waited,
			            !m_ovl ? "counted from the field (no overlay source)"
			                   : (m_decalSceneFrom ? "counted from the EXE's first map scene of the load" : "the EXE drew no map scene of the load"),
			            slowMs, loadProgressText(counting ? own : m_decalClockField).c_str());
			decalFail(b);
		}
		else if(m_decalWaitFrom && m_ovl && !m_decalSceneFrom && !m_decalSlowNoted && fieldCounted > m_opt.decalWaitMs)
		{
			m_decalSlowNoted = true;
			RNote("decals: no decal set %.0f ms after the field, and the EXE has drawn no map scene of the load yet (its load goes on): "
			      "the %.0f ms count from that scene, at most %.0f ms from the field (decalWaitMs x %.0f; ticket 0491)",
			      waited, m_opt.decalWaitMs, slowMs, kDecalSlowFactor);
		}
		// ticket 0958: once the wall time passes a bound while the load's progress holds the count, one note with the numbers
		if(m_decalWaitFrom && !m_decalFailed && !m_decalHeldNoted &&
		   ((counting && own.wallMs(nowMs) > m_opt.decalWaitMs && sinceStart <= m_opt.decalWaitMs) ||
		    (m_decalClockField.wallMs(nowMs) > slowMs && fieldCounted <= slowMs)))
		{
			m_decalHeldNoted = true;
			RNote("decals: no decal set %.0f ms after the field (%s), the wait goes on: %s", waited,
			      counting ? (m_ovl ? "counted from the EXE's first map scene" : "counted from the field") : "the slow-load bound from the field",
			      loadProgressText(counting ? own : m_decalClockField).c_str());
		}
	}
}

// ticket 0958: the newest load-progress mark at nowQpc (QpcToMs; -1 none): the EXE's reads (sampled at most every 20 ms)
// or ownMarkMs (a wait's own mark), whichever is newer.
double Scene::loadProgressMark(int64_t nowQpc, double ownMarkMs)
{
	if(m_loadSource < 0)
	{
		char v[32] = {};
		const DWORD n = GetEnvironmentVariableA("C5_RENDER_LOAD_PROGRESS_PID", v, (DWORD)sizeof(v));
		if(n > 0 && n < sizeof(v))
		{
			m_loadTestPid = (uint32_t)strtoul(v, nullptr, 10);
			m_loadSource = m_loadTestPid ? 2 : 0;
			RNote("scene: C5_RENDER_LOAD_PROGRESS_PID=%s (TEST ONLY): the install waits count %s (ticket 0958)", v,
			      m_loadTestPid ? "the reads of that pid as the load's progress" : "no reads (only the server's own stalls are left out)");
		}
		else
			m_loadSource = 1;
	}
	if(m_loadSource != 0 && (!m_loadSampleQpc || QpcToMs(nowQpc - m_loadSampleQpc) >= 20.0))
	{
		m_loadSampleQpc = nowQpc;
		const uint32_t pid = m_loadSource == 2 ? m_loadTestPid : exePid();
		if(pid != m_loadPid)
		{
			if(m_loadProc)
				CloseHandle(m_loadProc);
			m_loadProc = pid ? OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid) : nullptr;
			m_loadPid = pid;
			m_loadProg = LoadProgress();
			if(pid && !m_loadProc)
				RNote("scene: install waits: OpenProcess(pid %u, query) failed, error %lu: the EXE's reads are not counted as the "
				      "load's progress; the waits count the server's time (its own stalls left out; ticket 0958)", pid, GetLastError());
			else if(m_loadProc)
				RNote("scene: install waits: the reads of pid %u are the load's progress (a mark per %llu KiB read, no wait time counts "
				      "%.0f ms after a mark, at most %.0f ms per step; ticket 0958)", pid, (unsigned long long)(kLoadProgressBytes / 1024),
				      kLoadProgressHoldMs, kLoadWaitStepCapMs);
		}
		IO_COUNTERS io;
		if(m_loadProc && GetProcessIoCounters(m_loadProc, &io))
			m_loadProg.sample(QpcToMs(nowQpc), io.ReadTransferCount);
	}
	return ownMarkMs > m_loadProg.lastMarkMs ? ownMarkMs : m_loadProg.lastMarkMs;
}

std::string Scene::loadProgressText(const LoadWaitClock& c) const
{
	char b[520];
	_snprintf_s(b, sizeof(b), _TRUNCATE,
	            "%.0f ms of it without load progress, %.0f ms held by progress, %.0f ms of the server's own stalls not counted; the "
	            "reads of pid %u: %.1f MB in all, %llu marks of %llu KiB; ticket 0958",
	            c.countedMs, c.heldMs, c.stalledMs, m_loadPid, (double)m_loadProg.bytes / (1024.0 * 1024.0),
	            (unsigned long long)m_loadProg.marks, (unsigned long long)(kLoadProgressBytes / 1024));
	std::string s = b;
	if(c.boxedMs > 0)   // ticket 5109
	{
		_snprintf_s(b, sizeof(b), _TRUNCATE, "; %.0f ms in %u box(es) of the EXE not counted (ticket 5109)", c.boxedMs,
		            c.box.episodes + (c.box.inBox ? 1u : 0u));
		s += b;
	}
	return s;
}

// epic 0431, ticket 4554 (trees.md 13.8): the forest's Tree_Shadow decals built or dropped since the last call. The
// residency gets the composed set first, then the change (P13); the change's generation lies in the forest's band
// (kForestDecalGenBase + n), which ResidencySource::decalChanges never skips. Without a residency or a tap set the change
// is dropped: the decals join the set when the tap's first set arrives (decalPoll composes it), and a new field bakes
// every tile from the set in force.
void Scene::forestDecalPoll()
{
	if(!m_forest)
		return;
	std::vector<DecalChange> fch;
	if(!m_forest->takeDecalChanges(fch))
		return;
	const std::shared_ptr<const c5r::decal::DecalSet> cur = m_decalReader ? m_decalReader->current() : nullptr;
	if(!m_res || !cur)
		return;
	std::string why;
	if(!m_res->setDecals(composedDecals(cur), why))
	{
		decalFail(why);   // an install failure (setDecals): as decalPoll's refusal
		return;
	}
	if(m_res->fieldReady())
		m_res->decalChanges(fch, QpcToMs(Qpc()));
	m_dirty = true;
}

// Ticket 5732 (live-options.md 6.5): a load took the farm producer away. The load's decal set comes before its field, so it
// was joined while the producer was still there, and a field of the last one's size keeps every tile whose heights are the
// same with its bake: the server's fields would stay in both until the game's next set. So, once: the set joined again as
// the scene is now, and every tile raised. Not before the set of the newest load is there (an older one's would end the
// bake-ahead's wait for it; decalPoll joins that set, but its changes name the game's own decals only) and not while the
// roads hold it. The debt is the tiles', not the game's: it outlives a load broken off or a change back to 1.
void Scene::farmRejoinStep()
{
	if(!m_farmRejoin || !m_res || !m_res->fieldReady())
		return;
	const std::shared_ptr<const c5r::decal::DecalSet> cur = m_decalReader ? m_decalReader->current() : nullptr;
	if(!cur || cur->loadSeq != m_fieldLoadSeq || roadsHoldTap(cur))
		return;
	m_farmRejoin = false;
	std::string why;
	if(!m_res->setDecals(composedDecals(cur), why))
	{
		decalFail(why);   // as decalPoll's refusal
		return;
	}
	DecalChange c;
	c.generation = c.previousGeneration = cur->generation;
	c.all = true;
	m_res->decalChanges(std::vector<DecalChange>(1, c), QpcToMs(Qpc()));   // waits with a set whose textures still load
	RNote("farmfields: the producer went with load %u: decal set generation %u joined again without it, every tile baked again "
	      "(ticket 5732)", m_fieldLoadSeq, cur->generation);
	m_dirty = true;
}

// epic 0528, ticket 4852 (farm-fields-layout.md 13): the farm producer's step (ids, farm_types.xml, a finished
// production from its worker, a new input to it), then as forestDecalPoll: the composed set to the residency, then the
// change in the producer's band (kFarmDecalGenBase + n). A production that changed the decals without a change to send
// (the first one of a load before the residency has a field) still hands the residency the composed set.
void Scene::farmDecalPoll()
{
	farmRejoinStep();
	if(!m_farm)
		return;
	const bool changed = m_farm->refresh();
	if(m_farm->footprintVersion() != m_farmCutSeen)
	{   // ticket 4853 (farm-fields-layout.md 10.1, 14): the fields' footprints join the forest's cut source (bit 0x01, as the
		// EXE's farm manager stamps them); the forest's next poll sees the cut generation move and rebuilds its built plots
		m_farmCutSeen = m_farm->footprintVersion();
		CutOverlaySlot().set(m_farm->footprint());
		m_farmCutSets++;
	}
	std::vector<DecalChange> fch;
	const bool any = m_farm->takeDecalChanges(fch);
	if(!changed && !any)
		return;
	const std::shared_ptr<const c5r::decal::DecalSet> cur = m_decalReader ? m_decalReader->current() : nullptr;
	if(!m_res || !cur)
		return;
	std::string why;
	if(!m_res->setDecals(composedDecals(cur), why))
	{
		decalFail(why);   // an install failure (setDecals): as decalPoll's refusal
		return;
	}
	if(any && m_res->fieldReady())
		m_res->decalChanges(fch, QpcToMs(Qpc()));
	m_dirty = true;
}

// ticket 4934 (docs/extras/roads.md 4b): the road producer's step, as farmDecalPoll: a finished production from its worker,
// a new input to it, then the composed set to the residency and the change in the roads' band (kRoadDecalGenBase + n).
void Scene::roadsDecalPoll()
{
	if(!m_roads)
		return;
	const bool changed = m_roads->refresh();
	if(m_roads->cutVersion() != m_roadsCutSeen)
	{   // MC #7664 option (A): our roads' cells cut the trees (bit 0x02, ORed in) and the EXE's own route cells on bare plots
		// are cleared from its grid; the forest's next poll sees the cut generation move and rebuilds its built plots
		m_roadsCutSeen = m_roads->cutVersion();
		CutOverlaySlot().setRoads(m_roads->footprint(), m_roads->stockClear());
	}
	// ticket 4934 W1 (extras.md X3.9a): threaded, the compose of (the tap set in force, the roads in force) runs on the
	// producer's worker; until it is in, the roads' changes stay in the producer (their tiles must bake with the new set)
	// (one read of the reader's set for the whole step: a newer set read later could not be composed yet)
	const std::shared_ptr<const c5r::decal::DecalSet> cur = m_decalReader ? m_decalReader->current() : nullptr;
	if(m_res && roadsHoldTap(cur))
		return;
	std::vector<srvextras::RoadsChange> rch;
	const bool any = m_roads->takeDecalChanges(rch);
	if(!changed && !any && !m_decalRoadsHeld)
		return;
	if(!m_res || !cur)
		return;
	std::string why;
	m_decalRoadsHeld = false;   // ticket 4934 W1: decalPoll's held set goes in here (decalPoll drains its changes next)
	if(!m_res->setDecals(composedDecals(cur), why))
	{
		decalFail(why);   // an install failure (setDecals): as decalPoll's refusal
		return;
	}
	if(any && m_res->fieldReady())
	{
		std::vector<DecalChange> dch;
		for(srvextras::RoadsChange& r : rch)
		{
			DecalChange c;
			c.generation = r.generation;
			c.previousGeneration = r.previousGeneration;
			memcpy(c.worldRect, r.worldRect, sizeof(c.worldRect));
			c.rects = std::move(r.rects);
			c.areaTiles = std::move(r.areaTiles);
			dch.push_back(std::move(c));
		}
		m_res->decalChanges(dch, QpcToMs(Qpc()));
	}
	m_dirty = true;
}

c5r::Status Scene::loadDecalImage(const uint8_t* image, size_t n, std::string* why)
{
	if(!m_res)
	{
		if(why)
			*why = "no residency (render_tiles=bake with render_decals=1 is needed for decals)";
		return c5r::Status::fail(c5r::Err::NotFound, "no residency");
	}
	if(!m_decalReader)
		m_decalReader.reset(new DecalTapReader(0));   // a reader without a tap: only its file entry is used
	const c5r::Status st = m_decalReader->loadImage(image, n);
	if(!st.ok())
	{
		if(why)
			*why = "the decal reader refuses the image: " + st.str();
		return st;
	}
	const std::shared_ptr<const c5r::decal::DecalSet> cur = m_decalReader->current();
	m_dcount.sets++;
	m_dcount.generation = cur ? cur->generation : 0;
	m_decalEverSet = cur != nullptr;
	std::string w;
	if(!m_res->setDecals(composedDecals(cur), w, true))   // epic 0431: with the Tree_Shadow decals; ticket 5858: every name
	{
		if(why)
			*why = w;
		return c5r::Status::fail(c5r::Err::BadLayout, w);
	}
	if(m_decalReader->drainChanges(m_decalChanges))
	{
		if(m_res->fieldReady())
		{
			m_dcount.changesDrained += (int64_t)m_decalChanges.size();
			m_res->decalChanges(m_decalChanges, QpcToMs(Qpc()));
		}
		m_decalChanges.clear();
	}
	RNote("decals: generation %u (load %u) applied from a file (%zu bytes): %zu decals", m_dcount.generation, cur ? cur->loadSeq : 0u, n,
	      cur ? cur->decals.size() : (size_t)0);
	return c5r::Status::Ok();
}

void DecalFatalStep(Scene& s, void (*fatal)(int code, const char* why), bool& done)
{
	std::string why;
	if(done || !s.decalFailed(why))
		return;
	done = true;
	if(fatal)
	{
		RNote("decals: the 64-bit path cannot go on: %s; the server ends (exit code %d)", why.c_str(), kDecalFatalExitCode);
		fatal(kDecalFatalExitCode, why.c_str());
	}
	else
		RNote("decals: %s; no fatal hook (HostConfig::fatal): the server draws on without new decals", why.c_str());
}

// ---- epic 0301, issue 3903: the height field's file entry and the settle call (srv_render_scene.h) ---------------------
c5r::Status Scene::loadField(const uint8_t* c5hf, size_t bytes, uint32_t loadSeq, const VPShellCamera* cam)
{
	const bool haveCam = cam && cam->gridValid == 1;
	if(haveCam && cam->gridSeq != loadSeq)
		return c5r::Status::fail(c5r::Err::BadLayout, "stale: the camera block's grid seq is " + std::to_string(cam->gridSeq) +
		                                                  ", the field's load seq " + std::to_string(loadSeq));
	if(!c5hf || bytes < c5h::kTapHeaderSize)
		return c5r::Status::fail(c5r::Err::Truncated, "payload " + std::to_string(bytes) + " bytes, below the C5HF header");
	c5h::HeightGrid g;
	const c5r::Status st = c5h::readTap(c5hf, bytes, g);
	if(!st.ok())
		return st;
	if(haveCam && (cam->samplesX != g.samplesX || cam->samplesY != g.samplesY))
		return c5r::Status::fail(c5r::Err::BadLayout, "map size: C5HF " + std::to_string(g.samplesX) + "x" + std::to_string(g.samplesY) +
		                                                  " samples, the camera block's grid " + std::to_string(cam->samplesX) + "x" +
		                                                  std::to_string(cam->samplesY));
	RNote("terrain: recorded field of load seq %u loaded: %ux%u plots, %llu bytes", loadSeq, g.mapW, g.mapH, (unsigned long long)bytes);
	if(m_res)
		m_res->prepJoin();   // ticket 0712: the bake's prep worker reads m_grid until it is joined
	m_grid = std::move(g);
	m_haveGrid = true;
	m_wonderDirty = m_wonderOn;   // ticket 5512
	m_fieldLoadSeq = loadSeq;
	if(!applyField(wantTilePlots()))
		return c5r::Status::fail(c5r::Err::NotFound, "the field was not applied (renderer not initialised or setHeightField failed; logged)");
	return c5r::Status::Ok();
}

c5r::Status Scene::settle(ID3D11DeviceContext* ctx, const SceneFrame& f, uint32_t w, uint32_t h, double maxMs, SettleResult* out)
{
	if(!out)
		return c5r::Status::fail(c5r::Err::BadLayout, "settle: no result");
	*out = SettleResult();
	if(!m_res)
	{
		out->settled = true;   // render_tiles=none or tap: nothing of the server's own to wait for
		out->what = m_tap ? "tile source: the EXE's caches (tap), nothing to settle" : "no tile source, nothing to settle";
		return c5r::Status::Ok();
	}
	if(!m_rInit)
		return c5r::Status::fail(c5r::Err::NotFound, "settle: renderer not initialised");
	ViewInfo vi;
	vi.frameId = f.frameId;
	memcpy(vi.camWorld, f.cam.camWorld, sizeof(vi.camWorld));
	memcpy(vi.view, f.cam.view[0], sizeof(vi.view));
	memcpy(vi.proj, f.cam.proj, sizeof(vi.proj));
	vi.width = w;
	vi.height = h;
	return m_res->settle(ctx, *m_r, vi, maxMs, out);
}

// ---- epic 0301, issue 3911: decide()'s fog step for the offline player (srv_render_scene.h fowAdmit) ------------------
bool Scene::fowAdmit(const VPShellCamera& cam, double nowMs)
{
	const OverlayTapReader::State os = m_ovl ? m_ovl->state() : OverlayTapReader::State::Absent;
	return m_fow.admit(cam, m_grid.mapW, m_grid.mapH, m_grid.wrapX, m_ovl ? &os : nullptr, m_ovlHave ? &m_ovlFrame : nullptr, nowMs);
}

bool Scene::cameraPending() const
{
	if(!m_hdr)
		return false;
	const uint32_t s = *(const volatile uint32_t*)&VPSHELL_CAMERA(m_hdr)->seq;
	return s != 0 && !(s & 1) && s != m_lastCamSeq;
}

// ---- issue 4308 (epic 0169): the models' shadow and the polar ice (srv_render_scene.h, the block comment above
// ShadowSource; terrain-surface.md 11.10, polar-ice.md 10) ----------------------------------------------------------------

namespace {
class TapShadowSource : public ShadowSource
{
public:
	TapShadowSource(uint32_t pid, VPShellHeader* hdr, ID3D11Device* dev) : m_r(pid, hdr, dev) {}
	bool acquire(ShadowFrame& out) override { return m_r.acquire(out); }
	ShadowTapReader::State state() const override { return m_r.state(); }
	uint32_t failReason() const override { return m_r.failReason(); }
	std::string why() const override { return m_r.lastWhy(); }
	int64_t refusedCount() const override { return m_r.refused; }
	int64_t staleCount() const override { return m_r.stale; }

private:
	ShadowTapReader m_r;
};

class TapIceSource : public IceSource
{
public:
	TapIceSource(uint32_t pid, VPShellHeader* hdr) : m_r(pid, hdr) {}
	bool poll(uint32_t have) override { return m_r.poll(have); }
	std::shared_ptr<const c5r::ice::Mesh> mesh() const override { return m_r.mesh(); }
	uint32_t generation() const override { return m_r.generation(); }
	uint32_t loadSeq() const override { return m_r.loadSeq(); }
	IceTapReader::State state() const override { return m_r.state(); }
	bool installFailure() const override { return m_r.installFailure(); }
	std::string why() const override { return m_r.lastWhy(); }
	int64_t refusedCount() const override { return m_r.refused; }

private:
	IceTapReader m_r;
};

ID3D11ShaderResourceView* OnePixel(ID3D11Device* dev, uint32_t rgba)
{
	D3D11_TEXTURE2D_DESC d = {};
	d.Width = d.Height = 1;
	d.MipLevels = d.ArraySize = 1;
	d.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
	d.SampleDesc.Count = 1;
	d.Usage = D3D11_USAGE_IMMUTABLE;
	d.BindFlags = D3D11_BIND_SHADER_RESOURCE;
	D3D11_SUBRESOURCE_DATA s = {&rgba, 4, 4};
	ID3D11Texture2D* t = nullptr;
	ID3D11ShaderResourceView* v = nullptr;
	if(FAILED(dev->CreateTexture2D(&d, &s, &t)))
		return nullptr;
	dev->CreateShaderResourceView(t, nullptr, &v);
	t->Release();
	return v;
}
}  // namespace

std::unique_ptr<ShadowSource> MakeTapShadowSource(uint32_t exePid, VPShellHeader* hdr, ID3D11Device* dev)
{
	return std::unique_ptr<ShadowSource>(new TapShadowSource(exePid, hdr, dev));
}

std::unique_ptr<IceSource> MakeTapIceSource(uint32_t exePid, VPShellHeader* hdr)
{
	return std::unique_ptr<IceSource>(new TapIceSource(exePid, hdr));
}

namespace {
class StaticIceSource : public IceSource
{
public:
	std::shared_ptr<const c5r::ice::Mesh> m;
	uint32_t gen = 1, load = 0;
	bool poll(uint32_t have) override { return m && gen != have; }
	std::shared_ptr<const c5r::ice::Mesh> mesh() const override { return m; }
	uint32_t generation() const override { return gen; }
	uint32_t loadSeq() const override { return load; }
	IceTapReader::State state() const override { return IceTapReader::State::Active; }
	bool installFailure() const override { return false; }
	std::string why() const override { return "render_test_ice_file (a test key)"; }
};
}  // namespace

std::unique_ptr<IceSource> MakeStaticIceSource(std::shared_ptr<const c5r::ice::Mesh> mesh, uint32_t generation, uint32_t loadSeq)
{
	std::unique_ptr<StaticIceSource> s(new StaticIceSource());
	s->m = mesh;
	s->gen = generation ? generation : 1;
	s->load = loadSeq;
	return std::unique_ptr<IceSource>(s.release());
}

const char* ShadowStateName(ShadowTapReader::State s)
{
	switch(s)
	{
	case ShadowTapReader::State::Absent: return "ABSENT";
	case ShadowTapReader::State::Off: return "OFF";
	case ShadowTapReader::State::Waiting: return "WAITING";
	case ShadowTapReader::State::Active: return "ACTIVE";
	case ShadowTapReader::State::Failed: return "FAILED";
	}
	return "?";
}

const char* IceStateName(IceTapReader::State s)
{
	switch(s)
	{
	case IceTapReader::State::Absent: return "ABSENT";
	case IceTapReader::State::Off: return "OFF";
	case IceTapReader::State::Waiting: return "WAITING";
	case IceTapReader::State::Active: return "ACTIVE";
	case IceTapReader::State::Failed: return "FAILED";
	}
	return "?";
}

bool ShadowCopiesFromFrame(const ShadowFrame& f, float wrapPeriod, ShadowCopies& out, std::string& why)
{
	out = ShadowCopies();
	if(f.numViews == 0 || f.numViews > VPSHELL_SHADOW_MAX_VIEWS)
	{
		why = "numViews " + std::to_string(f.numViews) + " outside 1.." + std::to_string(VPSHELL_SHADOW_MAX_VIEWS);
		return false;
	}
	for(uint32_t v = 0; v < f.numViews; ++v)
		if(!Finite16(f.matrices[v]))
		{
			why = "the ShadowMatrix0 of view " + std::to_string(v) + " is not finite";
			return false;
		}
	const float* m0 = f.matrices[0];
	memcpy(out.matrix[1], m0, sizeof(out.matrix[1]));
	const bool wraps = std::isfinite(wrapPeriod) && wrapPeriod > 0;
	// row 0's largest element estimates k W from row 3's move (terrain-surface.md 11 S3: row 3 moved by k W times row 0)
	int jMax = 0;
	for(int j = 1; j < 4; ++j)
		if(std::fabs(m0[j]) > std::fabs(m0[jMax]))
			jMax = j;
	for(uint32_t v = 1; v < f.numViews; ++v)
	{
		const float* p = f.matrices[v];
		int k = 0;
		if(wraps && m0[jMax] != 0.0f)
		{
			double scale = 0;
			for(int i = 0; i < 16; ++i)
				scale = std::max(scale, std::max(std::fabs((double)m0[i]), std::fabs((double)p[i])));
			const double tol = 1e-5 * scale;
			const double d = ((double)p[12 + jMax] - (double)m0[12 + jMax]) / (double)m0[jMax];   // world units
			const double kk = std::floor(d / wrapPeriod + 0.5);
			bool same = kk == 1.0 || kk == -1.0;
			for(int i = 0; same && i < 12; ++i)
				same = std::fabs((double)p[i] - (double)m0[i]) <= tol;
			for(int j = 0; same && j < 4; ++j)
				same = std::fabs((double)p[12 + j] - ((double)m0[12 + j] + kk * wrapPeriod * (double)m0[j])) <=
				       std::max(tol, 1e-5 * std::fabs(kk * wrapPeriod * (double)m0[j]));
			if(same)
				k = (int)kk;
		}
		if(k == 0 || out.fromExe[k + 1])
		{
			out.unmatchedViews++;
			continue;
		}
		memcpy(out.matrix[k + 1], p, sizeof(out.matrix[k + 1]));
		out.fromExe[k + 1] = true;
	}
	for(int k = -1; k <= 1; k += 2)
		if(!out.fromExe[k + 1])
			MoveX(m0, wraps ? (double)k * wrapPeriod : 0.0, out.matrix[k + 1]);
	return true;
}

uint32_t Scene::exePid() const
{
	if(!m_hdr)
		return 0;
	VPShellTap tb;
	VPShellOverlayTap ob;
	uint32_t pid = SnapBlock(VPSHELL_TAP(m_hdr), tb) ? tb.exePid : 0;
	if(!pid && SnapBlock(VPSHELL_OVERLAYTAP(m_hdr), ob))
		pid = ob.exePid;
	return pid;
}

void Scene::shadowFail(const std::string& why)
{
	if(m_shFailed)
		return;
	m_shFailed = true;
	m_shFailWhy = "the models' shadow cannot install: " + why +
	              "; the shadows of units, cities and improvements on the ground cannot be drawn";   // epic 0169, D118, D125
	RNote("LOUD: %s", m_shFailWhy.c_str());
}

void Scene::iceFail(const std::string& why)
{
	if(m_iceFailed)
		return;
	m_iceFailed = true;
	m_iceFailWhy = "the polar ice cannot install: " + why + "; the ice at the poles cannot be drawn";   // epic 0169, D118, D125
	RNote("LOUD: %s", m_iceFailWhy.c_str());
}

void Scene::shadowPoll()
{
	if(!m_opt.shadow)
		return;
	const int64_t now = Qpc();
	if(!m_shExternal && m_dev)
	{
		const uint32_t pid = exePid();
		if(pid && pid != m_shPid)
		{
			if(m_shPid)
				RNote("shadow: the EXE's pid changed (%u -> %u): a new reader", m_shPid, pid);
			m_shSrc = MakeTapShadowSource(pid, m_hdr, m_dev);
			m_shPid = pid;
			m_shHave = false;
			m_shLoggedState = -1;
			m_shRefusedSeen = 0;
			m_shc.readers++;
			RNote("shadow: reader for EXE pid %u (section Local\\VPShellShadowTap.%u), install bound %.0f ms", pid, pid, m_opt.shadowWaitMs);
		}
	}
	if(!m_shSrc)
		return;
	ShadowFrame f;
	const bool got = m_shSrc->acquire(f);
	const ShadowTapReader::State st = m_shSrc->state();
	if((int)st != m_shLoggedState)
	{
		if(st != ShadowTapReader::State::Failed)
			RNote("shadow: source state %s -> %s%s%s", m_shLoggedState < 0 ? "-" : ShadowStateName((ShadowTapReader::State)m_shLoggedState),
			      ShadowStateName(st), m_shSrc->why().empty() ? "" : ": ", m_shSrc->why().c_str());
		m_shLoggedState = (int)st;
	}
	if(st == ShadowTapReader::State::Failed)
		shadowFail(m_shSrc->why().empty() ? std::string("the shadow tap is FAILED (no text)") : m_shSrc->why());
	if(st == ShadowTapReader::State::Off && !m_shOffLogged)
	{
		m_shOffLogged = true;
		RNote("LOUD: shadow: the tap is OFF (the composite's shadow_tap=0, a test switch): no models' shadows are drawn");
	}
	// in play: slots the reader refused (its own LOUD line names each); the last triple stays (D132)
	if(m_shSrc->refusedCount() > m_shRefusedSeen)
		m_shRefusedSeen = m_shSrc->refusedCount();
	if(got)
	{
		if(!m_shHave || f.generation != m_shFrame.generation || f.srv != m_shFrame.srv || f.slot != m_shFrame.slot)
		{
			m_shc.triples++;
			m_dirty = true;
		}
		m_shFrame = f;
		m_shHave = true;
	}
	else
	{
		if(m_shHave)
			m_dirty = true;
		m_shHave = false;
	}
	// install: a section within shadowWaitMs after the first field with a valid camera grid (Absent = no section). Ticket 0958:
	// shadowWaitMs of time without load progress (m_shClock: the EXE's reads hold it, the server's own stalls count at most
	// kLoadWaitStepCapMs), so a slow disk never ends the wait while the EXE still loads
	if(m_opt.shadowWaitMs > 0 && !m_shFailed && !m_shExternal && m_haveField && st == ShadowTapReader::State::Absent)
	{
		VPShellCamera cam;
		if(!m_shWaitFrom && m_hdr && SnapCamera(m_hdr, cam) && cam.gridValid == 1)
		{
			m_shWaitFrom = now;
			m_shClock.start(QpcToMs(now));
		}
		if(m_shWaitFrom)
			m_shClock.step(QpcToMs(now), loadProgressMark(now), "shadows", "shadow tap");   // ticket 5109: boxes left out
		if(m_shWaitFrom && m_shClock.countedMs > m_opt.shadowWaitMs)
		{
			char b[600];
			_snprintf_s(b, sizeof(b), _TRUNCATE,
			            "no shadow tap section within %.0f ms after the load (EXE pid %u; a composite without the shadow tap?; %.0f ms after "
			            "the field, %s)",
			            m_opt.shadowWaitMs, m_shPid, QpcToMs(now - m_shWaitFrom), loadProgressText(m_shClock).c_str());
			shadowFail(b);
		}
	}
	else if(st != ShadowTapReader::State::Absent)
	{
		m_shWaitFrom = 0;
		m_shClock.stop();
	}
}

void Scene::iceApply()
{
	if(!m_iceReady || !m_iceMesh)
		return;
	const c5r::Status st = m_ice->setMesh(*m_iceMesh);
	if(!st.ok())
	{
		m_icec.meshRefused++;
		RNote("LOUD: ice: in play: the module refused the mesh of generation %u: %s (%lld refused so far)", m_iceGen, st.str().c_str(),
		      (long long)m_icec.meshRefused);
	}
}

void Scene::icePoll()
{
	if(!m_opt.ice)
		return;
	const int64_t now = Qpc();
	if(!m_iceExternal)
	{
		const uint32_t pid = exePid();
		if(pid && pid != m_icePid)
		{
			if(m_icePid)
				RNote("ice: the EXE's pid changed (%u -> %u): a new reader", m_icePid, pid);
			m_iceSrc = MakeTapIceSource(pid, m_hdr);
			m_icePid = pid;
			m_iceSrcGen = 0;
			m_iceLoggedState = -1;
			m_icec.readers++;
			RNote("ice: reader for EXE pid %u, install bound %.0f ms (0: none)", pid, m_opt.iceWaitMs);
		}
	}
	if(!m_iceSrc)
		return;
	const bool got = m_iceSrc->poll(m_iceSrcGen);
	const IceTapReader::State st = m_iceSrc->state();
	if((int)st != m_iceLoggedState)
	{
		if(st != IceTapReader::State::Failed)
			RNote("ice: source state %s -> %s%s%s", m_iceLoggedState < 0 ? "-" : IceStateName((IceTapReader::State)m_iceLoggedState),
			      IceStateName(st), m_iceSrc->why().empty() ? "" : ": ", m_iceSrc->why().c_str());
		m_iceLoggedState = (int)st;
	}
	if(m_iceSrc->installFailure() || st == IceTapReader::State::Failed)
		iceFail(m_iceSrc->why().empty() ? std::string("the ice tap is FAILED (no text)") : m_iceSrc->why());
	if(st == IceTapReader::State::Off && !m_iceOffLogged)
	{
		m_iceOffLogged = true;
		RNote("LOUD: ice: the tap is OFF (the composite's ice_tap=0, a test switch): no polar ice is drawn");
	}
	if(got)
	{
		const std::shared_ptr<const c5r::ice::Mesh> mesh = m_iceSrc->mesh();
		const uint32_t gen = m_iceSrc->generation();
		m_iceSrcGen = gen;   // asked once: a mesh the module refuses is not offered again
		if(mesh)
		{
			c5r::Status st2 = c5r::Status::Ok();
			if(m_iceReady)
				st2 = m_ice->setMesh(*mesh);
			if(st2.ok())
			{
				m_iceMesh = mesh;
				m_iceGen = gen;
				m_iceLoadSeq = m_iceSrc->loadSeq();
				m_icec.meshes++;
				m_icec.generation = gen;
				m_icec.chunks = (uint32_t)mesh->chunks.size();
				m_dirty = true;
				RNote("ice: mesh of generation %u (load %u) applied: %zu chunks, VB %zu B, IB %zu B", gen, m_iceLoadSeq, mesh->chunks.size(),
				      mesh->vb.size(), mesh->ib.size());
			}
			else
			{
				m_icec.meshRefused++;
				RNote("LOUD: ice: in play: the module refused the mesh of generation %u: %s; the last good mesh (generation %u) stays (%lld refused so far)",
				      gen, st2.str().c_str(), m_iceGen, (long long)m_icec.meshRefused);
			}
		}
	}
	// ticket 0958: iceWaitMs of time without load progress, as the shadow's wait
	if(m_opt.iceWaitMs > 0 && !m_iceFailed && !m_iceExternal && m_haveField && st == IceTapReader::State::Absent)
	{
		VPShellCamera cam;
		if(!m_iceWaitFrom && m_hdr && SnapCamera(m_hdr, cam) && cam.gridValid == 1)
		{
			m_iceWaitFrom = now;
			m_iceClock.start(QpcToMs(now));
		}
		if(m_iceWaitFrom)
			m_iceClock.step(QpcToMs(now), loadProgressMark(now), "ice", "ice tap");   // ticket 5109: boxes left out
		if(m_iceWaitFrom && m_iceClock.countedMs > m_opt.iceWaitMs)
		{
			char b[600];
			_snprintf_s(b, sizeof(b), _TRUNCATE,
			            "no ice tap section within %.0f ms after the load (EXE pid %u; a composite without the ice tap?; %.0f ms after the "
			            "field, %s)",
			            m_opt.iceWaitMs, m_icePid, QpcToMs(now - m_iceWaitFrom), loadProgressText(m_iceClock).c_str());
			iceFail(b);
		}
	}
	else if(st != IceTapReader::State::Absent)
	{
		m_iceWaitFrom = 0;
		m_iceClock.stop();
	}
}

void Scene::IceHook(void* user, ID3D11DeviceContext* ctx, ID3D11RenderTargetView* rtv, ID3D11DepthStencilView* dsv)
{
	Scene& s = *static_cast<Scene*>(user);
	if(!s.m_iceWanted || s.m_iceDrawnFrame)
		return;
	s.m_iceDrawnFrame = true;   // tried once per frame, drawn or not
	c5r::ice::FrameStats st;
	const c5r::Status ds = s.m_ice->draw(ctx, rtv, dsv, s.m_iceIn, &st);
	if(!ds.ok())
	{
		s.m_icec.drawErrors++;
		s.m_iceDrawnFrame = false;
		s.m_iceWanted = false;
		const std::string e = ds.str();
		if(e != s.m_iceLastErr)
			RNote("LOUD: ice: draw failed: %s (frame drawn without the ice; %lld so far)", e.c_str(), (long long)s.m_icec.drawErrors);
		s.m_iceLastErr = e;
		return;
	}
	s.m_iceLastErr.clear();
	s.m_iceStats = st;
	s.m_icec.drawnFrames++;
	s.m_icec.copies = st.copies;
	s.m_icec.draws = st.draws;
	s.m_icec.indices = st.indices;
	s.m_iceDrawnSec++;
}

void ShadowFatalStep(Scene& s, void (*fatal)(int code, const char* why), bool& done)
{
	std::string why;
	if(done || !s.shadowFailed(why))
		return;
	done = true;
	if(fatal)
	{
		RNote("shadow: the 64-bit path cannot go on: %s; the server ends (exit code %d)", why.c_str(), kShadowFatalExitCode);
		fatal(kShadowFatalExitCode, why.c_str());
	}
	else
		RNote("shadow: %s; no fatal hook (HostConfig::fatal): the server draws on without the models' shadow", why.c_str());
}

void UnitsFatalStep(Scene& s, void (*fatal)(int code, const char* why), bool& done)
{
	std::string why;
	if(done || !s.unitsFailed(why))
		return;
	done = true;
	if(fatal)
	{
		RNote("units: the 64-bit path cannot go on: %s; the server ends (exit code %d)", why.c_str(), srvunits::kUnitsFatalExitCode);
		fatal(srvunits::kUnitsFatalExitCode, why.c_str());
	}
	else
		RNote("units: %s; no fatal hook (HostConfig::fatal): the server draws on without units", why.c_str());
}

void ModelsFatalStep(Scene& s, void (*fatal)(int code, const char* why), bool& done)
{
	std::string why;
	if(done || !s.modelsFailed(why))
		return;
	done = true;
	if(fatal)
	{
		RNote("models: the 64-bit path cannot go on: %s; the server ends (exit code %d)", why.c_str(), srvmodels::kModelsFatalExitCode);
		fatal(srvmodels::kModelsFatalExitCode, why.c_str());
	}
	else
		RNote("models: %s; no fatal hook (HostConfig::fatal): the server draws on without its models", why.c_str());
}

// ---- ticket 5708: the model module's poll as a frame job (srv_models_poll_job.h; research/08-performance/
// server-models-frame-cost.md 6.2) ----
// The poll's step of Scene::poll. Inline (as before 5708) unless the host allowed a job for this poll and the pool has a
// worker: then the module's poll (and, in a prepare pass whose loop calls idle next, the module's library preparation with
// the loop's budget: Scene::idle skips it once) is forked, with one clock value (R1), and the render thread goes on. The job
// is joined before any other call into the module (modelsJoined, the decide of a redraw, the 1 s lines, the next poll).
void Scene::modelsPollStep()
{
	const bool job = m_modelsJobAllowed && m_jobs && m_jobs->workers() > 0;
	const bool idleCall = m_modelsJobIdleCall;
	const double idleMs = m_modelsJobIdleBudgetMs;
	m_modelsJobAllowed = m_modelsJobIdleCall = false;   // for this poll only (the host sets them before each one)
	m_modelsJobIdleBudgetMs = 0;
	if(!job)
	{
		if(m_models->poll(Qpc()))
			m_dirty = true;
		return;
	}
	srvmodels::ModelsScene* m = m_models.get();
	const int64_t qpc = Qpc();
	m_modelsIdleTaken = idleCall;
	if(!m_modelsJobSaid)
	{
		m_modelsJobSaid = true;
		RNote("models: the model tap's poll runs as a frame job (render_models_poll_job, ticket 5708): forked in the polls, joined "
		      "before the module's first use in the drawing pass (beginFrame); %d pool worker%s",
		      m_jobs->workers(), m_jobs->workers() == 1 ? "" : "s");
	}
	m_modelsJob.fork(*m_jobs, [m, qpc, idleCall, idleMs]() {
		const bool changed = m->poll(qpc);
		if(idleCall)
			m->idle(idleMs);   // Scene::idle's call of this pass, after the poll as there
		return changed;
	});
}

bool Scene::joinModelsJob(int site, bool rethrow)
{
	if(!m_jobs || !m_modelsJob.inFlight())
		return false;
	const ModelsPollJob::Joined j = m_modelsJob.join(*m_jobs, site);
	// the poll's "changed" asks for a frame, as the inline poll's m_dirty did before decide; joined at beginFrame it is taken
	// by the frame being drawn (draw() cleared m_dirty before its record point; set now it would ask for one more frame)
	if(j.changed && site != ModelsPollJob::kAtBegin)
		m_dirty = true;
	if(m_models)
	{
		if(m_modelsResetOwed)
			m_models->resetPollSplit();
		m_modelsFailWhy.clear();
		m_modelsFailedAtJoin = m_models->failed(m_modelsFailWhy);
	}
	m_modelsResetOwed = false;
	if(j.failed && rethrow)
		throw std::runtime_error("ticket 5708: the model tap's poll (frame job) threw: " + j.why);
	return true;
}

// ---- epic 0561, ticket 4875: the model module (landmarks/srv_models_scene.h) ----
bool Scene::configureModels(const srvmodels::ModelsOptions& o, std::string& why, bool live)
{
	// ticket 5512: WonderPlacement needs the server's cities (the EXE's own wonder draws cannot be moved)
	const bool wonders = o.wonderPlacement && o.cities && o.source == srvmodels::kModelsSourceExe;
	if(o.wonderPlacement && !wonders)
		RNote("models: render_wonder_placement=1 but %s: the wonders stand where the game puts them",
		      !o.cities ? "render_cities=0 (the game draws its own wonders)" : "render_models_source=own");
	if(wonders != m_wonderOn)
	{
		m_wonderOn = wonders;
		m_wonderDirty = wonders;
		if(!wonders && m_models)
			modelsJoined()->setWonderWorld(nullptr);   // ticket 5708: after the poll's job
	}
	if(!o.any())
	{
		if(m_models && live)
			modelsJoined()->configureLive(o, Qpc());   // ticket 5728: handed over to the EXE first, then no reader work
		else if(m_models)
			modelsJoined()->configure(o);   // off: no reader, no writes
		return true;
	}
	const bool made = !m_models;
	if(made)
	{
		m_models = srvmodels::MakeModelsScene();
		if(!m_models)
		{
			why = "render_cities / render_landmarks = 1 but this program does not link the model module "
			      "(server/src/render/landmarks/)";
			return false;
		}
	}
	joinModelsJob(ModelsPollJob::kAtOther, true);   // ticket 5708: the module is configured below
	srvmodels::ModelsOptions mo = o;
	if(mo.looseRoots.empty() && !mo.install.empty())
		mo.looseRoots = ModFolders();   // the mods' art above the install, as the decals' names (srv_residency_source.h)
	// ticket 5728: in a running game the module keeps what it has made (the renderer too: ticket 5706's fault was one made
	// again) and hands the classes that changed over; one made now starts with both classes off and takes the same route
	if(!live || made)
	{
		srvmodels::ModelsOptions first = mo;
		if(live)
			first.cities = first.landmarks = false;
		m_models->configure(first);
		m_models->attachMode(m_hdr ? VPSHELL_MODE(m_hdr) : nullptr);
		if(m_dev)
			m_models->setDevice(m_dev);
	}
	if(live)
		m_models->configureLive(mo, Qpc());
	RNote("models: render_cities=%d render_landmarks=%d render_models_source=%s (no_frame_ms=%.0f hold_ms=%.0f install_ms=%.0f%s)",
	      o.cities ? 1 : 0, o.landmarks ? 1 : 0, o.source == srvmodels::kModelsSourceExe ? "exe" : "own", o.noFrameMs, o.holdMs,
	      o.installMs, o.drawAll ? ", TEST KEY render_test_models_draw_all=1" : "");
	if(m_wonderOn)
		RNote("models: render_wonder_placement=1 ([Extras] WonderPlacement, ticket 5512): a class 2 or 4 wonder over water moves to "
		      "a land corner of its class, chosen once per city for the session");
	return true;
}

void Scene::modelsFeed(const SrvFeed::Batch& b)
{
	// ticket 5728: without the module (both options 0 since the start) the cities are kept all the same, for a switch to on
	for(const SrvFeed::Event& e : b.events)
		if(e.kind == SrvFeed::kLoadBegin && m_models)
		{
			modelsJoined()->onLoadBegin(Qpc());   // ticket 5708: after the poll's job
			m_dirty = true;
		}
	// ticket 5512: nothing handed over with WonderPlacement off (Scene::wonderStep returns while m_wonderOn is false); ticket
	// 5670: the cities are kept all the same, so that WonderPlacement switched on in a running game has the table a load
	// with it on would have (they were dropped here before)
	// ticket 5512: the cities by their plots, as the minimap keeps them (kinds 4-6 carry x, y since ticket 5203)
	for(const SrvFeed::Event& e : b.events)
	{
		if(e.kind == SrvFeed::kLoadBegin)
		{
			m_wonderCities.clear();
			m_wonderLoadSeq++;
			m_wonderDirty = true;
			m_wonderWorldLast.reset();   // ticket 5887: the old map's plots and clearing go with the load
			if(m_wcutSet)
				wonderCutDrop("a load");
			continue;
		}
		if(e.kind != SrvFeed::kCityCreated && e.kind != SrvFeed::kCityCaptured && e.kind != SrvFeed::kCityDestroyed)
			continue;
		int x = 0, y = 0;
		if(!SrvFeed::UnpackCityXY(e.a[3], x, y))
		{
			m_wonderCityNoXY++;
			continue;
		}
		size_t at = m_wonderCities.size();
		for(size_t i = 0; i < m_wonderCities.size(); ++i)
			if(m_wonderCities[i].x == x && m_wonderCities[i].y == y)
			{
				at = i;
				break;
			}
		m_wonderDirty = true;
		if(e.kind == SrvFeed::kCityDestroyed)
		{
			if(at < m_wonderCities.size())
				m_wonderCities.erase(m_wonderCities.begin() + (ptrdiff_t)at);
			continue;
		}
		const int owner = e.kind == SrvFeed::kCityCaptured ? e.a[0] : e.a[1];
		if(at < m_wonderCities.size())
			m_wonderCities[at].owner = owner;
		else
		{
			srvwonders::City c;
			c.x = x;
			c.y = y;
			c.owner = owner;
			m_wonderCities.push_back(c);
		}
	}
	if(b.snapshotGen != m_wonderPlotGen || !b.changedPlots.empty())
		m_wonderDirty = true;
}

// Ticket 5512: the WonderPlacement world (srv_wonder_place.h) from the feed's plot table, the cities and the terrain field,
// handed to the model module when anything it holds changed. Waits (stays dirty) until the table and a field of the same
// map are there.
void Scene::wonderWorldPoll()
{
	if(!m_wonderOn || !m_models || !m_wonderDirty || !m_haveGrid)
		return;
	if(!m_wonderTable)
		m_wonderTable.reset(MakeFeedPlotTable().release());
	if(!m_wonderTable)
		return;
	std::vector<SrvFeed::PlotRecord> recs;
	uint32_t gen = 0, w = 0, h = 0;
	m_wonderTable->copy(recs, gen, w, h);
	if(!w || !h || recs.size() != (size_t)w * h)
		return;
	if(!c5r::heightfield::gridFitsMap(m_grid, w, h))
	{
		if(!m_wonderGridSaid)
		{
			m_wonderGridSaid = true;
			RNote("models: wonders: the terrain field (%ux%u plots) is not of the plot table's map (%ux%u): WonderPlacement waits",
			      m_grid.mapW, m_grid.mapH, w, h);
		}
		return;
	}
	m_wonderGridSaid = false;
	std::shared_ptr<srvwonders::World> wd = std::make_shared<srvwonders::World>();
	wd->loadSeq = m_wonderLoadSeq;
	wd->generation = ++m_wonderGen;
	wd->width = w;
	wd->height = h;
	wd->wrapX = m_grid.wrapX;
	wd->cells.resize(recs.size());
	for(size_t i = 0; i < recs.size(); ++i)
	{
		wd->cells[i].plotType = recs[i].plotType;
		wd->cells[i].feature = recs[i].feature;
		wd->cells[i].owner = recs[i].owner;
		wd->cells[i].flags = recs[i].flags;
		wd->cells[i].route = recs[i].route;               // ticket 5887: the clearing's plot rule
		wd->cells[i].improvement = recs[i].improvement;
	}
	uint32_t noZ = 0;
	wd->cities = m_wonderCities;
	for(srvwonders::City& c : wd->cities)
	{
		c.zOk = true;
		for(int r = 0; r < 2 && c.zOk; ++r)
			for(int k = 0; k < srvwonders::kCorners && c.zOk; ++k)
			{
				float px, py;
				srvwonders::CornerPoint(c.x, c.y, r + 1, k, w, h, px, py);
				c.zOk = srvwonders::GridHeightAt(m_grid, px, py, c.z[r][k]);
			}
		noZ += c.zOk ? 0 : 1;
	}
	m_wonderPlotGen = gen;
	m_wonderDirty = false;
	if(wd->loadSeq != m_wonderSaidLoad)
	{
		m_wonderSaidLoad = wd->loadSeq;
		RNote("models: wonders: world %llu for load %u: %ux%u plots (wrap %d), %zu cities (%u without corner heights, %llu city "
		      "events without x, y)",
		      (unsigned long long)wd->generation, wd->loadSeq, w, h, wd->wrapX ? 1 : 0, wd->cities.size(), noZ,
		      (unsigned long long)m_wonderCityNoXY);
	}
	m_wonderWorldLast = wd;   // ticket 5887: the clearing's plot rule reads the same table
	modelsJoined()->setWonderWorld(std::shared_ptr<const srvwonders::World>(wd));   // ticket 5708: after the poll's job
}

// Ticket 5887 (5878's design A, the clearing; research/05 wonder-placement.md 7.10.13): the moved wonders' tree clearing. From
// the model layer's snapshot (each move carries its stencil's triangles at the stock and at the moved rows) and the plot table
// last handed over, srv_wonder_cut.h builds two masks: the cells at the new spots (added, bit 0x02) and the grown cells at the
// stock spots on bare plots (cleared from the EXE's grid); CutOverlaySlot() takes a new pair only when its hash moved, and the
// forest rebuilds its trees on the overlay's generation. A snapshot without a stencil (the extra off in a running game, the
// names not read yet, every wonder gone) drops the pair. Nothing at all while the extra was never on: no snapshot, no table.
void Scene::wonderCutDrop(const char* why)
{
	if(CutOverlaySlot().wondersActive())
		CutOverlaySlot().setWonders(nullptr, nullptr);
	m_wcutSet = false;
	m_wcutHash = 0;
	m_wcutLast = srvwonders::WonderCutStats();
	RNote("models: wonder cut (ticket 5887): %s: the tree clearing is the game's again", why);
}

void Scene::wonderCutPoll()
{
	std::shared_ptr<const srvwonders::WonderMoves> wm;
	if(m_wgroundTestSet)
		wm = m_wgroundTest;
	else if(m_wonderOn && m_models)
		wm = m_models->wonderMoves();
	const uint64_t ver = wm ? wm->version : 0;
	const uint64_t wgen = m_wonderWorldLast ? m_wonderWorldLast->generation : 0;
	if(ver == m_wcutSeenVer && wgen == m_wcutSeenWorld)
		return;   // the extra never on: both stay 0
	// a snapshot of an earlier load (published before the layer saw this load's world) moves nothing on this map
	const bool stale = wm && !m_wgroundTestSet && wm->loadSeq != m_wonderLoadSeq;
	bool anyCut = false;
	if(wm && !stale)
		for(const srvwonders::WonderMove& m : wm->moves)
			anyCut = anyCut || (!m.cutStock.empty() && !m.cutMoved.empty());
	if(!anyCut)
	{
		if(m_wcutSet)
			wonderCutDrop(!wm ? "no moves (WonderPlacement off)" : stale ? "a snapshot of an earlier load" : "no moved wonder with a tree cut");
		m_wcutSeenVer = ver;
		m_wcutSeenWorld = wgen;
		return;
	}
	if(!m_haveGrid)
		return;   // the cut grid's frame comes with the field
	srvwonders::CutFrame f;
	f.ox = m_grid.ox;
	f.oy = m_grid.oy;
	f.periodCells = m_grid.wrapX ? m_grid.samplesX / 2 : 0;
	static const srvwonders::World kNoWorld = srvwonders::World();
	const srvwonders::WonderCut c = srvwonders::BuildWonderCut(*wm, m_wonderWorldLast ? *m_wonderWorldLast : kNoWorld, f, ++m_wcutGen);
	m_wcutBuilds++;
	m_wcutSeenVer = ver;
	m_wcutSeenWorld = wgen;
	m_wcutLast = c.st;
	if(c.hash == m_wcutHash)
		return;   // the same cells: no tree is rebuilt
	CutOverlaySlot().setWonders(c.add, c.clear);
	m_wcutSet = c.add || c.clear;
	m_wcutHash = c.hash;
	m_wcutSets++;
	RNote("models: wonder cut (ticket 5887): snapshot %llu, world %llu: %u moved wonders, %u with a tree cut; %llu cells at the "
	      "stock spots, %llu cleared (grown by one cell, bare plots), %llu kept (a route, an improvement or a city on the plot), %llu "
	      "added at the new spots, %u triangles refused%s",
	      (unsigned long long)ver, (unsigned long long)wgen, c.st.moves, c.st.withCut, (unsigned long long)c.st.stockCells,
	      (unsigned long long)c.st.clearCells, (unsigned long long)c.st.keptCells, (unsigned long long)c.st.addCells,
	      c.st.badTriangles, c.st.noWorld ? "; no plot table yet: nothing cleared" : "");
	// the census (7.10.10 point 6): the EXE's own bits under our stock cells and in the ring the growth adds, which settles the
	// tree cut's bit 0x02 [I] and our raster's edge against the EXE's, live; a few lines per session
	const CutTapReader* cr = m_forest ? m_forest->cutTap() : nullptr;
	if(cr && cr->hasGrid() && !c.stockCells.empty() && m_wcutCensus < 40)
	{
		m_wcutCensus++;
		uint64_t n[4] = {0, 0, 0, 0}, none = 0, ring = 0, ring2 = 0;   // n: cells with bit 0x01, 0x02, 0x04, 0x08
		const srvwonders::CellMask stockMask(c.stockCells, f, 1, 0);
		std::vector<uint64_t> grown;
		for(uint64_t k : c.stockCells)
		{
			const int32_t col = srvwonders::detail::CutKeyCol(k), row = srvwonders::detail::CutKeyRow(k);
			const uint8_t b = cr->exeBitsAt(2.0f * (float)col + 1.0f - f.ox, (2.0f * (float)row + 1.0f) / c5r::forest::kCutRowScale - f.oy);
			for(int i = 0; i < 4; ++i)
				n[i] += (b >> i) & 1;
			none += (b & 0x0F) ? 0 : 1;
			for(int dr = -1; dr <= 1; ++dr)
				for(int dc = -1; dc <= 1; ++dc)
					if(!stockMask.has(col + dc, row + dr))
						grown.push_back(srvwonders::detail::CutKey(col + dc, row + dr));
		}
		std::sort(grown.begin(), grown.end());
		grown.erase(std::unique(grown.begin(), grown.end()), grown.end());
		for(uint64_t k : grown)
		{
			const int32_t col = srvwonders::detail::CutKeyCol(k), row = srvwonders::detail::CutKeyRow(k);
			const uint8_t b = cr->exeBitsAt(2.0f * (float)col + 1.0f - f.ox, (2.0f * (float)row + 1.0f) / c5r::forest::kCutRowScale - f.oy);
			ring += (b & 0x02) ? 1 : 0;
			ring2++;
		}
		RNote("models: wonder cut census (ticket 5887): the EXE's grid (generation %u) under the %llu stock cells: bit 0x01 on %llu, "
		      "0x02 on %llu, 0x04 on %llu, 0x08 on %llu, none on %llu; the one-cell ring around them: 0x02 on %llu of %llu",
		      cr->imageGeneration(), (unsigned long long)c.stockCells.size(), (unsigned long long)n[0], (unsigned long long)n[1],
		      (unsigned long long)n[2], (unsigned long long)n[3], (unsigned long long)none, (unsigned long long)ring,
		      (unsigned long long)ring2);
	}
}

// Ticket 5885 (5878's design A, the decals; research/05 wonder-placement.md 7.10.12): the moved wonders' painted ground. The
// model layer's snapshot (published after each tap, from the session's shadow jobs) becomes the decal stage's moves in the
// height field's frame; on a new snapshot the composed set goes to the residency again (P13: the set first, then the change),
// and whenever the stage's list of moved records differs from the one the residency was last told of (a new snapshot, or a
// tap set that brought or took a wonder's ground) the tiles under both lists' rectangles, old and new spots, are raised in the
// stage's generation band. With the extra off in a running game the snapshot is not read: the stage loses its moves and the
// same step puts the grounds back. Nothing at all while the extra was never on (no snapshot, the stage without moves).
void Scene::wonderGroundPoll()
{
	std::shared_ptr<const srvwonders::WonderMoves> wm;
	if(m_wgroundTestSet)
		wm = m_wgroundTest;
	else if(m_wonderOn && m_models)
		wm = m_models->wonderMoves();   // the poll's job is joined here (poll(): after joinModelsJob)
	const uint64_t ver = wm ? wm->version : 0;
	if(ver == m_wgroundSeen && !m_wground.active() && m_wgroundRaised.empty())
		return;   // the extra off, or nothing moved yet: no work
	const std::shared_ptr<const c5r::decal::DecalSet> cur = m_decalReader ? m_decalReader->current() : nullptr;
	if(m_decalRoadsHeld || (cur && roadsHoldTap(cur)))
		return;   // the roads' compose of the tap set runs: the set goes in with it (decalPoll, roadsDecalPoll), then this
	bool setChanged = false;
	if(ver != m_wgroundSeen)
	{
		if(wm && !m_haveGrid)
			return;   // the frame of the moves comes with the field
		std::vector<srvwonders::GroundMove> gm;
		float period = 0;
		if(wm)
		{
			period = m_grid.wrapX && m_grid.sx > 0 ? (float)m_grid.samplesX : 0.0f;
			gm = srvwonders::GroundMovesFor(*wm, m_grid, period);
		}
		m_wground.setMoves(gm, period);
		m_wgroundSeen = ver;
		setChanged = true;
	}
	if(!m_res || !cur)
		return;   // the first tap set composes with the moves in force (decalPoll)
	if(setChanged)
	{
		std::string why;
		if(!m_res->setDecals(composedDecals(cur), why))
		{
			decalFail(why);   // as decalPoll's refusal
			return;
		}
		m_dirty = true;
		const srvwonders::GroundStats& gs = m_wground.last();
		RNote("models: wonder ground (ticket 5885): snapshot %llu: %zu moved wonders, %zu with a painted ground; decal set %u: %u "
		      "grounds moved, %u left out at the map's edge, %u of the moves matched a record",
		      (unsigned long long)ver, wm ? wm->moves.size() : (size_t)0, m_wground.moves().size(), cur->generation,
		      m_wground.active() ? gs.moved : 0u, m_wground.active() ? gs.left : 0u, m_wground.active() ? gs.movesMatched : 0u);
	}
	if(m_wground.lastMoved() == m_wgroundRaised)
		return;
	if(m_res->fieldReady())
	{
		DecalChange c;
		c.generation = srvwonders::kWonderGroundGenBase + (++m_wgroundGen & 0x0FFFFFFFu);
		c.previousGeneration = cur->generation;
		memcpy(c.worldRect, cur->worldRect, sizeof(c.worldRect));
		const std::vector<srvwonders::MovedGround>* lists[2] = {&m_wgroundRaised, &m_wground.lastMoved()};
		for(const std::vector<srvwonders::MovedGround>* l : lists)
			for(const srvwonders::MovedGround& g : *l)
			{
				c.rects.push_back(g.from);
				if(!g.left)
					c.rects.push_back(g.to);
			}
		m_wgroundTiles += (int64_t)c.rects.size();
		m_wgroundChanges++;
		m_res->decalChanges(std::vector<DecalChange>(1, c), QpcToMs(Qpc()));
		m_dirty = true;
	}
	m_wgroundRaised = m_wground.lastMoved();   // before the field: its first bake reads the set in force
}

srvmodels::FrameTextures Scene::modelsFrameTextures() const
{
	// the server's own fog for the BuildingShader PS (fog-of-war.md 2: the mask in t7, the cloud base in t8); the EXE's
	// white mask (D136) stays in the EXE's own model draws only
	srvmodels::FrameTextures ft = m_modelsCam;   // ticket 4882: the frame's camera rows (set in draw())
	// ticket 5554 (W5): the copy draw() took right after the fog's beforeWorld, not the fog scene itself, which E's job may own
	// while the models draw (5.20.11 row E1: nothing writes it after beforeWorld, so the values are the same)
	const FowTerrainInputs& fi = m_drawFog;
	ft.fogOn = fi.on;
	if(fi.on)
	{
		ft.t[srvmodels::kFrameFogMask] = fi.mask;
		ft.t[srvmodels::kFrameCloudBase] = fi.cloudBase;
	}
	return ft;
}

bool Scene::configureUnits(bool on, const srvunits::UnitsOptions& o, std::string& why)
{
	if(!on)
	{
		joinUnitsJob(false);   // ticket 0711 (R3)
		m_units.reset();
		unitsModeOff();   // issue 4753: render_units=0 writes nothing
		m_unitsParked = m_unitsOffDue = false;   // ticket 5730
		m_unitsHand = srvunits::UnitHandOver();
		return true;
	}
	if(m_units)
		return true;
	m_units = srvunits::MakeSceneUnits(o);
	if(!m_units)
	{
		why = "render_units=1: this program does not link the unit scene (server/src/units/)";
		return false;
	}
	m_units->setLiveWorker(m_liveWorker);   // ticket 5801
	m_triggersNow = m_triggersWant = o.triggerSection;   // ticket 5731
	if(m_dev)
		m_units->setDevice(m_dev);
	unitsModeOn();
	return true;
}

void Scene::setUnits(std::unique_ptr<srvunits::SceneUnits> u)
{
	joinUnitsJob(false);   // ticket 0711 (R3): the old scene's begin ends before it goes
	m_units = std::move(u);
	m_triggersNow.clear();   // ticket 5731
	m_triggersWant.clear();
	m_unitsParked = m_unitsOffDue = false;   // ticket 5730
	m_unitsHand = srvunits::UnitHandOver();
	if(m_units)
		m_units->setLiveWorker(m_liveWorker);   // ticket 5801
	if(m_units && m_dev)
		m_units->setDevice(m_dev);
	if(m_units)
		unitsModeOn();
	else
		unitsModeOff();
}

// ---- ticket 5730: ServerUnits switched in a running game (srv_render_scene.h; live-options.md 6.4) ----------------------
bool Scene::parkUnits(const srvunits::UnitsOptions& o, std::string& why)
{
	if(m_units)
		return true;
	m_units = srvunits::MakeSceneUnits(o);
	if(!m_units)
	{
		why = "this program does not link the unit scene (server/src/units/)";
		return false;
	}
	m_units->setLiveWorker(m_liveWorker);   // ticket 5801
	if(m_dev)
		m_units->setDevice(m_dev);
	m_units->park();
	m_unitsParked = true;
	m_triggersNow.clear();   // ticket 5731: park() has none
	m_triggersWant = o.triggerSection;
	makeUnitsMode();
	return true;
}

void Scene::setUnitsLive(bool on, const SceneOptions& next, const Vp64Opt::Options& o)
{
	joinUnitsJob(false);   // R3: no forked begin runs while the scene changes
	if(!m_units)
	{
		RNote("LOUD: options: live: ServerUnits: this session has no unit scene to switch: it takes the value at the next start of the "
		      "game (ticket 5730)");
		return;
	}
	if(on && m_unitsRefused)   // the proxy refuses it too, and sets the options file back
	{
		RNote("LOUD: units: live: ServerUnits = 1 stays refused until the next start of the game: the game draws its units (ticket 5731)");
		return;
	}
	if(!on)
	{
		if(m_unitsParked || m_unitsHand.toExe() || m_unitsOffDue)
			return;
		m_unitsOffDue = true;
		unitsLiveStep();
		return;
	}
	if(m_unitsOffDue)   // the off had not begun: nothing had changed
	{
		m_unitsOffDue = false;
		RNote("units: live: switched on again before the switch off began: the server draws on (ticket 5730)");
		return;
	}
	if(!m_unitsParked && !m_unitsHand.toExe())
		return;
	m_opt.unitsOpt.passes = next.unitsOpt.passes;
	m_opt.unitsPositions = next.unitsPositions;
	m_opt.unitsReadyHoldMs = next.unitsReadyHoldMs;
	if(m_unitsParked)   // else the scene is open still: the hand-over turns round
	{
		srvunits::UnitsOptions uo = next.unitsOpt;
		uo.positionsExe = next.unitsPositions == SceneOptions::kUnitsPositionsExe;
		m_unitsParked = false;
		m_unitsBitSeen = false;   // ticket 5731: until the bit is set a failure refuses the switch
		m_units->unpark(uo);
		m_units->liveOptions(uo, o, true, true, true);   // the fight options and the extras of now, the units are ours
	}
	if(m_unitsMode && m_unitsMode->on())
	{
		m_unitsMode->setOptions(m_opt.unitsReadyHoldMs, m_opt.unitsPositions == SceneOptions::kUnitsPositionsExe);
		m_unitsMode->setLive(true, Qpc());
	}
	else
		unitsModeOn();
	beginUnitsHand(true);
	RNote("units: live: ServerUnits = 1: the game draws its units until the server's unit scene is ready (after a start with 0 or a "
	      "load its art is checked first), then the server takes them over in one frame (ticket 5730)");
}

void Scene::beginUnitsHand(bool on)
{
	sampleUnitsLatch();
	const VPShellMode* b = m_unitsMode ? m_unitsMode->block() : nullptr;
	if(b && (b->latchedPresent != 0 || b->filterState != VPFILTER_NOT_REPORTED))
		m_unitsHand.begin(on);
	else
		m_unitsHand.atOnce(on);   // no compositor: no EXE picture to hand over to or from
}

void Scene::sampleUnitsLatch()
{
	const VPShellMode* b = m_unitsMode ? m_unitsMode->block() : nullptr;
	uint32_t present = 0, word = 0;
	if(!b || !ReadLatch(b, present, word))
		return;
	bool both = false, neither = false;
	m_unitsHand.latch(present, word, both, neither);
	if((both || neither) && m_unitsHandSaid++ < 20)
		RNote("LOUD: units: live: frame %u: the units were drawn by %s (ticket 5730)", present, both ? "the EXE and the server" : "neither side");
}

bool Scene::unitsShadowSlotDropped() const { return m_lastShHave && m_shFrame.srv && m_shFrame.unitMaskDropped; }

// Ticket 5731: ServerCombat's value in force for the units (UnitsOptions::triggerSection of the options as parsed now: "" with
// ServerCombat = 0, and also with ServerUnits = 0, whose start writes no line for it)
void Scene::setCombatLive(const std::wstring& section)
{
	joinUnitsJob(false);   // R3: no forked begin runs while the stream changes
	m_triggersWant = section;
	if(m_units)
		unitsLiveStep();
}

void Scene::setTriggersLive(const std::wstring& section)
{
	if(m_triggersNow == section)
		return;
	joinUnitsJob(false);   // R3: the frame job writes the stream
	m_units->setTriggers(section);
	m_triggersNow = section;
	m_dirty = true;
}

// Tickets 5730, 5731: the one wait of a switch of ServerUnits or ServerCombat, called every step with what it waits for now:
// one line when a wait begins, one LOUD line after 60 s; the switch acts as soon as the wait ends, however long it took.
void Scene::liveWait(LiveWait w)
{
	if(w != m_liveWait)
	{
		m_liveWait = w;
		m_liveWaitLoud = false;
		m_liveWaitQpc = Qpc();
		if(w == kWaitNone || w == kWaitShadowSlot)   // the slot: a few frames at every switch off
			return;
	}
	else if(w == kWaitNone || m_liveWaitLoud || QpcToMs(Qpc() - m_liveWaitQpc) <= 60000.0)
		return;
	else
		m_liveWaitLoud = true;
	const char* const loud = m_liveWaitLoud ? "LOUD: " : "";
	const char* const how = m_liveWaitLoud ? "has waited 60 s" : "waits";
	if(w == kWaitUnitsOn)
		RNote("%sunits: live: ServerUnits = 1 %s: the server has not taken the units over yet (ready %d, unit bit %u): the game draws "
		      "them; the units 1s line says what is missing (ticket 5730)", loud, how, m_units->ready() ? 1 : 0,
		      m_unitsMode ? m_unitsMode->bit() : 0u);
	else if(w == kWaitShadowSlot)
		RNote("%sunits: live: ServerUnits = 0 %s: the game draws its units, and the last shadow map copied still lacks their shadows: "
		      "the server draws those until the next copy (ticket 5731)", loud, how);
	else if(w == kWaitCombatOn && m_units->readsForSwitch())   // ticket 5801
		RNote("%sunits: live: ServerCombat = 1 %s for the trigger stream's data, which the live worker reads; until then the game plays its "
		      "fights (ticket 5801)", loud, how);
	else if(w == kWaitCombatOn && !m_units->fightsHeld())
		RNote("%sunits: live: ServerCombat = 1 %s for the shell's answer about route S; until then the game plays its fights (ticket "
		      "5731)", loud, how);
	else
		RNote("%sunits: live: %s %s until the fights held now end; it acts at the first moment without one (ticket 5731)", loud,
		      w == kWaitUnitsOff ? "ServerUnits = 0" : w == kWaitCombatOff ? "ServerCombat = 0" : "ServerCombat = 1", how);
}

namespace {
// The player's sentence for a unit scene that failed to open (its text: srv_units_scene.cpp fail())
std::string UnitsRefusedText(const std::string& detail)
{
	const char kRows[] = " art rows failed: ";   // "... art rows failed: <unit type> (<art row>, style ..."
	const size_t at = detail.find(kRows);
	if(at == std::string::npos)
		return "the unit pictures of this game cannot be opened";
	const size_t open = detail.find(" (", at), end = detail.find(',', at);
	std::string text = "the picture files of a unit cannot be used";
	if(open != std::string::npos && end != std::string::npos && end > open + 2)
		text += ": " + detail.substr(open + 2, end - open - 2);
	return text;
}
}  // namespace

// True: the switch on is refused (said, the sink called, the word set); the caller goes on as without units. May run inside
// a frame, so the scene is parked by the next live step.
bool Scene::refuseUnits(const std::string& why, const std::string& detail)
{
	if(m_unitsBitSeen || m_unitsParked || m_unitsRefused)
		return false;
	m_unitsRefused = m_unitsRefusePark = true;
	if(m_unitsMode)
		m_unitsMode->setLive(false, Qpc());   // the bit can no longer come
	RNote("LOUD: units: live: ServerUnits = 1 is refused: %s; the game goes on and draws its units, and no switch on is tried before "
	      "the next start of the game (%s; ticket 5731)", why.c_str(), detail.c_str());
	if(m_unitsRefusedSink)
		m_unitsRefusedSink(why, detail);
	if(m_hdr)
	{
		MemoryBarrier();
		InterlockedExchange((volatile LONG*)&VPSHELL_OVERLAY(m_hdr)->refused, (LONG)VPREF_UNITS);
	}
	return true;
}

void Scene::unitsLiveStep()
{
	if(!m_units)
		return;
	if(!m_unitsBitSeen && !m_unitsParked && !m_unitsRefused)   // ticket 5731: before the host's UnitsFatalStep sees a failure
	{
		std::string detail;
		const VPShellMode* b = m_unitsMode ? m_unitsMode->block() : nullptr;
		const uint32_t filter = b ? b->filterState : 0u;
		if(m_units->failed(detail))
			refuseUnits(UnitsRefusedText(detail), detail);
		else if((filter & VPFILTER_STATE_MASK) == VPFILTER_CANNOT_DROP)
			refuseUnits("the game's own units cannot be hidden on this system", "the compositor's unit filter cannot drop them, reason " +
			            std::to_string((filter & VPFILTER_REASON_MASK) >> VPFILTER_REASON_SHIFT));
	}
	if(m_unitsRefusePark)
	{
		m_unitsRefusePark = m_unitsOffDue = false;
		m_unitsHand.atOnce(false);   // the EXE never stopped drawing them: nothing to hand over; parked below
	}
	LiveWait w = kWaitNone;   // what a switch waits for in this step (ticket 5731: one rule for all, liveWait)
	if(m_unitsOffDue)
	{
		if(m_units->fightsHeld())   // the server plays these fights: their units would stand still at the EXE
			return liveWait(kWaitUnitsOff);
		m_unitsOffDue = false;
		setTriggersLive(std::wstring());   // ticket 5731: the fights go back before their units
		beginUnitsHand(false);   // the latch as it is, before the bit goes
		if(m_unitsMode)
			m_unitsMode->setLive(false, Qpc());
	}
	else if(m_unitsHand.active())
		sampleUnitsLatch();
	if(m_unitsHand.toServer())
		w = kWaitUnitsOn;
	// the last shadow slot whose EXE mask was dropped still wants the server's
	if(m_unitsHand.toExe() && m_unitsHand.left())
	{
		if(unitsShadowSlotDropped())
			w = kWaitShadowSlot;
		else
			m_unitsHand.ended();
	}
	// ticket 5731: the fights follow the units: only while the server draws them, and back while no fight is held
	if(!m_unitsParked && !m_unitsHand.toServer() && !m_unitsHand.toExe() && !m_unitsHand.atExe())
	{
		if(m_triggersNow != m_triggersWant)
		{
			if(m_triggersWant.empty() && m_units->fightsHeld())
				return liveWait(kWaitCombatOff);
			setTriggersLive(m_triggersWant);
		}
		if(m_units->triggersWait())
			w = kWaitCombatOn;
	}
	liveWait(w);
	if(m_unitsHand.atExe() && !m_unitsParked)
	{
		joinUnitsJob(false);
		m_units->park();
		m_unitsParked = true;
		m_opt.unitsOpt.passes = false;
		m_opt.unitsPositions = SceneOptions::kUnitsPositionsOwn;
		const srvunits::UnitHandOver::Counters& h = m_unitsHand.counters();
		RNote("units: live: ServerUnits = 0: the game draws its units again (frames checked %lld, drawn by both %lld, by neither %lld, not "
		      "checked %lld; ticket 5730)", (long long)h.checked, (long long)h.both, (long long)h.neither, (long long)h.unchecked);
		m_dirty = true;
	}
}

bool Scene::unitsFrameIsOurs(int64_t frameId)
{
	if(!m_unitsHand.active())
		return !m_unitsParked;
	sampleUnitsLatch();
	return m_unitsHand.serverDraws((uint32_t)frameId);
}

void Scene::unitsHandFrameDone()
{
	if(m_unitsHand.active())
		m_unitsHand.frameDone(m_units && !m_unitsParked && m_units->ready(), m_unitsMode && m_unitsMode->bit() != 0);
}

void Scene::unitsHandText(char* out, size_t n) const
{
	const size_t used = strlen(out);
	if(!m_unitsHand.used() || used + 1 >= n)
		return;   // no switch in this session: the line as before
	const srvunits::UnitHandOver::Counters& h = m_unitsHand.counters();
	_snprintf_s(out + used, n - used, _TRUNCATE,
	            " | live drawn_by=%s off_due=%d checked=%lld both=%lld neither=%lld unchecked=%lld shadow_checked=%lld shadow_both=%lld "
	            "shadow_neither=%lld",
	            m_unitsHand.name(), m_unitsOffDue ? 1 : 0, (long long)h.checked, (long long)h.both, (long long)h.neither,
	            (long long)h.unchecked, (long long)h.shadowChecked, (long long)h.shadowBoth, (long long)h.shadowNeither);
}

// ---- epic 0040, issue 4753: the mode word's unit bit (srv_units_mode.h; unit-server-scene.md 8.1) ----------------------
namespace {
void UnitsModeLog(void*, const char* line) { RNote("%s", line); }
}  // namespace

void Scene::makeUnitsMode()
{
	if(m_unitsMode)
		return;
	m_unitsMode = srvunits::MakeModeWriter();
	if(!m_unitsMode)
	{
		RNote("LOUD: units: mode: this program does not link server/src/units/srv_units_mode.cpp: no mode word is written");
		return;
	}
	m_unitsMode->attach(m_hdr ? VPSHELL_MODE(m_hdr) : nullptr);
}

void Scene::unitsModeOn()
{
	makeUnitsMode();
	if(!m_unitsMode || m_unitsMode->on())
		return;
	m_unitsMode->setOptions(m_opt.unitsReadyHoldMs, m_opt.unitsPositions == SceneOptions::kUnitsPositionsExe);
	m_unitsMode->configure(true, (uint32_t)GetCurrentProcessId(), QpcFreq(), &UnitsModeLog, nullptr);
}

void Scene::unitsModeOff()
{
	if(m_unitsMode)
		m_unitsMode->configure(false, 0, 1, nullptr, nullptr);
}

void Scene::unitsModeFeed(const SrvFeed::Batch& b)
{
	if(!m_unitsMode)
		return;
	for(const SrvFeed::Event& e : b.events)
		if(e.kind == SrvFeed::kLoadBegin)
		{
			m_unitsHand.loadBegins();   // ticket 5730
			m_unitsMode->onLoadBegin(Qpc());
		}
}

void Scene::unitsFrameDone()
{
	if(m_units && m_unitsMode)
	{
		m_unitsMode->onFrame(m_units->ready(), Qpc());
		m_unitsBitSeen = m_unitsBitSeen || m_unitsMode->bit() != 0;   // ticket 5731
	}
}

// ---- epic 0042, ticket 4785: the units' shadow (srv_unit_shadow.h; research unit-combat-server.md 13) ----------------------
// The mode writer's bit 4 follows this: the switch, the shadow tap read, a unit scene and a working UnitShadow on this device.
void Scene::unitShadowReadiness()
{
	if(!m_unitsMode)
		return;
	const bool wanted = m_units && !m_unitsParked && m_opt.unitsShadow && m_opt.shadow && m_unitShadow && m_unitShadow->ready() && !m_shFailed;
	m_unitsMode->setUnitShadow(wanted, Qpc());
}

// Before the terrain draw: makes the UnitShadow once per device (a failure is the D118 path: shadowFail, the host's
// ShadowFatalStep), tells the mode writer, and when the bound triple's slot says the EXE's unit mask draws were dropped,
// begins the units' frame, draws their mask and binds the merged map for the terrain (op.shadow.srv) and the water (t13).
// Returns true when the units' frame was begun here (the caller does not begin it again).
bool Scene::unitShadowStep(ID3D11DeviceContext* ctx, const SceneFrame& f, c5t::Options& op)
{
	if(!m_units || m_unitsParked || !m_opt.unitsShadow || !m_opt.shadow || !m_dev)
	{
		unitShadowReadiness();
		return false;
	}
	if(!m_unitShadow && !m_unitShadowTried)
	{
		m_unitShadowTried = true;
		std::unique_ptr<UnitShadow> u(new UnitShadow());
		std::string why;
		if(!u->init(m_dev, m_opt.exe, why))
		{
			// ticket 5731: at a switch on the switch is refused
			if(!refuseUnits("the units' shadows cannot be drawn on this graphics card", "the units' shadow: " + why))
				shadowFail(why);   // D118: the server cannot cast its units' shadows; LOUD, the host's ShadowFatalStep ends it
		}
		else
		{
			m_unitShadow = std::move(u);
			RNote("unit shadow: on (render_units_shadow=1): the EXE's ShadowShader resample found in the install; the mode word's "
			      "bit 4 follows the unit bit");
		}
	}
	unitShadowReadiness();
	if(!m_lastShHave || !op.shadow.srv)
		return false;   // quality 0, or no triple bound this frame
	const ShadowFrame& sf = m_shFrame;
	if(sf.unitMaskDropped)
		m_usc.flagFrames++;
	const char* why = nullptr;
	if(!UnitShadowWanted(true, true, sf.unitMaskDropped, sf.quality, op.shadow.srv != nullptr, sf.rawWidth, sf.rawHeight, &why) ||
	   !m_unitShadow)
	{
		m_unitsHand.shadow(sf.unitMaskDropped, false);   // ticket 5730 (counted in a hand-over only)
		if(sf.unitMaskDropped)
		{
			// the EXE dropped its unit mask but the server adds none: a frame without unit shadows (counted, LOUD on a change)
			m_usc.notMerged++;
			const std::string w = m_unitShadow ? why : "the unit shadow is not available";
			if(w != m_usc.lastWhy)
				RNote("LOUD: unit shadow: the slot of generation %u says the EXE's unit mask was dropped, but the server's is not "
				      "added: %s (%lld frames so far)", sf.generation, w.c_str(), (long long)m_usc.notMerged);
			m_usc.lastWhy = w;
		}
		return false;
	}
	// ticket 0711 (J1): the units' frame was begun by forkFrameJobs (its plot copies and head on the render thread, its body
	// as the units' job); joined here, before the mask pass is its first use (R3)
	if(!m_unitsForked)
		forkFrameJobs(f);   // not forked by the host or draw() (a test that calls this step alone): begun here
	joinUnitsJob(true, {&m_raJobT, &m_raJobE});   // ticket 5554 (W4): a join that would wait records the queued lists first
	srvunits::SceneUnits* su = m_units.get();
	const float* sm0 = sf.matrices[0];
	bool maskOk = true;
	std::string w;
	bool fatal = false;
	ID3D11ShaderResourceView* merged = m_unitShadow->apply(
	    ctx, op.shadow.srv, sf.quality, sf.rawWidth, sf.rawHeight,
	    [&](ID3D11RenderTargetView* r, uint32_t rw, uint32_t rh) {
		    if(!su->drawMask(ctx, r, rw, rh, sm0))
			    maskOk = false;
	    },
	    w, &fatal);
	if(fatal)
		shadowFail(w);
	if(!maskOk)
		m_usc.maskFails++;   // the unit scene counted and logged the pass's error; the merged map holds what was drawn
	m_unitsHand.shadow(sf.unitMaskDropped, merged != nullptr && maskOk);   // ticket 5730
	if(merged)
	{
		op.shadow.srv = merged;
		m_lastShadow.srv = merged;
		WaterSceneShadow(&m_water, merged, op.shadow.strength, op.shadow.matrix);
		m_usc.mergedFrames++;
		m_usc.mergedSec++;
		if(sf.quality == 1)
			m_usc.mergedQ1++;
		if(!m_usc.lastWhy.empty())
			RNote("unit shadow: merged again (generation %u, quality %u)", sf.generation, sf.quality);
		m_usc.lastWhy.clear();
	}
	else
	{
		m_usc.notMerged++;
		if(w != m_usc.lastWhy)
			RNote("LOUD: unit shadow: not merged (generation %u, quality %u): %s (%lld frames so far)", sf.generation, sf.quality, w.c_str(),
			      (long long)m_usc.notMerged);
		m_usc.lastWhy = w;
	}
	return true;
}

// ---- ticket 0711 (J1): frame jobs, the units' begin as the first (research/07 architect-2026-11-23-frame-jobs.md 4-5) ----
void Scene::handFog()
{
	const std::vector<c5r::fow::PlotState>& fs = m_fow.states();
	m_units->setPlotStates(fs.empty() ? nullptr : reinterpret_cast<const uint8_t*>(fs.data()), fs.size(), m_fow.tableWidth(),
	                       m_fow.tableHeight(), m_fow.fogGeneration());
	HandPlotTable(*m_units, m_fow);   // ticket 5052 (T)
}

// The fork: the fog's plot states and plot table are final before decide (they change only in the feed's drain and the fog's
// init, pan-coherence.md 5.16 item 1), so handing them here copies the values the begin got at its place before 0711. Then
// the units' head on this thread and their body as the job, with the camera and ONE clock value by value (R1, R9).
void Scene::forkFrameJobs(const SceneFrame& f)
{
	if(!m_units || m_unitsParked || m_unitsForked)
		return;
	vppacing::StageScope pace(vppacing::kStUnits, &Qpc);   // the head counts to the units' stage
	m_unitsForked = true;
	m_unitsForkFrame = f.frameId;
	m_unitsForkNowMs = f.nowMs;
	handFog();
	if(!m_units->beginHead(UnitsCameraOf(f), m_haveGrid ? &m_grid : nullptr))
		return;   // not ready, no grid, not open: nothing more this frame (drawScene's own begin as before 0711)
	srvunits::SceneUnits* u = m_units.get();
	if(!m_jobs)
	{
		u->beginBody(nullptr);   // no pool (a scene drawn before init): the body here, at once
		return;
	}
	m_jobs->fork(
	    m_unitsJob,
	    [u](FrameJob& job) {
		    std::vector<std::string> lines;
		    u->beginBody(&lines);   // R5: beginFrame's calls in beginFrame's order; R6: its lines collected
		    for(std::string& l : lines)
			    job.log(std::move(l));
	    },
	    {u->jobOwner()});
}

// The join (R3, R4): the render thread claims the job if no worker has (and runs it), else waits for the worker; then the
// body's lines are written in order and the job's numbers counted (beginJoined). rethrow: a job that threw ends this draw
// with the exception, as an exception of the begin did before 0711 (the guard and the clean-up paths only log it).
// Ticket 5554 (W4): help names the recording jobs of this frame that a join that would wait runs here first, in the pool's
// queue order (5570's helping join); they stay forked until their own joins at their places.
bool Scene::joinUnitsJob(bool rethrow, std::initializer_list<FrameJob*> help)
{
	if(!m_unitsForked)
		return false;
	m_unitsForked = false;
	if(!m_unitsJob.forked() || !m_jobs)
		return true;   // the head ended the begin (or there was no pool): nothing forked
	const FrameJobResult& r = help.size() ? m_jobs->join(m_unitsJob, help) : m_jobs->join(m_unitsJob);
	if(m_units)
		m_units->beginJoined(r);
	for(const std::string& l : FrameJobsTakeLoudLines())
		RNote("%s", l.c_str());
	if(r.failed && rethrow)
		throw std::runtime_error("ticket 0711: the units' begin (frame job) threw: " + (r.lines.empty() ? std::string("?") : r.lines.back()));
	return true;
}

void Scene::joinFrameJobs()
{
	joinUnitsJob(false);
	raJoinAll();   // ticket 5554 (R3): none is forked after a draw (its guard joined them); this is the host's after every path
	publishOverlays(false);   // ticket 5729: two compares unless a pass began to fail in this frame
}

// ---- ticket 0753 (J3): record ahead (research/07 architect-2026-11-25-frame-gap-route.md 5, rules A1-A6) ----
// A1: a list holds exactly the calls its stages make inline, executed where they stand inline. A2: their CPU inputs are
// final when draw() records them (pan-coherence.md 5.20, the table). A3: a deferred context starts every list in the
// default state and the stages set all they use; ExecuteCommandList(.., FALSE) leaves the immediate context in the default
// state and the host's hand-over and every stage of the next pass set their own. A5: no query is read on a deferred
// context (FowScene::setRecording, Options::gpuTiming); a list FinishCommandList refuses is drawn inline at its place, LOUD
// and counted.
// Ticket 5553 (design 3 step 0; research/07 architect-2026-12-12-record-on-worker.md 4 W1, W2, W6, W8; the input table
// pan-coherence.md 5.20.10 and its remake at this head): three lists, each on its own deferred context. The record point
// (before unitShadowStep) takes the values every list reads (m_raIn: W2) and the path's depth decision, then records T
// (with the predicted shadow map, held by a reference) and E; M is recorded after the terrain's place with the Options
// after the shadow step (recordMiddle).
// Ticket 5554 (design 3 step 1; the same note's W1, W4-W10): with render_record_ahead_jobs on (W9), each list's recording is
// a frame job of the scene's pool, forked at its record point (T, then E, at the record point; M after the terrain's place)
// with its inputs by value (its Options copy, m_raIn) and the modules it enters as owners (W5), and joined at its place
// (raJoin: T after the shadow step, M at the middle's place, E at the end's place; a join that would wait records the queued
// lists first, W4). The job uses only its own deferred context and calls FinishCommandList itself; the executes and the
// releases stay on the render thread at today's places (A1). What the job hands back (RaJobOut: the list made or the
// refusal, its own time) is summed into the counters by the render thread after the join (raCommit; rows S2, S4), its log
// lines are collected (LogCollectScope) and written after the join in their order (W8). Without the jobs (0, or the lists
// the TEST key leaves out) the same recording runs on the render thread at the record point and is committed at once:
// design 1 as 5553 left it.
void Scene::recordAhead(ID3D11RenderTargetView* rtv, ID3D11DepthStencilView* dsv, uint32_t w, uint32_t h, const SceneFrame& f,
                        const c5t::Camera& cam, const c5t::Options& op)
{
	raJoinAll();      // ticket 5554: no job of an earlier draw (its guard joined them; never one here)
	dropRecorded();   // never a list of an earlier draw (a draw that left one behind is counted there)
	m_raEndInline = false;
	m_raEndTimed = false;
	m_raRecording = false;
	if(!m_ra[kSceneListT].ctx)   // the three are made together at init, or none
		return;
	if((!m_unitsForked || !m_unitsJob.forked()) && !m_opt.recordAheadAlways)
	{   // nothing in flight to hide (no units, the head ended the begin, no pool): drawn at their places
		m_rac.notForked++;
		m_rac.notForkedSec++;
		return;
	}
	m_raRecording = true;
	// W2: the values, once, on the render thread
	RaInputs& in = m_raIn;
	in.f = f;
	in.cam = cam;
	in.fog = m_fow.view();   // rows M6, M11, E8 (FOWAnim with it)
	in.rtv = rtv;
	in.dsv = dsv;
	in.w = w;
	in.h = h;
	in.depth = ScenePathDepth();
	// ticket 5554 (W1): T forked first. A job's terrain draw result is known only at its join, so E is forked whatever it is
	// (a failed terrain draw ends the draw at the terrain's place; E's list is then joined by the guard and counted dropped)
	const bool go = m_opt.recordAheadEndOnly || recordTerrain(op);
	if(!go)   // the recorded terrain draw failed: the draw ends at the terrain's place (nothing after it recorded)
		return;
	// rows M7 / E7: the path's depth decision here, always (as 0753's end-only path did); M's list or the middle's place
	// only issues the copy, E's path binds the copy by the same value. Ticket 5554: on the render thread, before E (which owns
	// the path's models) is forked
	m_pathDepthPick = pathDepthPrepare(dsv);
	m_pathDepthAhead = true;
	in.depth = m_pathDepthPick;
	recordDrawEnd();
}

// The merged shadow map's srv the shadow step will hand the terrain this frame, without the step's side effects
// (unitShadowStep's own conditions in its order). false: not predictable (the step makes its UnitShadow this frame, or no
// merged map was made yet): T is not recorded.
bool Scene::raPredictShadow(const c5t::Options& op, ID3D11ShaderResourceView*& srv) const
{
	srv = op.shadow.srv;
	if(!m_units || m_unitsParked || !m_opt.unitsShadow || !m_opt.shadow || !m_dev)
		return true;
	if(!m_unitShadow)
		return m_unitShadowTried;   // tried and failed: the step merges nothing; not tried: the step makes it
	if(!m_lastShHave || !op.shadow.srv)
		return true;
	const ShadowFrame& sf = m_shFrame;
	if(!UnitShadowWanted(true, true, sf.unitMaskDropped, sf.quality, true, sf.rawWidth, sf.rawHeight, nullptr))
		return true;
	srv = m_unitShadow->mergedSrv();
	return srv != nullptr;
}

// On the recording's thread (its job's, or the render thread's): FinishCommandList on the list's own context, the frame id
// stamped (W6), the outcome kept for the render thread (RaJobOut). Ticket 5554: the counters, the LOUD line of a refusal and
// the kept redraw request are the render thread's, in raCommit (rows S1, S2).
bool Scene::raFinish(SceneList which)
{
	RaList& l = m_ra[which];
	RaJobOut& o = m_raOut[which];
	l.list = nullptr;
	const HRESULT hr = l.ctx->FinishCommandList(FALSE, &l.list);
	o.recorded = true;
	o.hr = hr;
	if(SUCCEEDED(hr) && l.list)
	{
		l.frameId = m_raIn.f.frameId + m_raTestFrameSkew;   // W6 (the TEST skew is 0 unless its variable is set)
		o.made = true;
		return true;
	}
	SafeRelease(l.list);
	o.made = false;
	return false;
}

// The render thread: one recording's hand-back into the counters (ticket 5554, W8; pan-coherence.md 5.20.11 rows S1, S2,
// S4): at once after a recording on the render thread, after the join for a job. Nothing when nothing was recorded (a
// recording that threw, a job not forked).
void Scene::raCommit(SceneList which)
{
	RaJobOut& o = m_raOut[which];
	if(!o.recorded)
		return;
	o.recorded = false;
	RaList& l = m_ra[which];
	if(o.made)
	{
		m_rac.listRecorded[which]++;
		m_rac.listRecordedSec[which]++;
	}
	else
	{
		if(l.redraw)   // row S1: the request of a list that was not made is kept
			m_dirty = true;
		l.redraw = false;
		if(which == kSceneListE)
			m_raEndInline = true;   // the cloud planes and the path drawn inline at their place (their CPU part runs again)
		m_rac.finishFailed++;
		char e[64];
		_snprintf_s(e, sizeof(e), _TRUNCATE, "0x%08X", (unsigned)o.hr);
		if(m_raLastErr != e || m_rac.finishFailed <= 3)
			RNote("LOUD: record ahead: FinishCommandList failed %s for %s (frame %lld; %lld so far): drawn inline at its place this "
			      "frame (its CPU part runs again)", e, kRaWhat[which], (long long)m_raIn.f.frameId, (long long)m_rac.finishFailed);
		m_raLastErr = e;
	}
	raRecorded(which, o.ticks);
}

void Scene::raAbort(SceneList which)
{
	RaList& l = m_ra[which];
	ID3D11CommandList* partial = nullptr;   // the partial recording is discarded (the context back to its default state)
	if(l.ctx)
		l.ctx->FinishCommandList(FALSE, &partial);
	SafeRelease(partial);
}

void Scene::raRecorded(SceneList which, int64_t ticks)
{
	const double ms = QpcToMs(ticks);
	m_rac.listRecordMs[which] += ms;
	m_rac.listRecordMsSec[which] += ms;
	m_rac.recordMsTotal += ms;
	m_rac.recordMsSec += ms;
	m_raRecordFrameMs += ms;   // the max is per drawn frame: every list of the draw
	m_rac.recordMsMaxSec = (std::max)(m_rac.recordMsMaxSec, m_raRecordFrameMs);
}

void Scene::raExecuted(int64_t q0)
{
	const double ms = QpcToMs(Qpc() - q0);
	m_rac.execMsTotal += ms;
	m_rac.execMsSec += ms;
	m_raExecFrameMs += ms;   // the max is per drawn frame: every list of the draw
	m_rac.execMsMaxSec = (std::max)(m_rac.execMsMaxSec, m_raExecFrameMs);
}

bool Scene::raTake(SceneList which, int64_t frameId, const char* what)
{
	RaList& l = m_ra[which];
	if(l.redraw)   // row S1: the recorded stage's redraw request, set by the render thread at the list's place
		m_dirty = true;
	l.redraw = false;
	if(l.list && l.frameId != frameId)
	{   // W6: a list of another frame is never executed: LOUD, counted, released, the stage drawn inline below
		m_rac.frameMismatch++;
		char line[512];
		_snprintf_s(line, sizeof(line), _TRUNCATE,
		            "LOUD: record ahead: frame id mismatch: %s list was recorded for frame %lld but frame %lld is drawn (%lld so far): "
		            "not executed, drawn inline at its place (ticket 5553, W6)",
		            what, (long long)l.frameId, (long long)frameId, (long long)m_rac.frameMismatch);
		if(m_rac.frameMismatch <= 3 || m_rac.frameMismatch % 100 == 0)
			RNote("%s", line);
		SafeRelease(l.list);
		if(FrameJobsOwnerChecksFatal())
		{   // test runs (the frame jobs' owner checks are fatal): the process ends here, as a fatal owner violation does
			fprintf(stderr, "%s\nLOUD: record ahead: FATAL (the owner checks are fatal in this run); exit code %d\n", line,
			        kFrameJobsFatalExit);
			fflush(stderr);
			fflush(stdout);
			TerminateProcess(GetCurrentProcess(), (UINT)kFrameJobsFatalExit);
		}
	}
	if(l.list)
		return true;
	if(m_raRecording)
	{   // W8: a place drawn inline in a draw that recorded
		m_rac.listInline[which]++;
		m_rac.listInlineSec[which]++;
	}
	return false;
}

void Scene::raDrop(SceneList which)
{
	RaList& l = m_ra[which];
	if(l.redraw)   // row S1: a dropped list's request is kept (as when the stage set m_dirty while it recorded)
		m_dirty = true;
	l.redraw = false;
	if(!l.list)
		return;
	SafeRelease(l.list);
	m_rac.dropped++;
}

void Scene::raReleasePrediction()
{
	SafeRelease(m_raShadowPredicted);
}

// ---- ticket 5554 (design 3 step 1): the lists as frame jobs ----
// A recording: forked as the list's job when the list is one (W1, W9), with the owners it enters (W5), its lines collected
// on whichever thread runs it (W8: the scope is opened inside the job, so a worker, the render thread at the list's own join
// and the render thread helping at another join all collect); else run here on the render thread and committed at once.
// body captures its inputs by value (R1, W2) and writes only its own list's members (RaList, RaJobOut, its outputs).
void Scene::raRun(SceneList l, const std::function<void()>& body, std::initializer_list<FrameJobOwner*> owners)
{
	m_raOut[l] = RaJobOut();
	if(!raIsJob(l) || !m_jobs)
	{
		body();   // a throw ends the draw here, as before 5554 (the body discarded its partial recording)
		raCommit(l);
		return;
	}
	LogCollector* lc = &m_raLog[l];
	const std::function<void()> fn = body;   // the closure's own copy (the caller's goes out of scope)
	m_jobs->fork(raJob(l),
	             [lc, fn](FrameJob&) {
		             LogCollectScope scope(*lc);   // W8: RNote / RLog of every stage it calls, held until the join
		             fn();
	             },
	             owners);
}

// At the list's place (or in the guard): the join (R3, R4; W4's help), then in this order the job's lines (W8), the pool's
// lines (a failure's LOUD line, owner violations), the hand-back (raCommit: a refusal's LOUD line). A job that threw ends
// the draw here with its exception (W7: at that list's join; the first join in place order that finds one reports it, so
// the lowest-placed failure is the one reported), unless rethrow is off (the guard and the clean-up paths: written only).
void Scene::raJoin(SceneList l, std::initializer_list<FrameJob*> help, bool rethrow)
{
	FrameJob& job = raJob(l);
	if(!job.forked() || !m_jobs)
		return;
	const FrameJobResult& r = help.size() ? m_jobs->join(job, help) : m_jobs->join(job);
	const char* path = r.helpedRun ? "helped at an earlier join" : r.inlineRun ? "the render thread at its join" : "a worker";
	if(m_raTestJobLog)   // TEST ONLY: before the job's own lines (they must follow it: the log-order test)
		RNote("record ahead TEST: list %c frame %lld joined (%s)", "tme"[l], (long long)m_raIn.f.frameId, path);
	LogCollectFlush(m_raLog[l]);
	for(const std::string& s : r.lines)
		RNote("%s", s.c_str());
	for(const std::string& s : FrameJobsTakeLoudLines())
		RNote("%s", s.c_str());
	SceneRecordAheadCounters& c = m_rac;
	c.listJoins[l]++;
	c.listJoinsSec[l]++;
	c.listJoinWaitMs[l] += r.joinWaitMs;
	c.listJoinWaitMsSec[l] += r.joinWaitMs;
	c.listJoinWaitMaxMs[l] = (std::max)(c.listJoinWaitMaxMs[l], r.joinWaitMs);
	c.listJoinWaitMaxMsSec[l] = (std::max)(c.listJoinWaitMaxMsSec[l], r.joinWaitMs);
	if(r.failed)
		c.jobFailures++;
	else if(m_raOut[l].recorded)
	{
		if(r.helpedRun || r.inlineRun)
		{
			c.listAtJoin[l]++;
			c.listAtJoinSec[l]++;
			if(r.helpedRun)
			{
				c.listHelped[l]++;
				c.listHelpedSec[l]++;
			}
		}
		else
		{
			c.listWorker[l]++;
			c.listWorkerSec[l]++;
		}
	}
	raCommit(l);
	if(r.failed && rethrow)
		throw std::runtime_error(std::string("ticket 5554: the recording of ") + kRaWhat[l] + " (frame job) threw: " +
		                         (r.lines.empty() ? std::string("?") : r.lines.back()));
}

void Scene::raJoinAll()
{
	raJoin(kSceneListT, {}, false);   // in place order
	raJoin(kSceneListM, {}, false);
	raJoin(kSceneListE, {}, false);
}

// TEST ONLY (srv_render_scene.h m_raTestJobLog, m_raTestThrow): inside a recording, on its thread
void Scene::raTestBody(SceneList l)
{
	if(m_raTestJobLog)
		for(int i = 0; i < 3; ++i)
			RNote("record ahead TEST: list %c frame %lld line %d on %s", "tme"[l], (long long)m_raIn.f.frameId, i,
			      GetCurrentThreadId() == m_renderThread ? "the render thread" : "a worker");
	if(m_raTestThrow & (1u << l))
		throw std::runtime_error(std::string("record ahead TEST throw in the recording of ") + kRaWhat[l] +
		                         " (C5_RENDER_TEST_RECORD_AHEAD_JOBS_THROW)");
}

FowView Scene::fogViewHere(const char* what) const
{
	if(m_raRecording)
		return m_raIn.fog;
	raMay(m_ownFog, what);
	return m_fow.view();
}

// T: the clear and the terrain draw on T's context, with T's own copy of the Options (row T3) whose shadow map is the one
// the shadow step will hand the terrain (held by a reference until T's place: row T4, so that the map the step may free
// and make again can never be bound by the list or match the check by its address). The prediction and its reference are
// taken here on the render thread; the recording is T's job (ticket 5554) or runs here. false: the terrain draw failed (the
// render-thread recording only: a job's result is read at its place)
bool Scene::recordTerrain(const c5t::Options& op)
{
	ID3D11ShaderResourceView* pred = nullptr;
	if(!raPredictShadow(op, pred))
	{
		m_rac.noPrediction++;
		return true;
	}
	// ticket 5547: the moved wonders' step after the units' (draw()'s own conditions), predicted on the units' result; the
	// frame camera's wrap period from the record point's inputs (m_raIn.f is this frame's); ticket 5708's poll job joined
	// first, so that the step reads the same jobs as its prediction
	if(m_wonderOn && m_models && m_lastShHave && pred)
	{
		const ShadowFrame& wsf = m_shFrame;
		ID3D11ShaderResourceView* ws = nullptr;
		if(!modelsJoined(ModelsPollJob::kAtBegin)
		        ->wonderShadowPredict(pred, wsf.quality, wsf.rawWidth, wsf.rawHeight, wsf.matrices[0], m_raIn.f.cam.wrapPeriod, &ws))
		{
			m_rac.noPrediction++;
			return true;
		}
		if(ws)
			pred = ws;
	}
	c5t::Options opT = op;
	opT.shadow.srv = pred;
	opT.gpuTiming = false;   // A5: no query on the deferred context; gpuTimingBegin / End around the execute
	m_raShadowPredicted = pred;
	if(pred)
		pred->AddRef();
	raRun(
	    kSceneListT,
	    [this, opT]() {
		    raMay(m_ownTerrain, "Renderer::draw (T's recording)");
		    RaList& l = m_ra[kSceneListT];
		    const RaInputs& in = m_raIn;
		    const int64_t q0 = Qpc();
		    try
		    {
			    vppacing::StageScope pace(vppacing::kStTerrain, &Qpc);
			    raTestBody(kSceneListT);
			    const float clear[4] = {0, 0, 0, 0};   // transparent outside the terrain
			    l.ctx->ClearRenderTargetView(in.rtv, clear);
			    m_raTerrainFs = c5t::FrameStats();
			    m_raTerrainDs = m_r->draw(l.ctx, in.rtv, in.dsv, in.cam, opT, &m_raTerrainFs);
		    }
		    catch(...)
		    {   // a stage threw while recording (as it would have thrown inline): no partial recording is left for the next draw
			    raAbort(kSceneListT);
			    throw;
		    }
		    raFinish(kSceneListT);
		    m_raOut[kSceneListT].ticks = Qpc() - q0;
	    },
	    {&m_ownTerrain});
	if(raIsJob(kSceneListT))
		return true;   // ticket 5554: read at T's place after its join
	if(!m_ra[kSceneListT].list)
		return true;   // the terrain drawn inline at its place; the end still recorded
	return m_raTerrainDs.ok();   // false: the list holds what the failed draw issued; the draw ends at the terrain's place
}

// After unitShadowStep: T was recorded with the map it would hand the terrain; another map (apply() made a new one or none)
// drops T, and the terrain is drawn inline at its place (its CPU part runs again: the terrain's LOD rule is idempotent for
// one camera). M is recorded after the step with its Options, so it never predicts (row M12).
void Scene::raCheckPrediction(const c5t::Options& op, int64_t frameId)
{
	if(op.shadow.srv == m_raShadowPredicted)
		return;
	m_rac.mispredicted++;
	if(m_rac.mispredicted <= 3 || m_rac.mispredicted % 100 == 0)
		RNote("LOUD: record ahead: the shadow step handed the terrain another map than predicted (frame %lld; %lld so far): the "
		      "terrain list is dropped and drawn inline", (long long)frameId, (long long)m_rac.mispredicted);
	raDrop(kSceneListT);
}

// M: the extras, the path's depth copy (the record point's decision) and the trees on M's context, after the
// terrain's place (W1: the trees' Screen Overlay pass reads the LOD the terrain draw committed and shares its scratch,
// pan-coherence.md 5.20.3 and 5.20.10 rows T7, M10), with the Options after the shadow step (row M12). Ticket 5554: M's job
// (owners: the extras, the forest, the terrain renderer) or here. Ticket 5804: the arc went to E (after the units).
void Scene::recordMiddle(const c5t::Options& op)
{
	c5t::Options opM = op;
	opM.gpuTiming = false;   // A5 (as T's)
	raRun(
	    kSceneListM,
	    [this, opM]() {
		    RaList& l = m_ra[kSceneListM];
		    const RaInputs& in = m_raIn;
		    const int64_t q0 = Qpc();
		    try
		    {
			    {
				    vppacing::StageScope pace(vppacing::kStDraw, &Qpc);
				    raTestBody(kSceneListM);
				    const int64_t qa = Qpc();
				    extrasDraw(l.ctx, in.rtv, in.dsv, in.w, in.h, in.f, in.fog);
				    pathSaveDepth(l.ctx, in.dsv, in.depth);
				    RaAddPassDraw(Qpc() - qa);   // row S4: counts only on the render thread's pass timer
			    }
			    {
				    vppacing::StageScope pace(vppacing::kStForest, &Qpc);
				    if(m_forest)
					    m_forest->drawStage(l.ctx, in.rtv, in.dsv, in.w, in.h, in.f.cam, *m_r, in.cam, opM, in.fog.fowAnim);
			    }
		    }
		    catch(...)
		    {
			    raAbort(kSceneListM);
			    throw;
		    }
		    raFinish(kSceneListM);   // on failure: drawn inline at its place
		    m_raOut[kSceneListM].ticks = Qpc() - q0;
	    },
	    {&m_ownExtras, &m_ownForest, &m_ownTerrain});
}

// E: the arc, the cloud planes, the particles and the path on E's context. Ticket 5554: E's job (owners: the arc, the fog
// scene, the path's models) or here. Ticket 5804: the arc first, so that it is executed after the units (E's place).
void Scene::recordDrawEnd()
{
	raRun(
	    kSceneListE,
	    [this]() {
		    vppacing::StageScope pace(vppacing::kStDraw, &Qpc);   // the recording is the draw stage's end, done earlier
		    const int64_t q0 = Qpc();
		    RaList& l = m_ra[kSceneListE];
		    const RaInputs& in = m_raIn;
		    m_fow.setRecording(true);
		    try
		    {
			    raTestBody(kSceneListE);
			    l.redraw = arcDraw(l.ctx, in.rtv, in.dsv, in.w, in.h, in.f);   // row S1: set into m_dirty at E's place
			    m_fow.afterWorld(l.ctx, in.rtv, in.dsv, in.w, in.h);
			    if(pathDraw(l.ctx, in.rtv, in.dsv, in.w, in.h, in.f, in.fog, in.depth))   // row S1: set at E's place
				    l.redraw = true;
		    }
		    catch(...)
		    {
			    m_fow.setRecording(false);
			    raAbort(kSceneListE);
			    throw;
		    }
		    m_fow.setRecording(false);
		    m_raEndTimed = m_fow.recordedTimed();
		    // on failure the cloud planes and the path are drawn inline at their place (their CPU part runs again: the particles
		    // step once more)
		    raFinish(kSceneListE);
		    const int64_t t = Qpc() - q0;
		    RaAddPassDraw(t);   // row S4: counts only on the render thread's pass timer
		    m_raOut[kSceneListE].ticks = t;
	    },
	    {&m_ownArc, &m_ownFog, &m_ownPath});
}

void Scene::drawEnd(ID3D11DeviceContext* ctx, ID3D11RenderTargetView* rtv, ID3D11DepthStencilView* dsv, uint32_t w, uint32_t h,
                    const SceneFrame& f)
{
	raJoin(kSceneListE, {}, true);   // ticket 5554 (W6): E joined at the end's place
	if(raTake(kSceneListE, f.frameId, kRaWhat[kSceneListE]))
	{
		RaList& l = m_ra[kSceneListE];
		const int64_t q0 = Qpc();
		raMay(m_ownFog, "FowScene::listTiming (the end's place)");   // ticket 5554 (W5): after E's join
		if(m_raEndTimed)
			m_fow.listTiming(ctx, true);
		ctx->ExecuteCommandList(l.list, FALSE);
		if(m_raEndTimed)
		{
			m_fow.listTiming(ctx, false);
			m_rac.timedLists++;
		}
		SafeRelease(l.list);
		m_rac.lists++;
		m_rac.listsSec++;
		raExecuted(q0);
		return;
	}
	m_raEndInline = false;
	// ticket 0199 part 2, placed by ticket 5804 (live-options.md 6.15): the ranged-attack arc after the trees, the cities and
	// landmarks, the units and their particles, before the cloud planes, into the same colour and depth. Its depth pre-pass
	// (stock's, arrows-and-movement-path.md 1.7) made everything drawn after it and behind it vanish when it stood before the
	// trees (0199's place, from the code's call order in pass B); stock's capture has its two draws after the world's model
	// draws (arrows-and-path-line.md 3), so those show through it, tinted red. A failure is LOUD and counted, the frame stands.
	// With record ahead it is E's first stage, so the fog's GPU timing of a timed E list includes its two small draws.
	if(arcDraw(ctx, rtv, dsv, w, h, f))
		m_dirty = true;   // ticket 5553 (S1): the arc's request, by value
	// issue 3954: the cloud planes after the terrain and the water, into the same colour and depth (fog-of-war.md 2.3, 5.1);
	// a failure is LOUD and counted by the fog scene, the frame stands
	raMay(m_ownFog, "FowScene::afterWorld (the end's place)");   // ticket 5554 (W5)
	m_fow.afterWorld(ctx, rtv, dsv, w, h);
	// ticket 0300 part 2: the move-order path's models at the end of the world pass, after the cloud planes (stock: FluidFOW
	// 0x602B10 before MovementPath's render 0x519B90, the last call of world pass B; path-models.md 7.2), into the same colour
	// and depth; a failure is LOUD and counted, the frame stands. Ticket 5553: the fog view read here, the depth decision of
	// this draw (the middle's place or the record point)
	if(pathDraw(ctx, rtv, dsv, w, h, f, m_fow.view(), m_pathDepthPick))
		m_dirty = true;   // ticket 5553 (S1): the path's request, by value
}

void Scene::dropRecorded()
{
	raDrop(kSceneListT);
	raDrop(kSceneListM);
	raDrop(kSceneListE);
	raReleasePrediction();
}

// ---- ticket 0199 part 2: the ranged-attack arc (research/05-graphics-composition/arrows-and-path-line.md 13) ----
// UiBridge::Kind (proxy/src/proxy_ui_bridge.h), repeated here: the proxy's header is not included on this side.
static const uint16_t kUiKindSpawnArrow = 1, kUiKindRemoveAllArrows = 2;

// ---- ticket 5729: the arc and the path switched in the running game (live-options.md 6.3) ----
// The proxy decides who draws an overlay and changes that only while the overlay is hidden, so after a switch to off the
// server may still have to draw for a while. The pass therefore stays as it was made (its records stop coming once the
// proxy has handed the overlay back), and a later switch to on finds it ready.
// Ticket 5801 (6.16): a pass that has to be made is made on the live worker: c5r's index of the install (0.6 to 1.5 s), the
// settings, the models, the textures, the programs and the device objects. Its ready bit comes with the poll that takes it,
// and the proxy waits for that bit, so until then the game goes on drawing its own. Switched off meanwhile: the pass is
// finished and kept, as one made before. It could not be made: the lines of makeArc and makePath, no ready bit, nothing on
// its way; the next switch to on tries again.
struct Scene::OverlayJob : LiveWorker::Job
{
	ID3D11Device* dev = nullptr;   // AddRef'd
	std::wstring exe, install;
	bool arc = false, path = false, arcSettings = false;
	const c5r::pathmodels::PathModels* models = nullptr;   // the scene's, if loaded (kept until the scene ends)
	OverlayMade made;
	int64_t postedQpc = Qpc();
	double ms = 0;
	~OverlayJob() override
	{
		made = OverlayMade();   // its device objects before the device
		if(dev)
			dev->Release();
	}
	void run() override
	{
		const int64_t q0 = Qpc();
		if(LiveReadTestHook())
			LiveReadTestHook()("overlays");
		c5r::gamefs::GameFiles files;
		const bool filesOk = !cancelled() && (path || arcSettings) && !install.empty() && files.open(install).ok();   // not open: the pass's own LOUD line
		if(arc && !cancelled())
			makeArc(dev, exe, install, filesOk ? &files : nullptr, arcSettings, made);
		if(path && !cancelled())
			makePath(dev, exe, install, filesOk ? &files : nullptr, models, made);
		ms = QpcToMs(Qpc() - q0);
	}
};

bool Scene::overlayOnItsWay(bool arc) const
{
	for(const auto& j : m_ovlJobs)
		if(arc ? j->arc : j->path)
			return true;
	return false;
}

void Scene::overlaysLive(ID3D11Device* dev, const SceneOptions& next, const SceneLiveChange& ch, std::string& done)
{
	auto add = [&done](const char* name, bool on, bool ready) {
		done += std::string(done.empty() ? "" : "; ") + name +
		        (!on ? " handed back to the game once it is hidden" :
		         ready ? " ready on the server as it was made before" :
		                 " is made on the live worker: the game goes on drawing it until it is ready (ticket 5801)");
	};
	bool arcMake = false, pathMake = false;
	if(ch.arc)
	{
		m_opt.arc = next.arc;
		m_arcKept = true;
		m_arcOn = m_arcOn || next.arc;
		arcMake = next.arc && (!m_arcR || m_arcErrRow >= kOverlayErrRow) && !overlayOnItsWay(true);
	}
	if(ch.path)
	{
		m_opt.path = next.path;
		m_pathKept = true;
		m_pathOn = m_pathOn || next.path;
		pathMake = next.path && (!m_pathR || m_pathErrRow >= kOverlayErrRow) && !overlayOnItsWay(false);
	}
	if(ch.terrain)
		return;   // the re-init that follows makes both (releaseDevice ends a job under way first)
	if(arcMake || pathMake)
	{
		std::shared_ptr<OverlayJob> j = std::make_shared<OverlayJob>();
		j->dev = dev;
		dev->AddRef();
		j->exe = next.exe;
		j->install = next.install;
		j->arc = arcMake;
		j->path = pathMake;
		j->arcSettings = arcMake && !m_arcSettingsRead;
		j->models = m_pathM.get();
		if(arcMake)   // one that failed its draws goes now
		{
			m_arcR.reset();
			m_arcC.ready = false;
			m_arcErrRow = 0;
		}
		if(pathMake)
		{
			m_pathR.reset();
			m_pathC.ready = false;
			m_pathErrRow = 0;
		}
		m_ovlJobs.push_back(j);
		m_liveWorker->post(this, j);
	}
	if(ch.arc)
		add("the arc", next.arc, m_arcC.ready);
	if(ch.path)
		add("the path's markers", next.path, m_pathC.ready);
	publishOverlays(false);
}

// Once per poll, between draws: what the live worker has made comes into force, with its ready bit
void Scene::overlaysPoll()
{
	while(!m_ovlJobs.empty() && m_ovlJobs.front()->done())
	{
		const std::shared_ptr<OverlayJob> j = m_ovlJobs.front();
		m_ovlJobs.erase(m_ovlJobs.begin());
		for(const std::string& l : j->made.lines)
			RNote("%s", l.c_str());
		if(!j->threw().empty())
			RNote("LOUD: options: live: the overlays' passes could not be made: %s (ticket 5801)", j->threw().c_str());
		const int64_t q0 = Qpc();
		if(j->arc)
			arcTake(j->made);
		if(j->path)
			pathTake(j->made);
		publishOverlays(true);
		m_dirty = true;
		const double waited = QpcToMs(q0 - j->postedQpc), here = QpcToMs(Qpc() - q0);
		for(int k = 0; k < 2; ++k)
		{
			if(!(k ? j->path : j->arc))
				continue;
			const bool ready = k ? m_pathC.ready : m_arcC.ready;
			RNote("%soptions: live: %s %s (%.0f ms on the live worker, %.0f ms after the switch, taken in %.1f ms; ticket 5801)", ready ? "" : "LOUD: ",
			      k ? "the path's markers" : "the arc",
			      ready ? "made on the server and ready" : "is NOT ready on the server (its line above): the game goes on drawing it", j->ms, waited, here);
		}
	}
}

// The ready bits for the proxy (shell_shared.h VPShellOverlay). Render thread, no job of the frame running: after init, a
// live change and every frame (joinFrameJobs), and before the device's objects go. A pass that failed kOverlayErrRow draws
// in a row is not ready: the proxy then gives the overlay back to the EXE at its next hidden moment. It is made again, and
// may be ready again, with the device or at a switch to on.
void Scene::publishOverlays(bool made)
{
	const uint32_t bits = (m_arcOn && m_arcR && m_arcErrRow < kOverlayErrRow ? VPOVL_ARC : 0u) |
	                      (m_pathOn && m_pathR && m_pathM && m_pathErrRow < kOverlayErrRow ? VPOVL_PATH : 0u);
	if(m_hdr)
	{
		VPSHELL_OVERLAY(m_hdr)->drawn[0] = (uint32_t)m_arcC.drawnFrames;
		VPSHELL_OVERLAY(m_hdr)->drawn[1] = (uint32_t)m_pathC.drawnFrames;
	}
	if(bits == m_ovlBits && !made)
		return;
	if(m_hdr)
	{
		VPShellOverlay* b = VPSHELL_OVERLAY(m_hdr);
		if(made)
			b->generation = ++m_ovlGen;
		if(b->bits & ~bits)
			b->losses = b->losses + 1;
		b->serverPid = GetCurrentProcessId();
		MemoryBarrier();
		InterlockedExchange((volatile LONG*)&b->bits, (LONG)bits);
		b->changes = b->changes + 1;
	}
	m_ovlBits = bits;
}

// Ticket 5801: what both passes are made from. The device alone is used (ID3D11Device is free-threaded; buffers, textures
// and states are created, the textures and the path's meshes with their data): no Map, no UpdateSubresource and no mip
// generation, all of which need the immediate context, which neither function is given. Any thread.
static std::string OverlayLine(const char* fmt, ...)
{
	char b[1024];
	va_list a;
	va_start(a, fmt);
	_vsnprintf_s(b, sizeof(b), _TRUNCATE, fmt, a);
	va_end(a);
	return b;
}

void Scene::makeArc(ID3D11Device* dev, const std::wstring& exe, const std::wstring& install, const c5r::gamefs::GameFiles* files,
                    bool readSettings, OverlayMade& out)
{
	if(readSettings)
	{
		if(!files)
		{
			out.lines.push_back(OverlayLine("LOUD: arc: render_arc=1 but the install's index is not open ('%ls'): no %s, the arc is not drawn",
			                                install.c_str(), c5r::arc::kSettingsFile));
			return;
		}
		std::vector<uint8_t> bytes;
		std::string origin, note;
		c5r::arc::Settings s;
		c5r::Status as = files->read(c5r::arc::kSettingsFile, bytes, &origin);
		if(as.ok())
			as = c5r::arc::parseSettings(reinterpret_cast<const char*>(bytes.data()), bytes.size(), s, &note);
		if(!as.ok())
		{
			out.lines.push_back(OverlayLine("LOUD: arc: %s not read from the install '%ls': %s; the arc is not drawn", c5r::arc::kSettingsFile,
			                                install.c_str(), as.str().c_str()));
			return;
		}
		out.settings = s;
		out.settingsRead = true;
		out.lines.push_back(OverlayLine("arc: %s from %s (target_height %.2f, anim_speed %.2f s, alpha %.2f, ambient %.2f)%s%s",
		                                c5r::arc::kSettingsFile, origin.c_str(), s.targetHeight, s.animSpeed, s.alpha, s.ambient,
		                                note.empty() ? "" : "; defaults kept for: ", note.c_str()));
	}
	std::unique_ptr<c5r::arc::Renderer> r(new c5r::arc::Renderer());
	const int64_t q0 = Qpc();
	const c5r::Status st = r->init(dev, exe);
	if(!st.ok())
	{
		out.lines.push_back(OverlayLine("LOUD: arc: render_arc=1 but the renderer did not start (ArrowShader from '%ls'): %s; the arc is not drawn",
		                                exe.c_str(), st.str().c_str()));
		return;
	}
	out.arc = std::move(r);
	out.lines.push_back(OverlayLine("terrain scene: render_arc=1: the ranged-attack arc (c5r::arc, ArrowShader from the EXE, %.1f ms), drawn "
	                                "after the units, before the cloud planes (ticket 5804)",
	                                QpcToMs(Qpc() - q0)));
}

void Scene::arcTake(OverlayMade& m)
{
	if(m.settingsRead)
	{
		m_arc.setSettings(m.settings);
		m_arcSettingsRead = true;
	}
	if(!m.arc)
		return;
	m_arcR = std::move(m.arc);
	m_arcC.ready = true;
}

void Scene::arcInit(ID3D11Device* dev, const SceneOptions& o, const c5r::gamefs::GameFiles* files)
{
	m_arcR.reset();
	m_arcC.ready = false;
	m_arcErrRow = 0;
	if(!m_arcOn)
	{
		RNote("terrain scene: render_arc=0: no ranged-attack arc (the EXE draws its own unless its Arrows view bit is cleared)");
		return;
	}
	OverlayMade m;
	makeArc(dev, o.exe, o.install, files, !m_arcSettingsRead, m);
	for(const std::string& l : m.lines)
		RNote("%s", l.c_str());
	arcTake(m);
}

void Scene::arcFeed(const SrvFeed::Batch& b)
{
	if(!m_arcOn)
		return;
	for(const SrvFeed::Event& e : b.events)
	{
		if(e.kind == SrvFeed::kLoadBegin || (e.kind == SrvFeed::kUiMirror && e.flags == kUiKindRemoveAllArrows))
		{
			m_arcC.removes++;
			m_arcPending = false;
			if(m_arc.visible())
				m_dirty = true;
			m_arc.removeAll();
		}
		else if(e.kind == SrvFeed::kUiMirror && e.flags == kUiKindSpawnArrow)
		{
			m_arcC.spawns++;
			memcpy(m_arcPend, e.a, sizeof(m_arcPend));
			m_arcPending = true;
			m_dirty = true;
		}
	}
}

bool Scene::arcDraw(ID3D11DeviceContext* ctx, ID3D11RenderTargetView* rtv, ID3D11DepthStencilView* dsv, uint32_t w, uint32_t h,
                    const SceneFrame& f)
{
	raMay(m_ownArc, "Scene::arcDraw");   // ticket 5554 (W5): E's job (M's before 5804) owns the arc from its fork to its join
	if(!m_arcOn || !m_arcR)
		return false;
	const double now = f.nowMs >= 0 ? f.nowMs : QpcToMs(Qpc());
	c5r::arc::DrawInput in;
	in.colour = rtv;
	in.depth = dsv;
	in.width = w;
	in.height = h;
	for(int i = 0; i < 4; ++i)   // view 0 x projection (row vectors), as the EXE's 0xDA1310 x 0xDA12D0 (arrows-and-movement-path.md 1.7)
		for(int j = 0; j < 4; ++j)
		{
			float a = f.cam.view[0][i * 4 + 0] * f.cam.proj[0 * 4 + j];
			a += f.cam.view[0][i * 4 + 1] * f.cam.proj[1 * 4 + j];
			a += f.cam.view[0][i * 4 + 2] * f.cam.proj[2 * 4 + j];
			a += f.cam.view[0][i * 4 + 3] * f.cam.proj[3 * 4 + j];
			in.viewProj[i * 4 + j] = a;
		}
	auto fail = [&](int64_t& counter, const char* what, const c5r::Status& st) {
		counter++;
		const std::string e = std::string(what) + ": " + st.str();
		if(e != m_arcLastErr || counter <= 3)
			RNote("LOUD: arc: %s (frame %lld; %lld so far): the frame is drawn without the arc", e.c_str(), (long long)f.frameId,
			      (long long)counter);
		m_arcLastErr = e;
	};
	if(m_arcPending)
	{
		m_arcPending = false;
		float planes[6][4], start[3], endXY[2];
		c5r::Status st = m_haveGrid ? c5r::arc::frustumPlanes(in.viewProj, planes)
		                            : c5r::Status::fail(c5r::Err::NotFound, "no height field yet");
		if(st.ok())
			st = c5r::arc::spawnPoints(m_grid, m_arcPend[0], m_arcPend[1], m_arcPend[2], m_arcPend[3], planes, start, endXY);
		if(st.ok())
			st = m_arc.spawn(start, endXY);
		if(st.ok())
		{
			m_arcC.applied++;
			m_arcLastMs = now;   // the growth starts with this frame
			if(m_arcC.applied <= 3)
				RNote("arc: spawn %lld: plots (%d, %d) -> (%d, %d), start (%.2f, %.2f, %.2f), end (%.2f, %.2f, %.2f)", (long long)m_arcC.applied,
				      m_arcPend[0], m_arcPend[1], m_arcPend[2], m_arcPend[3], start[0], start[1], start[2], endXY[0], endXY[1],
				      m_arc.settings().targetHeight);
		}
		else
		{
			char what[96];
			snprintf(what, sizeof(what), "spawn of plots (%d, %d) -> (%d, %d) refused", m_arcPend[0], m_arcPend[1], m_arcPend[2], m_arcPend[3]);
			fail(m_arcC.spawnErrors, what, st);
		}
	}
	double dt = m_arcLastMs >= 0 ? (now - m_arcLastMs) / 1000.0 : 0.0;
	m_arcLastMs = now;
	if(!(dt >= 0))
		dt = 0;   // a clock that went back (another recording's span) or not finite
	if(dt > 0.25)
		dt = 0.25;
	const c5r::Status us = m_arc.update((float)dt);
	if(!us.ok())
	{
		fail(m_arcC.drawErrors, "update", us);
		m_arcErrRow++;   // ticket 5729 (publishOverlays, after the frame's jobs)
		return false;
	}
	if(!m_arc.visible())
		return false;
	c5r::arc::DrawStats ds;
	const c5r::Status st = m_arcR->draw(ctx, in, m_arc, &ds);
	if(!st.ok())
	{
		fail(m_arcC.drawErrors, "draw", st);
		m_arcErrRow++;
		return false;
	}
	m_arcErrRow = 0;
	m_arcC.drawnFrames++;
	m_arcC.uploads += ds.uploads;
	// the next frame grows it further, also when the camera holds still: the request goes back as a value (ticket 5553, row
	// S1: the caller sets m_dirty, inline at once, for a recorded list at its place)
	return m_arc.growing();
}

// ---- ticket 0300 part 2: the move-order path's models (research/05-graphics-composition/path-models.md 7) ----
// UiBridge::Kind and the kPath* bits (proxy/src/proxy_ui_bridge.h), repeated here: the proxy's header is not included on
// this side.
static const uint16_t kUiKindDisplayMovement = 4, kUiKindPathNode = 8;
static const uint32_t kUiPathIndexMask = 0xFF, kUiPathCountShift = 8, kUiPathTested = 1u << 16, kUiPathEmbark = 1u << 17,
                      kUiPathAttack = 1u << 18, kUiPathSwap = 1u << 19;
// The placement's floor: the EXE's constant 10.116731 (.rdata 0xA7A040, stored at +0x5E90 by the constructor 0x5D0D30;
// path-models.md 7.1) [C].
static const float kPathFloorZ = 10.116731f;

// Ticket 5801: as makeArc (its comment). models: the 18 models loaded before; null: loaded here.
void Scene::makePath(ID3D11Device* dev, const std::wstring& exe, const std::wstring& install, const c5r::gamefs::GameFiles* files,
                     const c5r::pathmodels::PathModels* models, OverlayMade& out)
{
	const int64_t q0 = Qpc();
	if(!files)
	{
		out.lines.push_back(OverlayLine("LOUD: path: render_path=1 but the install's index is not open ('%ls'): no %s, the path is not drawn",
		                                install.c_str(), models ? "textures" : "models"));
		return;
	}
	if(!models)
	{
		std::unique_ptr<c5r::pathmodels::PathModels> m(new c5r::pathmodels::PathModels());
		const c5r::Status ls = m->load(*files);
		if(!ls.ok())
		{
			out.lines.push_back(OverlayLine("LOUD: path: render_path=1 but the 18 models of assets/UI/Overlays did not load from '%ls': %s; the "
			                                "path is not drawn",
			                                install.c_str(), ls.str().c_str()));
			return;
		}
		out.pathModels = std::move(m);
		models = out.pathModels.get();
	}
	std::unique_ptr<c5r::pathmodels::PathRenderer> r(new c5r::pathmodels::PathRenderer());
	c5r::Status st = r->openPrograms(exe);
	if(st.ok())
		st = r->create(dev, *models, c5r::pathmodels::gameFilesReader(*files));
	if(!st.ok())
	{
		out.lines.push_back(OverlayLine("LOUD: path: render_path=1 but the renderer did not start (UIShader from '%ls', the textures from the "
		                                "install): %s; the path is not drawn",
		                                exe.c_str(), st.str().c_str()));
		return;
	}
	out.path = std::move(r);
	out.lines.push_back(OverlayLine("terrain scene: render_path=1: the move-order path's models (c5r::pathmodels, 18 assets, UIShader from the "
	                                "EXE, %.1f ms), drawn at the end of the world pass",
	                                QpcToMs(Qpc() - q0)));
}

void Scene::pathTake(OverlayMade& m)
{
	if(m.pathModels)
		m_pathM = std::move(m.pathModels);
	if(!m.path)
		return;
	m_pathR = std::move(m.path);
	m_pathC.ready = true;
	m_pathChanged = true;   // a device rebuild with a path shown draws it again
}

void Scene::pathInit(ID3D11Device* dev, const SceneOptions& o, const c5r::gamefs::GameFiles* files)
{
	m_pathR.reset();
	m_pathC.ready = false;
	m_pathErrRow = 0;
	if(!m_pathOn)
	{
		RNote("terrain scene: render_path=0: no move-order path markers (the EXE draws its own unless its MovementPath view bit is cleared)");
		return;
	}
	OverlayMade m;
	makePath(dev, o.exe, o.install, files, m_pathM.get(), m);
	for(const std::string& l : m.lines)
		RNote("%s", l.c_str());
	pathTake(m);
}

void Scene::pathFeed(const SrvFeed::Batch& b)
{
	if(!m_pathOn)
		return;
	for(const SrvFeed::Event& e : b.events)
	{
		if(e.kind == SrvFeed::kLoadBegin)
		{
			m_pathC.loads++;
			m_pathAsm.clear();
			m_pathNodes.clear();
			m_pathBits = 0;
			m_pathMouseX = m_pathMouseY = -1;
			if(m_pathShown || !m_pathInst.empty())
				m_dirty = true;
			m_pathShown = false;
			m_pathChanged = true;
		}
		else if(e.kind == SrvFeed::kUiMirror && e.flags == kUiKindDisplayMovement)
		{
			const bool show = e.a[0] != 0;
			(show ? m_pathC.shows : m_pathC.hides)++;
			if(show || m_pathShown)
				m_dirty = true;
			m_pathShown = show;
			m_pathChanged = true;   // stock rebuilds its list at every show and clears it at every hide
		}
		else if(e.kind == SrvFeed::kUiMirror && e.flags == kUiKindPathNode)
		{
			m_pathC.nodeRecords++;
			const uint32_t bits = (uint32_t)e.a[2];
			const uint32_t idx = bits & kUiPathIndexMask, count = (bits >> kUiPathCountShift) & 0xFF;
			PathNodeIn n;
			n.x = (int16_t)(uint16_t)((uint32_t)e.a[0] & 0xFFFF);
			n.y = (int16_t)(uint16_t)((uint32_t)e.a[0] >> 16);
			n.turn = (int16_t)e.a[1];   // the EXE keeps the turn value as 16 bits (arrows-and-movement-path.md 3)
			n.embark = (bits & kUiPathEmbark) != 0;
			if(count == 0)   // an empty path: the record carries the mouse plot and the cursor's tests
			{
				m_pathAsm.clear();
				m_pathNodes.clear();
				m_pathBits = bits;
				m_pathMouseX = n.x;
				m_pathMouseY = n.y;
				m_pathC.paths++;
				m_pathChanged = true;
				if(m_pathShown)
					m_dirty = true;
				continue;
			}
			if(idx == 0)
			{
				m_pathAsm.clear();
				m_pathAsmUpdate = (uint32_t)e.a[3];
				m_pathAsmCount = count;
			}
			else if((uint32_t)e.a[3] != m_pathAsmUpdate || count != m_pathAsmCount || idx != m_pathAsm.size())
			{
				m_pathC.broken++;
				if(m_pathC.broken <= 3)
					RNote("LOUD: path: a node record that does not continue the path being assembled (update %d, node %u of %u; assembling "
					      "update %u, %zu of %u): dropped",
					      e.a[3], idx, count, m_pathAsmUpdate, m_pathAsm.size(), m_pathAsmCount);
				m_pathAsm.clear();
				m_pathAsmCount = 0;
				continue;
			}
			m_pathAsm.push_back(n);
			if(m_pathAsm.size() == m_pathAsmCount)
			{
				m_pathNodes.swap(m_pathAsm);
				m_pathAsm.clear();
				m_pathBits = bits;   // the last node's record: kPathAttack belongs to it
				m_pathC.paths++;
				m_pathChanged = true;
				if(m_pathShown)
					m_dirty = true;
			}
		}
	}
}

void Scene::pathFail(int64_t& counter, const char* what, const c5r::Status& st, int64_t frameId)
{
	counter++;
	const std::string e = std::string(what) + ": " + st.str();
	if(e != m_pathLastErr || counter <= 3)
		RNote("LOUD: path: %s (frame %lld; %lld so far): the frame is drawn without the path", e.c_str(), (long long)frameId,
		      (long long)counter);
	m_pathLastErr = e;
}

// The camera's world matrix of a view (row vectors: p_view = p_world x V, V = [R 0; t 1]): [R^T 0; -t R^T 1].
static c5r::pathmodels::Mat4 PathCameraWorld(const float* v)
{
	c5r::pathmodels::Mat4 c;
	for(int i = 0; i < 3; ++i)
		for(int j = 0; j < 3; ++j)
			c.m[i * 4 + j] = v[j * 4 + i];
	for(int j = 0; j < 3; ++j)
		c.m[12 + j] = -(v[12] * v[j * 4 + 0] + v[13] * v[j * 4 + 1] + v[14] * v[j * 4 + 2]);
	c.m[3] = c.m[7] = c.m[11] = 0;
	c.m[15] = 1;
	return c;
}

// ticket 5553 (design 3 step 0, W2): only the copy, with the decision given as a value (pan-coherence.md 5.20.10 row M7)
void Scene::pathSaveDepth(ID3D11DeviceContext* ctx, ID3D11DepthStencilView* dsv, const ScenePathDepth& depth)
{
	if(!depth.saved || !depth.tex)
		return;
	ID3D11Resource* res = nullptr;
	dsv->GetResource(&res);
	if(res)
		ctx->CopyResource(depth.tex, res);
	SafeRelease(res);
}

// ticket 0753 (J3): record ahead took the decision (and made the texture) at the record point this draw; else it is taken
// here, at the copy's place, as before
void Scene::pathDepthAtPlace(ID3D11DeviceContext* ctx, ID3D11DepthStencilView* dsv)
{
	if(!m_pathDepthAhead)
		m_pathDepthPick = pathDepthPrepare(dsv);
	pathSaveDepth(ctx, dsv, m_pathDepthPick);
}

ScenePathDepth Scene::pathDepthPrepare(ID3D11DepthStencilView* dsv)
{
	raMay(m_ownPath, "Scene::pathDepthPrepare");   // ticket 5554 (W5): before E's fork (E owns the path's models)
	ScenePathDepth no;
	// only while a path is shown (the list may be rebuilt at this frame's pathDraw: shown is enough)
	if(!m_pathOn || !m_pathR || !m_pathShown || !dsv || !m_dev)
		return no;
	ID3D11Resource* res = nullptr;
	dsv->GetResource(&res);
	ID3D11Texture2D* src = nullptr;
	if(res)
		res->QueryInterface(__uuidof(ID3D11Texture2D), reinterpret_cast<void**>(&src));
	SafeRelease(res);
	if(!src)
		return no;
	D3D11_TEXTURE2D_DESC sd;
	src->GetDesc(&sd);
	SafeRelease(src);
	if(m_pathDepthTex)
	{
		D3D11_TEXTURE2D_DESC od;
		m_pathDepthTex->GetDesc(&od);
		if(od.Width != sd.Width || od.Height != sd.Height || od.Format != sd.Format || od.SampleDesc.Count != sd.SampleDesc.Count)
		{
			SafeRelease(m_pathDepth);
			SafeRelease(m_pathDepthTex);
		}
	}
	if(!m_pathDepthTex)
	{
		D3D11_TEXTURE2D_DESC d = sd;
		d.BindFlags = D3D11_BIND_DEPTH_STENCIL;
		d.CPUAccessFlags = 0;
		d.MiscFlags = 0;
		d.Usage = D3D11_USAGE_DEFAULT;
		D3D11_DEPTH_STENCIL_VIEW_DESC vd;
		dsv->GetDesc(&vd);
		HRESULT hr = m_dev->CreateTexture2D(&d, nullptr, &m_pathDepthTex);
		if(SUCCEEDED(hr))
			hr = m_dev->CreateDepthStencilView(m_pathDepthTex, &vd, &m_pathDepth);
		if(FAILED(hr))
		{
			SafeRelease(m_pathDepth);
			SafeRelease(m_pathDepthTex);
			pathFail(m_pathC.drawErrors, "depth copy", c5r::Status::fail(c5r::Err::Device, "the depth copy could not be made"), 0);
			return no;
		}
	}
	ScenePathDepth d;
	d.saved = true;
	d.tex = m_pathDepthTex;
	d.view = m_pathDepth;
	return d;
}

bool Scene::pathDraw(ID3D11DeviceContext* ctx, ID3D11RenderTargetView* rtv, ID3D11DepthStencilView* dsv, uint32_t w, uint32_t h,
                     const SceneFrame& f, const FowView& fog, const ScenePathDepth& depth)
{
	raMay(m_ownPath, "Scene::pathDraw");   // ticket 5554 (W5): E's job owns the path's models
	if(!m_pathOn || !m_pathR || !m_pathM)
		return false;
	if(depth.saved && depth.view)
		dsv = depth.view;   // the depth before the trees and the units (pathSaveDepth)
	namespace pm = c5r::pathmodels;
	// the SelectedAni clock (the EXE's +0x5E88: the frames' dt summed, path-models.md 7.1), clamped per frame as the arc's
	const double now = f.nowMs >= 0 ? f.nowMs : QpcToMs(Qpc());
	double dt = m_pathLastMs >= 0 ? (now - m_pathLastMs) / 1000.0 : 0.0;
	m_pathLastMs = now;
	if(!(dt >= 0))
		dt = 0;
	if(dt > 0.25)
		dt = 0.25;
	m_pathClock += dt;
	if(m_pathClock > 3600.0)
		m_pathClock = fmod(m_pathClock, 3600.0);   // the clip loops; keep the float time precise
	if(m_pathChanged && m_haveGrid)
	{
		m_pathChanged = false;
		m_pathInst.clear();
		m_pathC.rebuilds++;
		if(m_pathShown)
		{
			// ticket 5553 (W2, row E8): the fog view as a value (the plot states' address and count, the table size)
			const c5r::fow::PlotState* fs = fog.states;
			const size_t fn = fs ? fog.stateCount : 0;
			const uint32_t fw = fog.width, fh = fog.height;
			auto unexplored = [&](int x, int y) -> uint8_t {
				if(!fn || x < 0 || y < 0 || (uint32_t)x >= fw || (uint32_t)y >= fh || (size_t)y * fw + x >= fn)
					return 0;
				return fs[(size_t)y * fw + x] == c5r::fow::PlotState::Unexplored ? 1 : 0;
			};
			pm::PathInput in;
			std::vector<uint8_t> fog;
			c5r::Status st = c5r::Status::Ok();
			bool place = true;
			if(!m_pathNodes.empty())
			{
				for(const PathNodeIn& n : m_pathNodes)
				{
					pm::PathNode pn;
					pn.x = n.x;
					pn.y = n.y;
					pn.turn = n.turn;
					in.nodes.push_back(pn);
					in.embark.push_back(n.embark ? 1 : 0);
					fog.push_back(unexplored(n.x, n.y));
				}
				in.lastIsAttack = (m_pathBits & kUiPathAttack) != 0;
				st = pm::nodePositions(m_grid, in.nodes, fog, std::vector<uint8_t>(), kPathFloorZ, in.pos);
			}
			else if(m_pathMouseX >= 0 && m_pathMouseY >= 0)
			{
				pm::PathNode c;
				c.x = m_pathMouseX;
				c.y = m_pathMouseY;
				std::vector<pm::Vec3> cp;
				st = pm::nodePositions(m_grid, std::vector<pm::PathNode>(1, c), std::vector<uint8_t>(1, unexplored(c.x, c.y)),
				                       std::vector<uint8_t>(), kPathFloorZ, cp);
				if(st.ok())
					in.cursor = cp[0];
				in.cursorKind = (m_pathBits & kUiPathSwap) ? pm::CursorKind::Embark
				                                           : ((m_pathBits & kUiPathAttack) ? pm::CursorKind::Attack : pm::CursorKind::Inaccessible);
			}
			else
				place = false;   // no path and no mouse plot known: nothing to place
			pm::PlacementStats ps;
			if(place && st.ok())
				st = pm::placePath(in, m_pathInst, &ps);
			if(!st.ok())
			{
				m_pathInst.clear();
				pathFail(m_pathC.placeErrors, "placement", st, f.frameId);
			}
			else if(place && ++m_pathPlacedLogs <= 40)
			{
				// the first 40 placed lists: their nodes' embark bits and the instances' assets (the EXE's index)
				std::string emb, assets;
				for(const PathNodeIn& n : m_pathNodes)
					emb += n.embark ? '1' : '0';
				for(const pm::Instance& i : m_pathInst)
					assets += std::to_string((int)i.asset) + " ";
				RNote("path: list %lld: %zu node(s) (first (%d, %d), last (%d, %d)), embark bits %s, %zu instance(s) (dropped %u), "
				      "tested %d, last attack %d, cursor (%d, %d), assets %s",
				      (long long)m_pathC.rebuilds, m_pathNodes.size(), m_pathNodes.empty() ? -1 : m_pathNodes.front().x,
				      m_pathNodes.empty() ? -1 : m_pathNodes.front().y, m_pathNodes.empty() ? -1 : m_pathNodes.back().x,
				      m_pathNodes.empty() ? -1 : m_pathNodes.back().y, emb.c_str(), m_pathInst.size(), ps.dropped,
				      (m_pathBits & kUiPathTested) ? 1 : 0, (m_pathBits & kUiPathAttack) ? 1 : 0, m_pathMouseX, m_pathMouseY,
				      assets.c_str());
			}
		}
		m_pathC.lastInstances = (uint32_t)m_pathInst.size();
	}
	if(m_pathInst.empty())
		return false;
	// the EXE's two lists (path-models.md 7.1): each instance with the first view that holds it, at most two views; here
	// "holds" is the view whose clip-space position of the instance is nearest the screen's middle, within 1.25 [I: the
	// EXE tests world boxes widened by 64 units]
	const uint32_t nViews = f.cam.numViews == 0 ? 1u : (f.cam.numViews > 2 ? 2u : f.cam.numViews);
	pm::Mat4 vp[2];
	for(uint32_t v = 0; v < nViews; ++v)
		for(int i = 0; i < 4; ++i)
			for(int j = 0; j < 4; ++j)
			{
				float a = f.cam.view[v][i * 4 + 0] * f.cam.proj[0 * 4 + j];
				a += f.cam.view[v][i * 4 + 1] * f.cam.proj[1 * 4 + j];
				a += f.cam.view[v][i * 4 + 2] * f.cam.proj[2 * 4 + j];
				a += f.cam.view[v][i * 4 + 3] * f.cam.proj[3 * 4 + j];
				vp[v].m[i * 4 + j] = a;
			}
	std::vector<pm::Instance> lists[2];
	bool animated = false;
	for(const pm::Instance& in : m_pathInst)
	{
		const float px = in.world.m[12], py = in.world.m[13], pz = in.world.m[14];
		int best = -1;
		float bestD = 1.25f;
		for(uint32_t v = 0; v < nViews; ++v)
		{
			const float* m = vp[v].m;
			const float cw = px * m[3] + py * m[7] + pz * m[11] + m[15];
			if(!(cw > 1e-6f))
				continue;
			const float cx = (px * m[0] + py * m[4] + pz * m[8] + m[12]) / cw;
			const float cy = (px * m[1] + py * m[5] + pz * m[9] + m[13]) / cw;
			const float d = std::max(std::fabs(cx), std::fabs(cy));
			if(d <= bestD)
			{
				bestD = d;
				best = (int)v;
			}
		}
		if(best < 0)
		{
			m_pathC.unplaced++;
			continue;
		}
		lists[best].push_back(in);
		const uint8_t a = (uint8_t)in.asset;
		if(a >= (uint8_t)pm::Asset::SelectedAniOneTurn && a <= (uint8_t)pm::Asset::SelectedAniAttack)
			animated = true;
	}
	D3D11_VIEWPORT vpt = {0, 0, (float)w, (float)h, 0, 1};
	ctx->OMSetRenderTargets(1, &rtv, dsv);
	ctx->RSSetViewports(1, &vpt);
	bool drew = false;
	for(uint32_t v = 0; v < nViews; ++v)
	{
		if(lists[v].empty())
			continue;
		std::vector<pm::DrawItem> items;
		c5r::Status st = pm::buildDraws(*m_pathM, lists[v], (float)m_pathClock, items);
		float cb1[32];
		pm::Mat4 cw;
		if(v == 0)
			memcpy(cw.m, f.cam.camWorld, sizeof(cw.m));
		else
			cw = PathCameraWorld(f.cam.view[v]);
		pm::frameConstants(cw, vp[v], cb1);
		if(st.ok())
			st = m_pathR->draw(ctx, items, cb1);
		if(!st.ok())
		{
			pathFail(m_pathC.drawErrors, "draw", st, f.frameId);
			m_pathErrRow++;   // ticket 5729
			return false;
		}
		m_pathErrRow = 0;
		m_pathC.draws += (int64_t)items.size();
		drew = true;
	}
	if(drew)
		m_pathC.drawnFrames++;
	// the destination ring turns: the next frame is drawn also when the camera holds still (ticket 5553, row S1: by value)
	return animated;
}

void IceFatalStep(Scene& s, void (*fatal)(int code, const char* why), bool& done)
{
	std::string why;
	if(done || !s.iceFailed(why))
		return;
	done = true;
	if(fatal)
	{
		RNote("ice: the 64-bit path cannot go on: %s; the server ends (exit code %d)", why.c_str(), kIceFatalExitCode);
		fatal(kIceFatalExitCode, why.c_str());
	}
	else
		RNote("ice: %s; no fatal hook (HostConfig::fatal): the server draws on without the ice", why.c_str());
}

// ---- epic 0454, ticket 4938: the extras module (extras/srv_extras.h) ----
namespace {
void ExtrasLog(void*, const char* line) { RNote("%s", line); }
}  // namespace

void Scene::configureExtras(const Vp64Opt::Options& o, bool fogConfigured)
{
	m_extrasConfigured = true;
	// mc-red 2026-11-22: only the extras this module draws count (srvextras::SceneExtrasWanted). The loop over every
	// [Extras] row it replaced also counted the unit extras and FixRoadLayout, which other modules own: once FixAirBases
	// defaulted to 1 (D235) every scene made the module for nothing and a program without server/src/extras/ was LOUD.
	if(!srvextras::SceneExtrasWanted(o))
	{
		m_extras.reset();   // no extra of this module in effect: no module, no extras code runs
		return;
	}
	m_extras = srvextras::MakeSceneExtras();
	if(!m_extras)
	{
		RNote("LOUD: extras: an [Extras] option is in effect but this program does not link server/src/extras/: no extra is drawn");
		return;
	}
	m_extras->setLog(&ExtrasLog, nullptr);
	m_extras->configure(o, fogConfigured);
	if(!m_extras->anyOn())
	{
		m_extras.reset();   // each extra that cannot run said why (its configure line)
		return;
	}
	if(m_dev)
		m_extras->initDevice(m_dev);
}

// Ticket 5670 (D426 step 5; research/06-tooling-and-workflows/live-options.md 5.4, 5.5): a live revision of the options. The
// fight options and the unit extras go to the unit scene; the scene's extras are configured again; the model module is
// configured again; a change of what the terrain draws from (the roads, the farm fields, the bake radius) takes the path of
// a lost device without a new device: the road and farm producers that changed are dropped (init makes them again from
// next, and the kept field's re-apply gives them the world and the table, as at a load), every device object of the scene
// is released and made again on the same device and the kept field is re-applied, so the residency bakes every tile again
// with the new inputs. Render thread, between frames.
c5r::Status Scene::applyLiveOptions(ID3D11Device* dev, ID3D11DeviceContext* ctx, const SceneOptions& next, const Vp64Opt::Options& o,
                                    bool unitsAreOurs, const SceneLiveChange& ch, std::string& done)
{
	auto add = [&done](const char* what) {
		if(!done.empty())
			done += "; ";
		done += what;
	};
	if(ch.units)   // ticket 5730, before the units' other options: a switch on takes them with it
	{
		setUnitsLive(next.units != 0, next, o);
		add(next.units != 0 ? "ServerUnits switched on" : "ServerUnits switched off");
	}
	if(ch.combat)   // ticket 5731, after the units: the fights follow them
	{
		setCombatLive(next.unitsOpt.triggerSection);
		add(next.unitsOpt.triggerSection.empty() ? "the fights to the game" : "the fights to the server");
	}
	if(m_units && (ch.fight || ch.unitExtras))
	{
		joinUnitsJob(false);   // R3: no forked begin of the units runs while their options change
		m_units->liveOptions(next.unitsOpt, o, unitsAreOurs, ch.fight, ch.unitExtras);
		m_opt.unitsOpt.quickCombat = next.unitsOpt.quickCombat;
		m_opt.unitsOpt.airAnimMax = next.unitsOpt.airAnimMax;
		m_opt.unitsOpt.hitlessCityStrike = next.unitsOpt.hitlessCityStrike;
		if(ch.fight)
			add("the fight options from the next fight");
		if(ch.unitExtras)
			add("the unit extras made again, every unit placed again");
	}
	else if(ch.fight || ch.unitExtras)
		add("no unit scene (render_units=0): the fight options and unit extras act on nothing");
	if(ch.sceneExtras)
	{
		configureExtras(o, m_opt.fow != 0);   // made, configured or dropped as at a start with o
		add(m_extras ? "the scene's extras configured again" : "the scene's extras dropped (none in effect)");
	}
	if(ch.models)
	{
		std::string why;
		if(!configureModels(next.models, why, true))
			RNote("LOUD: options: live: the model module could not be configured again: %s (ticket 5670)", why.c_str());
		add("the model module configured live (cities, landmarks, wonder placement, model store)");
	}
	if(ch.arc || ch.path)
		overlaysLive(dev, next, ch, done);   // ticket 5729
	if(ch.grid)   // ticket 5701: from the next frame; switched on, the grid is warmed here, before that frame
	{
		m_opt.factor2Grid = next.factor2Grid;
		if(m_opt.factor2Grid && !ch.terrain)   // a terrain re-init below warms it after its field
		{
			raJoinAll();   // nothing recorded ahead holds the terrain renderer while the warm-up draws with it
			warmFactor2Grid(ctx, "a live switch on");
		}
		add(next.factor2Grid ? "the terrain's factor-2 grid on" : "the terrain's factor-2 grid off (the tessellated draw)");
	}
	m_dirty = true;
	if(!ch.terrain)
		return c5r::Status::Ok();
	if(ch.roads && m_roads)
	{
		m_roads.reset();   // made again by init with RoadLayoutChoiceSlot() as the re-parse left it
		if(CutOverlaySlot().roadsActive())
			CutOverlaySlot().setRoads(nullptr, nullptr);
		m_roadsCutSeen = 0;
		add("the road producer made again");
	}
	if(ch.farm && m_farm)
	{
		m_farm.reset();   // made again by init; its pillage rule is read again (FarmFieldsProducer::pillageAtOnce)
		if(CutOverlaySlot().active())
			CutOverlaySlot().set(nullptr);
		m_farmCutSeen = 0;
		add("the farm producer made again");
	}
	if(ch.frameJobs && m_jobs)
	{
		joinUnitsJob(false);   // R3: nothing forked outlives its pool
		raJoinAll();
		m_jobs.reset();        // stopped and joined; init makes it again with next.frameJobs workers
		add("the frame-jobs pool made again");
	}
	const int64_t q0 = Qpc();
	// ticket 5670: the model renderer stays as it is on the same device. Made again, its identity set came back with the
	// landmarks only (cities 0) and the cities' readiness stayed lost until the 30 s bound ended the game (SLOT of
	// 2026-12-17 18:08, RoadLayout live on c5h-551-b); the models draw into the scene's targets per frame, nothing of
	// theirs hangs on the terrain's device objects
	m_liveSameDevice = true;
	releaseDevice();
	const c5r::Status st = init(dev, ctx, next);
	m_liveSameDevice = false;
	char line[160];
	_snprintf_s(line, sizeof(line), _TRUNCATE, "the terrain's device objects made again and the kept field re-applied in %.0f ms%s",
	            QpcToMs(Qpc() - q0), st.ok() ? "" : " (FAILED)");
	add(line);
	return st;
}

void Scene::extrasDraw(ID3D11DeviceContext* ctx, ID3D11RenderTargetView* rtv, ID3D11DepthStencilView* dsv, uint32_t w, uint32_t h,
                       const SceneFrame& f, const FowView& fog)
{
	raMay(m_ownExtras, "Scene::extrasDraw");   // ticket 5554 (W5): M's job owns the extras
	if(!m_extras)
		return;
	srvextras::ExtrasFrame ef;
	ef.rtv = rtv;
	ef.dsv = dsv;
	ef.width = w;
	ef.height = h;
	for(int i = 0; i < 4; ++i)   // view 0 x projection (row vectors), as arcDraw
		for(int j = 0; j < 4; ++j)
		{
			float a = f.cam.view[0][i * 4 + 0] * f.cam.proj[0 * 4 + j];
			a += f.cam.view[0][i * 4 + 1] * f.cam.proj[1 * 4 + j];
			a += f.cam.view[0][i * 4 + 2] * f.cam.proj[2 * 4 + j];
			a += f.cam.view[0][i * 4 + 3] * f.cam.proj[3 * 4 + j];
			ef.viewProj[i * 4 + j] = a;
		}
	ef.grid = m_haveGrid ? &m_grid : nullptr;
	// ticket 5553 (W2, row M6): the fog view as a value
	if(fog.state == FowScene::kActive && fog.states && fog.stateCount == (size_t)fog.width * (size_t)fog.height)
	{
		ef.fowStates = fog.states;
		ef.fowW = fog.width;
		ef.fowH = fog.height;
		ef.fowGeneration = fog.generation;
	}
	ef.frameId = f.frameId;
	m_extras->draw(ctx, ef);
}

}  // namespace srvrender

// epic 0454, ticket 4938: the extras module's factory (extras/srv_extras.h), the pattern of the model module's below
namespace srvextras {
namespace {
SceneExtrasFactory g_extrasFactory = nullptr;
}
void RegisterSceneExtrasFactory(SceneExtrasFactory f) { g_extrasFactory = f; }
std::unique_ptr<SceneExtras> MakeSceneExtras() { return g_extrasFactory ? g_extrasFactory() : std::unique_ptr<SceneExtras>(); }
// mc-red 2026-11-22: the ids Extras::configure (srv_extras.cpp) reads; a new scene extra is added here too
bool SceneExtrasWanted(const Vp64Opt::Options& o)
{
	static const Vp64Opt::Id kIds[] = {Vp64Opt::kVisibleAreaOutline};
	for(Vp64Opt::Id id : kIds)
		if(Vp64Opt::Extra(o, id).on)
			return true;
	return false;
}
// ticket 4934: FixRoadLayout's producer, the same way
namespace {
SceneRoadsFactory g_roadsFactory = nullptr;
}
void RegisterSceneRoadsFactory(SceneRoadsFactory f) { g_roadsFactory = f; }
std::unique_ptr<SceneRoads> MakeSceneRoads() { return g_roadsFactory ? g_roadsFactory() : std::unique_ptr<SceneRoads>(); }
}  // namespace srvextras

// epic 0375, issue 4454: the unit scene's factory (srv_units_scene.h). Here, in a render unit every program links, so
// that a program without server/src/units/ links too and says so (MakeSceneUnits null) instead of failing to link.
namespace srvunits {
namespace {
SceneUnitsFactory g_unitsFactory = nullptr;
}
void RegisterSceneUnitsFactory(SceneUnitsFactory f) { g_unitsFactory = f; }
bool SceneUnitsAvailable() { return g_unitsFactory != nullptr; }
std::unique_ptr<SceneUnits> MakeSceneUnits(const UnitsOptions& o)
{
	return g_unitsFactory ? g_unitsFactory(o) : std::unique_ptr<SceneUnits>();
}
// epic 0040, issue 4753: the mode word's writer (srv_units_mode.h), the same pattern
namespace {
ModeWriterFactory g_modeFactory = nullptr;
}
void RegisterModeWriterFactory(ModeWriterFactory f) { g_modeFactory = f; }
std::unique_ptr<ModeWriter> MakeModeWriter() { return g_modeFactory ? g_modeFactory() : std::unique_ptr<ModeWriter>(); }
}  // namespace srvunits

// epic 0561, ticket 4875: the model module's factory (landmarks/srv_models_scene.h), the same pattern
namespace srvmodels {
namespace {
ModelsSceneFactory g_modelsFactory = nullptr;
}
void RegisterModelsSceneFactory(ModelsSceneFactory f) { g_modelsFactory = f; }
std::unique_ptr<ModelsScene> MakeModelsScene() { return g_modelsFactory ? g_modelsFactory() : std::unique_ptr<ModelsScene>(); }
}  // namespace srvmodels
