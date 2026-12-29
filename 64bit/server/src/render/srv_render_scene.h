// srv_render_scene.h - the terrain scene of the renderer inside server.exe (epic 3300, issue 3301).
//
// Origin (COMMON 13, D22): the terrain scene of shell/server/shell_server.cpp (--scene terrain: TerrainState, TapPoll,
// WriteTapAck, ApplyField, WantTilePlots, the camera part of TerrainFrame, the draw, TerrainSecond and the totals line)
// at this repository's commit b4f7748 (file last changed in ff223fd); that file is unchanged (team 3400 owns it). The bake
// tap moved behind srvrender::TileCacheSource (srv_exe_cache_tap.*). Differences: the scene draws into the targets a
// vpframe::FrameSink hands it (the sink owns colour and depth), there is no rate cap, no --tap-file / --save-tap and no
// overlay grid (test-only options of shell_server.exe).
//
// Inputs: the version-3 section (camera block, tap block, bake-tap block), mapped by the scene itself so that both sinks
// (v3 and ring) see the same inputs. All calls on the render thread. No DLL access.
#pragma once
#include "srv_render_common.h"
#include "srv_exe_box.h"       // ticket 5109: the EXE's modal boxes (LoadWaitClock leaves them out)
#include "srv_exe_cache_tap.h"
#include "srv_residency_source.h"
#include "srv_water_scene.h"   // epic 3600, issue 3607
#include "srv_overlay_tap.h"   // epic 0167, issue 3704
#include "srv_fow_scene.h"     // epic 0168, issue 3954
#include "srv_shadow_tap.h"    // epic 0169, issue 4308
#include "srv_ice_tap.h"       // epic 0169, issue 4308
#include "srv_unit_shadow.h"   // epic 0042, ticket 4785
#include "srv_frame_jobs.h"    // ticket 0711 (J1): the frame-jobs pool
#include "srv_live_worker.h"   // ticket 5801: what a live switch reads, off the render thread
#include "srv_models_poll_job.h"   // ticket 5708: the model module's poll as a frame job
#include "units/srv_units_scene.h"   // epic 0375, issue 4454
#include "units/srv_units_mode.h"    // epic 0040, issue 4753
#include "forest/srv_forest_scene.h"   // epic 0431, ticket 4554 (abstract SceneForest; the units in server/src/forest/)
#include "srv_farmfields.h"   // epic 0528, ticket 4852: the server's own farm fields
#include "srv_liveterrain.h"   // epic 0465, ticket 4907: live terrain (Scene::liveTerrainStep)
#include "landmarks/srv_models_scene.h"   // epic 0561, ticket 4875 (abstract ModelsScene; the units in landmarks/, cities/)
#include "landmarks/srv_wonder_place.h"   // ticket 5512 (the World and the inline geometry only)
#include "landmarks/srv_wonder_ground.h"  // ticket 5885 (the decal stage, header only)
#include "landmarks/srv_wonder_cut.h"     // ticket 5887 (the tree clearing, header only)
#include "extras/srv_extras.h"   // epic 0454, ticket 4938 (abstract SceneExtras; the units in server/src/extras/)
#include "c5r/arc/arc.h"   // ticket 0199 part 2
#include "c5r/pathmodels/pathmodels.h"   // ticket 0300 part 2
#include "c5r/ice/ice.h"
#include "c5r/terrain/terrain.h"
#include "c5r/heightfield/heightfield.h"
#include <memory>
#include <functional>   // ticket 5670: ApplyRenderLiveOptions
#include <string>

