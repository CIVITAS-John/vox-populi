// srv_wonder_shadow.h - the moved wonder's shadow under [Extras] WonderPlacement (ticket 5529, route S of
// research/05-graphics-composition/wonder-placement.md 7.9.3; the design and its measured premises: 7.10). Written
// 2026-12-12 for this repository (GPL-3.0-or-later).
//
// The EXE draws a wonder's ground shadow itself: its material-3 mask draws (VS 0a3f2230 / PS e12e9eaf) into ShadowRaw, which
// the compositor keeps and the shadow tap carries to the server's terrain (t3) and water (t13). When the placer (5512) moves
// the wonder's body, its shadow stays at the stock spot. This module turns the tapped map into the map with the wonder at the
// moved spot, for every moved wonder the session has seen (ShadowJobs), in the server's frame and with the ShadowMatrix0 of
// the very slot the terrain binds:
//   quality 3 / 2 (ShadowBlur, R16_UNORM): copy the map; clear a ShadowRaw-sized float target, draw the jobs' masks at their
//     STOCK rows with the EXE's own mask programs (found by SHA-256 in the install's .shader section at run time, D83),
//     resample with the EXE's ShadowShader programs onto the copy with blend REV_SUBTRACT (the UNORM target clamps at 0);
//     clear, draw the masks at their MOVED rows, resample ONE / ONE (clamps at 1). Exact wherever the tapped texel was below
//     1 (7.10.2 point 2 names the holes where it was not).
//   quality 1 (ShadowRaw itself, R16G16B16A16_FLOAT, the terrain reads saturate(r)): the stock masks into the float target,
//     then the module's own combine pass (HLSL of this file, compiled at run time) writes onto the copy
//     rgb = 1 - (1 - tap) / (1 - stock) where stock < kQ1Full, else saturate(tap.a - stock.a), and a = max(0, tap.a -
//     stock.a) (the masks' colour is an over-blend toward 1, their alpha a sum: 7.10.2 point 4); then the moved masks drawn
//     straight onto the copy with the EXE's mask blend.
//   quality 0: nothing.
// The mask state (7.10.1, W01 draw 89): no depth, cull front with FrontCounterClockwise, viewport = the raw size, sampler 0
// MIN_MAG_MIP_LINEAR / WRAP, blend colour SRC_ALPHA / INV_SRC_ALPHA and alpha ONE / ONE; VS cb0 rows 0-3 the instance's
// rows, VS cb1 rows 0-3 ShadowMatrix0, PS cb1 row 20.x the water height. One draw per job and wrap copy k in {-1, 0, 1}
// (k = 0 alone when the map does not wrap), the rows' x moved by k x the period.
// With the extra off no job is ever made, apply() is never asked to act, and the frame's map is the tap's (or the units'
// merge), bit for bit.
#pragma once
#include "srv_render_common.h"   // windows.h with NOMINMAX first
#include <d3d11.h>
#include <stdint.h>
#include <functional>
#include <string>
#include <vector>

