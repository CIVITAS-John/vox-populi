// srv_minimap.h - the server's minimap on the product path (epic 0377, ticket 5203; research/05-graphics-composition/
// minimap-server.md section 4). Written 2026-12-01 for this repository (GPL-3.0-or-later).
//
// server.cfg render_minimap=1 (the proxy writes it with [Renderer] ServerMinimap = 1 and ServerRenderer = 1). On the render
// thread, after every drain and the polls, MinimapPass::tick fills c5r::minimap::Inputs from what the server already has:
//   - the plot table (SrvFeed::CopyPlots, the live feed; at a new snapshot and at changed plots) -> terrain class, mountain,
//     explored (the active team's fog bit 0), owner on land, river edges (minimap-server.md 3.1);
//   - the player rows of the drains (PlayerRecord::colour = the PlayerColors row id) and the game database copy
//     (SrvFeed::GetUnitDatabase; PlayerColors and Colors) -> colour A and B per player, (int)(float32 x 255), a city-state's
//     two swapped (2.1);
//   - the city events (kinds 4-6, a[3] = the city's x, y since ticket 5203) -> the city list in the EXE's own order rule
//     (2.5: a new city appended, a captured one recoloured in place, a destroyed one replaced by the last entry);
//   - the main section: VPShellMinimap (the broadcast's size and paddingX; the drawn width = width - 2 paddingX) and the
//     proxy's part of VPShellMinimapLive (the EXE's explored box of the active slot as ticket 0727 reads it, its boxGen and
//     load generation): the view follows the EXE's box, so the picture shows what a click selects (route (a));
//   - the camera block: the grid offsets and size (MinimapFillMap, 4.11), and the frame's ground corners per view (2.6; groundCorners at
//     the water height kMinimapWaterZ [I]).
// It draws on change (FR2: c5r::minimap's cached levels) and writes rgba() into the older of TWO shared textures
// (R8G8B8A8_TYPELESS at the broadcast's size, keyed mutex, NT handle, named by VPSHELL_MMLIVE_TEXTURE_FMT), then publishes
// it as the newest in the block's server part with the picture's sequence, boxGen and load generation; the compositor
// copies it into the EXE's minimap texture (shell/composite/minimap_copy.cpp part 3).
// Ticket 5207 closed 5204's gaps: the polar ice (the scene's ice tap mesh, meshes()), the River mesh (the water tap's river
// records, meshes(); the stand-in quads only while no tap image is there), notification pings and the selected-unit dot
// (the feed's kinds kMinimapUnitSelect / kMinimapPing from the DLL's two calls, now consumer "both"; c5r::minimap::DotList
// keeps the EXE's dot clock).
// Failure: the textures not found in the install or the shared textures not made: one LOUD line, state FAILED (the
// compositor never goes LIVE, the proxy keeps the EXE's own minimap: the stock picture, D118 needs no report here).
#pragma once
#include <stdint.h>
#include <memory>
#include <string>
#include <vector>

struct ID3D11Device;
struct ID3D11DeviceContext;
struct VPShellHeader;
struct VPShellCamera;
namespace SrvFeed { struct Batch; struct PlotRecord; struct PlayerRecord; }
namespace c5r { namespace minimap { struct Inputs; struct PlayerColours; struct MapInfo; struct Vec2; struct ShoreEdge; } }
namespace c5r { namespace ice { struct Mesh; } }