namespace srvrender {

// ---- The overlay (epic 0167, issue 3704; research/05-graphics-composition/overlay-system.md 4, 5 and 10) ----------------
// Every loop iteration the scene asks its OverlaySource for the newest pair (the EXE's Terrain Overlay target copied at
// Present N-1 and the OverlayProj array of that frame: decision 2 (i)); a new generation asks for a redraw. The draw binds
// the pair as terrain t1 and water t9 with each wrap copy's matrix (OverlayCopiesFromFrame). A source in State::Failed
// (the tap could not install: VPOVL_FAILED, or a section the reader refuses) is LOUD once and reported through
// overlayFailed(); the host then takes the fatal route of MC #701 / #713 (OverlayFatalStep, HostConfig::fatal). Any other
// state draws the transparent default (today's picture, bit-equal), the state logged once per change. render_overlay=0:
// no source at all.

// Where the pairs come from: the tap's reader in server.exe (MakeTapOverlaySource), a fake in the tests.
struct OverlaySource
{
	virtual ~OverlaySource() {}
	virtual bool acquire(OverlayFrame& out) = 0;          // as OverlayTapReader::acquire (out.srv owned by the source)
	virtual OverlayTapReader::State state() const = 0;
	virtual uint32_t failReason() const = 0;               // VPShellOverlayFail when state() == Failed
	virtual std::string why() const = 0;                   // the reader's lastWhy()
	virtual int64_t staleCount() const { return 0; }
	virtual int64_t staleLongestPresents() const { return 0; }
	virtual int64_t refusedCount() const { return 0; }
};
std::unique_ptr<OverlaySource> MakeTapOverlaySource(VPShellHeader* hdr, ID3D11Device* dev);
const char* OverlayStateName(OverlayTapReader::State s);
const char* OverlayFailName(uint32_t reason);

// The OverlayProj of each wrap copy k = -1, 0, +1 (proj[k + 1], c5r::terrain::Overlay's convention) from one pair:
// copy 0 = view 0; a view v > 0 whose matrix equals view 0's but for an x translation of k * wrapPeriod world units
// (within 0.5; the EXE's wrap views: wrapPeriod = 0xD90FE4 = 64 W - 1) -> copy k, taken as the EXE wrote it; a copy that
// no EXE view shows (the EXE does not draw it) takes view 0's matrix moved by k * wrapPeriod, marked derived; a view that
// fits no copy is counted in unmatchedViews. wrapPeriod not finite or <= 0 (no wrap): every copy is view 0's.
// False (why): numViews 0 or above VPSHELL_OVERLAY_MAX_VIEWS, a matrix not finite, view 0's x or y scale 0.
struct OverlayCopies
{
	float proj[3][16] = {};
	bool fromExe[3] = {false, true, false};
	uint32_t unmatchedViews = 0;
};
bool OverlayCopiesFromFrame(const OverlayFrame& f, float wrapPeriod, OverlayCopies& out, std::string& why);

// Ticket 0793 (research/05-graphics-composition/overlay-history.md): render_fow_overlay_history = 1 (default: every
// received overlay is written into the overlay's whole-map history, and a camera-window frame's leading edge is drawn
// from it where it holds the ground) | 0 (the picture before 0793: the edge transparent for a frame). The render_config
// key, parsed (srv_render_options.cpp) by ParseHostConfig and written into a bundle's render_config by the recorder
// (srv_render_host.cpp, as 0674's render_fow_mask_window), so an offline replay draws what was recorded; the environment
// variable C5_RENDER_FOW_OVERLAY_HISTORY ("0" / "1") overrides it at Scene::init (tests, A/B runs).
bool ParseRenderFowOverlayHistory(const std::string& value, std::string& why);
bool RenderFowOverlayHistoryOption();
const char* RenderFowOverlayHistoryName(bool on);   // "1" | "0"
// The overlay the water scene `w` binds at its next draw() (srv_water_scene.cpp): t9 = srv (null: the module's own
// transparent input) and WaterFrame.OverlayProj per view = proj[1] (the camera's view), proj[0] / proj[2] (the views at
// -width / +width). A free function because srv_water_scene.h is not 3704's; it moves into WaterScene when that header
// is next changed (3607's pattern for render_water's mode).
void WaterSceneOverlay(const WaterScene* w, ID3D11ShaderResourceView* srv, const float (*proj)[16]);

// MC #701 (a) / #713: one step of the fatal route, run by the host after every Scene::poll(). When the scene's overlay
// source is Failed (an install failure at game start) and `done` is false: done = true, a note (the LOUD line is the scene's, once), then fatal(5, text)
// (HostConfig::fatal; server.exe: SrvRemote::ReportAndExit, which does not return). Never for any other state: a stale or
// missed copy during play keeps the source Active (D132 R6). fatal null: LOUD only, the scene draws on without the overlay.
const int kOverlayFatalExitCode = 5;   // server.exe's exit code on this route (2 = an exception, 3 = the engine is gone)
class Scene;
void OverlayFatalStep(Scene& s, void (*fatal)(int code, const char* why), bool& done);

// ---- The models' shadow and the polar ice (epic 0169, issue 4308; terrain-surface.md 11.10, polar-ice.md 10) -------------
// Shadow: every loop iteration the scene asks its ShadowSource (the shadow tap's reader, ShadowTapReader, made once the
// EXE's pid is known) for the newest triple (the EXE's ShadowBlur copy, ShadowMatrix0 per view and the strength of one
// frame: never mixed) and binds it in the draw as the terrain's Options::shadow (t3, Arg6, ShadowMatrix0 per wrap copy by
// ShadowCopiesFromFrame) and the water's t13 / WaterFrame 0x220 / ShadowMatrix0 per view (WaterSceneShadow). Quality 0
// (srv null): the modules' no-shadow path with strength 0. render_shadow=0: no source (the picture before 4308).
// Ice: the scene owns an IceSource (IceTapReader) and a c5r::ice::Renderer; a new generation is setMesh'd (a mesh the
// module refuses is LOUD and counted, the last good mesh stays); each frame the ice is drawn after the ocean water and the
// rivers and before the coast waves and the cloud planes (stock's order, polar-ice.md 2; WaterSceneAfterOcean), depth
// write on, with the terrain's camera, OverlayProj, the fog's FOWAnim / mask / cloud base (or the terrain's fog-off
// constants when the terrain draws without the fog) and the terrain's fog ramp and Generic TerrainFOW LUT. Not into the
// reflection (decision 3: the server's reflection target is transparent black; a named difference). render_ice=0: none.
// Failures (D118, D125, D132): a source in State::Failed (installFailure(), lastWhy()), the ice module that cannot start,
// or no tap section within shadowWaitMs / iceWaitMs after the first field with a valid camera grid (time without load
// progress only, ticket 0958: LoadWaitClock) -> LOUD once,
// shadowFailed() / iceFailed(), and the host's ShadowFatalStep / IceFatalStep: HostConfig::fatal once. The tap OFF (the
// composite's shadow_tap=0 / ice_tap=0, test switches) is LOUD once and draws none. In play: a refused triple or mesh is
// LOUD (the readers' own lines; the scene counts), the last good input stays, never fatal.
struct ShadowSource
{
	virtual ~ShadowSource() {}
	virtual bool acquire(ShadowFrame& out) = 0;            // as ShadowTapReader::acquire (out.srv owned by the source)
	virtual ShadowTapReader::State state() const = 0;
	virtual uint32_t failReason() const = 0;
	virtual std::string why() const = 0;                   // the reader's lastWhy()
	virtual int64_t refusedCount() const { return 0; }
	virtual int64_t staleCount() const { return 0; }
};
std::unique_ptr<ShadowSource> MakeTapShadowSource(uint32_t exePid, VPShellHeader* hdr, ID3D11Device* dev);
const char* ShadowStateName(ShadowTapReader::State s);
// The ShadowMatrix0 of each wrap copy k = -1, 0, +1 (matrix[k + 1], c5r::terrain::Shadow's convention) from one triple:
// copy 0 = view 0; a view v > 0 equal to view 0 but for row 3 moved by k * wrapPeriod times row 0 (terrain-surface.md 11
// S3: within 1e-5 of the matrix's largest element) -> copy k, as the EXE wrote it; a copy no EXE view shows takes view 0's
// matrix moved, marked derived; a view that fits no copy is counted. wrapPeriod not finite or <= 0: every copy is view 0's.
// False (why): numViews 0 or above VPSHELL_SHADOW_MAX_VIEWS, a matrix not finite.
struct ShadowCopies
{
	float matrix[3][16] = {};
	bool fromExe[3] = {false, true, false};
	uint32_t unmatchedViews = 0;
};
bool ShadowCopiesFromFrame(const ShadowFrame& f, float wrapPeriod, ShadowCopies& out, std::string& why);
// The shadow the water scene `w` binds at its next draw() (srv_water_scene.cpp): t13 = srv (null: the module's own zero),
// WaterFrame 0x220 = strength, ShadowMatrix0 per view = m[1] (the camera's view), m[0] / m[2] (the views at -width /
// +width). m null: nothing set (the module's defaults: the picture before 4308).
void WaterSceneShadow(const WaterScene* w, ID3D11ShaderResourceView* srv, float strength, const float (*m)[16]);
// The ice's place in the water scene's draw: after the ocean and the rivers, before the coast waves (fn null: none).
void WaterSceneAfterOcean(const WaterScene* w, void (*fn)(void* user, ID3D11DeviceContext* ctx, ID3D11RenderTargetView* rtv,
                                                          ID3D11DepthStencilView* dsv),
                          void* user);

struct IceSource
{
	virtual ~IceSource() {}
	virtual bool poll(uint32_t haveGeneration) = 0;                     // as IceTapReader::poll
	virtual std::shared_ptr<const c5r::ice::Mesh> mesh() const = 0;
	virtual uint32_t generation() const = 0;
	virtual uint32_t loadSeq() const = 0;
	virtual IceTapReader::State state() const = 0;
	virtual bool installFailure() const = 0;
	virtual std::string why() const = 0;
	virtual int64_t refusedCount() const { return 0; }
};
std::unique_ptr<IceSource> MakeTapIceSource(uint32_t exePid, VPShellHeader* hdr);
// One fixed mesh as the ice source (server.cfg render_test_ice_file, a test key): poll() offers it once, state Active.
std::unique_ptr<IceSource> MakeStaticIceSource(std::shared_ptr<const c5r::ice::Mesh> mesh, uint32_t generation, uint32_t loadSeq);
const char* IceStateName(IceTapReader::State s);

const int kShadowFatalExitCode = 5;   // as the overlay's: the route of D125
const int kIceFatalExitCode = 5;
void ShadowFatalStep(Scene& s, void (*fatal)(int code, const char* why), bool& done);
void IceFatalStep(Scene& s, void (*fatal)(int code, const char* why), bool& done);
// epic 0375, issue 4454 (unit-server-scene.md 10, PrecheckFailed): the unit scene's pre-check failed (a pre-check entry not
// Ok, the module's open failing, the unit database unreadable) -> once: HostConfig::fatal(5, why) (D125's route). fatal null:
// LOUD only, the scene draws on without units. Epic 0040, issue 4753: also a unit readiness lost in play beyond
// render_units_ready_hold_ms while the mode word's unit bit was set (Scene::unitsFailed; srv_units_mode.h), why "units: ...".
void UnitsFatalStep(Scene& s, void (*fatal)(int code, const char* why), bool& done);
// epic 0561, ticket 4875 (D118, D125): the model module's failure (srv_models_scene.h, srv_models_mode.h) -> once:
// HostConfig::fatal(5, why). fatal null: LOUD only, the scene draws on (the module draws nothing more after a failure).
void ModelsFatalStep(Scene& s, void (*fatal)(int code, const char* why), bool& done);
struct SceneShadowCounters
{
	int64_t boundFrames = 0, q0Frames = 0, noneFrames = 0, triples = 0, derivedCopies = 0, unmatchedViews = 0, badTriples = 0;
	int64_t readers = 0;
	uint32_t generation = 0, quality = 0, numViews = 0, format = 0;
	float strength = 0;
};
struct SceneIceCounters
{
	int64_t meshes = 0, meshRefused = 0, drawnFrames = 0, drawErrors = 0, readers = 0;
	uint32_t generation = 0, chunks = 0, copies = 0, draws = 0;
	uint64_t indices = 0;
};

struct SceneOptions
{
	std::wstring exe;                 // CivilizationV_DX11.exe: the TerrainShader programs (read-only)
	int tilePlots = 0;                // 0 = the bake-tap block's when ACTIVE, else c5r::terrain::kDefaultTilePlots
	int tileD4 = 0;
	c5r::terrain::ColorSource color = c5r::terrain::ColorSource::Caches;
	c5r::terrain::ColorSource fallback = c5r::terrain::ColorSource::Material;
	uint32_t constantRgba = 0xFF808080u;
	int pass = -1;
	double tess = 0;
	// ticket 5676 (VP64 fork issue #101): c5r::terrain::Options::lodSubdiv, the EXE's BicubicTerrainTessSubdiv. 2 here (tools
	// and the scene tests keep today's picture); server.exe: the player's GraphicsSettingsDX11.ini (PlayerTessSubdiv). render_tess
	// above still fixes the factor itself; this one also enters the EXE's LOD rule (terrain-surface.md 17)
	int lodSubdiv = 2;
	// ticket 5701 (follows 5677, VP64 fork issue #102): c5r::terrain::Options::factor2Grid, [Renderer] TerrainFactor2Grid
	// (render_factor2_grid). false (default, D255) = the tessellated draw; true = the factor-2 main passes as the shared grid,
	// with one warm-up grid draw after each field and at a live switch on (Scene::warmFactor2Grid)
	bool factor2Grid = false;
	bool water = true;                // false: no water at all (render_water=0)
	// issue 3607: the water (srv_water_scene.h): full (the module, the placeholder as the fallback) or the placeholder only
	int waterMode = WaterSceneOptions::kFull;
	bool waterFreeze = false;         // diagnostics: the water clock held (render_water_freeze=1)
	std::wstring install;             // the game install (water art), read-only
	int staleFrames = 15;             // presentCount - frameStamp above this = the publisher stopped (STALE)
	// issue 3308: where the tile caches come from (server.cfg render_tiles)
	enum Tiles { kTilesBake = 0, kTilesTap = 1, kTilesNone = 2 };
	int tiles = kTilesBake;           // bake = the server's own (c5r::bake::Residency); tap = the EXE's (test reference)
	ResidencySourceConfig bake;       // render_baker, render_bake_*
	// issue 3704: render_overlay: 1 (default) = the tap's overlay as terrain t1 / water t9 (a tap that cannot install
	// ends the game, MC #701); 0 = no overlay source (the transparent default)
	int overlay = 1;
	// issue 3954: the fog of war (srv_fow_scene.h). 0 here (tools and the scene tests that build a Scene directly keep
	// today's picture); server.exe takes render_fow from server.cfg, default 1 (srv_render_host.cpp SceneOpts).
	int fow = 0;
	int fowLevel = -1;                // render_fow_level: -1 = the player's GraphicsSettingsDX11.ini
	double fowWaitMs = 10000;         // the install's wait for the plot table, a revealed plot and the overlay pair
	// issue 4105: render_decals (1: the decal tap's reader, the decals in the server's bake, the install-failure route; 0:
	// no reader and no decals, the picture before 0166); the install bound (no decal set within it after the first field
	// and a valid camera grid = an install failure) and render_test_decal_trace (the first N bakes with decals logged)
	int decals = 0;                   // 0 here (tools and scene tests keep today's picture); server.exe: render_decals, default 1
	double decalWaitMs = 20000;
	int decalTrace = 0;
	// issue 4308: render_shadow (1: the shadow tap's triple as terrain t3 / Arg6 / ShadowMatrix0 and water t13 / 0x220;
	// 0: none, the picture before) and render_ice (1: the ice tap's mesh drawn by c5r::ice at stock's place; 0: none). 0
	// here (tools and scene tests); server.exe: default 1 both. shadowWaitMs: no shadow tap section (state Absent) this
	// long after the first field with a valid camera grid = an install failure (0: no bound); iceWaitMs the same for the
	// ice tap (default 0: no bound, the ice tap is not in every composite yet).
	int shadow = 0;
	double shadowWaitMs = 20000;
	int ice = 0;
	double iceWaitMs = 0;
	// epic 0375, issue 4454: render_units (1: the server's unit scene, srv_units_scene.h; 0: none, the picture before) and
	// its options (render_units_passes, render_test_units_dump, ...). 0 here (tools and scene tests); server.exe takes
	// render_units from server.cfg, default 0 (decision 8). Read by Scene::configureUnits, not by init().
	int units = 0;
	srvunits::UnitsOptions unitsOpt;
	// epic 0040, issue 4753 (srv_units_mode.h): render_units_ready_hold_ms (a readiness lost while the mode word's unit bit
	// was set may last this long before D125's fatal step; breakdown O5: 2 s) and render_units_positions (own: the server's
	// own root positions, 0375's; exe: the EXE's position records, built by issue 4755; the unit bit is set only with exe).
	// server.exe parses both in srv_render_host.cpp; read by Scene::init and Scene::configureUnits.
	enum UnitsPositions { kUnitsPositionsOwn = 0, kUnitsPositionsExe = 1 };
	double unitsReadyHoldMs = srvunits::kUnitsReadyHoldMsDefault;
	int unitsPositions = kUnitsPositionsOwn;
	// epic 0042, ticket 4785 (srv_unit_shadow.h; unit-combat-server.md 13): render_units_shadow (1: with render_units and
	// render_shadow, the server's units cast stock's shadow into the tapped map and the mode word's bit 4 asks the compositor
	// to drop the EXE's unit mask draws; 0: the EXE's figures cast, the picture before 4785). 1 here and in server.exe; it acts
	// only with a unit scene, the shadow tap and a compositor that flags the slots.
	int unitsShadow = 1;
	// epic 0431, ticket 4554: render_forest (1: the forest and jungle trees, forest/srv_forest_scene.h; 0: none, the picture
	// before 0431). 0 here (tools, the offline player and the scene tests that build a Scene directly); server.exe takes
	// render_forest from server.cfg, default 1. forestIdsWaitMs: render_test_forest_ids_wait_ms (no published feature ids
	// this long after the first plot table = an install failure). forestSeed: the session's random stream (0: random).
	int forest = 0;
	double forestIdsWaitMs = 10000;
	uint32_t forestSeed = 0;
	// ticket 4553's cut tap in the forest scene: render_test_cut_wait_ms (no grid this long after the field = an install
	// failure; 0: no bound) and render_test_cut_fail=1 (the reader's install failure on purpose, a negative launch)
	double forestCutWaitMs = 20000;
	bool forestCutFail = false;
	// ticket 5226 (research/08-performance/auto-cycle-pan-cost.md 10): render_forest_decal_async (ForestSceneOptions::
	// asyncCompose: a change of the Tree_Shadow decals merged into the decal set on a worker, not in front of the camera's
	// frame). false here (tools, the offline player, the scene tests); server.exe takes the key, default 1.
	bool forestDecalAsync = false;
	// ticket 5243 (research/08-performance/auto-cycle-pan-cost.md 12): render_forest_shadow_ahead (ForestSceneOptions::
	// shadowAhead: every forest / jungle plot's Tree_Shadow decal made ahead, so a plot's first build in a view changes no
	// decal). false here (tools, the scene tests); server.exe takes the key, default 1; the offline player the bundle's.
	bool forestShadowAhead = false;
	// epic 0528, ticket 4852: render_farmfields (1: the server lays out its own farm fields and tracks, srv_farmfields.h,
	// and joins them to the decal tap's set; 0: none, the tap's set as it is). 0 here and in server.exe until 0528 D's option.
	// farmKeepTap: render_farmfields_keep_tap=1 keeps the tap's own farm records (then a tap set that holds them is handed
	// on without the server's, as the forest does); 0 (default) drops them. farmIdsWaitMs: render_farmfields_ids_wait_ms.
	int farmfields = 0;
	bool farmKeepTap = false;
	double farmIdsWaitMs = 20000;
	bool farmThreaded = true;   // false: the offline player (every production inside poll(), before the frame needing it)
	// ticket 5175 (fork #45, [Extras] FixFieldsOverRoads; srv_farmfields.h FieldPriorityCap): render_farm_fields_under_routes
	// (1: every farm field at or above the routes' priority 0.7, VP's rice paddies at 0.8, is drawn at 0.65, under the
	// roads; on the composed set, so on either render_farmfields path; 0: the priorities as the game gives them). false
	// here (tools, tests); server.exe takes the key's effect, the offline player the bundle's key (absent: 0)
	bool farmFieldsUnderRoutes = false;
	// ticket 4934 (epic 0454): render_roadlayout (1: FixRoadLayout, the server lays out the roads itself, srv_extra_roads.h,
	// composed before the farm's; 0: the tap's route curves as they are). server.exe takes it from FixRoadLayout's effective
	// state unless server.cfg names it; the offline player from the bundle's render_config or --option. roadThreaded: as
	// farmThreaded.
	int roadLayout = 0;
	bool roadThreaded = true;
	// ticket 0199 part 2: render_arc (1: the ranged-attack arc, c5r::arc, from the feed's kUiMirror kind-1 / kind-2 records
	// of the proxy's arrows install; research/05-graphics-composition/arrows-and-path-line.md 13; 0: none). 0 here (tools,
	// scene tests); server.exe takes render_arc from server.cfg, default 0 (the proxy writes 1 with [Renderer] ServerArc = 1);
	// the offline player from the bundle's render_config.
	int arc = 0;
	// ticket 0300 part 2: render_path (1: the move-order path's discs, chevrons and destination ring, c5r::pathmodels, from
	// the feed's kUiMirror kind-8 (nodes and the EXE's tests) and kind-4 (show / hide) records of the proxy's path install;
	// research/05-graphics-composition/path-models.md 7; 0: none). 0 here; server.exe from server.cfg, default 0 (the
	// proxy writes 1 with [Renderer] ServerPath = 1). The offline player does not draw the path yet.
	int path = 0;
	// epic 0561, ticket 4875: render_cities / render_landmarks (the proxy writes 1 with [Renderer] ServerCities / ServerLandmarks
	// = 1 and ServerRenderer = 1), render_models_source and the mode writer's bounds (landmarks/srv_models_scene.h). Both 0
	// here and in server.exe by default; read by Scene::configureModels, not by init().
	srvmodels::ModelsOptions models;
	// ticket 0711 (J1; srv_frame_jobs.h): render_frame_jobs, the workers of the scene's frame-jobs pool (0: every job runs
	// inline at its join, on the same code path), and render_test_frame_jobs_jitter (TEST ONLY: 0-5 ms sleeps at each fork
	// and job start, R8's determinism proof; the owner checks are fatal with it). 0 here (tools, scene tests); server.exe:
	// render_frame_jobs=auto (srv_render_host.cpp); the offline player: the bundle's key, absent = 0. Read by init() once.
	int frameJobs = 0;
	bool frameJobsJitter = false;
	// ticket 5250 (U2 step 2): render_frame_jobs_help resolved (srv_frame_jobs.h kFrameJobsHelp*: 0, join, all): who helps the
	// units' evaluation range. 0 here (tools, scene tests); server.exe: auto; the offline player: the bundle's key, absent 0.
	// Not a renderer input: the plan is byte-equal with any value (R5 as amended; rule A with 0, join, all, all + jitter)
	int frameJobsHelp = 0;
	// ticket 0753 (J3; research/07 architect-2026-11-25-frame-gap-route.md 5): render_record_ahead = auto (-1) | 0 | 1. On,
	// the draw stage's end (FowScene::afterWorld, pathDraw) is recorded into a deferred context's command list while the
	// units' job is forked (before its join) and the list is executed at the stage's place; the same calls in the same
	// order. auto: on when the frame-jobs pool has workers and the driver reports command lists (D3D11_FEATURE_THREADING
	// DriverCommandLists); 1: on whatever the driver says (the runtime then replays the calls at the execute: the TEST arm of
	// rule A and machines without driver lists); 0: off. 0 here (tools, scene tests); server.exe: auto; the offline player:
	// the bundle's key, absent = 0, C5_SCENESHOT_RECORD_AHEAD replaces it. Read by init().
	int recordAhead = 0;
	// ticket 0753 (TEST ONLY, render_test_record_ahead_always): record ahead records and executes the end on every draw, also
	// without a units' job in flight (the render-host suite has no units)
	bool recordAheadAlways = false;
	// ticket 0753 (TEST, render_test_record_ahead_end_only): step 1 alone (the draw stage's end), not step 2's terrain and
	// middle lists (the A/B of the two steps)
	bool recordAheadEndOnly = false;
	// ticket 5554 (design 3 step 1; research/07 architect-2026-12-12-record-on-worker.md 4, W1-W10): render_record_ahead_jobs =
	// auto (-1) | 0 | 1. On, each recorded list (T, M, E) is a frame job of the scene's pool, on its own deferred context,
	// forked at its record point and joined at its place; a join that would wait records the queued lists itself (W4). The
	// same calls in the same lists, executed at the same places (A1). 0: every list recorded on the render thread (design 1
	// as 5553 left it). auto: OFF in this ticket (the A/B of the default is a later ticket). 1: on with record ahead on, at
	// least one pool worker and a device that is not single-threaded (W9; without driver command lists too, as A4's 1, LOUD).
	// 0 here (tools, scene tests); server.exe: auto (= off); the offline player: the bundle's key, absent = 0,
	// C5_SCENESHOT_RECORD_AHEAD_JOBS replaces it. No installer option (the Architect's recommendation, D255 is the MC's).
	int recordAheadJobs = 0;
	// ticket 5554 (TEST ONLY, render_test_record_ahead_jobs_lists = 1..7): with the jobs on, which lists are jobs (bit 1 T, 2 M,
	// 4 E; the others recorded on the render thread at their record points), so that each list's share is measured. 0 =
	// absent = all three. Any value makes the owner checks fatal (W5)
	int recordAheadJobsLists = 0;
};

// ticket 5676 (VP64 fork issue #101, CIVITAS-John): BicubicTerrainTessSubdiv of the player's GraphicsSettingsDX11.ini
// (Documents from C5_DOCUMENTS, else SHGetFolderPathW(CSIDL_PERSONAL), + "\My Games\Sid Meier's Civilization 5\"),
// read-only, by c5r::terrain::tessSubdivFromIni (missing, invalid or 0: 2; above 64: 64; else rounded down to a power of
// two as the EXE does). Read once per process, the first call logs one line; the EXE also reads it once, at its start.
int PlayerTessSubdiv();

// ---- ticket 0753 (J3): record ahead's counters (Scene::recordAheadCounters) ----
struct SceneRecordAheadCounters
{
	int64_t lists = 0;           // lists recorded and executed at their place
	int64_t notForked = 0;       // draws with record ahead on but no units' job in flight (drawn inline, nothing to hide)
	int64_t finishFailed = 0;    // FinishCommandList failed: the stage drawn inline at its place (A5; LOUD)
	int64_t dropped = 0;         // recorded but the draw ended before the list's place (a failed terrain draw, an exception)
	int64_t timedLists = 0;      // lists whose particle GPU timing bracketed the executed list on the immediate context
	// step 2: the terrain list (the clear and the terrain draw) and the middle list (extras (the arc until 5804), the path's depth copy,
	// forest) executed at their places; draws without a prediction of the units' merged shadow map (step 2 not recorded:
	// the step makes its UnitShadow later, or apply() made no map yet); predictions that missed (both lists dropped and
	// drawn inline, LOUD)
	int64_t terrainLists = 0, midLists = 0, noPrediction = 0, mispredicted = 0;
	double recordMsTotal = 0, execMsTotal = 0;
	// ticket 5553 (design 3 step 0, W6 / W8): per list (kSceneListT, kSceneListM, kSceneListE): the lists recorded, their
	// recording time, and the places drawn inline in a draw that recorded (no list there: not recorded, FinishCommandList
	// refused, dropped by a missed prediction or by a frame-id mismatch); the frame-id mismatches found at an execute (LOUD,
	// the stage drawn inline, fatal while the frame jobs' owner checks are fatal)
	int64_t listRecorded[3] = {}, listInline[3] = {};
	double listRecordMs[3] = {};
	int64_t frameMismatch = 0;
	// per second (secondLine resets them)
	int64_t listsSec = 0, notForkedSec = 0;
	double recordMsSec = 0, recordMsMaxSec = 0, execMsSec = 0, execMsMaxSec = 0;
	int64_t listRecordedSec[3] = {}, listInlineSec[3] = {};
	double listRecordMsSec[3] = {};
	// ticket 5554 (design 3 step 1, W4 / W8): per list, how each recorded list was made: by a pool worker, by the render
	// thread at a join (its own join claimed it, R4, or another list's or the units' join ran it first, W4), of those
	// helped; the joins of the list's job and their waits (asleep; the help is not a wait); jobs that threw (rethrown at the
	// list's join, or written by the end guard). In the render-thread arm (jobs off) these stay 0 and listRecorded counts
	// the render thread's recordings at the record points
	int64_t listWorker[3] = {}, listAtJoin[3] = {}, listHelped[3] = {}, listJoins[3] = {};
	double listJoinWaitMs[3] = {}, listJoinWaitMaxMs[3] = {};
	int64_t jobFailures = 0;
	int64_t listWorkerSec[3] = {}, listAtJoinSec[3] = {}, listHelpedSec[3] = {}, listJoinsSec[3] = {};
	double listJoinWaitMsSec[3] = {}, listJoinWaitMaxMsSec[3] = {};
};
// ticket 5553 (W1): the three recorded lists: T the terrain (the clear and the terrain draw), M the middle (the extras, the
// path's depth copy, the trees), E the end (the arc, the cloud planes, the particles, the path; ticket 5804 moved the arc
// from M to E, after the units)
enum SceneList { kSceneListT = 0, kSceneListM = 1, kSceneListE = 2, kSceneLists = 3 };
// ticket 5553 (W2, pan-coherence.md 5.20.10 rows M7 / E7): the path's depth decision of one draw as a value: saved = the
// depth before the trees and the units is copied into tex and bound by the path's draw through view
struct ScenePathDepth
{
	bool saved = false;
	ID3D11Texture2D* tex = nullptr;
	ID3D11DepthStencilView* view = nullptr;
};

// ---- ticket 0300 part 2: the path's counters (Scene::pathCounters) ----
struct ScenePathCounters
{
	int64_t nodeRecords = 0;   // kind-8 records taken
	int64_t paths = 0;         // whole paths assembled (every node of one update, or one empty-path record)
	int64_t broken = 0;        // records that did not continue the path being assembled (dropped; LOUD once each kind)
	int64_t shows = 0, hides = 0;   // kind-4 records with a[0] = 1 / 0
	int64_t loads = 0;         // load begins (the path and the shown flag cleared)
	int64_t rebuilds = 0;      // instance lists made (placePath)
	int64_t placeErrors = 0;   // nodePositions / placePath refused (LOUD)
	int64_t drawnFrames = 0;   // frames with at least one draw of the path
	int64_t draws = 0;         // mesh draws in all
	int64_t unplaced = 0;      // instances held by no view on screen (not drawn, as the EXE's two lists)
	int64_t drawErrors = 0;    // buildDraws / PathRenderer::draw failed (the frame stands without the path; LOUD)
	uint32_t lastInstances = 0;   // the last list's instances
	bool ready = false;        // the models and the renderer were made (render_path=1)
};

// ---- ticket 0199 part 2: the arc's counters (Scene::arcCounters; the totals line) ----
struct SceneArcCounters
{
	int64_t spawns = 0;        // kind-1 records taken (the last of a batch is applied, as the EXE's one record)
	int64_t removes = 0;       // kind-2 records and load begins taken
	int64_t applied = 0;       // spawns turned into the arrow record at a draw
	int64_t spawnErrors = 0;   // spawnPoints / Arrow::spawn refused (a plot outside the grid, no grid yet: LOUD once each)
	int64_t drawnFrames = 0;   // frames with the arc drawn (2 draws each)
	int64_t drawErrors = 0;    // Renderer::draw or Arrow::update failed (the frame stands without the arc; LOUD)
	int64_t uploads = 0;       // mesh uploads (one per rebuilt generation)
	bool ready = false;        // the renderer and the settings were made (render_arc=1)
};
// epic 0040, issue 4753: what ParseHostConfig read last for unitsReadyHoldMs / unitsPositions (srv_render_host.cpp; tests)
double RenderUnitsReadyHoldMsOption();
int RenderUnitsPositionsOption();
int RenderUnitsShadowOption();   // ticket 4785: render_units_shadow as ParseHostConfig read it last

// ---- Decals (epic 0166, issue 4105; research/05-graphics-composition/terrain-decals.md 12) --------------------------------
// The scene owns the decal tap's reader (srv_decal_tap.h), made once the tap block names the EXE's pid, polled every loop
// iteration. A set the reader applied goes to the residency (ResidencySource::setDecals: names resolved and checked), then
// the generation's changes (ResidencySource::decalChanges: the tiles re-baked), never in the other order (P13), and only
// once the residency has a field (until then they wait in the reader's queue). Failures (decision 6, D118, D125):
//   install: the control block FAILED with PATTERN or SEH (the tap is off for the life of the EXE), no decal set within
//   decalWaitMs after the first field with a valid camera grid (from the EXE's first map scene with an overlay source, ticket
//   0491; time without load progress only, ticket 0958: LoadWaitClock below), the decal pass not starting (TerrainDecalShader blobs), a
//   texture name the install cannot resolve -> LOUD once, decalFailed(), and the host's DecalFatalStep: HostConfig::fatal
//   once (D125's report and popup), never a picture without decals.
//   in play: an image the reader refuses (torn, hash, a bad record), a FAILED LAYOUT / NAMES / TOO_BIG / SECTION the tap
//   retries, a bake with decals that fails -> LOUD (the first 20, then every 100th), counted, the last good set stays.
//   The tap state OFF (the composite's decal_tap=0, a test switch) is LOUD once and draws no decals.
const int kDecalFatalExitCode = 5;   // as the overlay's: the route of D125
void DecalFatalStep(Scene& s, void (*fatal)(int code, const char* why), bool& done);
struct SceneDecalCounters
{
	int64_t sets = 0, refused = 0, inPlayFaults = 0, changesDrained = 0, readers = 0;
	uint32_t generation = 0, state = 0, failReason = 0;
	double lastReadyToAppliedMs = -1;   // the tap's readyQpc -> setDecals (indication)
};

// ---- Ticket 0958: install waits that count only time without load progress (terrain-bake-slow-first-use.md 7.6) ----------
// The decal wait (no decal set within decalWaitMs after the EXE's first map scene, or decalWaitMs x kDecalSlowFactor after the
// field: ticket 0491) and the shadow and ice waits (no tap section within shadowWaitMs / iceWaitMs after the field) ended the
// game on wall time alone. On a saturated disk (0900's arm B, 2026-11-29, F:) the EXE was still loading 75.9 s after the field,
// and of the 20 s after its first map scene 17.7 s were a stall of the server's own render loop: the decal tap had not had its
// Presents yet and the game ended (code render-decals). Each wait now runs on a LoadWaitClock:
//   - the EXE's reads are the load's progress: GetProcessIoCounters' ReadTransferCount of the EXE (every byte its reads asked
//     for, from the disk or the cache); kLoadProgressBytes more since the last mark is a mark (LoadProgress::sample). A tap's
//     own published change (the decal control block's seqlock word) is a mark too;
//   - no time counts within kLoadProgressHoldMs after a mark: an EXE that reads at least kLoadProgressBytes per hold keeps the
//     clock standing (a slow load of any length);
//   - of a gap between two steps only kLoadWaitStepCapMs counts (a stall of the server itself, as the fog's ticket 0429).
// So decalWaitMs, shadowWaitMs and iceWaitMs are now no-progress bounds: that long without the EXE reading and without the
// tap moving ends the game with the same report (D118); a tap that never publishes while the EXE plays (no reads) still
// ends it after the same time as before. Risk accepted: an EXE that reads for ever without the tap publishing is never
// ended by these waits (no such case known; the reads stop when its load ends). C5_RENDER_LOAD_PROGRESS_PID (TEST ONLY):
// unset = the EXE's pid (the product), 0 = no reads counted (the clocks count the server's time only), N = the reads of pid N.
const uint64_t kLoadProgressBytes = 256 * 1024;   // a mark per this many bytes the EXE read
const double kLoadProgressHoldMs = 1000.0;        // no wait time counts this long after a mark
const double kLoadWaitStepCapMs = 1000.0;         // the most one step counts (above: the server stalled)

// The marks: the EXE's read bytes sampled at each step.
struct LoadProgress
{
	uint64_t bytes = 0;           // the last sample
	uint64_t bytesAtMark = 0;     // the sample of the last mark (or the first sample)
	uint64_t marks = 0;
	double lastMarkMs = -1;       // QpcToMs of the last mark (-1: none)
	bool have = false;
	// One sample at nowMs. True when it made a mark (kLoadProgressBytes or more since the last mark); the first sample is the
	// base and no mark.
	bool sample(double nowMs, uint64_t readBytes)
	{
		bytes = readBytes;
		if(!have)
		{
			have = true;
			bytesAtMark = readBytes;
			return false;
		}
		if(readBytes < bytesAtMark)   // another process (a new pid): a new base
			bytesAtMark = readBytes;
		if(readBytes - bytesAtMark < kLoadProgressBytes)
			return false;
		bytesAtMark = readBytes;
		mark(nowMs);
		return true;
	}
	void mark(double nowMs)
	{
		lastMarkMs = nowMs;
		marks++;
	}
};

// One wait's clock: counts the time between steps that lies outside kLoadProgressHoldMs after the newest mark, at most
// kLoadWaitStepCapMs per step. Ticket 5109 (K46): and outside the EXE's modal boxes (srv_exe_box.h: the proxy's box block;
// a box stops the EXE's main thread, so it reads nothing and the tap does not move, and stock waits for the player): the
// part of a step the EXE spent in a box is left out (boxedMs) before the step's cap; one note when a box starts being left
// out and one when it is gone, naming the wait (`who`, `wait`; null: no note).
struct LoadWaitClock
{
	double startMs = -1, lastMs = -1;
	double countedMs = 0;   // the wait's time without progress (what the bound compares)
	double heldMs = 0;      // time not counted because of a mark
	double stalledMs = 0;   // time not counted because a step was longer than kLoadWaitStepCapMs
	double boxedMs = 0;     // ticket 5109: time not counted because the EXE showed a box
	VpExeBoxPause box;      // ticket 5109: its base is set at the first step after start()
	bool running() const { return lastMs >= 0; }
	void start(double nowMs)
	{
		*this = LoadWaitClock();
		startMs = lastMs = nowMs;
	}
	void stop() { *this = LoadWaitClock(); }
	double wallMs(double nowMs) const { return running() ? nowMs - startMs : 0.0; }
	// One step at nowMs; lastMarkMs: the newest mark (-1: none). Returns countedMs.
	double step(double nowMs, double lastMarkMs, const char* who = nullptr, const char* wait = nullptr)
	{
		if(!running() || nowMs <= lastMs)
			return countedMs;
		double from = lastMs;
		const double dt = nowMs - lastMs;
		lastMs = nowMs;
		if(box.baseMs < 0)
			srvbox::Step(box, from, 0.0, who, wait);   // the base at the step's start: nothing before it is left out
		const double boxMs = srvbox::Step(box, nowMs, dt, who, wait);
		if(lastMarkMs >= 0 && lastMarkMs + kLoadProgressHoldMs > from)
			from = lastMarkMs + kLoadProgressHoldMs;
		double d = nowMs > from ? nowMs - from : 0.0;
		heldMs += dt - d;
		if(boxMs > 0)   // the box's part of the step that a mark did not already hold (a box held under a mark is held)
		{
			const double b = boxMs < d ? boxMs : d;
			boxedMs += b;
			d -= b;
		}
		if(d > kLoadWaitStepCapMs)
		{
			stalledMs += d - kLoadWaitStepCapMs;
			d = kLoadWaitStepCapMs;
		}
		countedMs += d;
		return countedMs;
	}
};

// The camera chosen for one draw.
struct SceneFrame
{
	VPShellCamera cam;
	int64_t frameId = 0;              // the camera block's frameStamp (= the publish block's frameId under lockstep)
	// epic 0301, issue 3903: the water clock's time for this draw in ms (QpcToMs scale); negative (the default) = the wall
	// clock read in draw() where it was read before (today's behaviour). The offline player passes each recorded value.
	double nowMs = -1;
};

struct SettleResult;   // srv_scene_sources.h (epic 0301, issue 3903)

// Ticket 5670 (D426 step 5; research/06-tooling-and-workflows/live-options.md 5.4, 5.5): what one live revision of the
// options changes in the scene, found by ApplyRenderLiveOptions (srv_render_host.cpp) from the option-made values before
// and after ParseHostConfigWith (so a server.cfg test key that overrides an option still wins) and the extras' effective
// states. Scene::applyLiveOptions acts on it at the render thread's point of 5668: before anything of a new frame is drawn.
struct SceneLiveChange
{
	bool fight = false;        // A: UnitsOptions quickCombat, airAnimMax, hitlessCityStrike: from the next fight
	bool unitExtras = false;   // A: one of the unit extras' effective state (Vp64Opt::Extra): the module made again
	bool sceneExtras = false;  // A: VisibleAreaOutline's effective state: configureExtras again
	bool models = false;       // B: models.wonderPlacement or models.store; C (ticket 5728): models.cities or
	                           // models.landmarks: configureModels with live = true
	bool roads = false;        // B: the road layout or its choice (RoadLayoutChoiceSlot): the producer made again; ticket
	                           // 5728: also when a class whose footprints RoadClearance holds is switched off
	bool farm = false;         // B: the farm fields' pillage rule: the producer made again
	bool terrain = false;      // B: anything the terrain draws from (roads, farm, fields under routes, the bake radius):
	                           // the scene's device objects released and made again on the same device, the kept field
	                           // re-applied (the device-rebuild path without a new device)
	bool frameJobs = false;    // A: the frame-jobs pool's size (SceneOptions::frameJobs): the pool made again with the terrain's
	                           // re-init (init decides record ahead by the pool's size), so terrain is set with it
	bool arc = false;          // C (ticket 5729): SceneOptions::arc or ::path changed: Scene::overlaysLive
	bool path = false;
	bool units = false;        // C (ticket 5730): SceneOptions::units: Scene::setUnitsLive
	bool combat = false;       // C (ticket 5731): UnitsOptions::triggerSection: Scene::setCombatLive
	bool grid = false;         // A (ticket 5701): SceneOptions::factor2Grid: from the next frame, warmed first when switched on
	bool any() const
	{
		return fight || unitExtras || sceneExtras || models || roads || farm || terrain || frameJobs || arc || path || units || combat ||
		       grid;
	}
};

struct HostConfig;   // srv_render_host.h
class Scene;
// Ticket 5670: one live revision of the options on the render thread, defined in srv_render_host.cpp, called by the host's
// DrawFrame and by the offline player (sceneshot --live-option). before / after: the renderer's values before and after
// (SrvLiveOptions::Render); the re-parse (ParseHostConfigWith) takes after's values except those of group E (from the next
// start) and of the options of group C without a row in srv_live_handover.h (ticket 5728), which keep the start read's
// (SrvOptions()). get, gameDir, runDir: the start parse's lookup (a test key there still wins). cfg: the caller's HostConfig (its bake radius follows the option when
// bakeRadiusFromOption). prev: the scene's options before (the caller's SceneOpts as they stand); sceneOptsOf: the caller's
// SceneOpts over cfg after the re-parse. unitsAreOurs: ServerUnits of the start. line: what
// was done (one clause per change), "" when nothing the renderer draws from changed. beforeReinit (may be empty): called
// just before the scene's device objects are released for a terrain re-init; *reinit: that re-init ran (the caller then
// re-hooks what it hangs on the scene's objects, AfterSceneInit). A revision whose re-parse fails keeps the values before
// (LOUD) and is Ok: an options problem is never a lost device.
c5r::Status ApplyRenderLiveOptions(Scene& scene, ID3D11Device* dev, ID3D11DeviceContext* ctx, const Vp64Opt::Options& before,
                                   const Vp64Opt::Options& after, const std::function<std::string(const char*)>& get,
                                   const std::string& gameDir, const std::string& runDir, HostConfig& cfg, bool bakeRadiusFromOption,
                                   const SceneOptions& prev, const std::function<SceneOptions(const HostConfig&)>& sceneOptsOf,
                                   bool unitsAreOurs, const std::function<void()>& beforeReinit, std::string& line,
                                   bool* reinit);

class Scene
{
public:
	Scene();
	~Scene();
	// Maps the version-3 section (created or opened). False: logged.
	bool attach(const std::wstring& section);
	VPShellHeader* header() { return m_hdr; }
	// The renderer on this device (shaders from the EXE) and the tile source (render_tiles); the kept field is re-applied
	// (device rebuild). A tile source that cannot start is LOUD once per device and the scene draws without caches.
	c5r::Status init(ID3D11Device* dev, ID3D11DeviceContext* ctx, const SceneOptions& o);
	// Device lost or shutdown: every D3D object (the renderer, the tap's textures); the height field copy is kept.
	void releaseDevice();
	void detach();
	// Every loop iteration: the tap block, the bake tap. Never blocks for long (a tap copy is one memcpy of the field).
	// Without a section (epic 0301, issue 3903: the offline player): only the overlay source and the residency's flag.
	void poll();
	// Ticket 5226: poll()'s time by step (ms, the section's path; a Qpc pair a step), summed since resetPollSplit(); the
	// host logs it beside a `pass long:` line whose polls or prepare stage is long ("polls split:").
	enum PollPart { kPpUnits = 0, kPpTap, kPpWater, kPpOverlay, kPpDecal, kPpShadow, kPpIce, kPpForest, kPpForestDecal, kPpRoads,
	                kPpFarm, kPpModels, kPpResidency, kPpLiveTerrain, kPpTiles, kPpCount };
	static const char* pollPartName(int i);
	const double* pollSplit() const { return m_pollMs; }
	void resetPollSplit();   // the steps' times and the model module's (srv_render_scene.cpp)
	// The model module's polls since resetPollSplit() by part (ModelsScene::pollSplitText), "" without it
	void modelsPollSplitText(char* out, size_t n) const;
	// Ticket 5538: the drawn frame's two models marks since resetPollSplit() by part (ModelsScene::frameSplitText; stageMs the
	// pass's models stage), "" without the module or without a frame
	void modelsFrameSplitText(double stageMs, char* out, size_t n) const;
	// The camera block: true when a frame should be drawn now (new frameStamp, or the field / caches / target changed).
	bool decide(SceneFrame& out);
	// Ticket 5806: after a decide() that drew nothing: a new frame of the strategic view while a fight is open or queued is
	// closed without a picture (SceneUnits::closeUnseen), with the last map camera; nowMs: the pass's clock, as a drawn frame's.
	bool closeUnseen(double nowMs);
	void markDirty() { m_dirty = true; }
	void resetFrameIds() { m_lastDrawnStamp = m_unseenStamp = -1; }
	// Draws the chosen camera into the sink's targets (colour cleared to transparent, depth cleared to 1).
	c5r::Status draw(ID3D11DeviceContext* ctx, ID3D11RenderTargetView* rtv, ID3D11DepthStencilView* dsv, uint32_t w, uint32_t h,
	                 const SceneFrame& f, c5r::terrain::FrameStats& fs);
	// The feed's changed plots (re-bakes in a baking source; the tap only counts them). Without a source (no device yet,
	// a rebuild) they are counted as lost: a new source starts from onField(), i.e. from the whole field (issue 3306).
	void plotsChanged(const uint32_t* idx, size_t n)
	{
		if(TileCacheSource* s = source())
			s->onPlotsChanged(idx, n);
		else
			m_plotsChangedNoSource += (int64_t)n;
	}
	// issue 3308: after the frame was published, the source's background work (bake-ahead, re-bakes) within budgetMs (0
	// when a newer camera already waits); a visible tile that got its cache asks for a redraw.
	void idle(ID3D11DeviceContext* ctx, double budgetMs);
	double idleBudgetMs() const { return m_res ? m_res->budgetMs() : 0; }
	// background work is waiting: the host waits briefly instead of up to 100 ms
	bool sourcePending() { return m_res && m_res->pending(); }
	// a camera block newer than the last one decide() read
	bool cameraPending() const;
	TileCacheSource* source() { return m_tap ? (TileCacheSource*)m_tap.get() : m_res ? (TileCacheSource*)m_res.get() : nullptr; }
	void secondLine(char* out, size_t n);
	void totalsLine(char* out, size_t n);
	bool haveField() const { return m_haveField; }
	WaterScene& water() { return m_water; }   // issue 3607
	// ---- epic 0301, issue 3904: the height-field tap's hand-off point for the scene recorder (contract 4.2) ----
	// Called by tapPoll() with the C5HF payload of a copy that passed every check (readTap, the tap block's and the camera
	// block's map size), cut to c5h::tapSize(), before the section is unmapped and acked. The sink must not keep the
	// pointer. Null (the default): no recorder; the live path then costs one pointer test per accepted copy.
	void setFieldSink(void (*f)(void* ctx, uint32_t loadSeq, const uint8_t* c5hf, size_t bytes), void* ctx)
	{
		m_fieldSink = f;
		m_fieldSinkCtx = ctx;
	}
	// Ticket 5732: asked at every load's field the tap hands over, before it is applied: true = it changed the options that
	// count from the next load (farmfields; srv_live_handover.h LiveNextLoad). Null (the default): none (tools, tests).
	void setNextLoad(bool (*f)(SceneOptions&)) { m_nextLoad = f; }
	int state() const { return m_state; }
	// issue 3704: true once the overlay source said Failed; why = the error text naming the reason (for the fatal route)
	bool overlayFailed(std::string& why) const
	{
		if(m_ovlFailed)
			why = m_ovlFailWhy;
		return m_ovlFailed;
	}
	// tests: replaces the overlay source of this device (after init(); releaseDevice() drops it)
	void setOverlaySource(std::unique_ptr<OverlaySource> s) { m_ovl = std::move(s); m_ovlHave = false; }
	const c5r::terrain::Overlay& lastOverlay() const { return m_lastOverlay; }   // tests: what the last draw bound
	// ticket 0674: what the last draw bound for the terrain, water, trees, ice and models: lastOverlay() (the received pair,
	// which the recorder writes) on most frames; on a frame whose fog mask window was made from the camera (FowTerrainInputs::
	// cameraWindow) that window's copy matrices with the pair's overlay moved into it (or none when the move failed)
	const c5r::terrain::Overlay& boundOverlay() const { return m_boundOverlay; }
	// issue 3954: the fog of war. fow().terrainInputs() is what the terrain draw binds for its fog (task 3953: t4 mask,
	// t5 cloud base, FOWAnim), valid during draw() after the mask step; FowFatalStep reads fow().failed().
	FowScene& fow() { return m_fow; }
	// ticket 0691 (cand4's hang, 2026-11-23): the hold of the newest decide() for the host's report (vp_frame.h
	// VPFrameHoldReason): VPHOLD_NO_FIELD for the camera's frame while the terrain has no field or another load's (a map
	// reload: the composite copies the new field only after 30 Presents with the camera OK, so the frame must not be waited
	// for), else the fog's hold (fow().holdFrameId() / holdReasons()); 0 / 0 when nothing is held
	static constexpr uint32_t kHoldNoField = 1u << 5;   // = vp_frame.h VPHOLD_NO_FIELD (the host checks it)
	int64_t holdFrameId() const { return m_fieldHoldFrame ? m_fieldHoldFrame : m_fow.holdFrameId(); }
	uint32_t holdReasons() const { return m_fieldHoldFrame ? kHoldNoField : m_fow.holdReasons(); }
	// The host's drained feed batch (every one, also without changed plots): a fog change asks for a redraw.
	// Ticket 4555 (trees.md 15.4): first the residency's late table (a table generation the field has not taken: the
	// table came after the field and no plot changed), so the tiles' styles (and the trees' style entries) follow at
	// once. Here, in the drain's handling, because the host's loop and the offline player (sceneshot) both call
	// fowFeed for every drained batch and the player reads a PLOTS record only inside the drain before it.
	// Ticket 4938: then the extras module (after the fog took the batch; nothing without an extra in effect).
	void fowFeed(const SrvFeed::Batch& b)
	{
		if(m_res && m_haveField && m_res->onFeedGeneration(b.snapshotGen))
			m_dirty = true;
		if(m_fow.onBatch(b))
			m_dirty = true;
		if(m_extras)
			m_extras->onBatch(b);
	}
	// ---- epic 0454, ticket 4938: the extras module (extras/srv_extras.h) ----
	// The [Extras] options' effective state, taken once per Scene: init() calls it at the first device with SrvOptions()
	// (server.exe: the options file; sceneshot: its defaults and --option) and SceneOptions::fow. No extra in effect = no
	// module (no extras code runs: the picture as before). An extra in effect in a program that does not link
	// server/src/extras/ is LOUD once and not drawn. Tests may call it before init().
	void configureExtras(const Vp64Opt::Options& o, bool fogConfigured);
	// Ticket 5670: a live revision of the options (SceneLiveChange above): next = the SceneOptions a start with those values
	// would give, o = the values (the extras read their effective state from them), unitsAreOurs = ServerUnits of the start
	// (group C, ticket 5671). Render thread, between frames. done: what was done, one clause per change (for the host's
	// line). A failure of the terrain's re-init is the Status (the host's rebuild path takes over).
	c5r::Status applyLiveOptions(ID3D11Device* dev, ID3D11DeviceContext* ctx, const SceneOptions& next, const Vp64Opt::Options& o,
	                             bool unitsAreOurs, const SceneLiveChange& ch, std::string& done);
	const SceneOptions& options() const { return m_opt; }   // ticket 5670: the options of the last init
	srvextras::SceneExtras* extras() { return m_extras.get(); }
	// ---- epic 0375, issue 4454: the unit scene (unit-server-scene.md 3, 7, 8; srv_units_scene.h) ----
	// Before the host's loop drains its first batch (the allocator must see every unit event of the process): on = the
	// unit scene is made (once; it lives as long as the Scene, across device rebuilds); off = none: unitFeed and the draw
	// do nothing and no unit code runs. False (why) when on and this program does not link the unit scene.
	bool configureUnits(bool on, const srvunits::UnitsOptions& o, std::string& why);
	// The host's drained feed batch (every one, after fowFeed): the unit tables, the allocator, the fades.
	// issue 4456: drainMs = the drain's clock (the recorder's value when recording; < 0: the scene reads the clock)
	// issue 4753: a kLoadBegin in the batch clears the mode word's unit bit (unitsModeFeed, before the unit scene's feed)
	void unitFeed(const SrvFeed::Batch& b, double drainMs = -1.0)
	{
		if(!m_units)
			return;
		unitsModeFeed(b);
		if(m_units->feed(b, drainMs) && !m_unitsParked)
			m_dirty = true;
	}
	srvunits::SceneUnits* units() { return m_unitsParked ? nullptr : m_units.get(); }
	// ---- ticket 5730 (research/06-tooling-and-workflows/live-options.md 6.4): ServerUnits switched in a running game ----
	// A start with ServerUnits = 0 that can be switched on later: the unit scene is made and parked (SceneUnits::park: it
	// takes the feed and nothing else), units() is null and the frames are those of a scene without units. False (why): this
	// program does not link the unit scene.
	bool parkUnits(const srvunits::UnitsOptions& o, std::string& why);
	// Between frames, from applyLiveOptions (public for the tests). on: the scene is unparked, the game's EXE draws the units
	// until the compositor's latch has the unit bit (UnitHandOver). off: once no fight is held (LOUD after 60 s) the bit is
	// cleared, the server draws on until the latch is clear of it, then the scene is parked (unitsLiveStep, every poll).
	// Again in the other direction at any moment of either: it turns round. next: the options that go with the value.
	void setUnitsLive(bool on, const SceneOptions& next, const Vp64Opt::Options& o);
	// Ticket 5731 (live-options.md 6.6): ServerCombat switched, from applyLiveOptions after setUnitsLive. The fights follow
	// the units: the trigger stream opens once the server draws them, and closes before they go back, or with ServerCombat = 0
	// alone, at a moment without a fight.
	void setCombatLive(const std::wstring& section);
	void unitsLiveStep();
	// Ticket 5731: a switch to ServerUnits = 1 that fails before the server has drawn a unit (the pre-check, the controller,
	// the drawing renderer, the units' shadow, a compositor that cannot drop the EXE's units) is refused, not fatal: the game
	// goes on drawing its units, the scene is parked, and no later switch on is tried in this process. From the first unit bit
	// on D118 stands (unitsFailed). The sink gets one sentence for the player and the technical reason, before the word
	// VPShellOverlay::refused is set.
	void setUnitsRefusedSink(std::function<void(const std::string& why, const std::string& detail)> f) { m_unitsRefusedSink = std::move(f); }
	bool unitsRefused() const { return m_unitsRefused; }
	const std::shared_ptr<LiveWorker>& liveWorker() const { return m_liveWorker; }   // ticket 5801: the one reader of a live switch
	const srvunits::UnitHandOver& unitsHandOver() const { return m_unitsHand; }
	bool unitsParked() const { return m_unitsParked; }
	// The frame's two questions of draw(), public for the tests (which draw no frame): whether the server draws the units in
	// the frame with this id, and the step after it
	bool unitsFrameIsOurs(int64_t frameId);
	void unitsHandFrameDone();
	// 0040's readiness signal (note 8): the unit scene on, its pre-check passed, the module open, the table taken, the last
	// frame Ok, no D125 failure. Issue 4753: the mode word's writer (m_unitsMode) reads it after each drawn frame and in
	// every poll().
	bool unitsReady() const { return m_units && m_units->ready(); }
	// The unit scene's D125 failure (PrecheckFailed, AnimUnavailable) or, issue 4753, a readiness lost in play beyond
	// render_units_ready_hold_ms (the mode writer's); the host's UnitsFatalStep takes either once.
	bool unitsFailed(std::string& why) const
	{
		if(m_unitsRefused)
			return false;   // ticket 5731
		if(m_units && m_units->failed(why))
			return true;
		return m_units && m_unitsMode && m_unitsMode->failed(why);
	}
	// issue 4753: the mode word's writer (srv_units_mode.h), made (srvunits::MakeModeWriter) and turned on with the unit
	// scene (configureUnits / setUnits), off and kept without it; null before the first unit scene and in a program without
	// server/src/units/. Its block is the attached section's VPSHELL_MODE (tests may attach their own). unitsFrameDone() is
	// its step after each drawn frame (draw() calls it after the units' scene pass; public for the tests, which draw no frame).
	srvunits::ModeWriter* unitsMode() { return m_unitsMode.get(); }
	const srvunits::ModeWriter* unitsMode() const { return m_unitsMode.get(); }
	void unitsFrameDone();
	// tests: a unit scene of the test's own making (MakeSceneUnitsWith); replaces any
	void setUnits(std::unique_ptr<srvunits::SceneUnits> u);
	// ---- ticket 0711 (J1): frame jobs (srv_frame_jobs.h; the Architect's R1-R9) ----
	// forkFrameJobs(f) once the frame's camera is fixed (the host: right after decide() returned true, with SceneFrame::nowMs
	// stamped, R9; draw() forks itself when nobody did, so the players and a recording host take the same path): the
	// fog's plot states and plot table handed to the units, their beginHead on this thread, then their beginBody forked
	// as the units' job owning the module (R2). draw() joins it before the units' first use (the cast into the shadow map,
	// or the later begin place); joinFrameJobs() joins whatever is still forked (the host after DrawFrame on every path,
	// R3; releaseDevice, setUnits and the destructor too). Nothing to do without a unit scene.
	void forkFrameJobs(const SceneFrame& f);
	void joinFrameJobs();
	FrameJobs* frameJobs() { return m_jobs.get(); }
	// ticket 0711: the `draw` stage of the last draw() in its three stretches (QPC ticks; vppacing kStDraw): head = before
	// the units' mark (the host's part, the overlay, the fog's placement, the shadow and ice inputs), mid = after the water
	// (the extras, the path's depth); the end (the arc since 5804, the cloud planes, the path) is the host's remainder. 0
	// without a pass.
	int64_t drawHeadTicks() const { return m_drawHeadTicks; }
	int64_t drawMidTicks() const { return m_drawMidTicks; }
	// ticket 0753 (J3): record ahead resolved at init (SceneOptions::recordAhead) and its counters
	bool recordAheadOn() const { return m_raOn; }
	bool recordAheadDriverLists() const { return m_raDriverLists; }
	const SceneRecordAheadCounters& recordAheadCounters() const { return m_rac; }
	// ticket 5554 (design 3 step 1): the lists recorded as frame jobs (resolved at init, W9) and which (bits 1 << kSceneList*)
	bool recordAheadJobsOn() const { return m_raJobs; }
	unsigned recordAheadJobLists() const { return m_raJobs ? m_raJobLists : 0u; }
	// ---- epic 0561, ticket 4875: cities and landmarks from the compositor's model tap (city-renderer.md 11) ----
	// on (o.any()) = the module is made (once; it lives as long as the Scene, across device rebuilds) and configured; off =
	// none. False (why) when on and this program does not link server/src/render/landmarks/ (MakeModelsScene null).
	// live (ticket 5728): the options changed in a running game: the module keeps what it has made and hands the classes that
	// changed over (ModelsScene::configureLive).
	bool configureModels(const srvmodels::ModelsOptions& o, std::string& why, bool live = false);
	// ticket 5708: joins the model poll's job first (every caller outside the scene enters the module through here)
	srvmodels::ModelsScene* models()
	{
		joinModelsJob(ModelsPollJob::kAtOther, true);
		return m_models.get();
	}
	// ticket 5708: while the model poll's job is in flight, the failure seen at its last join (the fatal step runs right
	// after the poll that forked it: it must not join, or the job would gain nothing; a failure is acted on one poll later)
	bool modelsFailed(std::string& why) const
	{
		if(m_models && m_modelsJob.inFlight())
		{
			if(m_modelsFailedAtJoin)
				why = m_modelsFailWhy;
			return m_modelsFailedAtJoin;
		}
		return m_models && m_models->failed(why);
	}
	// ---- ticket 5708: the model module's poll as a frame job (srv_models_poll_job.h; research/08-performance/
	// server-models-frame-cost.md 6.2) ----
	// The host sets, before each PollScene of the live render loop, whether this poll may fork the module's poll as a job
	// (render_models_poll_job on, a pool with at least one worker, no recorder) and whether the job also runs the module's
	// library preparation (the prepare pass's idle, which the loop would call next with this budget: idleCall false = the
	// loop calls no idle this pass). Off (the default here: tools, scene tests, the offline player): the poll runs inline as
	// before 5708.
	void setModelsPollJob(bool allowed, bool idleCall, double budgetMs)
	{
		m_modelsJobAllowed = allowed;
		m_modelsJobIdleCall = idleCall;
		m_modelsJobIdleBudgetMs = budgetMs;
	}
	bool modelsPollJobInFlight() const { return m_modelsJob.inFlight(); }
	const ModelsPollJob::Counts& modelsPollJobCounts() const { return m_modelsJob.total; }
	// Joins the job in flight (nothing when none) at `site`: the poll's "changed" sets the scene dirty, an owed reset of the
	// module's splits is applied, the failure state is cached for modelsFailed; a job that threw is rethrown when rethrow.
	// True: a job was joined.
	bool joinModelsJob(int site, bool rethrow);
	// The host's drained feed batch: a kLoadBegin clears the model bits (the module's mode writer); ticket 5512: with
	// WonderPlacement on, the cities (kinds 4-6) and the plot table's changes for the wonder world
	void modelsFeed(const SrvFeed::Batch& b);
	// ---- epic 0431, ticket 4554: the trees (research/05-graphics-composition/trees.md 13) ----
	// The host's drained feed batch (every one, after fowFeed): the forest and jungle records.
	void forestFeed(const SrvFeed::Batch& b)
	{
		if(m_forest && m_forest->onBatch(b))
			m_dirty = true;
	}
	// null: render_forest=0, or this program does not link server/src/forest/ (then render_forest=1 is LOUD at init)
	SceneForest* forest() { return m_forest.get(); }
	// ---- epic 0528, ticket 4852: the server's farm fields (farm-fields-layout.md 13) ----
	// The host's drained feed batch (every one, beside forestFeed): the farm plots.
	void farmFeed(const SrvFeed::Batch& b)
	{
		if(m_roads)   // ticket 4934: the route bands (FixRoadLayout), from the same batches
			m_roads->onBatch(b);
		if(m_farm)
			m_farm->onBatch(b);
	}
	// ticket 4934: null when render_roadlayout=0 (or server/src/extras/ is not linked)
	srvextras::SceneRoads* roads() { return m_roads.get(); }
	// null: render_farmfields=0
	FarmFieldsProducer* farm() { return m_farm.get(); }
	// tests: a producer of the test's own making (replaces any), and the decal set the residency would get for a tap set
	void setFarm(std::unique_ptr<FarmFieldsProducer> f) { m_farm = std::move(f); }
	std::shared_ptr<const c5r::decal::DecalSet> decalsFor(const std::shared_ptr<const c5r::decal::DecalSet>& tap)
	{
		return composedDecals(tap);
	}
	// ---- ticket 0199 part 2: the ranged-attack arc (render_arc=1; arrows-and-path-line.md 13) ----
	// The host's drained feed batch (every one, after forestFeed): kUiMirror kind 1 (SpawnArrowEvent with x0, y0, x1, y1
	// from the proxy's wrapper) = a pending spawn, the batch's last one wins; kind 2 (RemoveAllArrowsEvent) and kLoadBegin
	// hide the arc and drop a pending spawn. Nothing with render_arc=0.
	void arcFeed(const SrvFeed::Batch& b);
	const SceneArcCounters& arcCounters() const { return m_arcC; }
	const c5r::arc::Arrow& arcArrow() const { return m_arc; }   // tests
	// epic 0301, issue 3911: decide()'s fog step (FowScene::admit with the scene's field, overlay source and pair) for the
	// offline player, which draws without decide() and passes the recorded clock value. server.exe does not call it.
	bool fowAdmit(const VPShellCamera& cam, double nowMs);