namespace srvwonders {

const float kWaterZ = 10.116731f;   // the mask PS's cb1[20].x (the water height; wonder-placement.md 7.10.1)
const float kQ1Full = 0.999f;       // quality 1: a stock over-blend at or above this carries nothing of the other casters
const float kJobRadius = 192.0f;    // world units round a job's origin that its mask may cover (three plots; culling only)
const int kJobAbsentTaps = 3;       // ticket 5547: taps in a row that must lack a part on screen before its job goes
const float kJobOnScreen = 0.98f;   // ticket 5547: "on screen": the origin's clip x, y within this share of the view

// SHA-256 of the EXE's material-3 mask programs (pass 1 of BuildingShader_CODE; shell_model_scene.h kVPModelPrograms[8], [7])
extern const char* const kMaskVsSha;
extern const char* const kMaskPsSha;

// One moved wonder part: the EXE's rows (VS cb0 rows 0-3, row 3 the origin) and the placer's.
struct ShadowJob
{
	uint32_t file = 0, part = 0;
	float stock[16] = {};
	float moved[16] = {};
	float waterZ = kWaterZ;
	int32_t cityX = -1, cityY = -1;   // the city's plot (prune)
	uint32_t bit = ~0u;               // ticket 5547: its class's mode bit (endTap)
	bool held = true;                 // ticket 5547: the tap being read holds the part (beginTap, add, see)
	int absent = 0;                   // ticket 5547: the taps in a row that lacked it while it was on screen
};

// Ticket 5547: what endTap needs of the tap that was read
struct JobTap
{
	bool evidence = false;       // the tap is whole: not cut, no family draw passed without a record (srvmodels::KeepTap)
	uint32_t tappedBits = 0;     // the classes the compositor tapped in it
	bool haveVp = false;
	float vp[16] = {};           // its scene camera (rows 0-3, world row vector x vp = clip)
	float period = 0;            // the map's wrap period in world units (0 none)
};

// The session's jobs (pure). add() keeps one job per (file, part, stock origin to 1/16 unit): the same wonder seen again in a
// later tap (or a tap put back for pairing) adds nothing. clear() at a load; prune() drops the jobs whose city is not in
// `cities` (x, y pairs): a razed city's wonders go with it.
// Ticket 5547: a part that the game has taken away while its city stands (a half-built wonder whose production was changed,
// that a rival finished first, or that is finished now and so another part) goes by evidence, as the model store's entries
// do (srv_models_scene.h, R3): beginTap(), then add() or see() for every part the tap holds, then endTap(), which drops a
// job once kJobAbsentTaps whole taps in a row lacked its part with its stock origin on screen. A tap that shows nothing of
// the spot (off screen, cut, the class not tapped) neither counts nor clears: what is only out of sight keeps its shadow.
// The part that takes a place is added by the first tap that shows it, before the old one's job goes.
class ShadowJobs
{
public:
	bool add(const ShadowJob& j);
	void beginTap();
	void see(uint32_t file, uint32_t part, const float stock[16]);   // held by the tap, no new job (the EXE drew it)
	size_t endTap(const JobTap& t);                                  // the number of jobs dropped
	void clear();
	size_t prune(const std::vector<std::pair<int32_t, int32_t>>& cities);
	const std::vector<ShadowJob>& jobs() const { return m_jobs; }
	bool empty() const { return m_jobs.empty(); }
	size_t size() const { return m_jobs.size(); }

private:
	ShadowJob* find(uint32_t file, uint32_t part, const float stock[16]);
	std::vector<ShadowJob> m_jobs;
};

// Ticket 5547: whether the world point lies on the screen of the view-projection vp (kJobOnScreen), in any wrap copy of it.
bool PointOnScreen(float x, float y, float z, const float vp[16], float period);

// Whether a job's mask can reach the shadow map of ShadowMatrix0 sm0 (row-major, world row vector x sm0 = clip), at its stock
// or its moved origin, with the wrap copies of `period` (0: no wrap): the origin's clip x, y within 1 + kJobRadius x the
// matrix's largest x / y scale (an orthographic light; a w <= 0 counts as reachable).
bool JobReachesMap(const ShadowJob& j, const float sm0[16], float period);

// The per-frame decision (pure): true when apply() is to act. why names a refusal in a few words.
bool WonderShadowWanted(size_t reachingJobs, uint32_t quality, bool haveSrv, uint32_t rawW, uint32_t rawH, const char** why);

// The cb0 rows of job j for wrap copy k (rows' row 3 x + k period).
void JobRows(const float rows[16], int k, float period, float out[16]);

// A part as the mask draw binds it (the model renderer's buffers; c5r::landmarks::ModelRenderer::partGpu).
struct MaskMesh
{
	ID3D11Buffer* vb = nullptr;
	ID3D11Buffer* ib = nullptr;
	DXGI_FORMAT indexFormat = DXGI_FORMAT_R16_UINT;
	UINT stride = 20, indexCount = 0, firstIndex = 0;
	INT baseVertex = 0;
	ID3D11ShaderResourceView* t0 = nullptr;
};
typedef std::function<bool(uint32_t file, uint32_t part, MaskMesh& out)> MeshFn;

class WonderShadow
{
public:
	~WonderShadow() { release(); }
	// The programs from the install EXE (read-only), the states, the combine pass. false + why: the step stays off.
	bool init(ID3D11Device* dev, const std::wstring& exePath, std::string& why);
	// Tests: the same with the four programs' bytecode handed in (null: not found).
	bool initWith(ID3D11Device* dev, const void* maskVs, size_t maskVsBytes, const void* maskPs, size_t maskPsBytes,
	              const void* resVs, size_t resVsBytes, const void* resPs, size_t resPsBytes, std::string& why);
	bool ready() const { return m_maskVs != nullptr; }
	// The merged map for this frame, or null (why says it; the input stays bound): in = the map the terrain would bind
	// (the tap's, or the units' merge), quality its quality, rawW x rawH the EXE's ShadowRaw size, sm0 the slot's
	// ShadowMatrix0, period the map's wrap period in world units (0 none), jobs the session's, mesh the parts' source.
	ID3D11ShaderResourceView* apply(ID3D11DeviceContext* ctx, ID3D11ShaderResourceView* in, uint32_t quality, uint32_t rawW,
	                                uint32_t rawH, const float sm0[16], float period, const std::vector<ShadowJob>& jobs,
	                                const MeshFn& mesh, std::string& why);
	// The merged map apply() made last (null before the first).
	ID3D11ShaderResourceView* mergedSrv() const { return m_outSrv; }
	// The record-ahead prediction of apply() for an input it would act on (jobs reaching, quality 1-3, a raw size): true and
	// *out = the map apply() will hand (null: it refuses the input's description); false = not predictable (apply() makes its
	// targets, so a new map, in that call).
	bool predict(ID3D11ShaderResourceView* in, uint32_t quality, uint32_t rawW, uint32_t rawH, ID3D11ShaderResourceView** out) const;
	// The parts: the jobs' masks at their stock (or moved) rows into rtv (w x h) with the mask state; false when a job's part
	// could not be had (the others are drawn). The resample of a raw target into rtv: mode 0 blend off, 1 ONE / ONE add,
	// 2 ONE / ONE reverse subtract (dest - src). Tests use them to make the maps they compare.
	bool drawMasks(ID3D11DeviceContext* ctx, ID3D11RenderTargetView* rtv, uint32_t w, uint32_t h, const float sm0[16], float period,
	               const std::vector<ShadowJob>& jobs, bool stock, const MeshFn& mesh);
	void resample(ID3D11DeviceContext* ctx, ID3D11ShaderResourceView* rawSrv, uint32_t rawW, uint32_t rawH, ID3D11RenderTargetView* rtv,
	              uint32_t outW, uint32_t outH, int mode);
	void release();