namespace srvrender {

struct WaterTapRecordCopy;
namespace liveterrain { struct Journal; class LiveTerrain; }   // srv_liveterrain.h (ticket 5946)

// Ticket 5207: the polar ice mesh of the ice tap (c5r::ice::Mesh: VB stride 8 with an R16G16_SNORM position in [-1, 1]
// over the mesh's box Ice+0xFF1C, R16 indices, the chunks' triangles from their start index and base vertex) as world
// triangles for layer 5 (minimap-server.md 2.3; 5202's mkstate.py rule). False with `why` on a mesh that does not hold
// together (out cleared). Exposed for the scene-bundle test.
bool MinimapIceTriangles(const c5r::ice::Mesh& m, std::vector<c5r::minimap::Vec2>* out, std::string* why);
// Ticket 5207: the River system's mesh of the water tap (the river records: VB stride >= 8 with world x, y as the first
// two floats, R32 or R16 indices, the draws' triangle lists; water-system.md 9.2) as world triangles for layer 6. False
// with `why` when a river draw does not hold together (out cleared); no river record: true and an empty list.
bool MinimapRiverTriangles(const std::vector<WaterTapRecordCopy>& recs, std::vector<c5r::minimap::Vec2>* out, std::string* why);

// Ticket 5207: the DLL's minimap calls, handed over by server/src/remote/srv_remote_objects.cpp before it forwards them
// to the EXE (any thread; queued under a lock, read by the next tick; off, the newest calls only: ticket 5729).
// GameplayMinimapUnitSelect(x, y): kind kMinimapDotUnitSelect (the white dot, id 0); GameplayMinimapNotification(x, y,
// id): kind kMinimapDotPing (a yellow ping of that id). minimap-server.md 2.5.
enum { kMinimapDotUnitSelect = 1, kMinimapDotPing = 2 };
void MinimapDotCall(int kind, int x, int y, int id);

const float kMinimapWaterZ = 10.1167f;   // the grid's water height (minimap-server.md 2.6, the huge save) [I: not read per map]

// Ticket 5472 (minimap-server.md section 7): the EXE-side whole-map fog override as the fog scene holds it (ticket 0865,
// FowScene::exeOverrideMask: InGame Editor+'s Glance at map and Reveal map, the '~' panel's Reveal All). plots: one byte
// per plot of a width x height table, 1 = the plot still takes the override's state (until its own per-plot event);
// explored: the override's state is seen or visible (fowType 1 or 2). The EXE's minimap handler marks every cell explored
// on such an event and ignores an unexplored one (observer-switch-minimap.md 6.6), so only an explored override is taken.
struct MinimapFogOverride
{
	const uint8_t* plots = nullptr;
	uint32_t width = 0, height = 0;
	bool explored = false;
};
// The feed's plot record to the minimap's plot (3.1); exposed for the scene-bundle test. over (ticket 5472): null, or an
// override taken only when explored and of the table's size (w x h); a plot under it is drawn explored.
void MinimapFillPlots(const std::vector<SrvFeed::PlotRecord>& t, int w, int h, c5r::minimap::Inputs* in,
                      const MinimapFogOverride* over = nullptr);
// A colour byte as the EXE makes it: (int)(float32 value x 255), clamped to 0..255.
uint8_t MinimapColourByte(double value);
// The map's grid for the pass from the camera block's grid constants (minimap-server.md 4.11): ox = the grid's ox (32 W);
// oy = the grid's oy less its hex-to-world y translation (the grid has 2 margin rows north and south: its oy is
// (H + 4) x 27.71, the plot-centre offset H x 27.71); the world size = the grid's samples x scale (64 W, 0.866 x 64 (H + 4)).
// Ticket 5922: m->wrapX is read (set it before the call). A map that does not wrap has 2 margin columns left and right too:
// the world size is the grid's, 64 (W + 4) wide, as stock's minimap takes it, and ox = the grid's ox less (its hex-to-world x
// translation - 32) = 32 W + 32 (the translation is 128 there, 32 on a map that wraps; 4.11).
// cam null or its grid not valid for a W x H map with that wrap: the same numbers from W and H (MapInfo::setDefaults()).
// Exposed for the scene-bundle test.
void MinimapFillMap(const VPShellCamera* cam, int w, int h, c5r::minimap::MapInfo* m);
// Ticket 5207: the drawn width the EXE computed at game start (2.1: R+0x110). The broadcast carries only paddingX =
// (width - drawn) / 2 with integer halving, so width - 2 paddingX is one pixel too wide when width - drawn is odd (60 x 40:
// drawn 299, paddingX 10, not 300 [L 6.4]). From the grid's world aspect (truncated, as 314.79 -> 314 on 66 x 42), taken
// only when it gives the broadcast's paddingX back; else width - 2 paddingX. Exposed for the scene-bundle test.
int MinimapDrawnWidth(int width, int height, int paddingX, const c5r::minimap::MapInfo& m);

// Ticket 5946 (minimap-server.md 8): the coast of stock's minimap is the live terrain's shoreline. Made from the live
// terrain's journal of the load, i.e. the very plot table, map seed and grid block its producer was given at the field's
// hand-over, so the two cannot part. False with `why` (out cleared): no producer in this load, no seed, a table or grid
// block that does not hold together. Exposed for the scene-bundle test.
bool MinimapShoreline(const liveterrain::Journal& j, std::vector<c5r::minimap::ShoreEdge>* out, std::string* why);

// The shoreline of the load in play, kept by the pass while it is on. Render thread. The journal opens when the EXE has
// built the load's field (after the DLL read the save or made the map, under the load screen) and keeps the load's table
// whatever changes in play. A new game or a load in the running game: loadBegin() drops the old one; the old journal, still
// there until the new field, is not taken again unless its table has the new map's land and coast (the same save loaded again).
class MinimapShore
{
public:
	MinimapShore();
	~MinimapShore();
	// One step per tick; true when edges() changed. plots: the DLL's table, W x H. *line: the load's log line, else empty.
	bool step(const liveterrain::Journal* j, const std::vector<SrvFeed::PlotRecord>& plots, uint32_t W, uint32_t H, double nowMs,
	          std::string* line);
	bool loadBegin();   // true when edges() changed
	bool off();         // the pass is switched off: nothing is kept
	const std::vector<c5r::minimap::ShoreEdge>& edges() const { return m_edges; }
	uint32_t loadSeq() const { return m_seq; }   // the journal taken (0: none yet)

private:
	std::vector<c5r::minimap::ShoreEdge> m_edges;
	uint32_t m_seq = 0, m_old = 0;   // taken; the load before (not to be taken again)
	uint32_t m_w = 0, m_h = 0;
	double m_since = -1;             // waiting for the load's journal since (ms); -1: not waiting
	bool m_noted = false;            // this load's line was written
};

class LiveWorker;   // srv_live_worker.h (ticket 5801)
class MinimapPass
{
public:
	MinimapPass();
	~MinimapPass();
	// Before the render thread starts (or on it, before the first tick). install: the game install (the Minimap textures).
	void configure(bool on, const std::wstring& install);
	bool on() const { return m_on; }
	// Ticket 5729, on the render thread between two frames: [Renderer] ServerMinimap changed in a running game. On: as after
	// a start with 1 (the state feed() kept while off, a whole new picture, a failed pass tried again). Off: the shared
	// textures are dropped and the server's part of the block says "no picture". hdr: the main section (may be null).
	// worker (ticket 5801): reads the textures at the first switch to on (null: the tick does, as at a start); until they are
	// there the pass waits as it does for its other inputs, and the game draws its own minimap.
	void setLive(bool on, const std::wstring& install, VPShellHeader* hdr, std::shared_ptr<LiveWorker> worker = nullptr);
	// After every drain that returned true, also while off (ticket 5729: the cities, players and plots are kept). live: the batch came from the live feed (SrvFeed::CopyPlots matches it).
	void feed(const SrvFeed::Batch& b, bool live);
	// Ticket 5207, before each tick: the scene's ice mesh and its generation (null: no ice), and the water tap's records
	// with the reader's accepted count (null: no tap yet: the river layer keeps 5202's stand-in). Converted only when a
	// generation or the count moved.
	void meshes(const std::shared_ptr<const c5r::ice::Mesh>& ice, uint32_t iceGen, const std::vector<WaterTapRecordCopy>* water,
	            int64_t waterAccepted);
	// Ticket 5946, before each tick and only while on() (off: returns at once, nothing read or kept): the scene's live terrain
	// (null: none yet, or switched off), whose journal gives the coast (MinimapShore). Read by the next tick, not kept.
	void shoreline(const liveterrain::LiveTerrain* lt);
	bool shorelinePending() const;   // a source waits for the next tick (tests)
	// After the polls of every pass: inputs, draw on change, publish; the heartbeat. hdr: the main section (null: nothing).
	// fog (ticket 5472): the fog scene's EXE-side whole-map override while it is on (null: none), for MinimapFillPlots.
	void tick(ID3D11Device* dev, ID3D11DeviceContext* ctx, VPShellHeader* hdr, const MinimapFogOverride* fog = nullptr);
	// The device is released or rebuilt: the shared textures are dropped (the next tick makes new ones, epoch + 1).
	void releaseDevice();
	// "minimap: seq S full F partial P frame-only R unchanged U; published N, skipped K, waits W (why), state X"
	std::string statsLine() const;
	// Rule A (srv_scene_recorder.cpp): the C5MM bytes of the inputs of the newest picture; false before the first picture.
	bool lastInputs(std::vector<uint8_t>* c5mm) const;
	uint64_t pictures() const { return m_published; }

private:
	struct Impl;
	void feedState(const SrvFeed::Batch& b, bool live);
	std::unique_ptr<Impl> m;
	bool m_on = false;
	uint64_t m_published = 0;
};

}  // namespace srvrender