	// ---- epic 0301, issue 3903: the height field's file entry and the settle call ----
	// The file source of the height-field tap: c5h::readTap over a recorded C5HF payload, the camera block's grid checks of
	// tapPoll() when `cam` is given (its gridSeq against loadSeq: stale; its samples against the field's), then the field
	// kept and applied as tapPoll() does after a good copy. No section, no ack. Errors (nothing changed): readTap's,
	// Stale-as-BadLayout, BadLayout for the map size, NotFound when applyField fails (renderer not initialised or
	// setHeightField refused; logged).
	c5r::Status loadField(const uint8_t* c5hf, size_t bytes, uint32_t loadSeq, const VPShellCamera* cam = nullptr);
	// Runs the tile source until no bake is pending for this camera at target size w x h (ResidencySource::settle), at
	// most maxMs. No source (render_tiles=none) or the tap: settled at once (calls 0). out must not be null.
	c5r::Status settle(ID3D11DeviceContext* ctx, const SceneFrame& f, uint32_t w, uint32_t h, double maxMs, SettleResult* out);

	int64_t drawnTotal = 0, drawErrTotal = 0, staleTotal = 0, hiddenTotal = 0, camBlocksTotal = 0;
	int64_t tapLoads = 0, tapErrors = 0, fieldErrors = 0, tapRequests = 0;
	// issue 3704: frames drawn with / without an overlay, new pairs taken, copies whose matrix was derived (no EXE view),
	// EXE views that fit no copy, pairs refused by OverlayCopiesFromFrame
	int64_t ovlBoundFrames = 0, ovlNoneFrames = 0, ovlPairs = 0, ovlDerivedCopies = 0, ovlUnmatchedViews = 0, ovlBadPairs = 0;
	// ticket 0674: frames whose overlay was moved into the fog's camera window (c5r::fow::OverlayResampler), frames where that
	// move failed (drawn without the overlay, the mask still placed), frames in a camera window with no overlay to move
	int64_t ovlResampled = 0, ovlResampleFails = 0, ovlCamWinNoOverlay = 0;
	// ticket 0793: overlays offered to the history (OverlayResampler::remember), refused offers (no world box, a bad
	// window, a device error); the history's own counters are OverlayResampler::historyStats() (ovlHistory())
	int64_t ovlHistOffers = 0, ovlHistFails = 0;
	c5r::fow::OverlayHistoryStats ovlHistory() const { return m_ovlResample.historyStats(); }
	bool ovlHistoryOn() const { return m_ovlHistOn; }