	// counters (render thread)
	uint64_t applied = 0, appliedQ1 = 0, refused = 0, targetsMade = 0, jobsDrawn = 0, partsMissing = 0;
	double lastCpuMs = 0, maxCpuMs = 0;

private:
	bool makeStatic(std::string& why);
	bool makeTargets(const D3D11_TEXTURE2D_DESC& in, uint32_t rawW, uint32_t rawH, std::string& why);
	void releaseTargets();
	void combineQ1(ID3D11DeviceContext* ctx, ID3D11ShaderResourceView* in, uint32_t w, uint32_t h);

	ID3D11Device* m_dev = nullptr;
	// the EXE's programs
	ID3D11VertexShader* m_maskVs = nullptr;
	ID3D11PixelShader* m_maskPs = nullptr;
	ID3D11InputLayout* m_maskIl = nullptr;
	ID3D11VertexShader* m_resVs = nullptr;
	ID3D11PixelShader* m_resPs = nullptr;
	ID3D11InputLayout* m_resIl = nullptr;
	// the module's own combine pass (quality 1)
	ID3D11VertexShader* m_cmbVs = nullptr;
	ID3D11PixelShader* m_cmbPs = nullptr;
	// buffers and states
	ID3D11Buffer *m_quadVb = nullptr, *m_quadIb = nullptr, *m_resCb = nullptr;
	ID3D11Buffer *m_cb0 = nullptr, *m_cb1 = nullptr;
	ID3D11SamplerState* m_samp = nullptr;
	ID3D11BlendState *m_maskBlend = nullptr, *m_add = nullptr, *m_sub = nullptr, *m_off = nullptr;
	ID3D11RasterizerState *m_maskRs = nullptr, *m_quadRs = nullptr;
	ID3D11DepthStencilState* m_ds = nullptr;
	float m_resVals[4] = {0, 0, 0, 0};
	// the raw target and the merged map (the input's description)
	ID3D11Texture2D* m_raw = nullptr;
	ID3D11RenderTargetView* m_rawRtv = nullptr;
	ID3D11ShaderResourceView* m_rawSrv = nullptr;
	uint32_t m_rawW = 0, m_rawH = 0;
	ID3D11Texture2D* m_out = nullptr;
	ID3D11RenderTargetView* m_outRtv = nullptr;
	ID3D11ShaderResourceView* m_outSrv = nullptr;
	D3D11_TEXTURE2D_DESC m_outDesc = {};
};

}  // namespace srvwonders