	// issue 4105: true once a decal input could not install (the block comment above DecalFatalStep); why = the text
	bool decalFailed(std::string& why) const
	{
		if(m_decalFailed)
			why = m_decalFailWhy;
		return m_decalFailed;
	}
	const SceneDecalCounters& decalCounters() const { return m_dcount; }
	// issue 0364 (the scene bundle's decal member, format version 3): the decal tap's reader (null before the EXE's pid is
	// known or with render_decals=0); the recorder writes its set in force at the span's first frame (writeCurrentImage).
	const DecalTapReader* decalReader() const { return m_decalReader.get(); }
	// issue 0364: the offline player's decal input. The bundle's decals/load<NNNN>.dtap through the scene's reader (one
	// without a tap, made here when there is none: DecalTapReader(0)) and its file entry (loadImage: loadFile's checks on
	// bytes the player already checked against the manifest), then applied as decalPoll applies a polled set: the
	// residency's setDecals, and the generation's changes drained to the residency once it has a field (before it they
	// are dropped: the field's first bakes read the set in force). Errors: the reader's Status (nothing applied), or
	// NotFound / BadLayout with *why when there is no residency or setDecals refuses (a name the install and the mods'
	// folders do not hold).
	c5r::Status loadDecalImage(const uint8_t* image, size_t n, std::string* why);

	// ---- issue 4308: the shadow and the ice (the block comment above ShadowSource) ----
	bool shadowFailed(std::string& why) const
	{
		if(m_shFailed)
			why = m_shFailWhy;
		return m_shFailed;
	}
	bool iceFailed(std::string& why) const
	{
		if(m_iceFailed)
			why = m_iceFailWhy;
		return m_iceFailed;
	}
	// tests and the offline player: replace the sources (after init(); releaseDevice() drops the shadow source, the ice
	// source is kept); a source set here is never replaced by a tap reader
	void setShadowSource(std::unique_ptr<ShadowSource> s)
	{
		m_shSrc = std::move(s);
		m_shHave = false;
		m_shExternal = m_shSrc != nullptr;
	}
	void setIceSource(std::unique_ptr<IceSource> s)
	{
		m_iceSrc = std::move(s);
		m_iceExternal = m_iceSrc != nullptr;
		m_iceSrcGen = 0;
	}
	const c5r::terrain::Shadow& lastShadow() const { return m_lastShadow; }   // tests: what the last terrain draw bound
	bool lastShadowFrame(ShadowFrame& out) const                           // the triple the last draw bound (recorder)
	{
		if(m_lastShHave)
			out = m_lastShFrame;
		return m_lastShHave;
	}
	bool lastIceDrawn() const { return m_iceDrawnFrame; }                    // the ice was drawn in the last draw
	const c5r::ice::FrameStats& lastIceStats() const { return m_iceStats; }
	std::shared_ptr<const c5r::ice::Mesh> iceMesh() const { return m_iceMesh; }   // the mesh in the module (or null)
	uint32_t iceGeneration() const { return m_iceGen; }
	uint32_t iceLoadSeq() const { return m_iceLoadSeq; }
	const SceneShadowCounters& shadowCounters() const { return m_shc; }
	const SceneIceCounters& iceCounters() const { return m_icec; }

private:
	bool m_liveSameDevice = false;   // ticket 5670: inside applyLiveOptions's re-init on the same device
	double m_pollMs[kPpCount] = {};   // ticket 5226 (pollSplit)
	// issue 4308
	uint32_t exePid() const;
	void shadowPoll();
	void shadowFail(const std::string& why);
	void icePoll();
	void iceFail(const std::string& why);
	void iceApply();
	static void IceHook(void* user, ID3D11DeviceContext* ctx, ID3D11RenderTargetView* rtv, ID3D11DepthStencilView* dsv);
	std::unique_ptr<ShadowSource> m_shSrc;
	bool m_shExternal = false, m_shHave = false, m_shFailed = false, m_shOffLogged = false;
	ShadowFrame m_shFrame;
	uint32_t m_shPid = 0;
	int m_shLoggedState = -1;
	int64_t m_shWaitFrom = 0, m_shRefusedSeen = 0;
	LoadWaitClock m_shClock;   // ticket 0958: the Absent wait's time without load progress
	std::string m_shFailWhy, m_shLastBad;
	c5r::terrain::Shadow m_lastShadow;
	ShadowFrame m_lastShFrame;
	bool m_lastShHave = false;
	int m_shBoundSec = 0;
	SceneShadowCounters m_shc;
	c5r::ice::Renderer* m_ice = nullptr;
	bool m_iceReady = false;
	std::unique_ptr<IceSource> m_iceSrc;
	bool m_iceExternal = false, m_iceFailed = false, m_iceOffLogged = false;
	uint32_t m_icePid = 0, m_iceSrcGen = 0, m_iceGen = 0, m_iceLoadSeq = 0;
	int m_iceLoggedState = -1;
	int64_t m_iceWaitFrom = 0;
	LoadWaitClock m_iceClock;   // ticket 0958
	std::string m_iceFailWhy, m_iceLastErr;
	std::shared_ptr<const c5r::ice::Mesh> m_iceMesh;   // the last good mesh (re-applied on a new device)
	c5r::ice::FrameInputs m_iceIn;                     // this frame's inputs (IceHook)
	bool m_iceWanted = false, m_iceDrawnFrame = false;
	int m_iceDrawnSec = 0;
	c5r::ice::FrameStats m_iceStats;
	SceneIceCounters m_icec;
	ID3D11ShaderResourceView* m_iceWhite = nullptr;    // the terrain's fog-off FOW mask (visible) for the ice
	ID3D11ShaderResourceView* m_iceBlack = nullptr;    // and its fog-off cloud base

	// issue 4105: the decal tap's reader and its control block (state and fail reason, read under its seqlock)
	void decalPoll();
	void decalFail(const std::string& why);
	void decalCloseControl();
	std::unique_ptr<DecalTapReader> m_decalReader;
	uint32_t m_decalPid = 0;
	HANDLE m_decalCtlMap = nullptr;
	const VPShellDecalTapControl* m_decalCtl = nullptr;
	int64_t m_decalCtlNextOpen = 0, m_decalWaitFrom = 0;
	uint32_t m_decalLoggedState = 0xFFFFFFFFu, m_decalLoggedFail = 0xFFFFFFFFu;
	uint64_t m_decalRefusedSeen = 0;
	bool m_decalFailed = false, m_decalOffLogged = false, m_decalEverSet = false;
	std::string m_decalFailWhy;
	std::vector<DecalChange> m_decalChanges;
	SceneDecalCounters m_dcount;
	DecalBakeCounters m_decalPrev;   // the residency sources released so far (device rebuilds, the end)
	// ticket 0491's wait record (was a static map per Scene in srv_render_scene.cpp, moved here by 0958) and ticket 0958's
	// clocks: from the field, and from the EXE's first map scene of the load (with an overlay source)
	uint32_t m_decalPairGen0 = 0;     // the overlay pair's generation when the wait began (0: none)
	int64_t m_decalSceneFrom = 0;     // the qpc the EXE's first map scene of this load was seen (0: not yet)
	bool m_decalSlowNoted = false;    // the slow-load note of this wait was written
	bool m_decalHeldNoted = false;    // ticket 0958: the note that the load's progress holds the wait was written
	uint32_t m_decalCtlSeqSeen = 0;   // ticket 0958: the control block's seqlock word last seen (a change is a mark)
	double m_decalMarkMs = -1;        // ticket 0958: the newest mark of the decal tap itself
	LoadWaitClock m_decalClockField, m_decalClockScene;
	// ticket 0958: the EXE's reads as the load's progress (one handle for every wait; loadProgressMark samples them)
	double loadProgressMark(int64_t nowQpc, double ownMarkMs = -1);
	std::string loadProgressText(const LoadWaitClock& c) const;
	HANDLE m_loadProc = nullptr;
	uint32_t m_loadPid = 0;           // the pid m_loadProc belongs to (0: none)
	int m_loadSource = -1;            // -1: not read yet; 0: none (C5_RENDER_LOAD_PROGRESS_PID=0); 1: the EXE; 2: a test pid
	uint32_t m_loadTestPid = 0;
	int64_t m_loadSampleQpc = 0;
	bool m_loadOpenLogged = false;
	LoadProgress m_loadProg;
	void overlayPoll();
	std::unique_ptr<OverlaySource> m_ovl;
	OverlayFrame m_ovlFrame;
	bool m_ovlHave = false;
	bool m_ovlFailed = false;
	std::string m_ovlFailWhy, m_ovlLastBad;
	int m_ovlLoggedState = -1;
	int m_ovlBoundSec = 0;
	c5r::terrain::Overlay m_lastOverlay;
	c5r::terrain::Overlay m_boundOverlay;          // ticket 0674 (boundOverlay())
	c5r::fow::OverlayResampler m_ovlResample;      // ticket 0674: the overlay moved into the fog's camera window
	std::string m_ovlResampleLastErr;
	int m_ovlResampleSec = 0;
	// ticket 0793: the overlay's history (render_fow_overlay_history, read at init), the last refusal's text (LOUD once per
	// reason), the strips of the second filled whole / with a hole (the fog 1s line's ovl_hist / ovl_hole)
	bool m_ovlHistOn = true;
	std::string m_ovlHistLastErr;
	uint64_t m_ovlHistStripsMark = 0, m_ovlHistFilledMark = 0, m_ovlHistHolesMark = 0;
	FowScene m_fow;   // issue 3954
	std::unique_ptr<srvunits::SceneUnits> m_units;   // epic 0375, issue 4454 (null: render_units=0)
	std::unique_ptr<srvunits::ModeWriter> m_unitsMode;   // epic 0040, issue 4753 (on only while m_units)
	// ticket 5730 (setUnitsLive)
	srvunits::UnitHandOver m_unitsHand;
	bool m_unitsParked = false;     // m_units takes the feed only
	bool m_unitsOurs = true;        // this draw: the server draws the units' passes (always, without a switch)
	bool m_unitsOffDue = false;     // a switch off waits for the fights held now
	int64_t m_unitsHandSaid = 0;    // LOUD lines of a frame drawn by both or by neither
	// ticket 5731 (refuseUnits)
	bool m_unitsBitSeen = true;     // the server has had the unit bit since the scene was last unparked (true: never parked)
	bool m_unitsRefused = false, m_unitsRefusePark = false;   // the second: the next live step parks the scene
	std::function<void(const std::string&, const std::string&)> m_unitsRefusedSink;
	bool refuseUnits(const std::string& why, const std::string& detail);
	// ticket 5731 (setCombatLive): the trigger section the unit scene has, the one it is to have once the server has the units
	std::wstring m_triggersNow, m_triggersWant;
	enum LiveWait { kWaitNone = 0, kWaitUnitsOn, kWaitUnitsOff, kWaitShadowSlot, kWaitCombatOn, kWaitCombatOff };
	LiveWait m_liveWait = kWaitNone;   // what a switch of ServerUnits or ServerCombat waits for, since when, said LOUD
	int64_t m_liveWaitQpc = 0;
	bool m_liveWaitLoud = false;
	void liveWait(LiveWait w);
	void setTriggersLive(const std::wstring& section);
	void makeUnitsMode();           // the mode word's writer, made and attached once (off)
	void sampleUnitsLatch();
	void beginUnitsHand(bool on);
	void unitsHandText(char* out, size_t n) const;   // appended to the units' 1 s line and the mode totals
	bool unitsShadowSlotDropped() const;
	// ticket 0711 (J1): the frame-jobs pool and the units' job (declared after m_units, so destroyed before it: the job's
	// destructor joins it, R3); the fork of this frame (m_unitsForked until joinFrameJobs) and its frame, for draw()'s check
	// ticket 5554 (design 3 step 1, W5; declared before the pool and the jobs, so they outlive both): the modules a recorded
	// list's job enters, owned by the job from its fork to its join (R2): T the terrain renderer; E the arc (since 5804), the
	// fog scene and the path's models; M the extras, the forest and the terrain renderer. The render thread's entry points into them
	// call mayCall (raMay); a call while another thread's job owns the module is a violation (counted, LOUD, fatal in test
	// runs)
	FrameJobOwner m_ownTerrain{"terrain renderer"}, m_ownFog{"fog scene"}, m_ownPath{"path models"}, m_ownArc{"arc"},
	    m_ownExtras{"extras"}, m_ownForest{"forest"};
	std::unique_ptr<FrameJobs> m_jobs;
	FrameJob m_unitsJob{"units begin"};
	// ticket 5554: the three lists' jobs (T, M, E), forked at their record points and joined at their places (W1, W6)
	// (raJob(l) names them by list)
	FrameJob m_raJobT{"record ahead T"}, m_raJobM{"record ahead M"}, m_raJobE{"record ahead E"};
	FrameJob& raJob(SceneList l) { return l == kSceneListT ? m_raJobT : l == kSceneListM ? m_raJobM : m_raJobE; }
	bool m_unitsForked = false;
	int64_t m_unitsForkFrame = 0;
	double m_unitsForkNowMs = -1;
	bool m_unitsForkMismatchSaid = false;
	bool joinUnitsJob(bool rethrow, std::initializer_list<FrameJob*> help = {});   // true: a fork was joined here (ticket 5554: help, W4)
	int64_t m_drawHeadTicks = 0, m_drawMidTicks = 0;
	// ticket 0753 (J3): record ahead. m_raEndInline: the end's recording failed at FinishCommandList, so the place draws the
	// stage inline (A5); m_raEndTimed: the recorded particle draw wants its GPU timing around the list's execute
	// (FowScene::listTiming, A5: no query read on a deferred context)
	bool m_raOn = false, m_raDriverLists = false;
	bool m_raEndInline = false, m_raEndTimed = false;
	std::string m_raLastErr;
	// this draw's recording in the draw stage on the render thread's pass timer (QPC ticks; kept out of drawMidTicks). Ticket
	// 5554 (row S4): a recording adds its draw-stage time to a thread-local (RaPassDrawTicks) only on a thread with a pass timer;
	// the render thread reads its own as a window (the draw's head to the mid mark), so a list recorded by a worker counts
	// nothing here (its marks counted nothing either) and one run by the render thread at a join counts where it ran
	int64_t m_raRecordTicks = 0;
	int64_t m_raPassDraw0 = 0;     // ticket 5554: RaPassDrawTicks() at this draw's head
	double m_raExecFrameMs = 0;    // this draw's executes (every list), for exec_ms_max
	double m_raRecordFrameMs = 0;  // ticket 5553: this draw's recordings (every list), for record_ms_max
	SceneRecordAheadCounters m_rac;
	// ticket 5553 (design 3 step 0, W1; research/07 architect-2026-12-12-record-on-worker.md 4): one list each for T, M and
	// E, each on its own deferred context (made by init when on, released with the device), so that two lists may be
	// recorded at the same time on two threads. Ticket 5554 (step 1): recorded by the list's frame job (FinishCommandList
	// on the job's thread, W1) or on the render thread; the executes and the releases stay on the render thread at today's
	// places (A1). frameId: the frame recorded into the list (W6), checked at its execute against the frame drawn. Between
	// the fork and the join only the list's job touches its element
	struct RaList
	{
		ID3D11DeviceContext* ctx = nullptr;
		ID3D11CommandList* list = nullptr;
		int64_t frameId = 0;
		bool redraw = false;   // row S1: the recorded arc's or path's redraw request, set into m_dirty at the list's place
	};
	RaList m_ra[kSceneLists];
	// ticket 5554 (design 3 step 1, W8; pan-coherence.md 5.20.11 rows S2, S4): what one list's recording hands back to the
	// render thread, which sums it into m_rac and m_raLastErr (raCommit): at once in the render-thread arm, after the list's
	// join in the jobs arm. Written only by the recording (its job from the fork to the join); the shared sums are never
	// written from a job
	struct RaJobOut
	{
		bool recorded = false;   // the recording ran this draw (cleared by raCommit)
		bool made = false;       // FinishCommandList made the list
		HRESULT hr = S_OK;       // FinishCommandList's result when it did not
		int64_t ticks = 0;       // the recording's own time (QPC ticks, on whichever thread ran it)
	};
	RaJobOut m_raOut[kSceneLists];
	LogCollector m_raLog[kSceneLists];   // W8: a job's RNote / RLog lines, written after its join in their order
	bool m_raJobs = false;               // resolved at init (W9): the lists are frame jobs
	unsigned m_raJobLists = 0;           // which (bits 1 << kSceneList*; render_test_record_ahead_jobs_lists)
	bool raIsJob(SceneList l) const { return m_raJobs && (m_raJobLists & (1u << l)) != 0; }
	// TEST ONLY (ticket 5554, environment, taken at init with record ahead on and render_test_record_ahead_always=1, LOUD):
	// C5_RENDER_TEST_RECORD_AHEAD_JOBS_LOG=1: each recording writes three numbered lines and the render thread one line at each
	// list's join before its lines are written (the log-order test); C5_RENDER_TEST_RECORD_AHEAD_JOBS_THROW=<t, m, e letters>:
	// the named lists' recordings throw (the W7 test)
	bool m_raTestJobLog = false;
	unsigned m_raTestThrow = 0;   // bits 1 << kSceneList*
	DWORD m_renderThread = 0;     // the thread that runs draw() (the TEST lines say which thread recorded)
	// ticket 5554: the list's recording: forked as its job (the jobs arm), or run here and committed at once
	void raRun(SceneList l, const std::function<void()>& body, std::initializer_list<FrameJobOwner*> owners);
	// At the list's place (before raTake): joins its job, the named jobs helped while it would wait (W4); then the job's lines
	// (W8), the pool's lines and the hand-back (raCommit); a job that threw is rethrown here (W7) when rethrow
	void raJoin(SceneList l, std::initializer_list<FrameJob*> help, bool rethrow);
	void raJoinAll();   // the end guard and the clean-up paths: every list's job joined (no rethrow) before any release (W6)
	void raCommit(SceneList l);   // the render thread: the hand-back into the counters (S2, S4)
	void raTestBody(SceneList l);   // the TEST seams inside a recording (log lines, throw)
	// the render thread's entry points into a module a list's job may own (W5): FrameJobOwner::mayCall
	bool raMay(const FrameJobOwner& o, const char* what) const { return o.mayCall(what); }
	// ticket 5554: the fog inputs the models' pass reads (modelsFrameTextures), taken right after the fog's beforeWorld, so
	// that the render thread does not enter the fog scene while E's job owns it (pan-coherence.md 5.20.11 row E1: no writer
	// after beforeWorld, the same values)
	FowTerrainInputs m_drawFog;
	// ticket 5554 (W5): the fog view for a stage drawn inline after the record point: the record point's (m_raIn.fog) in a
	// draw that recorded (E's job may own the fog scene), else the fog scene's own (mayCall first)
	FowView fogViewHere(const char* what) const;
	// W2: what the lists read, taken as values on the render thread at the record point (pan-coherence.md 5.20.10): the
	// frame (camera, clock, id), the terrain camera, the targets, the fog view (state, plot states, table size, generation,
	// FOWAnim) and the path's depth decision. T's Options with the predicted shadow map are recordTerrain's copy; M takes
	// the Options as they are after the shadow step, at its own record point after the terrain's place
	struct RaInputs
	{
		SceneFrame f;
		c5r::terrain::Camera cam;
		FowView fog;
		ScenePathDepth depth;
		ID3D11RenderTargetView* rtv = nullptr;
		ID3D11DepthStencilView* dsv = nullptr;
		uint32_t w = 0, h = 0;
	};
	RaInputs m_raIn;
	bool m_raRecording = false;   // this draw passed the record point's test: its lists are recorded (W8: inline counts)
	int64_t m_raTestFrameSkew = 0;   // TEST ONLY (C5_RENDER_TEST_RECORD_AHEAD_FRAME_SKEW, with render_test_record_ahead_always)
	// The record point (before unitShadowStep): takes the values, then records (or, ticket 5554, forks) T and E
	void recordAhead(ID3D11RenderTargetView* rtv, ID3D11DepthStencilView* dsv, uint32_t w, uint32_t h, const SceneFrame& f,
	                 const c5r::terrain::Camera& cam, const c5r::terrain::Options& op);
	// T, with the Options the shadow step will produce (m_raShadowPredicted, held by a reference until T's place: row T4);
	// checked after the step (raCheckPrediction), else T is dropped and drawn inline. false: the terrain draw failed (when
	// recorded on the render thread; T's job is read at its place)
	bool recordTerrain(const c5r::terrain::Options& op);
	// M, after the terrain's place (W1: the trees' Screen Overlay reads the terrain draw's LOD of the frame and its scratch,
	// pan-coherence.md 5.20.3), with the Options after the shadow step (no prediction)
	void recordMiddle(const c5r::terrain::Options& op);
	void recordDrawEnd();   // E
	c5r::Status m_raTerrainDs = c5r::Status::Ok();
	c5r::terrain::FrameStats m_raTerrainFs;
	ID3D11ShaderResourceView* m_raShadowPredicted = nullptr;   // AddRef'ed while T's list may hold it (row T4)
	bool raPredictShadow(const c5r::terrain::Options& op, ID3D11ShaderResourceView*& srv) const;
	void raCheckPrediction(const c5r::terrain::Options& op, int64_t frameId);
	void raReleasePrediction();
	bool raFinish(SceneList l);   // on the recording's thread: FinishCommandList on the list's context, the frame id stamped, RaJobOut
	void raAbort(SceneList l);                      // a stage threw while recording: the partial recording discarded
	// At a list's place: true = the list is this frame's, the caller executes and releases it; false = no list or a frame-id
	// mismatch (W6: LOUD, counted, fatal while the owner checks are, the list released): the caller draws the stage inline
	bool raTake(SceneList l, int64_t frameId, const char* what);
	void raRecorded(SceneList l, int64_t ticks);   // W8: a list's recording time
	void raExecuted(int64_t q0);                   // an execute's time
	void raDrop(SceneList l);                      // a recorded list whose place the draw did not reach (counted)
	void drawEnd(ID3D11DeviceContext* ctx, ID3D11RenderTargetView* rtv, ID3D11DepthStencilView* dsv, uint32_t w, uint32_t h,
	             const SceneFrame& f);
	void dropRecorded();   // every recorded list whose place the draw did not reach (counted), and the prediction's reference
	void unitsModeFeed(const SrvFeed::Batch& b);
	void unitsModeOn();
	void unitsModeOff();
	// epic 0042, ticket 4785: the units' shadow (srv_unit_shadow.h), made at the first frame that wants it on this device
	std::unique_ptr<UnitShadow> m_unitShadow;
	bool m_unitShadowTried = false;
	bool unitShadowStep(ID3D11DeviceContext* ctx, const SceneFrame& f, c5r::terrain::Options& op);   // true: units begun
	void unitShadowReadiness();
	struct UnitShadowCounters
	{
		int64_t mergedFrames = 0, mergedQ1 = 0, flagFrames = 0, notMerged = 0, maskFails = 0;
		int64_t mergedSec = 0;
		std::string lastWhy;
	} m_usc;
	// epic 0561, ticket 4875: the model module (null: render_cities=0 and render_landmarks=0, or not linked)
	std::unique_ptr<srvmodels::ModelsScene> m_models;
	// ticket 5708: the module's poll as a frame job (declared after m_models and after the pool, so destroyed before both: a
	// job in flight is joined by its destructor, R3) and its state. m_modelsJobAllowed etc.: setModelsPollJob's, for the next
	// poll only. m_modelsIdleTaken: the job forked by this pass runs the library preparation that Scene::idle would run next
	// (skipped there once). m_modelsResetOwed: resetPollSplit came while the job was in flight (applied after its join).
	ModelsPollJob m_modelsJob;
	bool m_modelsJobAllowed = false, m_modelsJobIdleCall = false;
	double m_modelsJobIdleBudgetMs = 0;
	bool m_modelsIdleTaken = false, m_modelsResetOwed = false;
	bool m_modelsFailedAtJoin = false;
	bool m_modelsJobSaid = false;
	std::string m_modelsFailWhy;
	void modelsPollStep();
	srvmodels::ModelsScene* modelsJoined(int site = ModelsPollJob::kAtOther)
	{
		joinModelsJob(site, true);
		return m_models.get();
	}
	// ticket 5512: [Extras] WonderPlacement's world (landmarks/srv_wonder_place.h), built by wonderWorldPoll (each poll,
	// only when on and something changed) and handed to the model module; nothing of it runs with the extra off
	void wonderWorldPoll();
	bool m_wonderOn = false, m_wonderDirty = false, m_wonderGridSaid = false;
	std::vector<srvwonders::City> m_wonderCities;
	uint32_t m_wonderLoadSeq = 0, m_wonderPlotGen = 0, m_wonderSaidLoad = 0xFFFFFFFFu;
	uint64_t m_wonderGen = 0, m_wonderCityNoXY = 0;
	std::shared_ptr<FowPlotTable> m_wonderTable;
	srvmodels::FrameTextures modelsFrameTextures() const;
	// ticket 4882: this frame's camera and fog placement for the model records (set in draw(), read by the passes)
	srvmodels::FrameTextures m_modelsCam;
	// epic 0431, ticket 4554: the trees (null: render_forest=0); made once, kept across device rebuilds (records, layouts)
	std::unique_ptr<SceneForest> m_forest;
	// epic 0528, ticket 4852: the farm fields (null: render_farmfields=0); made once, its worker kept across device rebuilds
	std::unique_ptr<FarmFieldsProducer> m_farm;
	// ticket 4853: the farm footprint version last handed to CutOverlaySlot() (srv_cut_tap.h), and how often
	uint64_t m_farmCutSeen = 0;   // the producer's version before its first footprint
	int64_t m_farmCutSets = 0;
	// the decal set the residency gets: the tap's with the server's farm fields (FarmFieldsProducer::composeDecals, the
	// tap's own farm records dropped) and the forest's Tree_Shadow decals (SceneForest::composeDecals)
	std::shared_ptr<const c5r::decal::DecalSet> composedDecals(const std::shared_ptr<const c5r::decal::DecalSet>& tap)
	{   // ticket 4934: roads -> farm -> (5175: the fields' priority cap) -> forest (the roads' set drops the tap's route curves first)
		const std::shared_ptr<const c5r::decal::DecalSet> withRoads = m_roads && tap ? m_roads->composeDecals(tap) : tap;
		const std::shared_ptr<const c5r::decal::DecalSet> withFarms = m_farm && withRoads ? m_farm->composeDecals(withRoads) : withRoads;
		const std::shared_ptr<const c5r::decal::DecalSet> capped = m_fieldCap.apply(withFarms);   // the input itself when off
		// ticket 5885: the moved wonders' painted ground (landmarks/srv_wonder_ground.h); the input itself without a move
		const std::shared_ptr<const c5r::decal::DecalSet> grounds = m_wground.apply(capped);
		return m_forest && grounds ? m_forest->composeDecals(grounds) : grounds;
	}
	// ticket 5885: [Extras] WonderPlacement's ground stage, its moves (wonderGroundPoll, from the model layer's snapshot) and
	// the moved rectangles the residency was last told of
	srvwonders::WonderGroundStage m_wground;
	uint64_t m_wgroundSeen = 0;                       // the snapshot version in the stage (0: none)
	std::vector<srvwonders::MovedGround> m_wgroundRaised;
	uint32_t m_wgroundGen = 0;
	int64_t m_wgroundChanges = 0, m_wgroundTiles = 0;
	void wonderGroundPoll();
public:
	const srvwonders::WonderGroundStage& wonderGround() const { return m_wground; }   // tests: the stage's counters
	// tests: the moves as the model layer would publish them (wonderGroundPoll's own source is the model module); null = none
	void setWonderMovesForTest(std::shared_ptr<const srvwonders::WonderMoves> m) { m_wgroundTest = std::move(m); m_wgroundTestSet = true; }
private:
	std::shared_ptr<const srvwonders::WonderMoves> m_wgroundTest;
	bool m_wgroundTestSet = false;
	// ticket 5887: [Extras] WonderPlacement's tree clearing (landmarks/srv_wonder_cut.h): from the same snapshot and the plot
	// table wonderWorldPoll handed over last, the masks CutOverlaySlot() takes beside the roads' (wonderCutPoll)
	std::shared_ptr<const srvwonders::World> m_wonderWorldLast;
	uint64_t m_wcutSeenVer = 0, m_wcutSeenWorld = 0, m_wcutHash = 0, m_wcutGen = 0;
	bool m_wcutSet = false;
	int64_t m_wcutBuilds = 0, m_wcutSets = 0, m_wcutCensus = 0;
	srvwonders::WonderCutStats m_wcutLast;
	void wonderCutPoll();
	void wonderCutDrop(const char* why);
public:
	const srvwonders::WonderCutStats& wonderCut() const { return m_wcutLast; }   // tests: the last build's counters
	// tests: the plot table as wonderWorldPoll would hand it over (with WonderPlacement off it hands none)
	void setWonderWorldForTest(std::shared_ptr<const srvwonders::World> w) { m_wonderWorldLast = std::move(w); }
private:
	// ticket 5175: [Extras] FixFieldsOverRoads (SceneOptions::farmFieldsUnderRoutes), set by init; its cache keeps one set
	FieldPriorityCap m_fieldCap;
public:
	const FieldPriorityCap& fieldCap() const { return m_fieldCap; }   // tests: the cap's counters
	void setFieldsUnderRoutes(bool on) { m_fieldCap.setOn(on); }       // tests (init sets it from SceneOptions)
private:
	void forestDecalPoll();   // the forest's decal changes: the composed set to the residency, then the change (P13)
	void farmDecalPoll();     // ticket 4852: the farm producer's finished production and changes, as forestDecalPoll
	// ticket 4934: FixRoadLayout's producer (null: render_roadlayout=0); made once, its worker kept across device rebuilds
	std::unique_ptr<srvextras::SceneRoads> m_roads;
	uint64_t m_roadsCutSeen = 0;
	void roadsDecalPoll();    // its finished production and changes, as farmDecalPoll
	// ticket 4934 W1 (extras.md X3.9a): decalPoll held a new tap set from the residency (and its changes in the reader's
	// queue) while the roads' compose of it ran on the producer's worker; the set goes in when the compose does
	bool m_decalRoadsHeld = false;
	bool roadsHoldTap(const std::shared_ptr<const c5r::decal::DecalSet>& cur) { return srvextras::RoadsHoldTap(m_roads.get(), cur); }
	// epic 0454, ticket 4938: the extras (null: no extra in effect, or server/src/extras/ not linked); made once by
	// configureExtras, kept across device rebuilds
	std::unique_ptr<srvextras::SceneExtras> m_extras;
	bool m_extrasConfigured = false;
	// ticket 5553 (W2): the fog view as a value (the record point's for a recorded list, FowScene::view at the place inline)
	void extrasDraw(ID3D11DeviceContext* ctx, ID3D11RenderTargetView* rtv, ID3D11DepthStencilView* dsv, uint32_t w, uint32_t h,
	                const SceneFrame& f, const FowView& fog);
	// ticket 0199 part 2: the arc (m_arcR null: render_arc=0 or its start failed)
	// ticket 5729: files = the open index of the install (null: not open), read for the arc's settings the first time
	void arcInit(ID3D11Device* dev, const SceneOptions& o, const c5r::gamefs::GameFiles* files);
	// ticket 5801 (live-options.md 6.16): what the two passes need, made on either thread: at a start by arcInit and pathInit
	// on the render thread, at a switch in the running game by an OverlayJob on the live worker. arcTake, pathTake: the
	// render thread's part, one assignment each.
	struct OverlayMade
	{
		bool settingsRead = false;   // the arc's settings were read here
		c5r::arc::Settings settings;
		std::unique_ptr<c5r::arc::Renderer> arc;                  // null: not made (lines say why)
		std::unique_ptr<c5r::pathmodels::PathModels> pathModels;  // null: the ones given were used, or they did not load
		std::unique_ptr<c5r::pathmodels::PathRenderer> path;      // null: not made
		std::vector<std::string> lines;                           // for the log, in order
	};
	static void makeArc(ID3D11Device* dev, const std::wstring& exe, const std::wstring& install, const c5r::gamefs::GameFiles* files,
	                    bool readSettings, OverlayMade& out);
	static void makePath(ID3D11Device* dev, const std::wstring& exe, const std::wstring& install, const c5r::gamefs::GameFiles* files,
	                     const c5r::pathmodels::PathModels* models, OverlayMade& out);
	struct OverlayJob;
	std::vector<std::shared_ptr<OverlayJob>> m_ovlJobs;   // posted and not taken, in order
	bool overlayOnItsWay(bool arc) const;
	void overlaysPoll();                                  // poll(): what the worker has made comes into force
	void arcTake(OverlayMade& m);
	void pathTake(OverlayMade& m);
	std::shared_ptr<LiveWorker> m_liveWorker{std::make_shared<LiveWorker>()};   // no thread before its first job
	// ticket 5729: the arc and the path switched in the running game; the ready bits for the proxy (VPShellOverlay)
	void overlaysLive(ID3D11Device* dev, const SceneOptions& next, const SceneLiveChange& ch, std::string& done);
	void publishOverlays(bool made);
	enum { kOverlayErrRow = 3 };
	bool m_arcOn = false, m_pathOn = false;       // the pass runs: the option, or it was switched once in the running game
	bool m_arcKept = false, m_pathKept = false;   // switched once: the pass stays for the rest of the session
	int m_arcErrRow = 0, m_pathErrRow = 0;        // draws that failed one after another (written by the job that draws)
	uint32_t m_ovlBits = 0, m_ovlGen = 0;         // as published
	// true: the next frame is wanted (the arc grows); ticket 5553 (row S1): handed back as a value, the caller sets m_dirty
	bool arcDraw(ID3D11DeviceContext* ctx, ID3D11RenderTargetView* rtv, ID3D11DepthStencilView* dsv, uint32_t w, uint32_t h,
	             const SceneFrame& f);
	std::unique_ptr<c5r::arc::Renderer> m_arcR;
	c5r::arc::Arrow m_arc;
	bool m_arcSettingsRead = false;
	bool m_arcPending = false;
	int32_t m_arcPend[4] = {};
	double m_arcLastMs = -1;
	SceneArcCounters m_arcC;
	std::string m_arcLastErr;
	// ticket 0300 part 2: the move-order path (m_pathR null: render_path=0 or its start failed)
	void pathInit(ID3D11Device* dev, const SceneOptions& o, const c5r::gamefs::GameFiles* files);
	// ticket 5553 (W2): the fog view and the depth decision as values (pathSaveDepth's and the record point's)
	// true: the next frame is wanted (the destination ring turns; row S1, as arcDraw)
	bool pathDraw(ID3D11DeviceContext* ctx, ID3D11RenderTargetView* rtv, ID3D11DepthStencilView* dsv, uint32_t w, uint32_t h,
	              const SceneFrame& f, const FowView& fog, const ScenePathDepth& depth);
	void pathFail(int64_t& counter, const char* what, const c5r::Status& st, int64_t frameId);
	// The scene's depth before the trees and the units (path-models.md 7.4: stock's path is not hidden by trees): copied
	// into m_pathDepth when a path is shown, and bound by pathDraw instead of the scene's depth. Released with the device.
	// Ticket 5553 (W2): only the copy, with the decision given (pathDepthAtPlace inline, the record point's for M's list)
	void pathSaveDepth(ID3D11DeviceContext* ctx, ID3D11DepthStencilView* dsv, const ScenePathDepth& depth);
	// ticket 0753 (J3): the copy's decision and its texture without the copy; a recorded pathDraw needs the decision before
	// the copy's place, so record ahead takes it at the record point (m_pathDepthAhead) and the copy stays at its place
	ScenePathDepth pathDepthPrepare(ID3D11DepthStencilView* dsv);
	// inline at the middle's place: the decision (unless the record point took it this draw), then the copy
	void pathDepthAtPlace(ID3D11DeviceContext* ctx, ID3D11DepthStencilView* dsv);
	ID3D11Texture2D* m_pathDepthTex = nullptr;
	ID3D11DepthStencilView* m_pathDepth = nullptr;
	ScenePathDepth m_pathDepthPick;   // this draw's decision (render thread; the lists hold m_raIn.depth, its copy)
	bool m_pathDepthAhead = false;    // ticket 0753: m_pathDepthPick was decided by record ahead this frame
	int m_pathPlacedLogs = 0;
	std::unique_ptr<c5r::pathmodels::PathModels> m_pathM;     // kept across a device rebuild (CPU data)
	std::unique_ptr<c5r::pathmodels::PathRenderer> m_pathR;
	struct PathNodeIn { int16_t x, y, turn; bool embark; };
	std::vector<PathNodeIn> m_pathAsm;      // the update being assembled
	uint32_t m_pathAsmUpdate = 0, m_pathAsmCount = 0;
	std::vector<PathNodeIn> m_pathNodes;    // the last whole path
	uint32_t m_pathBits = 0;                // its common bits (tested, attack of the last node; for an empty path the cursor's)
	int16_t m_pathMouseX = -1, m_pathMouseY = -1;
	bool m_pathShown = false, m_pathChanged = false;
	std::vector<c5r::pathmodels::Instance> m_pathInst;
	double m_pathClock = 0, m_pathLastMs = -1;
	ScenePathCounters m_pathC;
	std::string m_pathLastErr;
public:
	const ScenePathCounters& pathCounters() const { return m_pathC; }
	// The host's drained feed batch (every one, after arcFeed): kUiMirror kind 8 (the path's nodes with the EXE's tests),
	// kind 4 (DisplayMovementIndicator's show / hide), kLoadBegin (both cleared). Nothing with render_path=0.
	void pathFeed(const SrvFeed::Batch& b);
private:

	bool applyField(uint32_t tilePlots);
	// Ticket 5701: with SceneOptions::factor2Grid, one grid draw per LOD level (0..kMaxLodLevel) into a small target of its
	// own, so that the first grid draw's one-time costs (the grid VS's compile, each level's triangle list, the driver's
	// first use; about 47 ms, terrain-surface.md 16.4) are paid before the first frame shown: after each field (applyField,
	// on the immediate context: the render thread's own) and at a live switch on (applyLiveOptions, on its context).
	// Nothing of the frame's state changes (fixed levels, no GPU timing query, no stats, its own depth buffer). One line per
	// call with the time; a failure is LOUD and leaves the grid to its first frame (one slow frame, as before 5701).
	void warmFactor2Grid(ID3D11DeviceContext* ctx, const char* why);
	uint32_t wantTilePlots() const;
	void tapPoll();
	void writeTapAck(uint32_t loadSeq, uint32_t copySeq, int32_t result);

	HANDLE m_section = nullptr;
	std::wstring m_sectionName;   // ticket 0657: attach's name (the farm producer makes <name>.Farm beside it)
	VPShellHeader* m_hdr = nullptr;
	ID3D11Device* m_dev = nullptr;
	SceneOptions m_opt;
	c5r::terrain::Renderer* m_r = nullptr;
	bool m_rInit = false;
	std::unique_ptr<ExeCacheTap> m_tap;
	std::unique_ptr<ResidencySource> m_res;   // issue 3308: render_tiles=bake
	int64_t m_tapPrev[5] = {};   // cache opened / missing / refused, manifest errors, plots changed of released sources
	// issue 3308: the residency's totals of released sources (device rebuilds) and the source failures
	int64_t m_resPrev[6] = {};   // bakes, rebakes, failures, gray frames, gray frames after the bake-ahead, plots changed
	int64_t m_sourceFailures = 0;
	void releaseSource();
	int64_t m_plotsChangedNoSource = 0;
	c5r::heightfield::HeightGrid m_grid;   // kept: a tile-size change and a device rebuild rebuild the tiles from it
	bool m_haveGrid = false, m_haveField = false;
	uint32_t m_fieldTilePlots = 0, m_fieldLoadSeq = 0;
	// camera
	VPShellCamera m_cam = {};
	bool m_haveCam = false;
	uint32_t m_lastCamSeq = 0;
	int64_t m_lastDrawnStamp = -1, m_lastPc = -1;
	// ticket 5806: the strategic view's frame decide() read now (-1: none); the newest one closed; the stretch, for its line
	int64_t m_notMapStamp = -1, m_unseenStamp = -1;
	int64_t m_unseenN = 0, m_unseenFirst = 0;
	double m_unseenMs = 0, m_unseenMaxMs = 0;
	void unseenLine();
	void handFog();   // the fog's plot states and plot table to the units, before a frame's begin
	int64_t m_fieldHoldFrame = 0;   // ticket 0691 (cand4): the camera frame decide() refused for the field (0: none)
	bool m_dirty = false;
	int m_state = -1;
	// tap
	bool m_tapAckedAny = false;
	uint32_t m_tapAcked = 0, m_tapAckedCopy = 0;
	bool m_tapRequested = false;
	uint32_t m_tapRequestLoad = 0, m_tapRequestCopy = 0;
	int32_t m_tapLastResult = 0;
	uint32_t m_tapLoggedState = 0xFFFFFFFFu;
	// per second
	int m_drawnSec = 0, m_drawErrSec = 0, m_staleSec = 0, m_hiddenSec = 0, m_blocksSec = 0;
	double m_gpuSumSec = 0, m_gpuMaxSec = 0, m_cpuSumSec = 0;
	int m_gpuNSec = 0;
	c5r::terrain::FrameStats m_lastStats;
	WaterScene m_water;   // issue 3607: the tap reader and the water module
	void (*m_fieldSink)(void*, uint32_t, const uint8_t*, size_t) = nullptr;   // epic 0301, issue 3904
	void* m_fieldSinkCtx = nullptr;
	bool (*m_nextLoad)(SceneOptions&) = nullptr;   // ticket 5732 (setNextLoad)
	void farmInit(const SceneOptions& o);
	bool m_farmRejoin = false;   // ticket 5732: a load dropped the farm producer and its decals are not out of every tile yet
	void farmRejoinStep();
	std::string m_lastDrawError;
	int m_gridFrameLogged = -1;   // ticket 5701: the last frame kind logged with the key on (1 grid, 0 tessellated, -1 none)
	// epic 0465, ticket 4907: live terrain (srv_liveterrain_scene.cpp; called by poll() in the residency's block)
	void liveTerrainStep();
	std::unique_ptr<liveterrain::LiveTerrain> m_live;
	bool m_liveTried = false, m_liveHaveLoad = false, m_liveTableWaitNoted = false;
	uint32_t m_liveLoad = 0, m_liveTableGen = 0;
	int64_t m_livePlotsSeen = 0;
	std::unique_ptr<liveterrain::Replay> m_liveReplay;   // the offline player's (render_live_terrain_journal)
	std::vector<liveterrain::FrameGen> m_liveReplayFrames;
	std::unique_ptr<liveterrain::ExeLink> m_liveExe;   // ticket 4905's EXE field target of the current load
	// ticket 4909 (srv_liveterrain_scene.cpp, live-terrain.md 8.14): the live apply's region path. A change is applied in
	// two steps: the EXE write and the window into m_grid on the render thread, the height pages the window reaches built
	// on a worker from m_grid (read only while the job runs: tapPoll joins it before a new load's field replaces m_grid),
	// then at a later poll the pages uploaded and the region updates of the terrain, the residency, the water and the
	// trees. applyFieldRegion is that last step (false: why; the caller re-applies the whole field, LOUD).
	std::unique_ptr<liveterrain::ApplyJob, liveterrain::ApplyJobDelete> m_liveJob;
	bool m_liveRegionTried = false, m_liveRegion = true, m_liveAsync = true;
	bool applyFieldRegion(const std::vector<c5r::terrain::SampleRect>& rects, const std::vector<c5r::bake::HeightPage>* built,
	                      std::string& why, std::string& line);
	void liveTerrainFinish(bool discard);   // the pending job's last step (discard: a new load; joins the worker)
	void liveTerrainJoin();                 // tapPoll, before m_grid is replaced
public:
	const liveterrain::LiveTerrain* liveTerrain() const { return m_live.get(); }   // null: off (tests, the totals)
	// The offline player: the bundle's journal (render_config render_live_terrain_journal), after the load's field is in;
	// then before each frame's poll() the field generation the live server drew at that frame (the journal's jobs run
	// through the producer, each written window's hash checked; a mismatch is an error, never a tolerance). Errors:
	// DecodeSpanText's (BadLayout), no field yet (NotFound), the Replay's.
	c5r::Status liveTerrainReplayInit(const std::string& journalText);
	c5r::Status liveTerrainReplayTo(int64_t frameId, uint32_t* generation = nullptr);
};

}  // namespace srvrender
